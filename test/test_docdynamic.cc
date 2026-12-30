// pictures of the dynamic models for the documentation (documentation/dynamic-models.md), from runs on the real lidar
// of the steep island in the example data (data/examples/data/island_dem.tif, 20 m): a debris flow over time, the
// coastal waves running up its shore, the RANS wind over its ridges, and (with FH_EXPERIMENTAL) the multi-hazard model:
// rain that triggers landslides with boulders, and a storm that throws trees.
//
// They take minutes, so they run only when asked: FH_DOC_DYNAMIC=1 (FH_DOC_DYNAMIC=<folder> writes the pictures there,
// for example documentation/image/dynamic; otherwise to test_output/doc_dynamic).

#include <gtest/gtest.h>
#include <chrono>
#include "test_helpers.h"
#include "docimage.h"
#include "model/multiphase/mpmaps.h"
#include "model/fastwind/rans/fwransmaps.h"
#include "visualization/fhkernel.h"
#if FH_EXPERIMENTAL
#include "experimental/multihazard/mhcoupler.h"
#include "experimental/multihazard/mhgustsmaps.h"
#endif

namespace
{
// (the folder is shared by the tests, which ctest runs at the same time: made, never emptied, unlike FHTestDir)
std::string OutDir()
{
    FHTestInit();
    const char * e = std::getenv("FH_DOC_DYNAMIC");
    std::string d = (e != nullptr && std::string(e) != "1")? std::string(e) : (std::filesystem::path(FH_TEST_OUTPUT_DIR) / "doc_dynamic").generic_string();
    std::filesystem::create_directories(d);
    return d;
}

std::unique_ptr<GeoMapf> Island(int r0, int c0, int rows, int cols)
{
    FHTestInit();
    std::unique_ptr<GeoMapf> island(readRaster((std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data" / "island_dem.tif").string()));
    if(!island) return nullptr;
    // a window of the island, in its own coordinates
    std::unique_ptr<GeoMapf> w(FHTestValley(rows,cols,20.0,false,island->west() + c0 * island->cellSizeX(),island->north() + r0 * island->cellSizeY()));
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) w->data[r][c] = island->data[r0 + r][c0 + c];
    return w;
}

fhdocimg::Font & DocFont()
{
    static fhdocimg::Font f;
    static bool loaded = false;
    if(!loaded) { f.Load((std::filesystem::path(FH_TEST_DATA_DIR) / "fonts" / "Inter-Regular.ttf").string()); loaded = true; }
    return f;
}

// (land in the lidar: a height; the sea is no data, -9999 in the file)
bool Land(float v) { return !pcr::isMV(v) && std::isfinite(v) && v > -100.0f && v < 1e5f; }

std::string Min(double t) { std::ostringstream o; if(t < 120) o << (int)(t) << " s"; else o << (int)(t / 60.0 + 0.5) << " min"; return o.str(); }

bool Wanted()
{
    return std::getenv("FH_DOC_DYNAMIC") != nullptr;
}
}

// a debris flow down a valley of the island: the release, the flow at three times, the peak depth and speed
TEST(DocDynamic, DebrisFlowOverTime)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    std::unique_ptr<GeoMapf> dem = Island(180,100,150,150);
    ASSERT_TRUE(dem);
    // the release: a 60 m disc of 3 m on the steep head of a valley, as the tests of the solver
    std::unique_ptr<GeoMapf> release(dem->GetCopy0());
    int rc = 40, cc = 75;
    double hi = -1e30;
    for(int r = 20; r < 60; r++) for(int c = 55; c < 95; c++) if(dem->data[r][c] > hi) { hi = dem->data[r][c]; rc = r; cc = c; }
    for(int r = 0; r < 150; r++) for(int c = 0; c < 150; c++) release->data[r][c] = std::hypot(r - rc,c - cc) <= 3.0? 3.0f : 0.0f;
    mp::MPMapInputs in;
    in.dem = dem.get();
    in.release = release.get();
    mp::MPMaterial m;
    ASSERT_TRUE(mp::MPMaterialByName("debris flow",m));
    mp::MPApplyMaterial(m,in.params);
    in.alpha = m.alpha; in.r_rel = m.r_rel;
    in.params.entrainment = 0.002;
    in.erodible_value = 1.0;
    in.duration = 60.0;
    in.frames = 5;
    std::vector<std::unique_ptr<GeoMapf>> frames;
    std::vector<double> times;
    mp::MPMapResults res = mp::MPRun(in,[&](double t, const mp::MPSolver & s)
    {
        if(t <= 0.0) return;
        frames.push_back(mp::MPFieldMap(s,dem.get(),s.h,true,&s.h));
        times.push_back(t);
    });
    ASSERT_TRUE(res.error.empty()) << res.error;
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Release (m)",release.get()});
    for(size_t k = 0; k < frames.size(); k++) fig.outputs.push_back({"Depth (m) at " + Min(times[k]),frames[k].get()});
    fig.outputs.push_back({"Peak depth (m)",res.h_max.get()});
    fig.outputs.push_back({"Peak speed (m/s)",res.v_max.get()});
    // zoomed to where it went, with a margin
    int r0 = 150, r1 = -1, c0 = 150, c1 = -1;
    for(int r = 0; r < 150; r++) for(int c = 0; c < 150; c++)
    {
        float h = res.h_max->data[r][c];
        if(pcr::isMV(h) || h < 0.05f) continue;
        r0 = std::min(r0,r); r1 = std::max(r1,r); c0 = std::min(c0,c); c1 = std::max(c1,c);
    }
    ASSERT_GE(r1,r0);
    int margin = 12, side = std::max(r1 - r0,c1 - c0) + 2 * margin;
    int rm = (r0 + r1) / 2, cm = (c0 + c1) / 2;
    double dx = dem->cellSizeX(), dy = dem->cellSizeY();
    fig.zoom[0] = dem->west() + (cm - side / 2) * dx; fig.zoom[2] = dem->west() + (cm + side / 2) * dx;
    fig.zoom[3] = dem->north() + (rm - side / 2) * dy; fig.zoom[1] = dem->north() + (rm + side / 2) * dy;
    EXPECT_TRUE(fig.Render(OutDir() + "/debris_flow_island.png"));
}

// waves running up the island's south-east shore: the sea filled around the coast (a shelf sloping from the shore,
// assumed: the lidar has no bathymetry), swell from the open sea
TEST(DocDynamic, CoastalWavesRunUp)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    std::unique_ptr<GeoMapf> dem = Island(380,140,100,100);
    ASSERT_TRUE(dem);
    // the sea: no data in the lidar; a shelf 1:30 from the shore, at most 30 m deep
    int R = 100, C = 100;
    std::vector<int> dist((size_t)(R) * C,-1);
    std::vector<size_t> q;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(Land(dem->data[r][c])) { dist[(size_t)(r) * C + c] = 0; q.push_back((size_t)(r) * C + c); }
    for(size_t k = 0; k < q.size(); k++)
    {
        int r = (int)(q[k] / C), c = (int)(q[k] % C);
        for(int d = 0; d < 4; d++)
        {
            int rr = r + (d == 0) - (d == 1), cc = c + (d == 2) - (d == 3);
            if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
            size_t j = (size_t)(rr) * C + cc;
            if(dist[j] >= 0) continue;
            dist[j] = dist[q[k]] + 1;
            q.push_back(j);
        }
    }
    int sea = 0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        size_t i = (size_t)(r) * C + c;
        if(dist[i] > 0) { dem->data[r][c] = -std::min(15.0f,(float)(dist[i]) * 20.0f / 30.0f); sea++; }
    }
    ASSERT_GT(sea,500) << "the window has no sea";
    mp::MPMapInputs in;
    in.dem = dem.get();
    in.params.manning = 0.025;
    in.params.dispersive = true;
    // the dispersive band only in water of 1 m and more: on this steep real shore a band down to 5 cm became unstable
    in.params.nh_min_depth = 1.0;
    in.params.open_boundaries = false;
    in.params.h_dry = 1e-4;
    in.duration = 240.0;
    in.frames = 4;
    in.prepare = [&](mp::MPSolver & s, std::string & err)
    {
        if(mp::MPFillSea(s,0.0,-1) == 0) { err = "no sea"; return false; }
        mp::MPWaveMaker wm;
        wm.edge = mp::MPSeawardEdge(s,0.0);
        wm.width = 500.0;
        wm.waves.push_back({0.75,40.0,0.0,0.0});
        s.wavemakers.push_back(wm);
        return true;
    };
    std::vector<std::unique_ptr<GeoMapf>> frames;
    std::vector<double> times;
    mp::MPMapResults res = mp::MPRun(in,[&](double t, const mp::MPSolver & s)
    {
        if(t <= 0.0) return;
        std::vector<double> eta(s.h.size(),0.0);
        for(size_t i = 0; i < eta.size(); i++) eta[i] = s.h[i] > 0.01? s.z[i] + s.h[i] : 0.0;
        std::unique_ptr<GeoMapf> m = mp::MPFieldMap(s,dem.get(),eta,true,&s.h);
        frames.push_back(std::move(m));
        times.push_back(t);
    });
    ASSERT_TRUE(res.error.empty()) << res.error;
    //the run-up: the land that the sea reached
    std::unique_ptr<GeoMapf> runup(dem->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float h = res.h_max->data[r][c];
        bool land = dist[(size_t)(r) * C + c] == 0;
        if(land && !pcr::isMV(h) && h > 0.01f) runup->data[r][c] = h; else pcr::setMV(runup->data[r][c]);
    }
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Elevation and shelf (m)",dem.get()});
    for(size_t k = 0; k < frames.size(); k++) fig.outputs.push_back({"Water surface change (m) at " + Min(times[k]),frames[k].get()});
    fig.outputs.push_back({"Run-up depth on land (m)",runup.get()});
    EXPECT_TRUE(fig.Render(OutDir() + "/coastal_waves_island.png"));
}

