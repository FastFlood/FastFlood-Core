// Where PROJ finds proj.db (declared in fhprojpaths.h).
#include "fhprojpaths.h"
#include "executablepath.h"
#include <filesystem>
#include <cstdlib>
#include <mutex>
#include <system_error>
#include <algorithm>
#include "proj.h"
#include "ogr_srs_api.h"

#ifndef FH_PROJ_BUILD_DIR
#define FH_PROJ_BUILD_DIR ""
#endif

namespace
{
bool HasDb(const std::string & dir)
{
    std::error_code ec;
    return !dir.empty() && std::filesystem::exists(std::filesystem::path(dir) / "proj.db",ec);
}

std::string Norm(const std::filesystem::path & p)
{
    std::error_code ec;
    std::filesystem::path c = std::filesystem::weakly_canonical(p,ec);
    return (ec? p : c).lexically_normal().string();
}

// whether PROJ makes EPSG:4326 with these search paths (none: its defaults)
bool Works(const std::vector<std::string> & dirs)
{
    PJ_CONTEXT * ctx = proj_context_create();
    if(ctx == nullptr) return false;
    std::vector<const char *> p;
    for(const std::string & d : dirs) p.push_back(d.c_str());
    if(!p.empty()) proj_context_set_search_paths(ctx,(int)(p.size()),p.data());
    PJ * crs = proj_create(ctx,"EPSG:4326");
    bool ok = crs != nullptr;
    if(crs) proj_destroy(crs);
    proj_context_destroy(ctx);
    return ok;
}
}

std::vector<std::string> FHProjCandidateFolders()
{
    std::vector<std::filesystem::path> c;
    std::string exe = getExecutableDirectory();
    if(!exe.empty())
    {
        std::filesystem::path e(exe);
        c.push_back(e);
        c.push_back(e / "proj");
        c.push_back(e / "data" / "proj");
        c.push_back(e / "share" / "proj");
        c.push_back(e / ".." / "share" / "proj");
        c.push_back(e / ".." / "Resources" / "proj");
        c.push_back(e / ".." / "Resources");
    }
    for(const char * env : {"PROJ_DATA","PROJ_LIB"})
    {
        const char * v = std::getenv(env);
        if(v == nullptr || *v == 0) continue;
        //(a list of folders: ; on Windows, : elsewhere)
#if defined(_WIN32)
        const char sep = ';';
#else
        const char sep = ':';
#endif
        std::string s = v;
        size_t a = 0;
        while(a <= s.size())
        {
            size_t b = s.find(sep,a);
            if(b == std::string::npos) b = s.size();
            if(b > a) c.push_back(s.substr(a,b - a));
            a = b + 1;
        }
    }
    if(std::string(FH_PROJ_BUILD_DIR).size() > 0) c.push_back(std::filesystem::path(FH_PROJ_BUILD_DIR));
    {
        std::error_code ec;
        std::filesystem::path cwd = std::filesystem::current_path(ec);
        if(!ec) c.push_back(cwd);
    }
#if !defined(_WIN32)
    c.push_back("/opt/homebrew/share/proj");
    c.push_back("/usr/local/share/proj");
    c.push_back("/usr/share/proj");
#endif
    std::vector<std::string> out;
    for(const std::filesystem::path & p : c)
    {
        std::string n = Norm(p);
        if(HasDb(n) && std::find(out.begin(),out.end(),n) == out.end()) out.push_back(n);
    }
    return out;
}

bool FHProjFolderWorks(const std::string & folder)
{
    return HasDb(folder) && Works({folder});
}

FHProjSetupResult FHProjSetup(bool force)
{
    static std::mutex m;
    static bool done = false;
    static FHProjSetupResult last;
    std::lock_guard<std::mutex> l(m);
    if(done && !force) return last;
    FHProjSetupResult r;
    std::string tried;
    for(const std::string & d : FHProjCandidateFolders())
    {
        if(Works({d}))
        {
            const char * p[2] = {d.c_str(),nullptr};
            proj_context_set_search_paths(PJ_DEFAULT_CTX,1,p);
            OSRSetPROJSearchPaths(p);
            r.ok = true;
            r.folder = d;
            break;
        }
        tried += "\n  " + d + ": a proj.db this PROJ (" + std::to_string(PROJ_VERSION_MAJOR) + "." + std::to_string(PROJ_VERSION_MINOR) + ") can not read (of another program or version)";
    }
    if(!r.ok)
    {
        //(no folder of ours: the defaults of PROJ, when they work)
        r.ok = Works({});
        if(!r.ok)
        {
            r.message = "PROJ can not find a proj.db it can read, so no coordinate system works (areas, reprojection, downloads). "
                        "Put the proj.db of the PROJ of this program next to it, or set PROJ_DATA to its folder." +
                        (tried.empty()? std::string("\n  No proj.db was found next to the program, in PROJ_DATA or PROJ_LIB, or in the working folder.") : tried);
        }else if(!tried.empty())
        {
            r.message = "Skipped (PROJ uses its own proj.db):" + tried;
        }
    }
    done = true;
    last = r;
    return r;
}
