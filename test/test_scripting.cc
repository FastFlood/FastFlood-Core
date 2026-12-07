#include <gtest/gtest.h>
#include <atomic>
#include <mutex>
#include "test_helpers.h"
#include "scripting/scriptmanager.h"
#include "visualization/fhterrainanalysis.h"

// the scripting language: compiling, running, printing, errors, the map functions and the tools called from scripts

namespace
{
// the result of a script run: what it printed, whether it ended well, compile errors and exceptions
struct ScriptRun
{
    bool compiled = false;
    bool ok = false;
    bool exception = false;
    std::string printed;
    std::string errors;
};

ScriptManager & Manager()
{
    static ScriptManager m;
    return m;
}

ScriptRun RunCode(const std::string & code, const std::string & wd)
{
    FHTestInit();
    ScriptRun res;
    auto mtx = std::make_shared<std::mutex>();
    auto errors = std::make_shared<std::string>();
    std::shared_ptr<Script> s = Manager().LoadAndCompileFromString(code,"",false,true,wd,"test",[errors,mtx](const asSMessageInfo * msg)
    {
        if(msg->type == asMSGTYPE_ERROR)
        {
            std::lock_guard<std::mutex> l(*mtx);
            *errors += std::string(msg->message) + "\n";
        }
    });
    res.errors = *errors;
    if(!s || !s->compiled || s->error)
    {
        return res;
    }
    res.compiled = true;
    auto printed = std::make_shared<std::string>();
    auto ok = std::make_shared<std::atomic<bool>>(false);
    auto exc = std::make_shared<std::atomic<bool>>(false);
    s->SetCallBackPrint([printed,mtx](std::string t){ std::lock_guard<std::mutex> l(*mtx); *printed += t + "\n"; });
    s->SetCallBackDone([ok](bool b){ *ok = b; });
    s->SetCallBackException([exc,printed,mtx](asIScriptContext * c)
    {
        *exc = true;
        //(the message of the exception, for example of Assert, with its line)
        std::lock_guard<std::mutex> l(*mtx);
        if(c != nullptr && c->GetExceptionString() != nullptr)
        {
            *printed += "exception (line " + std::to_string(c->GetExceptionLineNumber()) + "): " + c->GetExceptionString() + "\n";
        }
    });
    Manager().RunScript(s,true);
    std::lock_guard<std::mutex> l(*mtx);
    res.printed = *printed;
    res.ok = *ok;
    res.exception = *exc;
    return res;
}

double NumberAfter(const std::string & text, const std::string & key)
{
    size_t p = text.find(key);
    if(p == std::string::npos) return NAN;
    return std::atof(text.c_str() + p + key.size());
}
}

TEST(ScriptingSuite, PrintsAndCalculates)
{
    ScriptRun r = RunCode("void main()\n{\n    int a = 3;\n    double b = 0.5;\n    Print(\"sum \" + (a + b));\n    for(int i = 0; i < 3; i++) { Print(i); }\n}\n",FHTestDir("script_print"));
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok);
    EXPECT_NEAR(NumberAfter(r.printed,"sum "),3.5,1e-9) << r.printed;
    EXPECT_NE(r.printed.find("2"),std::string::npos);
}

TEST(ScriptingSuite, CompileErrorsAreReported)
{
    ScriptRun r = RunCode("void main()\n{\n    int a = ;\n}\n",FHTestDir("script_error"));
    EXPECT_FALSE(r.compiled);
    EXPECT_FALSE(r.errors.empty());
}