// the RANS wind over the ridges: speed, gust, turbulence and direction at 10 m
TEST(DocDynamic, WindOverTheRidges)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    std::unique_ptr<GeoMapf> dem = Island(180,100,150,150);
    ASSERT_TRUE(dem);
    fwrans::RansParams P;
    P.speed = 15.0; P.direction = 270.0;
    P.max_iterations = 4000;
    fwrans::RansOnMaps run;
    run.gpu = FHWithGpu;
    auto t0 = std::chrono::steady_clock::now();
    ASSERT_TRUE(run.Run(dem.get(),nullptr,nullptr,P,3)) << run.error;
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "RANS on the " << run.device << ": " << run.s.iterations << " iterations, " << sec << " s" << std::endl;
    fwrans::RansOnMaps::Level L = run.At(10.0);
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Elevation (m)",dem.get()});
    fig.outputs.push_back({"Wind speed at 10 m (m/s)",L.speed.get(),nullptr,nullptr,"",false,{},false,0,"wind speed"});
    fig.outputs.push_back({"Gust at 10 m (m/s)",L.gust.get(),nullptr,nullptr,"",false,{},false,0,"gust"});
    fig.outputs.push_back({"Turbulence intensity at 10 m",L.turbulence.get()});
    fig.outputs.push_back({"Direction at 10 m (degrees)",L.direction.get(),nullptr,nullptr,"",false,{},false,0,"aspect"});
    EXPECT_TRUE(fig.Render(OutDir() + "/wind_rans_island.png"));
}

