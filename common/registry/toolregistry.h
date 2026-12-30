#ifndef TOOLREGISTRY_H
#define TOOLREGISTRY_H

/*
 * Tool registry
 *
 * A tool is anything the user can run: an algorithm, a model, a data download, a script function, a hazard simulation.
 * Every tool is described once (ToolInfo): an id, a name, a category ("Hazard/Flood", "Terrain/Derivatives"), a description,
 * search keywords, its parameters (typed, with defaults, ranges, choices and units) and its outputs. From this description
 *  - the toolbox lists and searches the tools by category,
 *  - the user interface builds the input form of a tool,
 *  - the scripting engine gets a function for the tool (see scriptregistry.h),
 * so a tool is written once and is available everywhere.
 *
 * A tool runs with a ToolContext: the values of its parameters (ToolArgs), progress, cancellation and a log, and the
 * outputs it produces (added to the data catalog). ToolRunManager runs tools in the background for the user interface.
 *
 * Plain C++ functions become tools without writing the argument handling: RegisterFunctionTool converts the parameter
 * values to the argument types of the function and the return value to outputs (see ToolArgConvert and
 * ToolResultHandler, both can be specialized for new types).
 */

#include <algorithm>
#include <string>
#include <cstdio>
#include <vector>
#include <deque>
#include <map>
#include <any>
#include <memory>
#include <mutex>
#include <thread>
#include <atomic>
#include <functional>
#include <tuple>
#include <typeindex>
#include <utility>
#include <limits>
#include <sstream>
#include <chrono>
#include "datacatalog.h"
#include "../../util/textnumber.h"

// --- parameters --------------------------------------------------------------------------------------------------------

enum class ParamType
{
    Data = 0,       // a dataset of the catalog, of type data_type (Map, Shapes, Table, ...)
    Region = 1,     // a bounding box (west, south, east, north in the coordinates of the map)
    Projection = 2, // a coordinate reference system
    Number = 3,
    Integer = 4,
    Bool = 5,
    Text = 6,
    Choice = 7,     // one of choices
    File = 8,       // an existing file
    SaveFile = 9,   // a file to write
    Folder = 10,
    Auto = 11       // not set: follows from the argument type of a bound C++ function (see RegisterFunctionTool)
};

inline const char * ParamTypeName(ParamType t)
{
    switch(t)
    {
        case ParamType::Data: return "data";
        case ParamType::Region: return "region";
        case ParamType::Projection: return "projection";
        case ParamType::Number: return "number";
        case ParamType::Integer: return "integer";
        case ParamType::Bool: return "bool";
        case ParamType::Text: return "text";
        case ParamType::Choice: return "choice";
        case ParamType::File: return "file";
        case ParamType::SaveFile: return "save file";
        case ParamType::Folder: return "folder";
        default: return "auto";
    }
}

struct ToolParam
{
    std::string name;            // identifier (also the name of the argument in the scripting language)
    std::string label;           // shown in the form (name when empty)
    std::string description;
    ParamType type = ParamType::Auto;
    std::string data_type;       // for Data: the type name of the dataset (Map, Shapes, Table, ...)
    std::string default_value;   // as text (empty: none)
    bool optional = false;       // can be left empty
    bool advanced = false;       // shown under "advanced" in the form
    double min = -std::numeric_limits<double>::infinity();
    double max = std::numeric_limits<double>::infinity();
    std::vector<std::string> choices;
    std::string unit;
    std::string group;           // section of the form (for example Area, Inputs, Settings, Outputs)
    std::string file_filter;     // for files: extensions, separated by ; (for example tif;tiff)
    bool toggle = false;         // a text that can be switched off (an output file: on with its name, off: "none")
    std::string editor;          // the way a text is edited in the form: "storm" (rain and wind over time); empty: a text field
    std::string show_if;         // shown in the form only for a value of another parameter: "mode=a|b", "mode!=none" or "file=" (nothing filled in)

    const std::string & Label() const { return label.empty()? name : label; }
};

struct ToolOutputInfo
{
    std::string name;
    std::string data_type;
    std::string description;
};

