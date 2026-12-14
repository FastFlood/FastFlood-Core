#ifndef FLOODSETUP_H
#define FLOODSETUP_H

/*
 * The detailed setup of a flood model (FastFlood automatic hazard and the live simulation): by default the automatic
 * setup of FastFlood (-autohazard), and per part a choice to replace it:
 *  - elevation: automatic (area and detail) or a file (-dem)
 *  - land use: download (-d_lu), one Manning value or a Manning map (-man), or nothing (the default value, -nolu)
 *  - infiltration: download (-d_inf), one value (-inf), or nothing (-noinf)
 *  - rainfall: automatic, a design event (-designstorm), a value or a map with a duration and shape (-rain -dur -shape),
 *    a time series (csv: time in hours, mm/h) or a time series of maps (csv: time in hours, map files)
 *  - boundary conditions: automatic, points with discharge and drainage area (-bcond, the area estimated from the global
 *    rivers when 0), the rivers for a return period (-autoriver), or dam breaks (the peak discharge from the height of a
 *    dam, as -bcond)
 *  - coastal: automatic, a design event (-d_ocean) or a single sea level (-ocean)
 *  - climate change: scenario, epoch, quantile and duration (-climate)
 *  - multipliers (-mult_man, -mult_rain, -mult_chan, -mult_inf) and other switches (-noarf, -d_culverts, -precalib)
 * The parameters are in the groups "Setup/..." (a section of the form, closed by default); FloodSetupArgs makes the
 * command line options from them.
 */

#include <string>
#include <vector>
#include <cmath>
#include <functional>
#include <filesystem>
#include "../../common/registry/toolregistry.h"
#include "../../common/registry/clitools.h"
#include "../../io/iogdalshape.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../util/session.h"
#include "datasource.h"

