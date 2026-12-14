#ifndef FHFFMPEG_H
#define FHFFMPEG_H

/*
 * Videos through the ffmpeg of the system: FastHazard does not link to ffmpeg, it runs the program as a separate process
 * and writes the frames (raw RGBA) to its standard input.
 *
 *  - FHFindFFmpeg: the program set in the settings, else ffmpeg on the PATH, else the usual places (Homebrew, winget,
 *    C:\ffmpeg\bin, ...); empty when there is none
 *  - FHVideoWriter: Open(path, w, h, fps, format, quality) starts ffmpeg; AddFrame(rgba) writes a frame; Close() waits
 *    for it and returns its result. Formats: mp4 (H.264, yuv420p, faststart: plays everywhere, also in browsers and
 *    PowerPoint), webm (VP9), mov (H.264). The size is made even (H.264 needs it) by padding a row or column.
 *    Quality 0-100 maps to the CRF of the codec. The messages of ffmpeg go to a log file next to the video while it
 *    runs and are returned on an error.
 */

#include <string>
#include <vector>
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <algorithm>

#if defined(_WIN32)
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #include <windows.h>
#elif !defined(__EMSCRIPTEN__)
    #include <unistd.h>
    #include <sys/types.h>
    #include <sys/wait.h>
    #include <fcntl.h>
    #include <signal.h>
#endif

// the ffmpeg program to run, or empty; setting: a path set by the user (empty: look for it)
inline std::string FHFindFFmpeg(const std::string & setting = std::string())
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if(!setting.empty())
    {
        return fs::exists(setting,ec)? setting : std::string();
    }
#if defined(_WIN32)
    const char * exe = "ffmpeg.exe";
    const char sep = ';';
#else
    const char * exe = "ffmpeg";
    const char sep = ':';
#endif
    std::vector<std::string> dirs;
    if(const char * p = std::getenv("PATH"))
    {
        std::string s = p;
        size_t a = 0;
        while(a <= s.size())
        {
            size_t b = s.find(sep,a);
            if(b == std::string::npos) b = s.size();
            if(b > a) dirs.push_back(s.substr(a,b - a));
            a = b + 1;
        }
    }
#if defined(_WIN32)
    dirs.push_back("C:\\ffmpeg\\bin");
    dirs.push_back("C:\\Program Files\\ffmpeg\\bin");
    if(const char * la = std::getenv("LOCALAPPDATA")) dirs.push_back(std::string(la) + "\\Microsoft\\WinGet\\Links");
    if(const char * up = std::getenv("USERPROFILE")) dirs.push_back(std::string(up) + "\\scoop\\shims");
    dirs.push_back("C:\\ProgramData\\chocolatey\\bin");
#elif defined(__APPLE__)
    dirs.push_back("/opt/homebrew/bin");
    dirs.push_back("/usr/local/bin");
    dirs.push_back("/opt/local/bin");
#else
    dirs.push_back("/usr/bin");
    dirs.push_back("/usr/local/bin");
    dirs.push_back("/snap/bin");
#endif
    for(const std::string & d : dirs)
    {
        fs::path p = fs::path(d) / exe;
        if(fs::exists(p,ec) && !fs::is_directory(p,ec)) return p.string();
    }
    return std::string();
}

class FHVideoWriter
{
public:
    std::string ffmpeg;          // the program (FHFindFFmpeg)

    ~FHVideoWriter() { std::string e; Close(e); }

