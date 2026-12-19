//
// FastTsunami: the command line program
//

#ifndef FT_MAINCLIFUNC_H
#define FT_MAINCLIFUNC_H

#include "../util/platform/fhprojpaths.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>
#include <mutex>
#include <optional>
#include <vector>
#include <filesystem>

#include "../util/platform/executablepath.h"

#include "../common/defines.h"
#include "../common/fferror.h"

#include <Eigen/Core>
#include "../io/csv.h"
#include "../io/ffio.h"

#include "auth.h"
#if FF_HAS_OMP
#include "omp.h"
#endif

#include "../climodelinputs.h"
#include "json/json.hpp"
#include "map/map.h"
#include "../geospatial/map/algorithms.h"
#include "../util/cl/clargparser.h"
#include "../ffinputprepare.h"
#include "../ffoutput.h"
#include "../web/demdownload.h"
#include "../../algorithms/rasteralgorithms/rasterize.h"
#include "../../algorithms/animation/animation.h"

#include "../../model/tsunami/tsmaps.h"
#include "../../model/tsunami/tszones.h"
#include "ftoptions.h"
#include "ftbathy.h"

// the resolution of the elevation model for an area (low, medium or high): about 150, 300 or 600 cells across
inline std::string FTResolution(double ulx, double uly, double brx, double bry, const std::string & q)
{
    double lat = 0.5 * (uly + bry);
    double km = std::max(std::fabs(brx - ulx) * 111.32 * std::cos(lat * M_PI / 180.0),std::fabs(uly - bry) * 110.54);
    double cells = q == "low"? 150.0 : q == "high"? 600.0 : 300.0;
    double want = km * 1000.0 / cells;
    const double res[] = {10,20,40,80,150,300,600};
    for(double r : res) if(r >= want) return std::to_string((int)(r)) + "m";
    return "600m";
}