TEST(ScriptingSuite, MapFunctions)
{
    std::string dir = FHTestDir("script_maps");
    std::unique_ptr<GeoMapf> v(FHTestValley(40,50,10.0));
    ASSERT_EQ(writeRaster(*v,dir + "/valley.tif"),0);
    FHTestStats st = FHTestStatsOf(v.get());
    std::string code =
        "void main()\n{\n"
        "    Map m = LoadMap(\"" + dir + "/valley.tif\");\n"
        "    Print(\"total \" + Total(m));\n"
        "    Print(\"average \" + Average(m));\n"
        "    Print(\"maximum \" + Maximum(m));\n"
        "    Print(\"minimum \" + Minimum(m));\n"
        "    Map d = abs(m - m * 2.0);\n"
        "    Print(\"diff \" + Average(d - m));\n"
        "    Map c = ResampleLinear(m,2.0);\n"
        "    SaveMap(c,\"" + dir + "/coarse.tif\");\n"
        "    SaveMap(m + 1.0,\"" + dir + "/plus.tif\");\n"
        "}\n";
    ScriptRun r = RunCode(code,dir);
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_NEAR(NumberAfter(r.printed,"total "),st.sum,std::fabs(st.sum) * 1e-4) << r.printed;
    EXPECT_NEAR(NumberAfter(r.printed,"average "),st.mean(),1e-3);
    EXPECT_NEAR(NumberAfter(r.printed,"maximum "),st.mx,1e-3);
    EXPECT_NEAR(NumberAfter(r.printed,"minimum "),st.mn,1e-3);
    EXPECT_NEAR(NumberAfter(r.printed,"diff "),0.0,1e-4);
    ASSERT_TRUE(std::filesystem::exists(dir + "/plus.tif"));
    std::unique_ptr<GeoMapf> plus(readRaster(dir + "/plus.tif"));
    ASSERT_TRUE(plus != nullptr);
    EXPECT_NEAR(plus->data[10][10],v->data[10][10] + 1.0f,1e-4);
    ASSERT_TRUE(std::filesystem::exists(dir + "/coarse.tif"));
    std::unique_ptr<GeoMapf> coarse(readRaster(dir + "/coarse.tif"));
    ASSERT_TRUE(coarse != nullptr);
    EXPECT_NE(coarse->nrRows(),v->nrRows());
}

TEST(ScriptingSuite, RuntimeErrorsRaiseAnException)
{
    std::string dir = FHTestDir("script_exception");
    ScriptRun r = RunCode("void main()\n{\n    array<int> a = {1,2};\n    Print(a[5]);\n}\n",dir);
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_FALSE(r.ok);
    EXPECT_TRUE(r.exception);
}

TEST(ScriptingSuite, AssertStopsTheScript)
{
    std::string dir = FHTestDir("script_assert");
    ScriptRun good = RunCode("void main()\n{\n    Assert(1 + 1 == 2,\"sum\");\n    Print(\"after\");\n}\n",dir);
    ASSERT_TRUE(good.compiled) << good.errors;
    EXPECT_TRUE(good.ok);
    EXPECT_NE(good.printed.find("after"),std::string::npos);
    ScriptRun bad = RunCode("void main()\n{\n    Assert(1 + 1 == 3,\"sum\");\n    Print(\"after\");\n}\n",dir);
    ASSERT_TRUE(bad.compiled) << bad.errors;
    EXPECT_FALSE(bad.ok);
    EXPECT_TRUE(bad.exception);
    EXPECT_EQ(bad.printed.find("after"),std::string::npos);
}

TEST(ScriptingSuite, ToolsFromScripts)
{
    std::string dir = FHTestDir("script_tools");
    FHTestInit();
    FHRegisterTerrainAnalysisTools();
    std::unique_ptr<GeoMapf> v(FHTestValley(40,50,10.0));
    ASSERT_EQ(writeRaster(*v,dir + "/valley.tif"),0);
    std::string code =
        "void main()\n{\n"
        "    string n = DataLoad(\"" + dir + "/valley.tif\",\"script_valley\");\n"
        "    Print(\"loaded \" + n);\n"
        "    array<string>@ res = RunTool(\"TerrainSlope\",\"dem=\" + n + \";units=percent\");\n"
        "    Print(\"outputs \" + res.length());\n"
        "    Map s = DataMap(res[0]);\n"
        "    Print(\"slope \" + Average(s));\n"
        "    Print(ToolHelp(\"TerrainSlope\"));\n"
        "    DataSave(res[0],\"" + dir + "/slope.tif\");\n"
        "}\n";
    ScriptRun r = RunCode(code,dir);
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_GE(NumberAfter(r.printed,"outputs "),1.0) << r.printed;
    EXPECT_NEAR(NumberAfter(r.printed,"slope "),3.0,0.6) << r.printed;
    EXPECT_TRUE(std::filesystem::exists(dir + "/slope.tif"));
}