// short ways to describe parameters when registering a tool (Param: only a name and description, the type follows from
// the bound function)
inline ToolParam Param(const std::string & name, const std::string & description, const std::string & def = "")
{
    ToolParam p; p.name = name; p.description = description; p.default_value = def;
    return p;
}
// a number as a person writes it: 2050, 0.45, 1e-06 (not 2050.000000)
inline std::string ParamNumberText(double v)
{
    char b[64];
    std::snprintf(b,sizeof(b),"%.10g",v);
    return b;
}
inline ToolParam ParamNumber(const std::string & name, const std::string & description, double def, double min = -std::numeric_limits<double>::infinity(), double max = std::numeric_limits<double>::infinity(), const std::string & unit = "")
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Number; p.default_value = ParamNumberText(def); p.min = min; p.max = max; p.unit = unit;
    return p;
}
inline ToolParam ParamInteger(const std::string & name, const std::string & description, int def, double min = -std::numeric_limits<double>::infinity(), double max = std::numeric_limits<double>::infinity())
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Integer; p.default_value = std::to_string(def); p.min = min; p.max = max;
    return p;
}
inline ToolParam ParamBool(const std::string & name, const std::string & description, bool def)
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Bool; p.default_value = def? "true" : "false";
    return p;
}
// a parameter shown in the form only for a value of another one: cond "name=a|b", "name!=none" or "name=" (see show_if)
inline ToolParam ShownIf(ToolParam p, const std::string & cond)
{
    p.show_if = cond;
    return p;
}
inline ToolParam ParamText(const std::string & name, const std::string & description, const std::string & def = "")
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Text; p.default_value = def;
    return p;
}
inline ToolParam ParamChoice(const std::string & name, const std::string & description, const std::vector<std::string> & choices, const std::string & def = "")
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Choice; p.choices = choices; p.default_value = def.empty() && !choices.empty()? choices[0] : def;
    return p;
}
inline ToolParam ParamData(const std::string & name, const std::string & description, const std::string & data_type, bool optional = false)
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Data; p.data_type = data_type; p.optional = optional;
    return p;
}
inline ToolParam ParamRegion(const std::string & name, const std::string & description)
{
    ToolParam p; p.name = name; p.description = description; p.type = ParamType::Region;
    return p;
}
inline ToolParam ParamFile(const std::string & name, const std::string & description, const std::string & filter = "", bool save = false)
{
    ToolParam p; p.name = name; p.description = description; p.type = save? ParamType::SaveFile : ParamType::File; p.file_filter = filter;
    return p;
}
inline ToolOutputInfo ToolOutput(const std::string & name, const std::string & data_type, const std::string & description = "")
{
    return ToolOutputInfo{name,data_type,description};
}

// --- argument values ---------------------------------------------------------------------------------------------------

// values of the parameters of a run, by name. A value is stored as it is given (number, text, data item, region, ...),
// Get converts it to the type that is asked for (see ToolValueTo)
class ToolArgs
{
    std::map<std::string,std::any> m_Values;
    // the datasets the tool asked for (GetData), for the georeference of its outputs (ToolContext::Output)
    mutable std::vector<std::pair<std::type_index,const void *>> m_Used;

public:
    void Set(const std::string & name, std::any value) { m_Values[name] = std::move(value); }
    bool Has(const std::string & name) const
    {
        auto it = m_Values.find(name);
        return it != m_Values.end() && it->second.has_value();
    }
    void Remove(const std::string & name) { m_Values.erase(name); }
    const std::any * GetAny(const std::string & name) const
    {
        auto it = m_Values.find(name);
        return (it == m_Values.end() || !it->second.has_value())? nullptr : &it->second;
    }
    const std::map<std::string,std::any> & All() const { return m_Values; }
    const std::vector<std::pair<std::type_index,const void *>> & Used() const { return m_Used; }

    // text of a value (numbers, bools, texts, data item names)
    std::string GetText(const std::string & name, const std::string & def = "") const;
    double GetNumber(const std::string & name, double def = 0.0) const;
    bool GetBool(const std::string & name, bool def = false) const;

    // the dataset of a parameter: a data item, a data item name or a pointer to the data
    template<typename T>
    T * GetData(const std::string & name) const;

    template<typename T>
    T Get(const std::string & name, T def = T()) const;
};

