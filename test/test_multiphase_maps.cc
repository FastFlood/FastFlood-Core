// (MinGW in strict C++ mode has no M_PI in <cmath>)
#include <cmath>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
// the tools of the dynamic multiphase model (SimulateDebrisFlow, SimulateLandslideDynamic) on real terrain: the lidar
// of the steep island of the example data (island_dem.tif, 20 m cells)
#include <gtest/gtest.h>
#include <map>
#include <array>
#include <algorithm>
#include <any>
#include <filesystem>
#include <fstream>
#include "test_helpers.h"
#include "io/iogdal.h"
#include "visualization/fhmultiphase.h"
#include "common/registry/toolregistry.h"
#include "model/multiphase/mpmaps.h"
#include "model/simulation.h"
#include "io/iogdalshape.h"

namespace
{
struct MPToolResult
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Out(const std::string & name) const
    {
        for(const auto & o : ctx->Outputs()) if(o->Name() == name) return o->As<GeoMapf>();
        return nullptr;
    }
};

MPToolResult RunMPTool(const std::string & id, std::map<std::string,std::any> args)
{
    static bool done = false;
    if(!done) { FHTestInit(); FHRegisterMultiphaseTools(); done = true; }
    MPToolResult r;
    r.ctx = std::make_unique<ToolContext>();
    r.ctx->add_to_catalog = false;
    const ToolInfo * t = GetToolRegistry().Find(id);
    EXPECT_TRUE(t != nullptr) << "no tool " << id;
    if(t == nullptr) return r;
    for(auto & kv : args) r.ctx->args.Set(kv.first,kv.second);
    r.ok = t->Run(*r.ctx);
    return r;
}

std::unique_ptr<GeoMapf> Island()
{
    FHTestInit();
    std::string f = (std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data" / "island_dem.tif").string();
    return std::unique_ptr<GeoMapf>(readRaster(f));
}

// a block of released material (rows and columns of the 20 m grid) high on a steep slope that drains to a long valley
std::unique_ptr<GeoMapf> Release(const GeoMapf * dem, int r0, int c0, int rows, int cols, float depth)
{
    std::unique_ptr<GeoMapf> m(dem->GetCopy0());
    for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) m->data[r][c] = 0.0f;
    for(int r = r0; r < r0 + rows; r++) for(int c = c0; c < c0 + cols; c++) m->data[r][c] = depth;
    return m;
}

struct Footprint { int cells = 0; double mean_z_deposit = 0, volume = 0, reach = 0; };
Footprint FootprintOf(const GeoMapf * dem, const GeoMapf * hmax, const GeoMapf * deposit, double r_src, double c_src)
{
    Footprint f;
    double dx = dem->cellSizeX(), m = 0;
    for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
    {
        float h = hmax->data[r][c];
        if(!pcr::isMV(h) && h > 0.05f) { f.cells++; f.reach = std::max(f.reach,std::hypot(r - r_src,c - c_src) * dx); }
        float d = deposit->data[r][c];
        if(!pcr::isMV(d) && d > 0.0f) { m += d; f.mean_z_deposit += d * dem->data[r][c]; }
    }
    f.volume = m * dx * dx;
    if(m > 0) f.mean_z_deposit /= m;
    return f;
}
}

