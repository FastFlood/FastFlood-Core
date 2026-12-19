#ifndef CLITOOLS_H
#define CLITOOLS_H

/*
 * Command line programs as tools
 *
 * Every hazard model (fastflood, fastslide, fastwind, ...) is a command line program that describes its options with an
 * ArgParser (name, description, number of values, value types, value descriptions and defaults). From these options a
 * tool is generated automatically:
 *  - every option becomes a parameter of the tool (a switch for options without values, a number, a file or a text for
 *    the others), grouped in the form by its kind (automatic setup, downloads, inputs, outputs, settings),
 *  - running the tool runs the program as a separate process in its own run folder, the output of the program is
 *    shown in the log of the run, and it can be cancelled,
 *  - the files the program writes (the options ending with "out") are loaded in the data catalog when it has finished.
 * The automatic hazard setup of a model (option autohazard) gets its own short tool with an area (from the map) and the
 * other values of the option as parameters.
 *
 * Adding a program only needs a CommandLineProgram description with its options function, see RegisterCommandLineTools.
 */

#include <string>
#include "../../util/platform/fhplatform.h"
#include <vector>
#include <map>
#include <set>
#include <functional>
#include <openssl/evp.h>
#include "../../util/keytoken.h"
#include <filesystem>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <ctime>
#include <sstream>
#include <fstream>
#include "toolregistry.h"
#include "../../util/cl/clargparser.h"
#include "../../util/platform/processrun.h"
#include "../../util/platform/executablepath.h"
#include "../../geospatial/shape/boundingbox.h"
#include "../../util/textnumber.h"
#include "../ffrun.h"
#include <mutex>

struct CommandLineProgram
{
    std::string id;                             // short identifier (flood, slide, ...), used in the tool ids
    std::string executable;                     // name of the program without extension (fastflood)
    std::string name;                           // shown to the user (FastFlood)
    std::string category;                       // category of the tools (Hazard/Flood)
    std::string description;
    std::vector<std::string> keywords;
    std::function<void(ArgParser &)> options;  // adds the options of the program
    std::vector<std::string> main_outputs;      // output options written by default with the automatic setup
    // the inputs of the automatic setup the program writes (elevation, land use): written with every run and loaded
    // hidden, and the maps of the preview tool
    std::vector<std::string> input_outputs;
    // the processes of the automatic setup to choose from (the first is the default), for a program that takes them in
    // its option autohazard; empty: those of the flood model
    std::vector<std::string> processes;
    std::string prepare_option;                 // option to only prepare the inputs (the preview tool), empty: none
    // options without values offered as switches in the automatic setup ({option, label, on by default})
    struct Switch { std::string option, label; bool on = false; };
    std::vector<Switch> switches;
    // the detailed setup of the automatic tool (parameters, and the command line options made from them, with the return
    // period of the hazard and a folder for files; false and an error when it can not be made)
    std::vector<ToolParam> setup_params;
    std::function<bool(const ToolArgs &, const std::string &, const std::string &, std::vector<std::string> &, std::string &,
                       const std::function<void(const std::string &)> &)> setup_args;
};

// settings shared by all command line tools (set from the user interface or a script)
struct CommandLineSettings
{
    std::string program_dir;     // folder with the programs (empty: the folder of this executable)
    std::string run_dir;         // folder in which a folder is made for every run (empty: FastHazard/runs in the home folder)
    std::string key;             // API key passed to the programs with -key (not shown in logs)
    std::string token;           // session token passed to the programs with -token (not shown in logs)
    int cores = 0;               // number of cores (0: let the program decide)
    bool in_app = false;         // run the hazard models inside this program, in its own memory (CLIInAppModels), not as
                                 // programs of their own
};

inline CommandLineSettings & GetCommandLineSettings()
{
    static CommandLineSettings s;
    return s;
}

// the hazard models inside this program: the function of a program by its name (fastflood), or nullptr. A program that
// has the models (FastHazard links app/models: FindHazardModel of hazardmodelentries.h) sets it when it starts; the
// functions are those the programs of the models run (int main(argc, argv))
using CLIModelFunction = int (*)(int, const char **);
inline std::function<CLIModelFunction(const std::string &)> & CLIInAppModels()
{
    static std::function<CLIModelFunction(const std::string &)> find;
    return find;
}

// the token of the data downloads of the programs from an API key, as the programs make it from -key (the data server
// does not take the key itself: with the key as token, national elevation and other data come back empty)
inline std::string CLIDataTokenFromKey(const std::string & key)
{
    return FHKeyDataToken(key);
}

inline std::vector<CommandLineProgram> & GetCommandLinePrograms()
{
    static std::vector<CommandLineProgram> programs;
    return programs;
}

inline const CommandLineProgram * FindCommandLineProgram(const std::string & id)
{
    for(const CommandLineProgram & p : GetCommandLinePrograms())
    {
        if(p.id == id || p.executable == id || p.name == id)
        {
            return &p;
        }
    }
    return nullptr;
}

// --- helpers ------------------------------------------------------------------------------------------------------------

inline std::string CLILower(std::string s)
{
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return s;
}

inline bool CLIContains(const std::string & text, const std::string & word)
{
    return CLILower(text).find(word) != std::string::npos;
}

inline bool CLIEndsWith(const std::string & s, const std::string & end)
{
    return s.size() >= end.size() && s.compare(s.size() - end.size(),end.size(),end) == 0;
}

inline std::string CLIProgramPath(const CommandLineProgram & p)
{
    std::string dir = GetCommandLineSettings().program_dir;
    if(dir.empty())
    {
        dir = getExecutableDirectory();
    }
    std::string exe = p.executable + fhplatform::ExeSuffix();
    std::filesystem::path path = std::filesystem::path(dir) / exe;
    std::error_code ec;
    if(std::filesystem::exists(path,ec))
    {
        return path.string();
    }
    //not next to this executable: rely on the search path
    return exe;
}

inline std::string CLIRunRoot()
{
    std::string dir = GetCommandLineSettings().run_dir;
    if(dir.empty())
    {
        std::string home = GetHomeDirectory();
        dir = (std::filesystem::path(home.empty()? std::string(".") : home) / "FastHazard" / "runs").string();
    }
    return dir;
}

// a new, empty folder for a run of a program (runs/<id>_<date>_<time>[_n])
inline std::string CLINewRunDir(const std::string & id)
{
    std::time_t t = std::time(nullptr);
    std::tm tm_l;
    tm_l = fhplatform::LocalTime(t);
    char buf[64];
    std::strftime(buf,sizeof(buf),"%Y%m%d_%H%M%S",&tm_l);
    std::filesystem::path base = std::filesystem::path(CLIRunRoot()) / (id + "_" + buf);
    std::filesystem::path dir = base;
    std::error_code ec;
    for(int i = 2; std::filesystem::exists(dir,ec); i++)
    {
        dir = base.string() + "_" + std::to_string(i);
    }
    std::filesystem::create_directories(dir,ec);
    return dir.string();
}

// options that are not shown as parameters (handled by the tool itself or meaningless here)
inline bool CLIIsHiddenOption(const std::string & name)
{
    static const std::set<std::string> hidden = {"version","help","helpfull","key","token","use_key_cache","verbose"};
    return hidden.count(name) > 0;
}

// an option that names a file the program writes
inline bool CLIIsOutputOption(const ArgParser::OptionInfo & o)
{
    // output options end in "out"; the hydrograph of the flood model is one too
    if(o.length < 1 || !(CLIEndsWith(o.name,"out") || o.name == "hydrograph"))
    {
        return false;
    }
    if(!o.types.empty() && o.types[0].find("STRING") == std::string::npos && o.types[0] != "ANY")
    {
        return false;
    }
    std::string d = CLILower(o.description + " " + (o.subdescriptions.empty()? std::string() : o.subdescriptions[0]));
    return d.find("output") != std::string::npos || d.find("write") != std::string::npos || d.find("file") != std::string::npos
            || d.find("location") != std::string::npos || d.find("path") != std::string::npos || d.find("csv") != std::string::npos;
}

inline bool CLIIsFileValue(const std::string & type, const std::string & subdescription, const std::string & description)
{
    if(type.find("STRING") == std::string::npos && type != "ANY")
    {
        return false;
    }
    std::string d = CLILower(subdescription + " " + description);
    return d.find("file") != std::string::npos || d.find("geotiff") != std::string::npos || d.find("location") != std::string::npos
            || d.find("path") != std::string::npos || d.find(".tif") != std::string::npos || d.find("shapefile") != std::string::npos;
}