    // format: "mp4", "webm" or "mov"; quality 0 (smallest) to 100 (best)
    bool Open(const std::string & path, int w, int h, double fps, const std::string & format, int quality, std::string & err)
    {
#if defined(__EMSCRIPTEN__)
        (void)(path); (void)(w); (void)(h); (void)(fps); (void)(format); (void)(quality);
        err = "Videos need the ffmpeg program, which a browser cannot run";
        return false;
#else
        if(ffmpeg.empty()) ffmpeg = FHFindFFmpeg();
        if(ffmpeg.empty()) { err = "ffmpeg was not found: install it (ffmpeg.org, or brew/winget/apt install ffmpeg) or set its path in the settings"; return false; }
        w_ = w; h_ = h;
        ew_ = w + (w & 1); eh_ = h + (h & 1);
        row_.assign((size_t)(ew_) * 4,0);
        path_ = path;
        log_ = path + ".ffmpeg.log";
        q_ = std::clamp(quality,0,100);
        std::vector<std::string> a = {ffmpeg,"-y","-hide_banner","-loglevel","error",
                                      "-f","rawvideo","-pix_fmt","rgba","-s",std::to_string(ew_) + "x" + std::to_string(eh_),
                                      "-r",Num(fps),"-i","-","-an"};
        if(format == "webm")
        {
            int crf = 50 - q_ * 35 / 100;     // 50 (small) .. 15 (best)
            for(const char * s : {"-c:v","libvpx-vp9","-b:v","0","-row-mt","1","-deadline","good","-cpu-used","4","-pix_fmt","yuv420p"}) a.push_back(s);
            a.push_back("-crf"); a.push_back(std::to_string(crf));
        }else
        {
            int crf = 34 - q_ * 20 / 100;     // 34 (small) .. 14 (best)
            for(const char * s : {"-c:v","libx264","-preset","veryfast","-pix_fmt","yuv420p","-movflags","+faststart"}) a.push_back(s);
            a.push_back("-crf"); a.push_back(std::to_string(crf));
        }
        a.push_back(path);
        if(!Start(a,err)) return false;
        frames_ = 0;
        return true;
#endif
    }

    int Frames() const { return frames_; }

    // a frame of w x h RGBA pixels (top row first)
    bool AddFrame(const uint8_t * rgba)
    {
        if(!running_) return false;
        for(int y = 0; y < eh_; y++)
        {
            int sy = std::min(y,h_ - 1);
            std::memcpy(row_.data(),rgba + (size_t)(sy) * w_ * 4,(size_t)(w_) * 4);
            if(ew_ > w_) std::memcpy(&row_[(size_t)(w_) * 4],&row_[(size_t)(w_ - 1) * 4],4);
            if(!Write(row_.data(),row_.size())) { broken_ = true; return false; }
        }
        frames_++;
        return true;
    }

    // waits for ffmpeg; false with the reason when it failed
    bool Close(std::string & err)
    {
        if(!running_) return !broken_;
        bool ok = Finish();
        running_ = false;
        std::error_code ec;
        if(!ok || broken_ || !std::filesystem::exists(path_,ec) || std::filesystem::file_size(path_,ec) == 0)
        {
            err = "ffmpeg could not write the video";
            std::string log = ReadLog();
            if(!log.empty()) err += ": " + log;
            return false;
        }
        std::filesystem::remove(log_,ec);
        return true;
    }

private:
    int w_ = 0, h_ = 0, ew_ = 0, eh_ = 0, q_ = 70, frames_ = 0;
    bool running_ = false, broken_ = false;
    std::string path_, log_;
    std::vector<uint8_t> row_;

    static std::string Num(double v) { char b[32]; std::snprintf(b,sizeof(b),"%g",v); return b; }

