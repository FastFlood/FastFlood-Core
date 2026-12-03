#ifndef SCRIPTGEOALGORITHMS_H
#define SCRIPTGEOALGORITHMS_H


#include "../geospatial/map/map.h"
#include "../geospatial/map/maptrigonometrics.h"
#include "../algorithms/rasteralgorithms/mapstats.h"

#include "scriptobjectbase.h"
#include "functional"
#include "../algorithms/rasteralgorithms/vectorize.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../geospatial/map/algorithms.h"
#include "../algorithms/rasteralgorithms/rastercontour.h"
#include "../geospatial/shape/voronoi.h"
#include "../algorithms/rasteralgorithms/shapevoronoi.h"
#include "../algorithms/rasteralgorithms/gridresample.h"
#include "../algorithms/rasteralgorithms/floodextend.h"

inline void RegisterScriptGeoAlgorithms(ScriptEngine* engine)
{

    int r = engine->RegisterGlobalFunction("Map @+Rasterize(const Map &in s, Shapes &in s,string attribute = "", bool burn = false, float burn_value = 1.0, bool invert = false, bool all_touched = false, bool add = false)", asFUNCTION( RasterizeGetCopy),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Shapes @+Vectorize(const Map &in s,string attributename = \"value\", bool diagonal = false)", asFUNCTION( Vectorize),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Shapes @+VectorizePoints(const Map &in s,string attributename = \"id\")", asFUNCTION( VectorizePoints),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Shapes @+RasterContour(const Map &in s,float interval, float start, string attributename = \"value\")", asFUNCTIONPR( RasterContour,(cTMapf *,float,float,std::string),ShapeFile*),  asCALL_CDECL);


    r = engine->RegisterGlobalSTDFunction("Map @+RasterWarp(const Map &in target,array<Map> &in sources, string interpolation = \"bilinear\")", GetFuncConvert(static_cast<cTMapf* (*)(cTMapf*,std::vector<cTMapf*>,std::string)>(&RasterWarpGetCopy)));
    r = engine->RegisterGlobalFunction("Map @+RasterWarp(const Map &in target,const Map &in sources, string interpolation = \"bilinear\")", asFUNCTIONPR( RasterWarpGetCopy,(cTMapf *,cTMapf*,std::string),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalSTDFunction("Map @+RasterMerge(array<Map> &in sources, string interpolation = \"bilinear\")", GetFuncConvert(static_cast<cTMapf* (*)(std::vector<cTMapf*>,std::string)>(&RasterMerge)));

    r = engine->RegisterGlobalFunction("Shapes @+VectorWarp(Shapes &in source,GeoProjection &in CRS)", asFUNCTIONPR( VectorWarp,(ShapeFile*,GeoProjection *),ShapeFile *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Shapes @+Segmentize(Shapes &in source,float distancemax)", asFUNCTIONPR( Segmentize,(ShapeFile *,float),ShapeFile *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Shapes @+Simplify(Shapes &in source,float distancethreshold)", asFUNCTIONPR( Simplify,(ShapeFile *,float),ShapeFile *),  asCALL_CDECL);

    r = engine->RegisterGlobalFunction("Shapes @+Voronoi(Shapes &in source,bool centroids = true)", asFUNCTIONPR( Vonoroi,(ShapeFile *,bool),ShapeFile *),  asCALL_CDECL);
    //physics-based extension of an observed flood extent with the terrain (0 dry, 1 observed, 2 added), and its depth
    r = engine->RegisterGlobalFunction("Map @+PhysicsExtendFloodObservedExtent(const Map &in DEM,const Map &in Observed, float falloff = 0.5, float maxdistance = 5000.0, int window = 5)", asFUNCTIONPR( PhysicsExtendFloodObservedExtent,(cTMapf *,cTMapf *,float,float,int),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+PhysicsFloodObservedDepth(const Map &in DEM,const Map &in Observed, float falloff = 0.5, float maxdistance = 5000.0, int window = 5)", asFUNCTIONPR( PhysicsFloodObservedDepth,(cTMapf *,cTMapf *,float,float,int),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Shapes @+VectorToPoints(Shapes &in source,bool centroids = true, float extentscale = 1.0)", asFUNCTIONPR( ShapeToPoints,(ShapeFile *,bool,float),ShapeFile *),  asCALL_CDECL);

    r = engine->RegisterGlobalSTDFunction("array<Map> @RasterProject(array<Map> &in source,GeoProjection &in CRS,string interpolation = \"bilinear\")", asFUNCTIONPRCONV( RasterProject,(std::vector<cTMapf*>,GeoProjection*,std::string),std::vector<cTMapf*>),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+RasterProject(const Map &in source,GeoProjection &in CRS,string interpolation = \"bilinear\")", asFUNCTIONPR( RasterProject,(cTMapf*,GeoProjection*,std::string),cTMapf*),  asCALL_CDECL);



    r = engine->RegisterGlobalFunction("Map @+ResampleLinear(const Map &in vals, float scale)",asFUNCTIONPR( ReSampleLinear,(cTMapf *, float),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+ResampleCubic(const Map &in vals, float scale)",asFUNCTIONPR( ReSampleCubic,(cTMapf *, float),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+ResampleNearest(const Map &in vals, float scale)",asFUNCTIONPR( ReSampleNearest,(cTMapf *, float),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+ResampleSparse(const Map &in vals, float scale)",asFUNCTIONPR( ReSampleSparse,(cTMapf *, float),cTMapf *),  asCALL_CDECL);

    r = engine->RegisterGlobalFunction("Map @+ResampleCascade(const Map &in vals, int c_scale =2)",asFUNCTIONPR( MapResampleCascade,(cTMapf *, int),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+ResampleCascadeMin(const Map &in vals, int c_scale=2)",asFUNCTIONPR( MapResampleCascadeMin,(cTMapf *, int),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+ResampleCascadeMax(const Map &in vals, int c_scale=2)",asFUNCTIONPR( MapResampleCascadeMax,(cTMapf *, int),cTMapf *),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+ResampleCascadeAvg(const Map &in vals, int c_scale=2)",asFUNCTIONPR( MapResampleCascadeAvg,(cTMapf *, int),cTMapf *),  asCALL_CDECL);


}

#endif // SCRIPTGEOALGORITHMS_H