inline bool CLIIsBoundingBoxOption(const ArgParser::OptionInfo & o)
{
    if(o.length < 4 || o.subdescriptions.size() < 4)
    {
        return false;
    }
    for(int k = 0; k < 4; k++)
    {
        if(!CLIContains(o.subdescriptions[k],"bounding box"))
        {
            return false;
        }
    }
    return true;
}

inline std::string CLIOptionGroup(const ArgParser::OptionInfo & o)
{
    const std::string & n = o.name;
    if(n.rfind("auto",0) == 0)
    {
        return "Automatic setup";
    }
    if(CLIIsOutputOption(o))
    {
        return "Outputs";
    }
    if(n.rfind("d_",0) == 0 || CLIContains(o.description,"download"))
    {
        return "Downloads";
    }
    if(n.rfind("df",0) == 0 || CLIContains(o.description,"filter"))
    {
        return "Elevation filters";
    }
    if(n.rfind("cal",0) == 0 || CLIContains(o.description,"calibrat"))
    {
        return "Calibration";
    }
    if(n == "cores" || n == "bn" || n == "bs" || n == "be" || n == "bw" || CLIContains(o.description,"boundary"))
    {
        return "Settings";
    }
    for(size_t k = 0; k < o.types.size(); k++)
    {
        if(CLIIsFileValue(o.types[k],k < o.subdescriptions.size()? o.subdescriptions[k] : "",o.description))
        {
            return "Inputs";
        }
    }
    return "Settings";
}

// identifier from a description: the first two words before a bracket or comma (Return period (years) -> return_period)
inline std::string CLIIdentifierFromText(const std::string & text, const std::string & fallback)
{
    static const std::set<std::string> skip = {"of","the","a","an","in","for","to","and","or","e","g"};
    std::string t = text.substr(0,std::min(text.find('('),text.find(',')));
    std::vector<std::string> words;
    std::string cur;
    for(size_t i = 0; i <= t.size(); i++)
    {
        char c = i < t.size()? t[i] : ' ';
        if(std::isalnum((unsigned char)c))
        {
            cur += (char)std::tolower((unsigned char)c);
        }else if(!cur.empty())
        {
            if(skip.count(cur) == 0)
            {
                words.push_back(cur);
            }
            cur.clear();
        }
    }
    std::string id;
    for(size_t i = 0; i < words.size() && i < 2; i++)
    {
        id += (i > 0? "_" : "") + words[i];
    }
    if(id.empty() || std::isdigit((unsigned char)id[0]))
    {
        return fallback;
    }
    return id;
}

// first example value in a description: "(e.g. wind, or ...)" -> wind, "Scenario (flashflood, fluvialflood)" -> flashflood
inline std::string CLIExampleFromText(const std::string & text)
{
    size_t b = text.find('(');
    if(b == std::string::npos)
    {
        return "";
    }
    std::string in = text.substr(b + 1);
    std::string l = CLILower(in);
    if(l.rfind("e.g.",0) == 0)
    {
        in = in.substr(4);
    }else if(l.rfind("example",0) == 0 || l.rfind(">=",0) == 0 || l.rfind("<",0) == 0 || l.rfind("between",0) == 0)
    {
        return "";
    }
    size_t s = in.find_first_not_of(" :");
    if(s == std::string::npos)
    {
        return "";
    }
    in = in.substr(s);
    size_t e = in.find_first_of(" ,)/|");
    std::string ret = in.substr(0,e);
    if(CLILower(ret) == "or" || CLILower(ret) == "a" || CLILower(ret) == "the")
    {
        return "";
    }
    return ret;
}

// the parameter of the tool for one option of a program
inline ToolParam CLIOptionParam(const ArgParser::OptionInfo & o)
{
    ToolParam p;
    p.name = o.name;
    p.label = o.name;
    p.description = o.description;
    p.optional = !o.required;
    p.group = CLIOptionGroup(o);

    std::string defs;
    for(size_t k = 0; k < o.default_values.size(); k++)
    {
        defs += (k > 0? " " : "") + ProcessQuoteArgument(o.default_values[k]);
    }

    if(o.length == 0)
    {
        p.type = ParamType::Bool;
        p.default_value = "false";
        return p;
    }

    std::string sub = o.subdescriptions.empty()? std::string() : o.subdescriptions[0];
    std::string type = o.types.empty()? std::string("ANY") : o.types[0];
    if(o.length == 1)
    {
        if(!sub.empty() && sub != o.description)
        {
            p.description += " (" + sub + ")";
        }
        if(CLIIsOutputOption(o))
        {
            p.type = ParamType::SaveFile;
            p.file_filter = CLIContains(o.description + sub,"csv")? "csv" : "tif;tiff;gpkg;shp;csv";
        }else if(CLIIsFileValue(type,sub,o.description))
        {
            p.type = ParamType::File;
            p.file_filter = "tif;tiff;gpkg;shp;geojson;csv;json";
        }else if(type == "DOUBLE")
        {
            p.type = ParamType::Number;
        }else if(type == "INT")
        {
            p.type = ParamType::Integer;
        }else
        {
            p.type = ParamType::Text;
        }
        if(CLIContains(sub,"low medium or high") || CLIContains(sub,"low, medium or high") || CLIContains(sub,"veryhigh"))
        {
            //the level of detail (resolution): a level, or a resolution in meters (10m)
            p.type = ParamType::Choice;
            p.choices = {"low","medium","high","veryhigh"};
        }
        p.default_value = defs;
        return p;
    }

    //several values: one text with the values separated by spaces, the description lists them
    p.type = ParamType::Text;
    p.description += " [" + std::to_string(o.length) + " values:";
    for(int k = 0; k < o.length; k++)
    {
        std::string sd = k < (int)o.subdescriptions.size()? o.subdescriptions[k] : std::string("value");
        std::string tp = k < (int)o.types.size()? o.types[k] : std::string("");
        p.description += std::string(k > 0? ";" : "") + " " + sd + (tp.empty()? "" : " (" + tp + ")");
    }
    p.description += "]";
    if(CLIIsBoundingBoxOption(o))
    {
        p.description += " The area can be taken from the map view.";
    }
    p.default_value = defs;
    return p;
}

// values of a region as text (west, north, east, south: the upper left and lower right corner)
inline bool CLIRegionFromArgs(const ToolArgs & args, const std::string & name, double & ulx, double & uly, double & brx, double & bry)
{
    const std::any * a = args.GetAny(name);
    if(a == nullptr)
    {
        return false;
    }
    if(const BoundingBox * b = std::any_cast<BoundingBox>(a))
    {
        ulx = b->GetMinX(); brx = b->GetMaxX();
        uly = b->GetMaxY(); bry = b->GetMinY();
        return b->GetSizeX() > 0.0 && b->GetSizeY() > 0.0;
    }
    //text: four numbers (west south east north, as a region is given in the forms)
    std::string text = args.GetText(name,"");
    for(char & c : text)
    {
        if(c == ',' || c == ';')
        {
            c = ' ';
        }
    }
    std::istringstream is(text);
    double w,s,e,n;
    if(!(is >> w >> s >> e >> n))
    {
        return false;
    }
    ulx = std::min(w,e); brx = std::max(w,e);
    uly = std::max(s,n); bry = std::min(s,n);
    return brx > ulx && uly > bry;
}

inline std::string CLIFormatNumber(double v)
{
    std::ostringstream os;
    os.precision(10);
    os << v;
    return os.str();
}

// --- running ------------------------------------------------------------------------------------------------------------

// files of the run folder that can be loaded as data
inline std::vector<std::string> CLIDataFilesIn(const std::string & dir)
{
    static const std::set<std::string> ext = {".tif",".tiff",".gpkg",".shp",".geojson",".csv",".map",".asc",".nc"};
    std::vector<std::string> ret;
    std::error_code ec;
    for(const auto & e : std::filesystem::directory_iterator(dir,ec))
    {
        if(e.is_regular_file(ec) && ext.count(CLILower(e.path().extension().string())) > 0)
        {
            ret.push_back(e.path().string());
        }
    }
    std::sort(ret.begin(),ret.end());
    return ret;
}

