// The registration of the tools of fhterraininpaint.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhterraininpaint.h"

void FHRegisterTerrainInpaintTools()
{
    using namespace fhgis;
    Add("InpaintTerrain","Fill gaps in elevation (hydrologically consistent)","Interpolation","Fills the gaps of an elevation model (missing cells, or where a mask is not 0) with the texture of the terrain around them (PatchMatch, as InpaintPatches), on a surface that drains: the slopes around a gap continue into it, channels that run into a gap are carried on through it with a falling bed, and no new depressions are made (every cell of a gap has a way down to its edge; hills and ridges stay, hollows that would hold water are raised to where they spill). The known cells stay as they are. Outputs: the filled elevation, how much cells were raised to drain, and the carved channels.",
        {"inpaint","fill","gaps","voids","dem","elevation","hydrological","depressions","channels","patchmatch","texture","no data","srtm voids"},
        {ParamData("dem","The elevation model","Map"),ParamData("mask","Cells to fill where not 0 (empty: the missing cells)","Map",true),
         ParamNumber("texture","How much of the texture of the terrain (0: only the smooth drained surface; 1: as around the gap)",1.0,0.0,3.0),
         ParamInteger("patch","Size of the patches of the texture (cells, odd)",7,3,31),
         ParamInteger("smooth","Radius of the smooth form of the terrain (cells; 0: twice the patch)",0,0,500),
         ParamBool("channels","Carry the channels that run into a gap on through it",true),
         ShownIf(ParamNumber("channel_cells","Channels: the cells that flow through a cell (0: 1 % of the map, at least 50)",0.0,0.0,1e12,"cells"),"channels=true"),
         ShownIf(ParamInteger("channel_width","Channels: cells on each side of the bed that are lowered with it",1,0,20),"channels=true"),
         ParamNumber("tolerance","Pits not deeper than this are left (units of the heights; 0: none)",0.0,0.0,1e6),
         ParamNumber("epsilon","The least fall from cell to cell in a gap (units of the heights)",1e-4,0.0,10.0),
         ParamInteger("iterations","Iterations of PatchMatch",5,1,50),ParamInteger("levels","Levels of the pyramid of PatchMatch",4,1,10),
         ParamInteger("seed","Seed of the random numbers",1,1,1000000)},
        {ToolOutput("filled","Map","The elevation with the gaps filled"),ToolOutput("raised","Map","How much cells of the gaps were raised so they drain"),
         ToolOutput("channels","Map","The cells of the channels carried through the gaps (1)")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"dem","elevation model");
            if(m == nullptr) return false;
            GeoMapf * mk = ctx.args.GetData<GeoMapf>("mask");
            if(mk && !SameGrid(mk,m)) { ctx.error = "The mask needs the grid of the elevation"; return false; }
            fhfilt::Grid z = fhfilt::FromMap(m);
            std::vector<char> gap(z.N(),0);
            for(int r = 0; r < z.h; r++) for(int c = 0; c < z.w; c++)
            {
                size_t i = (size_t)(r) * z.w + c;
                bool masked = mk && !IsMV(mk->data[r][c]) && mk->data[r][c] != 0;
                gap[i] = std::isnan(z.v[i]) || masked;
            }
            fhti::Settings s;
            s.patch = (int)(ctx.args.GetNumber("patch",7)) | 1;
            s.iterations = (int)(ctx.args.GetNumber("iterations",5));
            s.levels = (int)(ctx.args.GetNumber("levels",4));
            s.seed = (unsigned)(ctx.args.GetNumber("seed",1));
            s.texture = ctx.args.GetNumber("texture",1.0);
            s.smooth = (int)(ctx.args.GetNumber("smooth",0));
            s.channels = ctx.args.GetBool("channels",true);
            s.channel_cells = ctx.args.GetNumber("channel_cells",0.0);
            s.channel_width = (int)(ctx.args.GetNumber("channel_width",1));
            s.tolerance = ctx.args.GetNumber("tolerance",0.0);
            s.eps = ctx.args.GetNumber("epsilon",1e-4);
            fhti::Result res;
            std::string err;
            if(!fhti::Fill(z,gap,s,res,err)) { ctx.error = err; return false; }
            GeoMapf * o = m->GetCopy();
            GeoMapf * ra = NewMV(m), * ch = NewMV(m);
            for(int r = 0; r < z.h; r++) for(int c = 0; c < z.w; c++)
            {
                size_t i = (size_t)(r) * z.w + c;
                if(!gap[i]) continue;
                if(std::isfinite(z.v[i])) o->data[r][c] = z.v[i];
                ra->data[r][c] = res.raise.empty()? 0.0f : res.raise[i];
                if(!res.channel.empty() && res.channel[i]) ch->data[r][c] = 1.0f;
            }
            ctx.Log(std::to_string(res.filled) + " cells filled, " + std::to_string(res.raised) + " raised so they drain, " + std::to_string(res.channels) + " channels carried through the gaps");
            ctx.result_text = std::to_string(res.filled) + " cells filled";
            ctx.Output(o,"filled","Elevation, gaps filled (drained)","InpaintTerrain");
            ctx.Output(ra,"raised","Raised to drain","InpaintTerrain");
            ctx.Output(ch,"channels","Channels through the gaps","InpaintTerrain");
            return true;
        });
}
