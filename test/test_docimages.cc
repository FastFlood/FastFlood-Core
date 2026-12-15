// pictures for the documentation: every function of the scripting language that makes maps or shapes (the tools, and
// the script functions with maps and shapes) is called by an example script on the example data (data/examples/data,
// a synthetic valley); the example must run, and its inputs and results are drawn side by side.
//  - the pictures: test_output/doc_images/images/<function>.png, the examples and pictures: doc_images.json next to it
//  - tools/docs/import_doc_images.mjs copies them into data/docs/images and data/docs/functions.json, so the help
//    shows the example with its picture
//  - FH_DOC_IMAGES=name,name only runs these functions (for a quick look)
//  - FH_DOC_RANGE=from:to only the functions with these numbers in the list of tools (to run all of them in parts)
#include <gtest/gtest.h>
#include <map>
#include <set>
#include <regex>
#include <mutex>
#include <atomic>
#include <chrono>
#include "test_helpers.h"
#include "docimage.h"
#include "json/json.hpp"
#include "scripting/scriptmanager.h"
#include "io/iogdalshape.h"
#include "visualization/fhterrainanalysis.h"
#include "visualization/fhhydrotools.h"
#include "visualization/fhinterpolation.h"
#include "visualization/fhstatstools.h"
#include "visualization/fhchartdata.h"
#include "visualization/fhgistools.h"
#include "visualization/fhgisanalysis.h"
#include "visualization/fhnetwork.h"
#include "visualization/fhvisibility.h"
#include "visualization/fhreclass.h"
#include "visualization/fhdemcondition.h"
#include "visualization/fhterraintools.h"
#include "visualization/fhrivertools.h"
#include "visualization/fhmodelpieces.h"