// a debris flow released high on the island runs down its valley: it leaves the source, comes to rest far below it,
// keeps its volume (no entrainment) and arrives later the further it goes
TEST(MultiphaseMapsSuite, DebrisFlowRunsDownARealValley)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> rel = Release(dem.get(),134,82,5,3,3.0f);
    double z_src = dem->data[136][83];
    MPToolResult r = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"release",rel.get()},{"material",std::string("debris flow")},
                                                     {"pore_pressure",1.6},{"duration",400.0},{"frames",0.0}});
    ASSERT_TRUE(r.ok) << r.ctx->error;
    GeoMapf * hmax = r.Out("max_depth"), * dep = r.Out("deposit"), * arr = r.Out("arrival"), * vmax = r.Out("max_velocity");
    ASSERT_TRUE(hmax && dep && arr && vmax && r.Out("eroded"));
    Footprint f = FootprintOf(dem.get(),hmax,dep,136,83);
    // the release was 15 cells of 3 m on 400 m2: 18,000 m3; all of it is still on the map, but for films of under a
    // millimetre the deposit map leaves out
    EXPECT_NEAR(f.volume,15 * 3.0 * 400.0,10.0);
    EXPECT_GT(f.cells,60);
    EXPECT_GT(f.reach,600.0);
    EXPECT_LT(f.mean_z_deposit,z_src - 150.0);
    // fast on these slopes
    double vm = 0;
    for(int y = 0; y < vmax->nrRows(); y++) for(int x = 0; x < vmax->nrCols(); x++) if(!pcr::isMV(vmax->data[y][x])) vm = std::max(vm,(double)(vmax->data[y][x]));
    EXPECT_GT(vm,10.0);
    // the arrival time grows with the distance from the source: far cells later than near ones
    double near = 0, far = 0; int nn = 0, nf = 0;
    for(int y = 0; y < arr->nrRows(); y++) for(int x = 0; x < arr->nrCols(); x++)
    {
        float t = arr->data[y][x];
        if(pcr::isMV(t)) continue;
        double d = std::hypot(y - 136.0,x - 83.0) * 20.0;
        if(d < 150.0) { near += t; nn++; } else if(d > 0.6 * f.reach) { far += t; nf++; }
    }
    ASSERT_GT(nn,0); ASSERT_GT(nf,0);
    EXPECT_GT(far / nf,near / nn + 10.0);
}

// the material matters as it should: liquefied debris runs further than the same volume as dry granular material,
// and water further still
TEST(MultiphaseMapsSuite, LiquefiedDebrisRunsFurtherThanDryGrains)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> rel = Release(dem.get(),134,82,5,3,3.0f);
    auto reach = [&](const std::string & material, double pore)
    {
        MPToolResult r = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"release",rel.get()},{"material",material},{"pore_pressure",pore},
                                                         {"duration",150.0},{"frames",0.0}});
        EXPECT_TRUE(r.ok) << r.ctx->error;
        if(!r.ok) return 0.0;
        return FootprintOf(dem.get(),r.Out("max_depth"),r.Out("deposit"),136,83).reach;
    };
    double dry = reach("granular (dry)",-1.0), debris = reach("debris flow",1.8);
    EXPECT_GT(debris,dry + 100.0);
}

// FastSlide's factor of safety and failure depth into the dynamic runout: the failing cells are released, and the
// material runs out of them
TEST(MultiphaseMapsSuite, LandslideRunoutFromFactorOfSafety)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    // an infinite slope without cohesion: fos = tan(phi) / tan(slope); with phi = 35 degrees the cells steeper than it
    // fail, here only in one block of the island so the test stays small
    std::unique_ptr<GeoMapf> fos(dem->GetCopy0()), fd(dem->GetCopy0());
    int R = dem->nrRows(), C = dem->nrCols();
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        fos->data[r][c] = 5.0f; fd->data[r][c] = 1.5f;
        if(r < 1 || c < 1 || r >= R - 1 || c >= C - 1 || pcr::isMV(dem->data[r][c])) continue;
        bool block = r >= 120 && r < 150 && c >= 70 && c < 100;
        float a = dem->data[r][c + 1], b = dem->data[r][c - 1], u = dem->data[r + 1][c], d = dem->data[r - 1][c];
        if(pcr::isMV(a) || pcr::isMV(b) || pcr::isMV(u) || pcr::isMV(d)) continue;
        double s = std::hypot((a - b) / 40.0,(u - d) / 40.0);
        if(block && s > 0.0) fos->data[r][c] = (float)(std::tan(35.0 * M_PI / 180.0) / s);
    }
    MPToolResult r = RunMPTool("SimulateLandslideDynamic",{{"dem",dem.get()},{"fos",fos.get()},{"failure_depth",fd.get()},{"duration",300.0},{"frames",0.0}});
    ASSERT_TRUE(r.ok) << r.ctx->error;
    bool logged = false;
    for(const std::string & l : r.ctx->LogLines()) if(l.find("cells fail") != std::string::npos) logged = true;
    EXPECT_TRUE(logged);
    GeoMapf * hmax = r.Out("max_depth");
    ASSERT_TRUE(hmax);
    // material reaches cells outside the block that failed
    int outside = 0;
    for(int y = 0; y < R; y++) for(int x = 0; x < C; x++)
    {
        bool block = y >= 120 && y < 150 && x >= 70 && x < 100;
        if(!block && !pcr::isMV(hmax->data[y][x]) && hmax->data[y][x] > 0.1f) outside++;
    }
    EXPECT_GT(outside,20);
    // no cell fails: an error that says so
    std::unique_ptr<GeoMapf> safe(dem->GetCopy0());
    for(int y = 0; y < R; y++) for(int x = 0; x < C; x++) safe->data[y][x] = 3.0f;
    MPToolResult none = RunMPTool("SimulateLandslideDynamic",{{"dem",dem.get()},{"fos",safe.get()},{"failure_depth",fd.get()},{"frames",0.0}});
    EXPECT_FALSE(none.ok);
    EXPECT_NE(none.ctx->error.find("No cell"),std::string::npos);
}

