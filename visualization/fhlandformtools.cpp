// The registration of the tools of fhlandformtools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhlandformtools.h"

void FHRegisterLandformTools()
{
    using namespace fhgis;
    const std::string cat = "Terrain/Landforms";
    Add("Geomorphons","Landforms (geomorphons)",cat,"The landform of every cell (Jasiewicz and Stepinski 2013; as r.geomorphon): 1 flat, 2 peak, 3 ridge, 4 shoulder, 5 spur, 6 slope, 7 hollow, 8 footslope, 9 valley, 10 pit. From the highest and lowest lines of sight in 8 directions within the radius: a direction is higher or lower when its angle is more than the flat angle. The radius sets the scale of the landforms.",
        {"geomorphons","landforms","ridge","valley","peak","pit","r.geomorphon","classification"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("radius","Search radius (m)",500.0,1.0,1e7,"m"),ParamNumber("flat","Angle below which the terrain is level (degrees)",1.0,0.0,45.0),ParamInteger("skip","Nearest cells left out (noise)",0,0,1000)},
        {ToolOutput("geomorphons","Map","Landforms (1 to 10)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            GeoMapf * g = fhland::Geomorphons(dem,ctx.args.GetNumber("radius",500.0),ctx.args.GetNumber("flat",1.0),(int)(ctx.args.GetNumber("skip",0)));
            SetClassNames(ctx.Output(g,"geomorphons","Landforms (geomorphons)","Geomorphons"),fhland::GeomorphonNames());
            return true;
        });
    Add("TerrainParameters","Terrain parameters at a scale",cat,"A quadratic surface fitted over a window of any size (Wood 1996; as r.param.scale) gives the terrain at the scale of the window: slope (degrees), aspect (degrees from the north), curvatures (1/m, convex positive: profile, plan, longitudinal, cross, minimum, maximum) and the features 1 planar, 2 pit, 3 channel, 4 pass, 5 ridge, 6 peak.",
        {"r.param.scale","curvature","morphometry","features","ridge","channel","pass","scale"},
        {ParamData("dem","The elevation model","Map"),ParamInteger("size","Window (cells, odd)",9,3,999),ParamText("parameters","Maps to make (slope, aspect, profile, plan, longitudinal, cross, minimum, maximum, elevation, features)","features,slope,profile,plan"),
         ParamNumber("exponent","Weight 1 / distance^exponent (0: equal weights)",0.0,0.0,4.0),ParamNumber("slope_tolerance","Slopes below this are level for the features (degrees)",1.0,0.0,90.0),ParamNumber("curvature_tolerance","Curvatures below this are flat for the features (1/m)",0.0001,0.0,10.0)},
        {ToolOutput("parameters","Map","The first parameter (all as outputs)")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            std::vector<std::string> ps;
            std::string cur;
            for(char ch : ctx.args.GetText("parameters","features") + ",") { if(ch == ',' || ch == ';' || ch == ' ') { if(!cur.empty()) ps.push_back(cur); cur.clear(); } else cur += (char)(std::tolower((unsigned char)(ch))); }
            static const std::vector<std::string> known = {"slope","aspect","profile","plan","longitudinal","cross","minimum","maximum","elevation","features"};
            for(const std::string & p : ps) if(std::find(known.begin(),known.end(),p) == known.end()) { ctx.error = "Unknown parameter " + p; return false; }
            if(ps.empty()) { ctx.error = "No parameters"; return false; }
            fhland::Quadric q = fhland::FitQuadric(dem,(int)(ctx.args.GetNumber("size",9)) | 1,ctx.args.GetNumber("exponent",0.0),ps,ctx.args.GetNumber("slope_tolerance",1.0),ctx.args.GetNumber("curvature_tolerance",0.0001));
            for(size_t i = 0; i < q.maps.size(); i++)
            {
                auto it = ctx.Output(q.maps[i],q.names[i],"Terrain parameter " + q.names[i],"TerrainParameters");
                if(q.names[i] == "features") SetClassNames(it,fhland::FeatureNames());
            }
            return true;
        });
    Add("WindowStatistics","Window statistics",cat,"A statistic of the cells in a moving window around every cell (as r.neighbors): average, median, mode, minimum, maximum, range, stddev, variance, sum, count, diversity (number of different values), interspersion (percent of the cells that differ from the middle cell), quart1, quart3, perc90 or a percentile. Square or circular windows, equal or Gaussian weights.",
        {"r.neighbors","moving window","focal","median","mode","percentile","diversity","filter"},
        {ParamData("map","The map","Map"),ParamChoice("method","The statistic",{"average","median","mode","minimum","maximum","range","stddev","variance","sum","count","diversity","interspersion","quart1","quart3","perc90","percentile"},"average"),
         ParamInteger("size","Window (cells, odd)",3,1,999),ParamChoice("shape","Shape of the window",{"square","circle"},"square"),ParamChoice("weights","Weights",{"none","gaussian"},"none"),ParamNumber("sigma","Sigma of the Gaussian (cells)",1.0,0.01,1000.0),ParamNumber("percentile","The percentile (method percentile)",50.0,0.0,100.0)},
        {ToolOutput("statistic","Map","The statistic")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            ctx.Output(fhland::WindowStatistics(m,ctx.args.GetText("method","average"),(int)(ctx.args.GetNumber("size",3)) | 1,ctx.args.GetText("shape","square"),ctx.args.GetText("weights","none"),ctx.args.GetNumber("sigma",1.0),ctx.args.GetNumber("percentile",50.0)),"statistic","Window " + ctx.args.GetText("method","average"),"WindowStatistics");
            return true;
        });
    Add("Texture","Texture (Haralick)",cat,"The texture of the grey levels in a window (Haralick 1973; as r.texture), from the co-occurrence of levels at a distance: asm (uniformity), contrast, correlation, variance, homogeneity, entropy, dissimilarity, mean, sum_average, difference_variance. Good predictors for classification of images and terrain.",
        {"r.texture","haralick","glcm","texture","contrast","entropy","classification","features"},
        {ParamData("map","The map (an image band or the terrain)","Map"),ParamChoice("measure","The measure",{"contrast","asm","correlation","variance","homogeneity","entropy","dissimilarity","mean","sum_average","difference_variance"},"contrast"),
         ParamInteger("size","Window (cells, odd)",7,3,99),ParamInteger("distance","Distance of the pairs (cells)",1,1,50),ParamInteger("levels","Grey levels",32,2,256),ParamChoice("direction","Direction of the pairs",{"all","0","45","90","135"},"all")},
        {ToolOutput("texture","Map","The texture")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            ctx.Output(fhland::Texture(m,ctx.args.GetText("measure","contrast"),(int)(ctx.args.GetNumber("size",7)) | 1,(int)(ctx.args.GetNumber("distance",1)),(int)(ctx.args.GetNumber("levels",32)),ctx.args.GetText("direction","all")),"texture","Texture " + ctx.args.GetText("measure","contrast"),"Texture");
            return true;
        });
}