inline std::string ToolArgs::GetText(const std::string & name, const std::string & def) const
{
    const std::any * a = GetAny(name);
    if(a == nullptr)
    {
        return def;
    }
    if(const std::string * s = std::any_cast<std::string>(a)) return *s;
    if(const char * const * s = std::any_cast<const char *>(a)) return std::string(*s);
    if(const double * d = std::any_cast<double>(a)) { std::ostringstream o; o << *d; return o.str(); }
    if(const float * d = std::any_cast<float>(a)) { std::ostringstream o; o << *d; return o.str(); }
    if(const int * i = std::any_cast<int>(a)) return std::to_string(*i);
    if(const bool * b = std::any_cast<bool>(a)) return *b? "true" : "false";
    if(const std::shared_ptr<DataItem> * d = std::any_cast<std::shared_ptr<DataItem>>(a)) return (*d)? (*d)->Name() : def;
    return def;
}

inline double ToolArgs::GetNumber(const std::string & name, double def) const
{
    const std::any * a = GetAny(name);
    if(a == nullptr)
    {
        return def;
    }
    if(const double * d = std::any_cast<double>(a)) return *d;
    if(const float * d = std::any_cast<float>(a)) return *d;
    if(const int * i = std::any_cast<int>(a)) return *i;
    if(const bool * b = std::any_cast<bool>(a)) return *b? 1.0 : 0.0;
    std::string s = GetText(name,"");
    if(s.empty())
    {
        return def;
    }
    try
    {
        return std::stod(s);
    }catch(...)
    {
        return def;
    }
}

inline bool ToolArgs::GetBool(const std::string & name, bool def) const
{
    const std::any * a = GetAny(name);
    if(a == nullptr)
    {
        return def;
    }
    if(const bool * b = std::any_cast<bool>(a)) return *b;
    std::string s = GetText(name,"");
    if(s == "true" || s == "1" || s == "yes" || s == "on") return true;
    if(s == "false" || s == "0" || s == "no" || s == "off") return false;
    return def;
}

template<typename T>
inline T * ToolArgs::GetData(const std::string & name) const
{
    const std::any * a = GetAny(name);
    if(a == nullptr)
    {
        return nullptr;
    }
    T * out = nullptr;
    if(const std::shared_ptr<DataItem> * d = std::any_cast<std::shared_ptr<DataItem>>(a)) out = (*d)? (*d)->As<T>() : nullptr;
    else if(T * const * p = std::any_cast<T*>(a)) out = *p;
    else if(const T * const * p = std::any_cast<const T*>(a)) out = const_cast<T*>(*p);
    else if(const std::string * s = std::any_cast<std::string>(a)) out = GetDataCatalog().FindData<T>(*s);
    if(out != nullptr)
    {
        m_Used.emplace_back(std::type_index(typeid(T)),out);
    }
    return out;
}

// conversion of a stored value to an argument type, specialize for new types
template<typename T, typename ENABLE = void>
struct ToolValueTo
{
    static T Convert(const ToolArgs & args, const std::string & name, const T & def)
    {
        const std::any * a = args.GetAny(name);
        if(a != nullptr)
        {
            if(const T * v = std::any_cast<T>(a))
            {
                return *v;
            }
        }
        return def;
    }
};
template<typename T>
struct ToolValueTo<T,std::enable_if_t<std::is_arithmetic_v<T> && !std::is_same_v<T,bool>>>
{
    static T Convert(const ToolArgs & args, const std::string & name, const T & def) { return (T)(args.GetNumber(name,(double)(def))); }
};
template<>
struct ToolValueTo<bool>
{
    static bool Convert(const ToolArgs & args, const std::string & name, const bool & def) { return args.GetBool(name,def); }
};
template<>
struct ToolValueTo<std::string>
{
    static std::string Convert(const ToolArgs & args, const std::string & name, const std::string & def) { return args.GetText(name,def); }
};

template<typename T>
inline T ToolArgs::Get(const std::string & name, T def) const
{
    return ToolValueTo<T>::Convert(*this,name,def);
}

// --- running a tool ----------------------------------------------------------------------------------------------------

// what a whole program sees of the tools that run (the page of the browser: a progress bar and a cancel button, for the
// tools a script runs too): every Progress of every tool is passed on, and a cancel of all stops every tool that asks
struct ToolObserver
{
    std::atomic<void (*)(double fraction, const char * status)> progress{nullptr};
    std::atomic<bool> cancel_all{false};
};
inline ToolObserver & GetToolObserver()
{
    static ToolObserver o;
    return o;
}

// a table of numbers a tool reports while it runs, row by row (the water balance of a flood simulation, ...: the
// "[series]" lines of a model, common/ffrun.h); the first column is the x of a chart
struct ToolSeries
{
    std::string name;
    std::vector<std::string> columns;
    std::vector<std::vector<double>> rows;
};