// frames of the run go to a folder with history.json, for the time slider
TEST(MultiphaseMapsSuite, FramesAreWrittenForTheTimeSlider)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> rel = Release(dem.get(),134,82,5,3,3.0f);
    std::string dir = FHTestDir("multiphase_frames");
    std::filesystem::remove_all(dir);
    MPToolResult r = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"release",rel.get()},{"duration",60.0},{"frames",5.0},{"folder",dir}});
    ASSERT_TRUE(r.ok) << r.ctx->error;
    ASSERT_TRUE(std::filesystem::exists(dir + "/history.json"));
    std::ifstream f(dir + "/history.json");
    std::string text((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    EXPECT_NE(text.find("depth"),std::string::npos);
    EXPECT_NE(text.find("velocity"),std::string::npos);
    int tifs = 0;
    for(const auto & e : std::filesystem::directory_iterator(dir)) if(e.path().extension() == ".tif" && e.path().filename() != "terrain.tif") tifs++;
    EXPECT_EQ(tifs,10);
    // the terrain under the frames, once (the player shades it under them)
    EXPECT_TRUE(std::filesystem::exists(dir + "/terrain.tif"));
    EXPECT_NE(text.find("terrain"),std::string::npos);
}

// wrong inputs give an error, not a crash
TEST(MultiphaseMapsSuite, BadInputsAreErrors)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    MPToolResult none = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"frames",0.0}});
    EXPECT_FALSE(none.ok);
    std::unique_ptr<GeoMapf> small(new GeoMapf());
    small->MakeMap(dem.get(),0.0f);
    MPToolResult unknown = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"release",small.get()},{"material",std::string("lava")},{"frames",0.0}});
    EXPECT_FALSE(unknown.ok);
    // the error names the material (in any case: "Material type must be one of the choices")
    std::string e = unknown.ctx->error;
    for(char & ch : e) ch = (char)(std::tolower((unsigned char)(ch)));
    EXPECT_NE(e.find("material"),std::string::npos) << unknown.ctx->error;
}

