#ifndef FF_PREPTASKS_H
#define FF_PREPTASKS_H

#include <thread>
#include <vector>
#include <functional>

/*
 * @brief
 * A group of threads for independent parts of a model setup. Join waits for all of them. The destructor joins as well, so
 * leaving a function early (for example after an error) never leaves a running thread behind (a std::thread that is still
 * joinable when it is destroyed ends the program).
 */
class FFTaskGroup
{
public:
    FFTaskGroup() = default;
    FFTaskGroup(const FFTaskGroup &) = delete;
    FFTaskGroup & operator=(const FFTaskGroup &) = delete;
    inline ~FFTaskGroup()
    {
        Join();
    }
    //start f in its own thread (the return value of f is ignored)
    template<typename F>
    inline void Run(F && f)
    {
        m_Threads.push_back(std::thread(std::forward<F>(f)));
    }
    inline void Join()
    {
        for(size_t i = 0; i < m_Threads.size(); i++)
        {
            if(m_Threads[i].joinable())
            {
                m_Threads[i].join();
            }
        }
        m_Threads.clear();
    }
    inline size_t Size() const
    {
        return m_Threads.size();
    }
private:
    std::vector<std::thread> m_Threads;
};

#endif // FF_PREPTASKS_H