namespace
{

std::string ExampleData() { return (std::filesystem::path(FH_TEST_DATA_DIR) / "examples" / "data").generic_string(); }   // (forward slashes: the folder goes into scripts, where a backslash starts an escape)

// --- the inputs of the examples ----------------------------------------------------------------------------------------

// a dataset an example starts with: the name of its variable, its type and the lines that make it
struct Input
{
    std::string var;
    std::string type;                    // Map or Shapes
    std::vector<std::string> code;       // the lines that make it (after the inputs it needs)
    std::vector<std::string> needs;
};

const std::map<std::string,Input> & Inputs()
{
    static std::map<std::string,Input> m = {
        {"dem",{"dem","Map",{"Map dem = LoadMap(\"valley_dem.tif\");"},{}}},
        {"landuse",{"landuse","Map",{"Map landuse = LoadMap(\"landuse.tif\");"},{}}},
        {"ksat",{"ksat","Map",{"Map ksat = LoadMap(\"ksat.tif\");"},{}}},
        {"manning",{"manning","Map",{"Map manning = LoadMap(\"manning.tif\");"},{}}},
        {"ldd",{"ldd","Map",{"Map ldd = Ldd(dem);"},{"dem"}}},
        {"tmax",{"tmax","Map",{"Map tmax = 30.0 - (dem - 50.0) * 0.0065;   // the daily maximum temperature, cooler higher up (°C)"},{"dem"}}},
        {"rain",{"rain","Map",{"Map rain = 20.0 + (dem - 50.0) * 0.5;   // more rain higher up (mm)"},{"dem"}}},
        {"accu",{"accu","Map",{"Map accu = Accuflux(ldd, dem * 0.0 + 1.0);"},{"ldd"}}},
        {"streams",{"streams","Map",{"Map streams = Accuflux(ldd, dem * 0.0 + 1.0) > 400.0;"},{"ldd"}}},
        {"built",{"built","Map",{"Map built = landuse == 3.0;"},{"landuse"}}},
        {"water",{"water","Map",{"Map water = landuse == 4.0;   // the river and the pond"},{"landuse"}}},
        {"steep",{"steep","Map",{"Map steep = dem * 8.0;   // a steep valley: the example 8 times as high"},{"dem"}}},
        {"heights",{"heights","Map",{"Map heights = Rasterize(dem * 0.0, buildings, \"height\");"},{"dem","buildings"}}},
        {"dsm",{"dsm","Map",{"Map dsm = dem + Rasterize(dem * 0.0, buildings, \"height\");   // the surface with the buildings"},{"dem","buildings"}}},
        {"coarse",{"coarse","Map",{"Map coarse = ResampleNearest(dem, 0.1);   // cells of 100 m"},{"dem"}}},
        {"blank",{"blank","Map",{"Map blank = dem * 0.0;   // the grid of the result"},{"dem"}}},
        {"patches",{"patches","Map",{"Map patches = Slope(dem) > 0.04;   // steeper than 4 %: many small patches"},{"dem"}}},
        {"shade",{"shade","Map",{"Map shade = TerrainHillshade(dem);"},{"dem"}}},
        {"flooded",{"flooded","Map",{"Map flooded = (dem < 57.0) * (landuse != 3.0);   // a flood seen from a satellite, not in the town"},{"dem","landuse"}}},
        {"dem_west",{"dem_west","Map",{"Map dem_west = ClipToPolygons(dem, SelectByAttribute(districts, \"name LIKE '%west%'\"));"},{"dem","districts"}}},
        {"dem_east",{"dem_east","Map",{"Map dem_east = ClipToPolygons(dem, SelectByAttribute(districts, \"name LIKE '%east%'\"));"},{"dem","districts"}}},
        {"gauges",{"gauges","Shapes",{"Shapes@ gauges = LoadVector(\"rain_gauges.geojson\");"},{}}},
        {"outlets",{"outlets","Shapes",{"Shapes@ outlets = LoadVector(\"outlets.geojson\");"},{}}},
        {"roads",{"roads","Shapes",{"Shapes@ roads = LoadVector(\"roads.geojson\");"},{}}},
        {"river",{"river","Shapes",{"Shapes@ river = LoadVector(\"river.geojson\");"},{}}},
        {"districts",{"districts","Shapes",{"Shapes@ districts = LoadVector(\"districts.geojson\");"},{}}},
        {"buildings",{"buildings","Shapes",{"Shapes@ buildings = LoadVector(\"buildings.geojson\");"},{}}},
        {"road_net",{"road_net","Shapes",{"Shapes@ road_net = CleanLines(roads);   // split where the roads cross, so they connect"},{"roads"}}},
        {"zone",{"zone","Shapes",{"Shapes@ zone = Buffer(river, 150.0);   // 150 m along the river"},{"river"}}},
        {"river_coarse",{"river_coarse","Shapes",{"Shapes@ river_coarse = Simplify(river, 80.0);"},{"river"}}},
        {"noisy_shade",{"noisy_shade","Map",{"Map noisy_shade = AddNoise(shade, \"gaussian\", 5.0, 1);   // a hillshade with noise (standard deviation 5)"},{"shade"}}},
        {"spiky_shade",{"spiky_shade","Map",{"Map spiky_shade = AddNoise(shade, \"salt_pepper\", 0.05, 1);   // 5 % of the cells black or white"},{"shade"}}},
        {"roadmap",{"roadmap","Map",{"Map roadmap = Rasterize(dem * 0.0, roads, \"traffic\") > 0.0;   // the roads as cells"},{"dem","roads"}}},
        {"fine_built",{"fine_built","Map",{"Map fine_built = Rasterize(ResampleNearest(dem, 4.0) * 0.0, buildings, \"height\") > 0.0;   // the buildings on cells of 2.5 m"},{"dem","buildings"}}},
        {"slope",{"slope","Map",{"Map slope = Slope(dem);"},{"dem"}}},
        {"dem_after",{"dem_after","Map",{"Map dem_after = dem + (landuse == 3.0) * 3.0;   // the town raised by 3 m (fill for new buildings)"},{"dem","landuse"}}},
        {"wi_before",{"wi_before","Map",{"Map wi_before = (landuse == 4.0) * 0.8 - 0.4;   // a water index (MNDWI) before the flood"},{"landuse"}}},
        {"wi_after",{"wi_after","Map",{"Map wi_after = max(landuse == 4.0, flooded) * 0.8 - 0.4;   // and after it"},{"landuse","flooded"}}},
        {"shade_moved",{"shade_moved","Map",{"Map shade_moved = shade * 1.0;   // the hillshade moved 3 cells west and 2 cells south (as an image of another date)","for(int r = 0; r < shade.Rows(); r++) for(int c = 0; c < shade.Cols(); c++) { int rr = r - 2 < 0? 0 : r - 2; int cc = c + 3 >= shade.Cols()? shade.Cols() - 1 : c + 3; shade_moved[r, c] = shade[rr, cc]; }"},{"shade"}}},
        {"slides",{"slides","Map",{"Map slides = (Slope(steep) > 0.3) * (landuse == 2.0);   // landslides on steep grassland"},{"steep","landuse"}}},
        {"segments",{"segments","Map",{"Map segments = WatershedSegmentation(Slope(dem));   // regions of the terrain"},{"dem"}}},
        {"depth",{"depth","Map",{"Map depth = max(dem * 0.0, 58.0 - dem);   // a flood: water up to 58 m (m)"},{"dem"}}},
        // (on the valley; the examples that use these are on the island, see LidarInputs)
        {"release",{"release","Map",{"Map release = (dem > 90.0) * 3.0;   // 3 m of debris high up (m)"},{"dem"}}},
        {"sea_dem",{"sea_dem","Map",{"Map sea_dem = dem - 52.0;   // the valley floor below the sea"},{"dem"}}},
        {"dem_gaps",{"dem_gaps","Map",{"Map dem_gaps = ClipToPolygons(dem, Erase(districts, Buffer(gauges, 250.0)));   // the elevation with holes of 250 m around the gauges (two on the river)"},{"dem","districts","gauges"}}},
        {"dem_moved",{"dem_moved","Map",{"Map dem_moved = dem + 1.5;   // the elevation of another survey: 1.5 m higher, moved 2 cells west and 1 cell south","for(int r = 0; r < dem.Rows(); r++) for(int c = 0; c < dem.Cols(); c++) { int rr = r - 1 < 0? 0 : r - 1; int cc = c + 2 >= dem.Cols()? dem.Cols() - 1 : c + 2; dem_moved[r, c] = dem[rr, cc] + 1.5; }"},{"dem"}}},
        {"air",{"air","Map",{"Map air = 34.0 - (dem - 50.0) * 0.0065 + (landuse == 3.0) * 2.0 - (landuse == 1.0) * 1.5;   // the air temperature: warmer in the town, cooler in the forest (°C)"},{"dem","landuse"}}},
        {"svf",{"svf","Map",{"Map svf = SkyViewFactor(dsm);   // the sky view factor of the surface with the buildings"},{"dsm"}}},
        {"tmrt",{"tmrt","Map",{"Map tmrt = air + 18.0 * (landuse != 1.0) + 4.0;   // the mean radiant temperature: much higher in the sun than under the trees (°C)"},{"air","landuse"}}},
        {"sunlit",{"sunlit","Map",{"Map sunlit = landuse != 1.0;   // in the sun, but in the shade of the trees (1 sun, 0 shade)"},{"landuse"}}},
        {"moist",{"moist","Map",{"Map moist = 0.08 + (landuse == 1.0) * 0.12 + (landuse == 4.0) * 0.3;   // the soil moisture (m³/m³): wetter in the forest and the river"},{"landuse"}}},
        {"emission",{"emission","Map",{"Map emission = (Rasterize(dem * 0.0, roads, \"traffic\") > 0.0) * 75.0;   // the roads as sources of 75 dB(A)"},{"dem","roads"}}},
        {"soil",{"soil","Map",{"Map soil = max(dem * 0.0 + 2.0, 40.0 - Slope(dem) * 300.0);   // the soil depth: deep in the valley, thin on the slopes (m)"},{"dem"}}},
        {"safety",{"safety","Map",{"Map safety = 0.8 + 1.5 / (1.0 + Slope(steep) * 3.0);   // a factor of safety, lower on steeper slopes (as SlopeStability)"},{"steep"}}},
        {"failure",{"failure","Map",{"Map failure = (Slope(steep) > 0.4) * (dem > 90.0) * 1.0;   // 1 m of soil failed on the steepest slopes of the hills (m)"},{"steep","dem"}}},
        {"chan_h",{"chan_h","Map",{"Map chan_h = (Accuflux(ldd, dem * 0.0 + 1.0) > 400.0) * 0.8;   // 0.8 m of water in the channels"},{"ldd","dem"}}},
        {"shade_gaps",{"shade_gaps","Map",{"Map shade_gaps = ClipToPolygons(shade, Erase(districts, Buffer(gauges, 120.0)));   // the hillshade with holes of 120 m around the gauges"},{"shade","districts","gauges"}}},
    };
    return m;
}

// which input a parameter gets, from its name and type
std::string InputFor(const ToolParam & p, const ToolInfo & t, int index_of_type)
{
    using fhdocimg::Has;
    std::string n = p.name + " " + p.label;
    if(p.data_type == "Map")
    {
        if(Has(n,{"ldd","direction","drain"})) return "ldd";
        if(Has(n,{"accu","upstream","flowacc","contrib"})) return "accu";
        if(Has(n,{"stream","channel","river"})) return "streams";
        if(Has(n,{"rain","precip","material","source","recharge","weight"})) return "rain";
        if(Has(n,{"landuse","land_use","lulc","class","categor","zone","label","cover"})) return "landuse";
        if(Has(n,{"ksat","infil","soil"})) return "ksat";
        if(Has(n,{"manning","rough","friction","cost","resist","speed"})) return "manning";
        if(Has(n,{"mask","built","building","target","seed","outlet","start","points","barrier","boolean"})) return "built";
        if(Has(n,{"dem","elev","dtm","dsm","height","terrain","surface","z"})) return "dem";
        return index_of_type == 0? "dem" : (index_of_type == 1? "ksat" : "manning");
    }
    if(p.data_type == "Shapes")
    {
        if(Has(n,{"point","gauge","station","sample","observ","site","outlet","seed","source","target","stop","facility","location"})) return "gauges";
        if(Has(n,{"road","line","network","street","path","edge"})) return "roads";
        if(Has(n,{"river","stream","channel","water"})) return "river";
        if(Has(n,{"building","house","structure"})) return "buildings";
        if(Has(n,{"polygon","district","zone","area","overlay","boundar","clip","region","mask","join","other","admin"})) return "districts";
        (void)(t);
        return index_of_type == 0? "buildings" : "districts";
    }
    return "";
}

// the terrain examples on a real elevation model: the lidar of a steep island (dem_lidar.tif averaged to 20 m cells,
// island_dem.tif; UTM 20N; the sea has no data),
// for the tools whose inputs all come from the elevation alone (the derived inputs follow the same way)
const std::set<std::string> & LidarKeys()
{
    static const std::set<std::string> k = {"dem","ldd","accu","streams","tmax","rain","steep","coarse","blank","patches","shade","slope","segments","noisy_shade","spiky_shade","depth","release","sea_dem"};
    return k;
}

const std::map<std::string,Input> & LidarInputs()
{
    static std::map<std::string,Input> m = []()
    {
        std::map<std::string,Input> x = Inputs();
        x["dem"] = {"dem","Map",{"Map dem = LoadMap(\"island_dem.tif\");   // the lidar of a steep island (dem_lidar.tif at 20 m)"},{}};
        x["rain"] = {"rain","Map",{"Map rain = 20.0 + dem * 0.05;   // more rain higher up (mm)"},{"dem"}};
        x["tmax"] = {"tmax","Map",{"Map tmax = 32.0 - dem * 0.0065;   // the daily maximum temperature, cooler higher up (°C)"},{"dem"}};
        x["steep"] = {"steep","Map",{"Map steep = dem * 1.0;   // the island is steep already"},{"dem"}};
        x["streams"] = {"streams","Map",{"Map streams = Accuflux(ldd, dem * 0.0 + 1.0) > 2000.0;"},{"ldd"}};
        x["patches"] = {"patches","Map",{"Map patches = Slope(dem) > 0.6;   // steeper than 60 %: many patches"},{"dem"}};
        x["depth"] = {"depth","Map",{"Map depth = max(dem * 0.0, 6.0 - dem);   // a storm surge: water up to 6 m along the coast (m)"},{"dem"}};
        x["release"] = {"release","Map",{"Map release = (dem > 850.0) * 3.0;   // 3 m of debris on the summits (m)"},{"dem"}};
        x["sea_dem"] = {"sea_dem","Map",{"Map sea_dem = FillMissingConstant(ResampleNearest(dem, 0.25), -20.0);   // cells of 80 m, the sea 20 m deep where the lidar has none"},{"dem"}};
        return x;
    }();
    return m;
}

// --- the examples ------------------------------------------------------------------------------------------------------

// how a function is shown: the input of a parameter, values of parameters (as script literals)
struct Override
{
    std::map<std::string,std::string> inputs;    // parameter (or #index) -> input
    std::map<std::string,std::string> values;    // parameter (or #index) -> literal
    std::string skip;                            // not drawn, and why
    std::vector<std::string> hide;               // inputs not drawn (only the grid of the result, ...)
    std::string attribute;                       // the result coloured by this attribute
    bool vertices = false;                       // the vertices of lines
    std::map<int,std::string> classes;           // names of the classes of the result
    bool town = false;                           // the view on the town (buildings)
    bool valley = false;                         // on the example valley, not the lidar of the island
};

Override O(std::map<std::string,std::string> in, std::map<std::string,std::string> val = {}, std::vector<std::string> hide = {}, std::string attr = "", bool vertices = false)
{
    Override o; o.inputs = in; o.values = val; o.hide = hide; o.attribute = attr; o.vertices = vertices;
    return o;
}
Override Skip(const std::string & why) { Override o; o.skip = why; return o; }
Override C(Override o, std::map<int,std::string> classes) { o.classes = classes; return o; }
Override T(Override o) { o.town = true; return o; }

// names of the classes of inputs
const std::map<std::string,std::map<int,std::string>> & InputClasses()
{
    static std::map<std::string,std::map<int,std::string>> m = {
        {"landuse",{{1,"forest"},{2,"grass"},{3,"built-up"},{4,"water"},{5,"crops"}}},
    };
    return m;
}

// the examples that need other inputs or values than the defaults; by the id of the tool or the name of the function
const std::map<std::string,Override> & Overrides()
{
    // coordinates are UTM 31N: the hill in the north east, a point on the river
    static std::map<std::string,Override> m = {
        {"Viewshed",O({},{{"x","692500"},{"y","5698300"},{"observer_height","2"}})},
        {"Buffer",O({{"shapes","river"}},{{"distance","150"}})},
        {"Simplify",O({{"shapes","river"},{"source","river"}},{{"tolerance","60"},{"#1","60"}},{},"",true)},
        {"Segmentize",O({{"source","roads"}},{{"#1","40"}},{},"",true)},
        {"SmoothShapes",O({{"shapes","river_coarse"}},{},{},"",true)},
        {"CleanLines",O({{"lines","roads"}},{})},
        {"Centroids",O({{"shapes","districts"}})},
        {"ConvexHull",O({{"shapes","gauges"}},{{"all","true"}})},
        {"Dissolve",T(O({{"shapes","buildings"}},{{"attribute","\"use\""}},{},"use"))},
        {"Clip",T(O({{"shapes","buildings"},{"overlay","zone"}}))},
        {"Erase",T(O({{"shapes","buildings"},{"overlay","zone"}}))},
        {"Intersection",O({{"shapes","roads"},{"overlay","districts"}},{},{},"b_name")},
        {"Merge",O({{"shapes","gauges"},{"other","outlets"}})},
        {"SelectByAttribute",T(O({{"shapes","buildings"}},{{"where","\"height >= 9\""}},{},"height"))},
        {"SelectByLocation",T(O({{"shapes","buildings"},{"overlay","zone"}}))},
        {"FieldCalculator",T(O({{"shapes","buildings"}},{{"name","\"volume\""},{"expression","\"height * 100\""}},{},"volume"))},
        {"GeometryAttributes",T(O({{"shapes","buildings"}},{},{},"area"))},
        {"NearestDistance",O({{"shapes","buildings"},{"other","river"}},{},{},"dist_nearest")},
        {"SpatialJoin",T(O({{"shapes","buildings"},{"join","districts"}},{},{},"j_name"))},
        {"Contours",O({},{{"interval","5"}})},
        {"RasterContour",O({},{{"#1","5"},{"#2","50"}})},
        {"Polygonize",O({{"map","landuse"}},{},{},"value")},
        {"Vectorize",O({{"#0","landuse"}},{},{},"value")},
        {"VectorizePoints",O({{"#0","coarse"}},{},{},"id")},
        {"VectorToPoints",O({{"source","roads"}})},
        {"Sieve",O({{"map","patches"}},{{"cells","30"}})},
        {"Proximity",O({{"map","built"}})},
        {"Reclassify",C(O({{"map","dem"}},{{"table","\"* 60 1; 60 80 2; 80 * 3\""}}),{{1,"below 60 m"},{2,"60 to 80 m"},{3,"above 80 m"}})},
        {"ClipToPolygons",O({{"polygons","zone"}})},
        {"RasterToPoints",O({{"map","coarse"}},{{"above","\"80\""}},{},"value")},
        {"Heatmap",O({{"points","buildings"},{"reference","dem"}},{{"radius","250"}},{"dem"})},
        {"Mosaic",O({{"map","dem_west"},{"map2","dem_east"}})},
        {"Rasterize",T(O({{"#0","blank"},{"#1","buildings"}},{{"#2","\"height\""}},{"blank"}))},
        {"Reproject",O({{"shapes","districts"}})},
        {"ZonalStatistics",O({{"map","dem"},{"zones","landuse"}})},
        {"BasinStatistics",O({{"outlets","outlets"}},{{"snap","50"}},{},"area_km2")},
        {"OutletCatchments",O({{"outlets","outlets"}},{{"snap","50"}})},
        {"LongestFlowPath",O({{"outlets","outlets"}},{{"snap","50"}})},
        {"FlowPath",O({{"points","gauges"}})},
        {"SnapToStream",O({{"points","gauges"},{"dem","dem"}},{{"radius","300"},{"threshold","2000"}})},
        {"StreamExtract",O({},{{"threshold","100000"},{"method","\"mfd\""}})},
        {"StreamOrders",O({},{{"threshold","100000"}})},
        {"Watershed",O({},{{"threshold","100000"},{"method","\"mfd\""}})},
        {"HeightAboveStream",O({},{{"threshold","100000"},{"method","\"mfd\""}})},
        {"Catchment",O({{"points","built"}})},
        {"Lake",O({},{{"x","692005"},{"y","5698453"},{"level","56"}})},
        {"Shadow",C(T(O({{"buildings","heights"}},{{"date","\"2026-12-21\""},{"time","\"10:00\""}})),{{0,"shadow"},{1,"sun"}})},
        {"FuzzyMembership",O({},{{"a","60"},{"b","80"}})},
        {"Geomorphons",C(O({},{{"flat","0.5"}}),{{1,"flat"},{2,"peak"},{3,"ridge"},{4,"shoulder"},{5,"spur"},{6,"slope"},{7,"hollow"},{8,"footslope"},{9,"valley"},{10,"pit"}})},
        {"ShallowLandslide",O({{"dem","steep"}})},
        {"ObjectMask",T(O({{"dsm","dsm"},{"dtm","dem"}},{{"min_size","1"}}))},
        {"RaiseBuildings",T(O({{"buildings","buildings"}},{{"attribute","\"height\""}}))},
        {"PhysicsFloodObservedDepth",O({{"#1","flooded"}})},
        {"PhysicsExtendFloodObservedExtent",C(O({{"#1","flooded"}}),{{1,"observed"},{2,"added"}})},
        {"InterpolateTIN",O({},{},{"dem"})},
        {"InterpolateSpline",O({},{},{"dem"})},
        {"InterpolateBSpline",O({},{},{"dem"})},
        {"ThiessenRainfall",O({{"gauges","gauges"},{"areas","districts"}},{},{},"rain")},
        {"ThiessenPolygons",O({},{},{},"rain_mm")},
        {"Voronoi",O({},{},{},"-")},
        {"NetworkAllocation",O({{"network","road_net"},{"facilities","outlets"}},{},{},"facility")},
        {"NetworkCentrality",O({{"network","road_net"}},{},{},"betweenness")},
        {"RandomPoints",O({{"#0","built"}})},
        {"FlowAccumulation",O({},{{"method","\"mfd\""}})},
        {"BurnStreams",O({{"streams","river"}},{{"depth","2"}})},
        {"Texture",O({{"#0","shade"},{"dem","shade"},{"map","shade"}})},
        {"Delaunay",O({},{},{},"-")},
        {"CrossSections",O({},{},{},"-")},
        {"TerrainParameters",C(O({},{{"size","15"},{"curvature_tolerance","0.0002"}}),{{1,"planar"},{2,"pit"},{3,"channel"},{4,"pass"},{5,"ridge"},{6,"peak"}})},
        {"WindowAverage",O({},{{"#1","300"}})},{"WindowMajority",O({},{{"#1","300"}})},{"WindowMaximum",O({},{{"#1","300"}})},
        {"WindowMinimum",O({},{{"#1","300"}})},{"WindowStandardDeviation",O({},{{"#1","300"}})},{"WindowTotal",O({},{{"#1","300"}})},
        {"WindowVariance",O({},{{"#1","300"}})},
        {"ResampleNearest",O({},{{"#1","0.1"}})},
        {"ResampleLinear",O({},{{"#1","0.1"}})},
        {"ResampleCubic",O({},{{"#1","0.1"}})},
        {"ResampleSparse",O({},{{"#1","0.1"}})},
        {"ResampleCascadeAvg",O({},{{"#1","8"}})},
        {"ResampleCascadeMax",O({},{{"#1","8"}})},
        {"ResampleCascadeMin",O({},{{"#1","8"}})},
        {"Spread",O({{"#0","built"},{"#1","manning"}})},
        {"MaximumLikelihood",Skip("by hand: HandmadeExamples")},
        {"LandscapeMetrics",O({{"classes","landuse"}})},
        {"LandscapeWindow",O({{"classes","landuse"}})},
        {"GaussianMixture",Skip("by hand: HandmadeExamples")},
        {"ContextualClassification",Skip("by hand: HandmadeExamples")},
        {"FuzzyRules",Skip("by hand: HandmadeExamples")},
        {"CostWeightedInterpolation",O({{"points","gauges"},{"cost","manning"}})},
        {"VisibilityNetwork",O({{"points","gauges"}},{{"observer","10"},{"target","10"}})},
        {"ReferenceET",O({{"tmax","tmax"}})},
        {"ForecastMaps",Skip("needs the forecast data online")},
        {"FireSpread",Skip("by hand: HandmadeExamples")},
        {"UrbanGrowth",Skip("by hand: HandmadeExamples")},
        {"LandscapeEvolution",O({},{{"years","200"},{"years_per_step","20"}})},
        {"Groundwater",O({{"top","dem"}},{{"layers","2"},{"conductivity","0.2"}})},
        {"AnimatedShading",O({},{{"frames","8"},{"folder","\"animation_shading\""}})},
        // (the RANS wind: 4000 iterations on every cell of the island take more than 10 minutes on a CPU; columns of 6 by 6
        // cells and 200 iterations draw the same picture in seconds)
        // (the dynamic models: a short run without frames)
        {"SimulateDebrisFlow",O({{"release","release"}},{{"duration","60"},{"frames","0"}})},
        {"SimulateCoastalWaves",O({{"dem","sea_dem"}},{{"duration","600"},{"frames","0"},{"dispersive","false"},{"wave_height","3"},{"wave_period","30"},{"surge","2"}})},
        {"ExperimentalWindGusts",O({},{{"length","4000"},{"width","3000"},{"resolution","50"},{"spinup","60"},{"sample","120"},{"rans","false"}})},
        {"SimulateWindRANS",O({},{{"coarsen","6"},{"iterations","200"},{"gpu","\"off\""}})},
        // (the multi-hazard model: an hour of storm and rain, with the wind field every 10 minutes, takes hours on a small
        // computer; the debris released high up for a minute, with the landslides and boulders, without the storm)
        {"ExperimentalMultiHazard",O({{"release","release"}},{{"processes","\"landslides,bodies\""},{"duration","60"},{"wind_speed","0"},{"frames","0"},{"gpu","\"off\""}})},
        {"Union",O({{"shapes","districts"},{"overlay","zone"}},{},{},"source")},
        {"SymmetricDifference",O({{"shapes","districts"},{"overlay","zone"}},{},{},"source")},
        {"Identity",O({{"shapes","districts"},{"overlay","zone"}},{},{},"source")},
        {"Uncovered",O({{"shapes","zone"}},{{"margin","200"}})},
        {"CleanPolygons",O({{"shapes","districts"}})},
        {"GeneralizeCoverage",O({{"shapes","districts"}},{{"tolerance","60"}})},
        {"ClassifyCNN",Skip("the bands are names in the data catalog")},
        {"PointClusters",T(O({{"points","buildings"}},{{"distance","40"},{"min_points","3"}},{},"cluster"))},
        {"NearestNeighbours",T(O({{"points","buildings"}},{},{},"nn_dist"))},
        {"SpatialOutliers",T(O({{"points","buildings"}},{{"attribute","\"height\""},{"k","6"},{"threshold","1.5"}},{},"z_local"))},
        {"NetworkFloodImpact",O({{"roads","road_net"},{"hazard","depth"},{"places","buildings"},{"facilities","outlets"}},{{"threshold","0.3"}},{},"cut")},
        {"NetworkComponents",O({{"lines","road_net"}},{},{},"component")},
        {"NetworkTopology",O({{"lines","roads"}},{{"split_crossings","true"}})},
        {"NetworkODMatrix",O({{"roads","road_net"},{"origins","outlets"},{"destinations","gauges"}},{},{},"time_min")},
        {"InpaintPatches",O({{"map","shade_gaps"}},{{"patch","7"}})},
        {"InpaintTerrain",O({{"dem","dem_gaps"}},{{"channel_cells","300"}})},
        {"PatchDisplacement",O({{"before","shade"},{"after","shade_moved"}},{{"max_shift","6"},{"patch","9"}})},
        {"DTMFilter",Skip("downloads canopy and building heights")},
        // imagery: filters, morphology, edges, segmentation
        {"BoxFilter",O({{"map","noisy_shade"}},{{"radius","3"}})},
        {"GaussianBlur",O({{"map","noisy_shade"}},{{"sigma","2"}})},
        {"MedianFilter",O({{"map","spiky_shade"}},{{"radius","1"}})},
        {"BilateralFilter",O({{"map","noisy_shade"}})},
        {"GuidedFilter",O({{"map","noisy_shade"}})},
        {"AnisotropicDiffusion",O({{"map","noisy_shade"}})},
        {"DenoiseNLMeans",O({{"map","noisy_shade"}})},
        {"AddNoise",O({{"map","shade"}},{{"amount","5"}})},
        {"Dilate",O({{"map","built"}},{{"radius","2"}})},
        {"Erode",O({{"map","built"}},{{"radius","1"}})},
        {"Morphology",O({{"map","built"}},{{"operation","\"close\""},{"radius","2"}})},
        {"EdgeDetection",O({{"map","landuse"}})},
        {"DetectEdges",O({{"map","landuse"}},{},{},"length_m")},
        {"DetectLines",O({{"map","roadmap"}},{{"min_length","200"}},{},"length_m")},
        {"DetectCircles",O({{"map","water"}},{},{},"radius_m")},
        {"DetectBoxes",T(O({{"map","fine_built"}},{},{},"area_m2"))},
        {"Inpaint",O({{"map","dem"},{"mask","built"}},{{"method","\"biharmonic\""}})},
        {"ShapeFromShading",O({{"image","shade"}})},
        {"WatershedSegmentation",O({{"map","slope"}})},
        {"SuperpixelsSLIC",O({{"map","dem"},{"map2","slope"}},{{"segments","60"}})},
        {"GraphSegmentation",O({{"map","shade"}})},
        {"FloodFill",O({{"map","dem"},{"seeds","outlets"}},{{"tolerance","3"}})},
        {"SpectralAngleMapper",C(O({{"map","dem"},{"map2","ksat"},{"map3","manning"},{"training","landuse"}}),{{1,"forest"},{2,"grass"},{3,"built-up"},{4,"water"},{5,"crops"}})},
        {"ChangeDetection",O({{"before","dem"},{"after","dem_after"}})},
        {"BreachDepressions",O({},{{"max_depth","2"}})},
        {"FloodExtent",C(O({{"before","wi_before"},{"after","wi_after"}}),{{0,"dry"},{1,"permanent water"},{2,"flooded"},{3,"receded"}})},
        {"Coregister",O({{"reference","shade"},{"moving","shade_moved"}},{{"window","256"}})},
        {"CoregisterDEM",O({{"reference","dem"},{"moving","dem_moved"}})},
        {"PoissonSolve",O({{"fixed","dem_gaps"}})},
        {"SkyViewFactor",O({{"dem","dem"},{"buildings","heights"}})},
        // the building blocks of the hazard models
        {"SlopeStability",O({{"dem","steep"}},{{"soil_depth","1.5"},{"cohesion","1"},{"friction","20"},{"saturation","1"}})},
        {"SoilDepth",O({{"dem","dem"}})},
        {"FlowDebrisFast",O({{"dem","steep"},{"solids","failure"}},{{"pulses","1"},{"spread","16"}})},
        {"SeismicAmplification",O({{"soil_depth_map","soil"}},{{"pga","0.2"}})},
        {"NewmarkDisplacement",O({{"dem","steep"},{"safety","safety"}},{{"pga","0.3"}})},
        {"GreenAndAmpt",O({{"water","depth"},{"ksat_map","ksat"}},{{"dt","600"},{"steps","6"}})},
        {"FlowKinematic",O({{"ldd","ldd"},{"dem","dem"},{"height","chan_h"}},{{"dt","300"}})},
        {"MeanRadiantTemperature",O({{"temperature_map","air"},{"svf_map","svf"},{"sunlit_map","sunlit"},{"landuse","landuse"}})},
        {"UTCI",C(O({{"temperature_map","air"},{"tmrt_map","tmrt"}}),{{5,"slight cold stress"},{6,"no thermal stress"},{7,"moderate heat stress"},{8,"strong heat stress"},{9,"very strong heat stress"},{10,"extreme heat stress"}})},
        {"PET",C(O({{"temperature_map","air"},{"svf_map","svf"},{"sunlit_map","sunlit"},{"landuse","landuse"}}),{{4,"slightly cool"},{5,"comfortable"},{6,"slightly warm"},{7,"warm"},{8,"hot"},{9,"very hot"}})},
        {"FireRiskIndex",C(O({{"temperature_map","air"},{"soil_moisture","moist"}},{{"humidity","20"},{"wind","35"}}),{{1,"low-moderate"},{2,"high"},{3,"very high"},{4,"severe"},{5,"extreme"},{6,"catastrophic"}})},
        {"NoiseRayTrace",T(O({{"dem","dem"},{"sources","emission"},{"buildings","heights"}}))},
        {"WindField",Skip("a 3D field in layers")},
        {"LandslideSusceptibility",C(O({{"dem","steep"},{"inventory","slides"}},{{"units","\"cells\""},{"min_share","0.05"},{"model","\"logistic\""},{"safety","false"}}),{{1,"very low"},{2,"low"},{3,"moderate"},{4,"high"},{5,"very high"}})},
        {"SegmentStatistics",O({{"segments","segments"},{"map","dem"}},{},{},"band1_mean")},
        {"BurnCulverts",O({{"roads","roads"}},{{"width","20"},{"threshold","1000000"}})},
        {"CloudMask",Skip("by hand: HandmadeExamples")},
        {"SpectralIndices",Skip("by hand: HandmadeExamples")},
        {"TimeSeries",Skip("by hand: HandmadeExamples")},
        {"NetworkTour",O({{"network","road_net"},{"stops","gauges"}})},
        {"NetworkSteiner",O({{"network","road_net"},{"points","gauges"}})},
        // steps of the solvers of the flow models: they need the state of a model run, not data
        {"FlowDiffusiveMax",Skip("a step of a flow model")},{"FlowDiffusiveMaxCG",Skip("a step of a flow model")},
        {"FlowDynamicSuspendedTransport",Skip("a step of a flow model")},{"FlowSteady",Skip("a step of a flow model")},
        {"FlowBoussinesq",Skip("a step of a flow model")},{"FlowDebris",Skip("a step of a flow model")},
        {"FlowDynamic",Skip("a step of a flow model")},{"FlowDynamicRigid",Skip("a step of a flow model")},
        // a single number as a map, or nothing to see
        {"MapAverage",Skip("one number")},{"MapMajority",Skip("one number")},{"MapMaximum",Skip("one number")},{"MapMinimum",Skip("one number")},
        {"MapStandardDeviation",Skip("one number")},{"MapTotal",Skip("one number")},{"MapVariance",Skip("one number")},
        {"IsMV",Skip("the example has no missing values")},{"SetMV",Skip("all cells missing")},
        {"ResampleCascade",Skip("a step of the cascade, internal")},{"RasterWarp",Skip("needs maps on other grids")},
    };
    return m;
}

const Override * OverrideOf(const ToolInfo & t, const std::string & name)
{
    auto it = Overrides().find(t.id);
    if(it == Overrides().end()) it = Overrides().find(name);
    return it == Overrides().end()? nullptr : &it->second;
}

// a literal of the scripting language for a value of a parameter
std::string Literal(const ToolParam & p, const std::string & value)
{
    switch(p.type)
    {
        case ParamType::Number:
        {
            std::string v = value.empty()? "0" : value;
            try { std::ostringstream o; o << std::stod(v); v = o.str(); } catch(...) {}
            if(v.find_first_of(".eE") == std::string::npos && v.find("nan") == std::string::npos) v += ".0";
            return v;
        }
        case ParamType::Integer:
        {
            try { return std::to_string((long long)(std::stod(value.empty()? "0" : value))); } catch(...) { return "0"; }
        }
        case ParamType::Bool: return (value == "1" || value == "true" || value == "yes")? "true" : "false";
        default:
        {
            std::string s = "\"";
            for(char c : value) { if(c == '"' || c == '\\') s += '\\'; s += c; }
            return s + "\"";
        }
    }
}
// a literal back to the text of RunTool (name=value)
std::string ArgText(const std::string & literal)
{
    if(literal.size() >= 2 && literal.front() == '"') return literal.substr(1,literal.size() - 2);
    return literal;
}

std::string VarName(std::string n)
{
    static const std::set<std::string> reserved = {"and","auto","bool","break","case","cast","class","const","continue","default","do","double","else","enum","false","float","for","function","if","import","in","int","interface","is","mixin","namespace","not","null","or","out","return","shared","switch","this","true","void","while","xor","map","shapes","table","get","set","from","super","final","override","array","string"};
    std::string r;
    for(char c : n) r += std::isalnum((unsigned char)(c))? c : '_';
    if(r.empty() || std::isdigit((unsigned char)(r[0]))) r = "r" + r;
    r[0] = (char)(std::tolower((unsigned char)(r[0])));
    if(reserved.count(r)) r += "_r";
    return r;
}

// an example: the code shown, the code run (with the lines that save its inputs and results), what it saves
struct Example
{
    std::string key;                     // the page of the help: the tool id, or the name of the script function
    std::string function;                // the function called
    std::string code;                    // as shown in the help
    std::string run;                     // as run
    std::vector<std::pair<std::string,std::string>> inputs;   // title, file
    std::vector<std::pair<std::string,std::string>> outputs;  // title, file
    std::string skip;                    // why there is no example
    std::vector<std::string> hide;       // inputs not drawn
    std::string attribute;               // the results coloured by this attribute
    bool vertices = false;
    std::map<int,std::string> classes;   // names of the classes of the results
    std::string input_attribute;         // the attribute of the input shapes the function uses
    bool town = false;
    bool lidar = false;                  // on the lidar of the island
};

bool DataType(const std::string & t) { return t == "Map" || t == "Shapes"; }

// the line that saves a dataset of an example (shapes through the data catalog)
std::string Save(const std::string & type, const std::string & var, const std::string & file)
{
    if(type == "Map") return "SaveMap(" + var + ", \"" + file + "\");";
    return "DataAdd(\"__doc_" + var + "\", " + var + "); DataSave(\"__doc_" + var + "\", \"" + file + "\"); DataRemove(\"__doc_" + var + "\");";
}

Example MakeExample(const ToolInfo & t, const std::string & out)
{
    Example e;
    bool script = t.id.rfind("script.",0) == 0;
    e.function = script? t.name : t.id;
    e.key = e.function;
    // the functions of numbers that also take maps, abs, sin, max, ..., are not drawn: their names start with a small letter
    if(script && !e.function.empty() && std::islower((unsigned char)(e.function[0]))) { e.skip = "math " + e.function; return e; }
    // the functions of the interface, the data catalog, downloads, files and models are not drawn
    static const std::vector<std::string> skip_cat = {"Data","Tools","Interface","Simulation","Hazard","Tiles","Geo/","Calibration","Machine","Online","Download"};
    for(const std::string & c : skip_cat) if(t.category.rfind(c,0) == 0 && !(c == "Hazard" && t.origin == "C++")) { e.skip = "category " + t.category; return e; }
    bool has_output = false;
    for(const ToolOutputInfo & o : t.outputs) if(DataType(o.data_type)) has_output = true;
    if(!has_output) { e.skip = "no map or shapes"; return e; }
    const Override * ov = OverrideOf(t,e.function);
    if(ov && !ov->skip.empty()) { e.skip = "override " + ov->skip; return e; }
    if(ov) { e.hide = ov->hide; e.attribute = ov->attribute; e.vertices = ov->vertices; e.classes = ov->classes; e.town = ov->town; }
    // an override by the name of the parameter, or by its place: #0, #1, ...
    auto find = [](const std::map<std::string,std::string> & m, const ToolParam & p, size_t i) -> const std::string * {
        auto f = m.find(p.name);
        if(f == m.end()) f = m.find("#" + std::to_string(i));
        return f == m.end()? nullptr : &f->second;
    };

    //the value of every parameter (a literal), and the inputs
    std::vector<std::string> lit(t.params.size());
    std::vector<bool> needed(t.params.size(),false);
    std::vector<std::string> used;
    int nmap = 0, nshapes = 0, ndata = 0;
    for(size_t i = 0; i < t.params.size(); i++)
    {
        const ToolParam & p = t.params[i];
        std::string def = ScriptParamDefault(p);
        if(p.type == ParamType::Data)
        {
            if(!DataType(p.data_type)) { if(p.optional) { lit[i] = "null"; continue; } e.skip = "input " + p.data_type; return e; }
            std::string in;
            const std::string * oin = ov? find(ov->inputs,p,i) : nullptr;
            if(oin) in = *oin;
            else if(p.optional && !(p.data_type == "Map" && p.name == "dem")) { lit[i] = "null"; continue; }
            else in = InputFor(p,t,p.data_type == "Map"? nmap : nshapes);
            if(p.data_type == "Map") nmap++; else nshapes++;
            if(in.empty() || Inputs().count(in) == 0 || Inputs().at(in).type != p.data_type) { e.skip = "no input for " + p.name; return e; }
            if(std::find(used.begin(),used.end(),in) == used.end()) used.push_back(in);
            // the grid of the result only
            if(fhdocimg::Has(p.name,{"reference","like","grid","template"})) e.hide.push_back(in);
            lit[i] = in;
            needed[i] = true;
            ndata++;
            continue;
        }
        if(p.type == ParamType::Region || p.type == ParamType::Projection) { e.skip = "a region or projection"; return e; }
        if((p.type == ParamType::File || p.type == ParamType::Folder || p.type == ParamType::SaveFile) && !p.optional && p.default_value.empty()) { e.skip = "a file"; return e; }
        if(const std::string * ov_v = ov? find(ov->values,p,i) : nullptr) { lit[i] = *ov_v; needed[i] = true; continue; }
        if((p.type == ParamType::Text || p.type == ParamType::Choice) && fhdocimg::Has(p.name,{"attribute","field","column"}) && p.choices.empty())
        {
            // an attribute of the shapes of the example
            std::string at;
            for(const std::string & k : used)
            {
                if(k == "gauges") at = "rain_mm";
                else if(k == "buildings") at = "height";
                else if(k == "districts") at = "population";
                else if(k == "roads") at = "traffic";
                if(!at.empty()) break;
            }
            if(!at.empty()) { lit[i] = Literal(p,at); needed[i] = true; e.input_attribute = at; continue; }
        }
        if(!def.empty()) { lit[i] = def; continue; }
        //required values without a default
        std::string v = p.default_value;
        if(p.type == ParamType::Choice && !p.choices.empty()) v = p.choices[0];
        else if(fhdocimg::Has(p.name,{"date"})) v = "2026-06-21";
        else if(fhdocimg::Has(p.name,{"time","hour"}) && (p.type == ParamType::Text)) v = "12:00";
        else if(p.type == ParamType::Number || p.type == ParamType::Integer)
        {
            using fhdocimg::Has;
            std::string n = p.name;
            if(Has(n,{"scale","factor","fraction"})) v = "0.5";
            else if(Has(n,{"radius","window","size","distance","width","buffer","length"})) v = "50";
            else if(Has(n,{"angle","azimuth"})) v = "45";
            else if(n == "lon") v = "5.76";
            else if(n == "lat") v = "51.40";
            else if(n == "x") v = "692005";
            else if(n == "y") v = "5698453";
            else if(v.empty() || v == "0") v = "1";
        }
        else if(p.type == ParamType::Text || p.type == ParamType::File || p.type == ParamType::Folder || p.type == ParamType::SaveFile) { e.skip = "text " + p.name; return e; }
        lit[i] = Literal(p,v);
        needed[i] = true;
    }
    if(ndata == 0) { e.skip = "no inputs"; return e; }

    //the inputs in the order they are made
    // the lidar of the island for the terrain examples: all inputs from the elevation, no coordinates of the valley
    bool lidar = !(ov && (ov->values.count("x") || ov->values.count("y") || ov->values.count("lon") || ov->values.count("lat") || ov->valley));
    for(const std::string & k : used) if(LidarKeys().count(k) == 0) lidar = false;
    for(size_t i = 0; i < t.params.size() && lidar; i++) if((t.params[i].name == "lon" || t.params[i].name == "lat") && needed[i]) lidar = false;
    const std::map<std::string,Input> & In = lidar? LidarInputs() : Inputs();
    e.lidar = lidar;
    std::vector<std::string> order;
    std::function<void(const std::string &)> addin = [&](const std::string & k) {
        if(std::find(order.begin(),order.end(),k) != order.end()) return;
        for(const std::string & n : In.at(k).needs) addin(n);
        order.push_back(k);
    };
    for(const std::string & k : used) addin(k);
    std::vector<std::string> lines;
    for(const std::string & k : order) for(const std::string & l : In.at(k).code) lines.push_back(l);
    std::vector<std::string> hidden;
    for(size_t i = 0; i < used.size(); i++)
    {
        const Input & in = In.at(used[i]);
        std::string f = out + "/i" + std::to_string(i) + (in.type == "Map"? ".tif" : ".gpkg");
        hidden.push_back(Save(in.type,in.var,f));
        e.inputs.push_back({in.var,f});
    }
    int ndataout = 0;
    for(const ToolOutputInfo & o : t.outputs) if(DataType(o.data_type)) ndataout++;
    if(ndataout >= 2 && !script)
    {
        //several results: RunTool, with the inputs in the data catalog
        for(const std::string & k : used) lines.push_back("DataAdd(\"" + k + "\", " + k + ");");
        std::string args;
        for(size_t i = 0; i < t.params.size(); i++)
        {
            if(!needed[i]) continue;
            args += (args.empty()? "" : "; ") + t.params[i].name + "=" + ArgText(lit[i]);
        }
        lines.push_back("array<string>@ results = RunTool(\"" + t.id + "\", \"" + args + "\");");
        std::string names;
        for(size_t k = 0; k < t.outputs.size(); k++) names += (k? ", " : "") + t.outputs[k].name;
        lines.push_back("// results: " + names);
        for(size_t k = 0, n = 0; k < t.outputs.size() && n < 3; k++)
        {
            if(!DataType(t.outputs[k].data_type)) continue;
            std::string f = out + "/o" + std::to_string(k) + (t.outputs[k].data_type == "Map"? ".tif" : ".gpkg");
            hidden.push_back("if(results.length() > " + std::to_string(k) + ") DataSave(results[" + std::to_string(k) + "], \"" + f + "\");");
            e.outputs.push_back({t.outputs[k].name,f});
            n++;
        }
    }else
    {
        //one result: the function
        size_t last = 0;
        bool any = false;
        for(size_t i = 0; i < t.params.size(); i++) if(needed[i]) { last = i; any = true; }
        std::string call = e.function + "(";
        if(any) for(size_t i = 0; i <= last; i++)
        {
            std::string v = lit[i];
            if(v.empty()) v = Literal(t.params[i],t.params[i].default_value);
            call += (i? ", " : "") + v;
        }
        call += ")";
        std::string rt;
        const ToolOutputInfo * o = nullptr;
        for(const ToolOutputInfo & x : t.outputs) if(DataType(x.data_type)) { o = &x; break; }
        if(script)
        {
            // the return type of the declaration
            std::string d = t.description;
            size_t p = d.find(" " + t.name + "(");
            rt = p == std::string::npos? o->data_type : d.substr(0,p);
        }else
        {
            rt = t.outputs[0].data_type + "@";
            o = &t.outputs[0];
            if(!DataType(o->data_type)) { e.skip = "first result " + o->data_type; return e; }
        }
        std::string var = VarName(o->name);
        while(std::find(used.begin(),used.end(),var) != used.end() || var == e.function) var += "_r";
        lines.push_back(rt + " " + var + " = " + call + ";");
        std::string f = out + "/o0" + (o->data_type == "Map"? ".tif" : ".gpkg");
        hidden.push_back(Save(o->data_type,var,f));
        e.outputs.push_back({o->name,f});
    }
    for(const std::string & l : lines) e.code += l + "\n";
    e.run = "void main()\n{\n";
    for(const std::string & l : lines) e.run += "    " + l + "\n";
    for(const std::string & l : hidden) e.run += "    " + l + "\n";
    e.run += "}\n";
    return e;
}

// --- running scripts ---------------------------------------------------------------------------------------------------

struct Ran { bool ok = false; std::string errors; std::string printed; };

Ran RunScript(const std::string & code, const std::string & wd)
{
    static ScriptManager manager;
    Ran res;
    auto mtx = std::make_shared<std::mutex>();
    auto errors = std::make_shared<std::string>();
    std::shared_ptr<Script> s = manager.LoadAndCompileFromString(code,"",false,true,wd + "/","doc",[errors,mtx](const asSMessageInfo * msg)
    {
        if(msg->type == asMSGTYPE_ERROR)
        {
            std::lock_guard<std::mutex> l(*mtx);
            *errors += "line " + std::to_string(msg->row) + ": " + msg->message + "\n";
        }
    });
    res.errors = *errors;
    if(!s || !s->compiled || s->error) return res;
    auto printed = std::make_shared<std::string>();
    auto ok = std::make_shared<std::atomic<bool>>(false);
    s->SetCallBackPrint([printed,mtx](std::string t){ std::lock_guard<std::mutex> l(*mtx); *printed += t + "\n"; });
    s->SetCallBackDone([ok](bool b){ *ok = b; });
    s->SetCallBackException([printed,mtx](asIScriptContext * c)
    {
        std::lock_guard<std::mutex> l(*mtx);
        if(c != nullptr && c->GetExceptionString() != nullptr) *printed += "exception (line " + std::to_string(c->GetExceptionLineNumber()) + "): " + c->GetExceptionString() + "\n";
    });
    manager.RunScript(s,true);
    std::lock_guard<std::mutex> l(*mtx);
    res.printed = *printed;
    res.ok = *ok;
    return res;
}

void RegisterAll()
{
    static bool done = false;
    if(done) return;
    done = true;
    FHTestInit();
    RegisterDefaultDataTypes();
    GetorInitGlobalScriptEngine();
    FHRegisterTerrainTools();
    FHRegisterRiverTools();
    FHRegisterTerrainAnalysisTools();
    FHRegisterInterpolationTools();
    FHRegisterGISTools();
    FHRegisterClassTools();
    FHRegisterDEMConditioningTools();
    FHRegisterVisibilityTools();
    FHRegisterNetworkTools();
    FHRegisterGisTools();
    FHRegisterStatisticsTools();
    FHRegisterHydroTools();
    FHRegisterModelPieceTools();
    FHRegisterModelPieceTools2();
}

std::vector<std::string> Only()
{
    std::vector<std::string> r;
    const char * e = std::getenv("FH_DOC_IMAGES");
    if(e == nullptr) return r;
    std::stringstream ss(e);
    std::string w;
    while(std::getline(ss,w,',')) if(!w.empty()) r.push_back(w);
    return r;
}

} // namespace

