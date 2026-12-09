#ifndef SCRIPTMANAGER_H
#define SCRIPTMANAGER_H

#include "../common/defines.h"


#include <vector>
#include <string>
#include "memory"
#include "scriptengine.h"
#include "scriptbuilder.h"
#include "scripthelper.h"
#include "scriptpreprocessor.h"
#include "mutex"
#include "../io/ffio.h"
#include "extensions/datetime.h"
#include "extensions/scriptregistry.h"
#include "../external/angelscript/scriptarray.h"
//#include "extensions/scriptarrayhelpers.h"
#include "extensions/scriptmath.h"
#include "../external/angelscript/scriptfile/scriptfile.h"
#include "../external/angelscript/scriptfile/scriptfilesystem.h"
#include "../external/angelscript/scriptany/scriptany.h"
#include "../external/angelscript/scriptstdstring/scriptstdstring.h"
#include "../util/stringutil.h"
#include "extensions/scriptmap.h"
#include "extensions/scriptio.h"
#include "extensions/scriptboundingbox.h"
#include "extensions/scriptgeo.h"
#include "extensions/scriptui.h"
#include "extensions/scriptflowmodels.h"
#include "extensions/scriptalgebra.h"
#include "extensions/scriptsystem.h"
#include "workingdirectory.h"
#include "extensions/scriptthread.h"
#include "extensions/scriptgeoalgorithms.h"
#include "scriptmultithreading.h"
#include "extensions/scriptmodel.h"

#include "extensions/scriptvector.h"
#include "extensions/scriptfilenames.h"
#include "extensions/scriptstats.h"
#include "extensions/scriptfield3d.h"
#include "fhscriptcall.h"

inline std::mutex g_ScriptEngineMutex;
inline std::shared_ptr<ScriptEngine> g_ScriptEngine = nullptr;
inline int g_ScriptCounter;
inline std::mutex g_ScriptCounterMutex;


inline void IncrementScriptCounter()
{
    g_ScriptCounterMutex.lock();
    g_ScriptCounter ++;
    g_ScriptCounterMutex.unlock();
}

inline int GetScriptCounter()
{
    int ret = 0;
    g_ScriptCounterMutex.lock();
    ret = g_ScriptCounter;
    g_ScriptCounterMutex.unlock();
    return ret;
}
inline std::mutex g_logfunctionmutex;
inline std::unordered_map<std::thread::id,std::function<void(std::string)>> g_PrintCallbacks;

inline void AS_PRINT_STRING(std::string s)
{
    //get callback for logging based on thread id
    g_logfunctionmutex.lock();
    std::thread::id id = std::this_thread::get_id();
    if(g_PrintCallbacks.contains(id))
    {
        g_PrintCallbacks[id](s);
    }
    g_logfunctionmutex.unlock();
}

inline std::mutex g_wdmutex;
inline std::map<std::thread::id,std::string> AS_DIR_Org;
inline std::map<std::thread::id,std::string> AS_DIR;


inline void PrintHelp()
{
    AS_PRINT_STRING("Commands:");
    AS_PRINT_STRING(" addfunc [decl] - adds a user function");
    AS_PRINT_STRING(" addvar [decl]  - adds a user variable");
    AS_PRINT_STRING(" delfunc [name] - removes a user function");
    AS_PRINT_STRING(" delvar [name]  - removes a user variable");
    AS_PRINT_STRING(" exec [script]  - executes script statement and prints the result");
    AS_PRINT_STRING(" help           - this command");
    AS_PRINT_STRING(" listfuncs      - list functions");
    AS_PRINT_STRING(" listvars       - list variables");
}
//for some basic types here, the print functions