inline std::vector<ToolParam> FloodSetupParams(bool live)
{
    std::vector<ToolParam> ps;
    auto add = [&ps](ToolParam p, const std::string & group, const std::string & show_if = "")
    {
        p.group = "Setup/" + group;
        p.advanced = true;
        p.optional = true;
        p.show_if = show_if;
        ps.push_back(p);
    };
    auto num = [](const std::string & n, const std::string & label, const std::string & d, double def, double mn, double mx, const std::string & unit)
    {
        ToolParam p = ParamNumber(n,d,def,mn,mx,unit);
        p.label = label;
        return p;
    };
    auto choice = [](const std::string & n, const std::string & label, const std::string & d, const std::vector<std::string> & ch, const std::string & def)
    {
        ToolParam p = ParamChoice(n,d,ch,def);
        p.label = label;
        return p;
    };
    auto file = [](const std::string & n, const std::string & label, const std::string & d, const std::string & filter)
    {
        ToolParam p = ParamFile(n,d,filter,false);
        p.label = label;
        return p;
    };
    add(choice("dem_mode","Elevation","Automatic: the FastFlood elevation for the area and the level of detail; file: an elevation model (geotiff), which also sets the area and resolution",{"automatic","file"},"automatic"),"Elevation");
    add(file("dem_file","Elevation file","The elevation model (geotiff)","tif;tiff"),"Elevation","dem_mode=file");
    ToolParam bath = ParamBool("bathymetry","River bathymetry: the bed of permanent water wider than a few cells is estimated (distance to the bank, river width, SWOT reach data) and cut into the elevation; narrower streams keep the 1D channels",true);
    bath.label = "River bathymetry estimate";
    add(bath,"Elevation");
    add(num("mult_bath","Bathymetry depth","Multiplier of the estimated river depth",1.0,0.0,10.0,""),"Elevation");

    add(choice("lu_mode","Land use","Download the land use (roughness from it, -d_lu), one Manning value or a Manning map (-man), or nothing (the default roughness)",{"download","single value","map","none"},"download"),"Land use");
    //(in the live model these names are also options of the simulation itself: there they get the prefix auto_)
    const std::string dup = live? "auto_" : "";
    add(num(dup + "manning_value","Manning value","The Manning roughness of the whole area",0.05,0.001,1.0,""),"Land use","lu_mode=single value");
    add(file("manning_map","Manning map","A map of the Manning roughness (geotiff)","tif;tiff"),"Land use","lu_mode=map");

    add(choice("inf_mode","Infiltration","Download the soils (infiltration from them, -d_inf), one value (-inf), or nothing (the default infiltration)",{"download","single value","none"},"download"),"Infiltration");
    add(num(dup + "ksat_value","Infiltration value","The infiltration capacity of the whole area",10.0,0.0,10000.0,"mm/h"),"Infiltration","inf_mode=single value");

    add(choice("rain_mode","Rainfall","Automatic: the design storm of the return period with a duration for the size of the area. Design event: of a return period and duration of choice. A value or a map (mm/h) with a duration and shape. A time series (csv: time in hours, rainfall in mm/h) or a time series of maps (csv: time in hours, map files in mm/h)",
                {"automatic","design event","single value","map","csv","csv with maps"},"automatic"),"Rainfall");
    add(num("design_rp","Design return period","The return period of the design storm",100.0,2.0,1000.0,"years"),"Rainfall","rain_mode=design event");
    add(choice("design_duration","Design duration","The duration of the design storm (hours)",{"3","6","12","24","48","72","120","240"},"24"),"Rainfall","rain_mode=design event");
    add(num("rain_value","Rainfall intensity","The rainfall intensity",50.0,0.0,1000.0,"mm/h"),"Rainfall","rain_mode=single value");
    add(file("rain_map","Rainfall map","A map of the rainfall intensity (geotiff, mm/h)","tif;tiff"),"Rainfall","rain_mode=map");
    add(file("rain_csv","Rainfall time series","A csv file: the first column the time (hours), the second the rainfall (mm/h) or the map files of the rainfall (mm/h)","csv;txt"),"Rainfall","rain_mode=csv|csv with maps");
    add(num(dup + "rain_duration","Duration","The duration of the rainfall",3.0,0.01,1000.0,"h"),"Rainfall","rain_mode=single value|map");
    add(num("rain_shape","Shape","The shape of the event in time: 0 flat, 1 triangular, 2 quadratic, ...",0.0,0.0,10.0,""),"Rainfall","rain_mode=single value|map");

    add(choice("bc_mode","Boundary conditions","Automatic (the rivers for the processes), points with a discharge and drainage area, the rivers for a return period of choice, or dam breaks (the peak discharge from the height of the dam)",
               {"automatic","points","river return period","dam break"},"automatic"),"Boundary conditions");
    if(!live)
    {
        ToolParam bc = ParamText("bcond","Points with boundary condition data: discharge (m3/s) and drainage area (km2; 0: estimated from the global rivers)","");
        bc.label = "Inflow points";
        add(bc,"Boundary conditions","bc_mode=points");
    }
    add(num("river_rp","River return period","The return period of the river discharges",100.0,2.0,1000.0,"years"),"Boundary conditions","bc_mode=river return period");
    ToolParam dams = ParamText("dams","Points of dams with their height (m): the peak discharge of a breach is estimated from it (Kirkpatrick: Q = 1.268 (h + 0.3)^2.5)","");
    dams.label = "Dams";
    add(dams,"Boundary conditions","bc_mode=dam break");

    add(choice("coast_mode","Coastal","Automatic (with the coastal process), a design event of a return period, or a single sea level: the height of the sea at the coast, surge and tide included",{"automatic","design event","single value"},"automatic"),"Coastal");
    add(num("coast_rp","Coastal return period","The return period of the storm surge",100.0,2.0,1000.0,"years"),"Coastal","coast_mode=design event");
    add(num("coast_level","Sea level","The height of the sea at the coast (m, in the heights of the elevation model): mean sea level plus storm surge and tide",1.0,-20.0,30.0,"m"),"Coastal","coast_mode=single value");

    if(!live)
    {
        add(choice("cc_scenario","Climate scenario","The climate change scenario (none: the current climate)",{"none","ssp124","ssp245","ssp460","ssp585"},"none"),"Climate change");
        add(num("cc_epoch","Year","The year of the future climate (2020 to 2100)",2050.0,2020.0,2100.0,""),"Climate change","cc_scenario!=none");
        add(choice("cc_quantile","Strength of the change","The percentile of the climate models: 15 a mild change, 50 the median, 85 a strong change",{"15","50","85"},"50"),"Climate change","cc_scenario!=none");
        add(choice("cc_duration","Event duration (days)","The duration of the event for the climate change factors, in days",{"1","3","7"},"1"),"Climate change","cc_scenario!=none");
    }

    add(num("mult_man","Roughness","Multiplier of the Manning roughness",1.0,0.0,100.0,""),"Multipliers");
    add(num("mult_rain","Rainfall","Multiplier of the rainfall",1.0,0.0,100.0,""),"Multipliers");
    add(num("mult_chan","Channels","Multiplier of the channel dimensions",1.0,0.0,100.0,""),"Multipliers");
    add(num("mult_inf","Infiltration","Multiplier of the infiltration",1.0,0.0,100.0,""),"Multipliers");

    ToolParam noarf = ParamBool("noarf","No area reduction of the rainfall (simultaneous local events everywhere)",false);
    noarf.label = "No area reduction (simultaneous local events)";
    add(noarf,"Other");
    ToolParam cul = ParamBool("d_culverts","Culverts and stormwater drainage from the global data (explicit culverts)",true);
    cul.label = "Culverts";
    add(cul,"Other");
    ToolParam swd = ParamBool("d_swd","Storm drains along the roads (OpenStreetMap), with a capacity from the 5 year design rainfall and the protection level; for coarse cells or large areas the storm drains are a capacity of urban land use instead",true);
    swd.label = "Storm drains";
    add(swd,"Other");
    ToolParam pre = ParamBool("precalib","The global pre-calibration of FastFlood",true);
    pre.label = "Global pre-calibration";
    add(pre,"Other");
    return ps;
}

