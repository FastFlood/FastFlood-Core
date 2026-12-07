#ifndef FHDEBUGGER_H
#define FHDEBUGGER_H

/*
 * The debugger of scripts of the editor
 *  - breakpoints on lines; the script stops there (on its own thread, the interface keeps working)
 *  - continue, step over, step into, step out, pause and stop
 *  - while it stands still: the functions that were called (the call stack) with their variables, as text, and maps
 *    of the script can be put on the map
 * The line callback of the script engine calls OnLine for every statement; without breakpoints and stepping that is
 * a few atomic reads.
 */

#include <string>
#include <vector>
#include <set>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <sstream>
#include <cmath>
#include "../external/angelscript/angelscript.h"
#include "../external/angelscript/scriptarray.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/boundingbox.h"

struct FHDebugVar
{
    std::string name;
    std::string type;
    std::string value;
    GeoMapf * map = nullptr;                // a map of the script (only valid while it stands still)
};

struct FHDebugFrame
{
    std::string function;
    int line = 0;
    std::vector<FHDebugVar> vars;
};

class FHScriptDebugger
{
public:
    enum class Command { None, Continue, StepOver, StepInto, StepOut, Stop };

    static FHScriptDebugger & Get()
    {
        static FHScriptDebugger d;
        return d;
    }