#if FH_EXPERIMENTAL
// the multi-hazard model: an intense storm wets the soils until slopes fail; the failures run out with boulders
TEST(DocDynamic, RainLandslidesAndBoulders)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    using namespace fhexp::multihazard;
    std::unique_ptr<GeoMapf> dem = Island(180,100,100,100);
    ASSERT_TRUE(dem);
    MHSettings S;
    S.landslides = true; S.bodies = true;
    S.SetRain(200.0); S.duration = 1200.0;
    S.slope.soil_depth = 1.0; S.slope.friction_deg = 33.0; S.slope.cohesion = 6500.0; S.slope.wetness0 = 0.7; S.slope.ks = 200.0 / 3.6e6;
    S.boulders_per_release = 3;
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << m.error;
    std::vector<std::unique_ptr<GeoMapf>> frames;
    std::vector<double> times;
    for(double t : {360.0,720.0,1200.0})
    {
        ASSERT_TRUE(m.Run(t)) << m.error;
        frames.push_back(mp::MPFieldMap(m.flow,dem.get(),m.flow.h,true,&m.flow.h));
        times.push_back(t);
    }
    // the paths of the boulders as a map: the cells they crossed
    std::unique_ptr<GeoMapf> paths(dem->GetCopy0());
    for(int r = 0; r < 100; r++) for(int c = 0; c < 100; c++) pcr::setMV(paths->data[r][c]);
    for(const BodyState & b : m.bodies.States())
    {
        const std::vector<double> & p = m.bodies.Path(b.id);
        for(size_t k = 0; k + 2 < p.size(); k += 3)
        {
            int c = (int)(std::lround(p[k] / m.flow.dx)), r = (int)(std::lround(p[k + 2] / m.flow.dy));
            if(r >= 0 && c >= 0 && r < 100 && c < 100) paths->data[r][c] = (float)(k / 3) * (float)(m.bodies.record_every);
        }
    }
    std::vector<double> fos(m.slopes.fos_min);
    for(double & f : fos) f = std::min(f,3.0);
    std::unique_ptr<GeoMapf> released = mp::MPFieldMap(m.flow,dem.get(),m.released,false);
    for(int r = 0; r < 100; r++) for(int c = 0; c < 100; c++) if(released->data[r][c] <= 0.0f) pcr::setMV(released->data[r][c]);
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Lowest factor of safety",mp::MPFieldMap(m.flow,dem.get(),fos).release()});
    fig.outputs.push_back({"Soil that failed (m)",released.get()});
    for(size_t k = 0; k < frames.size(); k++) fig.outputs.push_back({"Flow depth (m) at " + Min(times[k]),frames[k].get()});
    fig.outputs.push_back({"Boulder paths (time, s)",paths.get(),nullptr,nullptr,"",false,{},false,0,"time"});
    EXPECT_TRUE(fig.Render(OutDir() + "/multihazard_rain_landslides.png"));
    delete fig.inputs[0].map;
}

