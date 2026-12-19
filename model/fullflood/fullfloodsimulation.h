#ifndef FULLFLOODSIMULATION_H
#define FULLFLOODSIMULATION_H

//the dynamic FullFlood model as an interactive simulation (see simulation.h): the water height, velocity and discharge
//can be watched while the model runs, and the peak results are added to the data catalog at the end

#include <chrono>
#include <mutex>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <array>
#include <map>
#include "../simulation.h"
#include "fullflood.h"
#include "../floodmodelcalls.h"
#include "../../common/registry/clitools.h"
#include "../inputprepare/floodsetup.h"
#include "../../io/iogdal.h"
#include "../../io/iogdalshape.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../algorithms/rasteralgorithms/cascaderefine.h"
#include "../../algorithms/rasteralgorithms/rasterize.h"
#include "../../algorithms/soil/infiltration.h"

// the true size of the cells of a grid over its unit: 1 for a grid in metres, cos(latitude) at the middle of a grid in
// web mercator (EPSG:3857, where the cells are stretched by 1/cos(latitude): 1.62 at 52 degrees). The dynamic model
// computes in metres, as FastFlood does (it makes the same correction, app/ff_cli/inputprepare/ffprepdem.h); degrees are
// already converted by CellSizeXApproximateMeters
inline double FFMercatorCellScale(GeoMapf & m)
{
    GeoProjection p = GeoProjection::GetFromWKT(m.projectionstring());
    if(!p.IsValid() || p.GetEPSG() != 3857) return 1.0;
    const double R = 6378137.0;
    const double y = m.north() + 0.5 * m.nrRows() * m.cellSizeY();
    const double lat = std::atan(std::sinh(y/R));
    return std::max(1e-5,std::cos(lat));
}

// explicit culverts from a file of lines (from the inlet to the outlet, attributes q: the capacity in m3/s and eff: the
// efficiency in %, as -culvertsout of FastFlood) on the grid of dem; the number of culverts that were set
inline int SetFullFloodCulverts(FF_FULLFLOODT * FULLFLOOD, GeoMapf * dem, const std::string & file)
{
    if(FULLFLOOD == nullptr || dem == nullptr) return 0;
    ShapeFile * sf = LoadVector(file);
    if(sf == nullptr) return 0;
    std::shared_ptr<GeoCoordTransformer> tr;
    GeoProjection from = sf->GetProjection(), to = GeoProjection::FromString(dem->projectionstring());
    if(from.IsValid() && to.IsValid() && !from.IsEqualTo(to))
    {
        tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
    }
    std::vector<float> q, eff, rs, cs, rt, ct;
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * l = sf->GetLayer(li);
        if(l == nullptr) continue;
        int iq = l->GetAttributeIndex("q"), ie = l->GetAttributeIndex("eff");
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            Feature * f = l->GetFeature(fi);
            if(f == nullptr || f->GetShapeCount() < 1 || f->GetShape(0) == nullptr) continue;
            LSMShape * s = f->GetShape(0);
            int nv = s->GetVertexCount();
            if(nv < 2) continue;
            LSMVector2 a = s->GetVertex(0), b = s->GetVertex(nv - 1);
            if(tr) { a = tr->Transform(a); b = tr->Transform(b); }
            int r0 = (int)(std::floor((a.y - dem->north())/dem->cellSizeY())), c0 = (int)(std::floor((a.x - dem->west())/dem->cellSizeX()));
            int r1 = (int)(std::floor((b.y - dem->north())/dem->cellSizeY())), c1 = (int)(std::floor((b.x - dem->west())/dem->cellSizeX()));
            if(r0 < 0 || c0 < 0 || r1 < 0 || c1 < 0 || r0 >= dem->nrRows() || r1 >= dem->nrRows() || c0 >= dem->nrCols() || c1 >= dem->nrCols()) continue;
            if(r0 == r1 && c0 == c1) continue;
            auto num = [&](int a_i, double def){ if(a_i < 0) return def; std::string v = l->GetAttributeValue(a_i,f); char * e = nullptr; double d = std::strtod(v.c_str(),&e); return (e != v.c_str() && std::isfinite(d))? d : def; };
            double qv = num(iq,0.0);
            if(!(qv > 0.0)) continue;
            q.push_back((float)(qv));
            eff.push_back((float)(num(ie,100.0)));
            rs.push_back((float)(r0)); cs.push_back((float)(c0));
            rt.push_back((float)(r1)); ct.push_back((float)(c1));
        }
    }
    sf->Destroy();
    delete sf;
    if(q.empty()) return 0;
    FULLFLOOD->SetCulverts((int)(q.size()),q.data(),eff.data(),rs.data(),cs.data(),rt.data(),ct.data());
    return (int)(q.size());
}


class FullFloodSimulation : public Simulation
{
    FF_FULLFLOODT * m_State = nullptr;

    // maps that receive the results of every step (return pointers of the state)
    GeoMapf * m_H = nullptr;
    GeoMapf * m_VX = nullptr;
    GeoMapf * m_VY = nullptr;
    GeoMapf * m_Q = nullptr;
    GeoMapf * m_HMax = nullptr;
    GeoMapf * m_VMax = nullptr;
    GeoMapf * m_AT = nullptr;
    GeoMapf * m_V = nullptr;
    GeoMapf * m_VPeak = nullptr;
    GeoMapf * m_VXPeak = nullptr;
    GeoMapf * m_VYPeak = nullptr;

    double m_EndTime = 3600.0;
    double m_Dt = 60.0;
    double m_Courant = 0.1;
    double m_CourantForced = 0.25;
    double m_Scale = 1.0;
    double m_CellArea = 1.0;
    double m_RainVolume = 0.0;     // m3 of rain and inflow per second (at the start)
    double m_RainDuration = 3600.0;
    bool m_Finished = false;
    double m_StepSeconds = 0.0;      // time spent in the steps of the model (s)
#if FF_HAS_FULLFLOOD_GPU
    std::unique_ptr<FFGpuFlood> m_Gpu;   // the GPU solver (gpu=true), the state lives on the GPU
    bool m_GpuDirty = false;             // the maps are older than the GPU state
#endif
    std::shared_ptr<GeoMapf> m_RefineDEM;
    bool m_NoRefine = false;
    std::string m_OutputFolder;  // where the maps are written at the end (empty: a new folder in the runs folder)
    std::map<std::string,std::string> m_OutFiles;   // the file of every output map (by parameter), "none": not written
    std::vector<std::pair<std::string,std::string>> m_InputFiles;   // boundary conditions, rivers, culverts (files)
    int m_RefineQuality = 5;
    double m_AutoRainDuration = 0.0;   // the duration (h) of the rainfall of the automatic data (0: not known)
    double m_AutoOcean = 0.0;          // the sea level at the coast of the automatic data (coastal process)
    bool m_HasAutoOcean = false;

    static inline float * Ptr(GeoMapf * m)
    {
        return &(m->data[0][0]);
    }

public:

    inline ~FullFloodSimulation()
    {
        if(m_State != nullptr)
        {
#if FF_HAS_FULLFLOOD_GPU
            m_Gpu.reset();
#endif
            FullFloodCleanState(*m_State);
            delete m_State;
            m_State = nullptr;
        }
        delete m_H;
        delete m_VX;
        delete m_VY;
        delete m_Q;
        delete m_HMax;
        delete m_VMax;
        delete m_AT;
        delete m_V;
        delete m_VPeak;
        delete m_VXPeak;
        delete m_VYPeak;
    }

