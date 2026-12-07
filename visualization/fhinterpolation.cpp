// The registration of the tools of fhinterpolation.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhinterpolation.h"

void FHRegisterInterpolationTools()
{
    auto add = [](ToolInfo t, std::function<bool(ToolContext &)> run)
    {
        if(GetToolRegistry().Find(t.id) != nullptr) return;
        t.origin = "C++";
        t.run = [run](ToolContext & ctx) -> bool
        {
            try
            {
                return run(ctx);
            }catch(const std::exception & e)
            {
                ctx.error = e.what();
            }catch(...)
            {
                ctx.error = "The interpolation failed";
            }
            return false;
        };
        GetToolRegistry().Register(t);
    };

    {
        ToolInfo t;
        t.id = "Interpolate";
        t.name = "Interpolate values";
        t.category = "Data/Interpolation";
        t.description = "Values at points, along lines or in some cells of a grid, interpolated to every cell of a grid. "
                        "Input: shapes (points, lines or polygon edges, the value an attribute; lines are sampled every half cell), "
                        "or a grid in which ONLY the cells with a value are data: every other cell must be missing value (a 0 is a value, not a gap). "
                        "The output grid is the grid of the reference map, or the input grid. Methods: inverse distance (the points within a search radius, "
                        "at most a number of them: quick), nearest, linear (on a triangulation of the points, nothing outside them) and moving average.";
        t.keywords = {"interpolate","interpolation","idw","inverse distance","nearest","linear","tin","triangulation","gridding","points to raster","kriging"};
        t.params.push_back(ParamData("points","Points or lines with the values (or leave empty and give a grid)","Shapes",true));
        ToolParam at = ParamText("attribute","The attribute with the values (for points or lines)","value");
        t.params.push_back(at);
        t.params.push_back(ParamData("grid","A grid with values in some cells and missing value in all others (instead of points)","Map",true));
        t.params.push_back(ParamData("reference","The grid of the output (its extent, cells and projection); empty: the input grid","Map",true));
        t.params.push_back(ParamChoice("method","Inverse distance (weights 1/distance^power), nearest, linear (triangulation) or moving average",{"inverse distance","nearest","linear","moving average"},"inverse distance"));
        t.params.push_back(ParamNumber("power","Inverse distance: the power of the distance (2 is usual; larger: more local)",2.0,0.1,10.0));
        ToolParam rad = ParamNumber("radius","Search radius in cells (inverse distance, nearest, moving average; 0: everywhere, slow for many points)",50.0,0.0,1e6,"cells");
        t.params.push_back(rad);
        ToolParam mp = ParamInteger("max_points","Inverse distance: at most this many nearest points",24,1,10000);
        mp.advanced = true;
        t.params.push_back(mp);
        t.outputs.push_back(ToolOutput("interpolated","Map","The interpolated values"));
        add(t,[](ToolContext & ctx) -> bool
        {
            ShapeFile * sf = ctx.args.GetData<ShapeFile>("points");
            GeoMapf * grid = ctx.args.GetData<GeoMapf>("grid");
            GeoMapf * ref = ctx.args.GetData<GeoMapf>("reference");
            if(ref == nullptr) ref = grid;
            if(ref == nullptr)
            {
                ctx.error = "No output grid: give a reference map (or a grid with the values)";
                return false;
            }
            std::vector<double> x, y, z;
            if(sf != nullptr)
            {
                if(!fhinterp::PointsOfShapes(sf,ref,ctx.args.GetText("attribute","value"),x,y,z,ctx.error)) return false;
            }else if(grid != nullptr)
            {
                fhinterp::PointsOfGrid(grid,x,y,z);
                if(z.empty())
                {
                    ctx.error = "The grid has no cells with a value";
                    return false;
                }
                if(z.size() > (size_t)(grid->nrRows()) * grid->nrCols()/2)
                {
                    ctx.Log("Warning: more than half of the cells of the grid have a value. Only the cells with data should have one: all others must be missing value (a 0 is a value)");
                }
            }else
            {
                ctx.error = "No values: give points or lines with an attribute, or a grid";
                return false;
            }
            double cell = std::min(std::fabs(ref->cellSizeX()),std::fabs(ref->cellSizeY()));
            double rad = std::max(0.0,ctx.args.GetNumber("radius",50.0)) * cell;
            std::string m = ctx.args.GetText("method","inverse distance");
            char buf[256];
            std::string algo;
            if(m == "nearest")
            {
                std::snprintf(buf,sizeof(buf),"nearest:radius1=%.10g:radius2=%.10g:nodata=-1e30",rad,rad);
                algo = buf;
            }else if(m == "linear")
            {
                algo = "linear:radius=-1:nodata=-1e30";
            }else if(m == "moving average")
            {
                std::snprintf(buf,sizeof(buf),"average:radius1=%.10g:radius2=%.10g:min_points=1:nodata=-1e30",rad > 0.0? rad : 10.0 * cell,rad > 0.0? rad : 10.0 * cell);
                algo = buf;
            }else
            {
                if(rad > 0.0)
                {
                    std::snprintf(buf,sizeof(buf),"invdistnn:power=%.10g:radius=%.10g:max_points=%d:min_points=1:nodata=-1e30",ctx.args.GetNumber("power",2.0),rad,(int)(ctx.args.GetNumber("max_points",24)));
                }else
                {
                    std::snprintf(buf,sizeof(buf),"invdist:power=%.10g:nodata=-1e30",ctx.args.GetNumber("power",2.0));
                }
                algo = buf;
            }
            ctx.Progress(0.1,"Interpolating " + std::to_string(z.size()) + " points (" + m + ")");
            GeoMapf * res = fhinterp::GridPoints(ref,x,y,z,algo,ctx.error);
            if(res == nullptr) return false;
            ctx.Output(res,"interpolated","Interpolated (" + m + ", " + std::to_string(z.size()) + " points)","Interpolate");
            return true;
        });
    }

    {
        ToolInfo t;
        t.id = "FillMissing";
        t.name = "Fill missing values";
        t.category = "Data/Interpolation";
        t.description = "The missing values (gaps) of a map filled from the values around them, from the edges of the gaps inward (GDAL fill nodata: inverse distance from the edges, then smoothing). Gaps wider than the search distance stay missing.";
        t.keywords = {"fill","gaps","missing","nodata","void","holes","fillnodata","interpolate"};
        t.params.push_back(ParamData("map","The map with missing values","Map"));
        t.params.push_back(ParamNumber("distance","The farthest a value is searched for (cells)",100.0,1.0,1e6,"cells"));
        t.params.push_back(ParamInteger("smoothing","Smoothing passes over the filled cells",0,0,100));
        t.outputs.push_back(ToolOutput("filled","Map","The map with the gaps filled"));
        add(t,[](ToolContext & ctx) -> bool
        {
            GeoMapf * m = ctx.args.GetData<GeoMapf>("map");
            if(m == nullptr)
            {
                ctx.error = "No map";
                return false;
            }
            GeoMapf * res = fhinterp::FillNodata(m,ctx.args.GetNumber("distance",100.0),(int)(ctx.args.GetNumber("smoothing",0)),ctx.error);
            if(res == nullptr) return false;
            ctx.Output(res,"filled","Missing values filled","FillMissing");
            return true;
        });
    }

    {
        ToolInfo t;
        t.id = "FillMissingConstant";
        t.name = "Fill missing values with a value";
        t.category = "Data/Interpolation";
        t.description = "Every missing value of a map set to one value (for example 0 where there is no data).";
        t.keywords = {"fill","missing","nodata","constant","cover","replace","mv"};
        t.params.push_back(ParamData("map","The map with missing values","Map"));
        t.params.push_back(ParamNumber("value","The value for the missing cells",0.0,-1e30,1e30));
        t.outputs.push_back(ToolOutput("filled","Map","The map with the missing values set"));
        add(t,[](ToolContext & ctx) -> bool
        {
            GeoMapf * m = ctx.args.GetData<GeoMapf>("map");
            if(m == nullptr)
            {
                ctx.error = "No map";
                return false;
            }
            float v = (float)(ctx.args.GetNumber("value",0.0));
            GeoMapf * res = m->GetCopy();
            size_t n = 0;
            for(int r = 0; r < res->nrRows(); r++)
            {
                for(int c = 0; c < res->nrCols(); c++)
                {
                    float & x = res->data[r][c];
                    if(pcr::isMV(x) || !std::isfinite(x)) { x = v; n++; }
                }
            }
            ctx.Log(std::to_string(n) + " missing values set");
            ctx.Output(res,"filled","Missing values set to " + std::to_string(v),"FillMissingConstant");
            return true;
        });
    }
}
