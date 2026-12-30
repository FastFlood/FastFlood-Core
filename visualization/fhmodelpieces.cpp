// The building blocks of the landslide and flood models as tools (fhmodelpieces.h): slope stability, soil depth, the
// rapid runout, the amplification of the shaking by the soil, Newmark displacements, Green and Ampt infiltration and
// the kinematic wave in channels.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../common/registry/toolregistry.h"
#include "../model/fastslide/fastslidesteps.h"
#include "../model/fastslide/seismic.h"
#include "../algorithms/soil/infiltration.h"
#include "../model/fullflood/fullflood_kinematic.h"
#include "fhmodelpieces.h"

namespace
{

using namespace fhgis;
using namespace fhpieces;

const double kPi = 3.14159265358979;

// the slope (tangent) of a cell, from the central differences of the neighbours that are there
double SlopeTan(const GeoMapf * dem, int r, int c, double dx, double dy)
{
    auto z = [&](int rr, int cc, float def)
    {
        if(rr < 0 || cc < 0 || rr >= dem->nrRows() || cc >= dem->nrCols()) return def;
        float v = dem->data[rr][cc];
        return IsMV(v)? def : v;
    };
    float z0 = dem->data[r][c];
    double ge = (z(r,c + 1,z0) - z(r,c - 1,z0)) / (2.0 * dx), gn = (z(r - 1,c,z0) - z(r + 1,c,z0)) / (2.0 * dy);
    return std::sqrt(ge * ge + gn * gn);
}

// the tool calls the kernel with all values as maps on the grid of the elevation
struct Maps
{
    std::vector<std::unique_ptr<GeoMapf>> list;
    GeoMapf * Of(const Field & f, const GeoMapf * like) { list.push_back(FieldMap(f,like)); return list.back().get(); }
};

}