// the multi-hazard model: a storm of 20 m/s over a forest (assumed: 20 m trees everywhere) throws trees on the ridges
TEST(DocDynamic, StormThrowsTrees)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    using namespace fhexp::multihazard;
    std::unique_ptr<GeoMapf> dem = Island(180,100,150,150);
    ASSERT_TRUE(dem);
    std::unique_ptr<GeoMapf> canopy(dem->GetCopy0());
    for(int r = 0; r < 150; r++) for(int c = 0; c < 150; c++) canopy->data[r][c] = 20.0f;
    MHSettings S;
    S.wind = true; S.trees = true; S.material = "water";
    S.wind_speed = {20.0}; S.wind_dir = {270.0}; S.wind_coarsen = 3; S.wind_iterations = 3000;
    S.duration = 1.0;
    S.gpu = FHWithGpu;
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),canopy.get(),nullptr,nullptr,S)) << m.error;
    ASSERT_TRUE(m.Run()) << m.error;
    std::unique_ptr<GeoMapf> fallen = mp::MPFieldMap(m.flow,dem.get(),m.trees.fallen);
    std::unique_ptr<GeoMapf> gust = mp::MPFieldMap(m.flow,dem.get(),m.gust_max);
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Elevation (m)",dem.get()});
    fig.outputs.push_back({"Gust at the crowns (m/s)",gust.get(),nullptr,nullptr,"",false,{},false,0,"gust"});
    fig.outputs.push_back({"Share of trees thrown",fallen.get(),nullptr,nullptr,"",false,{},false,0,"risk"});
    EXPECT_TRUE(fig.Render(OutDir() + "/multihazard_windthrow.png"));
}