// the drainage area (km2) at a place from the global rivers (the nearest river within about a km), NaN when unknown
inline double FloodUpstreamArea(double lon, double lat)
{
    float data[9] = {0,0,0,0,0,0,0,0,0};
    float d = 0.01f;
    GeoMapf ref(data,3,3,(float)(lat + 1.5 * d),(float)(lon - 1.5 * d),d,-d,GeoProjection::GetFromEPSG(4326).GetWKT());
    std::string token = GetCommandLineSettings().token;
    if(token.empty()) token = CLIDataTokenFromKey(GetCommandLineSettings().key.empty()? GetSessionManager().Key() : GetCommandLineSettings().key);
    if(token.empty()) token = GetSessionManager().Current().token;
    ShapeFile * sf = nullptr;
    try
    {
        sf = FFFetchPMTiles(&ref,"https://pmtiles.fastflood.workers.dev/rivers_v3.pmtiles/{z}/{x}/{y}.mvt",{12},token,1.25,1.0);
    }catch(...)
    {
        sf = nullptr;
    }
    if(sf == nullptr) return std::nan("");
    double x = lon, y = lat;
    GeoProjection p = sf->GetProjection();
    bool degrees = true;
    if(p.IsValid() && p.IsProjected())
    {
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),p);
        if(tr)
        {
            LSMVector2 v = tr->Transform(LSMVector2((float)(lon),(float)(lat)));
            x = v.x;
            y = v.y;
        }
        degrees = false;
    }
    double best = degrees? 0.01 : 1000.0, area = std::nan("");
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * l = sf->GetLayer(li);
        int ia = l == nullptr? -1 : l->GetAttributeIndex("UPLAND_SKM");
        if(ia < 0) continue;
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            Feature * f = l->GetFeature(fi);
            if(f == nullptr) continue;
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * s = f->GetShape(si);
                if(s == nullptr) continue;
                LSMVector2 c = s->GetClosestVertex(LSMVector2((float)(x),(float)(y)));
                double dd = std::hypot(c.x - x,c.y - y);
                if(dd < best)
                {
                    char * end = nullptr;
                    std::string v = l->GetAttributeValue(ia,fi);
                    double a = std::strtod(v.c_str(),&end);
                    if(end != v.c_str() && a > 0.0)
                    {
                        best = dd;
                        area = a;
                    }
                }
            }
        }
    }
    sf->Destroy();
    delete sf;
    return area;
}