inline void grab(int v){    AS_PRINT_STRING(to_string<int>(v));      }
inline void grab(asUINT v){    AS_PRINT_STRING(to_string<unsigned int>(v));      }
inline void grab(bool v){    AS_PRINT_STRING(to_string<bool>(v));      }
inline void grab(float v){    AS_PRINT_STRING(to_string<float>(v));      }
inline void grab(double v){    AS_PRINT_STRING(to_string<double>(v));      }
inline void grab(const std::string &v){    AS_PRINT_STRING(v);      }
inline void grab(){ }
inline void print(const std::string &s){    AS_PRINT_STRING(s);      }
inline void print(const LSMVector3 &s){ AS_PRINT_STRING("("+to_string<double>(s.x)+"," + to_string<double>(s.y)+ "," + to_string<double>(s.z)+")"); }
inline void print(const double &s){    AS_PRINT_STRING(to_string<double>(s));      }
inline void print(const int &s){       AS_PRINT_STRING(to_string<int>(s));      }


inline void RegisterScriptLogging_Native(asIScriptEngine *engine)
{
    int r =engine->RegisterGlobalFunction("void _grab(bool)", FH_SCRIPT_FUNCTIONPR(grab, (bool), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void _grab(int)", FH_SCRIPT_FUNCTIONPR(grab, (int), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void _grab(uint)", FH_SCRIPT_FUNCTIONPR(grab, (asUINT), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void _grab(float)", FH_SCRIPT_FUNCTIONPR(grab, (float), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void _grab(double)", FH_SCRIPT_FUNCTIONPR(grab, (double), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void _grab()", FH_SCRIPT_FUNCTIONPR(grab, (void), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void _grab(const string &in)", FH_SCRIPT_FUNCTIONPR(grab, (const std::string&), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void Print(const string &in)", FH_SCRIPT_FUNCTIONPR(print, (const std::string&), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void Print(const double &in)", FH_SCRIPT_FUNCTIONPR(print, (const double&), void)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("void Print(const int &in)", FH_SCRIPT_FUNCTIONPR(print, (const int&), void)); assert(r >= 0);
    //r = engine->RegisterGlobalFunction("void Print(const vec3 &in)", asFUNCTIONPR(print, (const LSMVector3&), void), asCALL_CDECL); assert(r >= 0);
    r = engine->RegisterGlobalFunction("string ToString(float x)", FH_SCRIPT_FUNCTIONPR(to_string<float>, (float), std::string)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("string ToString(int x)", FH_SCRIPT_FUNCTIONPR(to_string<int>, (int), std::string)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("string ToString(bool x)", FH_SCRIPT_FUNCTIONPR(to_string<bool>, (bool), std::string)); assert(r >= 0);
    r = engine->RegisterGlobalFunction("string ToString(double x)", FH_SCRIPT_FUNCTIONPR(to_string<double>, (double), std::string)); assert(r >= 0);

}

// (natively, or through the generic wrappers of fhscriptcall.h where AngelScript has no native calls)
inline void RegisterScriptLogging(asIScriptEngine *engine)
{
    RegisterScriptLogging_Native(engine);
}

inline void SetASDefaultPath(std::string path, std::thread::id id, bool org = true)
{
    g_wdmutex.lock();
    AS_DIR[id] = path;
    AS_DIR_Org[id] = path;
    g_wdmutex.unlock();
}

void RegisterScriptShapes(asIScriptEngine *engine);

// the errors of registering functions and types with the engine (empty when every registration succeeded): a native
// registration left in a build without native calls (WebAssembly, FH_MAX_COMPATIBILITY), a declaration that does not
// parse, a name registered twice. The test ScriptPortability.EveryRegistrationSucceeds checks it.
inline std::vector<std::string> & ScriptRegistrationErrors()
{
    static std::vector<std::string> errors;
    return errors;
}
inline std::mutex & ScriptRegistrationErrorsMutex()
{
    static std::mutex m;
    return m;
}
inline void ScriptRegistrationMessage(const asSMessageInfo * msg, void *)
{
    if(msg != nullptr && msg->type == asMSGTYPE_ERROR)
    {
        std::lock_guard<std::mutex> l(ScriptRegistrationErrorsMutex());
        ScriptRegistrationErrors().push_back(std::string(msg->section != nullptr? msg->section : "") + ": " + (msg->message != nullptr? msg->message : ""));
    }
}

inline static std::shared_ptr<ScriptEngine> GetorInitGlobalScriptEngine()
{
    g_ScriptEngineMutex.lock();
    if(!g_ScriptEngine)
    {
        g_script_printfunc = AS_PRINT_STRING;
        asPrepareMultithread();

        g_ScriptEngine = std::shared_ptr<ScriptEngine>(asNEW(ScriptEngine)(),[](ScriptEngine*)
        {
            asUnprepareMultithread();
        });
        //(the errors of the registrations below are kept; a ScriptManager sets its own callback for compiling)
        g_ScriptEngine->SetMessageCallback(asFUNCTION(ScriptRegistrationMessage),nullptr,asCALL_CDECL);

        //register all of our stuff to the scripting engine


        //CORE functionality, available as generic calling conventions as well
        RegisterScriptMath(g_ScriptEngine.get());
        RegisterScriptArray(g_ScriptEngine.get(),true);
        RegisterScriptDateTime(g_ScriptEngine.get());
        RegisterStdString(g_ScriptEngine.get());
        RegisterStdStringUtils(g_ScriptEngine.get());
        RegisterScriptFileSystem(g_ScriptEngine.get());
        RegisterScriptFile(g_ScriptEngine.get());
        RegisterScriptAny(g_ScriptEngine.get());
        RegisterScriptSystem(g_ScriptEngine.get());


        //Logging
        RegisterScriptLogging(g_ScriptEngine.get());

        RegisterScriptThreading(g_ScriptEngine.get());

        //Our specific objects, algorithms and functions
        RegisterLinearAlgebraScripting(g_ScriptEngine.get());
        RegisterScriptGeometry(g_ScriptEngine.get());
        RegisterGeoProjectionToScriptEngine(g_ScriptEngine.get());
        RegisterScriptMap(g_ScriptEngine.get());
        RegisterScriptStats(g_ScriptEngine.get());
        RegisterScriptField3D(g_ScriptEngine.get());
        RegisterScriptShapes(g_ScriptEngine.get());
        RegisterScriptGeoAlgorithms(g_ScriptEngine.get());
        RegisterScriptFunctionsIO(g_ScriptEngine.get());
        RegisterScriptFileNames(g_ScriptEngine.get());

        RegisterScriptFlowModels(g_ScriptEngine.get());
        RegisterScriptModels(g_ScriptEngine.get());

        //the data catalog and the tools (every tool becomes a function, and every function above a tool in the toolbox)
        RegisterDefaultDataTypes();
        RegisterScriptRegistry(g_ScriptEngine.get());
        RegisterScriptFunctionTools(g_ScriptEngine.get());

        RegisterThreadScheduling(g_ScriptEngine.get());

    }
    g_ScriptEngineMutex.unlock();
    return g_ScriptEngine;
}

class Script
{
private:


public:

    std::string m_File;
    std::string m_Name;
    std::string m_Code;
    std::string m_HomeDir;
    std::string m_Context;

    bool error = false;
    bool is_singleline = false;
    bool is_preprocess = false;
    bool is_allowinclude = true;
    bool compiled = false;
    bool compiling = false;
    std::mutex m_CompileMutex;

    size_t id = 0;
    CScriptBuilder * scriptbuilder = nullptr;

    std::function<void(bool)> m_CallBackDone;
    std::function<void(asIScriptContext *)> m_CallBackLine;
    std::function<void(const asSMessageInfo *)> m_CallBackCompileError;
    std::function<void(asIScriptContext *)> m_CallBackException;
    std::function<void(std::string)> m_CallBackPrint;

    bool m_CallBackDoneSet = false;
    bool m_CallBackLineSet = false;
    bool m_CallBackCompileErrorSet = false;
    bool m_CallBackExceptionSet = false;
    bool m_CallBackPrintSet = false;

    std::thread::id m_this_id;



    inline void SetThreadId(std::thread::id id)
    {
        m_this_id = id;
    }

    inline void SetHomeDir(std::string f)
    {
        m_HomeDir = f;
    }
    inline void SetPreProcess(bool x)
    {
        is_preprocess = true;
    }
    inline void SetSingleLine(bool x)
    {
        is_singleline = x;
    }
    inline void SetExecutionContext(std::string f)
    {
        m_Context = f;
    }
    inline void SetFileOrigin(std::string f)
    {
        m_File = f;
    }
    inline void SetCode(std::string f)
    {
        m_Code = f;
    }
    template<typename _Callable, typename... _Args>
    inline void SetCallBackPrint(_Callable&& __f)//, _Args&&... __args)
    {
        m_CallBackPrint = __f;//std::bind(std::forward<_Callable>(__f),std::forward<_Args>(__args)...);
        m_CallBackPrintSet = true;
    }

    template<typename _Callable, typename... _Args>
    inline void SetCallBackDone(_Callable&& __f)//, _Args&&... __args)
    {
        m_CallBackDone = __f;//std::bind(std::forward<_Callable>(__f),std::forward<_Args>(__args)...);
        m_CallBackDoneSet = true;

    }

    template<typename _Callable, typename... _Args>
    inline void SetCallBackLine(_Callable&& __f)//, _Args&&... __args)
    {
        m_CallBackLine = __f;// std::bind(std::forward<_Callable>(__f),std::forward<_Args>(__args)...);
        m_CallBackLineSet = true;
    }

    template<typename _Callable, typename... _Args>
    inline void SetCallBackCompilerError(_Callable&& __f)//, _Args&&... __args)
    {
        m_CallBackCompileError = __f;// std::bind(std::forward<_Callable>(__f),std::forward<_Args>(__args)...);
        m_CallBackCompileErrorSet = true;
    }

    template<typename _Callable, typename... _Args>
    inline void SetCallBackException(_Callable&& __f)//, _Args&&... __args)
    {
        m_CallBackException = __f;// std::bind(std::forward<_Callable>(__f),std::forward<_Args>(__args)...);
        m_CallBackExceptionSet = true;
    }

    inline void OnCallBackLine(asIScriptContext *ctx)
    {
        if(m_CallBackLineSet)
        {
            m_CallBackLine(ctx);

        }
    }

    inline void OnCallBackException(asIScriptContext *ctx)
    {
        //(an exception that the script catches with try/catch is handled by the script: not an error of the run)
        if(ctx != nullptr && ctx->WillExceptionBeCaught())
        {
            return;
        }
        if(m_CallBackExceptionSet)
        {
            m_CallBackException(ctx);
        }
    }


    inline void OnCallBackCompileError(const asSMessageInfo *msg)
    {
        if(m_CallBackCompileErrorSet)
        {
            m_CallBackCompileError(msg);
        }

    }

    inline Script() {;}


};

class ScriptManager
{
    friend class Script;

private:

    std::shared_ptr<ScriptEngine> m_ScriptEngine;
    std::vector<Script> m_RunningScripts;

    std::vector<std::thread> m_Threads;

    bool m_IsCompiling =false;
    std::mutex m_CompileMutex;
    std::shared_ptr<Script> m_CurrentCompilation;

    size_t m_CompilationCount;

    std::mutex m_IsScriptRuningMutex;
    size_t m_IsScriptRunning =0;

public:
    ScriptManager();
    ~ScriptManager();

    std::shared_ptr<Script> LoadAndCompileFromString(std::string script, std::string path_script = "",bool is_singleline = false, bool preprocess = true, std::string wd = "",std::string context = "",std::function<void(const asSMessageInfo *)> = nullptr);
    std::shared_ptr<Script> LoadAndCompileFromFile(std::string file, std::string path_script = "",bool is_singleline = false, bool preprocess = true, std::string wd = "",std::string context = "");
    std::shared_ptr<Script> CompileScript_Generic(std::shared_ptr<Script> s);

    void RunCommand(std::string command);
    void RunScript(std::shared_ptr<Script> s, bool wait =false );
    void RunScriptMultiThreadedInvocation(std::shared_ptr<Script> s, bool wait =false, size_t invocations = 8 );
    void AbortAll();

    std::vector<std::tuple<std::string,std::string,std::string>> GetAllClassDefinitions()
    {
        std::vector<std::tuple<std::string,std::string,std::string>> ret;

        size_t count = m_ScriptEngine->GetObjectTypeCount();
        for(size_t i = 0; i < count; i++)
        {
            asITypeInfo * ti = m_ScriptEngine->GetObjectTypeByIndex(i);
            std::string name = std::string(ti->GetName());
            ret.push_back(std::tuple<std::string,std::string,std::string>(
                              name,
                              ti->GetNamespace(),
                              "Built in class"
                              ));
        }
        return ret;
    }

    std::vector<std::tuple<std::string,std::string,std::string>> GetAllFunctionDefinitions()
    {
        std::vector<std::tuple<std::string,std::string,std::string>> ret;
        for( int n = 0; n < (asUINT)m_ScriptEngine->GetGlobalFunctionCount(); n++ )
        {
            asIScriptFunction *func = m_ScriptEngine->GetGlobalFunctionByIndex(n);

            // Skip the functions that start with _ as these are not meant to be called explicitly by the user
            if( func->GetName()[0] != '_' )
            {
                ret.push_back(std::tuple<std::string,std::string,std::string>(
                                  func->GetName(),
                                  func->GetNamespace(),
                                  func->GetDeclaration()
                                  ));
            }

        }

        return ret;
    }

    std::vector<std::tuple<std::string,std::string,std::string>> GetAllVariableDefinitions()
    {

        return {};
    }

    std::vector<std::tuple<std::string,std::string,std::string>> GetAllDefinitions()
    {
        std::vector<std::tuple<std::string,std::string,std::string>> ret = MergeLists<std::tuple<std::string,std::string,std::string>>({GetAllFunctionDefinitions(),GetAllClassDefinitions()});
        return ret;

    }


    inline void ForwardMessageToCurrentComplilation(const asSMessageInfo *msg)
    {
        if(m_CurrentCompilation)
        {
            if(m_CurrentCompilation->m_CallBackCompileErrorSet)
            {
                m_CurrentCompilation->m_CallBackCompileError(msg);
            }
        }else
        {
            //(no script is compiled: a registration made later, of the interface or of a tool)
            ScriptRegistrationMessage(msg,nullptr);
        }
    }

    inline static int PragmaCallback(const std::string &pragmaText, CScriptBuilder &builder, void *userParam)
    {
        return 0;
    }

    inline static int IncludeIgnoreCallback(const char *include, const char *from, CScriptBuilder *builder, void *userParam)
    {

        return 0;
    }
    inline std::vector<std::string> GetGlobalFunctionNames()
    {
        std::vector<std::string> ret;

        std::vector<ScriptFunctionInfo> list = m_ScriptEngine->GetGlobalFunctionList();

        for(int i =0; i < list.size(); i++)
        {
            ret.push_back(list[i].Function->GetName());
        }
        return ret;
    }
    inline static int IncludeCallback(const char *include, const char *from, CScriptBuilder *builder, void *userParam)
    {

        FF_DEBUG("Include script: " + std::string(include) + " from: " + std::string(from));


        std::string path = from;
        size_t posOfSlash = path.find_last_of("/\\");
        if( posOfSlash != std::string::npos )
        {
            path.resize(posOfSlash+1);
        }
        else
        {

            path = "";
        }

        std::string includesn = std::string(include);

        // If the include is a relative path, then prepend the path of the originating script
        if( includesn.find_first_of("/\\") != 0 &&
            includesn.find_first_of(":") == std::string::npos )
        {
            includesn = path + std::string(include);

            if(DoesFileExist(includesn))
            {
                includesn = path + std::string(include);
            }else
            {
                includesn = path + std::string(include);

            }
        }

        if(DoesFileExist(includesn))
        {

            FF_DEBUG("Include additional script: " + includesn);
            builder->AddSectionFromFile(includesn.c_str());
        }else
        {

        }

        return 0;
    }



};

#endif //SCRIPTMANAGER_H
