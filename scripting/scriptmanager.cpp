
#if FF_HAS_SCRIPT

#include "scriptmanager.h"
#include "scriptengine.h"
#include "../common/defines.h"
#include "../io/ffio.h"
#include "thread"
static void TranslateException(asIScriptContext *ctx, void* /*userParam*/)
{
  try
  {
    // Retrow the original exception so we can catch it again
    throw;
  }
  catch( std::exception &e )
  {
    // the message of the exception is the error of the script (with its line)
    if(ctx != nullptr)
    {
        ctx->SetException(e.what());
    }
  }
  catch(const std::string & m)
  {
    if(ctx != nullptr)
    {
        ctx->SetException(m.c_str());
    }
  }
  catch(const char * m)
  {
    if(ctx != nullptr && m != nullptr)
    {
        ctx->SetException(m);
    }
  }
  catch(...)
  {
        if(ctx != nullptr)
        {
            ctx->SetException("An error in a function of the program (no details given)");
        }

    // The callback must not allow any exception to be thrown, but it is not necessary
    // to explicitly set an exception string if the default exception string is sufficient
  }
}


void MessageCallbackAS(const asSMessageInfo *msg, void *param)
{

    ScriptManager * sm = static_cast<ScriptManager *>(param);
    sm->ForwardMessageToCurrentComplilation(msg);

}


void ExecString(asIScriptEngine *engine, std::string &arg)
{
    std::string script;

    // Wrap the expression in with a call to _grab, which allow us to print the resulting value
    script = "_grab(" + arg + ")";

    // TODO: Add a time out to the script, so that never ending scripts doesn't freeze the application


    int r = ExecuteString(engine, script.c_str(), engine->GetModule("console"));
    if( r < 0 )
    {
        FF_ERROR("Invalid script statement. ");
    }
    else if( r == asEXECUTION_EXCEPTION )
    {
        FF_ERROR("A script exception was raised.");
    }
}



void AddVariable(asIScriptEngine *engine, std::string &arg)
{
    asIScriptModule *mod = engine->GetModule("console", asGM_CREATE_IF_NOT_EXISTS);

    // Add a semi-colon to end the statement (if not already there)
    if( arg.length() > 0 && arg[arg.length()-1] != ';' )
        arg += ";";

    int r = mod->CompileGlobalVar("addvar", arg.c_str(), 0);
    if( r < 0 )
    {
        // TODO: Add better description of error (invalid declaration, name conflict, etc)
        FF_ERROR("Failed to add variable. ");
    }
    else
    {
        FF_ERROR("Variable added. ");
    }
}

void DeleteVariable(asIScriptEngine *engine, std::string &arg)
{
    asIScriptModule *mod = engine->GetModule("console");
    if( mod == 0 || mod->GetGlobalVarCount() == 0 )
    {
        FF_ERROR("No variables have been added. ");
        return;
    }

    // trim the std::string to find the variable name
    size_t p1 = arg.find_first_not_of(" \n\r\t");
    if( p1 != std::string::npos )
        arg = arg.substr(p1, -1);
    size_t p2 = arg.find_last_not_of(" \n\r\t");
    if( p2 != std::string::npos )
        arg = arg.substr(0, p2+1);

    int index = mod->GetGlobalVarIndexByName(arg.c_str());
    if( index >= 0 )
    {
        mod->RemoveGlobalVar(index);
        FF_ERROR("Variable removed. ");
    }
    else
        FF_ERROR("No such variable. ");
}

void AddFunction(asIScriptEngine *engine, std::string &arg)
{
    asIScriptModule *mod = engine->GetModule("console", asGM_CREATE_IF_NOT_EXISTS);

    asIScriptFunction *func = 0;
    int r = mod->CompileFunction("addfunc", arg.c_str(), 0, asCOMP_ADD_TO_MODULE, &func);
    if( r < 0 )
    {
        // TODO: Add better description of error (invalid declaration, name conflict, etc)
        FF_ERROR("Failed to add function. ");
    }
    else
    {
        // The script engine supports function overloads, but to simplify the
        // console we'll disallow multiple functions with the same name.
        // We know the function was added, so if GetFunctionByName() fails it is
        // because there already was another function with the same name.
        if( mod->GetFunctionByName(func->GetName()) == 0 )
        {
            mod->RemoveFunction(func);
            FF_ERROR("Another function with that name already exists.");
        }
        else
            FF_ERROR("Function added. ");
    }

    // We must release the function object
    if( func )
        func->Release();
}

