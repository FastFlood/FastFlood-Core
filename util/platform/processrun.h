#ifndef PROCESSRUN_H
#define PROCESSRUN_H

//runs an external program (for example one of the hazard command line tools) as a child process
//the standard output and error are merged and passed line by line to a callback, while the call waits for the process
//the process can be stopped from another thread with Kill(), or by the cancel callback that is checked while waiting

#include <string>
#include <vector>
#include <functional>
#include <atomic>
#include <mutex>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <filesystem>

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#elif defined(__EMSCRIPTEN__)
    #include "processrunweb.h"
#else
    #include <unistd.h>
    #include <signal.h>
    #include <fcntl.h>
    #include <poll.h>
    #include <sys/types.h>
    #include <sys/wait.h>
#endif

struct ProcessResult
{
    bool started = false;    //could the process be started at all
    int exit_code = -1;      //exit code of the process (-1 when it was not started or killed)
    bool killed = false;     //stopped with Kill() or the cancel callback
    std::string error;       //reason the process could not be started
};

//quotes an argument for a command line, only when it needs it (spaces, quotes or empty)
inline std::string ProcessQuoteArgument(const std::string & arg)
{
    if(!arg.empty() && arg.find_first_of(" \t\"") == std::string::npos)
    {
        return arg;
    }
    std::string ret = "\"";
    for(char c : arg)
    {
        if(c == '"')
        {
            ret += '\\';
        }
        ret += c;
    }
    ret += "\"";
    return ret;
}

//quotes an argument for the command line of a Windows program as the C runtime splits it again (CommandLineToArgvW):
//backslashes are literal except before a quote, where they are doubled, so no argument can end the quotes early and
//add arguments of its own
inline std::string ProcessWindowsArgument(const std::string & arg)
{
    if(!arg.empty() && arg.find_first_of(" \t\n\v\"") == std::string::npos)
    {
        return arg;
    }
    std::string ret = "\"";
    size_t slashes = 0;
    for(char c : arg)
    {
        if(c == '\\')
        {
            slashes++;
            continue;
        }
        if(c == '"')
        {
            ret.append(slashes * 2 + 1,'\\');
        }else
        {
            ret.append(slashes,'\\');
        }
        slashes = 0;
        ret += c;
    }
    ret.append(slashes * 2,'\\');
    ret += "\"";
    return ret;
}

//true for programs that Windows runs through cmd.exe (batch files): cmd.exe splits their command line with rules of its
//own (% and ^, & and |), so no quoting makes arguments safe for them; they are not run
inline bool ProcessIsBatchFile(const std::string & program)
{
    std::string low;
    for(char c : program) low += (char)((c >= 'A' && c <= 'Z')? c - 'A' + 'a' : c);
    while(!low.empty() && (low.back() == ' ' || low.back() == '.')) low.pop_back();
    auto ends = [&](const char * e){ size_t n = std::strlen(e); return low.size() >= n && low.compare(low.size() - n,n,e) == 0; };
    return ends(".bat") || ends(".cmd");
}

//splits a command line in arguments, double quotes group words, a backslash escapes a quote within quotes
inline std::vector<std::string> ProcessSplitArguments(const std::string & line)
{
    std::vector<std::string> ret;
    std::string cur;
    bool in_quote = false;
    bool has_token = false;
    for(size_t i = 0; i < line.size(); i++)
    {
        char c = line[i];
        if(in_quote)
        {
            if(c == '\\' && i + 1 < line.size() && line[i+1] == '"')
            {
                cur += '"';
                i++;
            }else if(c == '"')
            {
                in_quote = false;
            }else
            {
                cur += c;
            }
        }else if(c == '"')
        {
            in_quote = true;
            has_token = true;
        }else if(c == ' ' || c == '\t' || c == '\n' || c == '\r')
        {
            if(has_token)
            {
                ret.push_back(cur);
                cur.clear();
                has_token = false;
            }
        }else
        {
            cur += c;
            has_token = true;
        }
    }
    if(has_token)
    {
        ret.push_back(cur);
    }
    return ret;
}