void FHRegisterModelPieceTools()
{
    const std::string cl = "Hazard models/Landslide", cq = "Hazard models/Earthquake", cf = "Hazard models/Flood";

    Add("SlopeStability","Slope stability (FastSlide)",cl,"The factor of safety of the soil on the slopes as FastSlide computes it, and the depth of the soil that fails where it is below 1. infinite_slope: the infinite slope with the weight of the soil and the water, the pore pressure and the shaking of an earthquake (peak ground acceleration); iterative_failure: the iterative failure method, the slope is lowered where it fails and the stability computed again (iterations), the depth that fails grows with the failures upslope. The soil depth, cohesion, friction angle, density and water are numbers or maps (_map).",
        {"slope stability","factor of safety","infinite slope","iterative failure","landslide","fastslide","failure depth","cohesion","friction angle","pga","earthquake"},
        Params({{ParamData("dem","The elevation","Map"),ParamChoice("method","The method",{"infinite_slope","iterative_failure"},"infinite_slope")},
                NumberOrMap("soil_depth","Soil depth (m)",1.5,0.01,100.0,"m"),NumberOrMap("cohesion","Cohesion of soil and roots (kPa)",5.0,0.0,10000.0,"kPa"),
                NumberOrMap("friction","Internal friction angle (degrees)",32.0,1.0,89.0,"°"),NumberOrMap("density","Density of the soil (kg/m3)",1800.0,500.0,4000.0,"kg/m³"),
                NumberOrMap("saturation","Water table, part of the soil depth (0 dry to 1 saturated)",0.5,0.0,1.0),
                {ShownIf(ParamNumber("pga","Peak ground acceleration (g; 0: no earthquake)",0.0,0.0,3.0,"g"),"method=infinite_slope"),ShownIf(ParamData("pga_map","Peak ground acceleration as a map (g)","Map",true),"method=infinite_slope"),
                 ShownIf(ParamInteger("iterations","Iterations of the failures",10,1,200),"method=iterative_failure"),ParamNumber("max_safety","Largest factor of safety kept",10.0,1.0,1e6)}}),
        {ToolOutput("safety","Map","Factor of safety (below 1: fails)"),ToolOutput("failure_depth","Map","Depth of the soil that fails (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem0 = NeedMap(ctx,"dem","elevation");
            if(dem0 == nullptr) return false;
            Metric m(dem0);
            GeoMapf * dem = m.map;
            Field sd, coh, ifa, dens, sat, pga;
            if(!GetField(ctx,"soil_depth",dem0,sd,1.5) || !GetField(ctx,"cohesion",dem0,coh,5.0,1000.0) || !GetField(ctx,"friction",dem0,ifa,32.0,kPi / 180.0) ||
               !GetField(ctx,"density",dem0,dens,1800.0) || !GetField(ctx,"saturation",dem0,sat,0.5) || !GetField(ctx,"pga",dem0,pga,0.0,9.81)) return false;
            Maps k;
            GeoMapf * SD = k.Of(sd,dem), * COH = k.Of(coh,dem), * IFA = k.Of(ifa,dem), * DENS = k.Of(dens,dem), * PGA = k.Of(pga,dem);
            // the water table as a height of water in the soil, m
            GeoMapf * WH = k.Of(sat,dem);
            for(int r = 0; r < WH->nrRows(); r++) for(int c = 0; c < WH->nrCols(); c++) WH->data[r][c] = std::clamp(WH->data[r][c],0.0f,1.0f) * std::max(0.01f,SD->data[r][c]);
            for(int r = 0; r < SD->nrRows(); r++) for(int c = 0; c < SD->nrCols(); c++) SD->data[r][c] = std::max(0.01f,SD->data[r][c]);
            float sfmax = (float)(ctx.args.GetNumber("max_safety",10.0));
            std::vector<GeoMapf *> res;
            if(ctx.args.GetText("method","infinite_slope") == "iterative_failure")
            {
                res = AS_SlopeStabilityIFM(dem,SD,COH,IFA,DENS,WH,SoilWater::Table,sfmax,(int)(ctx.args.GetNumber("iterations",10)),true,1.0f,1.0f);
            }else
            {
                res = AS_SlopeStabilityISS(dem,SD,COH,IFA,DENS,WH,SoilWater::Table,PGA,sfmax,true,1.0f,1.0f);
            }
            if(res.size() < 2) { for(GeoMapf * x : res) delete x; ctx.error = "The stability could not be computed"; return false; }
            GeoMapf * fs = OnGrid(res[0],dem0);
            for(int r = 0; r < fs->nrRows(); r++) for(int c = 0; c < fs->nrCols(); c++) if(!IsMV(fs->data[r][c])) fs->data[r][c] = std::min(fs->data[r][c],sfmax);
            size_t n = 0, fail = 0;
            for(int r = 0; r < fs->nrRows(); r++) for(int c = 0; c < fs->nrCols(); c++) if(!IsMV(fs->data[r][c])) { n++; if(fs->data[r][c] < 1.0f) fail++; }
            char b[160];
            std::snprintf(b,sizeof(b),"%.1f %% of the cells fail (factor of safety below 1)",n > 0? 100.0 * fail / n : 0.0);
            ctx.result_text = b;
            ctx.Log(b);
            ctx.Output(fs,"safety","Factor of safety","SlopeStability");
            ctx.Output(OnGrid(res[1],dem0),"failure_depth","Failure depth (m)","SlopeStability");
            return true;
        });

    Add("SoilDepth","Soil depth (FastSlide)",cl,"The depth of the soil (m) of the steady state between the production of soil from the bedrock, which halves with every thickness m of soil, and the creep of the soil downslope, routed over the terrain (D-infinity), as FastSlide computes it. With a reference (a regional soil depth such as SoilGrids, m) the rapid calibration of FastSlide scales the model region by region (windows of reference_window m) to the average of the reference, so the pattern comes from the terrain and the level from the reference.",
        {"soil depth","regolith","soil thickness","steady state","production","creep","fastslide","calibration","soilgrids"},
        {ParamData("dem","The elevation","Map"),ParamData("reference","A regional soil depth to calibrate to (m)","Map",true),
         ParamNumber("production","Production of soil (m/year)",0.001,1e-7,1.0,"m/year"),ParamNumber("thickness","Depth at which the production halves (m)",25.0,0.01,1000.0,"m"),
         ParamNumber("movement","Creep of the soil downslope (m²/year)",0.01,1e-7,100.0,"m²/year"),ParamInteger("iterations","Iterations of the routing",25,1,1000),
         ParamNumber("multiplier","Multiplier of the depth",1.0,0.01,100.0),ParamNumber("reference_window","Window of the regional average of the reference (m)",800.0,10.0,1e6,"m"),
         ParamNumber("model_window","Window of the regional average of the model (m)",200.0,10.0,1e6,"m"),
         ParamNumber("reference_scale","The depth that can fail as a multiple of the reference (3 for SoilGrids as FastSlide; 1: the depth of the reference)",3.0,0.01,100.0)},
        {ToolOutput("soil_depth","Map","Soil depth (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem0 = NeedMap(ctx,"dem","elevation");
            if(dem0 == nullptr) return false;
            GeoMapf * ref = ctx.args.GetData<GeoMapf>("reference");
            if(ref && !SameGrid(ref,dem0)) { ctx.error = "The reference needs the rows and columns of the elevation"; return false; }
            Metric m(dem0);
            std::unique_ptr<GeoMapf> refm;
            if(ref && m.copy) { refm.reset(m.map->GetCopy0()); for(int r = 0; r < ref->nrRows(); r++) for(int c = 0; c < ref->nrCols(); c++) refm->data[r][c] = ref->data[r][c]; }
            FSSoilDepthOptions o;
            o.production = (float)(ctx.args.GetNumber("production",0.001));
            o.thickness = (float)(ctx.args.GetNumber("thickness",25.0));
            o.movement = (float)(ctx.args.GetNumber("movement",0.01));
            o.iterations = (int)(ctx.args.GetNumber("iterations",25));
            o.mult = ctx.args.GetNumber("multiplier",1.0);
            o.reference = refm? refm.get() : ref;
            o.reference_to_m = 1.0;
            o.reference_scale = ctx.args.GetNumber("reference_scale",3.0);
            o.reference_window = (float)(ctx.args.GetNumber("reference_window",800.0));
            o.model_window = (float)(ctx.args.GetNumber("model_window",200.0));
            ctx.Progress(0.05,"Routing");
            std::vector<GeoMapf*> dinf = FSDinfGradients(m.map);
            ctx.Progress(0.2,"Soil depth");
            GeoMapf * sd = FSSoilDepth(m.map,dinf,o);
            for(GeoMapf * g : dinf) delete g;
            ctx.Output(OnGrid(sd,dem0),"soil_depth","Soil depth (m)","SoilDepth");
            return true;
        });

    Add("FlowDebrisFast","Rapid runout of debris (FastSlide)",cl,"The runout of failed material over the terrain as FastSlide computes it: the solids and fluids of the sources (m per cell, for example the failure depth of SlopeStability) flow downslope with their momentum (D-infinity, the flow width from the volume), slow down by the friction (Manning, and the basal friction angle or, with auto_friction, the apparent friction of the volume and drop of the material above each cell with the Voellmy turbulence xi) and deposit; in pulses that each run over the deposits of the earlier ones, so lobes and fans build up. Depressions deeper than pit_depth catch material. Gives the maximum flow height, the maximum velocity and the deposits.",
        {"runout","debris flow","landslide","deposit","fastslide","voellmy","basal friction","mudflow","rockfall","momentum"},
        Params({{ParamData("dem","The elevation","Map"),ParamData("solids","Source solids (m per cell)","Map"),ParamData("fluids","Source fluids (m per cell; empty: as much as the solids)","Map",true)},
                NumberOrMap("friction","Basal friction angle (degrees)",16.0,1.0,89.0,"°"),NumberOrMap("density","Density of the solids (kg/m3)",2000.0,500.0,4000.0,"kg/m³"),
                NumberOrMap("manning","Manning's n of the surface",0.1,0.001,10.0),
                {ParamBool("auto_friction","The apparent friction of the volume and drop (instead of the friction angle)",true),ShownIf(ParamNumber("xi","Voellmy turbulence (m/s²)",500.0,10.0,1e5,"m/s²"),"auto_friction=true"),
                 ParamInteger("pulses","Pulses",3,1,50),ParamBool("depressions","Depressions catch material",true),ShownIf(ParamNumber("pit_depth","Depressions shallower than this pass (m)",0.5,0.0,100.0,"m"),"depressions=true"),
                 ParamInteger("spread","Iterations of the spreading of the deposits",64,0,10000),ParamNumber("path_share","Share of the deposit along the path of the flow",0.15,0.0,0.9),ParamNumber("friction_multiplier","Multiplier of the friction",1.0,0.01,100.0),
                 ParamData("flood","Water of a flood the flow runs into (m)","Map",true)}}),
        {ToolOutput("height","Map","Maximum flow height (m)"),ToolOutput("velocity","Map","Maximum velocity (m/s)"),ToolOutput("deposit","Map","Deposit (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem0 = NeedMap(ctx,"dem","elevation");
            GeoMapf * sol = dem0? NeedMap(ctx,"solids","source solids") : nullptr;
            if(dem0 == nullptr || sol == nullptr) return false;
            GeoMapf * flu = ctx.args.GetData<GeoMapf>("fluids"), * fl = ctx.args.GetData<GeoMapf>("flood");
            for(GeoMapf * x : {sol,flu,fl}) if(x && !SameGrid(x,dem0)) { ctx.error = "The maps need the rows and columns of the elevation"; return false; }
            Field bfa, dens, man;
            if(!GetField(ctx,"friction",dem0,bfa,16.0,kPi / 180.0) || !GetField(ctx,"density",dem0,dens,2000.0) || !GetField(ctx,"manning",dem0,man,0.1)) return false;
            Metric m(dem0);
            GeoMapf * dem = m.map;
            Maps k;
            Field fs, ff, fw;
            fs.map = sol; fs.value = 0.0f; ff.map = flu? flu : sol; ff.value = 0.0f; fw.map = fl; fw.value = 0.0f;
            FSRunoutInputs in;
            in.source_solid = k.Of(fs,dem);
            in.source_fluid = k.Of(ff,dem);
            in.bfa = k.Of(bfa,dem);
            in.density = k.Of(dens,dem);
            in.manning = k.Of(man,dem);
            in.flood_wh = fl? k.Of(fw,dem) : nullptr;
            in.bfa_auto = ctx.args.GetBool("auto_friction",true);
            in.xi = (float)(ctx.args.GetNumber("xi",500.0));
            in.pulses = std::max(1,(int)(ctx.args.GetNumber("pulses",3)));
            in.depressions = ctx.args.GetBool("depressions",true);
            in.pit_depth = (float)(ctx.args.GetNumber("pit_depth",0.5));
            in.spread_iters = (int)(ctx.args.GetNumber("spread",64));
            in.path_share = (float)(ctx.args.GetNumber("path_share",0.15));
            in.mult_bfa = (float)(ctx.args.GetNumber("friction_multiplier",1.0));
            // no missing values in the sources
            for(GeoMapf * x : {in.source_solid,in.source_fluid}) for(int r = 0; r < x->nrRows(); r++) for(int c = 0; c < x->nrCols(); c++) if(IsMV(x->data[r][c]) || x->data[r][c] < 0.0f) x->data[r][c] = 0.0f;
            FSRunoutResult res = FSRunout(dem,in,[&ctx](double f) { ctx.Progress(f,"Runout"); return !ctx.Cancelled(); });
            delete res.erosion;
            char b[200];
            std::snprintf(b,sizeof(b),"source %.0f m³, deposited %.0f m³ (%.0f m³ in depressions)",res.vol_source,res.vol_dep,res.vol_dep_depr);
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(OnGrid(res.hmax,dem0),"height","Runout height (m)","FlowDebrisFast");
            ctx.Output(OnGrid(res.vmax,dem0),"velocity","Runout velocity (m/s)","FlowDebrisFast");
            ctx.Output(OnGrid(res.dep,dem0),"deposit","Runout deposit (m)","FlowDebrisFast");
            return true;
        });

    Add("SeismicAmplification","Seismic amplification by the soil",cq,"The amplification of the shaking of an earthquake by the soil on the bedrock: a damped soil layer of the soil depth with the shear wave velocity of the soil on elastic bedrock, for shear waves that travel up (Kramer 1996). The fundamental frequency vs / (4 depth), the amplification at that frequency (the resonance, larger with a larger contrast of the soil and the rock), the mean amplification over the frequencies band_min to band_max Hz (for the peak ground acceleration), and the peak ground acceleration at the surface for the acceleration on rock. A first estimate where no site study is: the soil is one layer, without its nonlinear softening in strong shaking.",
        {"seismic","earthquake","site amplification","site effect","soil","shear wave velocity","vs30","resonance","fundamental frequency","pga"},
        Params({NumberOrMap("soil_depth","Soil depth (m)",10.0,0.1,10000.0,"m"),NumberOrMap("vs","Shear wave velocity of the soil (m/s)",250.0,30.0,3000.0,"m/s"),
                NumberOrMap("pga","Peak ground acceleration on rock (g)",0.2,0.0,3.0,"g"),
                {ParamData("like","The grid of the result (when all values are numbers)","Map",true),ParamNumber("vs_rock","Shear wave velocity of the bedrock (m/s)",1000.0,100.0,5000.0,"m/s"),
                 ParamNumber("density","Density of the soil (kg/m3)",1800.0,500.0,4000.0,"kg/m³"),ParamNumber("density_rock","Density of the bedrock (kg/m3)",2400.0,500.0,4000.0,"kg/m³"),
                 ParamNumber("damping","Damping of the soil (0.05: 5 %)",0.05,0.001,0.5),ParamNumber("band_min","Band of the peak acceleration from (Hz)",1.0,0.01,100.0,"Hz"),
                 ParamNumber("band_max","to (Hz)",10.0,0.02,200.0,"Hz")}}),
        {ToolOutput("frequency","Map","Fundamental frequency (Hz)"),ToolOutput("amplification","Map","Amplification at the fundamental frequency"),
         ToolOutput("band_amplification","Map","Mean amplification in the band"),ToolOutput("pga_surface","Map","Peak ground acceleration at the surface (g)")},
        [](ToolContext & ctx)
        {
            const GeoMapf * like = ctx.args.GetData<GeoMapf>("like");
            for(const char * n : {"soil_depth_map","vs_map","pga_map"}) if(like == nullptr) like = ctx.args.GetData<GeoMapf>(n);
            if(like == nullptr) { ctx.error = "Give a map: the soil depth, the velocity or the acceleration as a map, or like"; return false; }
            Field h, vs, pga;
            if(!GetField(ctx,"soil_depth",like,h,10.0) || !GetField(ctx,"vs",like,vs,250.0) || !GetField(ctx,"pga",like,pga,0.2)) return false;
            double vr = ctx.args.GetNumber("vs_rock",1000.0), rs = ctx.args.GetNumber("density",1800.0), rr = ctx.args.GetNumber("density_rock",2400.0);
            double xi = ctx.args.GetNumber("damping",0.05), f0 = ctx.args.GetNumber("band_min",1.0), f1 = ctx.args.GetNumber("band_max",10.0);
            GeoMapf * fr = NewMV(like), * am = NewMV(like), * ba = NewMV(like), * ps = NewMV(like);
            const int R = like->nrRows(), C = like->nrCols();
            #pragma omp parallel for
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                if(IsMV(like->data[r][c])) continue;
                double d = h.At(r,c), v = vs.At(r,c);
                if(!(d > 0.0) || !(v > 0.0)) continue;
                double f = SoilFundamentalFrequency(d,v);
                double a = SoilTransfer(f,d,v,rs,xi,vr,rr), b = SoilBandAmplification(d,v,rs,xi,vr,rr,f0,f1);
                fr->data[r][c] = (float)(f); am->data[r][c] = (float)(a); ba->data[r][c] = (float)(b); ps->data[r][c] = (float)(b * pga.At(r,c));
            }
            ctx.Output(fr,"frequency","Fundamental frequency (Hz)","SeismicAmplification");
            ctx.Output(am,"amplification","Amplification at resonance","SeismicAmplification");
            ctx.Output(ba,"band_amplification","Amplification of the peak acceleration","SeismicAmplification");
            ctx.Output(ps,"pga_surface","Peak ground acceleration at the surface (g)","SeismicAmplification");
            return true;
        });

    Add("NewmarkDisplacement","Newmark displacement (co-seismic landslides)",cq,"Co-seismic landslides with the Newmark sliding block: the critical acceleration (g) of the infinite slope (FS - 1) sin(slope) from the static factor of safety (SlopeStability without an earthquake), the displacement (cm) of the block for the peak ground acceleration (the regression of Jibson 2007 on the ratio of the two, standard deviation a factor 3), and the probability of failure of that displacement (Jibson et al. 2000). Cells with a factor of safety below 1 fail without shaking (critical acceleration 0, the largest displacement).",
        {"newmark","co-seismic","earthquake","landslide","sliding block","critical acceleration","displacement","jibson","pga","seismic landslide"},
        Params({{ParamData("dem","The elevation","Map"),ParamData("safety","The static factor of safety (SlopeStability)","Map")},NumberOrMap("pga","Peak ground acceleration (g)",0.3,0.0,3.0,"g")}),
        {ToolOutput("critical_acceleration","Map","Critical acceleration (g)"),ToolOutput("displacement","Map","Newmark displacement (cm)"),ToolOutput("probability","Map","Probability of failure")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            GeoMapf * fs = dem? NeedMap(ctx,"safety","factor of safety") : nullptr;
            if(dem == nullptr || fs == nullptr) return false;
            if(!SameGrid(fs,dem)) { ctx.error = "The factor of safety needs the rows and columns of the elevation"; return false; }
            Field pga;
            if(!GetField(ctx,"pga",dem,pga,0.3)) return false;
            double dx, dy;
            CellMeters(dem,dx,dy);
            GeoMapf * ac = NewMV(dem), * dn = NewMV(dem), * pf = NewMV(dem);
            const int R = dem->nrRows(), C = dem->nrCols();
            size_t moved = 0;
            #pragma omp parallel for reduction(+:moved)
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                if(IsMV(dem->data[r][c]) || IsMV(fs->data[r][c])) continue;
                double a = NewmarkCriticalAcceleration(fs->data[r][c],std::atan(SlopeTan(dem,r,c,dx,dy)));
                double d = NewmarkDisplacement(a,pga.At(r,c));
                ac->data[r][c] = (float)(a); dn->data[r][c] = (float)(d); pf->data[r][c] = (float)(NewmarkProbability(d));
                if(d > 5.0) moved++;
            }
            ctx.result_text = std::to_string(moved) + " cells move more than 5 cm";
            ctx.Output(ac,"critical_acceleration","Critical acceleration (g)","NewmarkDisplacement");
            ctx.Output(dn,"displacement","Newmark displacement (cm)","NewmarkDisplacement");
            ctx.Output(pf,"probability","Probability of failure","NewmarkDisplacement");
            return true;
        });

    Add("GreenAndAmpt","Green and Ampt infiltration",cf,"Infiltration of the water on the surface into the soil with Green and Ampt (as the flood models): the rate K (1 + psi / L), with L the depth of the wetting front, until the soil is full (the space between the wetting front and the soil depth) or the water is gone. Steps of dt seconds; with rain (mm/h) added every step. Gives the wetting front, the water that is left on the surface and the infiltration. Start with a wetting front of 0 (dry), and give it back for the next call to go on in time.",
        {"infiltration","green and ampt","green-ampt","wetting front","ksat","soil","runoff","rain","hydrology"},
        Params({{ParamData("water","Water on the surface (m)","Map")},NumberOrMap("wetting_front","Depth of the wetting front at the start (m)",0.0,0.0,100.0,"m"),
                NumberOrMap("ksat","Saturated conductivity (mm/h)",10.0,0.0,10000.0,"mm/h"),NumberOrMap("suction","Suction at the wetting front (m)",0.1,0.0,10.0,"m"),
                NumberOrMap("porosity","Saturated moisture content (m³/m³)",0.45,0.01,1.0),NumberOrMap("moisture","Initial moisture content (m³/m³)",0.2,0.0,1.0),
                NumberOrMap("soil_depth","Soil depth (m)",1.0,0.01,100.0,"m"),
                {ParamNumber("dt","Time step (s)",60.0,0.001,1e7,"s"),ParamInteger("steps","Steps",1,1,1000000),ParamNumber("rain","Rain added every step (mm/h)",0.0,0.0,10000.0,"mm/h")}}),
        {ToolOutput("wetting_front","Map","Depth of the wetting front (m)"),ToolOutput("water","Map","Water left on the surface (m)"),ToolOutput("infiltration","Map","Infiltration (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * w0 = NeedMap(ctx,"water","water on the surface");
            if(w0 == nullptr) return false;
            Field wf, ks, ps, ts, th, sd;
            if(!GetField(ctx,"wetting_front",w0,wf,0.0) || !GetField(ctx,"ksat",w0,ks,10.0,1.0 / 3.6e6) || !GetField(ctx,"suction",w0,ps,0.1) ||
               !GetField(ctx,"porosity",w0,ts,0.45) || !GetField(ctx,"moisture",w0,th,0.2) || !GetField(ctx,"soil_depth",w0,sd,1.0)) return false;
            Maps k;
            GeoMapf * KS = k.Of(ks,w0), * PS = k.Of(ps,w0), * TS = k.Of(ts,w0), * TH = k.Of(th,w0), * SD = k.Of(sd,w0);
            std::unique_ptr<GeoMapf> WF(FieldMap(wf,w0)), W(w0->GetCopy());
            for(int r = 0; r < W->nrRows(); r++) for(int c = 0; c < W->nrCols(); c++)
            {
                if(IsMV(W->data[r][c])) { pcr::setMV(WF->data[r][c]); continue; }
                W->data[r][c] = std::max(0.0f,W->data[r][c]);
                WF->data[r][c] = std::max(0.0f,WF->data[r][c]);
            }
            float dt = (float)(ctx.args.GetNumber("dt",60.0));
            int steps = std::max(1,(int)(ctx.args.GetNumber("steps",1)));
            float rain = (float)(ctx.args.GetNumber("rain",0.0) / 3.6e6 * dt);
            std::unique_ptr<GeoMapf> start(W->GetCopy());
            double added = 0.0;
            for(int s = 0; s < steps; s++)
            {
                if(rain > 0.0f) { for(int r = 0; r < W->nrRows(); r++) for(int c = 0; c < W->nrCols(); c++) if(!IsMV(W->data[r][c])) W->data[r][c] += rain; added += rain; }
                std::vector<GeoMapf *> n = AS_GreenAndAmpt(WF.get(),W.get(),SD,KS,TS,TH,PS,dt);
                WF.reset(n[0]);
                W.reset(n[1]);
                if((s % 64) == 0) { ctx.Progress((double)(s) / steps); if(ctx.Cancelled()) break; }
            }
            GeoMapf * inf = NewMV(w0);
            for(int r = 0; r < inf->nrRows(); r++) for(int c = 0; c < inf->nrCols(); c++) if(!IsMV(W->data[r][c])) inf->data[r][c] = (float)(start->data[r][c] + added - W->data[r][c]);
            ctx.Output(WF.release(),"wetting_front","Wetting front (m)","GreenAndAmpt");
            ctx.Output(W.release(),"water","Water on the surface (m)","GreenAndAmpt");
            ctx.Output(inf,"infiltration","Infiltration (m)","GreenAndAmpt");
            return true;
        });

    Add("FlowKinematic","Kinematic wave in channels",cf,"One step of the kinematic wave of the water in channels along a drainage network (as the channels of FullFlood): the water height in the channels becomes a discharge with Manning in a rectangular channel of the width, the discharge is routed downstream along the network (ldd) with the implicit kinematic wave over dt seconds, and back to a water height. Gives the new water height and the discharge. For scripts that step a channel network themselves; the flood models do this for their channels.",
        {"kinematic wave","channel","river","routing","ldd","discharge","manning","1d","hydrograph"},
        Params({{ParamData("ldd","Drainage network (Ldd)","Map"),ParamData("dem","The elevation (for the slope)","Map"),ParamData("height","Water height in the channels (m)","Map")},
                NumberOrMap("width","Width of the channels (m)",5.0,0.01,10000.0,"m"),
                {ParamNumber("manning","Manning's n of the channels",0.035,0.001,1.0),ParamNumber("dt","Time step (s)",60.0,0.001,1e6,"s")}}),
        {ToolOutput("height","Map","Water height (m)"),ToolOutput("discharge","Map","Discharge (m³/s)")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = NeedMap(ctx,"ldd","drainage network");
            GeoMapf * dem = ldd? NeedMap(ctx,"dem","elevation") : nullptr;
            GeoMapf * h = dem? NeedMap(ctx,"height","water height") : nullptr;
            if(h == nullptr) return false;
            if(!SameGrid(ldd,dem) || !SameGrid(h,dem)) { ctx.error = "The maps need the same rows and columns"; return false; }
            Field w;
            if(!GetField(ctx,"width",dem,w,5.0)) return false;
            double dx, dy;
            CellMeters(dem,dx,dy);
            Maps k;
            GeoMapf * W = k.Of(w,dem);
            std::unique_ptr<GeoMapf> S(dem->GetCopy0()), H(h->GetCopy()), Q(dem->GetCopy0()), A(dem->GetCopy0()), QN(dem->GetCopy0()), I(dem->GetCopy0()), L(ldd->GetCopy());
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
            {
                if(IsMV(dem->data[r][c]) || IsMV(ldd->data[r][c])) { pcr::setMV(L->data[r][c]); continue; }
                S->data[r][c] = (float)(SlopeTan(dem,r,c,dx,dy));
                if(IsMV(H->data[r][c])) H->data[r][c] = 0.0f;
                H->data[r][c] = std::max(0.0f,H->data[r][c]);
            }
            // Q gets the new water height, QN the discharge
            FlowKinematic(L.get(),S.get(),W,(float)(ctx.args.GetNumber("manning",0.035)),H.get(),Q.get(),(float)(ctx.args.GetNumber("dt",60.0)),(float)(std::sqrt(dx * dy)),A.get(),QN.get(),I.get());
            GeoMapf * ho = NewMV(dem), * qo = NewMV(dem);
            for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
            {
                if(IsMV(L->data[r][c])) continue;
                ho->data[r][c] = IsMV(Q->data[r][c])? 0.0f : Q->data[r][c];
                qo->data[r][c] = IsMV(QN->data[r][c])? 0.0f : QN->data[r][c];
            }
            ctx.Output(ho,"height","Channel water height (m)","FlowKinematic");
            ctx.Output(qo,"discharge","Channel discharge (m³/s)","FlowKinematic");
            return true;
        });
}
