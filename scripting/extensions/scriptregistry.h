#ifndef SCRIPTREGISTRY_H
#define SCRIPTREGISTRY_H

/*
 * The data catalog and the tool registry in the scripting language, and the other way around
 *
 *  - every tool of the registry (with script_function set) becomes a script function with the id of the tool as name,
 *    typed and named arguments (with defaults) and the first output as return value. Tools registered later are added
 *    as well (see ToolRegistry::OnRegister). The calls go through the generic calling convention, so no code is needed
 *    per tool.
 *  - every tool can also be run by id with RunTool(id, "name=value;name=value"), which works for tools with many
 *    parameters (the hazard models) as well
 *  - the catalog: DataAdd, DataMap, DataShapes, DataSearch, DataInfo, DataSave, DataLoad, DataRemove, ProjectSave and
 *    ProjectLoad
 *  - every global function that is registered in the scripting language (the map algebra, flow models, geo algorithms,
 *    ...) becomes a tool in the toolbox (RegisterScriptFunctionTools), the parameters follow from the declaration, so
 *    all script functions can also be found and run from the user interface.
 */

#include <set>
#include <string>
#include <vector>
#include <sstream>
#include <filesystem>
#include "../scriptengine.h"
#include "../workingdirectory.h"
#include "../../external/angelscript/scriptarray.h"
#include "../../common/registry/toolregistry.h"
#include "../../io/datasetio.h"
#include "../../geospatial/shape/boundingbox.h"
#include "fhscriptcall.h"

// --- helpers -----------------------------------------------------------------------------------------------------------

inline CScriptArray * ScriptStringArray(const std::vector<std::string> & v)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr)
    {
        return nullptr;
    }
    asITypeInfo * t = ctx->GetEngine()->GetTypeInfoByDecl("array<string>");
    CScriptArray * a = CScriptArray::Create(t,(asUINT)(v.size()));
    for(asUINT i = 0; i < v.size(); i++)
    {
        *static_cast<std::string*>(a->At(i)) = v[i];
    }
    return a;
}

inline void ScriptSetException(const std::string & msg)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx != nullptr)
    {
        ctx->SetException(msg.c_str());
    }
}

// Assert(condition, message): stops the script with an error when the condition is false (for tests of scripts and
// of the application, fh -run)
inline void ScriptAssert(bool condition, const std::string & message)
{
    if(!condition)
    {
        ScriptSetException(message.empty()? std::string("Assertion failed") : "Assertion failed: " + message);
    }
}

// is the name a valid identifier for the scripting language
inline bool ScriptIsIdentifier(const std::string & s)
{
    if(s.empty() || std::isdigit((unsigned char)(s[0])))
    {
        return false;
    }
    for(char c : s)
    {
        if(!(std::isalnum((unsigned char)(c)) || c == '_'))
        {
            return false;
        }
    }
    return true;
}

// parse "name=value;name=value" into the arguments of a run (data parameters take the name of a catalog item)
inline void ScriptParseToolArgs(const std::string & s, ToolArgs & args)
{
    std::stringstream ss(s);
    std::string part;
    std::string last;
    auto trim = [](std::string x){
        size_t a = x.find_first_not_of(" \t\r\n");
        size_t b = x.find_last_not_of(" \t\r\n");
        return a == std::string::npos? std::string() : x.substr(a,b-a+1);
    };
    while(std::getline(ss,part,';'))
    {
        size_t eq = part.find('=');
        //a part without a name (or with a character that is not part of a name before the =) continues the previous
        //value, so lists separated by ; work: inputs=a.tif;b.tif;output=c.tif
        std::string name = eq == std::string::npos? std::string() : trim(part.substr(0,eq));
        bool is_name = !name.empty();
        for(char c : name)
        {
            if(!(std::isalnum((unsigned char)(c)) || c == '_' || c == '-' || c == '.' || c == ' '))
            {
                is_name = false;
            }
        }
        if(!is_name)
        {
            if(!last.empty() && !trim(part).empty())
            {
                args.Set(last,args.GetText(last,"") + ";" + trim(part));
            }
            continue;
        }
        last = name;
        args.Set(name,trim(part.substr(eq+1)));
    }
}

