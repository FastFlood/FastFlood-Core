#ifndef CRASHHANDLER_H
#define CRASHHANDLER_H

/*
 * Report of a fatal crash: the stack of the crashing thread is printed and saved to a text file (crash_<time>.txt
 * next to the program, or in the temporary folder), with for every frame the module and the offset in it.
 *  - Windows: an unhandled exception filter, the frames from RtlCaptureStackBackTrace / StackWalk64 of the context of
 *    the exception, names from dbghelp.dll when it is there (loaded at the crash, nothing is linked)
 *  - Linux and macOS: signal handlers with backtrace() of execinfo
 *  - both: std::terminate (an exception nobody caught)
 * The offsets give the line with the debug information of the same build, for example (MinGW, build with -g1):
 *     addr2line -f -C -e fh.exe 0x<offset + image base>
 * Header only; FHInstallCrashHandler("fh") at the start of main.
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <string>
#include <typeinfo>
#include <csignal>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#else
#include <unistd.h>
#if defined(__GLIBC__) || defined(__APPLE__)
#include <execinfo.h>
#define FH_CRASH_HAS_EXECINFO 1
#endif
#endif

namespace fhcrash
{
    inline char g_App[64] = "fh";
    inline char g_Path[1024] = "";
    inline volatile long g_InCrash = 0;

    // the file of the report (chosen at install, so nothing is allocated at the crash)
    inline void ChoosePath()
    {
        char t[32];
        std::time_t now = std::time(nullptr);
        std::tm tmv;
#ifdef _WIN32
        localtime_s(&tmv,&now);
        char dir[MAX_PATH] = "";
        DWORD n = GetModuleFileNameA(nullptr,dir,MAX_PATH);
        for(DWORD i = n; i > 0; i--)
        {
            if(dir[i - 1] == '\\' || dir[i - 1] == '/')
            {
                dir[i] = 0;
                break;
            }
        }
#else
        localtime_r(&now,&tmv);
        char dir[1024] = "./";
#endif
        std::strftime(t,sizeof(t),"%Y%m%d_%H%M%S",&tmv);
        std::snprintf(g_Path,sizeof(g_Path),"%scrash_%s_%s.txt",dir,g_App,t);
    }

    inline void Line(FILE * f, const char * s)
    {
        std::fputs(s,stderr);
        if(f != nullptr)
        {
            std::fputs(s,f);
        }
    }

    inline FILE * Open()
    {
        FILE * f = std::fopen(g_Path,"w");
#ifdef _WIN32
        if(f == nullptr)
        {
            //the folder of the program is not writable: the temporary folder
            char tmp[MAX_PATH] = "";
            GetTempPathA(MAX_PATH,tmp);
            const char * base = std::strrchr(g_Path,'\\');
            char p2[1024];
            std::snprintf(p2,sizeof(p2),"%s%s",tmp,base != nullptr? base + 1 : g_Path);
            std::snprintf(g_Path,sizeof(g_Path),"%s",p2);
            f = std::fopen(g_Path,"w");
        }
#endif
        return f;
    }

#ifdef _WIN32
    typedef BOOL (WINAPI * SymInitializeF)(HANDLE,PCSTR,BOOL);
    typedef DWORD (WINAPI * SymSetOptionsF)(DWORD);
    typedef BOOL (WINAPI * SymFromAddrF)(HANDLE,DWORD64,PDWORD64,void *);
    typedef BOOL (WINAPI * StackWalk64F)(DWORD,HANDLE,HANDLE,LPSTACKFRAME64,PVOID,PREAD_PROCESS_MEMORY_ROUTINE64,PFUNCTION_TABLE_ACCESS_ROUTINE64,PGET_MODULE_BASE_ROUTINE64,PTRANSLATE_ADDRESS_ROUTINE64);
    typedef BOOL (WINAPI * MiniDumpWriteDumpF)(HANDLE,DWORD,HANDLE,int,void *,void *,void *);

    inline const char * CodeName(DWORD c)
    {
        switch(c)
        {
            case EXCEPTION_ACCESS_VIOLATION: return "access violation (a bad pointer)";
            case EXCEPTION_STACK_OVERFLOW: return "stack overflow";
            case EXCEPTION_ILLEGAL_INSTRUCTION: return "illegal instruction";
            case EXCEPTION_INT_DIVIDE_BY_ZERO: return "integer division by zero";
            case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "array bounds exceeded";
            case EXCEPTION_IN_PAGE_ERROR: return "in page error";
            case 0xC0000409: return "stack buffer overrun / fast fail";
            case 0xC0000374: return "heap corruption";
            default: return "exception";
        }
    }

    inline void Frames(FILE * f, CONTEXT * ctx)
    {
        HANDLE proc = GetCurrentProcess();
        HMODULE dbg = LoadLibraryA("dbghelp.dll");
        SymInitializeF syminit = dbg? (SymInitializeF)(void *)GetProcAddress(dbg,"SymInitialize") : nullptr;
        SymSetOptionsF symopt = dbg? (SymSetOptionsF)(void *)GetProcAddress(dbg,"SymSetOptions") : nullptr;
        SymFromAddrF symaddr = dbg? (SymFromAddrF)(void *)GetProcAddress(dbg,"SymFromAddr") : nullptr;
        StackWalk64F walk = dbg? (StackWalk64F)(void *)GetProcAddress(dbg,"StackWalk64") : nullptr;
        PFUNCTION_TABLE_ACCESS_ROUTINE64 fta = dbg? (PFUNCTION_TABLE_ACCESS_ROUTINE64)(void *)GetProcAddress(dbg,"SymFunctionTableAccess64") : nullptr;
        PGET_MODULE_BASE_ROUTINE64 gmb = dbg? (PGET_MODULE_BASE_ROUTINE64)(void *)GetProcAddress(dbg,"SymGetModuleBase64") : nullptr;
        if(symopt) symopt(0x00000002 | 0x00000010);   // undecorated names, deferred loads
        if(syminit) syminit(proc,nullptr,TRUE);

        void * addrs[64];
        int n = 0;
        if(ctx != nullptr && walk != nullptr && fta != nullptr && gmb != nullptr)
        {
            //the stack of the exception (the crashing code, not the handler)
            CONTEXT c = *ctx;
            STACKFRAME64 sf;
            std::memset(&sf,0,sizeof(sf));
#if defined(_M_X64) || defined(__x86_64__)
            DWORD machine = IMAGE_FILE_MACHINE_AMD64;
            sf.AddrPC.Offset = c.Rip; sf.AddrFrame.Offset = c.Rbp; sf.AddrStack.Offset = c.Rsp;
#else
            DWORD machine = IMAGE_FILE_MACHINE_I386;
            sf.AddrPC.Offset = c.Eip; sf.AddrFrame.Offset = c.Ebp; sf.AddrStack.Offset = c.Esp;
#endif
            sf.AddrPC.Mode = AddrModeFlat; sf.AddrFrame.Mode = AddrModeFlat; sf.AddrStack.Mode = AddrModeFlat;
            while(n < 64 && walk(machine,proc,GetCurrentThread(),&sf,&c,nullptr,fta,gmb,nullptr) && sf.AddrPC.Offset != 0)
            {
                addrs[n++] = (void *)(sf.AddrPC.Offset);
            }
        }
        if(n == 0)
        {
            n = RtlCaptureStackBackTrace(0,64,addrs,nullptr);
        }
        char buf[1024];
        for(int i = 0; i < n; i++)
        {
            DWORD64 a = (DWORD64)(addrs[i]);
            HMODULE mod = nullptr;
            char mname[MAX_PATH] = "?";
            if(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,(LPCSTR)(addrs[i]),&mod) && mod != nullptr)
            {
                GetModuleFileNameA(mod,mname,MAX_PATH);
            }
            const char * base = std::strrchr(mname,'\\');
            base = base != nullptr? base + 1 : mname;
            DWORD64 off = mod != nullptr? a - (DWORD64)(mod) : a;
            const char * fn = "";
            char sbuf[sizeof(SYMBOL_INFO) + 256];
            SYMBOL_INFO * si = (SYMBOL_INFO *)(sbuf);
            DWORD64 disp = 0;
            if(symaddr != nullptr)
            {
                std::memset(sbuf,0,sizeof(sbuf));
                si->SizeOfStruct = sizeof(SYMBOL_INFO);
                si->MaxNameLen = 255;
                if(symaddr(proc,a,&disp,si))
                {
                    fn = si->Name;
                }
            }
            std::snprintf(buf,sizeof(buf),"  #%02d  %-24s +0x%llx  %s\n",i,base,(unsigned long long)(off),fn);
            Line(f,buf);
        }
    }

    inline void MiniDump(EXCEPTION_POINTERS * ep)
    {
        HMODULE dbg = LoadLibraryA("dbghelp.dll");
        MiniDumpWriteDumpF wr = dbg? (MiniDumpWriteDumpF)(void *)GetProcAddress(dbg,"MiniDumpWriteDump") : nullptr;
        if(wr == nullptr)
        {
            return;
        }
        char p[1024];
        std::snprintf(p,sizeof(p),"%s",g_Path);
        char * dot = std::strrchr(p,'.');
        if(dot != nullptr) std::strcpy(dot,".dmp");
        HANDLE h = CreateFileA(p,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(h == INVALID_HANDLE_VALUE)
        {
            return;
        }
        MINIDUMP_EXCEPTION_INFORMATION info;
        info.ThreadId = GetCurrentThreadId();
        info.ExceptionPointers = ep;
        info.ClientPointers = FALSE;
        wr(GetCurrentProcess(),GetCurrentProcessId(),h,0 /* MiniDumpNormal */,ep != nullptr? &info : nullptr,nullptr,nullptr);
        CloseHandle(h);
    }

    inline void Report(const char * what, CONTEXT * ctx, EXCEPTION_POINTERS * ep)
    {
        if(InterlockedIncrement(&g_InCrash) > 1)
        {
            return;
        }
        FILE * f = Open();
        char buf[512];
        HMODULE exe = GetModuleHandleA(nullptr);
        std::snprintf(buf,sizeof(buf),"\n=== %s crashed: %s (thread %lu, image base 0x%llx) ===\n",g_App,what,(unsigned long)(GetCurrentThreadId()),(unsigned long long)(exe));
        Line(f,buf);
        Frames(f,ctx);
        std::snprintf(buf,sizeof(buf),"=== report: %.480s ===\n",g_Path);   //(at most 480 characters of the path: buf has 512)
        Line(f,buf);
        if(f != nullptr) std::fclose(f);
        MiniDump(ep);
    }

    inline LONG WINAPI Filter(EXCEPTION_POINTERS * ep)
    {
        char what[160];
        DWORD code = ep->ExceptionRecord->ExceptionCode;
        if(code == EXCEPTION_ACCESS_VIOLATION && ep->ExceptionRecord->NumberParameters >= 2)
        {
            std::snprintf(what,sizeof(what),"%s, %s address 0x%llx",CodeName(code),ep->ExceptionRecord->ExceptionInformation[0] == 0? "reading" : "writing",(unsigned long long)(ep->ExceptionRecord->ExceptionInformation[1]));
        }else
        {
            std::snprintf(what,sizeof(what),"%s (0x%08lx)",CodeName(code),(unsigned long)(code));
        }
        Report(what,ep->ContextRecord,ep);
        return EXCEPTION_EXECUTE_HANDLER;
    }