namespace
{

std::set<std::string> AttributesOf(ShapeFile * s)
{
    std::set<std::string> r;
    for(int li = 0; li < s->GetLayerCount(); li++) for(int i = 0; i < s->GetLayer(li)->GetNumberOfAttributes(); i++) r.insert(s->GetLayer(li)->GetAttributeName(i));
    return r;
}

// what makes a result readable: shapes coloured by the attribute the function adds, the input shapes faintly below the
// result, and for a map that changes a little of its input (a filled or burned elevation) the change itself
void DressResults(fhdocimg::Figure & fig, const Example & e, std::vector<std::unique_ptr<GeoMapf>> & maps)
{
    ShapeFile * first_in = nullptr;
    std::set<std::string> in_attr;
    const GeoMapf * first_map = nullptr;
    for(const fhdocimg::Panel & p : fig.inputs)
    {
        if(p.shapes != nullptr) { if(first_in == nullptr) first_in = p.shapes; for(const std::string & a : AttributesOf(p.shapes)) in_attr.insert(a); }
        if(p.map != nullptr && first_map == nullptr) first_map = p.map;
    }
    for(fhdocimg::Panel & p : fig.inputs)
    {
        auto ic = InputClasses().find(p.title);
        if(ic != InputClasses().end()) p.class_names = ic->second;
        if(p.shapes != nullptr && !e.input_attribute.empty() && AttributesOf(p.shapes).count(e.input_attribute)) p.attribute = e.input_attribute;
        if(p.shapes != nullptr) p.vertices = e.vertices;
    }
    // the names of classes are those of the map of the results named classes, otherwise of the first map whose values are
    //all classes, otherwise of the first map
    fhdocimg::Panel * named = nullptr;
    for(fhdocimg::Panel & p : fig.outputs) if(p.map != nullptr && (named == nullptr || p.title == "classes")) { if(named != nullptr && named->title == "classes") break; named = &p; }
    if(named != nullptr && named->title != "classes" && !e.classes.empty())
    {
        auto all_classes = [&](const GeoMapf * m)
        {
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
            {
                float v = m->data[r][c];
                if(pcr::isMV(v)) continue;
                if(v != std::floor(v) || e.classes.count((int)(v)) == 0) return false;
            }
            return true;
        };
        for(fhdocimg::Panel & p : fig.outputs) if(p.map != nullptr && all_classes(p.map)) { named = &p; break; }
    }
    if(named != nullptr) named->class_names = e.classes;
    for(fhdocimg::Panel & p : fig.outputs)
    {
        if(p.shapes == nullptr) continue;
        if(e.attribute == "-") { p.vertices = e.vertices; if(first_in != nullptr) p.under = first_in; continue; }
        p.vertices = e.vertices;
        if(first_in != nullptr) p.under = first_in;
        std::set<std::string> out = AttributesOf(p.shapes);
        if(!e.attribute.empty() && out.count(e.attribute)) { p.attribute = e.attribute; continue; }
        // the first attribute the function adds: text with a few values, otherwise a number
        std::string text, number;
        for(const std::string & a : out)
        {
            if(in_attr.count(a) || a == "fid" || a == "id" || a == "fh_row__") continue;
            fhdocimg::AttributeColors ac = fhdocimg::ColorsOf(p.shapes,a);
            if(ac.colors.empty()) continue;
            if(ac.numeric) { if(number.empty()) number = a; }
            else if(text.empty() && ac.names.size() > 1 && ac.names.size() <= 12) text = a;
        }
        p.attribute = !text.empty()? text : number;
    }
    // a filtered hillshade: in grey as its input
    if(first_map != nullptr && fhdocimg::Has(fig.inputs[0].title,{"shade"}))
    {
        fhdocimg::Style si = fhdocimg::StyleOf(first_map,fig.inputs[0].title);
        double span = si.hi - si.lo;
        for(fhdocimg::Panel & p : fig.outputs)
        {
            if(p.map == nullptr || !fhdocimg::SameGridAs(first_map,p.map)) continue;
            fhdocimg::Style so = fhdocimg::StyleOf(p.map,p.title);
            // values of the same kind: about the range of the hillshade, not a measure of it such as texture
            if(so.kind == fhdocimg::Style::Continuous && so.lo >= si.lo - 0.25 * span && so.hi <= si.hi + 0.25 * span) p.style_name = fig.inputs[0].title;
        }
    }
    //the change of a map that is nearly its input
    if(first_map != nullptr && fig.outputs.size() == 1 && fig.outputs[0].map != nullptr && fhdocimg::SameGridAs(first_map,fig.outputs[0].map))
    {
        const GeoMapf * o = fig.outputs[0].map;
        size_t changed = 0, all = 0;
        float mx = 0;
        for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++)
        {
            float a = first_map->data[r][c], b = o->data[r][c];
            if(fhgis::IsMV(a) || fhgis::IsMV(b)) continue;
            all++;
            if(std::fabs(b - a) > 1e-4f) { changed++; mx = std::max(mx,std::fabs(b - a)); }
        }
        fhdocimg::Style si = fhdocimg::StyleOf(first_map,fig.inputs[0].title), so = fhdocimg::StyleOf(o,fig.outputs[0].title);
        bool continuous = si.kind == fhdocimg::Style::Continuous && so.kind == fhdocimg::Style::Continuous;
        if(continuous && changed > 0 && mx < 0.25 * (si.hi - si.lo))
        {
            GeoMapf * d = fhgis::NewMV(o);
            for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++)
            {
                float a = first_map->data[r][c], b = o->data[r][c];
                if(!fhgis::IsMV(a) && !fhgis::IsMV(b) && std::fabs(b - a) > 1e-4f) d->data[r][c] = b - a;
            }
            maps.emplace_back(d);
            fhdocimg::Panel p;
            p.title = "change (" + fig.outputs[0].title + " - " + fig.inputs[0].title + ")";
            p.map = d;
            fig.outputs.push_back(p);
        }else if(!continuous && changed > 0 && changed < all / 5)
        {
            // classes: the cells that changed, with their new class
            GeoMapf * d = fhgis::NewMV(o);
            for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++)
            {
                float a = first_map->data[r][c], b = o->data[r][c];
                if(!fhgis::IsMV(a) && !fhgis::IsMV(b) && std::fabs(b - a) > 1e-4f) d->data[r][c] = 1.0f;
            }
            maps.emplace_back(d);
            fhdocimg::Panel p;
            p.title = "changed cells";
            p.map = d;
            fig.outputs.push_back(p);
        }
    }
}

} // namespace