// --- the catalog in the scripting language -----------------------------------------------------------------------------

inline void ScriptDataAddMap(const std::string & name, GeoMapf * m, const std::string & category)
{
    if(m == nullptr)
    {
        return;
    }
    GetDataCatalog().Set<GeoMapf>(m,name,category);
}
inline void ScriptDataAddShapes(const std::string & name, ShapeFile * s, const std::string & category)
{
    if(s == nullptr)
    {
        return;
    }
    GetDataCatalog().Set<ShapeFile>(s,name,category);
}
inline GeoMapf * ScriptDataMap(const std::string & name)
{
    GeoMapf * m = GetDataCatalog().FindData<GeoMapf>(name);
    if(m == nullptr)
    {
        ScriptSetException("No map '" + name + "' in the data catalog");
        return nullptr;
    }
    m->incRef();
    return m;
}
inline ShapeFile * ScriptDataShapes(const std::string & name)
{
    ShapeFile * s = GetDataCatalog().FindData<ShapeFile>(name);
    if(s == nullptr)
    {
        ScriptSetException("No shapes '" + name + "' in the data catalog");
        return nullptr;
    }
    s->incRef();
    return s;
}
inline CScriptArray * ScriptDataSearch(const std::string & query)
{
    std::vector<std::string> names;
    for(const auto & it : GetDataCatalog().Search(query))
    {
        names.push_back(it->Name());
    }
    return ScriptStringArray(names);
}
inline std::string ScriptDataInfo(const std::string & name)
{
    auto it = GetDataCatalog().Find(name);
    if(!it)
    {
        return "";
    }
    std::string s = it->Name() + " (" + it->TypeName() + ", " + (it->Category().empty()? std::string("no category") : it->Category()) + ")";
    if(!it->Description().empty())
    {
        s += "\n" + it->Description();
    }
    std::string d = GetDataCatalog().Describe(it);
    if(!d.empty())
    {
        s += "\n" + d;
    }
    if(!it->Source().empty())
    {
        s += "\nsource " + it->Source();
    }
    return s;
}
// a file name of a script: relative to the working folder of the script (as LoadMap and SaveMap), as it is when absolute
// or a web address
inline std::string ScriptFilePath(const std::string & path)
{
    if(path.empty() || path.find("://") != std::string::npos) return path;
    std::filesystem::path p(path);
    if(p.is_absolute()) return path;
    std::string wd = GetWorkingDir();
    return wd.empty()? path : (std::filesystem::path(wd) / p).string();
}
inline bool ScriptDataSave(const std::string & name, const std::string & path, const std::string & format)
{
    return GetDataCatalog().Save(name,ScriptFilePath(path),format);
}
inline std::string ScriptDataLoad(const std::string & path, const std::string & name, const std::string & category)
{
    auto it = GetDataCatalog().Load(ScriptFilePath(path),name,category);
    if(!it)
    {
        ScriptSetException("Can not load " + path);
        return "";
    }
    return it->Name();
}
inline bool ScriptDataRemove(const std::string & name) { return GetDataCatalog().Remove(name); }
inline bool ScriptProjectSave(const std::string & path)
{
    std::string err;
    bool ok = SaveProject(path,&err);
    if(!ok)
    {
        ScriptSetException(err);
    }
    return ok;
}
inline int ScriptProjectLoad(const std::string & path)
{
    std::string err;
    int n = LoadProject(path,&err);
    if(n < 0)
    {
        ScriptSetException(err);
    }
    return n;
}

// --- tools in the scripting language -----------------------------------------------------------------------------------

inline CScriptArray * ScriptToolSearch(const std::string & query)
{
    std::vector<std::string> ids;
    for(const ToolInfo * t : GetToolRegistry().Search(query))
    {
        ids.push_back(t->id);
    }
    return ScriptStringArray(ids);
}

