#ifndef COMMANDRUNNER_H
#define COMMANDRUNNER_H

#include <algorithm>

//runs lines of script as commands of the interface, logs them with their output (see uicommands.h)

#include <string>
#include <memory>
#include "uicommands.h"
#include "../scripting/scriptmanager.h"
#include "fhdebugger.h"

class FHCommandRunner
{
    std::unique_ptr<ScriptManager> m_Manager;

public:
    std::string working_dir;
    // file names in scripts are values (dem.tif * 2.0 loads the map, a.tif = ... saves it)
    bool file_names = true;

    // runs code: a line (or lines) of script, or a whole script with void main()
    size_t Run(const std::string & code, const std::string & source = "ui")
    {
        CommandLog & log = GetCommandLog();
        size_t id = log.Add(source,code);
        if(!m_Manager)
        {
            m_Manager = std::make_unique<ScriptManager>();
        }
        bool full = code.find("void main") != std::string::npos;
        std::string line = code;
        if(!full)
        {
            //a statement needs a ; at the end
            std::string t = line;
            while(!t.empty() && (t.back() == ' ' || t.back() == '\n' || t.back() == '\r' || t.back() == '\t'))
            {
                t.pop_back();
            }
            if(!t.empty() && t.back() != ';' && t.back() != '}')
            {
                line = t + ";";
            }
        }
        //lines without a main function are put in one, one line lower
        int offset = full? 0 : 1;
        std::shared_ptr<Script> s = m_Manager->LoadAndCompileFromString(line,"",!full,file_names,working_dir,"command",[id,offset](const asSMessageInfo * msg)
        {
            if(msg->type == asMSGTYPE_ERROR || msg->type == asMSGTYPE_WARNING)
            {
                std::string kind = msg->type == asMSGTYPE_ERROR? "error" : "warning";
                GetCommandLog().Output(id,kind + " (line " + std::to_string(std::max(1,msg->row - offset)) + ", column " + std::to_string(msg->col) + "): " + std::string(msg->message));
            }
        });
        if(!s || !s->compiled || s->error)
        {
            log.Finish(id,false);
            return id;
        }
        s->SetCallBackPrint([id](std::string t){ GetCommandLog().Output(id,t); });
        s->SetCallBackException([id,offset](asIScriptContext * ctx)
        {
            if(ctx == nullptr)
            {
                GetCommandLog().Output(id,"error: exception");
                return;
            }
            //the error with its line, and the functions that were called to get there
            int line = std::max(1,ctx->GetExceptionLineNumber() - offset);
            GetCommandLog().Output(id,"error (line " + std::to_string(line) + "): " + std::string(ctx->GetExceptionString() != nullptr? ctx->GetExceptionString() : "exception"));
            for(asUINT i = 0; i < ctx->GetCallstackSize(); i++)
            {
                asIScriptFunction * f = ctx->GetFunction(i);
                if(f == nullptr)
                {
                    continue;
                }
                std::string decl = f->GetDeclaration(true,false,true);
                if(offset > 0 && decl == "void main()")
                {
                    decl = "(your lines)";
                }
                GetCommandLog().Output(id,"    in " + decl + " at line " + std::to_string(std::max(1,ctx->GetLineNumber(i) - offset)));
            }
        });
        //scripts of the editor: the debugger (breakpoints, stepping, stop)
        bool debug = source == "script";
        if(debug)
        {
            FHScriptDebugger::Get().Start(offset);
            s->SetCallBackLine([](asIScriptContext * ctx){ FHScriptDebugger::Get().OnLine(ctx); });
        }
        s->SetCallBackDone([id,debug](bool ok)
        {
            if(debug)
            {
                FHScriptDebugger::Get().Finished();
            }
            GetCommandLog().Finish(id,ok);
        });
        m_Manager->RunScript(s,false);
        return id;
    }
};

#endif // COMMANDRUNNER_H