void DeleteFunction(asIScriptEngine *engine, std::string &arg)
{
    asIScriptModule *mod = engine->GetModule("console");
    if( mod == 0 || mod->GetFunctionCount() == 0 )
    {
        FF_ERROR("No functions have been added. ");
        return;
    }

    // trim the std::string to find the variable name
    size_t p1 = arg.find_first_not_of(" \n\r\t");
    if( p1 != std::string::npos )
        arg = arg.substr(p1, -1);
    size_t p2 = arg.find_last_not_of(" \n\r\t");
    if( p2 != std::string::npos )
        arg = arg.substr(0, p2+1);

    asIScriptFunction *func = mod->GetFunctionByName(arg.c_str());
    if( func )
    {
        mod->RemoveFunction(func);
        FF_ERROR("Function removed. ");
    }
    else
    {
        FF_ERROR("No such function. ");
    }

    // Since functions can be recursive, we'll call the garbage
    // collector to make sure the object is really freed
    engine->GarbageCollect();
}

void ListVariables(asIScriptEngine *engine)
{
    asUINT n;

    // List the application registered variables
    FF_DEBUG("Application variables:");
    for( n = 0; n < (asUINT)engine->GetGlobalPropertyCount(); n++ )
    {
        const char *name;
        int typeId;
        bool isConst;
        engine->GetGlobalPropertyByIndex(n, &name, 0, &typeId, &isConst);
        std::string decl = isConst ? " const " : " ";
        decl += engine->GetTypeDeclaration(typeId);
        decl += " ";
        decl += name;
        //decl << std::endl;
    }

    // List the user variables in the module
    asIScriptModule *mod = engine->GetModule("console");
    if( mod )
    {
        FF_DEBUG("User variables:");
        for( n = 0; n < (asUINT)mod->GetGlobalVarCount(); n++ )
        {
            FF_DEBUG(std::string(" ") +mod->GetGlobalVarDeclaration(n));
        }
    }
}

void ListFunctions(asIScriptEngine *engine)
{
    asUINT n;

    // List the application registered functions
    FF_DEBUG("Application functions:");
    for( n = 0; n < (asUINT)engine->GetGlobalFunctionCount(); n++ )
    {
        asIScriptFunction *func = engine->GetGlobalFunctionByIndex(n);

        // Skip the functions that start with _ as these are not meant to be called explicitly by the user
        if( func->GetName()[0] != '_' )
            FF_DEBUG(std::string(" ")+func->GetDeclaration());
    }

    // List the user functions in the module
    asIScriptModule *mod = engine->GetModule("console");
    if( mod )
    {

        FF_DEBUG("User functions:");
        for( n = 0; n < (asUINT)mod->GetFunctionCount(); n++ )
        {
            asIScriptFunction *func = mod->GetFunctionByIndex(n);
            FF_DEBUG(func->GetDeclaration());
        }
    }
}

ScriptManager::ScriptManager()
{
    //register the angelscript engine
    m_ScriptEngine = GetorInitGlobalScriptEngine();

    // Register the callback with the engine
    m_ScriptEngine->SetTranslateAppExceptionCallback(asFUNCTION(TranslateException), 0, asCALL_CDECL);


    // Tell the engine to output any error messages to printf
    m_ScriptEngine->SetMessageCallback(asFUNCTION(MessageCallbackAS), this, asCALL_CDECL);


}
ScriptManager::~ScriptManager()
{
    //scripts that still run are not waited for (a thread that is destroyed while it can be joined ends the program)
    for(std::thread & t : m_Threads)
    {
        if(t.joinable())
        {
            t.detach();
        }
    }
}
void ScriptManager::AbortAll()
{


}



