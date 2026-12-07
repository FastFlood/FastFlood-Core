// The registration of the tools of fhdemcondition.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhdemcondition.h"

void FHRegisterDEMConditioningTools()
{
    if(GetToolRegistry().Find("BurnStreams") == nullptr)
    {
        ToolInfo t;
        t.id = "BurnStreams";
        t.name = "Burn streams into the elevation";
        t.category = "Terrain/Conditioning";
        t.origin = "C++";
        t.description = "Cuts streams into an elevation model so water follows them: along your own lines (a vector of lines) or the global river network of FastFlood. The bed falls monotonically along each line in the direction of flow (bridges, roads and dams in the bed are cut through), then is lowered by the depth over the width (flat bottom or V shape).";
        t.keywords = {"burn","streams","rivers","conditioning","enforce","channel","dem","culverts","bridges"};
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        t.params.push_back(ParamData("streams","The stream lines (empty: the global river network of FastFlood)","Shapes",true));
        t.params.push_back(ParamNumber("depth","Depth below the bed (m)",1.0,0.0,1000.0));
        t.params.push_back(ParamNumber("width","Width of the channel (m; 0: one cell)",0.0,0.0,100000.0));
        t.params.push_back(ParamChoice("shape","The shape of the channel",{"flat","v"},"flat"));
        t.params.push_back(ParamChoice("direction","The direction of flow along the lines",{"auto","drawn","reverse"},"auto"));
        t.outputs.push_back(ToolOutput("dem_burned","Map","The conditioned elevation"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            if(dem == nullptr) { ctx.error = "No elevation model"; return false; }
            ShapeFile * s = ctx.args.GetData<ShapeFile>("streams");
            double depth = ctx.args.GetNumber("depth",1.0);
            if(s == nullptr)
            {
                //the global river network, made to fall monotonically, then lowered
                ctx.Progress(0.1,"Downloading the river network");
                std::shared_ptr<GeoMapf> d(dem->GetCopy());
                if(!FFElevationEnforceRivers(d,3,FHDataToken()))
                {
                    ctx.error = "Could not download the river network (sign in, or set the key), or give your own lines";
                    return false;
                }
                GeoMapf * res = d->GetCopy();
                if(depth > 0.0)
                {
                    for(int r = 0; r < res->nrRows(); r++) for(int c = 0; c < res->nrCols(); c++)
                    {
                        float a = dem->data[r][c], b = res->data[r][c];
                        if(!pcr::isMV(a) && !pcr::isMV(b) && b < a - 1e-4f) res->data[r][c] = (float)(b - depth);
                    }
                }
                ctx.Output(res,"dem_burned","Elevation with the global river network burned in","BurnStreams");
                return true;
            }
            ctx.Progress(0.1,"Burning");
            ShapeFile * w = s;
            bool warped = false;
            if(!s->GetProjection().IsGeneric() && s->GetProjection().IsValid() && !s->GetProjection().IsEqualTo(GeoProjection::FromString(dem->projectionstring())))
            {
                w = VectorWarp(s,GeoProjection::GetFromWKT(dem->projectionstring()));
                warped = true;
            }
            GeoMapf * res = dem->GetCopy();
            int n = fhdem::Burn(res,fhdem::Lines(w),depth,ctx.args.GetNumber("width",0.0),ctx.args.GetText("shape","flat"),ctx.args.GetText("direction","auto"));
            if(warped) { w->Destroy(); delete w; }
            ctx.Log(std::to_string(n) + " cells lowered");
            ctx.Output(res,"dem_burned","Elevation with streams burned in","BurnStreams");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("RaiseBuildings") == nullptr)
    {
        ToolInfo t;
        t.id = "RaiseBuildings";
        t.name = "Raise buildings in the elevation";
        t.category = "Terrain/Conditioning";
        t.origin = "C++";
        t.description = "Raises buildings in an elevation model so water flows around them: footprints from a vector (heights from an attribute, or building:levels times 3 m) or the global footprints of FastFlood; heights that are not known come from the gridded building heights (as the models use by default) or a fixed height.";
        t.keywords = {"buildings","raise","obstacles","footprints","building height","dem","urban"};
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        t.params.push_back(ParamData("buildings","Building footprints (empty: the global footprints of FastFlood)","Shapes",true));
        t.params.push_back(ParamText("attribute","The attribute of the height (m) (empty: height, bh, building:levels)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamChoice("heights","Heights that are not known",{"gridded","fixed"},"gridded"));
        t.params.push_back(ParamNumber("height","The fixed height, and the least height (m)",3.0,0.0,1000.0));
        t.params.push_back(ParamBool("all_touched","Every cell a footprint touches (else the cells whose center is inside)",false));
        t.outputs.push_back(ToolOutput("dem_buildings","Map","The elevation with buildings"));
        t.outputs.push_back(ToolOutput("building_height","Map","The building heights"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            if(dem == nullptr) { ctx.error = "No elevation model"; return false; }
            ShapeFile * s = ctx.args.GetData<ShapeFile>("buildings");
            std::string token = FHDataToken();
            std::unique_ptr<ShapeFile,void(*)(ShapeFile *)> own(nullptr,[](ShapeFile * p){ if(p) { p->Destroy(); delete p; } });
            if(s == nullptr)
            {
                ctx.Progress(0.05,"Downloading building footprints");
                ShapeFile * g = DownloadAndParseGlobalPMTiles(dem,"https://pmtiles.fastflood.workers.dev/goog_msft_osm.pmtiles/{z}/{x}/{y}.mvt",{15},token,1.0,1.0);
                if(g == nullptr) { ctx.error = "Could not download the building footprints (sign in, or set the key), or give your own"; return false; }
                own.reset(g);
                s = g;
            }
            double minh = ctx.args.GetNumber("height",3.0);
            bool all = ctx.args.GetBool("all_touched",false);
            //the footprints (1), and their heights where an attribute has them
            GeoMapf * foot = dem->GetCopy0();
            Rasterize(foot,s,"",true,1.0f,false,all,false,true);
            GeoMapf * hatt = dem->GetCopy0();
            std::string attr = ctx.args.GetText("attribute","");
            ShapeLayer * lay = s->GetLayerCount() > 0? s->GetLayer(0) : nullptr;
            float mult = 1.0f;
            if(attr.empty() && lay != nullptr)
            {
                for(const char * a : {"height","bh","buildingheight","building:height","render_height","building:levels","levels"})
                {
                    if(lay->GetAttributeIndex(a) >= 0) { attr = a; break; }
                }
            }
            if(attr == "building:levels" || attr == "levels") mult = 3.0f;
            bool has_attr = !attr.empty() && lay != nullptr && lay->GetAttributeIndex(attr) >= 0;
            if(has_attr) Rasterize(hatt,s,attr,false,1.0f,false,all,false,true);
            GeoMapf * grid = nullptr;
            if(ctx.args.GetText("heights","gridded") == "gridded")
            {
                ctx.Progress(0.4,"Downloading the gridded building heights");
                std::vector<GeoMapf *> bh = GetAndWarpRTMap(dem,"lu_bh",{10,9},token,"bicubic",false,1e-30,"",false);
                if(bh.size() == 1) grid = bh[0];
                else
                {
                    for(GeoMapf * m : bh) delete m;
                    ctx.Log("The gridded building heights could not be downloaded, the fixed height is used");
                }
            }
            GeoMapf * bhm = dem->GetCopy0();
            GeoMapf * res = dem->GetCopy();
            int n = 0;
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
            {
                float f = foot->data[r][c];
                if(pcr::isMV(f) || f <= 0.0f || pcr::isMV(res->data[r][c])) continue;
                double h = has_attr && !pcr::isMV(hatt->data[r][c]) && hatt->data[r][c] > 0.0f? hatt->data[r][c] * mult : -1.0;
                if(h <= 0.0 && grid != nullptr && !pcr::isMV(grid->data[r][c])) h = grid->data[r][c];
                h = std::max(h,minh);
                bhm->data[r][c] = (float)(h);
                res->data[r][c] += (float)(h);
                n++;
            }
            delete foot;
            delete hatt;
            if(grid) delete grid;
            ctx.Log(std::to_string(n) + " cells raised");
            ctx.Output(res,"dem_buildings","Elevation with buildings","RaiseBuildings");
            ctx.Output(bhm,"building_height","Building heights (m)","RaiseBuildings");
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