TEST(ScriptingSuite, DataAddKeepsLoadedVectors)
{
    //a vector loaded in an expression and put in the catalog stays there when the script lets go of it (before, the
    //release of the script deleted it under the catalog)
    std::string dir = FHTestDir("script_vectors");
    FHTestPoints(dir + "/p.geojson",{{150050.0,449950.0},{150350.0,449950.0},{150050.0,449650.0}},{1.0,2.0,3.0});
    std::string code =
        "void main()\n{\n"
        "    DataAdd(\"pts\", LoadVector(\"" + dir + "/p.geojson\"));\n"
        "    for(int i = 0; i < 20; i++) { Shapes@ s = LoadVector(\"" + dir + "/p.geojson\"); }\n"
        "    Shapes@ k = DataShapes(\"pts\");\n"
        "    Print(\"layers \" + k.GetLayerCount());\n"
        "    DataSave(\"pts\",\"" + dir + "/copy.geojson\");\n"
        "}\n";
    ScriptRun r = RunCode(code,dir);
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_EQ(NumberAfter(r.printed,"layers "),1.0) << r.printed;
    std::unique_ptr<ShapeFile> c(LoadVector(dir + "/copy.geojson"));
    ASSERT_TRUE(c != nullptr);
    EXPECT_EQ(c->GetLayer(0)->GetFeatureCount(),3);
}

TEST(ScriptingSuite, ComparisonOperatorMethods)
{
    //the patch of the compiler (external/angelscript/as_compiler.cpp, FastHazard): opLt, opLe, opGt, opGe, opEq, opNe,
    //their _r versions and opNot with any return type, for script classes as well; everything else as before
    std::string code =
        "class Mask { int n; Mask(int a) { n = a; } }\n"
        "class V\n{\n    int v;\n    V(int a) { v = a; }\n"
        "    Mask@ opLt(const V &in o) const { return Mask(v < o.v? 1 : 0); }\n"
        "    Mask@ opLt(int o) const { return Mask(v < o? 1 : 0); }\n"
        "    Mask@ opGt_r(int o) const { return Mask(o > v? 1 : 0); }\n"
        "    Mask@ opEq(const V &in o) const { return Mask(v == o.v? 7 : 8); }\n"
        "    Mask@ opNot() const { return Mask(v == 0? 1 : 0); }\n"
        "}\n"
        "class C { int v; C(int a) { v = a; } int opCmp(const C &in o) const { return v - o.v; } bool opEquals(const C &in o) const { return v == o.v; } }\n"
        "class B { int v; B(int a) { v = a; } bool opLt(const B &in o) const { return v < o.v; } int opCmp(const B &in o) const { return 0; } }\n"
        "void main()\n{\n"
        "    V a(1); V b(2);\n"
        "    Assert((a < b).n == 1 && (b < a).n == 0,\"opLt with a class as result\");\n"
        "    Assert((a < 5).n == 1,\"opLt with a number\");\n"
        "    Assert((5 > a).n == 1,\"opGt_r: a number on the left\");\n"
        "    Assert((a == a).n == 7 && (a == b).n == 8,\"opEq with a class as result\");\n"
        "    Assert((!V(0)).n == 1 && (!a).n == 0,\"opNot\");\n"
        "    V@ h = a; V@ k = a; V@ z = null;\n"
        "    Assert(h is k && z is null && @h == @k && !(@h == null),\"handles compare as handles\");\n"
        "    Assert(C(1) < C(2) && C(2) >= C(2) && C(3) == C(3) && C(3) != C(4),\"opCmp and opEquals as before\");\n"
        "    Assert(B(1) < B(2) && !(B(2) < B(1)),\"opLt before opCmp\");\n"
        "    Assert(B(1) >= B(2),\"the other comparisons still from opCmp\");\n"
        "    Print(\"ok\");\n"
        "}\n";
    ScriptRun r = RunCode(code,FHTestDir("script_compare_methods"));
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_NE(r.printed.find("ok"),std::string::npos) << r.printed;
    //(without opNot: ! on an object stays an error; a comparison without any method stays an error)
    ScriptRun n1 = RunCode("class D { int v; }\nvoid main()\n{\n    D d;\n    bool x = !d;\n}\n",FHTestDir("script_compare_not"));
    EXPECT_FALSE(n1.compiled);
    ScriptRun n2 = RunCode("class D { int v; }\nvoid main()\n{\n    D d; D e;\n    bool x = d < e;\n}\n",FHTestDir("script_compare_none"));
    EXPECT_FALSE(n2.compiled);
}