    inline bool Init(ToolContext & ctx) override
    {
        m_NoRefine = ctx.args.GetBool("no_refine",false);
        m_OutputFolder = ctx.args.GetText("output_folder","");
        for(const char * k : {"hmax_file","vmax_file","arrival_file","h_file","q_file"})
        {
            m_OutFiles[k] = ctx.args.GetText(k,"");
        }
        m_RefineDEM.reset();
        GeoMapf * dem_in = ctx.args.GetData<GeoMapf>("dem");

        //the automatic data workflow: use FastFlood's regular autohazard pipeline when data == "automatic",
        //or download elevation/landuse/soils directly for a drawn area in custom mode
        std::shared_ptr<GeoMapf> auto_dem;
        std::unique_ptr<GeoMapf> auto_man, auto_ksat, auto_rain;
        std::unique_ptr<ShapeFile> auto_bcond;
        std::string data = ctx.args.GetText("data","automatic");
        if(dem_in == nullptr || data == "automatic")
        {
            BoundingBox area = ctx.args.Get<BoundingBox>("area",BoundingBox());
            if(!(area.GetSizeX() > 0.0) || !(area.GetSizeY() > 0.0))
            {
                ctx.error = dem_in == nullptr? "Draw the area on the map (or give an elevation model)" : "The automatic data needs an area";
                if(dem_in == nullptr)
                {
                    return false;
                }
            }else
            {
                bool used_ff_auto = false;
                if(data == "automatic")
                {
                    if(const CommandLineProgram * ffprog = FindCommandLineProgram("flood"))
                    {
                        std::string proc = ctx.args.GetText("processes","flashflood");
                        if(proc.empty()) proc = "flashflood";
                        int rp = (int)std::round(std::max(2.0,std::min(1000.0,ctx.args.GetNumber("return_period",100.0))));
                        std::string det = ctx.args.GetText("detail","medium");
                        //the cell size of the elevation: a resolution of choice, else from the level of detail. The model
                        //grid is FastFlood's (at most about 1300 cells wide, the final maps refined to the elevation),
                        //unless the automatic refinement is switched off (no_refine): then the model runs on every cell
                        std::string resc = ctx.args.GetText("resolution","automatic");
                        bool fixed_res = !resc.empty() && resc != "automatic" && std::isdigit((unsigned char)(resc[0]));
                        if(fixed_res) det = resc;
                        bool full_grid = ctx.args.GetBool("no_refine",false);
                        std::string clim = ctx.args.GetText("climate_scenario","none");
                        int clim_yr = (int)std::round(std::max(2020.0,std::min(2100.0,ctx.args.GetNumber("climate_year",2050.0))));
                        std::string run_dir = CLINewRunDir("fullflood_auto");
                        std::string dem_p = run_dir + "/dem.tif";
                        std::string dem_hr_p = run_dir + "/dem_hr.tif";
                        std::string man_p = run_dir + "/man.tif";
                        std::string ksat_p = run_dir + "/ksat.tif";
                        std::string rain_p = run_dir + "/rain.tif";
                        std::string bc_p = run_dir + "/bcond.geojson";
                        std::vector<std::string> ffargs = {
                            "-autohazard",
                            std::to_string(area.GetMinX()),
                            std::to_string(area.GetMaxY()),
                            std::to_string(area.GetMaxX()),
                            std::to_string(area.GetMinY()),
                            proc,
                            std::to_string(rp),
                            det,
                            "-p24h",
                            "-osmchanshape",
                            "-dlrout", dem_p,
                            "-dout", dem_hr_p,
                            "-manout", man_p,
                            "-ksatout", ksat_p,
                            "-rainout", rain_p,
                            "-bcondout", bc_p,
                            "-channelout", run_dir + "/channels.geojson",
                            "-culvertsout", run_dir + "/culverts.geojson"
                        };
                        if(full_grid)
                        {
                            ffargs.push_back("-noautorefine");
                        }
                        //climate change: the scenario, the period and the quantile as part of the processes (as FastFlood
                        //reads them, for example flashflood+ssp2452050q50)
                        if(!clim.empty() && clim != "none")
                        {
                            std::string q = ctx.args.GetText("climate_quantile","50");
                            if(q != "15" && q != "85") q = "50";
                            std::string tag = clim + std::to_string(clim_yr) + "q" + q;
                            ffargs[5] = proc + "+" + tag;
                            ctx.Log("Climate change: " + clim + ", " + std::to_string(clim_yr) + ", quantile " + q);
                        }
                        //the detailed setup (elevation, land use, infiltration, rainfall, boundary conditions, ...)
                        {
                            std::string serr;
                            if(!FloodSetupArgsLive(ctx.args,std::to_string(rp),run_dir,ffargs,serr,[&ctx](const std::string & l){ ctx.Log(l); }))
                            {
                                ctx.error = serr;
                                return false;
                            }
                        }
                        //(a dam break needs dams; climate change is the climate scenario, not a process)
                        if(proc.find("dambreak") != std::string::npos && ctx.args.GetText("bc_mode","automatic") != "dam break")
                        {
                            ctx.Log("Warning: the dam break process needs the dams: set Boundary conditions to Dam break, with the points of the dams and their height");
                        }
                        if(proc == "climate")
                        {
                            proc = "flashflood";
                            ctx.Log("Climate change is set with the climate scenario: the flash flood process is simulated, with climate change");
                            ffargs[5] = ffargs[5] == "climate"? std::string("flashflood+climate") : "flashflood" + ffargs[5].substr(7);
                        }
                        ctx.Progress(0.0,"Preparing FastFlood automatic inputs");
                        ctx.Log("Running FastFlood automatic data pipeline (" + proc + ", RP " + std::to_string(rp) + "y, " + det + ")");
                        CLIRunProgram(ctx,*ffprog,ffargs,{},false,run_dir);
                        if(std::filesystem::exists(dem_p))
                        {
                            GeoMapf * dm = readRaster(dem_p);
                            if(dm != nullptr && dm->nrRows() >= 3 && dm->nrCols() >= 3)
                            {
                                //(the river beds wider than a few cells are in the elevation: the bathymetry estimate of the pipeline)
                                auto_dem.reset(dm);
                                dem_in = auto_dem.get();
                                if(std::filesystem::exists(man_p)) auto_man.reset(readRaster(man_p));
                                if(std::filesystem::exists(ksat_p)) auto_ksat.reset(readRaster(ksat_p));
                                if(std::filesystem::exists(rain_p)) auto_rain.reset(readRaster(rain_p));
                                //(the duration of that rainfall: the map is an intensity over it)
                                {
                                    std::ifstream df(rain_p + ".duration");
                                    double d = 0.0;
                                    if(df >> d && d > 0.0 && std::isfinite(d)) m_AutoRainDuration = d;
                                    //(and the sea level at the coast, for the coastal process)
                                    std::ifstream of(rain_p + ".ocean");
                                    double o = 0.0;
                                    if(of >> o && std::isfinite(o)) { m_AutoOcean = o; m_HasAutoOcean = true; }
                                }
                                if(std::filesystem::exists(bc_p)) auto_bcond.reset(LoadVector(bc_p));
                                //(shown on request in the interface, with their attributes; only those with features:
                                // a run without rivers writes an empty collection, which is no layer to show)
                                m_InputFiles.clear();
                                auto listed = [&](const std::string & name, const std::string & path, ShapeFile * loaded)
                                {
                                    if(!std::filesystem::exists(path)) return;
                                    std::unique_ptr<ShapeFile> own;
                                    if(loaded == nullptr)
                                    {
                                        try { own.reset(LoadVector(path)); } catch(...) { }
                                        loaded = own.get();
                                    }
                                    if(loaded != nullptr && loaded->GetFeatureCount() > 0) m_InputFiles.push_back({name,path});
                                };
                                listed("Discharge boundary conditions",bc_p,auto_bcond.get());
                                listed("River network",run_dir + "/channels.geojson",nullptr);
                                listed("Culverts",run_dir + "/culverts.geojson",nullptr);
                                if(!m_NoRefine && std::filesystem::exists(dem_hr_p))
                                {
                                    GeoMapf * hr = readRaster(dem_hr_p);
                                    if(hr != nullptr && hr->nrRows() >= 3 && hr->nrCols() >= 3)
                                    {
                                        m_RefineDEM.reset(hr);
                                    }else
                                    {
                                        delete hr;
                                    }
                                }
                                used_ff_auto = true;
                            }else
                            {
                                delete dm;
                            }
                        }
                    }
                }
                if(!used_ff_auto)
                {
                    std::string res = ctx.args.GetText("resolution","automatic");
                    if(res.empty() || res == "automatic")
                    {
                        std::string det = ctx.args.GetText("detail","medium");
                        if(det == "low") res = "90m";
                        else if(det == "high") res = "10m";
                        else if(det == "veryhigh") res = "5m";
                        else if(!det.empty() && std::isdigit((unsigned char)(det[0])) && det.back() == 'm') res = det;
                        else res = "20m";
                    }
                    ctx.Progress(0.0,"Downloading elevation");
                    ctx.Log("Downloading the elevation (" + res + ") for the area");
                    try
                    {
                        std::string dl_key = GetSessionManager().Current().token;
                        if(dl_key.empty()) dl_key = CLIDataTokenFromKey(GetCommandLineSettings().key);
                        auto_dem = DownloadAndParseDEM(ctx.args.GetText("dem_source","cop30"),res,area.GetMinX(),area.GetMaxY(),area.GetMaxX(),area.GetMinY(),dl_key,"");
                    }catch(...)
                    {
                        auto_dem = nullptr;
                    }
                    if(!auto_dem)
                    {
                        ctx.error = "Could not download the elevation for the area (check the connection and the key)";
                        return false;
                    }
                    dem_in = auto_dem.get();
                    if(ctx.args.GetData<GeoMapf>("manning") == nullptr)
                    {
                        ctx.Progress(0.0,"Downloading land use");
                        try { auto_man.reset(GetFastFloodManning(dem_in)); } catch(...) { ctx.Log("Warning: no land use, the roughness value is used"); }
                    }
                    if(ctx.args.GetData<GeoMapf>("ksat") == nullptr)
                    {
                        ctx.Progress(0.0,"Downloading soils");
                        try { auto_ksat.reset(GetFastFloodKSat(dem_in)); } catch(...) { ctx.Log("Warning: no soil data, the infiltration value is used"); }
                    }
                }
                //the downloaded inputs in the data catalog, to look at and to use again
                ctx.Output<GeoMapf>(dem_in->GetCopy(),"Elevation (automatic)");
                if(auto_man) ctx.Output<GeoMapf>(auto_man->GetCopy(),"Roughness (automatic)");
                if(auto_ksat) ctx.Output<GeoMapf>(auto_ksat->GetCopy(),"Infiltration capacity (automatic)");
                if(auto_rain) ctx.Output<GeoMapf>(auto_rain->GetCopy(),"Rainfall (automatic)");
            }
        }
        if(dem_in == nullptr)
        {
            ctx.error = "No elevation model";
            return false;
        }
        if(dem_in->nrRows() < 3 || dem_in->nrCols() < 3)
        {
            ctx.error = "The elevation model is too small";
            return false;
        }

        //the state owns its input maps (they are deleted with the state), so copies are made; with a resolution of
        //choice and an elevation model of another cell size (a given one), the model grid is that elevation resampled
        //(the original refines the final maps)
        GeoMapf * dem = nullptr;
        {
            std::string resc = ctx.args.GetText("resolution","automatic");
            float target = 0.0f;
            if(!resc.empty() && resc != "automatic" && std::isdigit((unsigned char)(resc[0])))
            {
                target = (float)(std::atof(resc.c_str()));
            }
            double cell = dem_in->CellSizeXApproximateMeters();
            if(target > 0.0f && cell > 0.0 && std::fabs(cell/target - 1.0) > 0.05)
            {
                float scale = (float)(cell/target);
                GeoMapf * rs = nullptr;
                try
                {
                    rs = ReSampleLinear(dem_in,scale);
                }catch(...)
                {
                    rs = nullptr;
                }
                if(rs != nullptr && rs->nrRows() >= 3 && rs->nrCols() >= 3)
                {
                    ctx.Log("The elevation (" + std::to_string(cell).substr(0,6) + " m cells) resampled to the model resolution of " + resc);
                    if(!m_NoRefine && scale < 1.0f && m_RefineDEM == nullptr)
                    {
                        m_RefineDEM.reset(dem_in->GetCopy());
                    }
                    dem = rs;
                }else
                {
                    delete rs;
                    ctx.Log("Warning: the elevation could not be resampled to " + resc + ", its own cells are used");
                }
            }
        }
        if(dem == nullptr)
        {
            dem = dem_in->GetCopy();
        }
        //barriers and walls raised into the elevation model (all solvers see them): the attribute height (m above the
        //terrain), otherwise barrier_height
        {
            std::string bfile = ctx.args.GetText("barriers","");
            if(!bfile.empty())
            {
                std::unique_ptr<ShapeFile> bs(LoadVector(bfile));
                if(!bs || bs->GetShapeCount() == 0)
                {
                    ctx.Log("Warning: no barriers in " + bfile);
                }else
                {
                    bool has_height = false;
                    for(int l = 0; l < bs->GetLayerCount(); l++)
                    {
                        if(bs->GetLayer(l)->GetAttributeIndex("height") >= 0) has_height = true;
                    }
                    float bh = (float)(ctx.args.GetNumber("barrier_height",10.0));
                    for(GeoMapf * target : {dem,m_RefineDEM.get()})
                    {
                        if(target == nullptr) continue;
                        if(has_height) Rasterize(target,bs.get(),"height",false,0.0,false,false,true);
                        else Rasterize(target,bs.get(),"",true,bh,false,false,true);
                    }
                    ctx.Log("Barriers: " + std::to_string(bs->GetShapeCount()) + " shapes raised into the elevation model" + (has_height? std::string(" (attribute height)") : " by " + std::to_string(bh) + " m"));
                }
            }
        }
        auto map_or_value = [&](const std::string & map_name, const std::string & value_name, double def, GeoMapf * automatic = nullptr) -> GeoMapf *
        {
            GeoMapf * in = ctx.args.GetData<GeoMapf>(map_name);
            if(in == nullptr && automatic != nullptr)
            {
                in = automatic;
            }
            if(in != nullptr)
            {
                if(in->nrRows() == dem->nrRows() && in->nrCols() == dem->nrCols())
                {
                    return in->GetCopy();
                }
                //(a map on the grid of the elevation before it was resampled to the model resolution: resampled the
                //same way; other grids are not used)
                if(in->nrCols() > 0 && std::fabs(in->west() - dem->west()) < 0.5 * std::fabs(in->cellSizeX()) && std::fabs(in->north() - dem->north()) < 0.5 * std::fabs(in->cellSizeY()))
                {
                    GeoMapf * rs = nullptr;
                    try
                    {
                        rs = ReSampleLinear(in,(float)(dem->nrCols())/(float)(in->nrCols()));
                    }catch(...)
                    {
                        rs = nullptr;
                    }
                    if(rs != nullptr && rs->nrRows() == dem->nrRows() && rs->nrCols() == dem->nrCols())
                    {
                        return rs;
                    }
                    delete rs;
                }
                ctx.Log("Warning: " + map_name + " is on another grid than the elevation model, the value " + value_name + " is used");
            }
            GeoMapf * m = dem->GetCopy0();
            float v = (float)(ctx.args.GetNumber(value_name,def));
            FOR_ROW_COL_MV(m)
            {
                m->data[r][c] = v;
            }
            return m;
        };
        GeoMapf * man = map_or_value("manning","manning_value",0.05,auto_man.get());
        GeoMapf * ksat = map_or_value("ksat","ksat_value",0.0,auto_ksat.get());
        double default_rain = 50.0;
        if(data == "automatic" && !ctx.args.Has("rain_intensity") && ctx.args.Has("return_period"))
        {
            double rp = std::max(2.0,std::min(1000.0,ctx.args.GetNumber("return_period",100.0)));
            default_rain = 20.0 + 13.0 * std::log(rp);
        }
        GeoMapf * rain = map_or_value("rain","rain_intensity",default_rain,auto_rain.get());

        //the cells in metres (a grid in web mercator: their true size, see FFMercatorCellScale), as the rain map and the
        //discharges of the FastFlood pipeline are made
        const double metric = FFMercatorCellScale(*dem);
        double dx = dem->CellSizeXApproximateMeters() * metric;
        double dy = std::fabs(dem->cellSizeY()) * (std::fabs(dem->cellSizeX()) > 0.0? dx/std::fabs(dem->cellSizeX()) : 1.0);
        m_CellArea = std::max(1e-6,dx * dy);
        if(metric != 1.0)
        {
            ctx.Log("Web mercator grid: cells of " + std::to_string(std::fabs(dem->cellSizeX())).substr(0,6) + " map units are " +
                    std::to_string(dx).substr(0,6) + " m on the ground (the model computes in metres)");
        }

        //a point inflow (m3/s) is given as rainfall at one cell, the model spreads it over the river cross-section
        double q_in = ctx.args.GetNumber("inflow_discharge",0.0);
        if(q_in > 0.0 && ctx.args.Has("inflow_x") && ctx.args.Has("inflow_y"))
        {
            double x = ctx.args.GetNumber("inflow_x",0.0);
            double y = ctx.args.GetNumber("inflow_y",0.0);
            int c = (int)std::floor((x - dem->west())/dem->cellSizeX());
            int r = (int)std::floor((y - dem->north())/dem->cellSizeY());
            if(r >= 0 && c >= 0 && r < dem->nrRows() && c < dem->nrCols() && !pcr::isMV(dem->data[r][c]))
            {
                rain->data[r][c] += (float)(q_in/m_CellArea * 3600.0 * 1000.0);
                ctx.Log("Inflow of " + std::to_string(q_in) + " m3/s at row " + std::to_string(r) + ", column " + std::to_string(c));
            }else
            {
                ctx.Log("Warning: the inflow point is outside the elevation model, it is not used");
            }
        }

        //boundary condition points (vector file or ShapeFile with discharge / q attribute)
        {
            //(with the automatic data the boundary conditions of the FastFlood pipeline: they hold the points given
            //in the setup and the automatic rivers or dam breaks, so a given file is not added a second time. Its rain
            //map (-rainout) holds the rain alone, so every discharge comes in here once)
            ShapeFile * bc_ptr = auto_bcond? nullptr : ctx.args.GetData<ShapeFile>("bcond");
            std::unique_ptr<ShapeFile> bc_owned;
            if(bc_ptr == nullptr && !auto_bcond && ctx.args.Has("bcond"))
            {
                std::string bc_path = ctx.args.GetText("bcond");
                if(!bc_path.empty())
                {
                    bc_owned.reset(LoadVector(bc_path));
                    bc_ptr = bc_owned.get();
                }
            }
            if(bc_ptr == nullptr && auto_bcond)
            {
                bc_ptr = auto_bcond.get();
            }
            if(bc_ptr != nullptr && bc_ptr->GetLayerCount() > 0)
            {
                GeoProjection dem_proj = GeoProjection::GetFromWKT(dem->projectionstring());
                GeoProjection bc_proj = bc_ptr->GetProjection();
                if(!bc_proj.IsValid()) bc_proj = GeoProjection::GetFromEPSG(4326);
                std::unique_ptr<GeoCoordTransformer> tr;
                if(dem_proj.IsValid() && bc_proj.IsValid() && !dem_proj.IsEqualTo(bc_proj))
                {
                    tr.reset(GeoCoordTransformer::GetCoordTransformer(bc_proj,dem_proj));
                }
                int applied = 0;
                for(int li = 0; li < bc_ptr->GetLayerCount(); li++)
                {
                    ShapeLayer * sl = bc_ptr->GetLayer(li);
                    if(sl == nullptr) continue;
                    int attr_q = -1;
                    for(int a = 0; a < sl->GetNumberOfAttributes(); a++)
                    {
                        std::string an = sl->GetAttributeName(a);
                        std::transform(an.begin(),an.end(),an.begin(),[](unsigned char ch){ return (char)std::tolower(ch); });
                        if(an == "discharge" || an == "q" || an == "q_m3s" || an == "inflow")
                        {
                            attr_q = a;
                            break;
                        }
                    }
                    for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                    {
                        Feature * feat = sl->GetFeature(fi);
                        if(feat == nullptr) continue;
                        double qv = 0.0;
                        if(attr_q >= 0)
                        {
                            try { qv = std::stod(sl->GetAttributeValue(attr_q,fi)); } catch(...) { qv = 0.0; }
                        }
                        if(!(qv > 0.0)) continue;
                        LSMVector2 pt = feat->GetCentroid();
                        if(tr)
                        {
                            pt = tr->Transform(pt);
                        }
                        int cc = (int)std::floor((pt.x - dem->west())/dem->cellSizeX());
                        int rr = (int)std::floor((pt.y - dem->north())/dem->cellSizeY());
                        if(rr >= 0 && cc >= 0 && rr < dem->nrRows() && cc < dem->nrCols() && !pcr::isMV(dem->data[rr][cc]))
                        {
                            rain->data[rr][cc] += (float)(qv/m_CellArea * 3600.0 * 1000.0);
                            applied++;
                        }
                    }
                }
                ctx.Log("Applied " + std::to_string(applied) + " boundary condition inflow point(s)");
            }
        }

        //the duration of the rainfall and inflow: given, or 0 (automatic): the duration of the design rainfall of the
        //FastFlood pipeline (its rainfall map is an intensity over that duration), else 1 hour
        double duration_h = ctx.args.GetNumber("rain_duration",0.0);
        if(!(duration_h > 0.0))
        {
            duration_h = m_AutoRainDuration > 0.0? m_AutoRainDuration : 1.0;
            ctx.Log("Rainfall duration " + std::to_string(duration_h).substr(0,6) + " h" + (m_AutoRainDuration > 0.0? std::string(" (the design rainfall of the automatic data)") : std::string()));
        }
        m_RainDuration = duration_h * 3600.0;
        //the time to simulate: given, or 0 (automatic): the rainfall and one hour after it, at least two hours
        double sim_h = ctx.args.GetNumber("simulation_time",0.0);
        if(!(sim_h > 0.0))
        {
            //(long design durations, such as the 10 days of the river process, are cut at 12 hours: the
            //boundary conditions continue, and the floodplains fill in hours)
            sim_h = std::clamp(duration_h + 1.0,2.0,12.0);
            ctx.Log("Simulation time " + std::to_string(sim_h).substr(0,6) + " h");
        }
        m_EndTime = std::max(1.0,sim_h * 3600.0);
        m_Dt = std::max(0.1,ctx.args.GetNumber("timestep",60.0));
        m_Courant = ctx.args.GetNumber("courant",0.1);
        m_CourantForced = ctx.args.GetNumber("courant_forced",0.25);
        m_Scale = ctx.args.GetNumber("refinement",1.0);

        //infiltration: the dynamic solver has no infiltration of its own (the ksat map was passed on but not used), so
        //the rain becomes runoff here, with Green-Ampt over the storm as in the hydrology of the command line model
        //(f = K (1 + psi / L); porosity 0.45, relative soil moisture 0.7)
        if(ksat != nullptr && ksat->nrRows() == rain->nrRows() && ksat->nrCols() == rain->nrCols())
        {
            double vol_in = 0.0, vol_inf = 0.0;
            const double dur_s = std::min(240.0,std::max(0.01,duration_h)) * 3600.0;
            #pragma omp parallel for reduction(+:vol_in,vol_inf)
            for(int r = 0; r < rain->nrRows(); r++)
            {
                for(int c = 0; c < rain->nrCols(); c++)
                {
                    float p = rain->data[r][c];
                    float k = ksat->data[r][c];
                    if(pcr::isMV(p) || pcr::isMV(k) || !(p > 0.0f) || !(k > 0.0f) || p >= 10000.0f)
                    {
                        continue;
                    }
                    const double porosity = 0.45;
                    const double sm = 0.7;
                    double psi = 250.0 * std::pow(60.0 * std::max(0.5,(double)k),-0.5)/100.0;
                    float wf = 0.025f;
                    double t = 0.0, dt = 0.05 * 3600.0, infil = 0.0;
                    int i_step = 0;
                    while(t < dur_s)
                    {
                        dt = std::max(1.0,std::min(dt,dur_s - t));
                        float water = (float)((p/3600000.0) * dt);
                        std::pair<float,float> st = GreenAndAmpt(wf,water,1.5f,(float)(k/3600000.0),(float)porosity,(float)(sm * porosity),(float)psi,(float)dt);
                        infil += (porosity - sm * porosity) * (st.first - wf);
                        wf = st.first;
                        t += dt;
                        i_step++;
                        if(i_step >= 10) dt += 0.05 * 3600.0;
                    }
                    double frac = std::max(0.0,std::min(1.0,(infil * 1000.0)/(p * dur_s/3600.0)));
                    vol_in += p;
                    vol_inf += p * frac;
                    rain->data[r][c] = (float)(p * (1.0 - frac));
                }
            }
            ctx.Log("Infiltration (Green-Ampt): " + std::to_string(vol_in > 0.0? 100.0 * vol_inf/vol_in : 0.0).substr(0,5) + "% of the rain");
        }

        m_RainVolume = 0.0;
        FOR_ROW_COL_MV(rain)
        {
            m_RainVolume += rain->data[r][c]/3600000.0 * m_CellArea;
        }

        ctx.Log("Grid " + std::to_string(dem->nrCols()) + " x " + std::to_string(dem->nrRows()) + ", cell size " + std::to_string(dx) + " m");
        //the grid as it is on the map (the maps that are shown, places of culverts); the model gets its maps with the
        //cells at their size in metres (same rows and columns), so its slopes, areas and volumes are true
        std::unique_ptr<GeoMapf> grid(dem->GetCopy0());
        if(metric != 1.0)
        {
            for(GeoMapf * m : {dem,man,ksat,rain})
            {
                if(m == nullptr) continue;
                m->setcellSizeX(m->cellSizeX() * metric);
                m->setcellSizeY(m->cellSizeY() * metric);
            }
        }
        ctx.Progress(0.0,"Setting up the flow grids");
        m_State = InitFullFloodModel(dem,man,ksat,rain,duration_h,ctx.args.GetBool("adaptive_grid",false),ctx.args.GetBool("caching",true));
        if(m_State == nullptr)
        {
            ctx.error = "Could not set up the model";
            return false;
        }
        m_State->at_threshold = (float)(ctx.args.GetNumber("flood_threshold",0.1));
        m_State->kinematic_frac = (float)(ctx.args.GetNumber("kinematic_runoff",0.005));
        m_State->cache_sens = ctx.args.GetNumber("cache_sensitivity",1.0);
        m_State->SetWHInitial((float)(ctx.args.GetNumber("initial_depth",0.0)));
        //the coastal process: the sea level of the automatic data at the open boundary
        if(m_HasAutoOcean)
        {
            m_State->SetOceanBoundary((float)(m_AutoOcean));
            ctx.Log("Sea level at the coast " + std::to_string(m_AutoOcean).substr(0,6) + " m (the coastal process)");
        }
        //explicit culverts (the culverts of the FastFlood pipeline, -d_culverts): water from the inlet to the outlet
        //cell, up to the capacity of the culvert
        if(ctx.args.GetBool("d_culverts",true))
        {
            for(const auto & in : m_InputFiles)
            {
                if(in.first != "Culverts") continue;
                int n = 0;
                try
                {
                    n = SetFullFloodCulverts(m_State,grid.get(),in.second);
                }catch(...)
                {
                    n = 0;
                }
                ctx.Log(n > 0? "Explicit culverts: " + std::to_string(n) : std::string("No culverts in the area"));
            }
        }

        m_H = grid->GetCopy0();
        m_VX = grid->GetCopy0();
        m_VY = grid->GetCopy0();
        m_Q = grid->GetCopy0();
        m_HMax = grid->GetCopy0();
        m_VMax = grid->GetCopy0();
        m_AT = grid->GetCopy0();
        m_V = grid->GetCopy0();
        m_VPeak = grid->GetCopy0();
        m_VXPeak = grid->GetCopy0();
        m_VYPeak = grid->GetCopy0();
        m_State->SetCustomReturnPointers(Ptr(m_H),Ptr(m_VX),Ptr(m_VY),Ptr(m_Q),Ptr(m_HMax),Ptr(m_VMax),Ptr(m_AT));
        if(ctx.args.GetBool("gpu",false))
        {
#if FF_HAS_FULLFLOOD_GPU
            FFGpuOptions o;
            o.exact = ctx.args.GetBool("gpu_exact",false);
            o.local_timestep = ctx.args.GetBool("gpu_local_timestep",false);
            o.subgrid = (int)(ctx.args.GetNumber("gpu_subgrid",0.0));
            o.adaptive = ctx.args.GetBool("gpu_adaptive",true);
            o.load = std::clamp(ctx.args.GetNumber("gpu_load",90.0),10.0,100.0)/100.0;
            std::unique_ptr<FFGpuFlood> g = std::make_unique<FFGpuFlood>();
            std::string err;
            ctx.Progress(0.0,"Setting up the GPU solver");
            if(g->Init(*m_State,o,err))
            {
                ctx.Log(g->Log());
                ctx.Log("The simulation runs on the GPU: " + g->Info().renderer);
                m_Gpu = std::move(g);
            }else
            {
                ctx.Log("The GPU solver is not used: " + err + " (the simulation runs on the CPU)");
            }
#else
            ctx.Log("This build has no GPU solver (the simulation runs on the CPU)");
#endif
        }
        return true;
    }

