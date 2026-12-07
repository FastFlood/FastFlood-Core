// The registration of the tools of fhterraintools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhterraintools.h"

void FHRegisterTerrainTools()
{
    //the FastFlood elevation model (model/inputprepare/elevationbuild.h, as fastdem)
    if(GetToolRegistry().Find("FastFloodElevation") == nullptr)
    {
        ToolInfo t;
        t.id = "FastFloodElevation";
        t.name = "FastFlood elevation";
        t.category = "Data/Elevation";
        t.description = "The elevation model of FastFlood for an area: the global elevation at a resolution for the size of the area, with national lidar elevation blended in seamlessly where it exists and gaps filled. Optionally the terrain filter, river enforcement, the hydrological cut and fill (all off by default).";
        t.keywords = {"elevation","dem","dtm","lidar","national","copernicus","cop30","gem15","terrain","fastdem"};
        t.origin = "C++";
        ToolParam area = ParamRegion("area","The area (longitude and latitude), for example the current map view");
        area.group = "Area";
        t.params.push_back(area);
        ToolParam detail = ParamChoice("detail","Detail: the resolution follows the size of the area (low, medium, high, very high), or a resolution such as 10m",{"low","medium","high","veryhigh"},"medium");
        detail.group = "Area";
        t.params.push_back(detail);
        ToolParam source = ParamChoice("source","The global elevation: Copernicus 30 m (filtered), or Google GEM15 when it is available",{"cop30","gem15"},"cop30");
        source.group = "Data";
        t.params.push_back(source);
        ToolParam nat = ParamBool("national","Blend in national lidar elevation where it exists (resolutions finer than 35 m)",true);
        nat.group = "Data";
        t.params.push_back(nat);
        ToolParam gaps = ParamBool("fill_gaps","Fill gaps (missing cells) in the elevation",true);
        gaps.group = "Data";
        t.params.push_back(gaps);
        ToolParam dtm = ParamBool("dtm_filter","Terrain filter: removes vegetation and buildings with downloaded canopy and building heights",false);
        dtm.group = "Filters";
        t.params.push_back(dtm);
        ToolParam dtms = ParamNumber("dtm_sensitivity","Terrain filter: sensitivity (larger removes more)",1.0,0.0,10.0);
        dtms.group = "Filters";
        dtms.advanced = true;
        t.params.push_back(dtms);
        ToolParam dtmi = ParamInteger("dtm_iterations","Terrain filter: iterations",200,1,5000);
        dtmi.group = "Filters";
        dtmi.advanced = true;
        t.params.push_back(dtmi);
        ToolParam riv = ParamBool("river_enforcement","River enforcement: the beds of the global river network fall monotonically (bridges and obstacles removed)",false);
        riv.group = "Filters";
        t.params.push_back(riv);
        ToolParam rivi = ParamInteger("river_iterations","River enforcement: iterations",3,1,20);
        rivi.group = "Filters";
        rivi.advanced = true;
        t.params.push_back(rivi);
        ToolParam bath = ParamBool("bathymetry","River bathymetry: the bed of permanent water wider than a few cells estimated from the distance to the bank, the river width and SWOT reach data, cut into the elevation",true);
        bath.group = "Filters";
        t.params.push_back(bath);
        ToolParam bathm = ParamNumber("bath_mult","River bathymetry: multiplier of the depth",1.0,0.0,10.0);
        bathm.group = "Filters";
        bathm.advanced = true;
        t.params.push_back(bathm);
        ToolParam cut = ParamBool("hydrocut","Hydrological cut: opens channels through roads and embankments",false);
        cut.group = "Filters";
        t.params.push_back(cut);
        ToolParam cuti = ParamInteger("hydrocut_iterations","Hydrological cut: iterations",15,1,500);
        cuti.group = "Filters";
        cuti.advanced = true;
        t.params.push_back(cuti);
        ToolParam fill = ParamBool("hydrofill","Hydrological fill: depressions filled so every cell drains to the edge",false);
        fill.group = "Filters";
        t.params.push_back(fill);
        t.outputs.push_back(ToolOutput("elevation","Map","The elevation model (m)"));
        t.outputs.push_back(ToolOutput("bathymetry","Map","The depth of the river bathymetry estimate below the original elevation (m), when there is one"));
        t.run = [](ToolContext & ctx) -> bool
        {
            FFElevationOptions o;
            if(!CLIRegionFromArgs(ctx.args,"area",o.ulx,o.uly,o.brx,o.bry))
            {
                ctx.error = "No area: draw one or use the map view";
                return false;
            }
            o.detail = ctx.args.GetText("detail","medium");
            o.source = ctx.args.GetText("source","cop30");
            o.national = ctx.args.GetBool("national",true);
            o.fill_gaps = ctx.args.GetBool("fill_gaps",true);
            o.dtm = ctx.args.GetBool("dtm_filter",false);
            o.dtm_sensitivity = ctx.args.GetNumber("dtm_sensitivity",1.0);
            o.dtm_iterations = (int)(ctx.args.GetNumber("dtm_iterations",200));
            o.rivers = ctx.args.GetBool("river_enforcement",false);
            o.river_iterations = (int)(ctx.args.GetNumber("river_iterations",3));
            o.hydrocut = ctx.args.GetBool("hydrocut",false);
            o.hydrocut_iterations = (int)(ctx.args.GetNumber("hydrocut_iterations",15));
            o.hydrofill = ctx.args.GetBool("hydrofill",false);
            o.bathymetry = ctx.args.GetBool("bathymetry",true);
            o.bath_mult = ctx.args.GetNumber("bath_mult",1.0);
            o.token = FHDataToken();
            o.progress = [&ctx](double f, const std::string & what){ ctx.Progress(f,what); };
            std::string err;
            std::vector<std::string> warnings;
            std::shared_ptr<GeoMapf> dem, bathy;
            std::vector<std::string> messages;
            try
            {
                dem = FFBuildElevation(o,err,&warnings,&bathy,&messages);
            }catch(const std::exception & e)
            {
                err = e.what();
            }catch(...)
            {
                err = "The elevation could not be made (an error in the processing)";
            }
            for(const std::string & m : messages)
            {
                ctx.Log(m);
            }
            for(const std::string & w : warnings)
            {
                ctx.Log("Warning: " + w);
                FHReportIssue(1,"tool","FastFlood elevation: " + w);
            }
            if(!dem)
            {
                ctx.error = err.empty()? std::string("The elevation could not be made") : err;
                return false;
            }
            std::string what = "FastFlood elevation (" + o.source + (o.national? ", national" : "") + (o.dtm? ", terrain filter" : "") + (o.rivers? ", rivers" : "") + (o.hydrocut? ", cut" : "") + (o.hydrofill? ", filled" : "") + (bathy? ", river bathymetry" : "") + ")";
            ctx.Output(dem->GetCopy(),"elevation",what,"FastFloodElevation");
            if(bathy)
            {
                ctx.Output(bathy->GetCopy(),"bathymetry","Estimated river depth below the original elevation (m)","FastFloodElevation");
            }
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("DTMFilter") == nullptr)
    {
        ToolInfo t;
        t.id = "DTMFilter";
        t.name = "Terrain model filter";
        t.category = "Terrain/Filters";
        t.description = "Removes vegetation and buildings from an elevation model, so a surface model becomes a terrain model. Canopy and building heights are downloaded for the area of the map and fused with the elevation. Runs tiled for large areas.";
        t.keywords = {"dtm","dem","dsm","filter","terrain","vegetation","buildings","bare earth"};
        t.origin = "C++";
        t.params.push_back(ParamData("dem","The elevation model (a surface model with vegetation and buildings)","Map"));
        ToolParam s = ParamNumber("sensitivity","Sensitivity multiplier: larger removes more",1.0,0.0,10.0);
        t.params.push_back(s);
        ToolParam it = ParamInteger("iterations","Iterations of the filter",200,1,5000);
        it.advanced = true;
        t.params.push_back(it);
        t.outputs.push_back(ToolOutput("dtm","Map","The terrain model"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            if(dem == nullptr)
            {
                ctx.error = "No elevation model";
                return false;
            }
            double sens = ctx.args.GetNumber("sensitivity",1.0);
            int iters = (int)(ctx.args.GetNumber("iterations",200));
            std::string token = FHDataToken();
            ctx.Progress(0.05,"Downloading building heights");
            std::vector<GeoMapf *> bh = GetAndWarpRTMap(dem,"lu_bh",{10,9},token,"bicubic",false,1e-30,"",false);
            ctx.Progress(0.25,"Downloading canopy heights");
            std::vector<GeoMapf *> ch = GetAndWarpRTMap(dem,"lu_ch",{10},token,"bicubic",false,1e-30,"",false);
            auto free_all = [&]()
            {
                for(GeoMapf * m : bh) delete m;
                for(GeoMapf * m : ch) delete m;
            };
            if(bh.size() != 1 || ch.size() != 1)
            {
                free_all();
                ctx.error = "Could not download the canopy and building heights for the area (sign in, or set the key)";
                return false;
            }
            ctx.Progress(0.5,"Filtering");
            GeoMapf * res = dem->GetCopy();
            do_algo_dtmfilter(dem->data[0],res->data[0],ch[0]->data[0],bh[0]->data[0],res->nrCols(),res->nrRows(),res->cellSizeX(),(float)(sens),iters);
            free_all();
            ctx.Output(res,"dtm","Terrain model filtered from " + ctx.args.GetText("dem","the elevation model"),"DTMFilter");
            ctx.Progress(1.0,"Done");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("HydroCut") == nullptr)
    {
        ToolInfo t;
        t.id = "HydroCut";
        t.name = "Hydrological cut";
        t.category = "Terrain/Filters";
        t.description = "Cuts channels through roads, bridges and other barriers in an elevation model so water can flow along the streams. Runs tiled for large areas.";
        t.keywords = {"dem","hydrological","conditioning","burn","bridges","culverts","channels"};
        t.origin = "C++";
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        ToolParam it = ParamInteger("iterations","Iterations",15,1,500);
        it.advanced = true;
        t.params.push_back(it);
        t.outputs.push_back(ToolOutput("dem_cut","Map","The conditioned elevation model"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            if(dem == nullptr)
            {
                ctx.error = "No elevation model";
                return false;
            }
            ctx.Progress(0.1,"Cutting");
            GeoMapf * res = DEMFilterHydroCut(dem,(int)(ctx.args.GetNumber("iterations",15)));
            if(res == nullptr)
            {
                ctx.error = "The hydrological cut failed";
                return false;
            }
            ctx.Output(res,"dem_cut","Hydrologically conditioned elevation","HydroCut");
            ctx.Progress(1.0,"Done");
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