// inflow points (a file of points) to a boundary condition file: discharge, the drainage area (estimated when 0) and the
// blocking; with dams, the discharge is the peak of a breach of a dam of the height
inline bool FloodWriteBoundaryPoints(const std::string & in, const std::string & out, bool dams, std::string & err, const std::function<void(const std::string &)> & log)
{
    ShapeFile * sf = LoadVector(in);
    if(sf == nullptr || sf->GetLayerCount() == 0)
    {
        err = "Could not read the points " + in;
        delete sf;
        return false;
    }
    ShapeFile * o = new ShapeFile();
    o->SetProjection(GeoProjection::GetFromEPSG(4326));
    ShapeLayer * ol = new ShapeLayer();
    o->AddLayer(ol);
    ol->AddAttribute("discharge",ATTRIBUTE_TYPE_FLOAT64);
    ol->AddAttribute("area",ATTRIBUTE_TYPE_FLOAT64);
    ol->AddAttribute("block_region",ATTRIBUTE_TYPE_FLOAT64);
    std::shared_ptr<GeoCoordTransformer> tr;
    GeoProjection p = sf->GetProjection();
    if(p.IsValid() && p.IsProjected()) tr = GeoCoordTransformer::GetCoordTransformerSP(p,GeoProjection::GetFromEPSG(4326));
    ShapeLayer * l = sf->GetLayer(0);
    auto attr = [&](int fi, std::initializer_list<const char *> names, double def)
    {
        for(const char * n : names)
        {
            int i = l->GetAttributeIndex(n);
            if(i < 0) continue;
            char * end = nullptr;
            std::string v = l->GetAttributeValue(i,fi);
            double d = std::strtod(v.c_str(),&end);
            if(end != v.c_str() && std::isfinite(d)) return d;
        }
        return def;
    };
    int n = 0;
    for(int fi = 0; fi < l->GetFeatureCount(); fi++)
    {
        Feature * f = l->GetFeature(fi);
        if(f == nullptr || f->GetShapeCount() == 0 || f->GetShape(0) == nullptr) continue;
        LSMVector2 c = f->GetShape(0)->GetCentroid();
        if(tr) c = tr->Transform(c);
        double q, area = attr(fi,{"area","da","drainage","drainage_area"},0.0);
        if(dams)
        {
            double h = attr(fi,{"height","h","dam_height"},10.0);
            q = 1.268 * std::pow(std::max(0.0,h) + 0.3,2.5);
            log("Dam " + std::to_string(fi + 1) + ": height " + CLIFormatNumber(h) + " m, breach discharge " + CLIFormatNumber(q) + " m3/s");
        }else
        {
            q = attr(fi,{"discharge","q","q_m3s","inflow","flow"},10.0);
        }
        if(!(area > 0.0))
        {
            area = FloodUpstreamArea(c.x,c.y);
            if(std::isfinite(area))
            {
                log("Point " + std::to_string(fi + 1) + ": drainage area " + CLIFormatNumber(area) + " km2 (from the global rivers)");
            }else
            {
                area = 1.0;
                log("Warning: point " + std::to_string(fi + 1) + " is not near a global river, its drainage area is set to 1 km2");
            }
        }
        Feature * nf = new Feature();
        nf->AddShape(new LSMPoint(c.x,c.y));
        int id = ol->AddFeature(nf);
        ol->SetFeatureAttribute(id,"discharge",q);
        ol->SetFeatureAttribute(id,"area",area);
        ol->SetFeatureAttribute(id,"block_region",attr(fi,{"block_region","block","autoblock"},1.0));
        n++;
    }
    sf->Destroy();
    delete sf;
    if(n == 0)
    {
        err = "There are no points in " + in;
        o->Destroy();
        delete o;
        return false;
    }
    SaveVector(o,out);
    o->Destroy();
    delete o;
    return true;
}

