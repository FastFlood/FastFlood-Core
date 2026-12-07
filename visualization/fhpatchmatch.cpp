// The registration of the tools of fhpatchmatch.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhpatchmatch.h"

void FHRegisterPatchMatchTools()
{
    using namespace fhgis;
    Add("InpaintPatches","Fill gaps with texture (PatchMatch)","Interpolation","Fills missing cells (and the cells where a mask is not 0) with texture copied from the rest of the map: patches around the gap are matched to similar patches elsewhere (PatchMatch) and vote for the cells of the gap, from a coarse to a fine scale. Roads, field patterns and rivers continue into a gap instead of being blurred (as by Inpaint). For gaps of images (clouds, stripes of a sensor), not for values that must be interpolated physically (use Interpolate or Inpaint).",
        {"inpaint","patchmatch","gap filling","texture synthesis","clouds","holes","fill","exemplar"},
        {ParamData("map","The map","Map"),ParamData("mask","Cells to fill where not 0 (empty: the missing cells)","Map",true),ParamInteger("patch","Size of the patches (cells, odd)",7,3,31),
         ParamInteger("iterations","Iterations of PatchMatch",5,1,50),ParamInteger("levels","Levels of the pyramid",4,1,10),ParamInteger("seed","Seed of the random numbers",1,1,1000000)},
        {ToolOutput("filled","Map","The map with the gaps filled")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            GeoMapf * mk = ctx.args.GetData<GeoMapf>("mask");
            if(mk && !SameGrid(mk,m)) { ctx.error = "The mask needs the grid of the map"; return false; }
            fhpm::Image img;
            img.w = m->nrCols(); img.h = m->nrRows();
            img.v.resize((size_t)(img.w) * img.h);
            std::vector<char> hole(img.v.size(),0);
            for(int r = 0; r < img.h; r++) for(int c = 0; c < img.w; c++)
            {
                float v = m->data[r][c];
                size_t i = (size_t)(r) * img.w + c;
                bool masked = mk && !IsMV(mk->data[r][c]) && mk->data[r][c] != 0;
                hole[i] = IsMV(v) || !std::isfinite(v) || masked;
                img.v[i] = hole[i]? NAN : v;
            }
            std::string err;
            int ps = (int)(ctx.args.GetNumber("patch",7)) | 1;
            if(!fhpm::Inpaint(img,hole,ps / 2,(int)(ctx.args.GetNumber("iterations",5)),(int)(ctx.args.GetNumber("levels",4)),(unsigned)(ctx.args.GetNumber("seed",1)),err)) { ctx.error = err; return false; }
            GeoMapf * o = m->GetCopy();
            size_t filled = 0;
            for(int r = 0; r < img.h; r++) for(int c = 0; c < img.w; c++)
            {
                size_t i = (size_t)(r) * img.w + c;
                if(hole[i] && std::isfinite(img.v[i])) { o->data[r][c] = img.v[i]; filled++; }
            }
            ctx.result_text = std::to_string(filled) + " cells filled";
            ctx.Output(o,"filled","Filled with texture","InpaintPatches");
            return true;
        });

    Add("PatchDisplacement","Displacement between images (PatchMatch)","Imagery","The shift of every cell from a first image to a second (before and after): the motion of a landslide, a glacier or a dune, or the offset of two images. For every cell the patch around it in the first image is matched to the most similar patch in the second within max_shift cells (PatchMatch, zero mean normalized patches, so changes of light do not count). Outputs: dx and dy (units of the coordinates; east and north positive), the magnitude, and the similarity of the match (1: identical, 0: none; low values are not reliable).",
        {"displacement","motion","offset","landslide","glacier","optical flow","feature tracking","cosi-corr","patchmatch","correlation"},
        {ParamData("before","The first image","Map"),ParamData("after","The second image (same grid)","Map"),ParamInteger("patch","Size of the patches (cells, odd)",9,3,63),
         ParamInteger("max_shift","Largest shift (cells)",20,1,1000),ParamInteger("iterations","Iterations of PatchMatch",6,1,50),ParamInteger("seed","Seed of the random numbers",1,1,1000000)},
        {ToolOutput("dx","Map","Shift east"),ToolOutput("dy","Map","Shift north"),ToolOutput("magnitude","Map","Size of the shift"),ToolOutput("similarity","Map","Similarity of the match (0 to 1)")},
        [](ToolContext & ctx)
        {
            GeoMapf * a = NeedMap(ctx,"before","first image");
            GeoMapf * b = a? NeedMap(ctx,"after","second image") : nullptr;
            if(b == nullptr) return false;
            if(!SameGrid(a,b)) { ctx.error = "The images need the same grid"; return false; }
            auto image = [](const GeoMapf * m)
            {
                fhpm::Image i;
                i.w = m->nrCols(); i.h = m->nrRows();
                i.v.resize((size_t)(i.w) * i.h);
                for(int r = 0; r < i.h; r++) for(int c = 0; c < i.w; c++) { float v = m->data[r][c]; i.v[(size_t)(r) * i.w + c] = IsMV(v)? NAN : v; }
                return i;
            };
            fhpm::Image A = image(a), B = image(b);
            int r = ((int)(ctx.args.GetNumber("patch",9)) | 1) / 2, ms = (int)(ctx.args.GetNumber("max_shift",20));
            unsigned seed = (unsigned)(ctx.args.GetNumber("seed",1));
            fhpm::Field f = fhpm::Init(A,B,r,seed,ms,nullptr);
            for(size_t i = 0; i < f.cost.size(); i++) f.cost[i] = fhpm::Cost(A,(int)(i % A.w),(int)(i / A.w),B,f.bx[i],f.by[i],r,nullptr,nullptr,1e30f,true);
            fhpm::Match(A,B,f,r,(int)(ctx.args.GetNumber("iterations",6)),seed,nullptr,nullptr,true,ms);
            GeoMapf * dx = NewMV(a), * dy = NewMV(a), * mg = NewMV(a), * sm = NewMV(a);
            for(int y = 0; y < A.h; y++) for(int x = 0; x < A.w; x++)
            {
                size_t i = (size_t)(y) * A.w + x;
                if(!std::isfinite(f.cost[i]) || !std::isfinite(A.v[i])) continue;
                double ex = (f.bx[i] - x) * a->cellSizeX(), ny = (f.by[i] - y) * a->cellSizeY();
                dx->data[y][x] = (float)(ex);
                dy->data[y][x] = (float)(ny);
                mg->data[y][x] = (float)(std::hypot(ex,ny));
                sm->data[y][x] = (float)(std::max(0.0,1.0 - f.cost[i]));
            }
            ctx.Output(dx,"dx","Shift east","PatchDisplacement");
            ctx.Output(dy,"dy","Shift north","PatchDisplacement");
            ctx.Output(mg,"magnitude","Size of the shift","PatchDisplacement");
            ctx.Output(sm,"similarity","Similarity of the match","PatchDisplacement");
            return true;
        });
}