class ProcessRunner
{
public:

    std::function<void(const std::string &)> on_line;  //called for every line of output (from the waiting thread)
    std::function<bool()> cancel;                       //checked while waiting, return true to stop the process
    std::string working_dir;                            //working directory of the process (empty is the current one)
    bool merge_errors = true;                           //the error output with the output (else it is discarded)

private:

    std::mutex m_Mutex;
    std::atomic<bool> m_Running = false;
    std::atomic<bool> m_KillRequested = false;
#if defined(_WIN32)
    HANDLE m_Process = nullptr;
#elif defined(__EMSCRIPTEN__)
    int m_WebRun = -1;       //the run of the models module (processrunweb.h)
#else
    pid_t m_Pid = -1;
#endif

    std::string m_Partial;

    inline void Emit(const char * data, size_t n)
    {
        //split in lines, carriage returns (progress bars) also end a line
        for(size_t i = 0; i < n; i++)
        {
            char c = data[i];
            if(c == '\n' || c == '\r')
            {
                if(!m_Partial.empty() && on_line)
                {
                    on_line(m_Partial);
                }
                m_Partial.clear();
            }else
            {
                m_Partial += c;
            }
        }
    }

    inline void Flush()
    {
        if(!m_Partial.empty() && on_line)
        {
            on_line(m_Partial);
        }
        m_Partial.clear();
    }

public:

    inline bool IsRunning() const
    {
        return m_Running;
    }

    //stops the running process (safe to call from another thread)
    inline void Kill()
    {
        m_KillRequested = true;
        std::lock_guard<std::mutex> lock(m_Mutex);
#if defined(_WIN32)
        if(m_Process != nullptr)
        {
            TerminateProcess(m_Process,1);
        }
#elif defined(__EMSCRIPTEN__)
        if(m_WebRun > 0)
        {
            FHWebProcessKill(m_WebRun);
        }
#else
        if(m_Pid > 0)
        {
            //the whole process group, so programs started by the program stop too
            kill(-m_Pid,SIGTERM);
        }
#endif
    }

    //runs the program with the arguments and waits until it is done
    inline ProcessResult Run(const std::string & program, const std::vector<std::string> & args)
    {
        ProcessResult res;
        m_KillRequested = false;
        m_Partial.clear();

#if defined(__EMSCRIPTEN__)
        //the browser and the Android app: the programs of the hazard models, run by the models module in a worker of
        //their own (processrunweb.h); the output as from a process, line by line
        int id = FHWebProcessStart(program,args,working_dir,res.error);
        if(id < 0)
        {
            return res;
        }
        res.started = true;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_WebRun = id;
        }
        m_Running = true;
        bool asked = false;
        while(true)
        {
            if(!asked && (m_KillRequested || (cancel && cancel())))
            {
                asked = true;
                m_KillRequested = true;
                FHWebProcessKill(id);
            }
            std::vector<std::string> lines;
            int code = -1;
            std::string error;
            bool ended = FHWebProcessWait(id,100,lines,code,error);
            for(const std::string & l : lines)
            {
                if(on_line)
                {
                    on_line(l);
                }
            }
            if(ended)
            {
                res.exit_code = code;
                if(!error.empty() && !m_KillRequested)
                {
                    res.error = error;
                }
                break;
            }
        }
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_WebRun = -1;
        }
        FHWebProcessRelease(id);
        m_Running = false;
        res.killed = m_KillRequested;
        if(res.killed)
        {
            res.exit_code = -1;
        }
        return res;