TEST(DocImages, ExamplesRunAndArePictured)
{
    RegisterAll();
    std::string dir = FHTestDir("doc_images");
    std::string imgdir = dir + "/images";
    std::filesystem::create_directories(imgdir);
    fhdocimg::Font font;
    font.Load((std::filesystem::path(FH_TEST_DATA_DIR) / "fonts" / "Inter-Regular.ttf").string());
    EXPECT_TRUE(font.Ok());
    std::unique_ptr<GeoMapf> relief(readRaster(ExampleData() + "/valley_dem.tif",0));
    ASSERT_TRUE(relief != nullptr);
    std::vector<std::string> only = Only();

    nlohmann::json manifest = nlohmann::json::array();
    std::set<std::string> done_keys;
    std::vector<std::string> failed;
    std::map<std::string,int> skipped;
    int drawn = 0;
    std::vector<const ToolInfo *> all = GetToolRegistry().All();
    // FH_DOC_RANGE=from:to: only the functions with these numbers in the list, for runs in parts
    size_t from = 0, to = (size_t)(-1), index = 0;
    if(const char * rg = std::getenv("FH_DOC_RANGE"))
    {
        std::string x = rg;
        size_t k = x.find(':');
        from = (size_t)(std::atol(x.substr(0,k).c_str()));
        if(k != std::string::npos && k + 1 < x.size()) to = (size_t)(std::atol(x.substr(k + 1).c_str()));
    }
    for(const ToolInfo * t : all)
    {
        size_t my_index = index++;
        if(my_index < from || my_index >= to) continue;
        bool script = t->id.rfind("script.",0) == 0;
        if(!script && !t->script_function) continue;
        std::string name = script? t->name : t->id;
        if(!only.empty() && std::find(only.begin(),only.end(),name) == only.end()) continue;
        if(done_keys.count(name)) continue;
        std::string work = dir + "/work/" + VarName(name) + (script? "_" + t->id.substr(t->id.rfind('.') + 1) : "");
        std::filesystem::create_directories(work);
        Example e = MakeExample(*t,work);
        if(!e.skip.empty()) { skipped[e.skip.substr(0,e.skip.find(' '))]++; continue; }
        auto t0 = std::chrono::steady_clock::now();
        Ran r = RunScript(e.run,ExampleData());
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if(!r.ok)
        {
            failed.push_back(name + " (" + t->id + "): " + r.errors + r.printed.substr(r.printed.size() > 400? r.printed.size() - 400 : 0));
            continue;
        }
        //the picture
        fhdocimg::Figure fig;
        fig.font = &font;
        fig.dem = relief.get();
        std::vector<std::unique_ptr<GeoMapf>> maps;
        std::vector<std::unique_ptr<ShapeFile>> shapes;
        auto load = [&](const std::pair<std::string,std::string> & f, std::vector<fhdocimg::Panel> & list, int color) {
            if(!std::filesystem::exists(f.second)) return;
            fhdocimg::Panel p;
            p.title = f.first;
            p.color = color;
            if(f.second.size() > 4 && f.second.substr(f.second.size() - 4) == ".tif")
            {
                maps.emplace_back(readRaster(f.second,0));
                p.map = maps.back().get();
                if(p.map == nullptr) return;
            }else
            {
                shapes.emplace_back(LoadVector(f.second));
                p.shapes = shapes.back().get();
                if(p.shapes == nullptr) return;
            }
            list.push_back(p);
        };
        int ci = 0;
        for(size_t i = 0; i < e.inputs.size() && fig.inputs.size() < 3; i++)
        {
            if(std::find(e.hide.begin(),e.hide.end(),e.inputs[i].first) != e.hide.end()) continue;
            load(e.inputs[i],fig.inputs,ci++);
        }
        for(size_t i = 0; i < e.outputs.size() && fig.outputs.size() < 3; i++) load(e.outputs[i],fig.outputs,ci++);
        DressResults(fig,e,maps);
        if(e.town)
        {
            std::unique_ptr<ShapeFile> b(LoadVector(ExampleData() + "/buildings.geojson"));
            fhdocimg::View tv;
            if(b && fhdocimg::ExtentOf(b.get(),tv)) { fig.zoom[0] = tv.x0; fig.zoom[1] = tv.y0; fig.zoom[2] = tv.x1; fig.zoom[3] = tv.y1; }
        }
        std::string image = name + ".png";
        bool ok = !fig.outputs.empty() && fig.Render(imgdir + "/" + image);
        if(!ok)
        {
            failed.push_back(name + " (" + t->id + "): no picture of the results");
            continue;
        }
        drawn++;
        done_keys.insert(name);
        manifest.push_back({{"key",e.key},{"id",t->id},{"category",t->category},{"image",image},{"code",e.code},{"seconds",sec},{"lidar",e.lidar}});
        std::cout << "[doc] " << name << " " << sec << " s" << std::endl;
    }
    std::ofstream(dir + "/doc_images.json") << manifest.dump(1);
    std::cout << "[doc] pictures: " << drawn << ", failed: " << failed.size() << std::endl;
    for(auto & kv : skipped) std::cout << "[doc] skipped (" << kv.first << "): " << kv.second << std::endl;
    for(const std::string & f : failed) std::cout << "[doc] FAILED " << f << std::endl;
    EXPECT_TRUE(failed.empty());
    EXPECT_GT(drawn,only.empty()? 40 : 0);
}