// description of a tool with its parameters and outputs
inline std::string ToolHelpText(const ToolInfo & t)
{
    std::ostringstream o;
    o << t.name << " (" << t.id << ")  [" << t.category << "]\n";
    if(!t.description.empty())
    {
        o << t.description << "\n";
    }
    for(const ToolParam & p : t.params)
    {
        o << "  " << p.name << " : " << ParamTypeName(p.type);
        if(!p.data_type.empty())
        {
            o << " " << p.data_type;
        }
        if(!p.default_value.empty())
        {
            o << " = " << p.default_value;
        }
        if(!p.unit.empty())
        {
            o << " (" << p.unit << ")";
        }
        if(!p.choices.empty())
        {
            o << " [";
            for(size_t i = 0; i < p.choices.size(); i++)
            {
                o << (i > 0? ", " : "") << p.choices[i];
            }
            o << "]";
        }
        if(!p.description.empty())
        {
            o << "  " << p.description;
        }
        o << "\n";
    }
    for(const ToolOutputInfo & out : t.outputs)
    {
        o << "  -> " << out.name << " : " << out.data_type << "  " << out.description << "\n";
    }
    return o.str();
}

inline std::string ScriptToolHelp(const std::string & id)
{
    const ToolInfo * t = GetToolRegistry().Find(id);
    return t == nullptr? std::string("No tool " + id) : ToolHelpText(*t);
}

// run a tool by id, the outputs are added to the catalog, returns their names
inline CScriptArray * ScriptRunTool(const std::string & id, const std::string & args)
{
    ToolContext ctx;
    ScriptParseToolArgs(args,ctx.args);
    ctx.on_log = [](const std::string & l){ FF::cout << l << std::endl; };
    if(!GetToolRegistry().Run(id,ctx))
    {
        ScriptSetException(ctx.error);
        return ScriptStringArray({});
    }
    std::vector<std::string> names;
    for(const auto & o : ctx.Outputs())
    {
        names.push_back(o->Name());
    }
    if(names.empty() && !ctx.result_text.empty())
    {
        names.push_back(ctx.result_text);
    }
    return ScriptStringArray(names);
}

// the declaration of a parameter in the scripting language (empty when it can not be expressed)
inline std::string ScriptParamDecl(asIScriptEngine * engine, const ToolParam & p)
{
    switch(p.type)
    {
        case ParamType::Data:
            if(engine->GetTypeInfoByName(p.data_type.c_str()) == nullptr)
            {
                return "";
            }
            return p.optional? "const " + p.data_type + "@ " + p.name : "const " + p.data_type + " &in " + p.name;
        case ParamType::Region: return "const Region &in " + p.name;
        case ParamType::Projection: return "const GeoProjection &in " + p.name;
        case ParamType::Number: return "double " + p.name;
        case ParamType::Integer: return "int " + p.name;
        case ParamType::Bool: return "bool " + p.name;
        default: return "const string &in " + p.name;
    }
}

inline std::string ScriptParamDefault(const ToolParam & p)
{
    if(p.type == ParamType::Data && p.optional)
    {
        return "null";
    }
    if(p.default_value.empty())
    {
        //optional values without a default get an empty one, so the parameters after them can still have defaults
        if(p.optional)
        {
            switch(p.type)
            {
                case ParamType::Number: return "0.0";
                case ParamType::Integer: return "0";
                case ParamType::Bool: return "false";
                case ParamType::Data:
                case ParamType::Region:
                case ParamType::Projection: return "";
                default: return "\"\"";
            }
        }
        return "";
    }
    switch(p.type)
    {
        case ParamType::Number:
        case ParamType::Integer:
        {
            try
            {
                double v = std::stod(p.default_value);
                std::ostringstream o;
                if(p.type == ParamType::Integer)
                {
                    o << (long long)(v);
                }else
                {
                    o << v;
                    if(o.str().find_first_of(".eE") == std::string::npos)
                    {
                        o << ".0";
                    }
                }
                return o.str();
            }catch(...)
            {
                return "";
            }
        }
        case ParamType::Bool: return (p.default_value == "true" || p.default_value == "1")? "true" : "false";
        case ParamType::Data:
        case ParamType::Region:
        case ParamType::Projection: return "";
        default:
        {
            std::string s = "\"";
            for(char c : p.default_value)
            {
                if(c == '"' || c == '\\')
                {
                    s += '\\';
                }
                s += c;
            }
            return s + "\"";
        }
    }
}