// runs a program with arguments in a run folder, logs its output and loads the output files
// outputs: the files the program is asked to write (relative to the run folder or absolute)
inline std::vector<ArgParser::OptionInfo> CLIProgramOptions(const CommandLineProgram & prog);

// a readable name of an output option, with its unit ("Maximum water height (m)" for -whout): known names for the main
// outputs, else made from the description of the option, so the outputs of every model get a name
inline std::string CLIOutputTitle(const ArgParser::OptionInfo & o)
{
    static const std::map<std::string,std::string> known = {
        {"whout","Maximum water height (m)"},{"qout","Peak discharge (m3/s)"},{"vout","Peak velocity (m/s)"},
        {"vxout","Peak velocity x (m/s)"},{"vyout","Peak velocity y (m/s)"},{"atout","Flood arrival time (h)"},
        {"bcondout","Discharge boundary conditions"},{"channelout","River network"},{"culvertsout","Culverts"},
        {"swdout","Stormwater drainage"},{"reservoirout","Reservoirs"},{"hydrograph","Hydrograph"},{"dout","Elevation (m)"},
        {"dlrout","Elevation, model grid (m)"},{"dchout","Elevation with channels (m)"},{"rainout","Rainfall (mm/h)"},
        {"ruout","Runoff (mm/h)"},{"catchout","Catchments"},{"drainageareaout","Drainage area (km2)"},
        {"chwout","Channel width (m)"},{"chhout","Channel depth (m)"},{"manout","Manning roughness"},
        {"ksatout","Infiltration capacity (mm/h)"},{"luout","Land use"},
        // FastWind: a base name, the program adds the height of every layer: wind_speed_6m.tif, wind_velocity_vx_6m.tif
        {"vtotout","Wind speed (m/s)"},{"gout","Wind gust (m/s)"},{"pout","Wind pressure (Pa)"},{"vxyzout","Wind velocity (m/s)"},
        // FastTsunami
        {"waveout","Tsunami wave height (m)"},{"inunout","Tsunami inundation depth (m)"},{"arrivalout","Tsunami arrival time (min)"},
        {"initout","Initial sea surface change (m)"},{"floorout","Elevation after the event (m)"},{"oceanwaveout","Tsunami wave height, ocean grid (m)"},
        {"oceanarrivalout","Tsunami arrival time, ocean grid (min)"},{"oceandout","Elevation and bathymetry, ocean grid (m)"}};
    auto it = known.find(o.name);
    if(it != known.end())
    {
        return it->second;
    }
    std::string d = o.description;
    std::string low = CLILower(d);
    for(const char * pre : {"provide an output filename for the ","provide an output filename for ","provid an output filename for ",
                            "output file for the ","output file for ",
                            "output filename for ","write the ","writes ","write ","outputs the ","outputs ","output the ","output "})
    {
        if(low.rfind(pre,0) == 0)
        {
            d = d.substr(std::strlen(pre));
            low = CLILower(d);
            break;
        }
    }
    for(const char * cut : {" to a geotiff file"," to a geotiff",", only valid"," at file location"})
    {
        size_t p = low.find(cut);
        if(p != std::string::npos)
        {
            d = d.substr(0,p);
            low = CLILower(d);
        }
    }
    static const std::pair<const char *,const char *> units[] = {{"(cubic meter per second)","(m3/s)"},{"(meter per second)","(m/s)"},
        {"(meters)","(m)"},{"(meter)","(m)"},{"(hours)","(h)"},{"(hour)","(h)"},{"(millimeter)","(mm)"}};
    for(const auto & u : units)
    {
        size_t p = CLILower(d).find(u.first);
        if(p != std::string::npos) d = d.substr(0,p) + u.second + d.substr(p + std::strlen(u.first));
    }
    //sentence case, abbreviations (UTCI, WBGT) kept
    std::string out, word;
    auto flush = [&]()
    {
        bool upper = word.size() > 1;
        for(char ch : word) upper = upper && !std::islower((unsigned char)(ch));
        if(!upper) word = CLILower(word);
        out += word;
        word.clear();
    };
    for(char ch : d)
    {
        if(ch == ' ') { flush(); out += ' '; }
        else word += ch;
    }
    flush();
    while(!out.empty() && (out.back() == ' ' || out.back() == '.' || out.back() == ',')) out.pop_back();
    if(out.empty())
    {
        return o.name;
    }
    out[0] = (char)(std::toupper((unsigned char)(out[0])));
    return out;
}

// a file name from a title: "maximum_water_height" for "Maximum water height (m)"
inline std::string CLIOutputSlug(const std::string & title)
{
    std::string t = CLILower(title.substr(0,title.find(" (")));
    std::string s;
    for(char ch : t)
    {
        if(std::isalnum((unsigned char)(ch))) s += ch;
        else if(!s.empty() && s.back() != '_') s += '_';
    }
    while(!s.empty() && s.back() == '_') s.pop_back();
    if(s.size() > 60) s = s.substr(0,60);
    return s.empty()? std::string("output") : s;
}

// the outputs of the automatic tool: the main outputs and the inputs the program writes
inline std::vector<std::string> CLIAutoOutputs(const CommandLineProgram & prog)
{
    std::vector<std::string> r = prog.main_outputs;
    for(const std::string & o : prog.input_outputs)
    {
        if(std::find(r.begin(),r.end(),o) == r.end()) r.push_back(o);
    }
    return r;
}

// the default file of an output: from its readable name, with the extension of what it writes (vectors, tables, maps)
inline std::string CLIOutputFileName(const ArgParser::OptionInfo & oi)
{
    std::string file = CLIOutputSlug(CLIOutputTitle(oi));
    std::string desc = oi.description;
    for(const std::string & ad : oi.subdescriptions) desc += " " + ad;
    static const std::set<std::string> vector_outputs = {"bcondout","channelout","culvertsout","swdout","reservoirout","catchout","osmout","globalrivertestout"};
    if(vector_outputs.count(oi.name) > 0 || CLIContains(desc,"geojson") || CLIContains(desc,"shapefile") || CLIContains(oi.description,"shapes"))
    {
        return file + ".geojson";
    }
    if(CLIContains(desc,"csv") || CLIContains(desc,"table") || CLIContains(desc,"timeseries") || CLIContains(desc,"hydrograph"))
    {
        return file + ".csv";
    }
    return file + ".tif";
}

// a "[series] <name> | <column>=<value> | ..." line of a model (common/ffrun.h, FFSeriesLine): its name and values;
// false for any other line
inline bool CLIParseSeriesLine(const std::string & line, std::string & name, std::vector<std::pair<std::string,double>> & values)
{
    static const std::string tag = "[series] ";
    if(line.compare(0,tag.size(),tag) != 0) return false;
    values.clear();
    std::stringstream ss(line.substr(tag.size()));
    std::string part;
    bool first = true;
    while(std::getline(ss,part,'|'))
    {
        part.erase(0,part.find_first_not_of(' '));
        part.erase(part.find_last_not_of(' ') + 1);
        if(first) { name = part; first = false; continue; }
        size_t eq = part.rfind('=');
        double v;
        if(eq == std::string::npos || !TryParseNumber(part.substr(eq + 1),v)) continue;
        values.push_back({part.substr(0,eq),v});
    }
    return !name.empty() && !values.empty();
}

// the series a run reported (the water balance, ...) as csv files in its folder (water_balance.csv), to open in a
// spreadsheet or to compare runs
inline void CLIWriteSeries(const ToolContext & ctx, const std::string & run_dir)
{
    for(const ToolSeries & t : ctx.Series())
    {
        std::string file = t.name;
        std::transform(file.begin(),file.end(),file.begin(),[](unsigned char ch){ return std::isalnum(ch)? (char)(std::tolower(ch)) : '_'; });
        std::ofstream f((std::filesystem::path(run_dir) / (file + ".csv")).string());
        if(!f.good()) continue;
        for(size_t k = 0; k < t.columns.size(); k++) f << (k > 0? "," : "") << '"' << t.columns[k] << '"';
        f << "\n";
        f.precision(10);
        for(const std::vector<double> & r : t.rows)
        {
            for(size_t k = 0; k < r.size(); k++) f << (k > 0? "," : "") << r[k];
            f << "\n";
        }
    }
}