#elif defined(_WIN32)
        // no shell: the program and the arguments as the program splits them again
        if(ProcessIsBatchFile(program))
        {
            res.error = "Not started: " + program + " is a batch file (run through cmd.exe, which can not be given arguments safely)";
            return res;
        }
        std::string cmd = ProcessWindowsArgument(program);
        for(const std::string & a : args)
        {
            cmd += " " + ProcessWindowsArgument(a);
        }
        auto wide = [](const std::string & s) -> std::wstring
        {
            if(s.empty()) return std::wstring();
            int n = MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),nullptr,0);
            std::wstring w((size_t)(n),L'\0');
            MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),&w[0],n);
            return w;
        };

        SECURITY_ATTRIBUTES sa;
        std::memset(&sa,0,sizeof(sa));
        sa.nLength = sizeof(sa);
        sa.bInheritHandle = TRUE;

        HANDLE read_pipe = nullptr;
        HANDLE write_pipe = nullptr;
        if(!CreatePipe(&read_pipe,&write_pipe,&sa,0))
        {
            res.error = "Could not create a pipe for the process output";
            return res;
        }
        SetHandleInformation(read_pipe,HANDLE_FLAG_INHERIT,0);

        HANDLE null_err = INVALID_HANDLE_VALUE;
        if(!merge_errors)
        {
            null_err = CreateFileW(L"NUL",GENERIC_WRITE,FILE_SHARE_READ | FILE_SHARE_WRITE,&sa,OPEN_EXISTING,0,nullptr);
        }
        STARTUPINFOW si;
        std::memset(&si,0,sizeof(si));
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = write_pipe;
        si.hStdError = merge_errors? write_pipe : null_err;
        si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

        PROCESS_INFORMATION pi;
        std::memset(&pi,0,sizeof(pi));

        std::wstring wcmd = wide(cmd);
        std::vector<wchar_t> cmd_buf(wcmd.begin(),wcmd.end());
        cmd_buf.push_back(0);
        std::wstring wdir = wide(working_dir);
        // a program given as a file that exists is started as that file, not looked up from the command line, where a
        //path with spaces could name another program; else as before, by name, with .exe added
        std::wstring wprog;
        {
            std::error_code ec;
            std::filesystem::path pp(wide(program));
            if(program.find_first_of("\\/:") != std::string::npos && std::filesystem::is_regular_file(pp,ec))
            {
                wprog = pp.wstring();
            }
        }
        BOOL ok = CreateProcessW(wprog.empty()? nullptr : wprog.c_str(),cmd_buf.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,
                                 wdir.empty()? nullptr : wdir.c_str(),&si,&pi);
        CloseHandle(write_pipe);
        if(null_err != INVALID_HANDLE_VALUE)
        {
            CloseHandle(null_err);
        }
        if(!ok)
        {
            CloseHandle(read_pipe);
            res.error = "Could not start " + program + " (error " + std::to_string((int)GetLastError()) + ")";
            return res;
        }
        res.started = true;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Process = pi.hProcess;
        }
        m_Running = true;

        char buf[4096];
        while(true)
        {
            DWORD avail = 0;
            if(!PeekNamedPipe(read_pipe,nullptr,0,nullptr,&avail,nullptr))
            {
                break;
            }
            if(avail > 0)
            {
                DWORD n = 0;
                if(!ReadFile(read_pipe,buf,std::min<DWORD>(avail,(DWORD)sizeof(buf)),&n,nullptr) || n == 0)
                {
                    break;
                }
                Emit(buf,n);
                continue;
            }
            if(cancel && cancel())
            {
                Kill();
            }
            if(WaitForSingleObject(pi.hProcess,20) == WAIT_OBJECT_0)
            {
                //read what is left in the pipe
                while(PeekNamedPipe(read_pipe,nullptr,0,nullptr,&avail,nullptr) && avail > 0)
                {
                    DWORD n = 0;
                    if(!ReadFile(read_pipe,buf,std::min<DWORD>(avail,(DWORD)sizeof(buf)),&n,nullptr) || n == 0)
                    {
                        break;
                    }
                    Emit(buf,n);
                }
                break;
            }
        }
        Flush();
        WaitForSingleObject(pi.hProcess,INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(pi.hProcess,&code);
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Process = nullptr;
        }
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        CloseHandle(read_pipe);
        m_Running = false;
        res.exit_code = (int)code;
        res.killed = m_KillRequested;
        return res;