// the generic call of a tool from the scripting language (the tool is the auxiliary pointer)
inline void ScriptToolGenericCall(asIScriptGeneric * gen)
{
    const ToolInfo * info = static_cast<const ToolInfo *>(gen->GetAuxiliary());
    ToolContext ctx;
    //outputs go back to the script, the script decides what goes into the catalog
    ctx.add_to_catalog = false;
    ctx.on_log = [](const std::string & l){ FF::cout << l << std::endl; };
    for(asUINT i = 0; i < (asUINT)(gen->GetArgCount()) && i < info->params.size(); i++)
    {
        const ToolParam & p = info->params[i];
        switch(p.type)
        {
            case ParamType::Data:
            {
                void * raw = p.optional? *static_cast<void**>(gen->GetAddressOfArg(i)) : gen->GetArgObject(i);
                const DataTypeInfo * dt = DataTypeRegistry::Get().FindByName(p.data_type);
                if(raw != nullptr && dt != nullptr && dt->wrap)
                {
                    ctx.args.Set(p.name,dt->wrap(raw));
                }
                break;
            }
            case ParamType::Region: ctx.args.Set(p.name,*static_cast<BoundingBox*>(gen->GetArgObject(i))); break;
            case ParamType::Number: ctx.args.Set(p.name,gen->GetArgDouble(i)); break;
            case ParamType::Integer: ctx.args.Set(p.name,(int)(gen->GetArgDWord(i))); break;
            case ParamType::Bool: ctx.args.Set(p.name,gen->GetArgByte(i) != 0); break;
            case ParamType::Projection: break;
            default: ctx.args.Set(p.name,*static_cast<std::string*>(gen->GetArgObject(i))); break;
        }
    }
    bool ok = info->Run(ctx);
    if(!ok)
    {
        ScriptSetException(info->name + ": " + ctx.error);
        return;
    }
    std::vector<std::shared_ptr<DataItem>> outputs = ctx.Outputs();
    int rt = gen->GetReturnTypeId();
    if(rt == asTYPEID_VOID)
    {
        return;
    }
    if(rt & asTYPEID_OBJHANDLE)
    {
        if(!outputs.empty())
        {
            //the handle is returned with a new reference, the item releases its own
            gen->SetReturnObject(outputs[0]->Raw());
        }
        return;
    }
    //tools without data outputs return their result as text
    std::string s = ctx.result_text;
    gen->SetReturnObject(&s);
}

// register a tool as a script function (when all its parameters can be expressed in the scripting language)
inline int ScriptRegisterTool(ScriptEngine * engine, const ToolInfo & t)
{
    if(!t.script_function || !ScriptIsIdentifier(t.id))
    {
        return -1;
    }
    //a reserved word as the name of a parameter would make the declaration invalid, and a failed registration makes the
    //whole scripting engine unusable: such a tool is left out of the scripting language (it stays in the toolbox)
    static const std::set<std::string> reserved = {"and","abstract","auto","bool","break","case","cast","catch","class","const","continue","default","do","double","else","enum","explicit","external","false","final","float","for","from","funcdef","function","get","if","import","in","inout","int","interface","int8","int16","int32","int64","is","mixin","namespace","not","null","or","out","override","private","property","protected","return","set","shared","super","switch","this","true","try","typedef","uint","uint8","uint16","uint32","uint64","void","while","xor"};
    for(const ToolParam & p : t.params)
    {
        if(reserved.count(p.name) > 0)
        {
            FF::coutE << "The tool " << t.id << " is not a script function: its parameter " << p.name << " is a reserved word" << std::endl;
            return -1;
        }
    }
    //the return type: the first output, a handle when it is a dataset, a string otherwise
    std::string ret = "string";
    if(!t.outputs.empty())
    {
        if(engine->GetTypeInfoByName(t.outputs[0].data_type.c_str()) == nullptr)
        {
            ret = "void";
        }else
        {
            ret = t.outputs[0].data_type + "@";
        }
    }
    //defaults only on the trailing parameters
    size_t first_default = t.params.size();
    for(size_t i = t.params.size(); i > 0; i--)
    {
        if(ScriptParamDefault(t.params[i-1]).empty())
        {
            break;
        }
        first_default = i-1;
    }
    std::string decl = ret + " " + t.id + "(";
    for(size_t i = 0; i < t.params.size(); i++)
    {
        std::string pd = ScriptParamDecl(engine,t.params[i]);
        if(pd.empty())
        {
            return -1;
        }
        decl += (i > 0? ", " : "") + pd;
        if(i >= first_default)
        {
            decl += " = " + ScriptParamDefault(t.params[i]);
        }
    }
    decl += ")";
    //the registry keeps the tool at the same address (also when it is registered again)
    int r = engine->RegisterGlobalFunction(decl.c_str(),asFUNCTION(ScriptToolGenericCall),asCALL_GENERIC,(void*)(&t));
    // the experimental tools, ExperimentalX, also as Experimental::X: scripts show at a glance what may change
    const std::string pre = "Experimental";
    if(r >= 0 && t.id.size() > pre.size() && t.id.compare(0,pre.size(),pre) == 0)
    {
        std::string short_decl = decl;
        size_t at = short_decl.find(" " + t.id + "(");
        if(at != std::string::npos)
        {
            short_decl.replace(at + 1,t.id.size(),t.id.substr(pre.size()));
            // tools are registered in the global namespace: back to it after
            engine->SetDefaultNamespace(pre.c_str());
            engine->RegisterGlobalFunction(short_decl.c_str(),asFUNCTION(ScriptToolGenericCall),asCALL_GENERIC,(void*)(&t));
            engine->SetDefaultNamespace("");
        }
    }
    return r;
}

