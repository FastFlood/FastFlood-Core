// The registration of the tools of fh3dtools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fh3dtools.h"

void FHRegisterModel3DTools()
{
    using namespace fhgis;
    const std::string cat = "3D";

    Add("Export3DModel","Export a 3D model (glTF)",cat,"A 3D model of the place as a glTF file (.glb, or .gltf), for Blender, web viewers, Cesium, game engines or 3D printing: the terrain (colored by height, by a map draped over it such as a hazard map, or textured with an image such as an aerial photo), water (a map of depth, or of the level of the water, shown where it is deeper than water_min, as a transparent surface), buildings (polygons raised from the lowest terrain under them to the attribute height, or building:levels times 3 m, or default_height) and trees (points, or the cells of a map of tree cover every tree_spacing m, with trunks and crowns of tree_height or the attribute height of the points). Heights are exaggerated by exaggeration. The coordinates are metres around the middle of the elevation (east, up, south); the place is kept in the file, so Import3DModel puts the model back at its place. At most max_cells cells of the elevation are used (coarser for larger maps). In scripts the type Model3D builds models part by part.",
        {"3d","gltf","glb","model","export","blender","cesium","mesh","terrain","buildings","trees","visualisation","print"},
        {ParamData("dem","The elevation","Map"),ParamFile("file","The file to write (.glb or .gltf)","glb;gltf",true),
         ParamData("drape","A map to color the terrain with (empty: colors of height)","Map",true),[](){ ToolParam p = ParamFile("image","An image to put on the terrain (aerial photo, map; any GDAL format; empty: colors)","tif;tiff;jpg;png;jp2;vrt"); p.optional = true; return p; }(),
         ParamData("water","Water depth (or level)","Map",true),ParamChoice("water_values","The water map is",{"depth","level"},"depth"),ParamNumber("water_min","Least depth that shows",0.05,0.0,1e6,"m"),
         ParamData("buildings","Buildings (polygons)","Shapes",true),ParamText("height_attribute","Attribute with the height of a building or tree","height"),ParamNumber("default_height","Height of buildings without one",8.0,0.0,1000.0,"m"),
         ParamData("trees","Trees (points)","Shapes",true),ParamData("tree_cover","Tree cover (cells > 0 have trees)","Map",true),ParamNumber("tree_spacing","Distance between trees in tree cover",10.0,0.5,10000.0,"m"),
         ParamNumber("tree_height","Height of trees without one",12.0,0.5,200.0,"m"),ParamInteger("max_trees","At most this many trees",20000,0,1000000),
         ParamNumber("exaggeration","Vertical exaggeration",1.0,0.01,100.0),ParamInteger("max_cells","At most this many cells of the elevation",1000000,1000,50000000)},
        {},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation");
            if(dem == nullptr) return false;
            std::string file = ctx.args.GetText("file","");
            if(file.empty()) { ctx.error = "Give the file to write (file=..., .glb or .gltf)"; return false; }
            fh3d::Frame fr;
            fr.Init(dem,ctx.args.GetNumber("exaggeration",1.0));
            int step = fh3d::StepFor(dem,ctx.args.GetNumber("max_cells",1e6));
            FHModel3D model;
            model.geo = fr.g;
            std::string err;
            FHMesh3D terrain;
            if(!fh3d::TerrainMesh(dem,fr,step,ctx.args.GetData<GeoMapf>("drape"),ctx.args.GetText("image",""),terrain,err)) { ctx.error = err; return false; }
            std::string report = std::to_string(terrain.index.size() / 3) + " triangles of terrain";
            model.meshes.push_back(std::move(terrain));
            if(GeoMapf * w = ctx.args.GetData<GeoMapf>("water"))
            {
                FHMesh3D water;
                if(!fh3d::WaterMesh(dem,w,ctx.args.GetText("water_values","depth") == "level",ctx.args.GetNumber("water_min",0.05),fr,step,water,err)) { ctx.error = err; return false; }
                report += ", " + std::to_string(water.index.size() / 3) + " of water";
                if(!water.index.empty()) model.meshes.push_back(std::move(water));
            }
            std::string hattr = ctx.args.GetText("height_attribute","height");
            if(ShapeFile * b = ctx.args.GetData<ShapeFile>("buildings"))
            {
                bool warped = false;
                ShapeFile * bw = LikeMap(b,dem,warped);
                size_t n = 0;
                FHMesh3D bm = fh3d::Buildings(bw,dem,fr,hattr,ctx.args.GetNumber("default_height",8.0),n);
                Free(bw,warped);
                report += ", " + std::to_string(n) + " buildings";
                if(!bm.index.empty()) model.meshes.push_back(std::move(bm));
            }
            double th = ctx.args.GetNumber("tree_height",12.0);
            std::vector<fh3d::Tree> trees;
            if(ShapeFile * t = ctx.args.GetData<ShapeFile>("trees")) trees = fh3d::TreesOfPoints(t,dem,hattr,th);
            if(GeoMapf * tc = ctx.args.GetData<GeoMapf>("tree_cover"))
            {
                if(!SameGrid(tc,dem)) { ctx.error = "The tree cover needs the grid of the elevation"; return false; }
                std::vector<fh3d::Tree> c = fh3d::TreesOfCover(tc,dem,fr,ctx.args.GetNumber("tree_spacing",10.0),th);
                trees.insert(trees.end(),c.begin(),c.end());
            }
            if(!trees.empty())
            {
                size_t n = 0;
                FHMesh3D tm = fh3d::TreesMesh(trees,dem,fr,(size_t)(std::max(0.0,ctx.args.GetNumber("max_trees",20000))),n);
                report += ", " + std::to_string(n) + " trees";
                if(!tm.index.empty()) model.meshes.push_back(std::move(tm));
            }
            if(!FHWriteGltf(model,file,err)) { ctx.error = err; return false; }
            ctx.Log(report);
            ctx.result_text = file + ": " + report;
            return true;
        });

    Add("Import3DModel","Import a 3D model (glTF)",cat,"The triangles of a glTF model (.glb, .gltf; from Export3DModel, Blender, photogrammetry or a city model) onto a grid: the highest surface in every cell (a surface model: terrain with buildings and trees, for example for buildings as obstacles for water) and the lowest. A model made by Export3DModel knows its place; other models are in metres (y up) around the origin given (origin_x, origin_y in the coordinates of the reference map or crs, origin_z in m). The grid: that of the reference map, or the extent of the model with cell_size.",
        {"3d","gltf","glb","model","import","mesh","surface model","dsm","buildings","rasterize","photogrammetry"},
        {ParamFile("file","The model (.glb or .gltf)","glb;gltf"),ParamData("reference","The grid of the output (empty: the extent of the model)","Map",true),
         ParamNumber("cell_size","Size of the cells without a reference map (units of the coordinates)",1.0,0.0),
         ParamNumber("origin_x","Origin of a model from another program: x",0.0),ParamNumber("origin_y","Origin: y",0.0),ParamNumber("origin_z","Origin: height",0.0),
         ParamText("crs","Coordinate system of the origin (EPSG:xxxx or WKT; empty: that of the reference map)","")},
        {ToolOutput("surface","Map","The highest surface"),ToolOutput("base","Map","The lowest surface")},
        [](ToolContext & ctx)
        {
            std::vector<FHTriangle3D> tris;
            FHGeoRef3D g;
            std::string err;
            if(!FHReadGltf(ctx.args.GetText("file",""),tris,g,err)) { ctx.error = err; return false; }
            GeoMapf * ref = ctx.args.GetData<GeoMapf>("reference");
            if(!g.known)
            {
                g.x0 = ctx.args.GetNumber("origin_x",0.0);
                g.y0 = ctx.args.GetNumber("origin_y",0.0);
                g.z0 = ctx.args.GetNumber("origin_z",0.0);
                std::string crs = ctx.args.GetText("crs","");
                g.crs = !crs.empty()? GeoProjection::FromString(crs).GetWKT() : (ref? ref->projectionstring() : std::string());
                GeoProjection p = GeoProjection::FromString(g.crs);
                g.geographic = p.IsValid() && !p.IsGeneric() && !p.IsProjected();
                g.mx = g.geographic? 111320.0 * std::cos(g.y0 * 3.14159265358979 / 180.0) : 1.0;
                g.my = g.geographic? 110540.0 : 1.0;
                g.exaggeration = 1.0;
            }
            GeoMapf * top = nullptr, * bot = nullptr;
            size_t hit = 0;
            if(!fh3d::Surfaces(tris,g,ref,ctx.args.GetNumber("cell_size",1.0),top,bot,hit,err)) { ctx.error = err; return false; }
            char b[200];
            std::snprintf(b,sizeof(b),"%zu triangles; %zu cells covered%s",tris.size(),hit,g.known? "" : " (the origin as given)");
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(top,"surface","Surface of the model","Import3DModel");
            ctx.Output(bot,"base","Lowest surface of the model","Import3DModel");
            return true;
        });
}