#else
        int fds[2];
        if(pipe(fds) != 0)
        {
            res.error = "Could not create a pipe for the process output";
            return res;
        }

        std::vector<std::string> argv_s;
        argv_s.push_back(program);
        argv_s.insert(argv_s.end(),args.begin(),args.end());
        std::vector<char *> argv;
        for(std::string & a : argv_s)
        {
            argv.push_back(a.data());
        }
        argv.push_back(nullptr);

        pid_t pid = fork();
        if(pid < 0)
        {
            close(fds[0]);
            close(fds[1]);
            res.error = "Could not start " + program;
            return res;
        }
        if(pid == 0)
        {
            //child process: own process group (to stop it with its children), output to the pipe, then replace
            //the process with the program
            setpgid(0,0);
            dup2(fds[1],STDOUT_FILENO);
            if(merge_errors)
            {
                dup2(fds[1],STDERR_FILENO);
            }else
            {
                int nul = open("/dev/null",O_WRONLY);
                if(nul >= 0)
                {
                    dup2(nul,STDERR_FILENO);
                    close(nul);
                }
            }
            close(fds[0]);
            close(fds[1]);
            if(!working_dir.empty())
            {
                if(chdir(working_dir.c_str()) != 0)
                {
                    _exit(126);
                }
            }
            execvp(program.c_str(),argv.data());
            std::fprintf(stderr,"Could not start %s\n",program.c_str());
            _exit(127);
        }

        close(fds[1]);
        res.started = true;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Pid = pid;
        }
        m_Running = true;

        char buf[4096];
        auto kill_time = std::chrono::steady_clock::time_point();
        bool hard_killed = false;
        while(true)
        {
            //a program that does not stop after a request is stopped by force after two seconds
            if(m_KillRequested && !hard_killed)
            {
                auto now = std::chrono::steady_clock::now();
                if(kill_time == std::chrono::steady_clock::time_point())
                {
                    kill_time = now;
                }else if(std::chrono::duration<double>(now - kill_time).count() > 2.0)
                {
                    kill(-pid,SIGKILL);
                    hard_killed = true;
                }
            }
            struct pollfd pfd;
            pfd.fd = fds[0];
            pfd.events = POLLIN;
            pfd.revents = 0;
            int pr = poll(&pfd,1,50);
            if(pr > 0)
            {
                ssize_t n = read(fds[0],buf,sizeof(buf));
                if(n <= 0)
                {
                    break;
                }
                Emit(buf,(size_t)n);
            }else if(pr < 0)
            {
                break;
            }
            if(cancel && !m_KillRequested && cancel())
            {
                Kill();
            }
        }
        close(fds[0]);
        Flush();

        int status = 0;
        waitpid(pid,&status,0);
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Pid = -1;
        }
        m_Running = false;
        if(WIFEXITED(status))
        {
            res.exit_code = WEXITSTATUS(status);
            if(res.exit_code == 127)
            {
                res.error = "Could not start " + program;
            }
        }
        res.killed = m_KillRequested;
        return res;
#endif
    }

    //runs a full command line (program and arguments split as with a shell, without shell features)
    inline ProcessResult RunCommandLine(const std::string & line)
    {
        std::vector<std::string> parts = ProcessSplitArguments(line);
        if(parts.empty())
        {
            ProcessResult res;
            res.error = "Empty command";
            return res;
        }
        std::string program = parts[0];
        parts.erase(parts.begin());
        return Run(program,parts);
    }
};

// runs a program (no shell: the arguments reach it as they are, nothing in them is a command) and waits for it; its
// output in out, a line per line (empty lines left out), with its error output when with_errors; the exit code, or -1
// when it could not be started
inline int ProcessCapture(const std::string & program, const std::vector<std::string> & args, std::string & out, bool with_errors = true)
{
    out.clear();
    ProcessRunner runner;
    runner.merge_errors = with_errors;
    runner.on_line = [&out](const std::string & l){ out += l; out += '\n'; };
    ProcessResult r = runner.Run(program,args);
    if(!r.started)
    {
        if(with_errors) out = r.error;
        return -1;
    }
    return r.exit_code;
}

#endif // PROCESSRUN_H