class ToolContext
{
    mutable std::mutex m_Mutex;
    std::vector<std::string> m_Log;
    std::string m_Status;
    std::vector<std::shared_ptr<DataItem>> m_Outputs;
    std::vector<ToolSeries> m_Series;
    size_t m_SeriesRows = 0;   // (rows added, for a view that redraws only when there are new ones)

public:
    ToolArgs args;
    std::atomic<double> progress{0.0};
    std::atomic<bool> cancel{false};
    std::string error;
    std::string result_text;           // a short result (for tools that return a value instead of data)
    std::string output_category;       // category of the outputs in the catalog (the tool category when empty)
    std::string output_prefix;         // prefix of the names of the outputs
    bool add_to_catalog = true;
    std::function<void(const std::string &)> on_log;   // also called for every log line (for example to print it)

    void Log(const std::string & line)
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Log.push_back(line);
        }
        if(on_log)
        {
            on_log(line);
        }
    }
    void Progress(double fraction, const std::string & status = "")
    {
        progress = std::max(0.0,std::min(1.0,fraction));
        if(!status.empty())
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Status = status;
        }
        if(auto f = GetToolObserver().progress.load())
        {
            f(progress,status.c_str());
        }
    }
    bool Cancelled() const { return cancel || GetToolObserver().cancel_all; }

    std::string Status() const { std::lock_guard<std::mutex> lock(m_Mutex); return m_Status; }
    // the lines of the log from from on, at most count of them
    std::vector<std::string> LogLines(size_t from = 0, size_t count = std::string::npos) const
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        if(from >= m_Log.size())
        {
            return {};
        }
        size_t to = from + std::min(count,m_Log.size() - from);
        return std::vector<std::string>(m_Log.begin() + from,m_Log.begin() + to);
    }
    size_t LogSize() const { std::lock_guard<std::mutex> lock(m_Mutex); return m_Log.size(); }
    std::vector<std::shared_ptr<DataItem>> Outputs() const { std::lock_guard<std::mutex> lock(m_Mutex); return m_Outputs; }

    // a row of a series (made by its first row, whose columns it keeps; a row with other columns starts it again). A
    // long series keeps every second row when it reaches 4000, so a chart of a long run stays light
    void AddSeriesRow(const std::string & name, const std::vector<std::pair<std::string,double>> & values)
    {
        if(values.empty()) return;
        std::lock_guard<std::mutex> lock(m_Mutex);
        auto it = std::find_if(m_Series.begin(),m_Series.end(),[&name](const ToolSeries & t) { return t.name == name; });
        if(it == m_Series.end())
        {
            m_Series.push_back(ToolSeries{name,{},{}});
            it = m_Series.end() - 1;
        }
        std::vector<std::string> cols;
        std::vector<double> row;
        for(const auto & v : values) { cols.push_back(v.first); row.push_back(v.second); }
        if(cols != it->columns)
        {
            it->columns = cols;
            it->rows.clear();
        }
        if(it->rows.size() >= 4000)
        {
            std::vector<std::vector<double>> half;
            for(size_t i = 0; i < it->rows.size(); i += 2) half.push_back(std::move(it->rows[i]));
            it->rows = std::move(half);
        }
        it->rows.push_back(std::move(row));
        m_SeriesRows++;
    }
    std::vector<ToolSeries> Series() const { std::lock_guard<std::mutex> lock(m_Mutex); return m_Series; }
    size_t SeriesRows() const { std::lock_guard<std::mutex> lock(m_Mutex); return m_SeriesRows; }

    // an output of the tool, added to the catalog (when add_to_catalog) and to the outputs of the run
    void AddOutput(const std::shared_ptr<DataItem> & item)
    {
        if(!item)
        {
            return;
        }
        if(add_to_catalog)
        {
            GetDataCatalog().Add(item);
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Outputs.push_back(item);
    }

    template<typename T>
    std::shared_ptr<DataItem> Output(T * data, const std::string & name, const std::string & description = "", const std::string & source = "")
    {
        if(data == nullptr)
        {
            return nullptr;
        }
        // an output on the grid of an input, that the algorithm left without a coordinate system, gets that of the input
        const DataTypeInfo * type = DataTypeRegistry::Get().Find(std::type_index(typeid(T)));
        if(type != nullptr && type->inherit_reference)
        {
            for(const auto & used : args.Used())
            {
                if(used.first == std::type_index(typeid(T)) && used.second != data && type->inherit_reference(data,used.second)) break;
            }
        }
        auto nk = DataTypeNameKind<T>();
        auto item = std::make_shared<TypedDataItem<T>>(DataHolder<T>(data),nk.first,nk.second);
        item->SetName(output_prefix + name);
        item->SetCategory(output_category);
        item->SetDescription(description);
        item->SetSource(source);
        AddOutput(item);
        return item;
    }
};