    inline bool Step(ToolContext & ctx) override
    {
        if(m_State == nullptr)
        {
            ctx.error = "The simulation is not set up";
            return false;
        }
        double dt = std::min(m_Dt,std::max(0.1,m_EndTime - m_State->time_sec));
        auto t_step0 = std::chrono::steady_clock::now();
#if FF_HAS_FULLFLOOD_GPU
        if(m_Gpu)
        {
            std::string err;
            if(!m_Gpu->Step(*m_State,dt,m_Courant,-1.0,err))
            {
                ctx.error = err;
                return false;
            }
            m_GpuDirty = true;
            m_StepSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t_step0).count();
            if(m_State->step % 20 == 1)
            {
                ctx.Log(m_Gpu->Log());
            }
            ctx.Progress(Time()/EndTime(),"t = " + std::to_string(Time()/60.0).substr(0,6) + " min (GPU)");
            return true;
        }
#endif
        //(every simulation steps its own state: several run at once)
        StepFullFlood(m_State,dt,m_Courant,m_CourantForced,m_Scale,true,true);

        m_StepSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t_step0).count();
        //velocity magnitude
        FOR_ROW_COL_MV(m_V)
        {
            float vx = m_VX->data[r][c];
            float vy = m_VY->data[r][c];
            m_V->data[r][c] = (pcr::isMV(vx) || pcr::isMV(vy))? 0.0f : std::sqrt(vx*vx + vy*vy);
            //(the velocity components at the time of the peak velocity: the direction of the fastest flow, for arrows)
            float vm = m_V->data[r][c];
            if(vm > m_VPeak->data[r][c]) { m_VPeak->data[r][c] = vm; m_VXPeak->data[r][c] = m_VX->data[r][c]; m_VYPeak->data[r][c] = m_VY->data[r][c]; }
        }
        ctx.Progress(Time()/EndTime(),"t = " + std::to_string(Time()/60.0).substr(0,6) + " min");
        return true;
    }

    inline void Sync() override
    {
#if FF_HAS_FULLFLOOD_GPU
        if(m_Gpu && m_GpuDirty && m_State != nullptr)
        {
            m_Gpu->Download(*m_State,true,true);
            FOR_ROW_COL_MV(m_V)
            {
                float vx = m_VX->data[r][c];
                float vy = m_VY->data[r][c];
                m_V->data[r][c] = (pcr::isMV(vx) || pcr::isMV(vy))? 0.0f : std::sqrt(vx*vx + vy*vy);
                //(the velocity components at the time of the peak velocity: the direction of the fastest flow, for arrows)
                float vm = m_V->data[r][c];
                if(vm > m_VPeak->data[r][c]) { m_VPeak->data[r][c] = vm; m_VXPeak->data[r][c] = m_VX->data[r][c]; m_VYPeak->data[r][c] = m_VY->data[r][c]; }
            }
            m_GpuDirty = false;
        }
#endif
    }

    inline double Time() const override
    {
        return m_State != nullptr? m_State->time_sec : 0.0;
    }

    inline double EndTime() const override
    {
        return m_EndTime;
    }

    inline std::vector<SimulationMap> LiveMaps() override
    {
        return {
            {"Water height","m",m_H},
            {"Velocity","m/s",m_V},
            {"Velocity X","m/s",m_VX},
            {"Velocity Y","m/s",m_VY},
            {"Discharge","m3/s",m_Q},
            {"Maximum water height","m",m_HMax},
            {"Maximum velocity","m/s",m_VMax},
            {"Arrival time","h",m_AT}
        };
    }

    inline std::vector<std::pair<std::string,std::string>> InputFiles() override
    {
        return m_InputFiles;
    }

    // rain and inflow, the water on the surface, and what infiltrated or left the area, over time
    inline std::vector<std::pair<std::string,double>> Balance() override
    {
        //the water balance of the model itself (fullflood_step.h): what came in, went out and is stored, the error
#if FF_HAS_FULLFLOOD_GPU
        if(!m_Gpu)
#endif
        if(m_State != nullptr && m_State->step > 0)
        {
            FFSeriesRow r = FFWaterBalanceRow(m_State->balance);
            r.erase(r.begin());   // (the time is the x of the history)
            return r;
        }
        //(the solver on the GPU: from the rain given and the water on the surface)
        double vol = 0.0;
        if(m_H != nullptr)
        {
            FOR_ROW_COL_MV(m_H)
            {
                float h = m_H->data[r][c];
                if(h > 0.0f) vol += h * m_CellArea;
            }
        }
        double t = Time();
        double rate = t < m_RainDuration? m_RainVolume : 0.0;
        double total = m_RainVolume * std::min(t,m_RainDuration);
        return {
            {"Rain and inflow (m3/s)",rate},
            {"Rain and inflow so far (m3)",total},
            {"Water on the surface (m3)",vol},
            {"Infiltrated or flowed out (m3)",std::max(0.0,total - vol)}
        };
    }

    inline std::vector<std::pair<std::string,std::string>> Statistics() override
    {
        double vol = 0.0;
        double hmax = 0.0;
        size_t wet = 0;
        if(m_H != nullptr)
        {
            FOR_ROW_COL_MV(m_H)
            {
                float h = m_H->data[r][c];
                if(h > 0.0f)
                {
                    vol += h * m_CellArea;
                    hmax = std::max(hmax,(double)h);
                    if(h > 0.1f)
                    {
                        wet++;
                    }
                }
            }
        }
        auto fmt = [](double v, int prec)
        {
            std::ostringstream o;
            o.setf(std::ios::fixed);
            o.precision(prec);
            o << v;
            return o.str();
        };
        return {
            {"Time",fmt(Time()/3600.0,3) + " h of " + fmt(EndTime()/3600.0,2) + " h"},
            {"Rain and inflow",Time() < m_RainDuration? "on" : "off"},
            {"Water volume",fmt(vol,0) + " m3"},
            {"Flooded area (> 0.1 m)",fmt(wet * m_CellArea/1e6,4) + " km2"},
            {"Maximum water height",fmt(hmax,2) + " m"}
        };
    }

    inline void Finish(ToolContext & ctx) override
    {
        if(m_Finished || m_H == nullptr)
        {
            return;
        }
        m_Finished = true;
        Sync();
        ctx.Log("Simulation: " + std::to_string(m_State != nullptr? m_State->step : 0) + " steps in " + std::to_string(m_StepSeconds) + " s");
#if FF_HAS_FULLFLOOD_GPU
        if(m_Gpu)
        {
            m_Gpu->DownloadStructures(*m_State);
            ctx.Log("GPU solver: " + std::to_string(m_Gpu->Seconds()).substr(0,6) + " s for the steps");
        }
#endif
        std::string t = " (t = " + std::to_string(Time()/3600.0).substr(0,5) + " h)";
        GeoMapf * hmax_out = m_HMax->GetCopy();
        GeoMapf * h_out = m_H->GetCopy();
        if(!m_NoRefine && m_RefineDEM != nullptr &&
           (m_RefineDEM->nrRows() > m_HMax->nrRows() || m_RefineDEM->nrCols() > m_HMax->nrCols()))
        {
            ctx.Log("Refining final flood maps to full resolution (" + std::to_string(m_RefineDEM->nrCols()) + " x " + std::to_string(m_RefineDEM->nrRows()) + ")");
            GeoMapf * hmax_ref = CascadeRefine(hmax_out, m_RefineDEM.get(), m_RefineQuality, false, 0.0f, false, 0.0f, 0.0f, nullptr);
            if(hmax_ref != nullptr)
            {
                delete hmax_out;
                hmax_out = hmax_ref;
            }
            GeoMapf * h_ref = CascadeRefine(h_out, m_RefineDEM.get(), m_RefineQuality, false, 0.0f, false, 0.0f, 0.0f, nullptr);
            if(h_ref != nullptr)
            {
                delete h_out;
                h_out = h_ref;
            }
        }
        //the maps as geotiffs with readable names, in the output folder (a new folder in the runs folder by default)
        std::string dir = m_OutputFolder;
        if(dir.empty())
        {
            dir = CLINewRunDir("fullflood");
        }
        std::error_code ec;
        std::filesystem::create_directories(dir,ec);
        ctx.output_category = "Results/FullFlood/" + std::filesystem::path(dir).filename().string();
        struct OutMap { GeoMapf * map; const char * title; const char * file; const char * what; const char * param; };
        OutMap outs[] = {
            {hmax_out,"Maximum water height (m)","maximum_water_height.tif","the highest the water got","hmax_file"},
            {m_VMax->GetCopy(),"Peak velocity (m/s)","peak_velocity.tif","the fastest the water flowed","vmax_file"},
            {m_AT->GetCopy(),"Flood arrival time (h)","flood_arrival_time.tif","when the water got there, 0: never","arrival_file"},
            {h_out,"Water height at the end (m)","water_height_end.tif","the water at the end of the simulation","h_file"},
            {m_Q->GetCopy(),"Discharge at the end (m3/s)","discharge_end.tif","the flow at the end of the simulation","q_file"},
            {m_VXPeak->GetCopy(),"Peak velocity x (m/s)","peak_velocity_x.tif","the velocity towards the east when the flow was fastest","vxmax_file"},
            {m_VYPeak->GetCopy(),"Peak velocity y (m/s)","peak_velocity_y.tif","the velocity towards the north when the flow was fastest","vymax_file"}};
        for(const OutMap & o : outs)
        {
            //(the file of choice, "none": only on the map; a name without a folder goes in the output folder)
            std::string fname = m_OutFiles[o.param];
            if(fname.empty()) fname = o.file;
            bool write = fname != "none";
            std::filesystem::path fp(fname);
            std::string path = fp.is_absolute()? fp.string() : (std::filesystem::path(dir) / fp).string();
            bool written = write && writeRaster(*o.map,path) >= 0;
            std::shared_ptr<DataItem> item = ctx.Output<GeoMapf>(o.map,o.title,std::string("FullFlood: ") + o.title + " (" + o.what + ")" + t + (written? ", file " + path : std::string()),"FullFlood");
            if(item && written)
            {
                item->SetSource(path);
                item->SetMeta("run_dir",dir);
            }
        }
        ctx.Log("The maps are in " + dir);
    }
};