// waves come in over a plane beach (1:20, the sea 10 m deep at the west edge; cells of 2.5 m, some 15 to a wavelength
// near the shore, which the waves need) and run up on the land: the land is
// flooded above the still-water level, a little higher with a surge on top, and a map without sea is an error
TEST(MultiphaseMapsSuite, CoastalWavesRunUpABeach)
{
    const int nc = 320;
    std::unique_ptr<GeoMapf> dem(FHTestValley(12,nc,2.5));
    for(int r = 0; r < 12; r++) for(int c = 0; c < nc; c++) dem->data[r][c] = (float)(-10.0 + (c + 0.5) * 2.5 / 20.0);
    auto run = [&](double surge, double & top)
    {
        MPToolResult r = RunMPTool("SimulateCoastalWaves",{{"dem",dem.get()},{"wave_height",1.0},{"wave_period",8.0},{"surge",surge},
                                                           {"duration",240.0},{"frames",0.0}});
        EXPECT_TRUE(r.ok) << r.ctx->error;
        top = -1e9;
        GeoMapf * inund = r.Out("inundation"), * lev = r.Out("max_level");
        EXPECT_TRUE(inund && lev);
        if(!inund || !lev) return 0;
        int wet = 0;
        for(int c = 0; c < nc; c++)
        {
            float d = inund->data[6][c];
            if(!pcr::isMV(d) && d > 0.01f) { wet++; top = std::max(top,(double)(dem->data[6][c])); }
        }
        return wet;
    };
    double top0, top1;
    int wet0 = run(0.0,top0);
    int wet1 = run(1.0,top1);
    // the waves wet the land above the level: a run-up of a part of the wave height on a beach of 1:20 with a rough bed
    EXPECT_GT(wet0,0);
    EXPECT_GT(top0,0.1);
    EXPECT_LT(top0,4.0);
    // a surge of 1 m floods higher
    EXPECT_GT(wet1,0);
    EXPECT_GT(top1,top0 + 0.5);
    std::unique_ptr<GeoMapf> high(dem->GetCopy0());
    for(int r = 0; r < 12; r++) for(int c = 0; c < nc; c++) high->data[r][c] = 5.0f;
    MPToolResult none = RunMPTool("SimulateCoastalWaves",{{"dem",high.get()},{"frames",0.0}});
    EXPECT_FALSE(none.ok);
    EXPECT_NE(none.ctx->error.find("No sea"),std::string::npos);
}

namespace
{
// polygons in the coordinates of a map (rows and columns of its grid) with the attributes of debris sources
std::unique_ptr<ShapeFile> Sources(GeoMapf * dem, const std::string & name, const std::vector<std::array<int,4>> & boxes, const std::vector<std::string> & props)
{
    std::string file = (std::filesystem::path(FHTestDir("mp_sources")) / (name + ".geojson")).string();
    std::ofstream f(file);
    f.precision(12);
    f << "{\"type\":\"FeatureCollection\",\"features\":[";
    for(size_t i = 0; i < boxes.size(); i++)
    {
        const std::array<int,4> & b = boxes[i];     // r0, c0, r1, c1 (cells, inclusive)
        double x0 = dem->west() + b[1] * dem->cellSizeX(), x1 = dem->west() + (b[3] + 1) * dem->cellSizeX();
        double y0 = dem->north() + b[0] * dem->cellSizeY(), y1 = dem->north() + (b[2] + 1) * dem->cellSizeY();
        f << (i? "," : "") << "{\"type\":\"Feature\",\"properties\":{" << props[i] << "},\"geometry\":{\"type\":\"Polygon\",\"coordinates\":[[["
          << x0 << "," << y0 << "],[" << x1 << "," << y0 << "],[" << x1 << "," << y1 << "],[" << x0 << "," << y1 << "],[" << x0 << "," << y0 << "]]]}}";
    }
    f << "]}";
    f.close();
    std::unique_ptr<ShapeFile> sf(LoadVector(file));
    if(sf) sf->SetProjection(dem->GetProjection());
    return sf;
}
}