struct ToolInfo
{
    std::string id;              // unique, also the name of the function in the scripting language (letters, digits and _)
    std::string name;            // shown to the user
    std::string category;        // path, levels separated by / (for example Hazard/Flood)
    std::string description;
    std::vector<std::string> keywords;
    std::vector<ToolParam> params;
    std::vector<ToolOutputInfo> outputs;
    std::string origin;          // where the tool comes from (C++, Script, Hazard model, ...)
    bool script_function = true; // register a function for it in the scripting language
    std::function<bool(ToolContext &)> run;

    const ToolParam * Param(const std::string & n) const
    {
        for(const ToolParam & p : params)
        {
            if(p.name == n)
            {
                return &p;
            }
        }
        return nullptr;
    }

    // every word of the search text is found in the name, id, category, description or keywords
    bool Matches(const std::string & query) const
    {
        auto lower = [](std::string s){ std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); }); return s; };
        std::string hay = lower(name + " " + id + " " + category + " " + description + " " + origin);
        for(const std::string & k : keywords)
        {
            hay += " " + lower(k);
        }
        std::string q = lower(query);
        size_t pos = 0;
        while(pos < q.size())
        {
            size_t end = q.find(' ',pos);
            if(end == std::string::npos)
            {
                end = q.size();
            }
            std::string word = q.substr(pos,end-pos);
            if(!word.empty() && hay.find(word) == std::string::npos)
            {
                return false;
            }
            pos = end + 1;
        }
        return true;
    }

    // set the defaults of all parameters that have no value
    void ApplyDefaults(ToolArgs & args) const
    {
        for(const ToolParam & p : params)
        {
            if(!args.Has(p.name) && !p.default_value.empty())
            {
                args.Set(p.name,p.default_value);
            }
        }
    }

    // check the values before running: required parameters, ranges, choices. Returns an empty string when all is fine
    std::string Validate(const ToolArgs & args) const
    {
        for(const ToolParam & p : params)
        {
            bool has = args.Has(p.name) && !(args.GetText(p.name,"").empty() && p.type != ParamType::Data && p.type != ParamType::Region);
            if(!has)
            {
                if(!p.optional && p.default_value.empty())
                {
                    return "No value for " + p.Label();
                }
                continue;
            }
            if(p.type == ParamType::Number || p.type == ParamType::Integer)
            {
                double v = args.GetNumber(p.name,std::numeric_limits<double>::quiet_NaN());
                if(v != v)
                {
                    return p.Label() + " must be a number";
                }
                if(v < p.min || v > p.max)
                {
                    std::ostringstream o;
                    o << p.Label() << " must be between " << p.min << " and " << p.max;
                    return o.str();
                }
            }
            if(p.type == ParamType::Choice && !p.choices.empty())
            {
                std::string v = args.GetText(p.name,"");
                //a level of detail can also be a resolution in meters (10m, 2.5m)
                bool detail = std::find(p.choices.begin(),p.choices.end(),"veryhigh") != p.choices.end();
                bool meters = detail && v.size() > 1 && v.back() == 'm' && v.find_first_not_of("0123456789.") == v.size() - 1;
                if(!meters && std::find(p.choices.begin(),p.choices.end(),v) == p.choices.end())
                {
                    return p.Label() + " must be one of the choices";
                }
            }
        }
        return "";
    }

    // run with the given values (defaults applied, checked)
    bool Run(ToolContext & ctx) const
    {
        ApplyDefaults(ctx.args);
        std::string err = Validate(ctx.args);
        if(!err.empty())
        {
            ctx.error = err;
            return false;
        }
        if(ctx.output_category.empty())
        {
            ctx.output_category = category;
        }
        if(!run)
        {
            ctx.error = "The tool " + name + " can not be run";
            return false;
        }
        try
        {
            bool ok = run(ctx);
            if(!ok && ctx.error.empty())
            {
                ctx.error = "The tool " + name + " failed";
            }
            if(ok)
            {
                ctx.progress = 1.0;
            }
            return ok;
        }catch(std::exception & e)
        {
            ctx.error = e.what();
        }catch(...)
        {
            ctx.error = "Unknown error in " + name;
        }
        return false;
    }
};

