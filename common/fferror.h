#ifndef FFERROR_H
#define FFERROR_H

/*
 * The messages of the models and tools: FF::cout (debug, only with -debug), FF::coutI (information), FF::coutE and
 * FF::coutSE (errors), and FF_INFO / FF_ERROR / FF_DEBUG for a whole line. A line goes to the standard output, or, for
 * a model that runs inside FastHazard, to the log of its run (common/ffrun.h).
 */

#include "ffrun.h"

#include <iostream>
#include <sstream>
#include <string>
#include <cstdio>
#include <functional>

// the last error that was reported: of the run of this thread (a model inside FastHazard), else of the program
// (no thread_local object with a destructor: MinGW frees those at the end of a thread before their destructor runs, which
// crashes, and gives inline ones a TLS init function in every file, which does not link)
inline std::string g_ff_last_error;
inline std::string & FFLastError()
{
    FFRunContext * r = FFCurrentRun();
    return r != nullptr? r->error : g_ff_last_error;
}
// the debug messages of the program (the run of a model has its own setting: FFSetDebug)
inline bool g_doprint_debug = false;
inline std::function<void(std::string)> g_script_printfunc;

// the debug messages on or off: for the run of this thread, else for the program
inline void FFSetDebug(bool on)
{
    if(FFRunContext * r = FFCurrentRun())
    {
        r->debug = on;
    }else
    {
        g_doprint_debug = on;
    }
}
inline bool FFDebug()
{
    FFRunContext * r = FFCurrentRun();
    return r != nullptr? r->debug : g_doprint_debug;
}

// a line of output: to the run of this thread, or to the standard output
inline void FF_PRINT(const std::string & x)
{
    FFRunContext * r = FFCurrentRun();
    if(r != nullptr && r->print)
    {
        r->print(x);
    }else
    {
        std::cout << x << std::endl;
    }
}

inline void FF_DEBUG(const std::string & x)
{
    if(FFDebug())
    {
        FF_PRINT(x);
    }
}
inline void FF_INFO(const std::string & x)
{
    FF_PRINT(x);
}
inline void FF_SINFO(const std::string & x)
{
    FF_PRINT(x);
}
inline void FF_ERROR(const std::string & x)
{
    FF_PRINT(x);
    FFLastError() = x;
}
inline void FF_SERROR(const std::string & x)
{
    FF_ERROR(x);
}

namespace FF {

    // a stream of lines, as std::cout: a line ends with std::endl or a new line, and goes to Line (one of the above).
    // Every thread has its own line (a line is never mixed with one of another thread). The stream object holds nothing:
    // the line being written is a stream of this thread that lives only until the line ends (a thread_local pointer:
    // portable to MinGW, MSVC, Android and Emscripten, also for threads that end).
    template<void (*Line)(const std::string &)>
    struct LineStream {
        static std::ostringstream *& Pending() {
            static thread_local std::ostringstream * p = nullptr;
            return p;
        }
        static std::ostringstream & Buffer() {
            std::ostringstream *& p = Pending();
            if(p == nullptr) p = new std::ostringstream();
            return *p;
        }
        // the complete lines out; the stream goes when nothing of a line is left
        static void Flush(bool end_line) {
            std::ostringstream *& p = Pending();
            if(p == nullptr) {
                if(end_line) Line(std::string());
                return;
            }
            std::string s = p->str();
            size_t start = 0, nl;
            while((nl = s.find('\n',start)) != std::string::npos) {
                Line(s.substr(start,nl - start));
                start = nl + 1;
            }
            s = s.substr(start);
            if(end_line) {
                Line(s);
                s.clear();
            }
            if(s.empty()) {
                delete p;
                p = nullptr;
            } else if(start > 0) {
                p->str(s);
                p->seekp(0,std::ios_base::end);
            }
        }

        template <typename T>
        const LineStream & operator<<(const T & data) const {
            Buffer() << data;
            Flush(false);
            return *this;
        }

        // the manipulators (std::endl ends the line, the others work on the line as on a stream)
        const LineStream & operator<<(std::ostream & (*manip)(std::ostream &)) const {
            if(manip == static_cast<std::ostream & (*)(std::ostream &)>(std::endl)) {
                Flush(true);
            } else if(manip != static_cast<std::ostream & (*)(std::ostream &)>(std::flush)) {
                Buffer() << manip;
            }
            return *this;
        }
        const LineStream & operator<<(std::ios_base & (*manip)(std::ios_base &)) const {
            Buffer() << manip;
            return *this;
        }
    };

    using Cout = LineStream<FF_DEBUG>;
    using CoutI = LineStream<FF_INFO>;
    using CoutE = LineStream<FF_ERROR>;
    using CoutSE = LineStream<FF_SERROR>;

    inline constexpr Cout cout{};
    inline constexpr CoutI coutI{};
    inline constexpr CoutE coutE{};
    inline constexpr CoutSE coutSE{};
}

// printf for the messages: formatted into FF::coutI (a new line in the format ends the line)
inline void FF_PRINTF(const char * text)
{
    FF::coutI << text;
}
template<class... Args>
inline void FF_PRINTF(const char * format, Args... args)
{
    char line[1024];
    std::snprintf(line,sizeof(line),format,args...);
    FF::coutI << line;
}

#endif // FFERROR_H
