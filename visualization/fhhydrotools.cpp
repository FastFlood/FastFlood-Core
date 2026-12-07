// The registration of the tools of fhhydrotools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhhydrotools.h"

void FHRegisterHydroTools()
{
    using namespace fhhydrotools;
    const char * cat_terrain = "Terrain/Conditioning";
    const char * cat_net = "Hydrology/Drainage network";
    const char * cat_acc = "Hydrology/Accumulation";
    const char * cat_area = "Hydrology/Catchments";

    Add("Slope","Slope","Terrain/Derivatives","The steepness of the terrain from the 3 x 3 neighbourhood: a fraction (rise over run, 1 = 45 degrees) or degrees. Grids in degrees (latitude and longitude) are measured in meters.",
        {"slope","gradient","steepness","terrain"},
        {ParamData("dem","The elevation model","Map"),ParamBool("degrees","In degrees instead of a fraction",false)},
        {ToolOutput("slope","Map","The slope")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = Need(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            GeoMapf * res = nullptr;
            bool deg = ctx.args.GetBool("degrees",false);
            if(!Guard(ctx,[&](size_t &){ res = fhhydro::SlopeMap(dem,deg); })) return false;
            ctx.Output(res,"slope",deg? "Slope (degrees)" : "Slope (fraction)","Slope");
            return true;
        });

    Add("HydroFill","Fill depressions","Terrain/Conditioning","Fills the depressions (sinks) of an elevation model so every cell drains to the edge: each cell is raised to the lowest level from which a strictly falling path leads out (priority flood). The second output is how deep each cell was filled.",
        {"fill","sink","depression","pit","hydrological","conditioning","dem"},
        {ParamData("dem","The elevation model","Map")},
        {ToolOutput("filled","Map","The filled elevation model"),ToolOutput("fill_depth","Map","How much each cell was raised (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = Need(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            ctx.Progress(0.1,"Filling");
            GeoMapf * f = SpreadMonotonicReconstruct(dem,0.0f,0);
            GeoMapf * d = dem->GetCopy();
            for(int r = 0; r < d->nrRows(); r++)
            {
                for(int c = 0; c < d->nrCols(); c++)
                {
                    if(!pcr::isMV(dem->data[r][c]) && !pcr::isMV(f->data[r][c])) d->data[r][c] = f->data[r][c] - dem->data[r][c];
                }
            }
            ctx.Output(f,"filled","Elevation with the depressions filled","HydroFill");
            ctx.Output(d,"fill_depth","Depth of the filled depressions","HydroFill");
            return true;
        });

    Add("MonotonicDEM","Monotonic elevation","Terrain/Conditioning","The monotonic reconstruction FastFlood routes water over: every cell gets a strictly falling path to the edge, depressions and flats filled with the smallest rise. The same surface as Fill depressions, under the name the models use.",
        {"monotonic","reconstruction","fill","flats","dem"},
        {ParamData("dem","The elevation model","Map")},
        {ToolOutput("monotonic","Map","The monotonic elevation model")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = Need(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            ctx.Output(SpreadMonotonicReconstruct(dem,0.0f,0),"monotonic","Monotonic elevation","MonotonicDEM");
            return true;
        });

    auto ldd_tool = [](bool d4)
    {
        return [d4](ToolContext & ctx)
        {
            GeoMapf * dem = Need(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            bool fill = ctx.args.GetBool("fill",true);
            GeoMapf * z = fill? SpreadMonotonicReconstruct(dem,0.0f,0) : dem;
            GeoMapf * res = nullptr;
            bool ok = Guard(ctx,[&](size_t &){ res = fhhydro::Ldd(z,d4); });
            if(fill) delete z;
            if(!ok) return false;
            ctx.Output(res,"ldd",d4? "Drain directions (4)" : "Drain directions","Ldd");
            return true;
        };
    };
    Add("Ldd","Drain directions (Ldd)",cat_net,"The local drain direction of every cell: towards the steepest lower of its 8 neighbours, in PCRaster codes (numeric keypad: 7 8 9 / 4 5 6 / 1 2 3; 5 is a pit or outlet). With fill, depressions are filled first so all water reaches the edge.",
        {"ldd","drain","direction","d8","flow direction","network"},
        {ParamData("dem","The elevation model","Map"),ParamBool("fill","Fill depressions first (no pits inside the area)",true)},
        {ToolOutput("ldd","Map","The drain directions")},ldd_tool(false));
    Add("Ldd4","Drain directions, 4 neighbours",cat_net,"As Ldd, but only to the 4 sides (codes 2, 4, 6, 8 and 5): the network of grid based flow models.",
        {"ldd4","d4","drain","direction"},
        {ParamData("dem","The elevation model","Map"),ParamBool("fill","Fill depressions first",true)},
        {ToolOutput("ldd","Map","The drain directions")},ldd_tool(true));

    Add("LddInf","Flow network (4 gradients)",cat_net,"The flow network FastFlood uses: from the monotonic elevation, for every cell the fraction of its water that goes to each of the 4 sides (left, right, up, down; signed like the gradient). Water spreads over several neighbours, as in D-infinity. AccufluxInf accumulates over it.",
        {"dinf","d-infinity","multiple flow","gradient","network","fractions"},
        {ParamData("dem","The elevation model","Map")},
        {ToolOutput("frac_left","Map","Fraction to the left (x-)"),ToolOutput("frac_right","Map","Fraction to the right (x+)"),ToolOutput("frac_up","Map","Fraction up (y-)"),ToolOutput("frac_down","Map","Fraction down (y+)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = Need(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::vector<GeoMapf *> n = GetDInfiniteNetwork(dem,0.0f,0);
            const char * names[4] = {"frac_left","frac_right","frac_up","frac_down"};
            for(int i = 0; i < 4; i++) ctx.Output(n[(size_t)(i)],names[i],std::string("Flow fraction ") + names[i],"LddInf");
            return true;
        });

    Add("AccufluxInf","Flow accumulation (4 gradients)",cat_acc,"Accumulates a material (rain, 1 for the number of cells) downstream over the flow network of FastFlood (LddInf): water divides over the lower sides in proportion to the slope. Smoother than a single direction network.",
        {"accuflux","accumulation","flow accumulation","upstream","dinf"},
        {ParamData("dem","The elevation model","Map"),ParamData("material","The amount per cell to accumulate (for example 1, or the rain)","Map")},
        {ToolOutput("accuflux","Map","The accumulated material")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = Need(ctx,"dem","elevation model");
            GeoMapf * mat = dem != nullptr? Need(ctx,"material","material") : nullptr;
            if(dem == nullptr || mat == nullptr) return false;
            if(mat->nrRows() != dem->nrRows() || mat->nrCols() != dem->nrCols())
            {
                ctx.error = "AccufluxInf: the elevation and the material need the same number of rows and columns";
                return false;
            }
            ctx.Progress(0.1,"Network");
            std::vector<GeoMapf *> n = GetDInfiniteNetwork(dem,0.0f,0);
            ctx.Progress(0.4,"Accumulating");
            GeoMapf * q = SpreadFlowMD2(mat,n[0],n[1],n[2],n[3],0);
            for(GeoMapf * m : n) delete m;
            ctx.Output(q,"accuflux","Accumulated material","AccufluxInf");
            return true;
        });

    Add("Accuflux","Flow accumulation (Ldd)",cat_acc,"The sum of a material over every cell upstream along a drain direction map, the cell itself included (with a material of 1: the number of upstream cells).",
        {"accuflux","accumulation","upstream","flow"},
        {ParamData("ldd","The drain directions (Ldd)","Map"),ParamData("material","The amount per cell to accumulate","Map")},
        {ToolOutput("accuflux","Map","The accumulated material")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            GeoMapf * mat = ldd != nullptr? Need(ctx,"material","material") : nullptr;
            if(ldd == nullptr || mat == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t & l){ res = fhhydro::Accuflux(ldd,mat,&l); })) return false;
            ctx.Output(res,"accuflux","Accumulated material","Accuflux");
            return true;
        });

    Add("UpstreamArea","Upstream area",cat_acc,"The area (m²) that drains through every cell along a drain direction map, the cell included. Streams are where it is large.",
        {"upstream area","contributing area","catchment area","drainage area"},
        {ParamData("ldd","The drain directions (Ldd)","Map")},
        {ToolOutput("area","Map","Upstream area (m²)")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            if(ldd == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t & l){ res = fhhydro::UpstreamArea(ldd,&l); })) return false;
            ctx.Output(res,"area","Upstream area (m²)","UpstreamArea");
            return true;
        });

    Add("LddPit","Pits and outlets",cat_net,"The pits of a drain direction map (cells that drain nowhere, and cells that drain off the grid) numbered 1, 2, ...; 0 elsewhere.",
        {"pit","outlet","sink"},
        {ParamData("ldd","The drain directions (Ldd)","Map")},
        {ToolOutput("pits","Map","The pits, numbered")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            if(ldd == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t &){ res = fhhydro::Pit(ldd); })) return false;
            ctx.Output(res,"pits","Pits and outlets","LddPit");
            return true;
        });

    Add("Catchment","Catchments of points",cat_area,"The area that drains to each point: every cell gets the value of the first point (a cell that is not 0) downstream of it, 0 when it reaches none. Points upstream of another point make their own catchment within it.",
        {"catchment","watershed","basin","outlet","drainage"},
        {ParamData("ldd","The drain directions (Ldd)","Map"),ParamData("points","The outlets: a map with an id (not 0) at each outlet","Map")},
        {ToolOutput("catchment","Map","The catchments, by the id of their outlet")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            GeoMapf * pts = ldd != nullptr? Need(ctx,"points","outlets") : nullptr;
            if(ldd == nullptr || pts == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t & l){ res = fhhydro::Catchment(ldd,pts,&l); })) return false;
            ctx.Output(res,"catchment","Catchments","Catchment");
            return true;
        });

    Add("Subcatchments","All catchments",cat_area,"The catchment of every pit and outlet of a drain direction map, numbered as by LddPit.",
        {"subcatchments","catchments","watersheds","basins"},
        {ParamData("ldd","The drain directions (Ldd)","Map")},
        {ToolOutput("catchments","Map","The catchments")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            if(ldd == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t & l){ res = fhhydro::Subcatchments(ldd,&l); })) return false;
            ctx.Output(res,"catchments","Catchments","Subcatchments");
            return true;
        });

    Add("LddStreamOrder","Stream order",cat_net,"The Strahler order of a drain direction map: 1 at the sources, one higher where two streams of the same order meet.",
        {"strahler","stream order","order","network"},
        {ParamData("ldd","The drain directions (Ldd)","Map")},
        {ToolOutput("order","Map","The Strahler order")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            if(ldd == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t & l){ res = fhhydro::StreamOrder(ldd,&l); })) return false;
            ctx.Output(res,"order","Strahler stream order","LddStreamOrder");
            return true;
        });

    Add("LddDistance","Flow length",cat_net,"The distance (m) along the drain directions from every cell to its outlet.",
        {"flow length","distance","travel","outlet"},
        {ParamData("ldd","The drain directions (Ldd)","Map")},
        {ToolOutput("length","Map","The flow length to the outlet (m)")},
        [](ToolContext & ctx)
        {
            GeoMapf * ldd = Need(ctx,"ldd","drain direction map");
            if(ldd == nullptr) return false;
            GeoMapf * res = nullptr;
            if(!Guard(ctx,[&](size_t & l){ res = fhhydro::FlowLength(ldd,&l); })) return false;
            ctx.Output(res,"length","Flow length (m)","LddDistance");
            return true;
        });

    Add("Spread","Cost distance (spread)","Hydrology/Spreading","The least cost to reach every cell from the source cells (a value that is not 0), moving to the 8 neighbours with the friction (cost per meter; missing friction is a barrier). With a friction of 1 it is the distance in meters around barriers.",
        {"spread","cost distance","friction","distance","travel time"},
        {ParamData("points","The sources (cells that are not 0)","Map"),ParamData("friction","The cost per meter of every cell","Map"),ParamNumber("start","The cost at the sources",0.0)},
        {ToolOutput("cost","Map","The accumulated cost")},
        [](ToolContext & ctx)
        {
            GeoMapf * pts = Need(ctx,"points","sources");
            GeoMapf * fr = pts != nullptr? Need(ctx,"friction","friction") : nullptr;
            if(pts == nullptr || fr == nullptr) return false;
            GeoMapf * res = nullptr;
            double start = ctx.args.GetNumber("start",0.0);
            if(!Guard(ctx,[&](size_t &){ res = fhhydro::Spread(pts,fr,start); })) return false;
            ctx.Output(res,"cost","Cost distance","Spread");
            return true;
        });
    (void)(cat_terrain);
}