class ToolRegistry
{
    mutable std::recursive_mutex m_Mutex;
    std::deque<ToolInfo> m_Tools;
    std::atomic<size_t> m_Version{0};
    std::vector<std::function<void(const ToolInfo &)>> m_OnRegister;

public:
    static ToolRegistry & Get()
    {
        static ToolRegistry reg;
        return reg;
    }

    size_t Version() const { return m_Version; }

    // called for every tool that is registered (also for the ones registered before), for example to add it to the
    // scripting language
    void OnRegister(std::function<void(const ToolInfo &)> f)
    {
        //the stored tools themselves (the listener may keep their address, the registry keeps them in place)
        std::vector<const ToolInfo *> existing;
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            m_OnRegister.push_back(f);
            for(const ToolInfo & t : m_Tools)
            {
                existing.push_back(&t);
            }
        }
        for(const ToolInfo * t : existing)
        {
            f(*t);
        }
    }

    // register a tool (a tool with the same id is replaced)
    const ToolInfo & Register(const ToolInfo & info)
    {
        ToolInfo * stored = nullptr;
        std::vector<std::function<void(const ToolInfo &)>> listeners;
        {
            std::lock_guard<std::recursive_mutex> lock(m_Mutex);
            for(ToolInfo & t : m_Tools)
            {
                if(t.id == info.id)
                {
                    t = info;
                    stored = &t;
                    break;
                }
            }
            if(stored == nullptr)
            {
                m_Tools.push_back(info);
                stored = &m_Tools.back();
            }
            listeners = m_OnRegister;
        }
        m_Version++;
        for(auto & f : listeners)
        {
            f(*stored);
        }
        return *stored;
    }

    const ToolInfo * Find(const std::string & id) const
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        for(const ToolInfo & t : m_Tools)
        {
            if(t.id == id)
            {
                return &t;
            }
        }
        return nullptr;
    }

    std::vector<const ToolInfo *> All() const
    {
        std::lock_guard<std::recursive_mutex> lock(m_Mutex);
        std::vector<const ToolInfo *> ret;
        for(const ToolInfo & t : m_Tools)
        {
            ret.push_back(&t);
        }
        return ret;
    }

    // tools matching the search text, sorted by category and name
    std::vector<const ToolInfo *> Search(const std::string & query) const
    {
        std::vector<const ToolInfo *> ret;
        for(const ToolInfo * t : All())
        {
            if(t->Matches(query))
            {
                ret.push_back(t);
            }
        }
        std::sort(ret.begin(),ret.end(),[](const ToolInfo * a, const ToolInfo * b){
            return a->category == b->category? a->name < b->name : a->category < b->category;
        });
        return ret;
    }

    std::vector<std::string> Categories() const
    {
        std::vector<std::string> ret;
        for(const ToolInfo * t : All())
        {
            if(std::find(ret.begin(),ret.end(),t->category) == ret.end())
            {
                ret.push_back(t->category);
            }
        }
        std::sort(ret.begin(),ret.end());
        return ret;
    }

    // run a tool directly (in this thread), with argument values as text by name
    bool Run(const std::string & id, ToolContext & ctx) const
    {
        const ToolInfo * t = Find(id);
        if(t == nullptr)
        {
            ctx.error = "No tool " + id;
            return false;
        }
        return t->Run(ctx);
    }
};

inline ToolRegistry & GetToolRegistry()
{
    return ToolRegistry::Get();
}

// --- binding of C++ functions ------------------------------------------------------------------------------------------

// the parameter type that fits a C++ argument type (used to fill in the type of parameters that only have a name)
template<typename A>
struct ToolParamTypeOf
{
    using T = std::remove_cv_t<std::remove_pointer_t<std::remove_cv_t<std::remove_reference_t<A>>>>;
    static ParamType Type()
    {
        if constexpr(std::is_same_v<T,bool>) return ParamType::Bool;
        else if constexpr(std::is_integral_v<T>) return ParamType::Integer;
        else if constexpr(std::is_floating_point_v<T>) return ParamType::Number;
        else if constexpr(std::is_same_v<T,std::string>) return ParamType::Text;
        else return ParamType::Data;
    }
    static std::string DataType() { return DataTypeNameKind<T>().first; }
};