// --- script functions as tools -----------------------------------------------------------------------------------------

// category of a script function in the toolbox, from its name
inline std::string ScriptFunctionCategory(const std::string & name, const std::string & ret)
{
    struct Rule { const char * prefix; const char * category; };
    static const Rule rules[] = {
        {"Flow","Hydrology/Flow models"},{"Accu","Hydrology/Accumulation"},{"Ldd","Hydrology/Drainage network"},{"Spread","Hydrology/Spreading"},
        {"Slope","Terrain/Derivatives"},{"Aspect","Terrain/Derivatives"},{"Curvature","Terrain/Derivatives"},{"Hillshade","Terrain/Visualization"},
        {"GetFF","Data/FastFlood data"},{"Download","Data/Download"},{"Load","Data/Files"},{"Save","Data/Files"},{"Read","Data/Files"},{"Write","Data/Files"},
        {"Rasterize","Vector/Conversion"},{"Vectorize","Vector/Conversion"},{"Buffer","Vector/Geometry"},{"Shape","Vector/Geometry"},
        {"Resample","Raster/Resampling"},{"Rescale","Raster/Resampling"},{"Clip","Raster/Extent"},{"Crop","Raster/Extent"},
        {"Window","Raster/Neighbourhood"},{"Map","Raster/Statistics"},{"Classify","Raster/Classification"},{"Clump","Raster/Classification"},
        {"Data","Data/Catalog"},{"Project","Data/Catalog"},{"Tool","Tools"},{"Run","Tools"},
        {"GeoProjection","Geo/Projection"},{"Region","Geo/Region"},{"Full","Hydrology/FullFlood"},{"Step","Hydrology/FullFlood"},
    };
    for(const Rule & r : rules)
    {
        if(name.rfind(r.prefix,0) == 0)
        {
            return r.category;
        }
    }
    if(ret.find("Map") != std::string::npos)
    {
        return "Raster/Functions";
    }
    if(ret.find("Shapes") != std::string::npos)
    {
        return "Vector/Functions";
    }
    return "Script/Functions";
}