// --- charts, tables and maps of functions written by hand ---------------------------------------------------------------
//
// The functions whose result is not a map of their own: a chart (return periods, IDF curves, hydrographs, forecasts:
// the chart the function shows in the Charts panel, drawn the same way), a table (a CSV the function writes) or the
// text it prints, and tools whose maps or shapes are named in the data catalog (classifications of bands, the routes
// of a road network). The test DocImages.ChartsTablesAndMaps runs them and writes doc_charts/doc_charts.json (the
// entries of doc_images.json, with the caption, a table and the printed text); import_doc_images.mjs reads both. A
// folder of its own: ctest runs the two tests at the same time, and FHTestDir empties the folder it is given.
// In the code, @D/ is the folder of the example data and @W/ the folder of the results: as shown they are left out.

namespace
{

struct Handmade
{
    std::string key, id, category;
    std::string code;                                          // as shown (and run, with @D/ and @W/ filled in)
    std::string hidden;                                        // run after the code, not shown (saves the results)
    std::string text;                                          // the caption of the picture
    std::vector<std::pair<std::string,std::string>> inputs;    // maps or shapes drawn left of the arrow (title, file)
    std::vector<std::pair<std::string,std::string>> outputs;   // right of it
    std::string table;                                         // a CSV the example writes, shown as a table
    int table_rows = 12;                                       // rows of the table at most
    bool printed = false;                                      // show what the example prints
    std::string attribute;                                     // the result shapes coloured by this attribute
    std::map<int,std::string> classes;
    std::function<bool(std::vector<FHChart> &)> chart;         // a chart made here: for functions of the interface
};

std::string Fill(std::string s, const std::string & data, const std::string & work)
{
    for(size_t k; (k = s.find("@D/")) != std::string::npos;) s.replace(k,3,data + "/");
    for(size_t k; (k = s.find("@W/")) != std::string::npos;) s.replace(k,3,work + "/");
    return s;
}

std::string Shown(std::string s)
{
    for(const char * t : {"@D/","@W/"}) for(size_t k; (k = s.find(t)) != std::string::npos;) s.erase(k,3);
    return s;
}

// the bands of a synthetic satellite image of the valley: reflectance of the land use (forest, grass, town, water,
// crops) with a little texture of the terrain
const char * kBands =
    "Map dem = LoadMap(\"valley_dem.tif\");\n"
    "Map landuse = LoadMap(\"landuse.tif\");\n"
    "Map texture = Slope(dem) * 0.1;   // a little texture of the terrain\n"
    "Map red = (landuse == 1.0) * 0.03 + (landuse == 2.0) * 0.06 + (landuse == 3.0) * 0.16 + (landuse == 4.0) * 0.04 + (landuse == 5.0) * 0.09 + texture;\n"
    "Map nir = (landuse == 1.0) * 0.38 + (landuse == 2.0) * 0.30 + (landuse == 3.0) * 0.20 + (landuse == 4.0) * 0.02 + (landuse == 5.0) * 0.26 + texture;\n"
    "Map swir = (landuse == 1.0) * 0.14 + (landuse == 2.0) * 0.22 + (landuse == 3.0) * 0.26 + (landuse == 4.0) * 0.01 + (landuse == 5.0) * 0.24 + texture;\n"
    "DataAdd(\"red\", red); DataAdd(\"nir\", nir); DataAdd(\"swir\", swir);   // the bands in the data catalog, by name\n";

std::vector<Handmade> HandmadeExamples()
{
    std::vector<Handmade> v;
    auto add = [&](Handmade h) { v.push_back(h); };
    const std::string series = "the daily record of 30 years at the outlet of the example valley (data/examples/data/daily_series.csv: rain, temperature, discharge and the raw water level of a logger)";
    //--- charts of tools of rain, extremes and time series
    {
        Handmade h; h.key = h.id = "IDFCurves"; h.category = "Hydrology/Rainfall";
        h.code = "array<string>@ r = RunTool(\"IDFCurves\", \"file=@D/daily_series.csv; column=rain_mm; durations=24,48,72,120,240; periods=2,5,10,25,50,100\");\nPrint(r[0]);";
        h.text = "The intensity-duration-frequency curves of " + series + ". A daily record gives durations of a day and longer; with a record of 10 minutes the curves start at 10 minutes.";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "ExtremeValues"; h.category = "Statistics/Extremes";
        h.code = "array<string>@ r = RunTool(\"ExtremeValues\", \"file=@D/daily_series.csv; column=discharge_m3s; method=annual maxima gev\");\nPrint(r[0]);";
        h.text = "The return levels of the discharge in " + series + ": the yearly maxima with the fitted GEV distribution.";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "FrequencyAnalysis"; h.category = "Statistics";
        h.code = "array<string>@ r = RunTool(\"FrequencyAnalysis\", \"file=@D/annual_maxima.csv; column=discharge_m3s\");\nPrint(r[0]);";
        h.text = "Return periods of the yearly maximum discharge of 30 years (data/examples/data/annual_maxima.csv): the best of the fitted distributions, with its confidence bounds, and the values at their plotting positions.";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "StochasticRainfall"; h.category = "Hydrology/Rainfall";
        h.code = "array<string>@ r = RunTool(\"StochasticRainfall\", \"file=@D/daily_series.csv; column=rain_mm; start=2030-01-01; end=2060-01-01\");\nPrint(r[0]);";
        h.text = "A synthetic series of 30 years from the rain of " + series + ".";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "SeriesForecast"; h.category = "Statistics/Time series";
        h.code = "array<string>@ r = RunTool(\"SeriesForecast\", \"file=@D/daily_series.csv; column=temperature_c; horizon=60; period=365\");\nPrint(r[0]);";
        h.text = "A forecast of 60 days of the daily temperature in " + series + ", with the band of 90 % confidence.";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "SeriesQuality"; h.category = "Statistics/Time series";
        h.code = "array<string>@ r = RunTool(\"SeriesQuality\", \"file=@D/daily_series.csv; column=level_raw_m; min=0; flat=6; replace=interpolate; output=@W/level_checked.csv\");\nPrint(r[0]);";
        h.text = "The checks of the raw water level in " + series + ": error codes, spikes, a stuck sensor and a gap are found and filled.";
        h.printed = true;
        add(h);
    }
    {
        Handmade h; h.key = h.id = "Hydrograph"; h.category = "Hydrology/Rainfall";
        h.code = "array<string>@ r = RunTool(\"Hydrograph\", \"area=25; tc=1.5; cn=75; output=@W/hydrograph.csv\");\nPrint(r[0]);";
        h.text = "The discharge of a catchment of 25 km2 from a Chicago design storm of 3 hours (the default when no file of rain is given): the SCS unit hydrograph with a curve number of 75.";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "Statistics"; h.category = "Statistics";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nDataAdd(\"dem\", dem);\nRunTool(\"Statistics\", \"map=dem; bins=30\");";
        h.text = "The histogram of the elevation of the example valley; the statistics are in the log of the run.";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "CorrelationMatrix"; h.category = "Statistics/Time series";
        h.code = "array<string>@ r = RunTool(\"CorrelationMatrix\", \"file=@D/daily_series.csv; method=spearman; output=@W/correlations.csv\");";
        h.text = "The correlations (Spearman) between the columns of " + series + ".";
        h.table = "correlations.csv";
        add(h);
    }
    {
        Handmade h; h.key = h.id = "SunPosition"; h.category = "Terrain/Sun";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nDataAdd(\"dem\", dem);\narray<string>@ r = RunTool(\"SunPosition\", \"map=dem; date=2026-06-21; time=15:00\");\nPrint(r[0]);";
        h.text = "The position of the sun over the example valley on the afternoon of the longest day.";
        h.printed = true;
        add(h);
    }
    //--- charts of functions of the interface (not run here: the chart is made as the function makes it)
    {
        Handmade h; h.key = "ShowHistogram"; h.id = "script.ShowHistogram"; h.category = "Statistics";
        h.code = "ShowHistogram(LoadMap(\"valley_dem.tif\"), \"Elevation\", 40, \"m\");";
        h.text = "The chart in the Charts panel: the histogram of the elevation of the example valley.";
        h.chart = [](std::vector<FHChart> & out) {
            std::unique_ptr<GeoMapf> m(readRaster(ExampleData() + "/valley_dem.tif",0));
            if(!m) return false;
            std::vector<double> v;
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) if(!pcr::isMV(m->data[r][c])) v.push_back(m->data[r][c]);
            FHChart ch;
            if(!FHChartHistogram(v,"Elevation",40,"m",ch)) return false;
            out.push_back(ch);
            return true;
        };
        add(h);
    }
    {
        Handmade h; h.key = "ShowScatter"; h.id = "script.ShowScatter"; h.category = "Statistics";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nShowScatter(dem, Slope(dem), \"Slope and elevation\", \"elevation (m)\", \"slope (m/m)\");";
        h.text = "The chart in the Charts panel: the slope against the elevation of every cell of the example valley, with the straight line through them.";
        h.chart = [](std::vector<FHChart> & out) {
            std::unique_ptr<GeoMapf> m(readRaster(ExampleData() + "/valley_dem.tif",0));
            if(!m) return false;
            // the slope as Slope computes it: the steepest of the central differences, m/m
            double dx = std::fabs(m->cellSizeX());
            std::vector<double> x, y;
            for(int r = 1; r + 1 < m->nrRows(); r++) for(int c = 1; c + 1 < m->nrCols(); c++)
            {
                float z = m->data[r][c], a = m->data[r][c - 1], b = m->data[r][c + 1], d = m->data[r - 1][c], e = m->data[r + 1][c];
                if(pcr::isMV(z) || pcr::isMV(a) || pcr::isMV(b) || pcr::isMV(d) || pcr::isMV(e)) continue;
                x.push_back(z);
                y.push_back(std::sqrt(std::pow((b - a) / (2 * dx),2) + std::pow((e - d) / (2 * dx),2)));
            }
            FHChart ch;
            if(!FHChartScatter(x,y,"Slope and elevation","elevation (m)","slope (m/m)",ch)) return false;
            out.push_back(ch);
            return true;
        };
        add(h);
    }
    {
        Handmade h; h.key = "ChartShow"; h.id = "script.ChartShow"; h.category = "Interface";
        h.code = "ChartShow(\"Rain and discharge\", \"hour,rain,discharge\\n0,0,1\\n1,12,3\\n2,30,9\\n3,8,15\\n4,0,11\\n5,0,7\\n6,0,4\", \"bars=rain; y2=discharge; xlabel=hour; ylabel=mm; y2label=m3/s\");";
        h.text = "The chart in the Charts panel: the rain as bars on the left axis, the discharge as a line on the right axis.";
        h.chart = [](std::vector<FHChart> & out) {
            FHChart ch;
            std::string err;
            if(!FHChartFromCsv("Rain and discharge","hour,rain,discharge\n0,0,1\n1,12,3\n2,30,9\n3,8,15\n4,0,11\n5,0,7\n6,0,4","bars=rain; y2=discharge; xlabel=hour; ylabel=mm; y2label=m3/s",ch,err)) return false;
            out.push_back(ch);
            return true;
        };
        add(h);
    }
    //--- maps of tools that take names of the data catalog
    const std::string img = "a synthetic satellite image of the example valley (red, near infrared and short wave infrared from the land use, with a little texture of the terrain)";
    {
        Handmade h; h.key = h.id = "KMeansClusters"; h.category = "Imagery";
        h.code = std::string(kBands) + "array<string>@ r = RunTool(\"KMeansClusters\", \"bands=red,nir,swir; classes=5\");";
        h.hidden = "DataSave(r[0], \"@W/classes.tif\");";
        h.text = "Five clusters of " + img + ".";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"classes","@W/classes.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "PrincipalComponents"; h.category = "Imagery";
        h.code = std::string(kBands) + "array<string>@ r = RunTool(\"PrincipalComponents\", \"bands=red,nir,swir; components=2\");";
        h.hidden = "DataSave(r[0], \"@W/pc1.tif\"); DataSave(r[1], \"@W/pc2.tif\");";
        h.text = "The first two principal components of " + img + ".";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"first component","@W/pc1.tif"},{"second component","@W/pc2.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "Segmentation"; h.category = "Imagery";
        h.code = std::string(kBands) + "array<string>@ r = RunTool(\"Segmentation\", \"bands=red,nir,swir; threshold=0.3; min_size=20\");";
        h.hidden = "DataSave(r[0], \"@W/segments.tif\");";
        h.text = "Objects of " + img + ".";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"segments","@W/segments.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "VegetationIndex"; h.category = "Imagery";
        h.code = std::string(kBands) + "array<string>@ r = RunTool(\"VegetationIndex\", \"index=ndvi; red=red; nir=nir\");";
        h.hidden = "DataSave(r[0], \"@W/ndvi.tif\");";
        h.text = "The NDVI of " + img + ": high in the forest and the grass, low in the town, below zero on the water.";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"ndvi","@W/ndvi.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "SpectralIndices"; h.category = "Imagery/Remote sensing";
        h.code = std::string(kBands) + "Map zero = red * 0.0;\nDataAdd(\"zero\", zero);\n// the 12 bands of Sentinel-2 L2A in their order: B1 B2 B3 B4 B5 B6 B7 B8 B8A B9 B11 B12\narray<string>@ r = RunTool(\"SpectralIndices\", \"bands=zero,zero,red,red,zero,zero,zero,nir,nir,zero,swir,swir; indices=ndvi,ndbi\");";
        h.hidden = "DataSave(r[0], \"@W/ndvi.tif\"); DataSave(r[1], \"@W/ndbi.tif\");";
        h.text = "The NDVI and the built-up index NDBI of " + img + " (the green band stands in for the red one).";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"ndvi","@W/ndvi.tif"},{"ndbi","@W/ndbi.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "ReclassifyByTable"; h.category = "Map/Classes";
        h.code = "Map landuse = LoadMap(\"landuse.tif\");\nDataAdd(\"landuse\", landuse);\narray<string>@ r = RunTool(\"ReclassifyByTable\", \"map=landuse; table=1=0.12\\n2=0.035\\n3=0.015\\n4=0.03\\n5=0.05; values=value\");";
        h.hidden = "DataSave(r[0], \"@W/manning.tif\");";
        h.text = "The Manning roughness of the land use of the example valley, from a table of the classes.";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"manning","@W/manning.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "SeriesStatistics"; h.category = "Statistics/Series";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\n// the rain of five years: more each year, and more higher up\nfor(int y = 0; y < 5; y++) DataAdd(\"rain\" + y, 600.0 + y * 25.0 + (dem - 50.0) * (2.0 + y * 0.4));\narray<string>@ r = RunTool(\"SeriesStatistics\", \"maps=rain0,rain1,rain2,rain3,rain4; method=slope\");";
        h.hidden = "DataSave(\"rain0\", \"@W/rain0.tif\"); DataSave(r[0], \"@W/trend.tif\");";
        h.text = "The trend per year of five maps of yearly rain on the example valley.";
        h.inputs = {{"rain (first year)","@W/rain0.tif"}};
        h.outputs = {{"trend","@W/trend.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "TimeSeries"; h.category = "Imagery/Time series";
        h.code = "Map landuse = LoadMap(\"landuse.tif\");\nMap dem = LoadMap(\"valley_dem.tif\");\n"
                 "// the NDVI of six summers: the crops dry out year after year, the forest stays green\n"
                 "string names, dates;\nfor(int y = 0; y < 6; y++)\n{\n"
                 "    DataAdd(\"ndvi\" + y, (landuse == 1.0) * 0.82 + (landuse == 2.0) * (0.65 - y * 0.01) + (landuse == 5.0) * (0.72 - y * 0.07) + (landuse == 3.0) * 0.2 + Slope(dem) * (0.5 + y * 0.2));\n"
                 "    names += (y > 0? \",\" : \"\") + \"ndvi\" + y;\n    dates += (y > 0? \",\" : \"\") + (2020 + y) + \"-07-15\";\n}\n"
                 "array<string>@ r = RunTool(\"TimeSeries\", \"maps=\" + names + \"; dates=\" + dates + \"; method=trend\");";
        h.hidden = "DataSave(\"ndvi0\", \"@W/ndvi0.tif\"); DataSave(r[0], \"@W/trend.tif\");";
        h.text = "The trend per year (Theil-Sen) of the NDVI of six summers on the example valley: the crops lose their green, the forest does not.";
        h.inputs = {{"ndvi of 2020","@W/ndvi0.tif"}};
        h.outputs = {{"trend (per year)","@W/trend.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "MultiCriteria"; h.category = "Statistics/Series";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nMap landuse = LoadMap(\"landuse.tif\");\nDataAdd(\"slope\", Slope(dem));\nDataAdd(\"height\", dem);\nDataAdd(\"open\", (landuse == 2.0) + (landuse == 5.0));\n// where to build: flat, high above the river, on open land\narray<string>@ r = RunTool(\"MultiCriteria\", \"maps=slope,height,open; weights=0.4,0.4,0.2; invert=slope\");";
        h.hidden = "DataSave(r[0], \"@W/suitability.tif\");";
        h.text = "The suitability for building in the example valley: flat (low slope), high above the river and on open land, weighted 0.4, 0.4 and 0.2.";
        h.inputs = {{"dem","@D/valley_dem.tif"},{"landuse","@D/landuse.tif"}};
        h.outputs = {{"suitability","@W/suitability.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "FillMissing"; h.category = "Data/Interpolation";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nMap holes = ClipToPolygons(dem, Erase(LoadVector(\"districts.geojson\"), Buffer(LoadVector(\"rain_gauges.geojson\"), 250.0)));\nDataAdd(\"holes\", holes);\narray<string>@ r = RunTool(\"FillMissing\", \"map=holes; distance=50; smoothing=2\");";
        h.hidden = "DataSave(\"holes\", \"@W/holes.tif\"); DataSave(r[0], \"@W/filled.tif\");";
        h.text = "Holes of 250 m in the elevation of the example valley, filled from the values around them.";
        h.inputs = {{"elevation with holes","@W/holes.tif"}};
        h.outputs = {{"filled","@W/filled.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "Interpolate"; h.category = "Data/Interpolation";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nDataAdd(\"gauges\", LoadVector(\"rain_gauges.geojson\"));\nDataAdd(\"grid\", dem * 0.0);\narray<string>@ r = RunTool(\"Interpolate\", \"points=gauges; attribute=rain_mm; reference=grid; method=inverse distance; radius=0\");";
        h.hidden = "DataSave(r[0], \"@W/rain.tif\");";
        h.text = "The rain of an event at the 14 rain gauges of the example valley, interpolated by inverse distance.";
        h.inputs = {{"rain gauges","@D/rain_gauges.geojson"}};
        h.outputs = {{"rain (mm)","@W/rain.tif"}};
        h.attribute = "rain_mm";
        add(h);
    }
    //--- classifications of the bands, with training areas from the land use
    const std::string training = "Map training = landuse * (Rasterize(landuse * 0.0, Buffer(LoadVector(\"rain_gauges.geojson\"), 220.0), \"rain_mm\") > 0.0);   // training areas: the land use in circles around the 14 gauges\nDataAdd(\"training\", training);\n";
    {
        Handmade h; h.key = h.id = "GaussianMixture"; h.category = "Imagery/Classification";
        h.code = std::string(kBands) + "array<string>@ r = RunTool(\"GaussianMixture\", \"bands=red,nir,swir; classes=5\");";
        h.hidden = "DataSave(r[0], \"@W/classes.tif\");";
        h.text = "Five clusters of " + img + " as a mixture of Gaussians.";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"classes","@W/classes.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "MaximumLikelihood"; h.category = "Imagery";
        h.code = std::string(kBands) + training + "array<string>@ r = RunTool(\"MaximumLikelihood\", \"bands=red,nir,swir; training=training\");";
        h.hidden = "DataSave(\"training\", \"@W/training.tif\"); DataSave(r[0], \"@W/classes.tif\");";
        h.text = "The classes of " + img + " from training areas in circles around the rain gauges.";
        h.inputs = {{"training areas","@W/training.tif"}};
        h.outputs = {{"landuse","@W/classes.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "ContextualClassification"; h.category = "Imagery/Classification";
        h.code = std::string(kBands) + training + "array<string>@ r = RunTool(\"ContextualClassification\", \"bands=red,nir,swir; training=training; beta=1.5\");";
        h.hidden = "DataSave(\"training\", \"@W/training.tif\"); DataSave(r[0], \"@W/classes.tif\");";
        h.text = "The classes of " + img + " from training areas around the rain gauges, with the context of the neighbours.";
        h.inputs = {{"training areas","@W/training.tif"}};
        h.outputs = {{"landuse","@W/classes.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "FuzzyRules"; h.category = "Imagery/Classification";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nDataAdd(\"slope\", Slope(dem) * 100.0);   // (%)\nDataAdd(\"height\", dem);\n"
                 "array<string>@ r = RunTool(\"FuzzyRules\", \"variables=slope = slope, height = height; "
                 "sets=slope: flat = 0 0 1.5 3, steep = 2.5 5 100 100 | height: low = 0 0 56 62, high = 60 70 500 500; "
                 "rules=floodplain = slope.flat & height.low, hillslope = slope.steep, plateau = slope.flat & height.high\");";
        h.hidden = "DataSave(r[0], \"@W/classes.tif\"); DataSave(r[1], \"@W/truth.tif\");";
        h.text = "Landforms of the example valley from fuzzy rules of the slope and the elevation: floodplain (flat and low), hillslope (steep) and plateau (flat and high), with the truth of the rule.";
        h.inputs = {{"dem","@D/valley_dem.tif"}};
        h.outputs = {{"classes","@W/classes.tif"},{"truth","@W/truth.tif"}};
        h.classes = {{1,"floodplain"},{2,"hillslope"},{3,"plateau"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "CloudMask"; h.category = "Imagery/Remote sensing";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nMap landuse = LoadMap(\"landuse.tif\");\n"
                 "Map cloud = Rasterize(dem * 0.0, Buffer(LoadVector(\"rain_gauges.geojson\"), 160.0), \"rain_mm\") > 0.0;   // clouds over the gauges\n"
                 "DataAdd(\"blue\", 0.03 + (landuse == 3.0) * 0.08 + cloud * 0.5);\nDataAdd(\"green\", 0.05 + (landuse == 3.0) * 0.08 + cloud * 0.5);\n"
                 "DataAdd(\"red\", 0.04 + (landuse == 3.0) * 0.12 + cloud * 0.5);\nDataAdd(\"nir\", 0.30 - (landuse == 4.0) * 0.28 + cloud * 0.3);\n"
                 "array<string>@ r = RunTool(\"CloudMask\", \"kind=spectral; bands=blue,green,red,nir; buffer=40\");";
        h.hidden = "DataSave(\"red\", \"@W/red.tif\"); DataSave(r[0], \"@W/mask.tif\");";
        h.text = "Clouds found from the reflectances of a synthetic image of the example valley (bright and white is cloud), grown by 40 m.";
        h.inputs = {{"red","@W/red.tif"}};
        h.outputs = {{"cloud mask","@W/mask.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "UrbanGrowth"; h.category = "Landscape";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nMap landuse = LoadMap(\"landuse.tif\");\n"
                 "DataAdd(\"town\", landuse == 3.0);\nDataAdd(\"slope\", Slope(dem));\nDataAdd(\"height\", dem - 50.0);\nDataAdd(\"open\", (landuse == 2.0) + (landuse == 5.0));\n"
                 "// the potential: flat, low and near the town; no growth on water and in the forest\n"
                 "array<string>@ r = RunTool(\"UrbanGrowth\", \"developed=town; predictors=slope,height; coefficients=-2, -40, -0.05, 3; mask=open; steps=10; demand=150\");";
        h.hidden = "DataSave(r[1], \"@W/developed.tif\"); DataSave(r[2], \"@W/potential.tif\"); DataSave(\"town\", \"@W/town.tif\");";
        h.text = "Ten steps of growth of the town of the example valley, as patches on open land where the potential (flat, low, near the town) is high.";
        h.inputs = {{"town now","@W/town.tif"}};
        h.outputs = {{"developed","@W/developed.tif"},{"potential","@W/potential.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "GridExtremes"; h.category = "Statistics/Extremes";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nstring names;\n"
                 "for(int y = 0; y < 25; y++)\n{\n    // the largest rain of a year: a Gumbel sample, more higher up\n"
                 "    double u = ((y * 0.6180339 + 0.1) % 1.0) * 0.9 + 0.05;\n    double g = -log(-log(u));\n"
                 "    DataAdd(\"max\" + y, (40.0 + 12.0 * g) * (1.0 + (dem - 50.0) * (0.01 + 0.0004 * y)));\n    names += (y > 0? \",\" : \"\") + \"max\" + y;\n}\n"
                 "array<string>@ r = RunTool(\"GridExtremes\", \"maxima=\" + names + \"; dist=gumbel; periods=10,100; parameters=false\");";
        h.hidden = "DataSave(\"max0\", \"@W/max0.tif\"); DataSave(r[0], \"@W/l10.tif\"); DataSave(r[1], \"@W/l100.tif\");";
        h.text = "Maps of the 10 and 100 year rain from 25 maps of yearly maxima on the example valley (a Gumbel distribution per cell).";
        h.inputs = {{"maximum of a year (mm)","@W/max0.tif"}};
        h.outputs = {{"10 years (mm)","@W/l10.tif"},{"100 years (mm)","@W/l100.tif"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "Correlation"; h.category = "Statistics";
        h.code = "Map observed = LoadMap(\"valley_dem.tif\");\nMap modelled = observed * 0.98 + 1.5 + Slope(observed) * 30.0;   // a model with a bias that grows on slopes\n"
                 "DataAdd(\"observed\", observed);\nDataAdd(\"modelled\", modelled);\narray<string>@ r = RunTool(\"Correlation\", \"a=observed; b=modelled\");\nPrint(r[0]);";
        h.hidden = "DataSave(\"modelled\", \"@W/modelled.tif\"); DataSave(r[0], \"@W/difference.tif\");";
        h.text = "A modelled elevation compared with the observed one, cell by cell: the statistics are printed, the difference is a map.";
        h.inputs = {{"observed","@D/valley_dem.tif"},{"modelled","@W/modelled.tif"}};
        h.outputs = {{"difference (b - a)","@W/difference.tif"}};
        h.printed = true;
        add(h);
    }
    {
        Handmade h; h.key = h.id = "FireSpread"; h.category = "Hazard/Wildfire";
        h.code = "Map dem = LoadMap(\"valley_dem.tif\");\nMap landuse = LoadMap(\"landuse.tif\");\n"
                 "// the land use in ESA WorldCover codes: trees 10, grass 30, cropland 40, built-up 50, water 80\n"
                 "DataAdd(\"cover\", (landuse == 1.0) * 10.0 + (landuse == 2.0) * 30.0 + (landuse == 5.0) * 40.0 + (landuse == 3.0) * 50.0 + (landuse == 4.0) * 80.0);\n"
                 "DataAdd(\"dem\", dem);\n"
                 "DataAdd(\"start\", Rasterize(dem * 0.0, Buffer(SelectByAttribute(LoadVector(\"rain_gauges.geojson\"), \"id = 2\"), 60.0), \"rain_mm\") > 0.0);   // a fire starts at gauge 3\n"
                 "array<string>@ r = RunTool(\"FireSpread\", \"dem=dem; landcover=cover; ignition_map=start; duration=12; wind_speed=12; wind_from=225; humidity=10; curing=100\");";
        h.hidden = "DataSave(\"cover\", \"@W/cover.tif\"); DataSave(r[0], \"@W/arrival.tif\"); DataSave(r[2], \"@W/intensity.tif\");";
        h.text = "A fire of 12 hours on the example valley, started at one of the gauges, with a dry wind of 12 m/s from the south west: the arrival time of the fire and its intensity.";
        h.inputs = {{"landuse","@D/landuse.tif"}};
        h.outputs = {{"arrival (hours)","@W/arrival.tif"},{"intensity (kW/m)","@W/intensity.tif"}};
        add(h);
    }
    //--- routes over the roads
    const std::string net = "Shapes@ roads = CleanLines(LoadVector(\"roads.geojson\"));   // split where the roads cross, so they connect\nDataAdd(\"roads\", roads);\n";
    {
        Handmade h; h.key = h.id = "Route"; h.category = "Vector/Networks";
        h.code = net + "array<string>@ r = RunTool(\"Route\", \"network=roads; from_x=690005; from_y=5699445; to_x=692775; to_y=5697095\");";
        h.hidden = "DataSave(r[0], \"@W/route.gpkg\");";
        h.text = "The fastest route over the roads of the example valley, from the west end of the valley road to the south end of the town street.";
        h.inputs = {{"roads","@D/roads.geojson"}};
        h.outputs = {{"route","@W/route.gpkg"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "TravelTime"; h.category = "Vector/Networks";
        h.code = net + "DataAdd(\"stations\", LoadVector(\"outlets.geojson\"));\narray<string>@ r = RunTool(\"TravelTime\", \"network=roads; origins=stations\");";
        h.hidden = "DataSave(r[0], \"@W/time.gpkg\");";
        h.text = "The travel time over the roads of the example valley from the three stations along the river.";
        h.inputs = {{"roads","@D/roads.geojson"},{"stations","@D/outlets.geojson"}};
        h.outputs = {{"travel time","@W/time.gpkg"}};
        add(h);
    }
    {
        Handmade h; h.key = h.id = "Evacuation"; h.category = "Vector/Networks";
        h.code = net + "DataAdd(\"shelters\", LoadVector(\"outlets.geojson\"));\nDataAdd(\"houses\", LoadVector(\"buildings.geojson\"));\n"
                 "DataAdd(\"depth\", max(LoadMap(\"valley_dem.tif\") * 0.0, 56.0 - LoadMap(\"valley_dem.tif\")));   // a flood that blocks roads\n"
                 "array<string>@ r = RunTool(\"Evacuation\", \"network=roads; hazard=depth; threshold=0.3; people=houses; shelters=shelters\");";
        h.hidden = "DataSave(r[0], \"@W/people.gpkg\");";
        h.text = "For every building of the town of the example valley: the travel time to the nearest of three shelters over the roads that a flood leaves open.";
        h.inputs = {{"roads","@D/roads.geojson"},{"shelters","@D/outlets.geojson"}};
        h.outputs = {{"travel time","@W/people.gpkg"}};
        h.attribute = "time_min";
        add(h);
    }
    return v;
}

// the first rows of a CSV file as a table (numbers with at most 3 decimals)
nlohmann::json TableOf(const std::string & file, int rows)
{
    std::ifstream f(file);
    std::string line;
    nlohmann::json t = {{"columns",nlohmann::json::array()},{"rows",nlohmann::json::array()}};
    auto cells = [](const std::string & l) { std::vector<std::string> c; std::stringstream ss(l); std::string x; while(std::getline(ss,x,',')) { while(!x.empty() && (x.back() == '\r' || x.back() == ' ')) x.pop_back(); c.push_back(x); } return c; };
    if(!std::getline(f,line)) return t;
    for(const std::string & c : cells(line)) t["columns"].push_back(c);
    int n = 0;
    while(n < rows && std::getline(f,line))
    {
        nlohmann::json r = nlohmann::json::array();
        for(std::string c : cells(line))
        {
            char * end = nullptr;
            double d = std::strtod(c.c_str(),&end);
            if(!c.empty() && end != nullptr && *end == 0 && c.find('.') != std::string::npos)
            {
                char b[32];
                std::snprintf(b,32,"%.3f",d);
                c = b;
                while(c.back() == '0') c.pop_back();
                if(c.back() == '.') c.pop_back();
            }
            r.push_back(c);
        }
        t["rows"].push_back(r);
        n++;
    }
    return t;
}

} // namespace

void FHRegisterServiceTools();

TEST(DocImages, ChartsTablesAndMaps)
{
    RegisterAll();
    FHRegisterServiceTools();   // (the tools of time series, extremes and frequencies)
    std::string dir = FHTestDir("doc_charts");
    std::string imgdir = dir + "/images";
    std::filesystem::create_directories(imgdir);
    fhdocimg::Font font;
    font.Load((std::filesystem::path(FH_TEST_DATA_DIR) / "fonts" / "Inter-Regular.ttf").string());
    ASSERT_TRUE(font.Ok());
    std::unique_ptr<GeoMapf> relief(readRaster(ExampleData() + "/valley_dem.tif",0));
    ASSERT_TRUE(relief != nullptr);
    std::vector<std::string> only = Only();
    //the charts of the tools: as the Charts panel gets them
    auto charts = std::make_shared<std::vector<FHChart>>();
    auto chart_mtx = std::make_shared<std::mutex>();
    auto old_hook = fhstats::ChartHook();
    fhstats::ChartHook() = [charts,chart_mtx](const std::string & t, const std::string & csv, const std::string & o) {
        FHChart ch;
        std::string err;
        if(!FHChartFromCsv(t,csv,o,ch,err)) return;
        std::lock_guard<std::mutex> l(*chart_mtx);
        charts->push_back(ch);
    };
    nlohmann::json manifest = nlohmann::json::array();
    std::vector<std::string> failed;
    int drawn = 0;
    for(const Handmade & h : HandmadeExamples())
    {
        if(!only.empty() && std::find(only.begin(),only.end(),h.key) == only.end()) continue;
        std::string work = dir + "/work/hand_" + h.key;
        std::filesystem::create_directories(work);
        { std::lock_guard<std::mutex> l(*chart_mtx); charts->clear(); }
        std::vector<FHChart> made;
        std::string printed;
        auto t0 = std::chrono::steady_clock::now();
        if(h.chart)
        {
            if(!h.chart(made)) { failed.push_back(h.key + ": no chart"); continue; }
        }else
        {
            std::string run = "void main()\n{\n" + Fill(h.code,ExampleData(),work) + "\n" + Fill(h.hidden,ExampleData(),work) + "\n}\n";
            Ran r = RunScript(run,ExampleData());
            if(!r.ok) { failed.push_back(h.key + ": " + r.errors + r.printed.substr(r.printed.size() > 400? r.printed.size() - 400 : 0)); continue; }
            printed = r.printed;
            std::lock_guard<std::mutex> l(*chart_mtx);
            made = *charts;
        }
        double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        nlohmann::json images = nlohmann::json::array();
        //the charts
        for(size_t i = 0; i < made.size() && i < 2; i++)
        {
            std::string image = h.key + (i == 0? "" : "_" + std::to_string(i + 1)) + ".png";
            if(fhdocimg::RenderChart(made[i],font,imgdir + "/" + image)) images.push_back(image);
            else failed.push_back(h.key + ": the chart " + made[i].title + " was not drawn");
        }
        //the maps and shapes
        if(!h.outputs.empty())
        {
            fhdocimg::Figure fig;
            fig.font = &font;
            fig.dem = relief.get();
            std::vector<std::unique_ptr<GeoMapf>> maps;
            std::vector<std::unique_ptr<ShapeFile>> shapes;
            int ci = 0;
            auto load = [&](const std::pair<std::string,std::string> & f, std::vector<fhdocimg::Panel> & list) {
                std::string file = Fill(f.second,ExampleData(),work);
                if(!std::filesystem::exists(file)) { failed.push_back(h.key + ": no file " + Shown(f.second)); return; }
                fhdocimg::Panel p;
                p.title = f.first;
                p.color = ci++;
                if(file.size() > 4 && file.substr(file.size() - 4) == ".tif")
                {
                    maps.emplace_back(readRaster(file,0));
                    p.map = maps.back().get();
                    if(p.map == nullptr) return;
                    auto ic = InputClasses().find(f.first == "training areas"? "landuse" : f.first);
                    if(ic != InputClasses().end()) p.class_names = ic->second;
                    // cells outside the training areas, 0 for the tool, are left blank in the picture
                    if(f.first == "training areas") { GeoMapf * t = maps.back().get(); for(int r = 0; r < t->nrRows(); r++) for(int c = 0; c < t->nrCols(); c++) if(t->data[r][c] == 0.0f) pcr::setMV(t->data[r][c]); }
                }else
                {
                    shapes.emplace_back(LoadVector(file));
                    p.shapes = shapes.back().get();
                    if(p.shapes == nullptr) return;
                    if(!h.attribute.empty() && AttributesOf(p.shapes).count(h.attribute)) p.attribute = h.attribute;
                }
                list.push_back(p);
            };
            for(const auto & f : h.inputs) load(f,fig.inputs);
            for(const auto & f : h.outputs) load(f,fig.outputs);
            for(fhdocimg::Panel & p : fig.outputs)
            {
                if(p.shapes == nullptr) continue;
                for(const fhdocimg::Panel & q : fig.inputs) if(q.shapes != nullptr) { p.under = q.shapes; break; }
                if(p.attribute.empty())
                {
                    for(const std::string & a : AttributesOf(p.shapes))
                    {
                        fhdocimg::AttributeColors ac = fhdocimg::ColorsOf(p.shapes,a);
                        if(ac.numeric && !ac.colors.empty() && a != "fid" && a != "id") { p.attribute = a; break; }
                    }
                }
            }
            if(!h.classes.empty()) for(fhdocimg::Panel & p : fig.outputs) if(p.map != nullptr) p.class_names = h.classes;
            std::string image = h.key + (images.empty()? "" : "_map") + ".png";
            if(!fig.outputs.empty() && fig.Render(imgdir + "/" + image)) images.push_back(image);
            else failed.push_back(h.key + ": no picture of the results");
        }
        nlohmann::json table;
        if(!h.table.empty())
        {
            table = TableOf(work + "/" + h.table,h.table_rows);
            if(table["rows"].empty()) failed.push_back(h.key + ": the table " + h.table + " is empty");
        }
        if(images.empty() && table.is_null() && !h.printed) { failed.push_back(h.key + ": nothing to show"); continue; }
        nlohmann::json m = {{"key",h.key},{"id",h.id},{"category",h.category},{"code",Shown(h.code)},{"seconds",sec},{"lidar",false},{"text",h.text}};
        if(const ToolInfo * t = GetToolRegistry().Find(h.id)) m["title"] = t->name;
        if(!images.empty()) m["image"] = images[0];
        if(images.size() > 1) m["images"] = images;
        if(!table.is_null()) m["table"] = table;
        if(h.printed)
        {
            std::string p = printed;
            if(p.size() > 1500) p = p.substr(0,1500) + "\n...";
            m["printed"] = p;
        }
        manifest.push_back(m);
        drawn++;
        std::cout << "[doc] " << h.key << " " << sec << " s, " << images.size() << " pictures" << std::endl;
    }
    fhstats::ChartHook() = old_hook;
    std::ofstream(dir + "/doc_charts.json") << manifest.dump(1);
    std::cout << "[doc] charts, tables and maps: " << drawn << ", failed: " << failed.size() << std::endl;
    for(const std::string & f : failed) std::cout << "[doc] FAILED " << f << std::endl;
    EXPECT_TRUE(failed.empty());
}
