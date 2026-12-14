// (MinGW in strict C++ mode has no M_PI in <cmath>)
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// EXPERIMENTAL: a running multi-hazard model controlled from a script, through the functions of the namespace
// Experimental (the tools ExperimentalSimulation*, experimental/multihazard/mhtools.cpp): start, run, release a slope,
// drop a boulder, add a bridge pier, breach a dam, read a live field, the state of a body, the forces and the events.

#include <gtest/gtest.h>
#include <atomic>
#include <mutex>
#include "test_helpers.h"
#include "scripting/scriptmanager.h"
#include "experimental/multihazard/mhtools.h"

namespace
{
struct ScriptResult { bool compiled = false, ok = false, exception = false; std::string printed, errors; };

ScriptResult RunScriptCode(const std::string & code, const std::string & wd)
{
    static ScriptManager manager;
    FHTestInit();
    ScriptResult res;
    auto mtx = std::make_shared<std::mutex>();
    auto errors = std::make_shared<std::string>();
    std::shared_ptr<Script> s = manager.LoadAndCompileFromString(code,"",false,true,wd,"test",[errors,mtx](const asSMessageInfo * msg)
    {
        if(msg->type == asMSGTYPE_ERROR) { std::lock_guard<std::mutex> l(*mtx); *errors += std::to_string(msg->row) + ": " + std::string(msg->message) + "\n"; }
    });
    res.errors = *errors;
    if(!s || !s->compiled || s->error) return res;
    res.compiled = true;
    auto printed = std::make_shared<std::string>();
    auto ok = std::make_shared<std::atomic<bool>>(false);
    auto exc = std::make_shared<std::atomic<bool>>(false);
    s->SetCallBackPrint([printed,mtx](std::string t){ std::lock_guard<std::mutex> l(*mtx); *printed += t + "\n"; });
    s->SetCallBackDone([ok](bool b){ *ok = b; });
    s->SetCallBackException([exc,printed,mtx](asIScriptContext * c)
    {
        *exc = true;
        std::lock_guard<std::mutex> l(*mtx);
        if(c != nullptr && c->GetExceptionString() != nullptr) *printed += "exception (line " + std::to_string(c->GetExceptionLineNumber()) + "): " + c->GetExceptionString() + "\n";
    });
    manager.RunScript(s,true);
    std::lock_guard<std::mutex> l(*mtx);
    res.printed = *printed; res.ok = *ok; res.exception = *exc;
    return res;
}
}

TEST(ExperimentalScriptSuite, ControlARunningModel)
{
    FHRegisterExperimentalTools();
    std::string dir = FHTestDir("experimental_script");
    //a valley with a dam across it: a slope of 20 degrees down to a reservoir behind a dam of 6 m, a flat floor below
    int R = 40, C = 120;
    double dx = 5.0;
    std::unique_ptr<GeoMapf> dem(FHTestValley(R,C,dx));
    std::unique_ptr<GeoMapf> lake(dem->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        double x = c * dx;
        double z = x < 150.0? (150.0 - x) * std::tan(20.0 * M_PI / 180.0) : 0.0;
        if(c >= 60 && c <= 61) z = 6.0;
        if(r < 2 || r >= R - 2) z += 30.0;
        dem->data[r][c] = (float)(z);
        lake->data[r][c] = (c > 30 && c < 60 && r >= 2 && r < R - 2)? (float)(std::max(0.0,5.0 - z)) : 0.0f;
    }
    std::string demf = FHTestWrite(dem.get(),dir,"dem.tif");
    std::string lakef = FHTestWrite(lake.get(),dir,"lake.tif");
    auto X = [&](double c) { return dem->west() + (c + 0.5) * dx; };
    auto Y = [&](double r) { return dem->north() - (r + 0.5) * dx; };
    std::ostringstream code;
    code.precision(10);
    code << "void main()\n{\n"
         << "    Map dem = LoadMap(\"" << demf << "\");\n"
         << "    Map lake = LoadMap(\"" << lakef << "\");\n"
         << "    string id = Experimental::SimulationStart(dem, \"landslides,bodies\", 0, 0, 270, \"water\", null, null, lake);\n"
         << "    Print(\"started \" + id);\n"
         << "    Experimental::SimulationRun(id, 10);\n"
         << "    double v = parseFloat(Experimental::SimulationRelease(id, " << X(10) << ", " << Y(20) << ", 12, 2, 0.6));\n"
         << "    Assert(v > 100, \"released \" + v);\n"
         << "    string b = Experimental::SimulationAddBoulder(id, " << X(8) << ", " << Y(20) << ", 1.5);\n"
         << "    Experimental::SimulationAddStructure(id, \"pier\", " << X(80) << ", " << Y(20) << ", 4, 1, 90, -1, 8);\n"
         << "    int cells = parseInt(Experimental::SimulationBreach(id, " << X(60.5) << ", " << Y(15) << ", " << X(60.5) << ", " << Y(25) << ", 10, 0.5));\n"
         << "    Assert(cells > 0, \"breached\");\n"
         << "    string events = Experimental::SimulationRun(id, 120);\n"
         << "    Print(events);\n"
         << "    Map@ depth = Experimental::SimulationField(id, \"max_depth\");\n"
         << "    Assert(depth !is null, \"a field\");\n"
         << "    Print(\"boulder \" + Experimental::SimulationBodyState(id, parseInt(b)));\n"
         << "    Print(\"impacts \" + Experimental::SimulationImpacts(id));\n"
         << "    Print(\"all \" + Experimental::SimulationEvents(id));\n"
         << "    Experimental::SimulationStop(id);\n"
         << "}\n";
    ScriptResult r = RunScriptCode(code.str(),dir);
    ASSERT_TRUE(r.compiled) << r.errors << "\n" << code.str();
    EXPECT_TRUE(r.ok && !r.exception) << r.printed;
    std::cout << r.printed << std::endl;
    EXPECT_NE(r.printed.find("started"),std::string::npos);
    EXPECT_NE(r.printed.find("released by hand"),std::string::npos) << r.printed;
    EXPECT_NE(r.printed.find("breach of"),std::string::npos) << r.printed;
    //the boulder rolled down from where it was dropped (its height is the third number)
    size_t p = r.printed.find("boulder ");
    ASSERT_NE(p,std::string::npos);
    std::istringstream bs(r.printed.substr(p + 8));
    double bx, by, bz;
    bs >> bx >> by >> bz;
    double z_drop = (150.0 - 8 * dx) * std::tan(20.0 * M_PI / 180.0);
    EXPECT_LT(bz,z_drop - 5.0) << "the boulder stayed where it was dropped";
    EXPECT_NE(r.printed.find("pier;"),std::string::npos) << r.printed;
}