TEST(ScriptingSuite, MapComparisonOperators)
{
    //comparisons of maps as operators give maps of 1 and 0 (opLt, opLe, opGt, opGe, opEq, opNe, opNot and the
    //reversed versions for a number on the left); handles and null, and types with opCmp, work as before
    std::string code =
        "class Value { int v; Value(int a) { v = a; } int opCmp(const Value &in o) const { return v - o.v; } }\n"
        "void main()\n{\n"
        "    Map a(10,10,10.0f,-10.0f,450000.0f,150000.0f,2.0f);\n"
        "    Map b = a * 0.0 + 3.0;\n"
        "    Assert(abs(Average(a < b) - 1.0) < 1e-6,\"map < map\");\n"
        "    Assert(abs(Average(a > b)) < 1e-6,\"map > map\");\n"
        "    Assert(abs(Average(a <= 2.0) - 1.0) < 1e-6,\"map <= number\");\n"
        "    Assert(abs(Average(a >= 2.5)) < 1e-6,\"map >= number\");\n"
        "    Assert(abs(Average(1.0 < a) - 1.0) < 1e-6,\"number < map\");\n"
        "    Assert(abs(Average(5.0 <= a)) < 1e-6,\"number <= map\");\n"
        "    Assert(abs(Average(a == 2.0) - 1.0) < 1e-6,\"map == number\");\n"
        "    Assert(abs(Average(a != b) - 1.0) < 1e-6,\"map != map\");\n"
        "    Assert(abs(Average(2.0 == a) - 1.0) < 1e-6,\"number == map\");\n"
        "    Assert(abs(Average(!(a > 2.5)) - 1.0) < 1e-6,\"not\");\n"
        "    Map c = (a < b) * 10.0 + (a >= b);\n"
        "    Assert(abs(Average(c) - 10.0) < 1e-6,\"in expressions\");\n"
        "    Map@ h = null;\n"
        "    Assert(h is null,\"a null handle\");\n"
        "    Map@ g = a;\n"
        "    Assert(g !is null && @g == @a,\"handles compare as handles\");\n"
        "    Assert(Value(1) < Value(2) && !(Value(3) <= Value(2)),\"opCmp still\");\n"
        "    Print(\"ok\");\n"
        "}\n";
    //(every expression alone first, to name the one that does not compile)
    for(const char * e : {"a < b","a > b","a <= 2.0","a >= 2.5","1.0 < a","5.0 <= a","a == 2.0","a != b","2.0 == a","!(a > 2.5)"})
    {
        ScriptRun one = RunCode(std::string("void main()\n{\n    Map a(4,4,10.0f,-10.0f,450000.0f,150000.0f,2.0f);\n    Map b = a * 0.0 + 3.0;\n    Map c = ") + e + ";\n}\n",FHTestDir("script_map_compare_one"));
        EXPECT_TRUE(one.compiled) << e << ": " << one.errors;
    }
    ScriptRun r = RunCode(code,FHTestDir("script_map_compare"));
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_NE(r.printed.find("ok"),std::string::npos) << r.printed;
}

