// The registration of the tools of fhvisibility.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhvisibility.h"

void FHRegisterVisibilityTools()
{
    if(GetToolRegistry().Find("Viewshed") == nullptr)
    {
        ToolInfo t;
        t.id = "Viewshed";
        t.name = "Viewshed";
        t.category = "Terrain/Visibility";
        t.origin = "C++";
        t.description = "What can be seen from observers on an elevation model: 1 where a cell is visible (with several observers: from how many). Observers: points (a vector) or a place x, y in the coordinates of the elevation model.";
        t.keywords = {"viewshed","visibility","line of sight","observer","visible","intervisibility"};
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        t.params.push_back(ParamData("observers","Observer points (empty: the place x, y)","Shapes",true));
        t.params.push_back(ParamNumber("x","x of the observer (coordinates of the elevation model)",0.0));
        t.params.push_back(ParamNumber("y","y of the observer",0.0));
        t.params.push_back(ParamNumber("observer_height","Height of the observer above the ground (m)",1.7,0.0,10000.0));
        t.params.push_back(ParamNumber("target_height","Height of the targets above the ground (m)",0.0,0.0,10000.0));
        t.params.push_back(ParamNumber("distance","The farthest distance (m; 0: no limit)",5000.0,0.0));
        t.outputs.push_back(ToolOutput("viewshed","Map","Visible cells"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            if(dem == nullptr) { ctx.error = "No elevation model"; return false; }
            std::vector<std::pair<double,double>> obs;
            if(ShapeFile * s = ctx.args.GetData<ShapeFile>("observers"))
            {
                ShapeFile * w = s;
                bool warped = false;
                if(!s->GetProjection().IsGeneric() && s->GetProjection().IsValid() && !s->GetProjection().IsEqualTo(GeoProjection::FromString(dem->projectionstring())))
                {
                    w = VectorWarp(s,GeoProjection::GetFromWKT(dem->projectionstring()));
                    warped = true;
                }
                for(int li = 0; li < w->GetLayerCount(); li++) for(int fi = 0; fi < w->GetLayer(li)->GetFeatureCount(); fi++)
                {
                    Feature * f = w->GetLayer(li)->GetFeature(fi);
                    for(int si = 0; si < f->GetShapeCount(); si++)
                    {
                        LSMShape * sh = f->GetShape(si);
                        if(sh->GetType() == FH_SHAPE_POINT) { LSMPoint * p = (LSMPoint *)(sh); obs.push_back({p->GetX(),p->GetY()}); }
                    }
                }
                if(warped) { w->Destroy(); delete w; }
            }else obs.push_back({ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0)});
            GeoMapf * vis = dem->GetCopy0();
            int n = 0;
            for(size_t i = 0; i < obs.size(); i++)
            {
                int c = (int)(std::floor((obs[i].first - dem->west()) / dem->cellSizeX()));
                int r = (int)(std::floor((obs[i].second - dem->north()) / dem->cellSizeY()));
                if(r < 0 || c < 0 || r >= dem->nrRows() || c >= dem->nrCols()) continue;
                fhvis::Viewshed(dem,r,c,ctx.args.GetNumber("observer_height",1.7),ctx.args.GetNumber("target_height",0.0),ctx.args.GetNumber("distance",5000.0),vis);
                n++;
                ctx.Progress((double)(i + 1) / obs.size(),"Observer " + std::to_string(i + 1));
                if(ctx.Cancelled()) break;
            }
            if(n == 0) { delete vis; ctx.error = "No observer is on the elevation model"; return false; }
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++) if(pcr::isMV(dem->data[r][c])) pcr::setMV(vis->data[r][c]);
            ctx.Output(vis,"viewshed",n > 1? "Number of observers that see a cell" : "Visible from the observer","Viewshed");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("SkyViewFactor") == nullptr)
    {
        ToolInfo t;
        t.id = "SkyViewFactor";
        t.name = "Sky view factor and openness";
        t.category = "Terrain/Visibility";
        t.origin = "C++";
        t.description = "The part of the sky that is visible from every cell (0 to 1; urban heat, radiation, archaeology), and the positive and negative openness (degrees): from the horizon angles in a number of directions within a radius. With the heights of the buildings and of the vegetation (m above the terrain) the sky is blocked by them too; the vegetation lets the part transmissivity through (leaves 0.03, as SOLWEIG: Lindberg and Grimmond 2011), so the sky view factor is that of the terrain and the buildings, less the part the crowns block. svf_buildings: the sky view factor without the vegetation.";
        t.keywords = {"sky view factor","svf","openness","horizon","visibility","urban heat","radiation","buildings","vegetation","trees","canopy","solweig"};
        t.params.push_back(ParamData("dem","The elevation model (with buildings for cities)","Map"));
        t.params.push_back(ParamNumber("radius","Radius of the search for the horizon (m)",100.0,1.0,1e6));
        t.params.push_back(ParamInteger("directions","Directions",16,4,360));
        t.params.push_back(ParamBool("openness","Also the positive and negative openness",false));
        t.params.push_back(ParamData("buildings","Heights of the buildings (m above the terrain)","Map",true));
        t.params.push_back(ParamData("vegetation","Heights of the vegetation (m above the terrain)","Map",true));
        t.params.push_back(ParamNumber("transmissivity","Part of the light the vegetation lets through",0.03,0.0,1.0));
        t.outputs.push_back(ToolOutput("svf","Map","Sky view factor"));
        t.outputs.push_back(ToolOutput("svf_buildings","Map","Sky view factor of the terrain and the buildings (with vegetation)"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            if(dem == nullptr) { ctx.error = "No elevation model"; return false; }
            GeoMapf * bh = ctx.args.GetData<GeoMapf>("buildings"), * vh = ctx.args.GetData<GeoMapf>("vegetation");
            for(GeoMapf * m : {bh,vh}) if(m && (m->nrRows() != dem->nrRows() || m->nrCols() != dem->nrCols())) { ctx.error = "The heights need the rows and columns of the elevation"; return false; }
            //(the surface: the terrain with the buildings, and with the vegetation on top)
            auto surface = [&](bool veg)
            {
                std::unique_ptr<GeoMapf> s(dem->GetCopy());
                for(int r = 0; r < s->nrRows(); r++) for(int c = 0; c < s->nrCols(); c++)
                {
                    if(pcr::isMV(s->data[r][c])) continue;
                    float b = (bh && !pcr::isMV(bh->data[r][c]))? std::max(0.0f,bh->data[r][c]) : 0.0f;
                    float v = (veg && vh && !pcr::isMV(vh->data[r][c]))? std::max(0.0f,vh->data[r][c]) : 0.0f;
                    s->data[r][c] += std::max(b,v);
                }
                return s;
            };
            bool open = ctx.args.GetBool("openness",false);
            double radius = ctx.args.GetNumber("radius",100.0);
            int ndir = (int)(ctx.args.GetNumber("directions",16));
            std::unique_ptr<GeoMapf> sb = (bh || vh)? surface(false) : nullptr;
            const GeoMapf * base = sb? sb.get() : dem;
            GeoMapf * svf = dem->GetCopy0();
            GeoMapf * pos = open? dem->GetCopy0() : nullptr;
            GeoMapf * neg = open? dem->GetCopy0() : nullptr;
            ctx.Progress(0.1,"Horizons");
            fhvis::SkyView(base,radius,ndir,svf,pos,neg);
            if(vh)
            {
                //the sky blocked by the crowns lets the transmissivity through
                ctx.Progress(0.5,"Horizons with the vegetation");
                std::unique_ptr<GeoMapf> sv = surface(true);
                std::unique_ptr<GeoMapf> svfv(dem->GetCopy0());
                fhvis::SkyView(sv.get(),radius,ndir,svfv.get(),nullptr,nullptr);
                double tr = std::clamp(ctx.args.GetNumber("transmissivity",0.03),0.0,1.0);
                GeoMapf * svfb = svf->GetCopy();
                for(int r = 0; r < svf->nrRows(); r++) for(int c = 0; c < svf->nrCols(); c++)
                {
                    if(pcr::isMV(svf->data[r][c]) || pcr::isMV(svfv->data[r][c])) continue;
                    float b = svf->data[r][c];
                    svf->data[r][c] = (float)(b - std::max(0.0f,b - svfv->data[r][c]) * (1.0 - tr));
                }
                ctx.Output(svfb,"svf_buildings","Sky view factor of the terrain and the buildings","SkyViewFactor");
            }
            ctx.Output(svf,"svf","Sky view factor","SkyViewFactor");
            if(pos) ctx.Output(pos,"positive_openness","Positive openness (degrees)","SkyViewFactor");
            if(neg) ctx.Output(neg,"negative_openness","Negative openness (degrees)","SkyViewFactor");
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