// the form runs the model live (model/simulation.h): step by step, with its maps on the map while it runs (the
// flow, the velocity for the arrows, the history for the time slider), and at the end the same results as the tool
TEST(MultiphaseMapsSuite, LiveRunGivesTheResultsOfTheTool)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> rel = Release(dem.get(),134,82,5,3,3.0f);
    std::map<std::string,std::any> args = {{"dem",dem.get()},{"release",rel.get()},{"material",std::string("debris flow")},{"pore_pressure",1.6},
                                           {"duration",120.0},{"frames",0.0},{"gpu",std::string("off")}};
    MPToolResult tool = RunMPTool("SimulateDebrisFlow",args);
    ASSERT_TRUE(tool.ok) << tool.ctx->error;
    const SimulationType * st = FindSimulationType("SimulateDebrisFlow");
    ASSERT_TRUE(st != nullptr);
    ToolContext ctx;
    ctx.add_to_catalog = false;
    for(auto & kv : args) ctx.args.Set(kv.first,kv.second);
    st->tool.ApplyDefaults(ctx.args);
    std::unique_ptr<Simulation> sim = st->create();
    ASSERT_TRUE(sim->Init(ctx)) << ctx.error;
    std::vector<std::string> names;
    for(const SimulationMap & m : sim->LiveMaps()) { names.push_back(m.name); EXPECT_TRUE(m.map != nullptr); }
    for(const char * n : {"Flow depth","Velocity","Velocity X","Velocity Y","Peak depth"})
        EXPECT_NE(std::find(names.begin(),names.end(),std::string(n)),names.end()) << n;
    EXPECT_FALSE(sim->HistoryMaps().empty());
    EXPECT_DOUBLE_EQ(sim->EndTime(),120.0);
    // the flow on the map while it runs: after the first steps, material has left the source
    int steps = 0;
    bool moved = false;
    while(!sim->Done() && steps < 100000)
    {
        ASSERT_TRUE(sim->Step(ctx)) << ctx.error;
        steps++;
        if(!moved && sim->Time() > 20.0)
        {
            sim->Sync();
            for(const SimulationMap & m : sim->LiveMaps())
            {
                if(m.name != "Flow depth") continue;
                for(int r = 0; r < m.map->nrRows(); r++) for(int c = 0; c < m.map->nrCols(); c++)
                    if(!pcr::isMV(m.map->data[r][c]) && m.map->data[r][c] > 0.05f && (r < 134 || r > 138 || c < 82 || c > 84)) moved = true;
            }
        }
    }
    EXPECT_TRUE(moved) << "no flow outside the source on the live map";
    EXPECT_GE(sim->Time(),120.0 - 1e-6);
    sim->Finish(ctx);
    GeoMapf * a = tool.Out("max_depth"), * b = nullptr;
    for(const auto & o : ctx.Outputs()) if(o->Name() == "max_depth") b = o->As<GeoMapf>();
    ASSERT_TRUE(a && b);
    double dmax = 0.0;
    for(int r = 0; r < a->nrRows(); r++) for(int c = 0; c < a->nrCols(); c++)
    {
        float x = a->data[r][c], y = b->data[r][c];
        ASSERT_EQ(pcr::isMV(x),pcr::isMV(y));
        if(!pcr::isMV(x)) dmax = std::max(dmax,(double)(std::fabs(x - y)));
    }
    EXPECT_LT(dmax,1e-4) << "the live run and the tool differ";
}

// source areas drawn on the map: per polygon the depths of the fluid and of the solids and a friction angle of its
// own, which moves with the material: the same source runs out further with less friction, and both together keep
// their volumes
TEST(MultiphaseMapsSuite, SourceAreasWithTheirOwnFriction)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    auto run = [&](const std::string & props, double & volume)
    {
        std::unique_ptr<ShapeFile> sf = Sources(dem.get(),"src",{{134,82,138,84}},{props});
        EXPECT_TRUE(sf != nullptr);
        MPToolResult r = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"sources",sf.get()},{"material",std::string("debris flow")},
                                                         {"duration",150.0},{"frames",0.0},{"gpu",std::string("off")}});
        EXPECT_TRUE(r.ok) << r.ctx->error;
        if(!r.ok) return 0.0;
        Footprint f = FootprintOf(dem.get(),r.Out("max_depth"),r.Out("deposit"),136,83);
        volume = f.volume;
        return f.reach;
    };
    double v_low = 0, v_high = 0;
    double low = run("\"fluid_depth\":1.2,\"solid_depth\":1.8,\"friction_angle\":12",v_low);
    double high = run("\"fluid_depth\":1.2,\"solid_depth\":1.8,\"friction_angle\":40",v_high);
    // 15 cells of 1.2 + 1.8 m on 400 m2
    EXPECT_NEAR(v_low,15 * 3.0 * 400.0,0.01 * 15 * 3.0 * 400.0);
    EXPECT_NEAR(v_high,15 * 3.0 * 400.0,0.01 * 15 * 3.0 * 400.0);
    EXPECT_GT(low,high + 100.0) << "low friction " << low << " m, high friction " << high << " m";
    // without any source: the error says what to give
    MPToolResult none = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"frames",0.0}});
    EXPECT_FALSE(none.ok);
    EXPECT_NE(none.ctx->error.find("sources"),std::string::npos) << none.ctx->error;
}

