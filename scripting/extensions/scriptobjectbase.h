#ifndef SCRIPTOBJECTBASE_H
#define SCRIPTOBJECTBASE_H

#include <atomic>



class ScriptObjectBase
{
private:

    std::atomic<size_t> m_RefCount = 0;

public:

    inline void AddRef()
    {
        m_RefCount = m_RefCount + 1;
    }

    inline void ReleaseRef()
    {
        m_RefCount = m_RefCount -1;
        if(m_RefCount <= 0)
        {
            delete this;
        }
    }

};

#endif // SCRIPTOBJECTBASE_H