    // the breakpoints of the script that runs (lines from 1)
    void SetBreakpoints(const std::set<int> & lines)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Breakpoints = lines;
        m_HasBreakpoints = !lines.empty();
    }

    // a new run of a script of the editor
    void Start(int offset)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Offset = offset;
        m_Step = 0;
        m_Stop = false;
        m_PauseRequest = false;
        m_Paused = false;
        m_LastLine = -1;
        m_LastDepth = -1;
        m_StopLine = -1;
        m_StopDepth = -1;
        m_Stack.clear();
        m_Running = true;
    }

    void Finished()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Running = false;
        m_Paused = false;
        m_Stack.clear();
    }

    bool Running() const { return m_Running; }
    // the script is asked to stop (worker threads of the script stop too)
    bool StopRequested() const { return m_Stop; }
    bool Paused() const { return m_Paused; }
    int PausedLine() const { return m_PausedLine; }

    // a copy of the call stack while it stands still
    std::vector<FHDebugFrame> Stack()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Stack;
    }

    // from the interface
    void Do(Command c)
    {
        if(c == Command::Stop)
        {
            m_Stop = true;
        }
        if(!m_Paused)
        {
            if(c == Command::StepOver || c == Command::StepInto)
            {
                //a script that runs stops at its next line
                m_PauseRequest = true;
            }
            if(c == Command::Stop)
            {
                m_Cond.notify_all();
            }
            return;
        }
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Command = c;
        }
        m_Cond.notify_all();
    }

    void Pause()
    {
        m_PauseRequest = true;
    }

    // the line callback (on the thread of the script)
    void OnLine(asIScriptContext * ctx)
    {
        if(ctx == nullptr)
        {
            return;
        }
        if(m_Stop)
        {
            ctx->Abort();
            return;
        }
        int step = m_Step;
        if(!m_HasBreakpoints && step == 0 && !m_PauseRequest)
        {
            return;
        }
        const char * section = nullptr;
        int line = ctx->GetLineNumber(0,nullptr,&section) - m_Offset;
        int depth = (int)(ctx->GetCallstackSize());
        bool brk = false;
        bool same = line == m_LastLine && depth == m_LastDepth;
        bool at_stop = line == m_StopLine && depth == m_StopDepth;
        if(m_PauseRequest)
        {
            brk = true;
        }else if(step == 1)
        {
            brk = !at_stop;
        }else if(step == 2)
        {
            brk = depth <= m_StepDepth && !at_stop;
        }else if(step == 3)
        {
            brk = depth < m_StepDepth;
        }
        if(!brk && m_HasBreakpoints && !same)
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            brk = m_Breakpoints.count(line) > 0;
        }
        m_LastLine = line;
        m_LastDepth = depth;
        if(!brk)
        {
            return;
        }
        m_PauseRequest = false;
        //what it is like here
        std::vector<FHDebugFrame> stack;
        for(asUINT f = 0; f < ctx->GetCallstackSize() && f < 32; f++)
        {
            FHDebugFrame fr;
            asIScriptFunction * fn = ctx->GetFunction(f);
            fr.function = fn != nullptr? fn->GetDeclaration(true,false,true) : std::string("?");
            fr.line = ctx->GetLineNumber(f) - m_Offset;
            int nv = ctx->GetVarCount(f);
            for(int v = 0; v < nv; v++)
            {
                if(!ctx->IsVarInScope(v,f))
                {
                    continue;
                }
                const char * vname = nullptr;
                int type_id = 0;
                ctx->GetVar(v,f,&vname,&type_id);
                if(vname == nullptr || vname[0] == 0)
                {
                    continue;
                }
                FHDebugVar dv;
                dv.name = vname;
                dv.type = ctx->GetEngine()->GetTypeDeclaration(type_id,true);
                dv.value = ValueText(ctx->GetEngine(),type_id,ctx->GetAddressOfVar(v,f),dv.map);
                fr.vars.push_back(dv);
            }
            //this of a method
            stack.push_back(fr);
        }
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Stack = stack;
            m_PausedLine = line;
            m_Command = Command::None;
            m_Paused = true;
        }
        //wait for the interface
        Command c = Command::None;
        {
            std::unique_lock<std::mutex> lock(m_Mutex);
            m_Cond.wait(lock,[this](){ return m_Command != Command::None || m_Stop; });
            c = m_Stop? Command::Stop : m_Command;
            m_Paused = false;
            m_Stack.clear();
        }
        m_StopLine = line;
        m_StopDepth = depth;
        switch(c)
        {
            case Command::Stop:
                ctx->Abort();
                break;
            case Command::StepInto:
                m_Step = 1;
                break;
            case Command::StepOver:
                m_Step = 2;
                m_StepDepth = depth;
                break;
            case Command::StepOut:
                m_Step = 3;
                m_StepDepth = depth;
                break;
            default:
                m_Step = 0;
                break;
        }
    }

    // a value as text (numbers, texts, maps, regions, arrays of these)
    static std::string ValueText(asIScriptEngine * engine, int type_id, void * addr, GeoMapf *& map_out)
    {
        map_out = nullptr;
        if(addr == nullptr)
        {
            return "(none)";
        }
        std::ostringstream o;
        o.precision(8);
        switch(type_id)
        {
            case asTYPEID_BOOL: return *(bool *)(addr)? "true" : "false";
            case asTYPEID_INT8: o << (int)(*(int8_t *)(addr)); return o.str();
            case asTYPEID_INT16: o << *(int16_t *)(addr); return o.str();
            case asTYPEID_INT32: o << *(int32_t *)(addr); return o.str();
            case asTYPEID_INT64: o << *(int64_t *)(addr); return o.str();
            case asTYPEID_UINT8: o << (unsigned)(*(uint8_t *)(addr)); return o.str();
            case asTYPEID_UINT16: o << *(uint16_t *)(addr); return o.str();
            case asTYPEID_UINT32: o << *(uint32_t *)(addr); return o.str();
            case asTYPEID_UINT64: o << *(uint64_t *)(addr); return o.str();
            case asTYPEID_FLOAT: o << *(float *)(addr); return o.str();
            case asTYPEID_DOUBLE: o << *(double *)(addr); return o.str();
            default: break;
        }
        void * obj = addr;
        if(type_id & asTYPEID_OBJHANDLE)
        {
            obj = *(void **)(addr);
            if(obj == nullptr)
            {
                return "null";
            }
        }
        asITypeInfo * ti = engine->GetTypeInfoById(type_id);
        if(ti == nullptr)
        {
            return "";
        }
        std::string tn = ti->GetName();
        if(tn == "string")
        {
            std::string v = *(std::string *)(obj);
            if(v.size() > 200) v = v.substr(0,197) + "...";
            return "\"" + v + "\"";
        }
        if(tn == "Map")
        {
            GeoMapf * m = (GeoMapf *)(obj);
            map_out = m;
            o << m->nrRows() << " x " << m->nrCols() << " cells";
            //the range of a part of the cells (quick for large maps)
            double mn = 1e300, mx = -1e300;
            int step = std::max(1,(int)(std::sqrt((double)(m->nrRows()) * m->nrCols()/40000.0)));
            for(int r = 0; r < m->nrRows(); r += step)
            {
                for(int c = 0; c < m->nrCols(); c += step)
                {
                    float v = m->data[r][c];
                    if(!pcr::isMV(v) && std::isfinite(v))
                    {
                        mn = std::min(mn,(double)(v));
                        mx = std::max(mx,(double)(v));
                    }
                }
            }
            if(mx >= mn)
            {
                o << ", " << mn << " to " << mx;
            }
            return o.str();
        }
        if(tn == "Region")
        {
            BoundingBox * b = (BoundingBox *)(obj);
            o << b->GetMinX() << ", " << b->GetMaxX() << ", " << b->GetMinY() << ", " << b->GetMaxY();
            return o.str();
        }
        if(tn == "array")
        {
            CScriptArray * a = (CScriptArray *)(obj);
            int sub = a->GetElementTypeId();
            o << "[" << a->GetSize() << "]";
            if(!(sub & asTYPEID_MASK_OBJECT) || (engine->GetTypeInfoById(sub) != nullptr && std::string(engine->GetTypeInfoById(sub)->GetName()) == "string"))
            {
                o << " ";
                for(asUINT i = 0; i < a->GetSize() && i < 12; i++)
                {
                    GeoMapf * dummy = nullptr;
                    o << (i > 0? ", " : "") << ValueText(engine,sub,a->At(i),dummy);
                }
                if(a->GetSize() > 12) o << ", ...";
            }
            return o.str();
        }
        return tn;
    }

private:
    std::mutex m_Mutex;
    std::condition_variable m_Cond;
    std::set<int> m_Breakpoints;
    std::atomic<bool> m_HasBreakpoints{false};
    std::atomic<int> m_Step{0};              // 0 run, 1 into, 2 over, 3 out
    std::atomic<bool> m_Stop{false};
    std::atomic<bool> m_PauseRequest{false};
    std::atomic<bool> m_Paused{false};
    std::atomic<bool> m_Running{false};
    std::atomic<int> m_PausedLine{0};
    int m_StepDepth = 0;
    int m_Offset = 0;
    int m_LastLine = -1, m_LastDepth = -1;
    int m_StopLine = -1, m_StopDepth = -1;
    Command m_Command = Command::None;
    std::vector<FHDebugFrame> m_Stack;
};

#endif // FHDEBUGGER_H