#else
    inline void Report(const char * what)
    {
        if(__sync_add_and_fetch(&g_InCrash,1) > 1)
        {
            return;
        }
        FILE * f = Open();
        char buf[512];
        std::snprintf(buf,sizeof(buf),"\n=== %s crashed: %s ===\n",g_App,what);
        Line(f,buf);
#ifdef FH_CRASH_HAS_EXECINFO
        void * addrs[64];
        int n = backtrace(addrs,64);
        backtrace_symbols_fd(addrs,n,2);
        if(f != nullptr)
        {
            std::fflush(f);
            backtrace_symbols_fd(addrs,n,fileno(f));
        }
#endif
        std::snprintf(buf,sizeof(buf),"=== report: %.480s ===\n",g_Path);   //(at most 480 characters of the path: buf has 512)
        Line(f,buf);
        if(f != nullptr) std::fclose(f);
    }

    inline void Signal(int sig)
    {
        const char * w = sig == SIGSEGV? "segmentation fault (a bad pointer)" : (sig == SIGABRT? "abort" : (sig == SIGFPE? "arithmetic error" : (sig == SIGILL? "illegal instruction" : "signal")));
        Report(w);
        std::signal(sig,SIG_DFL);
        std::raise(sig);
    }
#endif

    inline void Terminate()
    {
        char what[400] = "an exception that was not caught";
        std::exception_ptr e = std::current_exception();
        if(e)
        {
            try
            {
                std::rethrow_exception(e);
            }catch(const std::exception & ex)
            {
                std::snprintf(what,sizeof(what),"an exception that was not caught: %s",ex.what());
            }catch(...)
            {
            }
        }
#ifdef _WIN32
        Report(what,nullptr,nullptr);
#else
        Report(what);
#endif
        std::_Exit(3);
    }
}

// call once at the start of main
inline void FHInstallCrashHandler(const char * app)
{
    std::snprintf(fhcrash::g_App,sizeof(fhcrash::g_App),"%s",app != nullptr? app : "fh");
    fhcrash::ChoosePath();
    std::set_terminate(fhcrash::Terminate);
#ifdef _WIN32
    SetUnhandledExceptionFilter(fhcrash::Filter);
    //room on the stack for the handler after a stack overflow
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);
#else
    std::signal(SIGSEGV,fhcrash::Signal);
    std::signal(SIGABRT,fhcrash::Signal);
    std::signal(SIGFPE,fhcrash::Signal);
    std::signal(SIGILL,fhcrash::Signal);
#ifdef SIGBUS
    std::signal(SIGBUS,fhcrash::Signal);
#endif
#endif
}

#endif // CRASHHANDLER_H
