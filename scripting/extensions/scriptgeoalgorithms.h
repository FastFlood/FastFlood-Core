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
#include "fhscriptcall.h"

inline void RegisterScriptGeoAlgorithms(ScriptEngine* engine)
{

    int r = engine->RegisterGlobalFunction("Map @+Rasterize(const Map &in s, Shapes &in s,string attribute = "", bool burn = false, float burn_value = 1.0, bool invert = false, bool all_touched = false, bool add = false)", FH_SCRIPT_FUNCTION( RasterizeGetCopy));
    r = engine->RegisterGlobalFunction("Shapes @+Vectorize(const Map &in s,string attributename = \"value\", bool diagonal = false)", FH_SCRIPT_FUNCTION( Vectorize));
    r = engine->RegisterGlobalFunction("Shapes @+VectorizePoints(const Map &in s,string attributename = \"id\")", FH_SCRIPT_FUNCTION( VectorizePoints));
    r = engine->RegisterGlobalFunction("Shapes @+RasterContour(const Map &in s,float interval, float start, string attributename = \"value\")", FH_SCRIPT_FUNCTIONPR( RasterContour,(GeoMapf *,float,float,std::string),ShapeFile*));


    r = engine->RegisterGlobalSTDFunction("Map @+RasterWarp(const Map &in target,array<Map> &in sources, string interpolation = \"bilinear\")", GetFuncConvert(static_cast<GeoMapf* (*)(GeoMapf*,std::vector<GeoMapf*>,std::string)>(&RasterWarpGetCopy)));
    r = engine->RegisterGlobalFunction("Map @+RasterWarp(const Map &in target,const Map &in sources, string interpolation = \"bilinear\")", FH_SCRIPT_FUNCTIONPR( RasterWarpGetCopy,(GeoMapf *,GeoMapf*,std::string),GeoMapf *));
    r = engine->RegisterGlobalSTDFunction("Map @+RasterMerge(array<Map> &in sources, string interpolation = \"bilinear\")", GetFuncConvert(static_cast<GeoMapf* (*)(std::vector<GeoMapf*>,std::string)>(&RasterMerge)));

    r = engine->RegisterGlobalFunction("Shapes @+VectorWarp(Shapes &in source,GeoProjection &in CRS)", FH_SCRIPT_FUNCTIONPR( VectorWarp,(ShapeFile*,GeoProjection *),ShapeFile *));
    r = engine->RegisterGlobalFunction("Shapes @+Segmentize(Shapes &in source,float distancemax)", FH_SCRIPT_FUNCTIONPR( Segmentize,(ShapeFile *,float),ShapeFile *));
    r = engine->RegisterGlobalFunction("Shapes @+Simplify(Shapes &in source,float distancethreshold)", FH_SCRIPT_FUNCTIONPR( Simplify,(ShapeFile *,float),ShapeFile *));

    r = engine->RegisterGlobalFunction("Shapes @+Voronoi(Shapes &in source,bool centroids = true)", FH_SCRIPT_FUNCTIONPR( Vonoroi,(ShapeFile *,bool),ShapeFile *));
    //physics-based extension of an observed flood extent with the terrain (0 dry, 1 observed, 2 added), and its depth
    r = engine->RegisterGlobalFunction("Map @+PhysicsExtendFloodObservedExtent(const Map &in DEM,const Map &in Observed, float falloff = 0.5, float maxdistance = 5000.0, int window = 5)", FH_SCRIPT_FUNCTIONPR( PhysicsExtendFloodObservedExtent,(GeoMapf *,GeoMapf *,float,float,int),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+PhysicsFloodObservedDepth(const Map &in DEM,const Map &in Observed, float falloff = 0.5, float maxdistance = 5000.0, int window = 5)", FH_SCRIPT_FUNCTIONPR( PhysicsFloodObservedDepth,(GeoMapf *,GeoMapf *,float,float,int),GeoMapf *));
    r = engine->RegisterGlobalFunction("Shapes @+VectorToPoints(Shapes &in source,bool centroids = true, float extentscale = 1.0)", FH_SCRIPT_FUNCTIONPR( ShapeToPoints,(ShapeFile *,bool,float),ShapeFile *));

    r = engine->RegisterGlobalSTDFunction("array<Map> @RasterProject(array<Map> &in source,GeoProjection &in CRS,string interpolation = \"bilinear\")", asFUNCTIONPRCONV( RasterProject,(std::vector<GeoMapf*>,GeoProjection*,std::string),std::vector<GeoMapf*>),  asCALL_CDECL);
    r = engine->RegisterGlobalFunction("Map @+RasterProject(const Map &in source,GeoProjection &in CRS,string interpolation = \"bilinear\")", FH_SCRIPT_FUNCTIONPR( RasterProject,(GeoMapf*,GeoProjection*,std::string),GeoMapf*));



    r = engine->RegisterGlobalFunction("Map @+ResampleLinear(const Map &in vals, float scale)",FH_SCRIPT_FUNCTIONPR( ReSampleLinear,(GeoMapf *, float),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+ResampleCubic(const Map &in vals, float scale)",FH_SCRIPT_FUNCTIONPR( ReSampleCubic,(GeoMapf *, float),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+ResampleNearest(const Map &in vals, float scale)",FH_SCRIPT_FUNCTIONPR( ReSampleNearest,(GeoMapf *, float),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+ResampleSparse(const Map &in vals, float scale)",FH_SCRIPT_FUNCTIONPR( ReSampleSparse,(GeoMapf *, float),GeoMapf *));

    r = engine->RegisterGlobalFunction("Map @+ResampleCascade(const Map &in vals, int c_scale =2)",FH_SCRIPT_FUNCTIONPR( MapResampleCascade,(GeoMapf *, int),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+ResampleCascadeMin(const Map &in vals, int c_scale=2)",FH_SCRIPT_FUNCTIONPR( MapResampleCascadeMin,(GeoMapf *, int),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+ResampleCascadeMax(const Map &in vals, int c_scale=2)",FH_SCRIPT_FUNCTIONPR( MapResampleCascadeMax,(GeoMapf *, int),GeoMapf *));
    r = engine->RegisterGlobalFunction("Map @+ResampleCascadeAvg(const Map &in vals, int c_scale=2)",FH_SCRIPT_FUNCTIONPR( MapResampleCascadeAvg,(GeoMapf *, int),GeoMapf *));


}

#endif // SCRIPTGEOALGORITHMS_H
