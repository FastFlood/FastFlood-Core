#ifndef WORKINGDIRECTORY_H
#define WORKINGDIRECTORY_H

#include "string"
#include <mutex>
#include <map>
#include <thread>
#include "../util/platform/pathutils.h"

inline std::mutex g_ScriptWDMutex;
inline std::map<std::thread::id,std::string> g_ScriptWDs;
inline std::map<std::thread::id,std::string> g_ScriptWDsOrg;
inline std::string g_ScriptDefaultWD;
inline void SetDefaultWorkingDir(std::string wd)
{
    wd = wd + PathUtils::GetPathSeperator();
    std::lock_guard l(g_ScriptWDMutex);
    g_ScriptDefaultWD = wd;

}
inline void RestoreWorkingDir()
{
    std::string ret;
    std::lock_guard l(g_ScriptWDMutex);
    if(!g_ScriptWDsOrg.contains(std::this_thread::get_id()))
    {
        g_ScriptWDs[std::this_thread::get_id()] = g_ScriptDefaultWD;
    }else
    {
        g_ScriptWDs[std::this_thread::get_id()] = g_ScriptWDsOrg[std::this_thread::get_id()];
    }
}
inline void SetWorkingDir(std::string wd)
{
    wd = wd + PathUtils::GetPathSeperator();
    std::lock_guard l(g_ScriptWDMutex);
    g_ScriptWDs[std::this_thread::get_id()] =wd;
}
inline std::string GetWorkingDir(){


    std::string ret;
    std::lock_guard l(g_ScriptWDMutex);
    if(!g_ScriptWDs.contains(std::this_thread::get_id()))
    {
        return g_ScriptDefaultWD;
    }else
    {
        return g_ScriptWDs[std::this_thread::get_id()];
    }
}

#endif // WORKINGDIRECTORY_H