// the arguments of a run inside this program: a file or folder given without a folder (dem.tif, out/wh.tif) is one of
// the folder of the run, as for a program started in that folder (a model inside this program shares its current folder)
inline std::vector<std::string> CLIArgsInFolder(const std::vector<std::string> & args, const std::string & run_dir)
{
    std::vector<std::string> r = args;
    for(size_t i = 1; i < r.size(); i++)
    {
        const std::string & a = r[i];
        const bool option_value = r[i - 1].size() > 1 && r[i - 1][0] == '-' && !(a.size() > 1 && a[0] == '-');
        // (a key or token is never a file, also with dots in it)
        if(r[i - 1] == "-key" || r[i - 1] == "-token") continue;
        if(!option_value || a.empty() || a.find_first_of("(),;=<>\"") != std::string::npos || a.find("://") != std::string::npos)
        {
            continue;
        }
        double number;
        if(TryParseNumber(a,number))
        {
            continue;
        }
        std::filesystem::path pa(a);
        std::error_code ec;
        const bool path_like = pa.has_extension() || a.find('/') != std::string::npos || a.find('\\') != std::string::npos ||
                               std::filesystem::exists(std::filesystem::path(run_dir) / pa,ec);
        if(path_like && pa.is_relative())
        {
            r[i] = (std::filesystem::path(run_dir) / pa).string();
        }
    }
    return r;
}

// runs a model inside this program on this thread (CommandLineSettings::in_app): with its own output, folder and stop
// (common/ffrun.h), so several run at once. The result as from a program; on_line gets the lines of its output, from
// any of its threads (one at a time)
inline ProcessResult CLIRunInApp(CLIModelFunction model, const std::string & program, const std::vector<std::string> & args,
                                 const std::string & run_dir, const std::function<void(const std::string &)> & on_line,
                                 const std::function<bool()> & cancel)
{
    ProcessResult res;
    std::mutex lines;
    FFRunContext run;
    run.folder = run_dir;
    run.print = [&](const std::string & line)
    {
        std::lock_guard<std::mutex> lock(lines);
        on_line(line);
    };
    run.stop_asked = cancel;
    std::vector<std::string> all = {program};
    for(const std::string & a : CLIArgsInFolder(args,run_dir))
    {
        all.push_back(a);
    }
    std::vector<const char *> argv;
    for(const std::string & a : all)
    {
        argv.push_back(a.c_str());
    }
    res.started = true;
    try
    {
        FFRunScope scope(run);
        res.exit_code = model((int)(argv.size()),argv.data());
    }catch(const std::exception & e)
    {
        res.exit_code = -1;
        res.error = program + " stopped: " + e.what();
    }catch(...)
    {
        res.exit_code = -1;
        res.error = program + " stopped with an error";
    }
    res.killed = run.stop.load();
    return res;
}

inline bool CLIRunProgram(ToolContext & ctx, const CommandLineProgram & prog, std::vector<std::string> args, const std::vector<std::string> & outputs, bool load_outputs, std::string run_dir = "")
{
    CommandLineSettings & settings = GetCommandLineSettings();
    if(run_dir.empty())
    {
        run_dir = CLINewRunDir(prog.id);
    }

    bool has_key = std::find(args.begin(),args.end(),"-key") != args.end();
    if(!has_key && !settings.key.empty())
    {
        args.push_back("-key");
        args.push_back(settings.key);
    }
    bool has_token = std::find(args.begin(),args.end(),"-token") != args.end();
    if(!has_token && !settings.token.empty())
    {
        args.push_back("-token");
        args.push_back(settings.token);
    }
    if(settings.cores > 0 && std::find(args.begin(),args.end(),"-cores") == args.end())
    {
        args.push_back("-cores");
        args.push_back(std::to_string(settings.cores));
    }

    std::string exe = CLIProgramPath(prog);
    //the GPU options are in the GPU build of a program (fastflood_gpu)
    if(std::find(args.begin(),args.end(),"-gpu") != args.end() || std::find(args.begin(),args.end(),"-gpudevice") != args.end())
    {
        CommandLineProgram gp = prog;
        gp.executable = prog.executable + "_gpu";
        std::string gexe = CLIProgramPath(gp);
        std::error_code gec;
        if(std::filesystem::exists(gexe,gec))
        {
            exe = gexe;
        }else
        {
            ctx.Log("The GPU options need " + gp.executable + " next to " + prog.executable + ", running on the CPU");
            args.erase(std::remove_if(args.begin(),args.end(),[](const std::string & a){ return a == "-gpu"; }),args.end());
        }
    }

    //the command as shown in the log, without the key
    std::string shown = ProcessQuoteArgument(exe);
    for(size_t i = 0; i < args.size(); i++)
    {
        bool secret = i > 0 && (args[i-1] == "-key" || args[i-1] == "-token");
        shown += " " + (secret? std::string("<KEY>") : ProcessQuoteArgument(args[i]));
    }
    ctx.Log("Run folder: " + run_dir);
    ctx.Log("> " + shown);
    ctx.Progress(0.0,"Running " + prog.name);

    {
        //the command, to repeat the run by hand
        std::ofstream f((std::filesystem::path(run_dir) / "command.txt").string());
        if(f.good())
        {
            f << shown << std::endl;
        }
    }

    std::ofstream logfile((std::filesystem::path(run_dir) / "log.txt").string());
    auto on_line = [&ctx, &logfile](const std::string & line)
    {
        if(logfile.good())
        {
            logfile << line << "\n";
        }
        //the numbers the model reports while it runs (the water balance, ...): a table of the run, not lines of its log
        std::string series;
        std::vector<std::pair<std::string,double>> values;
        if(CLIParseSeriesLine(line,series,values))
        {
            ctx.AddSeriesRow(series,values);
            return;
        }
        ctx.Log(line);
        //programs that report a percentage
        size_t pc = line.find('%');
        if(pc != std::string::npos && pc > 0)
        {
            size_t b = pc;
            while(b > 0 && (std::isdigit((unsigned char)line[b-1]) || line[b-1] == '.'))
            {
                b--;
            }
            if(b < pc)
            {
                double v = -1.0;
                if(TryParseNumber(line.substr(b,pc - b),v) && v >= 0.0 && v <= 100.0)
                {
                    ctx.Progress(v/100.0);
                }
            }
        }
    };
    auto cancel = [&ctx]()
    {
        return ctx.Cancelled();
    };

    //inside this program when asked and it has the model (not the GPU builds, which are programs of their own), else
    //its program
    CLIModelFunction in_app = settings.in_app && CLIInAppModels() && exe == CLIProgramPath(prog)? CLIInAppModels()(prog.executable) : nullptr;
    ProcessResult res;
    if(in_app != nullptr)
    {
        res = CLIRunInApp(in_app,prog.executable,args,run_dir,on_line,cancel);
    }else
    {
        ProcessRunner runner;
        runner.working_dir = run_dir;
        runner.on_line = on_line;
        runner.cancel = cancel;
        res = runner.Run(exe,args);
    }
    if(!res.started || (res.exit_code == 127 && !res.error.empty()))
    {
        ctx.error = res.error.empty()? ("Could not start " + exe) : res.error;
        ctx.Log(ctx.error);
        if(fhplatform::Caps().run_programs)
        {
            ctx.Log("Set the folder with the programs in the settings of the hazard tools (now: " + (settings.program_dir.empty()? getExecutableDirectory() : settings.program_dir) + ")");
        }
        return false;
    }
    if(res.killed)
    {
        ctx.error = "Cancelled";
        ctx.Log("Run cancelled");
        return false;
    }
    // why a model that was started could not run or stopped (the worker of the models module in the browser and the
    // Android app, an exception inside this program): its own words, not only an exit code
    if(!res.error.empty())
    {
        ctx.Log(res.error);
    }
    ctx.Log("Finished with exit code " + std::to_string(res.exit_code));
    ctx.result_text = run_dir;
    CLIWriteSeries(ctx,run_dir);

    if(load_outputs)
    {
        ctx.Progress(1.0,"Loading outputs");
        //the outputs of every run in their own category
        ctx.output_category = "Results/" + prog.name + "/" + std::filesystem::path(run_dir).filename().string();
        std::set<std::string> loaded;
        //the readable names of the outputs, by the name of their file (see CLIOutputTitle)
        std::map<std::string,std::string> titles, descriptions;
        std::set<std::string> input_titles;
        const std::vector<ArgParser::OptionInfo> popts = CLIProgramOptions(prog);
        for(const ArgParser::OptionInfo & o : popts)
        {
            if(!CLIIsOutputOption(o)) continue;
            std::string t = CLIOutputTitle(o);
            if(std::find(prog.input_outputs.begin(),prog.input_outputs.end(),o.name) != prog.input_outputs.end()) input_titles.insert(t);
            titles[CLIOutputSlug(t)] = t;
            titles[o.name.size() > 3 && CLIEndsWith(o.name,"out")? o.name.substr(0,o.name.size() - 3) : o.name] = t;
            descriptions[t] = o.description;
        }
        // files with a name of choice: by the option they were given to
        for(size_t i = 0; i + 1 < args.size(); i++)
        {
            if(args[i].size() < 2 || args[i][0] != '-') continue;
            for(const ArgParser::OptionInfo & o : popts)
            {
                if(o.name == args[i].substr(1) && CLIIsOutputOption(o))
                {
                    titles[std::filesystem::path(args[i + 1]).stem().string()] = CLIOutputTitle(o);
                }
            }
        }
        auto load = [&](const std::string & path)
        {
            std::error_code ec;
            std::filesystem::path pa = std::filesystem::path(path);
            if(pa.is_relative())
            {
                pa = std::filesystem::path(run_dir) / pa;
            }
            std::string key = std::filesystem::weakly_canonical(pa,ec).string();
            if(loaded.count(key) > 0 || !std::filesystem::exists(pa,ec))
            {
                return;
            }
            loaded.insert(key);
            auto tt = titles.find(pa.stem().string());
            std::string title = tt != titles.end()? tt->second : pa.stem().string();
            // a file of an output with a suffix added by the program, as the layers of FastWind: wind_speed_6m is "Wind
            // speed 6m (m/s)", wind_velocity_vx_6m "Wind velocity vx 6m (m/s)"
            if(tt == titles.end())
            {
                std::string stem = pa.stem().string(), best;
                for(const auto & kv : titles)
                {
                    if(kv.first.size() > best.size() && stem.size() > kv.first.size() + 1 && stem.compare(0,kv.first.size(),kv.first) == 0 && stem[kv.first.size()] == '_') best = kv.first;
                }
                if(!best.empty())
                {
                    std::string base = titles[best], unit;
                    size_t up = base.find(" (");
                    if(up != std::string::npos) { unit = base.substr(up); base = base.substr(0,up); }
                    std::string rest = stem.substr(best.size() + 1);
                    std::replace(rest.begin(),rest.end(),'_',' ');
                    title = base + " " + rest + unit;
                    if(descriptions.count(titles[best])) descriptions[title] = descriptions[titles[best]];
                }
            }
            std::shared_ptr<DataItem> item = DataCatalog::Read(pa.string(),ctx.output_prefix + title,ctx.output_category);
            if(item)
            {
                std::string desc = descriptions.count(title)? descriptions[title] : std::string();
                item->SetDescription(prog.name + ": " + title + (desc.empty()? std::string() : " (" + desc + ")") + ", file " + pa.string());
                item->SetMeta("run_dir",run_dir);
                item->SetMeta("file",pa.string());
                if(input_titles.count(title) > 0) item->SetMeta("input","1");
                item->AddTag(prog.id);
                ctx.AddOutput(item);
                ctx.Log("Loaded " + pa.filename().string());
            }else
            {
                ctx.Log("Could not load " + pa.string());
            }
        };
        for(const std::string & o : outputs)
        {
            load(o);
        }
        //other files written in the run folder (for example outputs with a suffix added by the program)
        for(const std::string & f : CLIDataFilesIn(run_dir))
        {
            load(f);
        }
    }
    if(res.exit_code != 0)
    {
        // exit code 1: the program ended with a message of an error; when it wrote its results they are loaded and shown,
        //the message is in the log. No results, or another exit code (a crash): the run failed
        bool results = false;
        for(const std::shared_ptr<DataItem> & o : ctx.Outputs())
        {
            if(o && o->GetMeta("input","") != "1") results = true;
        }
        if(res.exit_code == 1 && load_outputs && results)
        {
            ctx.Log("Warning: " + prog.name + " finished with exit code 1 (see the messages above); the results it wrote are loaded");
            return true;
        }
        ctx.error = prog.name + " finished with exit code " + std::to_string(res.exit_code) + (res.error.empty()? std::string() : ": " + res.error);
        return false;
    }
    return true;
}