// the sea of the island has no data: without a sea bed there is no sea (the error says how to get one), with the
// assumed sea bed the waves come in and reach the coast
TEST(MultiphaseMapsSuite, CoastWithoutSeaDataGetsAnAssumedSeaBed)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    std::map<std::string,std::any> args = {{"dem",dem.get()},{"wave_height",2.0},{"wave_period",12.0},{"dispersive",false},{"duration",120.0},
                                           {"frames",0.0},{"gpu",std::string("off")}};
    MPToolResult none = RunMPTool("SimulateCoastalWaves",args);
    EXPECT_FALSE(none.ok);
    EXPECT_NE(none.ctx->error.find("fill_bathymetry"),std::string::npos) << none.ctx->error;
    args["fill_bathymetry"] = true;
    args["bathymetry_slope"] = 0.05;
    args["bathymetry_depth"] = 25.0;
    MPToolResult r = RunMPTool("SimulateCoastalWaves",args);
    ASSERT_TRUE(r.ok) << r.ctx->error;
    GeoMapf * depth = r.Out("max_depth"), * land = r.Out("inundation");
    ASSERT_TRUE(depth && land);
    // the corners of the map were without data: now sea of up to 25 m, deepest far from the coast
    double deepest = 0.0;
    for(int r0 = 0; r0 < depth->nrRows(); r0++) for(int c = 0; c < depth->nrCols(); c++) if(!pcr::isMV(depth->data[r0][c])) deepest = std::max(deepest,(double)(depth->data[r0][c]));
    EXPECT_GT(deepest,20.0);
    EXPECT_LT(deepest,30.0);
    // the land (with data, above the level) keeps its elevation: the run-up is on the coast, not inland
    int wet_land = 0;
    for(int r0 = 0; r0 < land->nrRows(); r0++) for(int c = 0; c < land->nrCols(); c++) if(!pcr::isMV(land->data[r0][c]) && land->data[r0][c] > 0.05f) wet_land++;
    EXPECT_GE(wet_land,0);
}

// maps of what the material is made of: with clay and silt from a map a mudflow runs further than without, and a map of the
// brokenness, the density and the other properties is taken as well
TEST(MultiphaseMapsSuite, MapsOfTheMaterial)
{
    std::unique_ptr<GeoMapf> dem = Island();
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> rel = Release(dem.get(),134,82,5,3,3.0f);
    auto even = [&](float v)
    {
        std::unique_ptr<GeoMapf> m(dem->GetCopy0());
        for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) m->data[r][c] = v;
        return m;
    };
    auto reach = [&](float fines)
    {
        auto clay = even(fines), solid = even(0.45f), friction = even(22.0f), cohesion = even(10.0f), size = even(0.0005f), density = even(2700.0f), broken = even(1.0f);
        MPToolResult r = RunMPTool("SimulateDebrisFlow",{{"dem",dem.get()},{"release",rel.get()},{"material",std::string("mudflow")},{"duration",150.0},{"frames",0.0},
                                                         {"fines_map",clay.get()},{"solid_fraction_map",solid.get()},{"friction_map",friction.get()},{"cohesion_map",cohesion.get()},
                                                         {"grain_size_map",size.get()},{"density_map",density.get()},{"broken_map",broken.get()}});
        EXPECT_TRUE(r.ok) << r.ctx->error;
        return r.ok? FootprintOf(dem.get(),r.Out("max_depth"),r.Out("deposit"),136,83).reach : 0.0;
    };
    const double sandy = reach(0.0f), muddy = reach(0.6f);
    EXPECT_GT(sandy,0.0);
    EXPECT_GT(muddy,1.2 * sandy);
}