void ScriptManager::RunScript(std::shared_ptr<Script> s, bool wait)
{
    std::thread thread([this,s]()
    {
        asIScriptContext *ctx = m_ScriptEngine->CreateContext();
        asIScriptFunction *func = s->scriptbuilder->GetModule()->GetFunctionByDecl("void main()");
        ctx->Prepare(func);
        SetASDefaultPath(s->m_HomeDir,std::this_thread::get_id());

        ctx->SetLineCallback( asMETHODPR(Script, OnCallBackLine, (asIScriptContext*), void),(s.get()),asCALL_THISCALL);

        ctx->SetExceptionCallback( asMETHODPR(Script, OnCallBackException, (asIScriptContext*), void),(s.get()),asCALL_THISCALL);

        //set indicator that we are running
        this->m_IsScriptRuningMutex.lock();
        this->m_IsScriptRunning +=1;
        this->m_IsScriptRuningMutex.unlock();

        std::thread::id id = std::this_thread::get_id();
        s->SetThreadId(id);

        SetWorkingDir(s->m_HomeDir);

        g_logfunctionmutex.lock();
        g_PrintCallbacks[id] = s->m_CallBackPrint;
        g_logfunctionmutex.unlock();

        try
        {

            IncrementScriptCounter();

            int r = ctx->Execute();

            if( r == asEXECUTION_FINISHED )
            {
                if(s->m_CallBackDoneSet) { s->m_CallBackDone(true); }
            }else
            {
                if(s->m_CallBackDoneSet) { s->m_CallBackDone(false); }
            }
        }catch(std::exception e)
        {
             FF_ERROR("Fatal Exception");
             if(s->m_CallBackDoneSet) { s->m_CallBackDone(false); }


        }catch(...)
        {
            FF_ERROR("Exception thrown during script run");
            if(s->m_CallBackDoneSet) { s->m_CallBackDone(false); }

        }

        //set indicator as done
        this->m_IsScriptRuningMutex.lock();
        this->m_IsScriptRunning -= 1;
        this->m_IsScriptRuningMutex.unlock();


        ctx->Release();

    });

    if(wait)
    {
        if(thread.joinable())
        {
            thread.join();

        }
    }else
    {
        m_Threads.push_back(std::move(thread));
    }

}


std::shared_ptr<Script> ScriptManager::LoadAndCompileFromString(std::string script, std::string path_script ,bool is_singleline, bool preprocess , std::string wd ,std::string context, std::function<void(const asSMessageInfo *)> cbcomperr)
{
    std::shared_ptr<Script> s = std::shared_ptr<Script>(new Script());
    s->SetFileOrigin(path_script);
    s->SetHomeDir(wd);
    s->SetExecutionContext(context);
    s->SetSingleLine(is_singleline);
    s->SetPreProcess(preprocess);
    s->SetCode(script);
    s->SetCallBackCompilerError(cbcomperr);


    return CompileScript_Generic(s);
}
std::shared_ptr<Script> ScriptManager::LoadAndCompileFromFile(std::string file, std::string path_script ,bool is_singleline , bool preprocess, std::string wd ,std::string context )
{
    std::shared_ptr<Script> s = std::shared_ptr<Script>(new Script());
    s->SetFileOrigin(path_script);
    s->SetHomeDir(wd);
    s->SetExecutionContext(context);
    s->SetSingleLine(is_singleline);
    s->SetPreProcess(preprocess);
    if(DoesFileExist(file))
    {
        s->SetCode(ReadFileToString(file));
    }else
    {

        s->SetCode("");
    }

    return CompileScript_Generic(s);
}