// the command line options of the setup (rp: the return period of the hazard, dir: a folder for files that are made)
// (live: the options of FloodSetupParams(true), see the prefix auto_ there)
inline bool FloodSetupArgsOf(const ToolArgs & a, const std::string & rp, const std::string & dir, std::vector<std::string> & args, std::string & err,
                             const std::function<void(const std::string &)> & log, bool live)
{
    const std::string pre = live? "auto_" : "";
    const std::string n_man = pre + "manning_value", n_ksat = pre + "ksat_value", n_dur = pre + "rain_duration";
    auto text = [&a](const char * n, const char * def){ std::string v = a.GetText(n,def); return v.empty()? std::string(def) : v; };
    auto number = [&a](const char * n, double def){ return CLIFormatNumber(a.GetNumber(n,def)); };
    auto need = [&](const char * n, const char * what) -> std::string
    {
        std::string v = a.GetText(n,"");
        if(v.empty() && err.empty()) err = std::string("No ") + what + " (" + n + ")";
        return v;
    };
    std::string m = text("dem_mode","automatic");
    if(m == "file") { std::string f = need("dem_file","elevation file"); args.insert(args.end(),{"-dem",f}); }
    if(!a.GetBool("bathymetry",true)) args.push_back("-nobathest");
    else if(std::fabs(a.GetNumber("mult_bath",1.0) - 1.0) > 1e-9) args.insert(args.end(),{"-mult_bath",number("mult_bath",1.0)});
    m = text("lu_mode","download");
    if(m == "single value") args.insert(args.end(),{"-man",number(n_man.c_str(),0.05)});
    else if(m == "map") args.insert(args.end(),{"-man",need("manning_map","Manning map")});
    else if(m == "none") args.push_back("-nolu");
    m = text("inf_mode","download");
    if(m == "single value") args.insert(args.end(),{"-inf",number(n_ksat.c_str(),10.0)});
    else if(m == "none") args.push_back("-noinf");
    m = text("rain_mode","automatic");
    if(m == "design event") args.insert(args.end(),{"-designstorm",number("design_rp",100.0),text("design_duration","24")});
    else if(m == "single value") args.insert(args.end(),{"-rain",number("rain_value",50.0),"-dur",number(n_dur.c_str(),3.0),"-shape",number("rain_shape",0.0)});
    else if(m == "map") args.insert(args.end(),{"-rain",need("rain_map","rainfall map"),"-dur",number(n_dur.c_str(),3.0),"-shape",number("rain_shape",0.0)});
    else if(m == "csv" || m == "csv with maps") args.insert(args.end(),{"-rain",need("rain_csv","rainfall time series")});
    m = text("bc_mode","automatic");
    if(m == "points" || m == "dam break")
    {
        bool dams = m == "dam break";
        std::string in = need(dams? "dams" : "bcond",dams? "dams" : "inflow points");
        if(!err.empty()) return false;
        std::string out = (std::filesystem::path(dir) / (dams? "dambreak_inflow.geojson" : "inflow_points.geojson")).string();
        if(!FloodWriteBoundaryPoints(in,out,dams,err,log)) return false;
        args.insert(args.end(),{"-bcond",out,"-noautoriver"});
    }else if(m == "river return period")
    {
        args.insert(args.end(),{"-autoriver",number("river_rp",100.0)});
    }
    if(text("coast_mode","automatic") == "design event") args.insert(args.end(),{"-d_ocean",number("coast_rp",100.0)});
    if(text("coast_mode","automatic") == "single value") args.insert(args.end(),{"-ocean",number("coast_level",1.0)});
    std::string sc = text("cc_scenario","none");
    if(sc != "none")
    {
        args.insert(args.end(),{"-climate",sc,number("cc_epoch",2050.0),text("cc_quantile","50"),rp.empty()? std::string("100") : rp,text("cc_duration","1")});
    }
    for(const char * mo : {"mult_man","mult_rain","mult_chan","mult_inf"})
    {
        double v = a.GetNumber(mo,1.0);
        if(std::fabs(v - 1.0) > 1e-9) args.insert(args.end(),{std::string("-") + mo,CLIFormatNumber(v)});
    }
    if(a.GetBool("noarf",false)) args.push_back("-noarf");
    if(a.GetBool("d_culverts",true)) args.push_back("-d_culverts");
    if(a.GetBool("d_swd",true)) args.push_back("-d_swd");
    else args.push_back("-nourban");
    if(a.GetBool("precalib",true)) args.push_back("-precalib");
    return err.empty();
}

// the options of the FastFlood hazard model, and of the live model (FloodSetupParams(true))
inline bool FloodSetupArgs(const ToolArgs & a, const std::string & rp, const std::string & dir, std::vector<std::string> & args, std::string & err,
                           const std::function<void(const std::string &)> & log)
{
    return FloodSetupArgsOf(a,rp,dir,args,err,log,false);
}
inline bool FloodSetupArgsLive(const ToolArgs & a, const std::string & rp, const std::string & dir, std::vector<std::string> & args, std::string & err,
                               const std::function<void(const std::string &)> & log)
{
    return FloodSetupArgsOf(a,rp,dir,args,err,log,true);
}

#endif // FLOODSETUP_H