inline int ftmainclifunc(int argc, const char ** argv)
{
    namespace fs = std::filesystem;
    FF::coutI << "FastTsunami command line tool, version " << FASTHAZARD_VERSION_STRING << " , " << __DATE__ << std::endl;
    FF::coutI << "This software is a commercial property of FastHazard, the Netherlands" << std::endl;
    FF::coutI << "Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << " " << std::endl;

    {
        FHProjSetupResult proj = FHProjSetup();
        if(!proj.folder.empty()) FF::coutI << "proj.db: " << proj.folder << std::endl;
        if(!proj.ok) { FF::coutE << proj.message << std::endl; return -1; }
        if(!proj.message.empty()) FF::coutI << proj.message << std::endl;
    }
    auto t1 = std::chrono::high_resolution_clock::now();

    ArgParser g_parser;
    AddCLTsunamiOptions(g_parser);
    if(parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << FFLastError() << std::endl;
        FF::coutE << "use -help for an explanation on usage" << std::endl;
        return -1;
    }
    FFSetDebug(g_parser.IsArgSet("verbose"));
#if FF_HAS_OMP
    if(g_parser.IsArgSet("cores")) { omp_set_dynamic(0); omp_set_num_threads(g_parser.GetValueI("cores",0)); }
#endif
    CLIHelpPrinting(g_parser);
    if(g_parser.IsArgSet("help") || g_parser.IsArgSet("helpfull")) return 0;

    //the scenarios of a place (no key needed: nothing is downloaded)
    if(g_parser.IsArgSet("scenarioinfo"))
    {
        double lon = g_parser.GetValueD("scenarioinfo",0), lat = g_parser.GetValueD("scenarioinfo",1);
        for(double T : {100.0,500.0,2500.0})
        {
            ts::Scenario s = ts::ScenarioFor(lon,lat,T);
            FF::coutI << "[FastTsunami] " << (int)(T) << " years: " << s.report << std::endl;
        }
        return 0;
    }

    std::string token = g_parser.IsArgSet("token")? g_parser.GetValue("token",0) : std::string();
#if FF_HAS_AUTH
    token = CLICheckAuth(g_parser,token);
#else
    if(g_parser.IsArgSet("key")) token = FHDataToken(g_parser.GetValue("key",0));
#endif
    CLIInitGDAL();

    std::string outdir = g_parser.IsArgSet("outdir")? g_parser.GetValue("outdir",0) : std::string();
    if(!outdir.empty() && outdir.back() != '/' && outdir.back() != '\\') outdir += '/';
    std::string customurl = g_parser.IsArgSet("customurl")? g_parser.GetValue("customurl",0) : std::string();

    ts::MapInputs in;
    bool have_source = false;
    //automatic runs: the area, its elevation and bathymetry, the scenario, the usual outputs
    std::string autoname = g_parser.IsArgSet("autohazard")? "autohazard" : g_parser.IsArgSet("autoscenario")? "autoscenario" : "";
    if(!autoname.empty())
    {
        double ulx = g_parser.GetValueD(autoname,0), uly = g_parser.GetValueD(autoname,1), brx = g_parser.GetValueD(autoname,2), bry = g_parser.GetValueD(autoname,3);
        double lon = 0.5 * (ulx + brx), lat = 0.5 * (uly + bry);
        ts::Scenario sc;
        if(autoname == "autohazard")
        {
            double years = 500.0;
            try { years = std::stod(g_parser.GetValue(autoname,4)); } catch(...) {}
            years = std::clamp(years,50.0,10000.0);
            sc = ts::ScenarioFor(lon,lat,years);
        }else
        {
            sc = ts::ScenarioFor(lon,lat,500.0);
            if(sc.found) sc.mw = std::clamp(g_parser.GetValueD(autoname,4),6.5,9.6);
        }
        FF::coutI << "[FastTsunami] " << sc.report << std::endl;
        if(!sc.found)
        {
            FF::coutE << "[FastTsunami] No earthquake source near this area: give one with -quake, -crater, -landslide or -displacement" << std::endl;
            if(!g_parser.IsArgSet("quake") && !g_parser.IsArgSet("crater") && !g_parser.IsArgSet("landslide") && !g_parser.IsArgSet("displacement")) return -1;
        }else if(!g_parser.IsArgSet("quake"))
        {
            in.src.kind = ts::SourceKind::Earthquake;
            in.src.quake.lon = sc.lon; in.src.quake.lat = sc.lat; in.src.quake.mw = sc.mw;
            in.src.quake.strike = sc.strike; in.src.quake.dip = sc.dip; in.src.quake.rake = sc.rake; in.src.quake.depth_km = sc.depth_km;
            have_source = true;
        }
        std::string res = FTResolution(ulx,uly,brx,bry,g_parser.GetValue(autoname,5));
        if(!g_parser.IsArgSet("dem") && !g_parser.IsArgSet("d_dem"))
            g_parser.Parse("-d_dem",{"cop30",res,std::to_string(ulx),std::to_string(uly),std::to_string(brx),std::to_string(bry)});
        if(!g_parser.IsArgSet("bathy")) g_parser.Parse("-d_bathy",{});
        bool any_out = false;
        for(const char * o : {"waveout","inunout","vmaxout","arrivalout","initout","dout","floorout","oceanwaveout","oceanarrivalout","historyout"}) any_out = any_out || g_parser.IsArgSet(o);
        if(!any_out)
        {
            g_parser.Parse("-waveout",{"tsunami_wave_max.tif"});
            g_parser.Parse("-inunout",{"tsunami_inundation.tif"});
            g_parser.Parse("-vmaxout",{"tsunami_speed_max.tif"});
            g_parser.Parse("-arrivalout",{"tsunami_arrival.tif"});
        }
    }

    //the elevation model
    std::shared_ptr<GeoMapf> DEM;
    if(g_parser.IsArgSet("d_dem"))
    {
        DEM = DownloadAndParseDEM(g_parser.GetValue("d_dem",0),g_parser.GetValue("d_dem",1),g_parser.GetValueD("d_dem",2),g_parser.GetValueD("d_dem",3),
                                  g_parser.GetValueD("d_dem",4),g_parser.GetValueD("d_dem",5),token,customurl);
        if(!DEM) { FF::coutE << "[FastTsunami] Error while downloading the elevation model " << g_parser.GetValue("d_dem",0) << std::endl; return -1; }
    }else if(g_parser.IsArgSet("dem"))
    {
        DEM = LoadFFInputMap(g_parser.GetValue("dem",0));
        if(!DEM) { FF::coutE << "[FastTsunami] Error while reading the elevation model " << g_parser.GetValue("dem",0) << std::endl; return -1; }
    }else
    {
        FF::coutE << "[FastTsunami] No elevation model: use -dem, -d_dem, -autohazard or -autoscenario" << std::endl;
        return -1;
    }
    //structures that block the water: raised on the elevation (as the other models do with -barriers)
    if(g_parser.IsArgSet("barriers"))
    {
        std::shared_ptr<ShapeFile> bs(GetShapeFileFromFileURLorData(g_parser.GetValue("barriers",0)),[](ShapeFile * f) { if(f) { f->Destroy(); delete f; } });
        if(!bs) { FF::coutE << "[FastTsunami] Could not read the barriers " << g_parser.GetValue("barriers",0) << std::endl; return -1; }
        bool has_height = false;
        for(int l = 0; l < bs->GetLayerCount(); l++) has_height = has_height || bs->GetLayer(l)->GetAttributeIndex("height") >= 0;
        if(has_height) Rasterize(DEM.get(),bs.get(),"height",false,0.0,false,false,true);
        else Rasterize(DEM.get(),bs.get(),"",true,10.0f,false,false,true);
        FF::coutI << "[FastTsunami] " << bs->GetShapeCount() << " barriers on the elevation" << std::endl;
    }
    in.dem = DEM.get();

    //the source
    std::shared_ptr<GeoMapf> DISP;
    if(g_parser.IsArgSet("quake"))
    {
        in.src.kind = ts::SourceKind::Earthquake;
        in.src.quake.lon = g_parser.GetValueD("quake",0); in.src.quake.lat = g_parser.GetValueD("quake",1); in.src.quake.mw = g_parser.GetValueD("quake",2);
        have_source = true;
    }
    if(g_parser.IsArgSet("fault"))
    {
        in.src.quake.strike = g_parser.GetValueD("fault",0); in.src.quake.dip = g_parser.GetValueD("fault",1);
        in.src.quake.rake = g_parser.GetValueD("fault",2); in.src.quake.depth_km = g_parser.GetValueD("fault",3);
    }
    if(g_parser.IsArgSet("faultsize"))
    {
        in.src.quake.length_km = g_parser.GetValueD("faultsize",0); in.src.quake.width_km = g_parser.GetValueD("faultsize",1); in.src.quake.slip_m = g_parser.GetValueD("faultsize",2);
    }
    if(g_parser.IsArgSet("rigidity")) in.src.quake.mu = g_parser.GetValueD("rigidity",0);
    if(g_parser.IsArgSet("crater"))
    {
        in.src.kind = ts::SourceKind::Crater;
        in.src.crater.lon = g_parser.GetValueD("crater",0); in.src.crater.lat = g_parser.GetValueD("crater",1);
        in.src.crater.radius = g_parser.GetValueD("crater",2); in.src.crater.depth = g_parser.GetValueD("crater",3);
        have_source = true;
    }
    if(g_parser.IsArgSet("landslide"))
    {
        in.src.kind = ts::SourceKind::Landslide;
        in.src.slide.lon = g_parser.GetValueD("landslide",0); in.src.slide.lat = g_parser.GetValueD("landslide",1);
        in.src.slide.radius = g_parser.GetValueD("landslide",2); in.src.slide.thickness = g_parser.GetValueD("landslide",3);
        have_source = true;
    }
    if(g_parser.IsArgSet("displacement"))
    {
        DISP = LoadFFInputMap(g_parser.GetValue("displacement",0));
        if(!DISP) { FF::coutE << "[FastTsunami] Error while reading the displacement map " << g_parser.GetValue("displacement",0) << std::endl; return -1; }
        in.src.kind = ts::SourceKind::Displacement;
        in.displacement = DISP.get();
        have_source = true;
    }
    in.src.kajiura = !g_parser.IsArgSet("nokajiura");
    if(!have_source)
    {
        FF::coutE << "[FastTsunami] No source: give -quake, -crater, -landslide, -displacement, -autohazard or -autoscenario" << std::endl;
        return -1;
    }

    //the bathymetry
    if(g_parser.IsArgSet("bathy"))
    {
        std::string b = g_parser.GetValue("bathy",0);
        char * end = nullptr;
        double v = std::strtod(b.c_str(),&end);
        if(end != nullptr && *end == 0 && !b.empty()) in.constant_depth = std::fabs(v);
        else in.fill_bathy = [b](GeoMapf & t, std::string & err) { return FTWarpFiles(t,{b},err); };
    }else if(g_parser.IsArgSet("d_bathy") || g_parser.IsArgSet("bathyurl"))
    {
        std::string tmpl = g_parser.IsArgSet("bathyurl")? g_parser.GetValue("bathyurl",0) : std::string();
        in.fill_bathy = [tmpl](GeoMapf & t, std::string & err)
        {
            std::vector<std::string> paths = FTEtopoPaths(t,tmpl);
            if(paths.empty()) { err = "the area of the grid has no coordinates in degrees"; return false; }
            FF::coutI << "[FastTsunami] Bathymetry: ETOPO 2022, " << paths.size() << " tile(s)" << std::endl;
            return FTWarpFiles(t,paths,err);
        };
    }
    if(g_parser.IsArgSet("mindepth")) in.min_depth = g_parser.GetValueD("mindepth",0);
    if(g_parser.IsArgSet("blend")) in.blend_m = g_parser.GetValueD("blend",0);

    //the run
    in.st.duration = g_parser.IsArgSet("duration")? 60.0 * g_parser.GetValueD("duration",0) : 0.0;
    if(g_parser.IsArgSet("sealevel")) in.st.level = g_parser.GetValueD("sealevel",0);
    in.st.dispersive = !g_parser.IsArgSet("nodispersive");
    if(g_parser.IsArgSet("manning")) in.st.manning = g_parser.GetValueD("manning",0);
    if(g_parser.IsArgSet("nest"))
    {
        std::string n = g_parser.GetValue("nest",0);
        in.nest = n == "on"? 1 : n == "off"? 0 : -1;
    }
    if(g_parser.IsArgSet("oceancell")) in.ocean_cell = g_parser.GetValueD("oceancell",0);
    //frames
    std::string history = g_parser.IsArgSet("historyout")? outdir + g_parser.GetValue("historyout",0) : std::string();
    fhalg::History hist;
    hist.type = "simulation";
    std::mutex hist_m;
    if(!history.empty())
    {
        std::error_code ec;
        fs::create_directories(history,ec);
        in.st.frame_dt = g_parser.IsArgSet("framedt")? std::max(1.0,g_parser.GetValueD("framedt",0)) : 60.0;
    }
    std::vector<size_t> frame_count(2,0);
    auto frame = [&](double t, int which, const mp::MPSolver & s, const GeoMapf & ref)
    {
        if(history.empty()) return;
        std::vector<float> eta(s.h.size(),NAN);
        for(size_t i = 0; i < eta.size(); i++) if(s.active[i] && s.h[i] > 0.01) eta[i] = (float)(s.z[i] + s.h[i] - in.st.level);
        std::unique_ptr<GeoMapf> m = ts::detail::MapOf(ref,eta);
        std::string layer = which == 0? "Sea surface" : "Sea surface (ocean)";
        std::string file = fhalg::History::FileName(layer,frame_count[(size_t)(which)]++);
        if(writeRaster(*m,(fs::path(history) / file).string(),"GTiff") < 0) { FF::coutE << "[FastTsunami] Could not write " << file << std::endl; return; }
        std::lock_guard<std::mutex> lock(hist_m);
        hist.Set(t,layer,file);
    };
    int last = -1;
    auto progress = [&](double f, const std::string & what)
    {
        int p = (int)(f * 20.0);
        if(p != last) { last = p; FF::coutI << "[FastTsunami] " << (int)(f * 100.0) << "% (" << what << ")" << std::endl; }
        // (false stops the simulation: a run inside FastHazard that was asked to stop, common/ffrun.h)
        return !FFRunStopped();
    };

    FF::coutI << "[FastTsunami] Simulating" << std::endl;
    ts::MapResults R = ts::RunOnMaps(in,progress,frame);
    FF::coutI << "[FastTsunami] " << R.log << std::endl;
    if(!R.ok) { FF::coutE << "[FastTsunami] " << R.error << std::endl; return -1; }
    FF::coutI << "[FastTsunami] " << R.res.report << std::endl;
    if(in.src.kind == ts::SourceKind::Earthquake)
    {
        char b[200];
        std::snprintf(b,sizeof(b),"Earthquake Mw %.2f: %.0f x %.0f km, slip %.1f m",R.res.mw,R.res.length_km,R.res.width_km,R.res.slip);
        FF::coutI << "[FastTsunami] " << b << std::endl;
    }

    //outputs
    std::string format = g_parser.IsArgSet("cog")? "COG" : "GTIFF";
    bool do_proj = g_parser.IsArgSet("pseudomercator");
    GeoProjection pp = do_proj? GeoProjection::GetFromEPSG(3857) : GeoProjection::GetGeneric();
    auto write = [&](const char * opt, std::unique_ptr<GeoMapf> & m)
    {
        if(!g_parser.IsArgSet(opt)) return;
        if(!m) { FF::coutI << "[FastTsunami] -" << opt << ": no such result in this run (the ocean grid is made only with -nest)" << std::endl; return; }
        std::string path = outdir + g_parser.GetValue(opt,0);
        if(writeRasterProjected(*m,path,format,-1,true,do_proj,pp) < 0) FF::coutE << "[FastTsunami] Could not write " << path << std::endl;
        else FF::coutI << "[FastTsunami] Wrote " << path << std::endl;
    };
    write("waveout",R.wave_max); write("inunout",R.inundation); write("vmaxout",R.speed_max); write("arrivalout",R.arrival);
    write("initout",R.initial); write("dout",R.elevation); write("floorout",R.floor);
    write("oceanwaveout",R.ocean_wave_max); write("oceanarrivalout",R.ocean_arrival); write("oceandout",R.ocean_elevation);
    if(!history.empty() && !hist.times.empty())
    {
        std::string js = hist.Json();
        if(R.elevation && writeRaster(*R.elevation,(fs::path(history) / "terrain.tif").string(),"GTiff") >= 0)
        {
            size_t e = js.find_last_of('}');
            if(e != std::string::npos) js = js.substr(0,e) + ",\n  \"terrain\": \"terrain.tif\"\n" + js.substr(e);
        }
        std::ofstream o(fs::path(history) / "history.json");
        o << js;
        FF::coutI << "[FastTsunami] Wrote " << hist.times.size() << " frames to " << history << std::endl;
    }
    if(g_parser.IsArgSet("reportout"))
    {
        nlohmann::json j;
        j["max_wave_m"] = R.res.max_wave; j["max_inundation_m"] = R.res.max_inundation; j["run_up_m"] = R.res.run_up;
        j["inundated_km2"] = R.res.inundated_m2 / 1e6; j["first_arrival_min"] = R.res.first_arrival_s < 0? -1.0 : R.res.first_arrival_s / 60.0;
        j["nested"] = R.res.nested; j["log"] = R.log; j["report"] = R.res.report;
        if(in.src.kind == ts::SourceKind::Earthquake) { j["mw"] = R.res.mw; j["length_km"] = R.res.length_km; j["width_km"] = R.res.width_km; j["slip_m"] = R.res.slip; j["moment_nm"] = R.res.moment; }
        std::ofstream o(outdir + g_parser.GetValue("reportout",0));
        o << j.dump(2);
    }
    {
        auto t2 = std::chrono::high_resolution_clock::now();
        std::chrono::duration<double, std::milli> ms = t2 - t1;
        FF::coutI << "duration: " << ms.count() / 1000.0 << " s\n";
    }
    return 0;
}

#endif //FT_MAINCLIFUNC_H
