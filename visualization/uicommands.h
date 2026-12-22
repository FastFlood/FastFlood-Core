#ifndef UICOMMANDS_H
#define UICOMMANDS_H

/*
 * Commands of the user interface
 *
 * Every action of the interface (a button, a menu item, a tool form) is a line of script that is run as a command:
 * the same line can be typed in the console, used in a script or repeated from the history. The command log keeps every
 * command with where it came from (interface, console, script), its output and whether it worked, and is shown in the
 * console panel.
 *
 * Scripts run in their own thread. Functions that change the interface (map, layers, panels) are run on the thread of
 * the window with UIInvoke, which waits until the window has done it.
 */

#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <memory>
#include <functional>
#include <thread>
#include <future>
#include <chrono>
#include <atomic>
#include <sstream>
#include "fhissues.h"
#include <iostream>

struct CommandEntry
{
    size_t id = 0;
    std::string source;                  // ui, console, script, system
    std::string command;
    std::vector<std::string> output;
    int state = 0;                       // 0 running, 1 done, 2 failed
    std::chrono::system_clock::time_point time = std::chrono::system_clock::now();
    double seconds = 0.0;
};

class CommandLog
{
    mutable std::mutex m_Mutex;
    std::deque<CommandEntry> m_Entries;
    size_t m_NextId = 1;
    std::atomic<size_t> m_Version{1};
    size_t m_MaxEntries = 2000;

    CommandEntry * FindLocked(size_t id)
    {
        for(auto it = m_Entries.rbegin(); it != m_Entries.rend(); ++it)
        {
            if(it->id == id)
            {
                return &(*it);
            }
        }
        return nullptr;
    }

public:
    static CommandLog & Get()
    {
        static CommandLog log;
        return log;
    }

    size_t Version() const { return m_Version; }

    size_t Add(const std::string & source, const std::string & command, int state = 0)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        CommandEntry e;
        e.id = m_NextId++;
        e.source = source;
        e.command = command;
        e.state = state;
        m_Entries.push_back(e);
        while(m_Entries.size() > m_MaxEntries)
        {
            m_Entries.pop_front();
        }
        m_Version++;
        return e.id;
    }

    void Output(size_t id, const std::string & line)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(CommandEntry * e = FindLocked(id))
        {
            if(e->output.size() < 5000)
            {
                e->output.push_back(line);
            }
            m_Version++;
        }
    }

    void Finish(size_t id, bool ok)
    {
        std::string source, command, detail;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            if(CommandEntry * e = FindLocked(id))
            {
                e->state = ok? 1 : 2;
                e->seconds = std::chrono::duration<double>(std::chrono::system_clock::now() - e->time).count();
                m_Version++;
                if(!ok)
                {
                    source = e->source;
                    command = e->command;
                    //the last lines of the output say what went wrong
                    size_t from = e->output.size() > 6? e->output.size() - 6 : 0;
                    for(size_t i = from; i < e->output.size(); i++) detail += (detail.empty()? "" : "\n") + e->output[i];
                }
            }
        }
        // a failed command is an issue of the session
        if(!ok)
        {
            std::string first = command.substr(0,command.find('\n'));
            if(first.size() > 160) first = first.substr(0,160) + "...";
            FHReportIssue(2,source.empty()? std::string("command") : source,first.empty()? std::string("A command failed") : "Failed: " + first,detail);
        }
    }

    // a message without a command (for example from the application)
    void Message(const std::string & source, const std::string & text)
    {
        size_t id = Add(source,"",1);
        Output(id,text);
    }

    std::vector<CommandEntry> Entries() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return std::vector<CommandEntry>(m_Entries.begin(),m_Entries.end());
    }

    // the commands (not the output) as a script, for example to repeat a session
    std::string History(bool ui_only = false) const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        std::ostringstream o;
        for(const CommandEntry & e : m_Entries)
        {
            if(e.command.empty() || (ui_only && e.source != "ui"))
            {
                continue;
            }
            o << e.command << "\n";
        }
        return o.str();
    }

    void Clear()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Entries.clear();
        m_Version++;
    }
};

inline CommandLog & GetCommandLog()
{
    return CommandLog::Get();
}

// a script that runs when the application has started (fh -run script.as): its output goes to the console as well,
// and the program closes when it is done (unless keep_open, -noquit) with exit code 0 when the script ended well and
// 1 when it failed. This makes feature tests of the application possible (ctest, label app).
struct FHStartupScript
{
    std::string path;
    bool keep_open = false;
};

