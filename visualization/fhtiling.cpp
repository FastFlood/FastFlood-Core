// The registration of the tools of fhtiling.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhtiling.h"

void FHRegisterTiledRunTool()
{
    if(GetToolRegistry().Find("TiledRun") != nullptr)
    {
        return;
    }
    ToolInfo t;
    t.id = "TiledRun";
    t.name = "Tiled run";
    t.category = "Tools/Tiling";
    t.description = "Runs a model or a map function on overlapping tiles of a large area and blends the results of the tiles into one map per output, written as cloud optimized geotiffs (single grid, or two staggered grids A and B).";
    t.keywords = {"tile","tiles","tiled","mosaic","blend","large area","cog"};
    t.origin = "C++";
    t.script_function = false;
    t.params.push_back(ParamText("tool","The id of the tool to run tiled (for example AutoHazardFlood)"));
    t.params.push_back(ParamText("arguments","The arguments of the tool (name=value; name=value)",""));
    t.params.push_back(ParamText("tiling","The tiling (for example ab; size=25; overlap=0.1; blend=smooth; combine=max)","ab"));
    t.outputs.push_back(ToolOutput("result","Map","The blended maps"));
    t.run = [](ToolContext & ctx) -> bool
    {
        std::string id = ctx.args.GetText("tool","");
        const ToolInfo * info = GetToolRegistry().Find(id);
        if(info == nullptr)
        {
            ctx.error = "No tool " + id;
            return false;
        }
        FHTiling tl;
        std::string err;
        if(!FHTiling::Parse(ctx.args.GetText("tiling","ab"),tl,err))
        {
            ctx.error = err;
            return false;
        }
        //the arguments of the tool
        ToolContext inner;
        if(ctx.args.Has("arguments"))
        {
            ScriptParseToolArgs(ctx.args.GetText("arguments",""),inner.args);
        }
        for(const auto & kv : ctx.args.All())
        {
            if(kv.first != "tool" && kv.first != "tiling" && kv.first != "arguments")
            {
                inner.args.Set(kv.first,kv.second);
            }
        }
        //areas as text: four numbers
        for(const ToolParam & p : info->params)
        {
            if(p.type == ParamType::Region && inner.args.Has(p.name))
            {
                double ulx, uly, brx, bry;
                if(CLIRegionFromArgs(inner.args,p.name,ulx,uly,brx,bry))
                {
                    inner.args.Set(p.name,BoundingBox(ulx,brx,bry,uly));
                }
            }
        }
        info->ApplyDefaults(inner.args);
        std::string verr = info->Validate(inner.args);
        if(!verr.empty())
        {
            ctx.error = verr;
            return false;
        }
        FHTiledResult res;
        bool ok = FHRunToolTiled(*info,inner.args,ctx,tl,res);
        if(ok)
        {
            ctx.result_text = res.folder;
        }
        return ok;
    };
    GetToolRegistry().Register(t);
}
