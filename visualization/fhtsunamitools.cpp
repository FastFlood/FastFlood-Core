// The pieces of the tsunami model as tools (fhmodelpieces.h): the deformation of the sea floor by an earthquake and the
// sea surface it makes (TsunamiSource), and the earthquake of a return period for a place (TsunamiScenario). The whole
// model is FastTsunami (the tools RunFastTsunami and AutoHazardTsunami).
#include "../common/registry/toolregistry.h"
#include "../model/tsunami/tsmaps.h"
#include "../model/tsunami/tszones.h"
#include "fhmodelpieces.h"

namespace
{
using namespace fhgis;
using namespace fhpieces;
}

void FHRegisterTsunamiTools()
{
    const std::string ct = "Hazard models/Tsunami";

    Add("TsunamiSource","Tsunami source (earthquake)",ct,"The vertical movement of the sea floor by an earthquake on a fault (Okada 1985, a rectangular fault in an elastic half space), with the horizontal movement of the sloping floor (Tanioka and Satake 1996), and the change of the sea surface it makes (the movement smoothed by the water column, Kajiura 1963). The size and slip of the fault follow from the magnitude (Strasser et al. 2010, interface events) unless given. The depth of the sea is the elevation below 0 m, or sea_depth where the elevation has no sea floor. The fault dips to the right of its strike.",
        {"tsunami","earthquake","okada","fault","uplift","subsidence","sea floor","displacement","source","kajiura"},
        Params({{ParamData("dem","The elevation (and the sea floor, negative)","Map"),ParamNumber("lon","Longitude of the centre of the fault",0.0,-360.0,360.0),
                 ParamNumber("lat","Latitude of the centre of the fault",0.0,-90.0,90.0),ParamNumber("mw","Moment magnitude",8.5,5.0,9.8),
                 ParamNumber("strike","Strike (degrees from north)",0.0,-360.0,360.0),ParamNumber("dip","Dip (degrees)",15.0,1.0,90.0),
                 ParamNumber("rake","Rake (degrees; 90: thrust)",90.0,-180.0,180.0),ParamNumber("depth","Depth of the centre of the fault (km)",20.0,1.0,100.0,"km"),
                 ParamNumber("length","Length of the fault (km; 0: from the magnitude)",0.0,0.0,2000.0,"km"),ParamNumber("width","Width of the fault (km; 0: from the magnitude)",0.0,0.0,500.0,"km"),
                 ParamNumber("slip","Slip (m; 0: from the magnitude)",0.0,0.0,100.0,"m"),ParamNumber("sea_depth","Depth of the sea where the elevation has none (m; 0: the elevation only)",0.0,0.0,11000.0,"m"),
                 ParamBool("smooth","Smooth the surface by the water column (Kajiura)",true)}}),
        {ToolOutput("floor_change","Map","Change of the sea floor (m)"),ToolOutput("sea_surface","Map","Initial sea surface (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            if(dem == nullptr) return false;
            ts::Quake q;
            q.lon = ctx.args.GetNumber("lon",0.0); q.lat = ctx.args.GetNumber("lat",0.0); q.mw = ctx.args.GetNumber("mw",8.5);
            q.strike = ctx.args.GetNumber("strike",0.0); q.dip = ctx.args.GetNumber("dip",15.0); q.rake = ctx.args.GetNumber("rake",90.0);
            q.depth_km = ctx.args.GetNumber("depth",20.0);
            q.length_km = ctx.args.GetNumber("length",0.0); q.width_km = ctx.args.GetNumber("width",0.0); q.slip_m = ctx.args.GetNumber("slip",0.0);
            ts::Grid g = ts::GridOfMap(*dem);
            size_t n = (size_t)(g.nr) * g.nc;
            double sea = ctx.args.GetNumber("sea_depth",0.0);
            std::vector<double> z(n,0.0), depth(n,0.0);
            for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
            {
                size_t i = (size_t)(r) * g.nc + c;
                float v = dem->data[r][c];
                bool has = !IsMV(v) && std::isfinite(v);
                // no value, or a flat sea of 0 m as most elevation models have: sea_depth
                z[i] = has? v : -sea;
                if(sea > 0.0 && has && v <= 0.0f && v > -0.5f) z[i] = -sea;
                depth[i] = std::max(0.0,-z[i]);
            }
            std::vector<float> ux, uy, uz;
            ts::QuakeDisplacement(q,g,ux,uy,uz);
            std::vector<double> dz, eta;
            ts::FloorChange(g,z,ux,uy,uz,dz,true);
            if(ctx.args.GetBool("smooth",true)) ts::Kajiura(g,depth,dz,eta); else eta = dz;
            GeoMapf * fc = NewMV(dem), * ss = NewMV(dem);
            double up = 0.0, down = 0.0;
            for(int r = 0; r < g.nr; r++) for(int c = 0; c < g.nc; c++)
            {
                size_t i = (size_t)(r) * g.nc + c;
                fc->data[r][c] = (float)(dz[i]);
                if(depth[i] > 0.0) ss->data[r][c] = (float)(eta[i]);
                up = std::max(up,dz[i]); down = std::min(down,dz[i]);
            }
            q.Complete();
            char b[300];
            std::snprintf(b,sizeof(b),"Mw %.2f: a fault of %.0f x %.0f km with %.1f m of slip; the floor rises up to %.2f m and subsides up to %.2f m",
                          q.mw,q.length_km,q.width_km,q.slip_m,up,-down);
            ctx.result_text = b;
            ctx.Output(fc,"floor_change","Change of the sea floor (m)","TsunamiSource");
            ctx.Output(ss,"sea_surface","Initial sea surface (m)","TsunamiSource");
            return true;
        });

    Add("TsunamiScenario","Tsunami scenario of a return period",ct,"The earthquake whose tsunami at a place is exceeded once in a return period: of the subduction zones within 1500 km (29 zones, their rates from the convergence and the coupling with a truncated Gutenberg-Richter distribution of b = 1), the magnitude where the summed rate of waves at least that high at the coast (Abe 1979: log H = Mw - log R - 5.55) is one over the return period, on the zone that contributes most. A screening of the near field: far-field tsunamis (across an ocean) and other sources are not included. Gives the zone, the magnitude, the place and orientation of the fault, and the height of the wave by Abe's relation; FastTsunami (-autohazard) runs it.",
        {"tsunami","return period","scenario","subduction","earthquake","hazard","probabilistic","magnitude","zone"},
        {ParamNumber("lon","Longitude of the place",0.0,-360.0,360.0),ParamNumber("lat","Latitude of the place",0.0,-90.0,90.0),
         ParamNumber("return_period","Return period (years)",500.0,10.0,100000.0,"years")},
        {},
        [](ToolContext & ctx)
        {
            ts::Scenario s = ts::ScenarioFor(ctx.args.GetNumber("lon",0.0),ctx.args.GetNumber("lat",0.0),ctx.args.GetNumber("return_period",500.0));
            ctx.result_text = s.report;
            if(s.found)
            {
                char b[300];
                std::snprintf(b,sizeof(b),"\nFastTsunami: -quake %.4f %.4f %.2f -fault %.0f %.0f %.0f %.0f",s.lon,s.lat,s.mw,s.strike,s.dip,s.rake,s.depth_km);
                ctx.result_text += b;
            }
            return true;
        });
}
