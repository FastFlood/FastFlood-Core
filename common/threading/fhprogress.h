#ifndef FHPROGRESS_H
#define FHPROGRESS_H

/*
 * Work with a known progress that the interface shows while it runs (opening a file, building the display cache of a
 * large vector layer): a card with a bar and the time left, and a line under Running in the notifications.
 *  - FHProgressStart makes a task and lists it; the work sets its progress (0 to 1) and what it does, from any thread,
 *    and calls Finish when it is done (the task leaves the list),
 *  - a task can follow work that reports its progress elsewhere: poll is called by the window every frame,
 *  - the time left is the time so far times what is left over what is done, once some of the work is done.
 */

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class FHProgressTask
{
    mutable std::mutex m_Mutex;
    std::string m_Title;
    std::string m_Text;
    std::chrono::steady_clock::time_point m_Start = std::chrono::steady_clock::now();
    std::atomic<double> m_Progress{0.0};
    std::atomic<bool> m_Done{false};

public:
    explicit FHProgressTask(std::string title) : m_Title(std::move(title)) {}

    // called by the window every frame (thread of the window), for work that reports its progress elsewhere
    std::function<void(FHProgressTask &)> poll;

    std::string Title() const { std::lock_guard<std::mutex> l(m_Mutex); return m_Title; }
    std::string Text() const { std::lock_guard<std::mutex> l(m_Mutex); return m_Text; }
    void Say(const std::string & text) { std::lock_guard<std::mutex> l(m_Mutex); m_Text = text; }

    // a next stage with its own title and progress (the time left is counted from now)
    void Restart(const std::string & title)
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Title = title;
        m_Text.clear();
        m_Start = std::chrono::steady_clock::now();
        m_Progress = 0.0;
    }

    void Set(double p) { m_Progress = std::max(0.0,std::min(1.0,p)); }
    double Progress() const { return m_Progress.load(); }
    double Elapsed() const
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - m_Start).count();
    }
    // the seconds left (-1: not known yet, too little is done)
    double Remaining() const
    {
        double p = Progress(), t = Elapsed();
        if(p < 0.02 || t < 1.0) return -1.0;
        return t * (1.0 - p) / p;
    }

    void Finish() { m_Done = true; }
    bool Done() const { return m_Done.load(); }
};

class FHProgressTasks
{
    std::mutex m_Mutex;
    std::vector<std::shared_ptr<FHProgressTask>> m_Tasks;
public:
    static FHProgressTasks & Get()
    {
        static FHProgressTasks t;
        return t;
    }
    void Add(std::shared_ptr<FHProgressTask> t)
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Tasks.push_back(std::move(t));
    }
    // the tasks that run (the finished ones are taken off the list)
    std::vector<std::shared_ptr<FHProgressTask>> Active()
    {
        std::lock_guard<std::mutex> l(m_Mutex);
        m_Tasks.erase(std::remove_if(m_Tasks.begin(),m_Tasks.end(),[](const std::shared_ptr<FHProgressTask> & t){ return t->Done(); }),m_Tasks.end());
        return m_Tasks;
    }
};

inline std::shared_ptr<FHProgressTask> FHProgressStart(const std::string & title)
{
    auto t = std::make_shared<FHProgressTask>(title);
    FHProgressTasks::Get().Add(t);
    return t;
}

inline std::vector<std::shared_ptr<FHProgressTask>> FHProgressActive()
{
    return FHProgressTasks::Get().Active();
}

// "12 s", "2 min 10 s", "1 h 5 min"
inline std::string FHProgressTimeText(double seconds)
{
    long s = (long)(std::max(0.0,seconds) + 0.5);
    if(s < 60) return std::to_string(s) + " s";
    if(s < 3600) return std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s";
    return std::to_string(s / 3600) + " h " + std::to_string((s % 3600) / 60) + " min";
}

// "about 2 min 10 s left", "less than 5 s left", or "" when not known
inline std::string FHProgressLeftText(double seconds)
{
    if(seconds < 0.0) return "";
    if(seconds < 5.0) return "less than 5 s left";
    long s = (long)(seconds + 0.5);
    if(s < 60) return "about " + std::to_string(s) + " s left";
    if(s < 3600) return "about " + std::to_string(s / 60) + " min " + std::to_string(s % 60) + " s left";
    return "about " + std::to_string(s / 3600) + " h " + std::to_string((s % 3600) / 60) + " min left";
}

#endif // FHPROGRESS_H