// a parameter of a tool from a parameter of a script function (false when it can not be filled in from a form)
inline bool ScriptParamFromType(asIScriptEngine * engine, int type_id, asDWORD flags, const char * name, const char * def, ToolParam & p)
{
    p.name = (name != nullptr && name[0] != 0)? name : "";
    if(def != nullptr && def[0] != 0)
    {
        std::string d = def;
        if(d.size() >= 2 && d.front() == '"' && d.back() == '"')
        {
            d = d.substr(1,d.size()-2);
        }
        if(d == "null")
        {
            p.optional = true;
        }else
        {
            p.default_value = d;
        }
    }
    if(flags & asTM_OUTREF)
    {
        return false;
    }
    int base = type_id & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
    switch(base)
    {
        case asTYPEID_BOOL: p.type = ParamType::Bool; return true;
        case asTYPEID_INT8: case asTYPEID_INT16: case asTYPEID_INT32: case asTYPEID_INT64:
        case asTYPEID_UINT8: case asTYPEID_UINT16: case asTYPEID_UINT32: case asTYPEID_UINT64:
            p.type = ParamType::Integer; return true;
        case asTYPEID_FLOAT: case asTYPEID_DOUBLE: p.type = ParamType::Number; return true;
        default: break;
    }
    asITypeInfo * ti = engine->GetTypeInfoById(type_id);
    if(ti == nullptr)
    {
        return false;
    }
    std::string tn = ti->GetName();
    if(tn == "string") { p.type = ParamType::Text; return true; }
    if(tn == "Region") { p.type = ParamType::Region; return true; }
    if(DataTypeRegistry::Get().FindByName(tn) != nullptr)
    {
        p.type = ParamType::Data;
        p.data_type = tn;
        return true;
    }
    return false;
}

// run a script function with the values of a tool run (in the thread of the run)
inline bool ScriptFunctionToolRun(asIScriptEngine * engine, asIScriptFunction * fn, const ToolInfo & info, ToolContext & ctx)
{
    asIScriptContext * sctx = engine->RequestContext();
    if(sctx == nullptr || sctx->Prepare(fn) < 0)
    {
        ctx.error = "Can not prepare the function";
        if(sctx != nullptr)
        {
            engine->ReturnContext(sctx);
        }
        return false;
    }
    //values that must live until the call is done
    std::vector<std::shared_ptr<std::string>> strings;
    std::vector<std::shared_ptr<BoundingBox>> boxes;
    std::vector<std::shared_ptr<DataItem>> items;
    for(asUINT i = 0; i < fn->GetParamCount() && i < info.params.size(); i++)
    {
        const ToolParam & p = info.params[i];
        int type_id = 0;
        asDWORD flags = 0;
        fn->GetParam(i,&type_id,&flags);
        switch(p.type)
        {
            case ParamType::Bool: sctx->SetArgByte(i,ctx.args.GetBool(p.name) ? 1 : 0); break;
            case ParamType::Integer:
            {
                long long v = (long long)(ctx.args.GetNumber(p.name));
                int base = type_id & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
                if(base == asTYPEID_INT64 || base == asTYPEID_UINT64) sctx->SetArgQWord(i,(asQWORD)(v));
                else if(base == asTYPEID_INT16 || base == asTYPEID_UINT16) sctx->SetArgWord(i,(asWORD)(v));
                else if(base == asTYPEID_INT8 || base == asTYPEID_UINT8) sctx->SetArgByte(i,(asBYTE)(v));
                else sctx->SetArgDWord(i,(asDWORD)(v));
                break;
            }
            case ParamType::Number:
            {
                double v = ctx.args.GetNumber(p.name);
                int base = type_id & ~(asTYPEID_OBJHANDLE | asTYPEID_HANDLETOCONST);
                if(base == asTYPEID_FLOAT) sctx->SetArgFloat(i,(float)(v));
                else sctx->SetArgDouble(i,v);
                break;
            }
            case ParamType::Region:
            {
                const std::any * a = ctx.args.GetAny(p.name);
                auto b = std::make_shared<BoundingBox>();
                if(a != nullptr)
                {
                    if(const BoundingBox * bb = std::any_cast<BoundingBox>(a))
                    {
                        *b = *bb;
                    }
                }
                boxes.push_back(b);
                sctx->SetArgObject(i,b.get());
                break;
            }
            case ParamType::Data:
            {
                const std::any * a = ctx.args.GetAny(p.name);
                std::shared_ptr<DataItem> item;
                if(a != nullptr)
                {
                    if(const std::shared_ptr<DataItem> * d = std::any_cast<std::shared_ptr<DataItem>>(a)) item = *d;
                    else item = GetDataCatalog().Find(ctx.args.GetText(p.name));
                }
                if(!item)
                {
                    if(!p.optional)
                    {
                        ctx.error = "No dataset for " + p.Label();
                        engine->ReturnContext(sctx);
                        return false;
                    }
                    sctx->SetArgAddress(i,nullptr);
                    break;
                }
                items.push_back(item);
                if(type_id & asTYPEID_OBJHANDLE)
                {
                    sctx->SetArgAddress(i,item->Raw());
                }else
                {
                    sctx->SetArgObject(i,item->Raw());
                }
                break;
            }
            default:
            {
                auto s = std::make_shared<std::string>(ctx.args.GetText(p.name));
                strings.push_back(s);
                sctx->SetArgObject(i,s.get());
                break;
            }
        }
    }
    int r = sctx->Execute();
    bool ok = r == asEXECUTION_FINISHED;
    if(!ok)
    {
        ctx.error = r == asEXECUTION_EXCEPTION? std::string(sctx->GetExceptionString()) : std::string("The function did not finish");
    }else
    {
        int rt = fn->GetReturnTypeId();
        asITypeInfo * ti = rt == asTYPEID_VOID? nullptr : engine->GetTypeInfoById(rt);
        if(ti != nullptr)
        {
            std::string tn = ti->GetName();
            const DataTypeInfo * dt = DataTypeRegistry::Get().FindByName(tn);
            void * obj = (rt & asTYPEID_OBJHANDLE)? *static_cast<void**>(sctx->GetAddressOfReturnValue()) : sctx->GetReturnObject();
            if(dt != nullptr && dt->wrap && obj != nullptr)
            {
                std::shared_ptr<DataItem> out = dt->wrap(obj);
                out->SetName(ctx.output_prefix + (info.outputs.empty()? info.name : info.outputs[0].name));
                out->SetCategory(ctx.output_category);
                out->SetSource(info.name);
                ctx.AddOutput(out);
            }else if(tn == "string" && obj != nullptr)
            {
                ctx.result_text = *static_cast<std::string*>(obj);
            }
        }else if(rt == asTYPEID_DOUBLE)
        {
            ctx.result_text = std::to_string(sctx->GetReturnDouble());
        }else if(rt == asTYPEID_FLOAT)
        {
            ctx.result_text = std::to_string(sctx->GetReturnFloat());
        }else if(rt == asTYPEID_INT32 || rt == asTYPEID_UINT32)
        {
            ctx.result_text = std::to_string((int)(sctx->GetReturnDWord()));
        }else if(rt == asTYPEID_BOOL)
        {
            ctx.result_text = sctx->GetReturnByte() != 0? "true" : "false";
        }
    }
    engine->ReturnContext(sctx);
    return ok;
}