inline void RegisterFullFloodSimulation()
{
    ToolInfo t;
    t.id = "SimulateFullFlood";
    t.name = "FullFlood dynamic flood simulation";
    t.category = "Hazard models/Flood";
    t.description = "Simulates the flow of water over the terrain in time (shallow water equations on an adaptive grid), from rainfall and a point inflow. The water height and velocity can be watched while it runs; the maximum water height, maximum velocity and arrival time are added as data at the end.";
    t.keywords = {"flood","dynamic","fullflood","shallow water","simulation","rain","inflow","river","live"};
    t.origin = "Simulation";

    ToolParam area = ParamRegion("area","The area to simulate: the elevation, land use and soils are downloaded for it (automatic data)");
    area.group = "Area";
    area.optional = true;
    t.params.push_back(area);
    ToolParam datap = ParamChoice("data","Automatic: download the inputs for the area (inputs given below replace downloaded ones). Custom: only the inputs given below",{"automatic","custom"},"automatic");
    datap.group = "Area";
    t.params.push_back(datap);
    ToolParam procp = ParamChoice("processes","Flood processes to simulate",{"flashflood","fluvialflood","flashflood+fluvialflood","coastal","flashflood+coastal","flashflood+fluvialflood+coastal","dambreak"},"flashflood");
    procp.group = "Area";
    t.params.push_back(procp);
    ToolParam detp = ParamChoice("detail","Level of detail for automatic setup: low, medium, high, veryhigh, or a resolution (10m)",{"low","medium","high","veryhigh"},"medium");
    detp.label = "Level of detail";
    detp.group = "Area";
    t.params.push_back(detp);
    ToolParam rpp = ParamNumber("return_period","Return period of the flood event",100.0,2.0,1000.0,"years");
    rpp.label = "Return period";
    rpp.group = "Area";
    t.params.push_back(rpp);
    ToolParam climp = ParamChoice("climate_scenario","Climate change scenario (CMIP6)",{"none","ssp124","ssp245","ssp460","ssp585"},"none");
    climp.label = "Climate scenario";
    climp.group = "Area";
    t.params.push_back(climp);
    ToolParam climyp = ParamChoice("climate_year","The period of the climate scenario",{"2030","2050","2080","2100"},"2050");
    climyp.label = "Climate period";
    climyp.group = "Area";
    t.params.push_back(climyp);
    ToolParam climqp = ParamChoice("climate_quantile","The climate models: 15 (a mild change), 50 (the median) or 85 (a strong change)",{"15","50","85"},"50");
    climqp.label = "Climate uncertainty";
    climqp.group = "Area";
    t.params.push_back(climqp);
    ToolParam resp = ParamChoice("resolution","Cell size of the elevation (automatic: from the level of detail). The model runs on a coarser grid with the final maps refined to it, unless the automatic refinement is switched off",{"automatic","5m","10m","20m","30m","50m","100m"},"automatic");
    resp.group = "Area";
    resp.advanced = true;
    t.params.push_back(resp);
    ToolParam dem = ParamData("dem","Elevation model (m)","Map",true);
    dem.label = "Elevation";
    dem.group = "Terrain";
    ToolParam man = ParamData("manning","Manning's roughness map (empty: the value below)","Map",true);
    man.group = "Terrain";
    ToolParam manv = ParamNumber("manning_value","Manning's roughness when no map is given",0.05,0.001,1.0,"s/m^(1/3)");
    manv.group = "Terrain";
    ToolParam ksat = ParamData("ksat","Infiltration capacity map (mm/h, empty: the value below)","Map",true);
    ksat.group = "Terrain";
    ksat.advanced = true;
    ToolParam ksatv = ParamNumber("ksat_value","Infiltration capacity when no map is given",0.0,0.0,1e5,"mm/h");
    ksatv.group = "Terrain";
    ksatv.advanced = true;

    ToolParam rain = ParamData("rain","Rainfall intensity map (mm/h, empty: the value below)","Map",true);
    rain.group = "Water";
    ToolParam rainv = ParamNumber("rain_intensity","Rainfall intensity when no map is given",50.0,0.0,1e4,"mm/h");
    rainv.group = "Water";
    ToolParam raind = ParamNumber("rain_duration","Duration of the rainfall (0: automatic, the duration of the design rainfall of the automatic data, else 1 hour); discharge boundary conditions continue for the whole simulation",0.0,0.0,1e4,"h");
    raind.label = "Rainfall duration (0 = automatic)";
    raind.group = "Water";
    ToolParam qin = ParamNumber("inflow_discharge","Discharge of a point inflow (river or breach, 0: none)",0.0,0.0,1e7,"m3/s");
    qin.group = "Water";
    ToolParam qx = ParamNumber("inflow_x","X coordinate of the inflow point (coordinates of the elevation model)",0.0);
    qx.group = "Water";
    qx.optional = true;
    ToolParam qy = ParamNumber("inflow_y","Y coordinate of the inflow point",0.0);
    qy.group = "Water";
    qy.optional = true;
    ToolParam h0 = ParamNumber("initial_depth","Water depth at the start everywhere",0.0,0.0,100.0,"m");
    h0.group = "Water";
    h0.advanced = true;

    ToolParam st = ParamNumber("simulation_time","Time to simulate (0: automatic, the rainfall and one hour after it, at least 2 hours)",0.0,0.0,1e4,"h");
    st.label = "Simulation time (0 = automatic)";
    st.group = "Simulation";
    ToolParam dt = ParamNumber("timestep","Outer timestep, the maps are updated after each (the model takes smaller steps inside)",60.0,0.1,3600.0,"s");
    dt.group = "Simulation";
    ToolParam thr = ParamNumber("flood_threshold","Water height above which a cell counts as flooded, for the arrival time",0.1,0.0,100.0,"m");
    thr.group = "Simulation";
    thr.advanced = true;
    ToolParam adapt = ParamBool("adaptive_grid","Use the adaptive grid (SDT)",false);
    adapt.group = "Simulation";
    adapt.advanced = true;
    ToolParam cache = ParamBool("caching","Cache the flow in calm areas (faster)",true);
    cache.group = "Simulation";
    cache.advanced = true;
    ToolParam kin = ParamNumber("kinematic_runoff","Kinematic wave runoff threshold fraction of cell size (0: off)",0.005,0.0,1.0);
    kin.group = "Simulation";
    kin.advanced = true;
    ToolParam csens = ParamNumber("cache_sensitivity","Super-cell cache sensitivity (1: default, 2: twice as aggressive)",1.0,0.1,10.0);
    csens.group = "Simulation";
    csens.advanced = true;
    ToolParam cour = ParamNumber("courant","Courant number of the timestep",0.1,0.01,1.0);
    cour.group = "Simulation";
    cour.advanced = true;
    ToolParam courf = ParamNumber("courant_forced","Courant number of the forced timestep",0.25,0.01,1.0);
    courf.group = "Simulation";
    courf.advanced = true;
    ToolParam refine = ParamNumber("refinement","Refinement scale of the adaptive grid (smaller refines more)",1.0,0.01,100.0);
    refine.group = "Simulation";
    refine.advanced = true;
    std::vector<ToolParam> outfiles;
    for(const auto & of : std::vector<std::array<const char *,3>>{{"hmax_file","Maximum water height (m)","maximum_water_height.tif"},
            {"vmax_file","Peak velocity (m/s)","peak_velocity.tif"},{"arrival_file","Flood arrival time (h)","flood_arrival_time.tif"},
            {"h_file","Water height at the end (m)","water_height_end.tif"},{"q_file","Discharge at the end (m3/s)","discharge_end.tif"}})
    {
        ToolParam fp = ParamText(of[0],std::string(of[1]) + ": the file at the end of the simulation (switch off to not write it)",of[2]);
        fp.label = of[1];
        fp.toggle = true;
        fp.optional = true;
        fp.group = "Outputs";
        outfiles.push_back(fp);
    }
    ToolParam outf = Param("output_folder","Folder for the result maps (empty: a new folder for every run in the runs folder, " + CLIRunRoot() + ")","");
    outf.type = ParamType::Folder;
    outf.optional = true;
    outf.group = "Outputs";
    ToolParam norefine = ParamBool("no_refine","No automatic refinement: the model runs on every cell of the elevation (slower on large areas), instead of on a coarser model grid with the final maps refined to the elevation",false);
    norefine.label = "No automatic refinement";
    norefine.group = "Simulation";
    norefine.advanced = true;
    ToolParam gpu = ParamBool("gpu","Run the simulation on the GPU (OpenGL 4.3 compute shaders): every wet cell at full resolution, much faster on large areas",false);
    gpu.group = "Simulation";
    ToolParam gpux = ParamBool("gpu_exact","On the GPU, compute the terms that the CPU computes in double precision also in double precision (slower on most GPUs)",false);
    gpux.group = "Simulation";
    gpux.advanced = true;
    ToolParam gpul = ParamBool("gpu_local_timestep","On the GPU, every cell steps with its own timestep (with the adaptive grid option, saves work on large areas where a few cells limit the timestep)",false);
    gpul.group = "Simulation";
    gpul.advanced = true;
    ToolParam gpus = ParamInteger("gpu_subgrid","On the GPU, the subgrid solver: cells of N x N cells of the elevation model that keep the storage and the connections of the pixels (depths and velocities are given at the full resolution). This is the base size, for areas where little happens; with gpu_adaptive tiles get finer along streams, in towns and at walls. 0: automatic (about 60 m cells), 2 to 128 (64 and 128 only for very large areas: flow paths there are coarse); 1: off (every cell, the same terms as the CPU)",0,0,128);
    gpus.group = "Simulation";
    gpus.advanced = true;
    ToolParam gpua = ParamBool("gpu_adaptive","On the GPU with the subgrid solver, finer tiles along streams (by their upstream area), in rough terrain (towns, walls, barriers) and at sources and channels, down to about 5 m cells",true);
    gpua.group = "Simulation";
    gpua.advanced = true;
    ToolParam gpuload = ParamNumber("gpu_load","On the GPU, the part of the time the simulation keeps the GPU busy: the rest stays free for the map and the interface, which then stay smooth also for very large areas (100: all of it, fastest)",90.0,10.0,100.0,"%");
    gpuload.group = "Simulation";
    gpuload.advanced = true;
    ToolParam bar = ParamFile("barriers","Barriers and walls: lines or polygons (a vector file) raised into the elevation model, with an attribute height (m above the terrain); without it barrier_height","gpkg;shp;geojson;json");
    bar.optional = true;
    bar.group = "Water";
    ToolParam barh = ParamNumber("barrier_height","Height of barriers without a height attribute (m above the terrain)",10.0,0.0,1000.0,"m");
    barh.group = "Water";
    barh.advanced = true;

    ToolParam bcond = ParamFile("bcond","Points with boundary condition data (discharge in m3/s)","gpkg;shp;geojson;json",false);
    bcond.optional = true;
    bcond.group = "Water";

    t.params = {area,datap,procp,detp,rpp,climp,climyp,climqp,resp,dem,man,manv,ksat,ksatv,rain,rainv,raind,bcond,qin,qx,qy,h0,st,dt,thr,adapt,cache,kin,csens,cour,courf,refine,norefine,outf,gpu,gpux,gpul,gpus,gpua,gpuload,bar,barh};
    //the detailed setup of the automatic inputs (as the FastFlood automatic hazard)
    for(const ToolParam & sp : FloodSetupParams(true))
    {
        t.params.push_back(sp);
    }
    for(const ToolParam & fp : outfiles)
    {
        t.params.push_back(fp);
    }
    t.outputs = {ToolOutput("Maximum water height (m)","Map","Maximum water height (m)"),ToolOutput("Peak velocity (m/s)","Map","Peak velocity (m/s)"),
                 ToolOutput("Flood arrival time (h)","Map","Flood arrival time (h)"),ToolOutput("Water height at the end (m)","Map","Water height at the end (m)"),
                 ToolOutput("Discharge at the end (m3/s)","Map","Discharge at the end (m3/s)"),
                 ToolOutput("Peak velocity x (m/s)","Map","Velocity towards the east when the flow was fastest (m/s)"),ToolOutput("Peak velocity y (m/s)","Map","Velocity towards the north when the flow was fastest (m/s)")};

    RegisterSimulationType(t,[](){ return std::unique_ptr<Simulation>(new FullFloodSimulation()); });
}

#endif // FULLFLOODSIMULATION_H