std::shared_ptr<Script> ScriptManager::CompileScript_Generic(std::shared_ptr<Script> s)
{

    m_CompileMutex.lock();

    if(s->m_Code.size() == 0)
    {
        s->m_CompileMutex.lock();
        s->compiling =false;
        s->compiled = false;
        s->error = true;
        s->m_CompileMutex.unlock();
        return s;
    }
    s->m_CompileMutex.lock();
    s->compiling =true;
    m_CurrentCompilation = s;
    s->id = m_CompilationCount;
    m_CompilationCount ++;
    s->m_CompileMutex.unlock();

    if(s->is_singleline)
    {
        std::string funcCode = " void main() {\n";
        funcCode += s->m_Code;
        funcCode += "\n;}";
        s->m_Code = funcCode;

    }

    if(s->is_preprocess)
    {
        s->m_Code = PreProcessScript(s->m_Code);

    }


    s->scriptbuilder = new CScriptBuilder();
    int r = s->scriptbuilder->StartNewModule(this->m_ScriptEngine.get(),"Script");
    if(r < 0)
    {
        FF_DEBUG("Could not create new module for script!");
        s->m_CompileMutex.lock();
        m_CurrentCompilation = nullptr;

        s->compiled = false;
        s->error = true;

        s->m_CompileMutex.unlock();
        m_CompileMutex.unlock();
        return s;
    }


    s->scriptbuilder->SetPragmaCallback(ScriptManager::PragmaCallback,(void*)s.get());
    if(s->is_allowinclude)
    {
        s->scriptbuilder->SetIncludeCallback(ScriptManager::IncludeCallback,(void*)s.get());
    }else {
        s->scriptbuilder->SetIncludeCallback(ScriptManager::IncludeIgnoreCallback,(void*)s.get());
    }

    r = s->scriptbuilder->AddSectionFromMemory("main",s->m_Code.c_str());

    FF_DEBUG(s->m_Code);

    if(r < 0)
    {
        FF_ERROR("Compilation error for script ");
        s->m_CompileMutex.lock();
        m_CurrentCompilation = nullptr;

        s->compiled = false;
        s->error = true;

        s->m_CompileMutex.unlock();
        m_CompileMutex.unlock();
        return s;
    }

    r = s->scriptbuilder->BuildModule();


    if(r < 0)
    {
        m_CurrentCompilation = nullptr;

        s->m_CompileMutex.lock();
        s->compiling =false;
        s->compiled = true;
        s->error = true;
        s->m_CompileMutex.unlock();

        m_CompileMutex.unlock();
        return s;
    }



    asIScriptFunction *func = s->scriptbuilder->GetModule()->GetFunctionByDecl("void main()");
    if(func == 0)
    {
        if(s->m_CallBackPrint)
        {
            s->m_CallBackPrint("Could not find entry point: void main()");
        }
        s->compiled = false;
        return s;
    }

    s->m_CompileMutex.lock();
    s->compiling = false;
    s->compiled = true;
    s->m_CompileMutex.unlock();

    m_CurrentCompilation = nullptr;

    m_CompileMutex.unlock();

    return s;

}

inline void ScriptManager::RunCommand(std::string name)
{
    std::string cmd, arg;
    std::string input = name;

    size_t pos;
    if( (pos = input.find(" ")) != std::string::npos )
    {
        cmd = input.substr(0, pos);
        arg = input.substr(pos+1);
    }
    else
    {
        cmd = input;
        arg = "";
    }

    // Interpret the command
    if( cmd == "exec" )
    {
        ExecString(m_ScriptEngine.get(), arg);
    }
    else if( cmd == "addfunc" )
    {
        AddFunction(m_ScriptEngine.get(), arg);
    }
    else if( cmd == "delfunc" )
    {
        DeleteFunction(m_ScriptEngine.get(), arg);
    }
    else if( cmd == "addvar" )
    {
        AddVariable(m_ScriptEngine.get(), arg);
    }
    else if( cmd == "delvar" )
    {
        DeleteVariable(m_ScriptEngine.get(), arg);
    }
    else if( cmd == "help" )
    {
        PrintHelp();
    }
    else if( cmd == "listfuncs" )
    {
        ListFunctions(m_ScriptEngine.get());
    }
    else if( cmd == "listvars" )
    {
        ListVariables(m_ScriptEngine.get());
    }
    else
    {
        FF_ERROR("Unknown command.");
    }

}
#endif