// --- tool generation ----------------------------------------------------------------------------------------------------

inline std::vector<ArgParser::OptionInfo> CLIProgramOptions(const CommandLineProgram & prog)
{
    ArgParser parser;
    if(prog.options)
    {
        prog.options(parser);
    }
    return parser.GetOptionInfos();
}

// the arguments for the options set in the parameters of a tool, and the output files that were asked for
inline std::vector<std::string> CLIArgumentsFromParams(const ToolContext & ctx, const std::vector<ArgParser::OptionInfo> & options, std::vector<std::string> & outputs)
{
    std::vector<std::string> args;
    for(const ArgParser::OptionInfo & o : options)
    {
        if(CLIIsHiddenOption(o.name) || !ctx.args.Has(o.name))
        {
            continue;
        }
        if(o.length == 0)
        {
            if(ctx.args.GetBool(o.name,false))
            {
                args.push_back("-" + o.name);
            }
            continue;
        }
        std::vector<std::string> values;
        if(CLIIsBoundingBoxOption(o))
        {
            //an area for the first four values
            double ulx,uly,brx,bry;
            std::string text = ctx.args.GetText(o.name,"");
            std::vector<std::string> parts = ProcessSplitArguments(text);
            if(parts.size() < (size_t)o.length && CLIRegionFromArgs(ctx.args,o.name,ulx,uly,brx,bry))
            {
                values = {CLIFormatNumber(ulx),CLIFormatNumber(uly),CLIFormatNumber(brx),CLIFormatNumber(bry)};
            }else
            {
                values = parts;
            }
        }else
        {
            values = ProcessSplitArguments(ctx.args.GetText(o.name,""));
        }
        if(values.empty())
        {
            continue;
        }
        args.push_back("-" + o.name);
        args.insert(args.end(),values.begin(),values.end());
        if(CLIIsOutputOption(o))
        {
            outputs.insert(outputs.end(),values.begin(),values.end());
        }
    }
    return args;
}

// tool with every option of the program as a parameter
inline ToolInfo CLIProgramTool(const CommandLineProgram & prog)
{
    std::vector<ArgParser::OptionInfo> options = CLIProgramOptions(prog);

    ToolInfo t;
    t.id = "Run" + prog.name;
    t.name = "Custom simulation: " + prog.name;
    t.category = prog.category;
    t.description = prog.description + " Every command line option of " + prog.executable + " can be set. The program runs in its own folder, the files it writes are loaded as data.";
    t.keywords = prog.keywords;
    t.keywords.push_back(prog.executable);
    t.keywords.push_back("command line");
    t.origin = "Hazard model";
    t.script_function = false; // too many parameters for a function, scripts use RunHazardCommand
    for(const ArgParser::OptionInfo & o : options)
    {
        if(!CLIIsHiddenOption(o.name))
        {
            t.params.push_back(CLIOptionParam(o));
        }
    }
    ToolParam extra = ParamText("extra_arguments","Additional command line arguments, as typed on the command line","");
    extra.optional = true;
    extra.group = "Run";
    t.params.push_back(extra);
    ToolParam load = ParamBool("load_outputs","Load the files the model writes in the data catalog",true);
    load.group = "Run";
    t.params.push_back(load);
    t.outputs.push_back(ToolOutput("outputs","Map","The files written by the model"));

    t.run = [prog, options](ToolContext & ctx) -> bool
    {
        std::vector<std::string> outputs;
        std::vector<std::string> args = CLIArgumentsFromParams(ctx,options,outputs);
        std::vector<std::string> extra = ProcessSplitArguments(ctx.args.GetText("extra_arguments",""));
        args.insert(args.end(),extra.begin(),extra.end());
        if(args.empty())
        {
            ctx.error = "No options set";
            return false;
        }
        return CLIRunProgram(ctx,prog,args,outputs,ctx.args.GetBool("load_outputs",true));
    };
    return t;
}