// the multi-hazard model: logs drifting down a river jam against the piers of a bridge and raise the water upstream
TEST(DocDynamic, LogJamAtABridge)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    using namespace fhexp::multihazard;
    int R = 30, C = 150;
    double dx = 2.0;
    std::unique_ptr<GeoMapf> dem(FHTestValley(R,C,dx));
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) dem->data[r][c] = (float)((C - c) * dx * 0.002 + ((r < 2 || r >= R - 2 || c < 1)? 6.0 : 0.0));
    auto X = [&](double c) { return dem->west() + (c + 0.5) * dx; };
    auto Y = [&](double r) { return dem->north() - (r + 0.5) * dx; };
    MHSettings S;
    S.material = "water"; S.bodies = true; S.duration = 900.0;
    MultiHazard m;
    ASSERT_TRUE(m.Setup(dem.get(),nullptr,nullptr,nullptr,S)) << m.error;
    for(int r = 4; r < R - 4; r++) { mp::MPInflow f; f.r = r; f.c = 3; f.t = {0.0,1e6}; f.q = {40.0 / (R - 8),40.0 / (R - 8)}; m.flow.inflows.push_back(f); }
    m.flow.Touch();
    std::vector<Bodies::Box> boxes;
    double zb = (C - 100) * dx * 0.002;
    for(int k = 0; k < 9; k++) boxes.push_back({X(100.0),Y(2.5 + k * 3.0),2.0,0.5,zb - 1.0,zb + 6.0,90.0});
    m.AddStructure("bridge",boxes);
    ASSERT_TRUE(m.Run(400.0)) << m.error;
    std::unique_ptr<GeoMapf> before = mp::MPFieldMap(m.flow,dem.get(),m.flow.h,true,&m.flow.h);
    for(int k = 0; k < 60; k++) m.AddLog(X(50.0 + (k % 6) * 4.0),Y(6.0 + (k / 6) * 1.8),8.0,0.5,(k % 2)? 0.0 : 90.0);
    ASSERT_TRUE(m.Run()) << m.error;
    std::unique_ptr<GeoMapf> after = mp::MPFieldMap(m.flow,dem.get(),m.flow.h,true,&m.flow.h);
    std::vector<double> rise(m.flow.h.size(),0.0);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float a = after->data[r][c], b = before->data[r][c]; if(!pcr::isMV(a) && !pcr::isMV(b)) rise[(size_t)(r) * C + c] = a - b; }
    std::unique_ptr<GeoMapf> change = mp::MPFieldMap(m.flow,dem.get(),rise,false);
    std::unique_ptr<GeoMapf> paths(dem->GetCopy0());
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) pcr::setMV(paths->data[r][c]);
    for(const BodyState & b : m.bodies.States())
    {
        const std::vector<double> & p = m.bodies.Path(b.id);
        for(size_t k = 0; k + 2 < p.size(); k += 3)
        {
            int c = (int)(std::lround(p[k] / dx)), r = (int)(std::lround(p[k + 2] / dx));
            if(r >= 0 && c >= 0 && r < R && c < C) paths->data[r][c] = (float)(k / 3);
        }
    }
    std::unique_ptr<GeoMapf> blocked = mp::MPFieldMap(m.flow,dem.get(),m.blocked,false);
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Depth before the logs (m)",before.get()});
    fig.outputs.push_back({"Log paths (time, s)",paths.get(),nullptr,nullptr,"",false,{},false,0,"time"});
    fig.outputs.push_back({"Blocked share of the cells",blocked.get(),nullptr,nullptr,"",false,{},false,0,"risk"});
    fig.outputs.push_back({"Water level change by the jam (m)",change.get(),nullptr,nullptr,"",false,{},false,0,"change"});
    EXPECT_TRUE(fig.Render(OutDir() + "/multihazard_log_jam.png"));
}

// the gust mode on the island: the LES box over the ridges, driven by the RANS field
TEST(DocDynamic, GustsOverTheRidges)
{
    if(!Wanted()) GTEST_SKIP() << "FH_DOC_DYNAMIC not set";
    using namespace fhexp::multihazard;
    std::unique_ptr<GeoMapf> dem = Island(180,100,100,100);
    ASSERT_TRUE(dem);
    GustMapInputs in;
    in.dem = dem.get();
    in.speed = 15.0; in.direction = 270.0;
    in.length = 1700.0; in.width = 1300.0; in.top = 150.0;
    in.lbm.dl = 25.0; in.lbm.spinup = 120.0; in.lbm.sample = 300.0;
    in.gpu = FHWithGpu;
    GustMapResults r = RunGustsOnMaps(in);
    ASSERT_TRUE(r.error.empty()) << r.error;
    std::cout << r.log;
    fhdocimg::Figure fig;
    fig.dem = dem.get();
    fig.font = &DocFont();
    fig.inputs.push_back({"Elevation (m)",dem.get()});
    fig.outputs.push_back({"Mean wind at 10 m (m/s)",r.mean.get(),nullptr,nullptr,"",false,{},false,0,"wind speed"});
    fig.outputs.push_back({"Gust at 10 m (m/s, 3 s)",r.gust.get(),nullptr,nullptr,"",false,{},false,0,"gust"});
    fig.outputs.push_back({"Gust factor",r.factor.get(),nullptr,nullptr,"",false,{},false,0,"risk"});
    EXPECT_TRUE(fig.Render(OutDir() + "/gusts_les_island.png"));
}
#endif
