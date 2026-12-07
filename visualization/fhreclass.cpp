// The registration of the tools of fhreclass.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhreclass.h"

void FHRegisterClassTools()
{
    if(GetToolRegistry().Find("ReclassifyByTable") == nullptr)
    {
        ToolInfo t;
        t.id = "ReclassifyByTable";
        t.name = "Values from a class table";
        t.category = "Map/Classes";
        t.origin = "C++";
        t.description = "Maps of values from a map of classes through a table: for example land use classes to Manning roughness (and other values at the same time). The table: a CSV file, text such as 10=0.12; 20=0.07, or preset:worldcover (ESA WorldCover with typical roughness). Keys are codes, or ranges (columns from and to, or 0..10 in the key column). A column of names is kept with the maps, so the class shows under the mouse.";
        t.keywords = {"reclassify","lookup","table","classes","land use","manning","roughness","legend","codes","categories"};
        t.params.push_back(ParamData("map","The map of classes","Map"));
        t.params.push_back(ParamText("table","A CSV file, 10=0.12; 20=0.07, or preset:worldcover","preset:worldcover"));
        t.params.push_back(ParamText("key","The column of the classes (empty: the first, or from/to for ranges)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamText("values","The value columns, comma separated (empty: all numeric columns)","manning"));
        t.params.back().optional = true;
        t.params.push_back(ParamText("other","The value of classes that are not in the table (empty: missing)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamText("names","The column with the names of the classes (empty: name, class or label)",""));
        t.params.back().optional = true;
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * m = ctx.args.GetData<GeoMapf>("map");
            if(m == nullptr) { ctx.error = "No map"; return false; }
            FHClassTable tb;
            std::string err;
            if(!FHReadClassTable(ctx.args.GetText("table",""),tb,err)) { ctx.error = err; return false; }
            std::string key = ctx.args.GetText("key","");
            int namecol = FHClassNameColumn(tb,ctx.args.GetText("names",""));
            std::vector<int> vcols = FHClassValueColumns(tb,ctx.args.GetText("values",""),key,namecol,err);
            if(vcols.empty()) { ctx.error = err; return false; }
            std::vector<FHClassRule> rules;
            if(!FHClassRules(tb,key,vcols,namecol,rules,err)) { ctx.error = err; return false; }
            std::string dt = FHClassTrim(ctx.args.GetText("other",""));
            double def = dt.empty()? std::numeric_limits<double>::quiet_NaN() : std::atof(dt.c_str());
            int unmatched = 0;
            std::vector<GeoMapf *> maps = FHReclassify(m,rules,vcols.size(),def,unmatched);
            std::string src = ctx.args.GetText("map","classes");
            for(size_t k = 0; k < maps.size(); k++)
            {
                std::shared_ptr<DataItem> it = ctx.Output(maps[k],tb.columns[(size_t)(vcols[k])],tb.columns[(size_t)(vcols[k])] + " from the classes of " + src,"ReclassifyByTable");
                if(it) it->SetMeta("classes_of",src);
            }
            //(the names of the classes with the map of classes)
            std::string names = FHClassNamesText(rules);
            if(!names.empty())
            {
                if(std::shared_ptr<DataItem> it = GetDataCatalog().Find(src)) it->SetMeta("classes",names);
            }
            if(unmatched > 0) ctx.Log(std::to_string(unmatched) + " cells have a class that is not in the table (" + (dt.empty()? std::string("missing") : dt) + ")");
            ctx.result_text = std::to_string(maps.size()) + " map(s)";
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("SetClassNames") == nullptr)
    {
        ToolInfo t;
        t.id = "SetClassNames";
        t.name = "Names of classes";
        t.category = "Map/Classes";
        t.origin = "C++";
        t.description = "Gives the classes of a map names from a table (a CSV file with a key and a name column, 10=Trees; 20=Shrubs, or preset:worldcover): the name shows with the value under the mouse.";
        t.keywords = {"legend","classes","names","labels","land use","categories"};
        t.params.push_back(ParamText("map","The name of the map (data)",""));
        t.params.push_back(ParamText("table","A CSV file, 10=Trees; 20=Shrubs, or preset:worldcover","preset:worldcover"));
        t.params.push_back(ParamText("key","The column of the classes (empty: the first)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamText("names","The column of the names (empty: name, class or label, else the second)",""));
        t.params.back().optional = true;
        t.run = [](ToolContext & ctx) -> bool
        {
            std::shared_ptr<DataItem> it = GetDataCatalog().Find(ctx.args.GetText("map",""));
            if(!it) { ctx.error = "No data " + ctx.args.GetText("map",""); return false; }
            FHClassTable tb;
            std::string err;
            std::string src = ctx.args.GetText("table","");
            //(text of names: 10=Trees; 20=Shrubs)
            if(src.find('=') != std::string::npos && src.find(',') == std::string::npos && src.find('\n') == std::string::npos && src.rfind("preset:",0) != 0)
            {
                it->SetMeta("classes",src);
                ctx.result_text = src;
                return true;
            }
            if(!FHReadClassTable(src,tb,err)) { ctx.error = err; return false; }
            int namecol = FHClassNameColumn(tb,ctx.args.GetText("names",""));
            if(namecol < 0) namecol = 1;
            std::vector<FHClassRule> rules;
            if(!FHClassRules(tb,ctx.args.GetText("key",""),{},namecol,rules,err)) { ctx.error = err; return false; }
            std::string names = FHClassNamesText(rules);
            it->SetMeta("classes",names);
            ctx.result_text = names;
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