// short tool for the automatic hazard setup of a program (the autohazard option), with an area from the map
// the automatic setup a forecast (-forecast RUN HOUR) is added to: one event. FastWind runs -autohazard for 12 directions
// of the return period (the forecast wind would be replaced), so its single scenario; heat and wildfire use the weather
// of the forecast instead of the return periods in -autohazard.
inline std::string CLIForecastBaseOption(const CommandLineProgram & prog)
{
    return prog.name == "FastWind"? "autoscenario" : "autohazard";
}

// forecast: with option "autohazard" or "autoscenario", the forecast variant of a model that takes -forecast RUN HOUR (wind, heat,
// wildfire): the automatic setup with the weather of an ECMWF forecast run instead of the return period. The option
// "autoforecast" (the flood model) is a forecast tool of its own.
inline bool CLIProgramAutoTool(const CommandLineProgram & prog, const std::string & option, ToolInfo & t, bool forecast = false)
{
    std::vector<ArgParser::OptionInfo> options = CLIProgramOptions(prog);
    const ArgParser::OptionInfo * auto_opt = nullptr;
    for(const ArgParser::OptionInfo & o : options)
    {
        if(o.name == option)
        {
            auto_opt = &o;
        }
    }
    if(auto_opt == nullptr || !CLIIsBoundingBoxOption(*auto_opt))
    {
        return false;
    }
    ArgParser::OptionInfo ao = *auto_opt;

    bool is_forecast = option == "autoforecast" || forecast;
    bool is_hazard = option == "autohazard" && !forecast;
    const std::string short_name = prog.name.substr(prog.name.rfind("Fast") == 0? 4 : 0);
    t = ToolInfo();
    t.id = (is_forecast? "AutoForecast" : (is_hazard? "AutoHazard" : "AutoScenario")) + short_name;
    t.name = (is_forecast? "Automatic forecast: " : (is_hazard? "Automatic hazard: " : "Automatic scenario: ")) + short_name;
    t.category = is_forecast? "AutoHazard/Forecasts" : (is_hazard? "AutoHazard" : "AutoHazard/Scenarios");
    // what the form is for, in plain words (the text of the command line option is about the option itself)
    t.description = std::string(is_forecast? "The forecast of the coming days for an area, with " : (is_hazard? "Hazard maps of an area for a return period, with " : "A scenario for an area, with ")) +
                    prog.name + " set up automatically. Every input is downloaded for the area and prepared with the best practices of the model; an option you change below replaces that part of the setup.";
    t.keywords = prog.keywords;
    t.keywords.push_back(prog.executable);
    t.keywords.push_back("automatic");
    t.keywords.push_back(option);
    t.origin = "Hazard model";

    ToolParam region = ParamRegion("area","The area to simulate (longitude and latitude, WGS84), for example the current map view");
    region.group = "Area";
    t.params.push_back(region);

    std::vector<std::string> names;
    for(int k = 4; k < ao.length; k++)
    {
        std::string sd = k < (int)ao.subdescriptions.size()? ao.subdescriptions[k] : std::string("value");
        std::string tp = k < (int)ao.types.size()? ao.types[k] : std::string("STRING");
        std::string name = CLIIdentifierFromText(sd,"value" + std::to_string(k - 3));
        while(std::find(names.begin(),names.end(),name) != names.end() || name == "area")
        {
            name += "_";
        }
        names.push_back(name);

        ToolParam p;
        p.name = name;
        p.label = sd.substr(0,std::min(sd.find('('),sd.find(',')));
        while(!p.label.empty() && p.label.back() == ' ')
        {
            p.label.pop_back();
        }
        if(!p.label.empty())
        {
            p.label[0] = (char)std::toupper((unsigned char)p.label[0]);
        }
        p.description = sd;
        p.group = "Scenario";
        std::string lsd = CLILower(sd);
        if(option == "autoforecast" && (lsd.find("date to use") != std::string::npos || lsd.find("start time") != std::string::npos || lsd.find("duration of the rain") != std::string::npos))
        {
            //the forecast: which run, from which hour of it, and how long
            bool date = lsd.find("date to use") != std::string::npos, start = lsd.find("start time") != std::string::npos;
            p.name = date? "forecast_date" : (start? "forecast_start" : "forecast_duration");
            names.back() = p.name;
            p.group = "Forecast";
            p.label = date? "Forecast date" : (start? "Start" : "Duration of the rain");
            p.description = date? "The day of the forecast (YYYY_MM_DD), or latest: the newest forecast" :
                            (start? "From which hour of the forecast the simulation starts (hours after its start)" : "How many hours of forecast rain are simulated");
            p.type = date? ParamType::Text : ParamType::Integer;
            p.default_value = date? "latest" : (start? "0" : "24");
            if(!date)
            {
                p.unit = "hours";
                p.min = start? 0 : 1;
                p.max = 240;
            }
            t.params.push_back(p);
            continue;
        }
        if(lsd.find("low medium or high") != std::string::npos || lsd.find("low, medium or high") != std::string::npos || lsd.find("veryhigh") != std::string::npos)
        {
            p.type = ParamType::Choice;
            p.choices = {"low","medium","high","veryhigh"};
            p.default_value = "medium";
        }else if(lsd.find("flashflood") != std::string::npos && lsd.find("fluvialflood") != std::string::npos)
        {
            //the flood processes, as the live flood simulation (the model reads every process named in the text)
            p.type = ParamType::Choice;
            p.choices = prog.processes.empty()? std::vector<std::string>{"flashflood","fluvialflood","dambreak","coastal","climate","flashflood+fluvialflood"} : prog.processes;
            p.default_value = p.choices.front();
            p.label = "Processes";
        }else if(lsd.find("return period") != std::string::npos)
        {
            p.type = ParamType::Number;
            p.min = 2;
            p.max = 1000;
            p.unit = "years";
            p.default_value = "100";
        }else if(lsd.find("resolution") != std::string::npos)
        {
            p.type = ParamType::Text;
            p.default_value = CLIExampleFromText(sd);
        }else if(tp == "DOUBLE" || tp == "INT")
        {
            p.type = tp == "INT"? ParamType::Integer : ParamType::Number;
            p.default_value = "0";
        }else
        {
            p.type = ParamType::Text;
            p.default_value = CLIExampleFromText(sd);
            if(p.default_value.empty() && tp.find("DOUBLE") != std::string::npos)
            {
                p.default_value = "max";
            }
        }
        t.params.push_back(p);
    }

    if(forecast)
    {
        // the return period and the direction are not used: the weather of the forecast is the event
        for(ToolParam & p : t.params)
        {
            if(p.name.find("return") != std::string::npos || p.name.find("angle") != std::string::npos)
            {
                p.advanced = true;
                p.description += " (not used with a forecast: the weather of the forecast is the event)";
            }
        }
        ToolParam fr = ParamText("forecast_run","The ECMWF forecast run: latest (the newest), or a run as 2026_11_23/1 (the day and run 1 or 2 of it)","latest");
        fr.label = "Forecast run";
        fr.group = "Forecast";
        t.params.push_back(fr);
        ToolParam fh = ParamInteger("forecast_hour","The hour after the start of the run (0 to 72) whose weather is simulated",24,0,72);
        fh.label = "Hour of the forecast";
        fh.unit = "hours";
        fh.min = 0;
        fh.max = 72;
        fh.group = "Forecast";
        t.params.push_back(fh);
    }
    //outputs: the main outputs of the model by default
    std::string outs;
    for(const std::string & o : prog.main_outputs)
    {
        outs += (outs.empty()? "" : " ") + o;
    }
    std::string all_outs;
    for(const ArgParser::OptionInfo & o : options)
    {
        if(CLIIsOutputOption(o))
        {
            all_outs += (all_outs.empty()? "" : ", ") + o.name;
        }
    }
    //the detailed setup (closed in the form, the automatic setup by default)
    for(const ToolParam & sp : prog.setup_params)
    {
        t.params.push_back(sp);
    }
    (void)(outs);
    //switches of the program (culverts, ...)
    for(const CommandLineProgram::Switch & sw : prog.switches)
    {
        std::string d = sw.label;
        for(const ArgParser::OptionInfo & o : options)
        {
            if(o.name == sw.option) d += " (-" + o.name + ": " + o.description + ")";
        }
        ToolParam sp = ParamBool(sw.option,d,sw.on);
        sp.label = sw.label;
        sp.group = "Scenario";
        t.params.push_back(sp);
    }
    //where the files go: a new folder for every run in the runs folder by default, or a folder of choice
    ToolParam pf = Param("output_folder","Folder for the output files (empty: a new folder for every run in the runs folder, " + CLIRunRoot() + ")","");
    pf.type = ParamType::Folder;
    pf.optional = true;
    pf.group = "Outputs";
    t.params.push_back(pf);
    //the files: every output of the model (and the inputs it prepared, loaded hidden), on with a readable name
    for(const std::string & mo : CLIAutoOutputs(prog))
    {
        for(const ArgParser::OptionInfo & o : options)
        {
            if(o.name != mo || !CLIIsOutputOption(o)) continue;
            ToolParam fp = ParamText(mo + "_file",CLIOutputTitle(o) + " (-" + mo + "; switch off to not write it)",CLIOutputFileName(o));
            fp.label = CLIOutputTitle(o);
            fp.optional = true;
            fp.toggle = true;
            fp.group = "Outputs";
            // an input the model prepared, as the elevation or the land use: marked so the form shows it apart from the
            // results; data_type is not used otherwise by a text
            if(std::find(prog.input_outputs.begin(),prog.input_outputs.end(),mo) != prog.input_outputs.end() &&
               std::find(prog.main_outputs.begin(),prog.main_outputs.end(),mo) == prog.main_outputs.end()) fp.data_type = "input";
            t.params.push_back(fp);
        }
    }
    // every other output of the model: off, switched on in the form; the file name it gets is in file_filter, which an
    // output switch does not use otherwise
    {
        std::vector<std::string> mains = CLIAutoOutputs(prog);
        static const std::set<std::string> not_offered = {"globalrivertestout","calrepout","floodobsout"};
        for(const ArgParser::OptionInfo & o : options)
        {
            if(!CLIIsOutputOption(o) || std::find(mains.begin(),mains.end(),o.name) != mains.end() || not_offered.count(o.name) > 0) continue;
            ToolParam fp = ParamText(o.name + "_file",CLIOutputTitle(o) + " (-" + o.name + ": " + o.description + ")","none");
            fp.label = CLIOutputTitle(o);
            fp.optional = true;
            fp.toggle = true;
            fp.advanced = true;
            fp.file_filter = CLIOutputFileName(o);
            fp.group = "Outputs";
            t.params.push_back(fp);
        }
    }
    ToolParam po = ParamText("extra_outputs","Other output options to write, with a default file name (separated by spaces), available: " + all_outs,"");
    po.label = "Other outputs";
    po.optional = true;
    po.advanced = true;
    po.group = "Outputs";
    t.params.push_back(po);
    ToolParam pa = ParamBool("all_outputs","Write every output the model has",false);
    pa.group = "Outputs";
    pa.advanced = true;
    t.params.push_back(pa);
    ToolParam extra = ParamText("extra_arguments","Additional command line options (for example -climate ssp2452050q50)","");
    extra.optional = true;
    extra.advanced = true;
    extra.group = "Outputs";
    t.params.push_back(extra);
    t.outputs.push_back(ToolOutput("result","Map","The first output map"));

    t.run = [prog, options, ao, names, option, forecast](ToolContext & ctx) -> bool
    {
        double ulx,uly,brx,bry;
        if(!CLIRegionFromArgs(ctx.args,"area",ulx,uly,brx,bry))
        {
            ctx.error = "No valid area (west south east north, in longitude and latitude)";
            return false;
        }
        if(brx - ulx > 5.0 || uly - bry > 5.0)
        {
            ctx.Log("Warning: the area is large (" + CLIFormatNumber(brx - ulx) + " by " + CLIFormatNumber(uly - bry) + " degrees), the run can take long");
        }
        std::vector<std::string> args = {"-" + option,CLIFormatNumber(ulx),CLIFormatNumber(uly),CLIFormatNumber(brx),CLIFormatNumber(bry)};
        for(const std::string & n : names)
        {
            std::string v = ctx.args.GetText(n,"");
            if(v.empty())
            {
                ctx.error = "No value for " + n;
                return false;
            }
            args.push_back(v);
        }

        //the outputs that are on (a file name, or "none"), and others asked for
        bool preview = ctx.args.GetBool("preview",false) && !prog.prepare_option.empty();
        std::vector<std::string> wanted;
        for(const std::string & mo : CLIAutoOutputs(prog))
        {
            if(ctx.args.GetText(mo + "_file","") == "none") continue;
            if(preview && std::find(prog.input_outputs.begin(),prog.input_outputs.end(),mo) == prog.input_outputs.end()) continue;
            wanted.push_back(mo);
        }
        // the other outputs of the model that were switched on
        if(!preview)
        {
            for(const ArgParser::OptionInfo & o : options)
            {
                if(!CLIIsOutputOption(o) || std::find(wanted.begin(),wanted.end(),o.name) != wanted.end()) continue;
                std::vector<std::string> mains = CLIAutoOutputs(prog);
                if(std::find(mains.begin(),mains.end(),o.name) != mains.end()) continue;
                std::string f = ctx.args.GetText(o.name + "_file","");
                if(!f.empty() && f != "none") wanted.push_back(o.name);
            }
        }
        for(const std::string & w : ProcessSplitArguments(ctx.args.GetText("extra_outputs",ctx.args.GetText("outputs",""))))
        {
            if(std::find(wanted.begin(),wanted.end(),w) == wanted.end()) wanted.push_back(w);
        }
        for(const CommandLineProgram::Switch & sw : prog.switches)
        {
            if(ctx.args.GetBool(sw.option,sw.on)) args.push_back("-" + sw.option);
        }
        if(preview)
        {
            //only the inputs (see the preview tool)
            args.push_back("-" + prog.prepare_option);
        }
        //the folder of the run (made now: the setup can write files in it)
        std::string folder = ctx.args.GetText("output_folder","");
        if(!folder.empty())
        {
            std::error_code ec;
            std::filesystem::create_directories(folder,ec);
            if(!std::filesystem::is_directory(folder))
            {
                ctx.error = "The output folder " + folder + " could not be made";
                return false;
            }
        }else
        {
            folder = CLINewRunDir(prog.id);
        }
        //the detailed setup
        if(prog.setup_args)
        {
            std::string rp;
            for(const std::string & n : names)
            {
                if(n.find("return") != std::string::npos) rp = ctx.args.GetText(n,"");
            }
            std::string err;
            if(!prog.setup_args(ctx.args,rp,folder,args,err,[&ctx](const std::string & l){ ctx.Log(l); }))
            {
                ctx.error = err;
                return false;
            }
        }
        if(ctx.args.GetBool("all_outputs",false))
        {
            wanted.clear();
            for(const ArgParser::OptionInfo & o : options)
            {
                if(CLIIsOutputOption(o))
                {
                    wanted.push_back(o.name);
                }
            }
        }
        std::vector<std::string> outputs;
        for(const std::string & w : wanted)
        {
            std::string oname = w;
            if(!oname.empty() && oname[0] == '-')
            {
                oname = oname.substr(1);
            }
            const ArgParser::OptionInfo * oi = nullptr;
            for(const ArgParser::OptionInfo & o : options)
            {
                if(o.name == oname)
                {
                    oi = &o;
                }
            }
            if(oi == nullptr || !CLIIsOutputOption(*oi))
            {
                ctx.Log("Unknown output option " + w + ", skipped");
                continue;
            }
            //the file: the one chosen, else the readable default name (maximum_water_height.tif)
            std::string file = ctx.args.GetText(oname + "_file","");
            if(file.empty() || file == "none")
            {
                file = CLIOutputFileName(*oi);
            }
            std::filesystem::path fp(file);
            for(const std::string & used : outputs)
            {
                if(std::filesystem::path(used).filename() == fp.filename())
                {
                    file = (fp.parent_path() / (fp.stem().string() + "_" + oname + fp.extension().string())).string();
                    break;
                }
            }
            args.push_back("-" + oname);
            args.push_back(file);
            outputs.push_back(file);
        }
        if(forecast)
        {
            args.push_back("-forecast");
            args.push_back(ctx.args.GetText("forecast_run","latest"));
            args.push_back(ctx.args.GetText("forecast_hour","24"));
        }
        std::vector<std::string> extra = ProcessSplitArguments(ctx.args.GetText("extra_arguments",""));
        args.insert(args.end(),extra.begin(),extra.end());
        return CLIRunProgram(ctx,prog,args,outputs,true,folder);
    };
    return true;
}

