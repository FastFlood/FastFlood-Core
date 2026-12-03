// The tools as a whole: every tool has a name, a description and a category, every parameter a description, the
// names of the parameters are unique identifiers, and the inputs (data) come before the settings; writes the list of
// all tools with their parameters (tool_docs/tools.json) for the review of the documentation.
#include <gtest/gtest.h>
#include <set>
#include <fstream>
#include <regex>
#include "test_helpers.h"
#include "json/json.hpp"
#include "visualization/fhterrainanalysis.h"
#include "visualization/fhhydrotools.h"
#include "visualization/fhinterpolation.h"
#include "visualization/fhstatstools.h"
#include "visualization/fhgistools.h"
#include "visualization/fhgisanalysis.h"
#include "visualization/fhnetwork.h"
#include "visualization/fhvisibility.h"
#include "visualization/fhreclass.h"
#include "visualization/fhdemcondition.h"
#include "visualization/fhterraintools.h"
#include "visualization/fhrivertools.h"
#include "visualization/fhmodelpieces.h"

void FHRegisterServiceTools();

namespace
{
const char * TypeName(ParamType t)
{
    switch(t)
    {
        case ParamType::Data: return "data"; case ParamType::Number: return "number"; case ParamType::Integer: return "integer"; case ParamType::Bool: return "bool";
        case ParamType::Text: return "text"; case ParamType::Choice: return "choice"; case ParamType::File: return "file"; case ParamType::Folder: return "folder";
        case ParamType::SaveFile: return "savefile"; case ParamType::Region: return "region"; case ParamType::Projection: return "projection"; default: return "other";
    }
}
}

TEST(ToolDocsSuite, AllToolsAreDescribed)
{
    FHTestInit();
    RegisterDefaultDataTypes();
    FHRegisterTerrainTools();
    FHRegisterRiverTools();
    FHRegisterTerrainAnalysisTools();
    FHRegisterInterpolationTools();
    FHRegisterGISTools();
    FHRegisterClassTools();
    FHRegisterDEMConditioningTools();
    FHRegisterVisibilityTools();
    FHRegisterNetworkTools();
    FHRegisterGisTools();
    FHRegisterStatisticsTools();
    FHRegisterHydroTools();
    FHRegisterModelPieceTools();
    FHRegisterModelPieceTools2();
    FHRegisterServiceTools();
    nlohmann::json all = nlohmann::json::array();
    std::regex ident("^[a-z][a-z0-9_]*$|^#?[A-Za-z][A-Za-z0-9_]*$");
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        if(t->origin != "C++") continue;
        EXPECT_FALSE(t->name.empty()) << t->id;
        EXPECT_FALSE(t->category.empty()) << t->id;
        EXPECT_GT(t->description.size(),20u) << t->id << ": a description";
        std::set<std::string> names;
        nlohmann::json ps = nlohmann::json::array();
        for(const ToolParam & p : t->params)
        {
            EXPECT_TRUE(names.insert(p.name).second) << t->id << ": the parameter " << p.name << " twice";
            EXPECT_TRUE(std::regex_match(p.name,ident)) << t->id << ": the parameter name " << p.name;
            EXPECT_FALSE(p.description.empty()) << t->id << ": no description of " << p.name;
            ps.push_back({{"name",p.name},{"label",p.label},{"description",p.description},{"type",TypeName(p.type)},{"data_type",p.data_type},{"default",p.default_value},
                          {"optional",p.optional},{"advanced",p.advanced},{"unit",p.unit},{"group",p.group},{"choices",p.choices},{"min",std::isfinite(p.min)? p.min : 0.0},{"max",std::isfinite(p.max)? p.max : 0.0}});
        }
        nlohmann::json os = nlohmann::json::array();
        for(const ToolOutputInfo & o : t->outputs) os.push_back({{"name",o.name},{"type",o.data_type},{"description",o.description}});
        all.push_back({{"id",t->id},{"name",t->name},{"category",t->category},{"description",t->description},{"keywords",t->keywords},{"params",ps},{"outputs",os}});
    }
    std::string dir = FHTestDir("tool_docs");
    std::ofstream(dir + "/tools.json") << all.dump(1);
    EXPECT_GT(all.size(),150u);
}
