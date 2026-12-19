// The programs of the browser: runs of the models module in workers (processrunweb.h, wasm/app/models.js)
#if defined(__EMSCRIPTEN__)

#include "processrunweb.h"
#include "fhplatform.h"

#include <emscripten.h>
#include <emscripten/threading.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <map>
#include <memory>
#include <mutex>

namespace
{

struct WebProcess
{
    std::deque<std::string> lines;
    bool ended = false;
    int exit_code = -1;
    std::string error;
};

std::mutex g_mutex;
std::condition_variable g_changed;
std::map<int,std::shared_ptr<WebProcess>> g_runs;
int g_next = 1;

std::shared_ptr<WebProcess> Find(int id)
{
    auto it = g_runs.find(id);
    return it == g_runs.end()? nullptr : it->second;
}


}

// the page passes the output of a run (lines, separated by new lines) and its end; on the thread of the page
extern "C" EMSCRIPTEN_KEEPALIVE void fh_webprocess_output(int id, const char * text)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::shared_ptr<WebProcess> p = Find(id);
    if(!p || text == nullptr)
    {
        return;
    }
    std::string t(text), line;
    for(char c : t)
    {
        if(c == '\n')
        {
            p->lines.push_back(line);
            line.clear();
        }else
        {
            line += c;
        }
    }
    if(!line.empty())
    {
        p->lines.push_back(line);
    }
    g_changed.notify_all();
}

extern "C" EMSCRIPTEN_KEEPALIVE void fh_webprocess_end(int id, int exit_code, const char * error)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    std::shared_ptr<WebProcess> p = Find(id);
    if(!p)
    {
        return;
    }
    p->ended = true;
    p->exit_code = exit_code;
    p->error = error? std::string(error) : std::string();
    g_changed.notify_all();
}

int FHWebProcessStart(const std::string & program, const std::vector<std::string> & args, const std::string & dir,
                      std::string & error)
{
    if(!fhplatform::Caps().run_models)
    {
        error = "The hazard models are not part of this page (the models module, fasthazard_models.js, is missing)";
        return -1;
    }
    int id;
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        id = g_next++;
        g_runs[id] = std::make_shared<WebProcess>();
    }
    const std::string list = nlohmann::json(args).dump();
    // (on the thread of the page, which hands it to a worker and returns at once; the strings live until it returns)
    int ok = MAIN_THREAD_EM_ASM_INT({
        try {
            if (typeof fhModels === 'undefined') return 0;
            fhModels.start($0, UTF8ToString($1), JSON.parse(UTF8ToString($2)), UTF8ToString($3));
            return 1;
        } catch (e) { console.error('the model could not start: ' + e); return 0; }
    },id,program.c_str(),list.c_str(),dir.c_str());
    if(!ok)
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        g_runs.erase(id);
        error = "The page could not start the model (wasm/app/models.js)";
        return -1;
    }
    return id;
}

bool FHWebProcessWait(int id, int timeout_ms, std::vector<std::string> & lines, int & exit_code, std::string & error)
{
    std::unique_lock<std::mutex> lock(g_mutex);
    std::shared_ptr<WebProcess> p = Find(id);
    if(!p)
    {
        exit_code = -1;
        error = "no such run";
        return true;
    }
    if(p->lines.empty() && !p->ended)
    {
        g_changed.wait_for(lock,std::chrono::milliseconds(timeout_ms),[&p](){ return !p->lines.empty() || p->ended; });
    }
    while(!p->lines.empty())
    {
        lines.push_back(std::move(p->lines.front()));
        p->lines.pop_front();
    }
    if(p->ended)
    {
        exit_code = p->exit_code;
        error = p->error;
        return true;
    }
    return false;
}

void FHWebProcessKill(int id)
{
    MAIN_THREAD_EM_ASM({ if (typeof fhModels !== 'undefined') fhModels.kill($0); },id);
}

void FHWebProcessRelease(int id)
{
    std::lock_guard<std::mutex> lock(g_mutex);
    g_runs.erase(id);
}

#endif