// every global script function that can be filled in from a form becomes a tool (id "script.<declaration name>"), the
// functions that are tools themselves are left out
inline int RegisterScriptFunctionTools(ScriptEngine * engine)
{
    int n = 0;
    //the functions of tools have the tool as auxiliary pointer
    std::vector<const void *> tool_ptrs;
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        tool_ptrs.push_back(t);
    }
    for(asUINT i = 0; i < engine->GetGlobalFunctionCount(); i++)
    {
        asIScriptFunction * fn = engine->GetGlobalFunctionByIndex(i);
        if(fn == nullptr || std::find(tool_ptrs.begin(),tool_ptrs.end(),fn->GetAuxiliary()) != tool_ptrs.end())
        {
            continue;
        }
        std::string name = fn->GetName();
        if(name.empty() || name[0] == '_')
        {
            continue;
        }
        ToolInfo t;
        bool ok = true;
        for(asUINT k = 0; k < fn->GetParamCount(); k++)
        {
            int type_id = 0;
            asDWORD flags = 0;
            const char * pname = nullptr;
            const char * pdef = nullptr;
            fn->GetParam(k,&type_id,&flags,&pname,&pdef);
            ToolParam p;
            if(!ScriptParamFromType(engine,type_id,flags,pname,pdef,p))
            {
                ok = false;
                break;
            }
            if(p.name.empty())
            {
                p.name = "arg" + std::to_string(k+1);
            }
            t.params.push_back(p);
        }
        if(!ok)
        {
            continue;
        }
        std::string decl = fn->GetDeclaration(true,false,true);
        int rt = fn->GetReturnTypeId();
        asITypeInfo * ti = rt == asTYPEID_VOID? nullptr : engine->GetTypeInfoById(rt);
        std::string rtn = ti != nullptr? ti->GetName() : "";
        //several overloads: the id holds the number of parameters
        t.id = "script." + name + "." + std::to_string(fn->GetParamCount());
        t.name = name;
        t.category = ScriptFunctionCategory(name,rtn);
        t.description = decl;
        t.origin = "Script";
        t.script_function = false;
        t.keywords = {"script"};
        if(!rtn.empty() && DataTypeRegistry::Get().FindByName(rtn) != nullptr)
        {
            t.outputs = {ToolOutput(name,rtn,"")};
        }
        ToolInfo copy = t;
        t.run = [engine, fn, copy](ToolContext & ctx){
            return ScriptFunctionToolRun(engine,fn,copy,ctx);
        };
        GetToolRegistry().Register(t);
        n++;
    }
    return n;
}