// conversion of a parameter value to a C++ argument: datasets by pointer or reference, other values by value
template<typename A>
struct ToolArgConvert
{
    using D = std::remove_cv_t<std::remove_reference_t<A>>;
    using Stored = std::conditional_t<std::is_pointer_v<D> || std::is_reference_v<A>,std::remove_cv_t<std::remove_pointer_t<D>> *,D>;

    static Stored Get(const ToolArgs & args, const ToolParam & p)
    {
        if constexpr(std::is_pointer_v<D> || std::is_reference_v<A>)
        {
            if constexpr(std::is_arithmetic_v<std::remove_cv_t<std::remove_pointer_t<D>>> || std::is_same_v<std::remove_cv_t<std::remove_pointer_t<D>>,std::string>)
            {
                static_assert(!std::is_pointer_v<D>,"pointers to values are not supported as tool arguments");
                return nullptr;
            }else
            {
                return args.GetData<std::remove_cv_t<std::remove_pointer_t<D>>>(p.name);
            }
        }else
        {
            D def{};
            if constexpr(std::is_arithmetic_v<D>)
            {
                if(!p.default_value.empty())
                {
                    { double v = 0.0; if(TryParseNumber(p.default_value,v)) def = (D)(v); }
                }
            }
            return args.Get<D>(p.name,def);
        }
    }

    // the stored value as the argument (dereferenced for references)
    static A Pass(Stored & s)
    {
        if constexpr(std::is_reference_v<A>)
        {
            return *s;
        }else
        {
            return s;
        }
    }

    static bool IsMissing(const Stored & s)
    {
        if constexpr(std::is_pointer_v<Stored>)
        {
            return s == nullptr;
        }else
        {
            return false;
        }
    }
};

// handling of the return value of a bound function: datasets become outputs, values the result text
template<typename R, typename ENABLE = void>
struct ToolResultHandler
{
    static void Handle(ToolContext & ctx, const ToolInfo & info, R r)
    {
        if constexpr(std::is_pointer_v<R>)
        {
            using T = std::remove_cv_t<std::remove_pointer_t<R>>;
            std::string name = info.outputs.empty()? info.name : info.outputs[0].name;
            std::string desc = info.outputs.empty()? info.description : info.outputs[0].description;
            ctx.Output<T>(const_cast<T*>(r),name,desc,info.name);
        }else if constexpr(std::is_arithmetic_v<R>)
        {
            std::ostringstream o;
            o << r;
            ctx.result_text = o.str();
        }else if constexpr(std::is_same_v<R,std::string>)
        {
            ctx.result_text = r;
        }
    }
};
template<typename T>
struct ToolResultHandler<std::vector<T*>>
{
    static void Handle(ToolContext & ctx, const ToolInfo & info, std::vector<T*> r)
    {
        for(size_t i = 0; i < r.size(); i++)
        {
            std::string name = i < info.outputs.size()? info.outputs[i].name : info.name + " " + std::to_string(i+1);
            std::string desc = i < info.outputs.size()? info.outputs[i].description : "";
            ctx.Output<T>(r[i],name,desc,info.name);
        }
    }
};

template<typename R, typename... A, size_t... I>
inline bool ToolCallFunction(ToolContext & ctx, const ToolInfo & info, R(*fn)(A...), std::index_sequence<I...>)
{
    auto stored = std::make_tuple(ToolArgConvert<A>::Get(ctx.args,info.params[I])...);
    std::string missing;
    ((ToolArgConvert<A>::IsMissing(std::get<I>(stored)) && !info.params[I].optional && missing.empty()? (void)(missing = info.params[I].Label()) : (void)0), ...);
    if(!missing.empty())
    {
        ctx.error = "No dataset for " + missing;
        return false;
    }
    if constexpr(std::is_void_v<R>)
    {
        fn(ToolArgConvert<A>::Pass(std::get<I>(stored))...);
    }else
    {
        R r = fn(ToolArgConvert<A>::Pass(std::get<I>(stored))...);
        ToolResultHandler<R>::Handle(ctx,info,r);
    }
    return true;
}

