#ifndef FHISSUES_H
#define FHISSUES_H

/*
 * The problems of a session in one place: errors and warnings of tools, runs, scripts, data, online layers and the
 * interface itself (an exception while drawing is caught, reported here and the interface goes on), and the crash
 * report of an earlier session. The Issues window lists them; Copy report gives all of them with the version and system
 * as text for a bug report.
 * Thread safe: anything may add an issue.
 */

#include <string>
#include <vector>
#include <deque>
#include <mutex>
#include <atomic>
#include <ctime>
#include <sstream>

struct FHIssue
{
    std::time_t time = 0;
    int level = 2;                 // 1 warning, 2 error, 3 crash
    std::string source;            // tool, run, script, data, web, interface, crash
    std::string title;
    std::string detail;
    std::string file;              // a report or log that belongs to it
    int count = 1;                 // the same issue again
    uint64_t seq = 0;              // when it was added or happened again (increasing)
    bool seen = false;
};

class FHIssues
{
public:
    static FHIssues & Get()
    {
        static FHIssues i;
        return i;
    }

    void Add(int level, const std::string & source, const std::string & title, const std::string & detail = "", const std::string & file = "")
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        //the same issue again (for example every frame): counted, not repeated
        for(auto it = m_Issues.rbegin(); it != m_Issues.rend() && it - m_Issues.rbegin() < 20; ++it)
        {
            if(it->title == title && it->detail == detail && it->source == source)
            {
                it->count++;
                it->seq = ++m_Seq;
                it->time = std::time(nullptr);
                it->seen = false;
                m_Version++;
                return;
            }
        }
        FHIssue i;
        i.time = std::time(nullptr);
        i.level = level;
        i.source = source;
        i.title = title.size() > 400? title.substr(0,400) + "..." : title;
        i.detail = detail.size() > 8000? detail.substr(0,8000) + "..." : detail;
        i.file = file;
        i.seq = ++m_Seq;
        m_Issues.push_back(i);
        while(m_Issues.size() > 500)
        {
            m_Issues.pop_front();
        }
        m_Version++;
    }

    std::vector<FHIssue> List() const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return std::vector<FHIssue>(m_Issues.begin(),m_Issues.end());
    }

    // the number of errors and of warnings not yet looked at
    void Unseen(int & errors, int & warnings) const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        errors = warnings = 0;
        for(const FHIssue & i : m_Issues)
        {
            if(i.seen) continue;
            if(i.level >= 2) errors++; else warnings++;
        }
    }

    void MarkSeen()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(FHIssue & i : m_Issues) i.seen = true;
        m_Version++;
    }

    void Clear()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Issues.clear();
        m_Version++;
    }

    size_t Version() const { return m_Version; }

    // everything as text, for a bug report (header: version, system and so on)
    std::string Report(const std::string & header) const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        std::ostringstream o;
        o << header << "\n";
        o << m_Issues.size() << " issue(s)\n\n";
        for(const FHIssue & i : m_Issues)
        {
            char t[32];
            std::tm tmv{};
#ifdef _WIN32
            localtime_s(&tmv,&i.time);
#else
            localtime_r(&i.time,&tmv);
#endif
            std::strftime(t,sizeof(t),"%Y-%m-%d %H:%M:%S",&tmv);
            o << "[" << t << "] " << (i.level >= 3? "CRASH" : (i.level == 2? "ERROR" : "WARNING")) << " (" << i.source << ") " << i.title;
            if(i.count > 1) o << "  (x" << i.count << ")";
            o << "\n";
            if(!i.detail.empty()) o << "    " << i.detail << "\n";
            if(!i.file.empty()) o << "    file: " << i.file << "\n";
        }
        return o.str();
    }

private:
    mutable std::mutex m_Mutex;
    std::deque<FHIssue> m_Issues;
    std::atomic<size_t> m_Version{1};
    uint64_t m_Seq = 0;
};

inline void FHReportIssue(int level, const std::string & source, const std::string & title, const std::string & detail = "", const std::string & file = "")
{
    FHIssues::Get().Add(level,source,title,detail,file);
}

#endif // FHISSUES_H