// --- registration ------------------------------------------------------------------------------------------------------

inline void RegisterScriptRegistry(ScriptEngine * engine)
{
    int r = 0;
    r = engine->RegisterGlobalFunction("void Assert(bool condition, const string &in message = \"\")",FH_SCRIPT_FUNCTION(ScriptAssert));
    r = engine->RegisterGlobalFunction("void DataAdd(const string &in name, const Map &in data, const string &in category = \"\")",FH_SCRIPT_FUNCTION(ScriptDataAddMap));
    r = engine->RegisterGlobalFunction("void DataAdd(const string &in name, const Shapes &in data, const string &in category = \"\")",FH_SCRIPT_FUNCTION(ScriptDataAddShapes));
    r = engine->RegisterGlobalFunction("Map@ DataMap(const string &in name)",FH_SCRIPT_FUNCTION(ScriptDataMap));
    r = engine->RegisterGlobalFunction("Shapes@ DataShapes(const string &in name)",FH_SCRIPT_FUNCTION(ScriptDataShapes));
    r = engine->RegisterGlobalFunction("array<string>@ DataSearch(const string &in query = \"\")",FH_SCRIPT_FUNCTION(ScriptDataSearch));
    r = engine->RegisterGlobalFunction("string DataInfo(const string &in name)",FH_SCRIPT_FUNCTION(ScriptDataInfo));
    r = engine->RegisterGlobalFunction("bool DataSave(const string &in name, const string &in path, const string &in format = \"\")",FH_SCRIPT_FUNCTION(ScriptDataSave));
    r = engine->RegisterGlobalFunction("string DataLoad(const string &in path, const string &in name = \"\", const string &in category = \"\")",FH_SCRIPT_FUNCTION(ScriptDataLoad));
    r = engine->RegisterGlobalFunction("bool DataRemove(const string &in name)",FH_SCRIPT_FUNCTION(ScriptDataRemove));
    r = engine->RegisterGlobalFunction("bool ProjectSave(const string &in path)",FH_SCRIPT_FUNCTION(ScriptProjectSave));
    r = engine->RegisterGlobalFunction("int ProjectLoad(const string &in path)",FH_SCRIPT_FUNCTION(ScriptProjectLoad));
    r = engine->RegisterGlobalFunction("array<string>@ ToolSearch(const string &in query = \"\")",FH_SCRIPT_FUNCTION(ScriptToolSearch));
    r = engine->RegisterGlobalFunction("string ToolHelp(const string &in id)",FH_SCRIPT_FUNCTION(ScriptToolHelp));
    r = engine->RegisterGlobalFunction("array<string>@ RunTool(const string &in id, const string &in args = \"\")",FH_SCRIPT_FUNCTION(ScriptRunTool));
    (void)(r);

    //every tool (also the ones registered later) as a function
    GetToolRegistry().OnRegister([engine](const ToolInfo & t){
        int rr = ScriptRegisterTool(engine,t);
        (void)(rr);
    });
}

#endif // SCRIPTREGISTRY_H