// tool that runs any of the programs with a command line (for scripts: RunHazardCommand("flood","-autohazard ..."))
inline ToolInfo CLICommandTool()
{
    ToolInfo t;
    t.id = "RunHazardCommand";
    t.name = "Run hazard model command";
    t.category = "Hazard models";
    t.description = "Runs one of the hazard models with command line arguments, in a new run folder. Files the model writes are loaded as data.";
    t.keywords = {"command","line","cli","arguments","model"};
    t.origin = "Hazard model";
    std::vector<std::string> ids;
    for(const CommandLineProgram & p : GetCommandLinePrograms())
    {
        ids.push_back(p.id);
    }
    t.params.push_back(ParamChoice("model","The hazard model",ids,ids.empty()? std::string() : ids[0]));
    t.params.push_back(ParamText("arguments","The command line arguments (for example -autohazard 6.0 51.9 6.1 51.8 flashflood 100 medium -whout wh.tif)",""));
    t.params.push_back(ParamBool("load_outputs","Load the files the model writes in the data catalog",true));
    t.outputs.push_back(ToolOutput("result","Map","The first output"));
    t.run = [](ToolContext & ctx) -> bool
    {
        const CommandLineProgram * prog = FindCommandLineProgram(ctx.args.GetText("model",""));
        if(prog == nullptr)
        {
            ctx.error = "Unknown model " + ctx.args.GetText("model","");
            return false;
        }
        std::vector<std::string> args = ProcessSplitArguments(ctx.args.GetText("arguments",""));
        std::vector<std::string> outputs;
        for(size_t i = 0; i + 1 < args.size(); i++)
        {
            if(args[i].size() > 4 && args[i][0] == '-' && CLIEndsWith(args[i],"out"))
            {
                outputs.push_back(args[i+1]);
            }
        }
        return CLIRunProgram(ctx,*prog,args,outputs,ctx.args.GetBool("load_outputs",true));
    };
    return t;
}

