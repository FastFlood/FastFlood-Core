/*
 * fhscript: runs one script of FastHazard (AngelScript, .as) without a window and quits, for batch work, servers and
 * the tests. Everything a script can do in the application that does not need the map: the tools, the hazard models,
 * the data catalog, maps, shapes, tables and files. The working folder is the folder it is started in (as any command
 * line tool), or -wd. The exit code is 0 when the script ended well, 1 when it did not compile or failed (an exception,
 * an Assert), 2 for wrong options.
 *
 *   fhscript script.as [-wd folder] [-cores N] [-key KEY | -login user password] [-runs folder] [-programs folder]
 *            [-quiet] [-verbose]
 */

#include "../../common/defines.h"
#include "../../common/version.h"
#include "../../util/platform/crashhandler.h"
#include <curl/curl.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include "proj.h"
#include "omp.h"
#include "cl/clargparser.h"
#include "../../util/platform/executablepath.h"
#include "../../io/iogdal.h"
#include "../../io/datasetio.h"
#include "../../util/session.h"
#include "../../common/registry/clitools.h"
#include "../../common/threading/background.h"
#include "scriptmanager.h"
#include "../glbuiscript.h"
#include "../fh/hazardmodels.h"
#if FF_HAS_MODEL
#include "../../model/fullflood/fullfloodsimulation.h"
#endif

namespace
{

// a stream that drops what is written (-quiet: the messages of the tools and models)
struct FHNullBuffer : public std::streambuf
{
    int overflow(int c) override { return c; }
};

void Options(ArgParser & p)
{
    p.AddOption("help","Prints the options",0,{},{},false);
    p.AddOption("version","Prints the version",0,{},{},false);
    p.AddOption("script","The script to run (also the first argument without an option)",1,{"STRING"},{"The script file (.as)"},false);
    p.AddOption("wd","The working folder of the script (relative file names; default: the folder fhscript is started in)",1,{"STRING"},{"A folder"},false);
    p.AddOption("cores","The number of threads of the tools and models (default: all cores)",1,{"INT"},{"The number of threads"},false);
    p.AddOption("key","The key of the account (the data and the hazard models)",1,{"STRING"},{"The key"},false);
    p.AddOption("token","A data token (instead of the one of the key)",1,{"STRING"},{"The token"},false);
    p.AddOption("login","Signs in with the user name (or e-mail) and password of the account",2,{"STRING","STRING"},{"The user name","The password"},false);
    p.AddOption("runs","The folder of the runs of the hazard models",1,{"STRING"},{"A folder"},false);
    p.AddOption("programs","The folder of the programs of the hazard models (default: next to fhscript)",1,{"STRING"},{"A folder"},false);
    p.AddOption("quiet","Only the output of the script (no messages of fhscript)",0,{},{},false);
    p.AddOption("verbose","Also the messages of the tools and models",0,{},{},false);
}

}