inline FHStartupScript & GetStartupScript()
{
    static FHStartupScript s;
    return s;
}

// a link to a scenario of fastflood.org to open when the application has started (fh -open <link>, or the link as the
// argument, as the browser gives fasthazard://open?modelid=... to the program; see scenariolink.h, fhlinkhandler.h)
inline std::string & GetStartupLink()
{
    static std::string s;
    return s;
}

// what the window does with a link that comes while it runs (from another fh of this user, fhlinkforward.h; from the
// Android app or the page, app/fh/app.cpp): set by the window when it has started, called on its thread (UIOpenLink)
inline std::function<void(const std::string &)> & GetLinkReceiver()
{
    static std::function<void(const std::string &)> f;
    return f;
}

// the back of the device or the browser (the Android app, the page, app/fh/app.cpp): the interface closes what is open on
// top of the map. go: do it (true when something closed), else only whether something would. Set by the interface,
// called on the thread of the window
inline std::function<bool(bool go)> & GetBackReceiver()
{
    static std::function<bool(bool)> f;
    return f;
}

// which field of the sign-in has the keyboard in this frame, set by the interface while it has: the page of the web build
// then uses its own field for it, that the password manager of the phone knows (app/fh/app.cpp, wasm/app/touch.js)
enum class UISignInField { None, UserName, Password };
inline UISignInField & UIActiveSignInField()
{
    static UISignInField f = UISignInField::None;
    return f;
}

// --- running functions on the thread of the window ----------------------------------------------------------------------

class UIInvokeQueue
{
    std::mutex m_Mutex;
    std::deque<std::function<void()>> m_Queue;
    std::thread::id m_UIThread;
    bool m_HasUIThread = false;

public:
    static UIInvokeQueue & Get()
    {
        static UIInvokeQueue q;
        return q;
    }

    // called from the window thread once
    void SetUIThread()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_UIThread = std::this_thread::get_id();
        m_HasUIThread = true;
    }

    bool IsUIThread()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return !m_HasUIThread || m_UIThread == std::this_thread::get_id();
    }

    void Post(std::function<void()> f)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Queue.push_back(std::move(f));
    }

    // runs everything that was posted (from the window thread, every frame)
    void Process()
    {
        std::deque<std::function<void()>> q;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            q.swap(m_Queue);
        }
        for(auto & f : q)
        {
            // an action that fails does not stop the others; it is reported
            try
            {
                f();
            }catch(const std::exception & e)
            {
                std::cerr << "An action of the interface failed: " << e.what() << std::endl;
            }catch(...)
            {
                std::cerr << "An action of the interface failed" << std::endl;
            }
        }
    }
};

// runs f on the window thread and waits for it (directly when called from the window thread)
// returns false when the window did not run it in time (for example while it is closing)
inline bool UIInvoke(std::function<void()> f, double timeout_seconds = 30.0)
{
    UIInvokeQueue & q = UIInvokeQueue::Get();
    if(q.IsUIThread())
    {
        f();
        return true;
    }
    auto done = std::make_shared<std::promise<void>>();
    std::future<void> fut = done->get_future();
    q.Post([f, done]()
    {
        try
        {
            f();
        }catch(const std::exception & e)
        {
            std::cerr << "An action of the interface failed: " << e.what() << std::endl;
        }catch(...)
        {
            std::cerr << "An action of the interface failed" << std::endl;
        }
        done->set_value();
    });
    return fut.wait_for(std::chrono::duration<double>(timeout_seconds)) == std::future_status::ready;
}

// runs f on the window thread without waiting
inline void UIPost(std::function<void()> f)
{
    UIInvokeQueue & q = UIInvokeQueue::Get();
    q.Post(std::move(f));
}

// a link to a scenario for the window, from any thread: to its receiver, or kept for its start (GetStartupLink)
inline void UIOpenLink(const std::string & link)
{
    if(link.empty() || link.size() > 100000)
    {
        return;
    }
    UIPost([link]()
    {
        if(GetLinkReceiver()) GetLinkReceiver()(link);
        else GetStartupLink() = link;
    });
}

// quotes a text as a script string literal
inline std::string ScriptQuote(const std::string & s)
{
    std::string r = "\"";
    for(char c : s)
    {
        if(c == '"' || c == '\\')
        {
            r += '\\';
            r += c;
        }else if(c == '\n')
        {
            r += "\\n";
        }else if(c == '\r')
        {
        }else
        {
            r += c;
        }
    }
    return r + "\"";
}

#endif // UICOMMANDS_H