    std::string ReadLog() const
    {
        std::string s;
        if(FILE * f = std::fopen(log_.c_str(),"rb"))
        {
            char b[4096];
            size_t n = std::fread(b,1,sizeof(b) - 1,f);
            s.assign(b,n);
            std::fclose(f);
        }
        while(!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
        return s;
    }

#if defined(_WIN32)
    HANDLE in_w_ = nullptr;
    PROCESS_INFORMATION pi_ = {};
    static std::wstring Wide(const std::string & s)
    {
        if(s.empty()) return std::wstring();
        int n = MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),nullptr,0);
        std::wstring w((size_t)(n),L'\0');
        MultiByteToWideChar(CP_UTF8,0,s.c_str(),(int)(s.size()),&w[0],n);
        return w;
    }
    static std::wstring Quote(const std::wstring & a)
    {
        if(!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) return a;
        std::wstring r = L"\"";
        size_t bs = 0;
        for(wchar_t c : a)
        {
            if(c == L'\\') { bs++; continue; }
            if(c == L'"') { r.append(bs * 2 + 1,L'\\'); r += c; bs = 0; continue; }
            r.append(bs,L'\\'); bs = 0; r += c;
        }
        r.append(bs * 2,L'\\');
        return r + L"\"";
    }
    bool Start(const std::vector<std::string> & a, std::string & err)
    {
        SECURITY_ATTRIBUTES sa = {sizeof(sa),nullptr,TRUE};
        HANDLE in_r = nullptr;
        if(!CreatePipe(&in_r,&in_w_,&sa,1 << 20)) { err = "Could not make a pipe for ffmpeg"; return false; }
        SetHandleInformation(in_w_,HANDLE_FLAG_INHERIT,0);
        HANDLE logf = CreateFileW(Wide(log_).c_str(),GENERIC_WRITE,FILE_SHARE_READ,&sa,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        STARTUPINFOW si = {};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = in_r;
        si.hStdOutput = logf;
        si.hStdError = logf;
        std::wstring cmd;
        for(const std::string & s : a) cmd += (cmd.empty()? L"" : L" ") + Quote(Wide(s));
        BOOL ok = CreateProcessW(nullptr,&cmd[0],nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,nullptr,&si,&pi_);
        CloseHandle(in_r);
        if(logf != INVALID_HANDLE_VALUE) CloseHandle(logf);
        if(!ok) { CloseHandle(in_w_); in_w_ = nullptr; err = "Could not start " + a[0]; return false; }
        running_ = true;
        return true;
    }
    bool Write(const uint8_t * p, size_t n)
    {
        while(n > 0)
        {
            DWORD done = 0;
            if(!WriteFile(in_w_,p,(DWORD)(std::min<size_t>(n,1 << 20)),&done,nullptr) || done == 0) return false;
            p += done; n -= done;
        }
        return true;
    }
    bool Finish()
    {
        if(in_w_) { CloseHandle(in_w_); in_w_ = nullptr; }
        WaitForSingleObject(pi_.hProcess,INFINITE);
        DWORD code = 1;
        GetExitCodeProcess(pi_.hProcess,&code);
        CloseHandle(pi_.hProcess); CloseHandle(pi_.hThread);
        return code == 0;
    }
#elif !defined(__EMSCRIPTEN__)
    int in_w_ = -1;
    pid_t pid_ = -1;
    bool Start(const std::vector<std::string> & a, std::string & err)
    {
        int fd[2];
        if(pipe(fd) != 0) { err = "Could not make a pipe for ffmpeg"; return false; }
        // a closed ffmpeg must not end FastHazard: the write fails instead
        signal(SIGPIPE,SIG_IGN);
        pid_ = fork();
        if(pid_ < 0) { close(fd[0]); close(fd[1]); err = "Could not start " + a[0]; return false; }
        if(pid_ == 0)
        {
            dup2(fd[0],0);
            close(fd[0]); close(fd[1]);
            int lf = open(log_.c_str(),O_WRONLY | O_CREAT | O_TRUNC,0644);
            if(lf >= 0) { dup2(lf,1); dup2(lf,2); close(lf); }
            std::vector<char *> argv;
            for(const std::string & s : a) argv.push_back(const_cast<char *>(s.c_str()));
            argv.push_back(nullptr);
            execv(a[0].c_str(),argv.data());
            _exit(127);
        }
        close(fd[0]);
        in_w_ = fd[1];
        running_ = true;
        return true;
    }
    bool Write(const uint8_t * p, size_t n)
    {
        while(n > 0)
        {
            ssize_t k = write(in_w_,p,n);
            if(k <= 0) return false;
            p += k; n -= (size_t)(k);
        }
        return true;
    }
    bool Finish()
    {
        if(in_w_ >= 0) { close(in_w_); in_w_ = -1; }
        int status = 0;
        if(waitpid(pid_,&status,0) < 0) return false;
        return WIFEXITED(status) && WEXITSTATUS(status) == 0;
    }
#else
    bool Start(const std::vector<std::string> &, std::string & err) { err = "No videos in a browser"; return false; }
    bool Write(const uint8_t *, size_t) { return false; }
    bool Finish() { return false; }
#endif
};

#endif // FHFFMPEG_H