TEST(ScriptingSuite, MapLibrary)
{
    //the map functions of the scripting language, checked inside the script (Assert stops it with the message)
    std::string code =
        "void main()\n{\n"
        "    Map a(20,30,10.0f,-10.0f,450000.0f,150000.0f,2.0f);\n"
        "    Assert(abs(Total(a) - 1200.0) < 1e-3,\"constant map\");\n"
        "    Map b = a * 3.0 + 1.0;\n"
        "    Assert(abs(Average(b) - 7.0) < 1e-4,\"arithmetic\");\n"
        "    Assert(abs(Average(b / a) - 3.5) < 1e-4,\"division\");\n"
        "    Assert(abs(Average(b - a) - 5.0) < 1e-4,\"subtraction\");\n"
        "    Assert(abs(Average(sqrt(a * a)) - 2.0) < 1e-4,\"sqrt\");\n"
        "    Assert(abs(Average(exp(log(b))) - 7.0) < 1e-3,\"exp and log\");\n"
        "    Assert(abs(Average(log10(a * 50.0)) - 2.0) < 1e-4,\"log10\");\n"
        "    Assert(abs(Average(max(a,b)) - 7.0) < 1e-4,\"max\");\n"
        "    Assert(abs(Average(min(a,b)) - 2.0) < 1e-4,\"min\");\n"
        "    Assert(abs(Average(floor(b / 2.0)) - 3.0) < 1e-4,\"floor\");\n"
        "    Assert(abs(Average(ceil(b / 2.0)) - 4.0) < 1e-4,\"ceil\");\n"
        "    Assert(abs(Average(hypot(a * 1.5,a * 2.0)) - 5.0) < 1e-4,\"hypot\");\n"
        "    Assert(abs(Average(sin(a * 0.0))) < 1e-6,\"sin\");\n"
        "    Assert(abs(Average(cos(a * 0.0)) - 1.0) < 1e-6,\"cos\");\n"
        "    Assert(abs(Average(abs(a - b)) - 5.0) < 1e-4,\"abs\");\n"
        "    Assert(abs(Average(sign(a - b)) + 1.0) < 1e-6,\"sign\");\n"
        "    Assert(abs(Average(WindowAverage(b,30.0)) - 7.0) < 1e-4,\"window average of a constant\");\n"
        "    Assert(abs(Maximum(WindowMaximum(b,30.0)) - 7.0) < 1e-4,\"window maximum\");\n"
        "    Assert(abs(Average(WindowTotal(a,0.0)) - 2.0) < 1e-3 || Average(WindowTotal(a,30.0)) > 2.0,\"window total\");\n"
        "    Assert(abs(Average(MapAverage(b)) - 7.0) < 1e-4,\"MapAverage\");\n"
        "    Assert(abs(Average(MapTotal(a)) - 1200.0) < 1e-2,\"MapTotal\");\n"
        "    Assert(abs(Average(MapMaximum(b)) - 7.0) < 1e-4,\"MapMaximum\");\n"
        "    Assert(abs(Average(MapMinimum(b)) - 7.0) < 1e-4,\"MapMinimum\");\n"
        "    Assert(abs(Average(MapStandardDeviation(b))) < 1e-4,\"MapStandardDeviation of a constant\");\n"
        "    Assert(abs(Average(ResampleNearest(b,2.0)) - 7.0) < 1e-4,\"resample nearest\");\n"
        "    Assert(abs(Average(ResampleLinear(b,0.5)) - 7.0) < 1e-4,\"resample linear\");\n"
        "    Assert(abs(Average(ResampleCascadeAvg(b,2)) - 7.0) < 1e-4,\"cascade average\");\n"
        "    Assert(abs(Average(ResampleCascadeMax(b,2)) - 7.0) < 1e-4,\"cascade maximum\");\n"
        "    Assert(Average(IsMV(a)) < 1e-6,\"no missing values\");\n"
        "    Assert(abs(Average(IsMV(SetMV(a))) - 1.0) < 1e-6,\"all missing\");\n"
        "    Assert(Average(IsMV(a * 0.0)) < 1e-6,\"zero is a value\");\n"
        "    Print(\"library ok\");\n"
        "}\n";
    ScriptRun r = RunCode(code,FHTestDir("script_library"));
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_FALSE(r.exception) << r.printed;
    EXPECT_NE(r.printed.find("library ok"),std::string::npos) << r.printed;
}