int main(int argc, const char ** argv)
{
    FHInstallCrashHandler("fhscript");
    curl_global_init(CURL_GLOBAL_DEFAULT);

    //the output of the script on the standard output, alone: the messages of the tools and models (written to
    //std::cout) go to the standard error, or nowhere with -quiet
    std::ostream script_out(std::cout.rdbuf());
    static FHNullBuffer null_buffer;
    bool quiet = false;
    for(int i = 1; i < argc; i++) if(std::string(argv[i]) == "-quiet") quiet = true;
    std::cout.rdbuf(quiet? (std::streambuf *)(&null_buffer) : std::cerr.rdbuf());

    //(the script may be the first argument, without -script)
    std::vector<const char *> args(argv,argv + argc);
    std::string script;
    if(argc > 1 && argv[1][0] != '-')
    {
        script = argv[1];
        args.erase(args.begin() + 1);
    }
    ArgParser p;
    Options(p);
    if(p.Parse((int)(args.size()),args.data()) < 0)
    {
        std::cerr << "fhscript: " << ff_error << " (fhscript -help for the options)" << std::endl;
        return 2;
    }
    if(p.IsArgSet("version"))
    {
        script_out << "fhscript " << FASTHAZARD_VERSION_STRING << ", " << __DATE__ << std::endl;
        return 0;
    }
    if(p.IsArgSet("help") || (script.empty() && !p.IsArgSet("script")))
    {
        std::cout.rdbuf(script_out.rdbuf());
        std::cout << "fhscript: runs a script of FastHazard without a window and quits" << std::endl;
        std::cout << "  fhscript script.as [options]" << std::endl;
        p.PrintOptions(false);
        return p.IsArgSet("help")? 0 : 2;
    }
    if(script.empty()) script = p.GetValue("script",0);
    g_doprint_debug = p.IsArgSet("verbose");
    auto say = [&](const std::string & s) { if(!quiet) std::cerr << "[fhscript] " << s << std::endl; };

    std::error_code ec;
    std::filesystem::path sp = std::filesystem::absolute(script,ec);
    if(!std::filesystem::is_regular_file(sp,ec))
    {
        std::cerr << "fhscript: no script " << script << std::endl;
        return 2;
    }
    std::string wd = p.IsArgSet("wd")? std::filesystem::absolute(p.GetValue("wd",0),ec).string() : std::filesystem::current_path(ec).string();
    if(!std::filesystem::is_directory(wd,ec))
    {
        std::cerr << "fhscript: no folder " << wd << std::endl;
        return 2;
    }

    //threads
    int cores = p.IsArgSet("cores")? std::max(1,p.GetValueI("cores",0)) : (int)(std::max(1u,std::thread::hardware_concurrency()));
#if FF_HAS_OMP
    omp_set_dynamic(0);
    omp_set_num_threads(cores);
#endif
    GetCommandLineSettings().cores = p.IsArgSet("cores")? cores : 0;

    //PROJ and GDAL: the data next to the program, then the working folder
    std::string exe = getExecutableDirectory();
    const char * paths[2] = {exe.c_str(),wd.c_str()};
    if(std::getenv("PROJ_DATA") == nullptr && std::getenv("PROJ_LIB") == nullptr)
    {
        proj_context_set_search_paths(PJ_DEFAULT_CTX,2,paths);
    }
    PreInitializeGDAL(exe);
    InitializeGDAL();

    //the account: a key, or signing in
    if(p.IsArgSet("key"))
    {
        std::string key = p.GetValue("key",0);
        GetCommandLineSettings().key = key;
        GetSessionManager().UseKey(key);
        say("using the key");
    }
    if(p.IsArgSet("token"))
    {
        GetCommandLineSettings().token = p.GetValue("token",0);
    }
    if(p.IsArgSet("login"))
    {
        std::string err;
        if(!GetSessionManager().SignIn(p.GetValue("login",0),p.GetValue("login",1),false,err))
        {
            std::cerr << "fhscript: signing in failed: " << err << std::endl;
            return 1;
        }
        say("signed in");
    }
    if(p.IsArgSet("runs")) GetCommandLineSettings().run_dir = std::filesystem::absolute(p.GetValue("runs",0),ec).string();
    if(p.IsArgSet("programs")) GetCommandLineSettings().program_dir = std::filesystem::absolute(p.GetValue("programs",0),ec).string();

    //the same functions and tools as in the application (those of the map do nothing without it)
    RegisterDefaultDataTypes();
    RegisterHazardModelTools();
#if FF_HAS_MODEL
    RegisterFullFloodSimulation();
#endif
    RegisterUIToScriptEngine(GetorInitGlobalScriptEngine().get());

    //compile
    std::ifstream f(sp,std::ios::binary);
    std::stringstream code;
    code << f.rdbuf();
    say("running " + sp.string() + " in " + wd + " with " + std::to_string(cores) + " threads");
    auto t0 = std::chrono::steady_clock::now();
    static ScriptManager manager;
    std::mutex mtx;
    std::string errors;
    std::shared_ptr<Script> s = manager.LoadAndCompileFromString(code.str(),sp.string(),false,true,wd,"fhscript",[&](const asSMessageInfo * msg)
    {
        std::lock_guard<std::mutex> l(mtx);
        if(msg->type == asMSGTYPE_ERROR || msg->type == asMSGTYPE_WARNING)
        {
            std::cerr << (msg->type == asMSGTYPE_ERROR? "error" : "warning") << " (line " << msg->row << "): " << msg->message << std::endl;
        }
    });
    if(!s || !s->compiled || s->error)
    {
        std::cerr << "fhscript: the script did not compile" << std::endl;
        GeneralSettingsManager::getInstance().Flush();
        std::_Exit(1);
    }
    //run, the output to the console
    std::atomic<bool> ok{false}, exception{false};
    s->SetCallBackPrint([&](std::string t) { std::lock_guard<std::mutex> l(mtx); script_out << t << std::endl; });
    s->SetCallBackDone([&](bool b) { ok = b; });
    s->SetCallBackException([&](asIScriptContext * c)
    {
        exception = true;
        std::lock_guard<std::mutex> l(mtx);
        if(c != nullptr && c->GetExceptionString() != nullptr)
        {
            std::cerr << "exception (line " << c->GetExceptionLineNumber() << "): " << c->GetExceptionString() << std::endl;
        }
    });
    manager.RunScript(s,true);
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    bool good = ok && !exception;
    char took[64];
    std::snprintf(took,sizeof(took),"%.1f s",sec);
    say(std::string(good? "done" : "failed") + " in " + took);
    //(what runs in the background stops, the settings are kept; the threads of downloads would keep the process)
    GetToolRunManager().CancelAll();
    FHBackgroundStop(0.5);
    GeneralSettingsManager::getInstance().Flush();
    script_out.flush();
    std::cout.flush();
    std::cerr.flush();
    std::fflush(nullptr);
    std::_Exit(good? 0 : 1);
}