// tool that sets the command line settings (also for scripts)
inline ToolInfo CLISettingsTool()
{
    ToolInfo t;
    t.id = "SetHazardSettings";
    t.name = "Hazard model settings";
    t.category = "Hazard models";
    t.description = "Sets the folder with the hazard model programs, the folder for the runs, the API key, the number of cores and whether the models run inside FastHazard.";
    t.keywords = {"settings","key","token","folder","programs","cores"};
    t.origin = "Hazard model";
    ToolParam pd = ParamText("program_folder","Folder with the hazard model programs (empty: the folder of this program)",GetCommandLineSettings().program_dir);
    pd.type = ParamType::Folder;
    pd.optional = true;
    ToolParam rd = ParamText("run_folder","Folder in which the runs are made (empty: FastHazard/runs in the home folder)",GetCommandLineSettings().run_dir);
    rd.type = ParamType::Folder;
    rd.optional = true;
    ToolParam key = ParamText("key","API key for the data downloads and simulations","");
    key.optional = true;
    t.params = {pd,rd,key,ParamInteger("cores","Number of cores (0: automatic)",GetCommandLineSettings().cores,0,256)};
    if(CLIInAppModels())
    {
        t.params.push_back(ParamBool("in_app","Run the models inside FastHazard, in its memory, instead of as programs of their own",GetCommandLineSettings().in_app));
    }
    t.run = [](ToolContext & ctx) -> bool
    {
        CommandLineSettings & s = GetCommandLineSettings();
        s.program_dir = ctx.args.GetText("program_folder",s.program_dir);
        s.run_dir = ctx.args.GetText("run_folder",s.run_dir);
        std::string key = ctx.args.GetText("key","");
        if(!key.empty())
        {
            s.key = key;
        }
        s.cores = (int)(ctx.args.GetNumber("cores",s.cores));
        s.in_app = CLIInAppModels() && ctx.args.GetBool("in_app",s.in_app);
        ctx.result_text = "Programs: " + (s.program_dir.empty()? getExecutableDirectory() : s.program_dir) + ", runs: " + CLIRunRoot();
        return true;
    };
    return t;
}

// registers the tools of all programs (call after the programs are added to GetCommandLinePrograms())
inline void RegisterCommandLineTools()
{
    ToolRegistry & reg = GetToolRegistry();
    //the models run as programs on a computer, and in the browser and the Android app by the models module, every run
    //in a worker of its own (processrunweb.h): the same tools either way. Where neither is there (a page without the
    //models module) the automatic hazards stay findable and say where they run
    const fhplatform::Capabilities & caps = fhplatform::Caps();
    if(!caps.run_models)
    {
        for(const CommandLineProgram & prog : GetCommandLinePrograms())
        {
            // the hazard, the scenario and the forecast: the tabs of the form of the model
            bool run_hour = false;
            for(const ArgParser::OptionInfo & o : CLIProgramOptions(prog))
            {
                if(o.name == "forecast" && o.length == 2) run_hour = true;
            }
            const std::string why = "The hazard models are not part of this page. Run " + prog.name +
                " at www.fastflood.org (the same models, for any area), or in FastHazard on your computer.";
            auto add = [&](const std::string & option, bool forecast)
            {
                ToolInfo t;
                if(!CLIProgramAutoTool(prog,option,t,forecast)) return false;
                t.description = why + " " + t.description;
                t.run = [why](ToolContext & ctx) { ctx.error = why; return false; };
                reg.Register(t);
                return true;
            };
            add("autohazard",false);
            add("autoscenario",false);
            if(!add("autoforecast",false) && run_hour) add(CLIForecastBaseOption(prog),true);
        }
        return;
    }
    for(const CommandLineProgram & prog : GetCommandLinePrograms())
    {
        ToolInfo t;
        if(CLIProgramAutoTool(prog,"autohazard",t))
        {
            reg.Register(t);
            //the preview of the inputs: the automatic setup without the simulation
            if(!prog.prepare_option.empty() && !prog.input_outputs.empty())
            {
                ToolInfo pt = t;
                pt.id = "PreviewInputs" + t.id.substr(std::string("AutoHazard").size());
                pt.name = "Preview inputs: " + t.name.substr(std::string("Automatic hazard: ").size());
                pt.description = "Prepares the inputs of " + prog.name + " for the area as the automatic hazard does (elevation, roughness, land use, infiltration, culverts), without running the model, and shows them on the map";
                pt.keywords.push_back("preview");
                pt.keywords.push_back("inputs");
                for(ToolParam & p : pt.params)
                {
                    if(p.name == "extra_outputs" || p.name == "all_outputs") p.advanced = true;
                    // only the files of the inputs
                    if(CLIEndsWith(p.name,"_file") && std::find(prog.input_outputs.begin(),prog.input_outputs.end(),p.name.substr(0,p.name.size() - 5)) == prog.input_outputs.end()) p.advanced = true;
                }
                ToolParam pv = ParamBool("preview","Only prepare the inputs",true);
                pv.advanced = true;
                pv.group = "Outputs";
                pt.params.push_back(pv);
                pt.outputs = {ToolOutput("result","Map","The elevation")};
                reg.Register(pt);
            }
        }
        if(CLIProgramAutoTool(prog,"autoscenario",t))
        {
            reg.Register(t);
        }
        //the forecast: -autoforecast (the flood model), else -autohazard with -forecast RUN HOUR (wind, heat, wildfire)
        if(CLIProgramAutoTool(prog,"autoforecast",t))
        {
            reg.Register(t);
        }else
        {
            bool run_hour = false;
            for(const ArgParser::OptionInfo & o : CLIProgramOptions(prog))
            {
                if(o.name == "forecast" && o.length == 2) run_hour = true;
            }
            if(run_hour && CLIProgramAutoTool(prog,CLIForecastBaseOption(prog),t,true))
            {
                reg.Register(t);
            }
        }
        reg.Register(CLIProgramTool(prog));
    }
    //any command line, and the folder of the programs: only where programs are started
    if(caps.run_programs)
    {
        reg.Register(CLICommandTool());
        reg.Register(CLISettingsTool());
    }
}

#endif // CLITOOLS_H