TEST(ScriptingSuite, StatisticsLibrary)
{
    //Gumbel return levels: location + scale * -ln(-ln(1 - 1/T))
    std::string code =
        "void main()\n{\n"
        "    double l100 = StatGumbelLevel(10.0,2.0,100.0);\n"
        "    Assert(abs(l100 - (10.0 + 2.0 * 4.60015)) < 1e-3,\"Gumbel level \" + l100);\n"
        "    Assert(StatGumbelLevel(10.0,2.0,1000.0) > l100,\"longer return periods give higher levels\");\n"
        "    array<double> am = {12.1,14.3,11.0,16.8,13.2,15.5,12.7,18.9,13.9,14.8,11.9,17.2};\n"
        "    array<double>@ fit = StatGumbelFit(am);\n"
        "    Assert(fit.length() >= 2,\"Gumbel fit\");\n"
        "    Assert(fit[1] > 0.0,\"positive scale\");\n"
        "    array<double> rp = {2.0,10.0,100.0};\n"
        "    array<double>@ lv = StatReturnLevels(am,rp);\n"
        "    Assert(lv.length() == 3,\"return levels\");\n"
        "    Assert(lv[0] < lv[1] && lv[1] < lv[2],\"levels rise with the return period\");\n"
        "    array<double> poly = {1.0,2.0,3.0};\n"
        "    double pv = StatPolyValue(poly,2.0);\n"
        "    Assert(abs(pv - 17.0) < 1e-9 || abs(pv - 11.0) < 1e-9,\"polynomial \" + pv);\n"
        "    Print(\"statistics ok\");\n"
        "}\n";
    ScriptRun r = RunCode(code,FHTestDir("script_statistics"));
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    EXPECT_NE(r.printed.find("statistics ok"),std::string::npos) << r.printed;
}

TEST(ScriptingSuite, DataCatalogFromScripts)
{
    std::string dir = FHTestDir("script_catalog");
    std::unique_ptr<GeoMapf> v(FHTestValley(30,40,10.0));
    ASSERT_EQ(writeRaster(*v,dir + "/valley.tif"),0);
    std::string code =
        "void main()\n{\n"
        "    string n = DataLoad(\"" + dir + "/valley.tif\",\"catalog_valley\",\"Tests\");\n"
        "    Assert(n == \"catalog_valley\",\"loaded as \" + n);\n"
        "    Assert(DataSearch(\"catalog_valley\").length() == 1,\"found\");\n"
        "    Assert(DataInfo(n) != \"\",\"info\");\n"
        "    Map m = DataMap(n);\n"
        "    DataAdd(\"catalog_double\",m * 2.0,\"Tests\");\n"
        "    Assert(abs(Average(DataMap(\"catalog_double\")) - 2.0 * Average(m)) < 1e-3,\"added\");\n"
        "    Assert(DataSave(\"catalog_double\",\"" + dir + "/double.tif\"),\"saved\");\n"
        "    Assert(DataRemove(\"catalog_double\"),\"removed\");\n"
        "    Assert(DataSearch(\"catalog_double\").length() == 0,\"gone\");\n"
        "    Assert(ToolSearch(\"hillshade\").length() > 0,\"tool search\");\n"
        "    Print(\"catalog ok\");\n"
        "}\n";
    FHRegisterTerrainAnalysisTools();
    ScriptRun r = RunCode(code,dir);
    ASSERT_TRUE(r.compiled) << r.errors;
    EXPECT_TRUE(r.ok) << r.printed;
    std::unique_ptr<GeoMapf> d(readRaster(dir + "/double.tif"));
    ASSERT_TRUE(d != nullptr);
    EXPECT_NEAR(d->data[3][4],2.0f * v->data[3][4],1e-3);
}