// register a C++ function as a tool. info.params describes the arguments of the function in order (only the name is
// needed, the type follows from the function when it is not set)
template<typename R, typename... A>
inline const ToolInfo & RegisterFunctionTool(ToolInfo info, R(*fn)(A...))
{
    constexpr size_t n = sizeof...(A);
    info.params.resize(std::max(info.params.size(),n));
    {
        size_t i = 0;
        ((void)(
            [&](){
                ToolParam & p = info.params[i];
                if(p.name.empty())
                {
                    p.name = "arg" + std::to_string(i+1);
                }
                if(p.type == ParamType::Auto)
                {
                    p.type = ToolParamTypeOf<A>::Type();
                    if(p.type == ParamType::Data)
                    {
                        p.data_type = ToolParamTypeOf<A>::DataType();
                    }
                }
                i++;
            }()
        ), ...);
    }
    if(info.origin.empty())
    {
        info.origin = "C++";
    }
    ToolInfo copy = info;
    info.run = [fn, copy](ToolContext & ctx){
        return ToolCallFunction(ctx,copy,fn,std::index_sequence_for<A...>{});
    };
    return GetToolRegistry().Register(info);
}

// --- background runs ---------------------------------------------------------------------------------------------------

enum class ToolRunState
{
    Running = 0,
    Done = 1,
    Failed = 2,
    Cancelled = 3
};

struct ToolRun
{
    size_t id = 0;
    std::string tool_id;
    std::string tool_name;
    std::shared_ptr<ToolContext> ctx;
    std::atomic<int> state{(int)(ToolRunState::Running)};
    std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
    std::atomic<double> seconds{0.0};

    ToolRunState State() const { return (ToolRunState)(state.load()); }
    double Elapsed() const
    {
        if(State() == ToolRunState::Running)
        {
            return std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        }
        return seconds;
    }
};

class ToolRunManager
{
    std::mutex m_Mutex;
    std::vector<std::shared_ptr<ToolRun>> m_Runs;
    std::vector<std::thread> m_Threads;
    size_t m_NextId = 1;

public:
    static ToolRunManager & Get()
    {
        static ToolRunManager mgr;
        return mgr;
    }

    ~ToolRunManager()
    {
        CancelAll();
        for(std::thread & t : m_Threads)
        {
            if(t.joinable())
            {
                t.join();
            }
        }
    }

    // start a tool in the background, done is called (in the worker thread) when it has finished
    std::shared_ptr<ToolRun> Start(const std::string & tool_id, std::shared_ptr<ToolContext> ctx, std::function<void(ToolRun &)> done = nullptr)
    {
        const ToolInfo * info = GetToolRegistry().Find(tool_id);
        auto run = std::make_shared<ToolRun>();
        run->tool_id = tool_id;
        run->tool_name = info != nullptr? info->name : tool_id;
        run->ctx = ctx;
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            run->id = m_NextId++;
            m_Runs.push_back(run);
        }
        if(info == nullptr)
        {
            ctx->error = "No tool " + tool_id;
            run->state = (int)(ToolRunState::Failed);
            return run;
        }
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Threads.emplace_back(&ToolRunManager::Worker,run,*info,done);
        return run;
    }

    // runs a tool in a worker thread
    static void Worker(std::shared_ptr<ToolRun> run, ToolInfo tool, std::function<void(ToolRun &)> done)
    {
        bool ok = tool.Run(*run->ctx);
        run->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - run->started).count();
        if(run->ctx->Cancelled())
        {
            run->state = (int)(ToolRunState::Cancelled);
        }else
        {
            run->state = (int)(ok? ToolRunState::Done : ToolRunState::Failed);
        }
        if(done)
        {
            done(*run);
        }
    }

    std::vector<std::shared_ptr<ToolRun>> Runs()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        return m_Runs;
    }

    void Cancel(size_t id)
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(auto & r : m_Runs)
        {
            if(r->id == id)
            {
                r->ctx->cancel = true;
            }
        }
    }

    void CancelAll()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        for(auto & r : m_Runs)
        {
            r->ctx->cancel = true;
        }
    }

    // forget the runs that have finished
    void ClearFinished()
    {
        std::lock_guard<std::mutex> lock(m_Mutex);
        m_Runs.erase(std::remove_if(m_Runs.begin(),m_Runs.end(),[](const std::shared_ptr<ToolRun> & r){ return r->State() != ToolRunState::Running; }),m_Runs.end());
    }
};

inline ToolRunManager & GetToolRunManager()
{
    return ToolRunManager::Get();
}

#endif // TOOLREGISTRY_H
