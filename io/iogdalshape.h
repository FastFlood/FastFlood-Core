#ifndef IOGDALSHAPE_H
#define IOGDALSHAPE_H

#include "../geospatial/shape/shapefile.h"
#include "../geospatial/shape/shapelayer.h"

#include <iostream>
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "ogr_spatialref.h"
#include "gdal_utils.h"
#include "gdal.h"
#include "../util/platform/pathutils.h"
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>

inline ShapeFile* LoadVectorFromString(const std::string& vectorData) {

    // an empty answer, such as a vector tile without features, is no data
    if(vectorData.empty())
    {
        return nullptr;
    }

    // Open the vector data string using the VSI*L file API
    std::string vsiFilename = "/vsimem/temp_vector_data";
    VSIFCloseL(VSIFileFromMemBuffer(vsiFilename.c_str(),
                                    reinterpret_cast<GByte*>(const_cast<char*>(vectorData.c_str())),
                                    vectorData.size(),
                                    false));

    // Open the in-memory vector data
    GDALDataset* vectorDataset = static_cast<GDALDataset*>(GDALOpenEx(vsiFilename.c_str(), GDAL_OF_VECTOR, nullptr, nullptr, nullptr));
    if (vectorDataset == nullptr) {
        fprintf(stderr, "Failed to open vector dataset from memory.\n");
        VSIUnlink(vsiFilename.c_str());
        return nullptr;
    }

    ShapeFile * ret = FromGDALDataset(vectorDataset);
    const OGRSpatialReference * ref = vectorDataset->GetLayer(0)->GetSpatialRef();
    if(ref != nullptr)
    {
        ret->SetProjection(ref);
    }

    ret->GetAndCalcBoundingBox();


    // Clean up
    VSIUnlink(vsiFilename.c_str());
    GDALClose(vectorDataset);

    return ret;
}

inline ShapeFile * LoadVector(std::string path)
{


    GDALDataset * poDS(GDALDataset::Open( path.data(), GDAL_OF_VECTOR));

    GDALDriver*  d = GetGDALDriverManager()->GetDriverByName("ESRI Shapefile");
    if(d == NULL) {

        FFLastError() = ("Could not find shapefile Driver");
        FFLastError() = ("Could not find shapefile Driver");
    }

    if( poDS == nullptr )
    {
        FFLastError() = ("Could not load vector file: " + path);
        return new ShapeFile();
    }

    ShapeFile * ret = FromGDALDataset(poDS);

    const OGRSpatialReference * ref = poDS->GetLayer(0)->GetSpatialRef();
    if(ref != nullptr)
    {
        ret->SetProjection(ref);
    }

    ret->GetAndCalcBoundingBox();

    GDALClose(poDS);


    return ret;

}

inline VectorProps LoadVectorPropsInMem(std::string path)
{

    VectorProps ret;

    ShapeFile * s = LoadVector(path);

    ret =s->GetProps();
    delete s;
    return ret;
}

inline std::size_t GetVertexCount(const OGRGeometry *g, int pcount_circle=50)
{
    if (g == nullptr || g->IsEmpty())
        return 0;

    const OGRwkbGeometryType gt = wkbFlatten(g->getGeometryType());

    switch (gt)
    {
        /*–– single-vertex cases ––*/
        case wkbPoint:
        case wkbCircularString:
        case wkbCompoundCurve:
        case wkbCurvePolygon:      // “circle” stored as a curved polygon
            return 1 * pcount_circle;

        /*–– simple curves ––*/
        case wkbLineString:
        case wkbLinearRing:
            return static_cast<const OGRLineString *>(g)->getNumPoints();

        /*–– polygons ––*/
        case wkbPolygon:
        {
            const auto *poly = static_cast<const OGRPolygon *>(g);
            std::size_t v = 0;

            if (const auto *ext = poly->getExteriorRing())         // outer ring
                v += ext->getNumPoints();

            for (int i = 0; i < poly->getNumInteriorRings(); ++i)  // holes
                v += poly->getInteriorRing(i)->getNumPoints();

            return v;
        }

        /*–– multi-* & collections ––*/
        case wkbMultiPolygon:
        case wkbMultiLineString:
        case wkbMultiPoint:
        case wkbGeometryCollection:
        {
            const auto *col = static_cast<const OGRGeometryCollection *>(g);
            std::size_t total = 0;
            for (int i = 0; i < col->getNumGeometries(); ++i)
                total += GetVertexCount(col->getGeometryRef(i));
            return total;
        }

        default:
            return 0;   // unhandled / unknown geometry
    }
}


inline VectorProps LoadVectorProps(std::string path, int pcount_circle =50)
{
    VectorProps ret;

    GDALDataset *poDS = static_cast<GDALDataset *>(
        GDALDataset::Open(path.c_str(), GDAL_OF_VECTOR));
    if (poDS == nullptr)
    {
        FFLastError() = "Could not load vector file: " + path;
        return ret;                     // empty
    }

    ret.LayerCount = static_cast<size_t>(poDS->GetLayerCount());

    bool extentset = false;
    /* ---- iterate layers, streaming features so nothing large stays in memory ---- */
    for (int iLayer = 0; iLayer < poDS->GetLayerCount(); ++iLayer)
    {
        OGRLayer *layer = poDS->GetLayer(iLayer);
        if (!layer)
            continue;

        /* extent (union across layers) */
        OGREnvelope env;
        if(extentset ==false)
        {
            ret.extent = BoundingBox(env.MinX,env.MaxX,env.MinY,env.MaxY);
            extentset= true;
        }else if (layer->GetExtent(&env, TRUE) == OGRERR_NONE)
        {
            ret.extent.ExpandToIncludeX(env.MinX, env.MinY);
            ret.extent.ExpandToIncludeY(env.MaxX, env.MaxY);
        }

        /* attribute schema & stats initialisation (do once) */
        OGRFeatureDefn *defn = layer->GetLayerDefn();
        const int fldCount = defn->GetFieldCount();
        if (ret.AttributeCount == 0)
        {
            ret.AttributeCount = fldCount;
            ret.att_name.resize(fldCount);
            ret.att_numeric.resize(fldCount);
            ret.att_min.assign(fldCount,  std::numeric_limits<double>::max());
            ret.att_max.assign(fldCount, -std::numeric_limits<double>::max());
            ret.att_avg.assign(fldCount,  0.0);

            for (int f = 0; f < fldCount; ++f)
            {
                const OGRFieldDefn *fld = defn->GetFieldDefn(f);
                ret.att_name[f]    = fld->GetNameRef();
                ret.att_numeric[f] = (fld->GetType() == OFTInteger   ||
                                      fld->GetType() == OFTInteger64 ||
                                      fld->GetType() == OFTReal);
            }
        }

        /* stream through features */
        layer->ResetReading();
        OGRFeature *feat = nullptr;
        while ((feat = layer->GetNextFeature()) != nullptr)
        {
            ++ret.FeatureCount;

            /* geometry-level counts */
            if (OGRGeometry *g = feat->GetGeometryRef())
            {
                ++ret.ShapeCount;
                ret.VertexCount += GetVertexCount(g,pcount_circle);
            }

            /* attribute stats (numeric only) */
            for (int f = 0; f < fldCount; ++f)
            {
                if (!ret.att_numeric[f] || !feat->IsFieldSetAndNotNull(f))
                    continue;
                double val = feat->GetFieldAsDouble(f);
                ret.att_min[f] = std::min(ret.att_min[f], val);
                ret.att_max[f] = std::max(ret.att_max[f], val);
                ret.att_avg[f] += val;
            }

            OGRFeature::DestroyFeature(feat);
        }
    }

    /* finish averages */
    for (size_t i = 0; i < ret.att_avg.size(); ++i)
        if (ret.att_numeric[i] && ret.FeatureCount)
            ret.att_avg[i] /= static_cast<double>(ret.FeatureCount);

    /* CRS from first layer (if any) */
    if (ret.LayerCount > 0)
    {
        const OGRSpatialReference *ref = poDS->GetLayer(0)->GetSpatialRef();
        if (ref)
        {
            ret.CRS = GeoProjection::FromGDALRef(ref);
        }
    }

    GDALClose(poDS);
    return ret;
}


inline std::vector<Feature*> LoadNVectorFeaturesWithinRegion(std::string path,BoundingBox window, size_t max_points,size_t start_index, size_t &last_shape_index, bool &done, bool &ok)
{
    std::vector<Feature*> ret;

    GDALDataset *poDS = static_cast<GDALDataset *>(
        GDALDataset::Open(path.c_str(), GDAL_OF_VECTOR));
    if (poDS == nullptr)
    {
        FF::coutE<< "Could not load vector file: " + path << std::endl;
        ok=false;
        return ret;                     // empty
    }

    size_t LayerCount = static_cast<size_t>(poDS->GetLayerCount());
    if (LayerCount == 0)
    {
        FF::coutE<< "Could not load vector file, no layers: " + path << std::endl;
        ok=false;
        return ret;                     // empty
    }


    done =true;
    /* ---- iterate layers, streaming features so nothing large stays in memory ---- */
    for (size_t iLayer = 0; iLayer < poDS->GetLayerCount(); ++iLayer)
    {
        OGRLayer *layer = poDS->GetLayer(iLayer);
        if (layer)
        {
            size_t vcount_total = 0;
            size_t fc = layer->GetFeatureCount();
            for(size_t j = start_index; j < fc; j++)
            {
                Feature*f = FromGDALFeature(layer->GetFeature(j));
                if(window.Contains(f->GetBoundingBox()))
                {
                    vcount_total += f->GetVertexCount();
                    ret.push_back(f);
                    last_shape_index = j+1;
                    if(j+1 < layer->GetFeatureCount())
                    {
                        done =false;
                    }
                    if(vcount_total > max_points)
                    {
                        break;
                    }
                }else
                {
                    last_shape_index = j+1;
                    if(j+1 < layer->GetFeatureCount())
                    {
                        done =false;
                    }
                    if(vcount_total > max_points)
                    {
                        break;
                    }
                    delete f;
                }

            }

            break;
        }

    }
    ok= true;

    GDALClose(poDS);
    return ret;
}


/*-----------------------------------------------------------
 * INTERNAL HELPERS
 *----------------------------------------------------------*/
inline double SqDistPointSegment(double px, double py,
                                 double x1, double y1,
                                 double x2, double y2)
{
    /*-- squared distance from (px,py) to segment [(x1,y1),(x2,y2)] --*/
    const double vx = x2 - x1;
    const double vy = y2 - y1;
    const double wx = px - x1;
    const double wy = py - y1;

    const double c1 = vx * wx + vy * wy;
    if (c1 <= 0.0)
        return wx * wx + wy * wy;

    const double c2 = vx * vx + vy * vy;
    if (c2 <= c1)
    {
        const double dx = px - x2;
        const double dy = py - y2;
        return dx * dx + dy * dy;
    }

    const double t  = c1 / c2;
    const double sx = x1 + t * vx;
    const double sy = y1 + t * vy;
    const double dx = px - sx;
    const double dy = py - sy;
    return dx * dx + dy * dy;
}

/* walk through every point & edge in a geometry, updating best match */
static void AnalyseGeometry(const OGRGeometry *g,
                            const LSMVector2            &p,
                            std::size_t                 global_shape_index,
                            std::size_t                 layer_index,
                            std::size_t                 feature_index,
                            double                     &best_d2,
                            std::size_t                &best_layer,
                            std::size_t                &best_feature,
                            std::size_t                &best_shape,
                            const OGRGeometry         *&best_geom)
{
    if (!g || g->IsEmpty())
        return;

    const OGRwkbGeometryType gt = wkbFlatten(g->getGeometryType());

    /* ---------- point & single-vertex “circle” like geometries ---------- */
    if (gt == wkbPoint || gt == wkbCircularString || gt == wkbCompoundCurve || gt == wkbCurvePolygon)
    {
        const auto *pt = static_cast<const OGRPoint *>(g);
        const double dx = p.x - pt->getX();
        const double dy = p.y - pt->getY();
        const double d2 = dx * dx + dy * dy;

        if (d2 < best_d2)
        {
            best_d2      = d2;
            best_layer   = layer_index;
            best_feature = feature_index;
            best_shape   = global_shape_index;
            best_geom    = g;
        }
        return;
    }

    /* ---------- linestring / ring ---------- */
    if (gt == wkbLineString || gt == wkbLinearRing)
    {
        const auto *ls = static_cast<const OGRLineString *>(g);
        const int n    = ls->getNumPoints();

        /* vertices */
        for (int i = 0; i < n; ++i)
        {
            const double dx = p.x - ls->getX(i);
            const double dy = p.y - ls->getY(i);
            const double d2 = dx * dx + dy * dy;

            if (d2 < best_d2)
            {
                best_d2      = d2;
                best_layer   = layer_index;
                best_feature = feature_index;
                best_shape   = global_shape_index;
                best_geom    = g;
            }
        }

        /* edges */
        for (int i = 1; i < n; ++i)
        {
            const double d2 = SqDistPointSegment(p.x, p.y,
                                                 ls->getX(i - 1), ls->getY(i - 1),
                                                 ls->getX(i),     ls->getY(i));

            if (d2 < best_d2)
            {
                best_d2      = d2;
                best_layer   = layer_index;
                best_feature = feature_index;
                best_shape   = global_shape_index;
                best_geom    = g;
            }
        }
        return;
    }

    /* ---------- polygon ---------- */
    if (gt == wkbPolygon)
    {
        const auto *poly = static_cast<const OGRPolygon *>(g);

        AnalyseGeometry(poly->getExteriorRing(), p,
                        global_shape_index, layer_index, feature_index,
                        best_d2, best_layer, best_feature, best_shape, best_geom);

        for (int i = 0; i < poly->getNumInteriorRings(); ++i)
            AnalyseGeometry(poly->getInteriorRing(i), p,
                            global_shape_index, layer_index, feature_index,
                            best_d2, best_layer, best_feature, best_shape, best_geom);
        return;
    }

    /* ---------- collections / multi-* ---------- */
    if (gt == wkbMultiPolygon   || gt == wkbMultiLineString ||
        gt == wkbMultiPoint     || gt == wkbGeometryCollection)
    {
        const auto *col = static_cast<const OGRGeometryCollection *>(g);
        for (int i = 0; i < col->getNumGeometries(); ++i)
            AnalyseGeometry(col->getGeometryRef(i), p,
                            global_shape_index, layer_index, feature_index,
                            best_d2, best_layer, best_feature, best_shape, best_geom);
    }
}


/*-----------------------------------------------------------
 *  Find the closest edge OR vertex in a vector file
 *----------------------------------------------------------*/
inline bool LoadVectorClosestEdgeOrVertex(const std::string &path,
                                          LSMVector2  p,
                                          std::size_t &index_layer,
                                          std::size_t &index_feature,
                                          std::size_t &index_shape,
                                          LSMShape   **s)
{
    if (s)
        *s = nullptr;

    GDALDataset *poDS = static_cast<GDALDataset *>(
        GDALDataset::Open(path.c_str(), GDAL_OF_VECTOR));

    if (poDS == nullptr)
    {
        FFLastError() = "Could not load vector file: " + path;
        return false;
    }

    double       best_d2      = std::numeric_limits<double>::infinity();
    const OGRGeometry *best_g = nullptr;
    std::size_t global_shape  = 0;    // counter across entire file

    for (int l = 0; l < poDS->GetLayerCount(); ++l)
    {
        OGRLayer *layer = poDS->GetLayer(l);
        if (!layer)
            continue;

        layer->ResetReading();
        OGRFeature *feat = nullptr;
        std::size_t fidx = 0;

        while ((feat = layer->GetNextFeature()) != nullptr)
        {
            OGRGeometry *g = feat->GetGeometryRef();
            if (g)
            {
                AnalyseGeometry(g, p,
                                global_shape,            /* current shape index    */
                                static_cast<std::size_t>(l),
                                fidx,
                                best_d2, index_layer, index_feature, index_shape, best_g);
                ++global_shape;   /* each feature’s root geometry counts as one “shape” */
            }

            OGRFeature::DestroyFeature(feat);
            ++fidx;
        }
    }

    bool ok = std::isfinite(best_d2);

    if (ok && best_g && s)
    {
        /* clone geometry so it survives after dataset is closed */
        OGRGeometry *gClone = best_g->clone();
        *s = FromGDALShape(gClone);          // caller takes ownership of LSMShape*
    }

    GDALClose(poDS);
    return ok;
}

/*---------------------------------------------------------------
 *  Simple container for one attribute field
 *--------------------------------------------------------------*/
struct VectorField
{
    std::string name;        /* field name                       */
    std::string type;        /* “Integer”, “Real”, “String”, …   */
    std::string value;       /* value as text (“NULL” if unset)  */
};

/*---------------------------------------------------------------
 *  Load all attribute fields for a given (layer, feature) pair
 *  – `index_shape` is accepted to mirror the previous API but
 *    is not needed for attribute lookup and is therefore ignored
 *--------------------------------------------------------------*/
inline bool LoadVectorAttributes(const std::string       &path,
                                 std::size_t              index_layer,
                                 std::size_t              index_feature,
                                 std::size_t              /*index_shape*/,
                                 std::vector<VectorField> &out)
{
    out.clear();

    /* open dataset ------------------------------------------------------*/
    GDALDataset *poDS = static_cast<GDALDataset *>(
        GDALDataset::Open(path.c_str(), GDAL_OF_VECTOR));

    if (poDS == nullptr)
    {
        FFLastError() = "Could not load vector file: " + path;
        return false;
    }

    /* obtain layer ------------------------------------------------------*/
    if (index_layer >= static_cast<std::size_t>(poDS->GetLayerCount()))
    {
        FFLastError() = "Layer index out of range";
        GDALClose(poDS);
        return false;
    }

    OGRLayer *layer = poDS->GetLayer(static_cast<int>(index_layer));
    if (!layer)
    {
        FFLastError() = "Could not access requested layer";
        GDALClose(poDS);
        return false;
    }

    /* fetch feature: try random access first ---------------------------*/
    OGRFeature *feat = layer->GetFeature(static_cast<GIntBig>(index_feature));

    /* fallback: sequential scan if random access failed ----------------*/
    if (feat == nullptr)
    {
        layer->ResetReading();
        for (std::size_t i = 0; i <= index_feature; ++i)
        {
            feat = layer->GetNextFeature();
            if (feat == nullptr)
                break;                       /* ran out of features */
            if (i < index_feature)
                OGRFeature::DestroyFeature(feat);   /* keep scanning   */
        }
    }

    if (feat == nullptr)
    {
        FFLastError() = "Feature index out of range";
        GDALClose(poDS);
        return false;
    }

    /* collect attribute fields -----------------------------------------*/
    OGRFeatureDefn *defn = layer->GetLayerDefn();
    const int fldCount   = defn->GetFieldCount();

    out.reserve(fldCount);

    for (int i = 0; i < fldCount; ++i)
    {
        const OGRFieldDefn *fldDefn = defn->GetFieldDefn(i);

        VectorField fld;
        fld.name = fldDefn->GetNameRef();
        fld.type = OGRFieldDefn::GetFieldTypeName(fldDefn->GetType());

        fld.value = feat->IsFieldSetAndNotNull(i)
                    ? feat->GetFieldAsString(i)
                    : "NULL";

        out.push_back(std::move(fld));
    }

    /* cleanup -----------------------------------------------------------*/
    OGRFeature::DestroyFeature(feat);
    GDALClose(poDS);
    return true;
}

/**
 * @brief Saves a ShapeFile object to a vector format file (e.g., GeoJSON, Shapefile, PMTiles, etc.)
 *        Optionally uses in-memory writing (/vsimem/) to reduce temporary file churn.
 *
 * @param sf Pointer to the ShapeFile object to save.
 * @param path The output file path.
 * @param format The GDAL driver format name (e.g. "GeoJSON", "ESRI Shapefile", "PMTILES").
 * @param inmem Whether to write via /vsimem/ first and then copy to disk (default false).
 */
inline void SaveVector(ShapeFile *sf, std::string path, std::string format, bool inmem = false)
{
    FF::coutI << "Writing vector to " << path << std::endl;

    std::string dir = PathUtils::GetDirectory(path);
    if (dir.size() > 0)
    {
        try
        {
            std::filesystem::create_directories(dir);
        }
        catch (...)
        {
            FF::cout << "Could not create output directory: " << dir << std::endl;
        }
    }

    if (format == "GeoJSON" || format == "GEOJSON" || format == "JSON" || format == "GPKG" || format == "gpkg")
    {
        // Remove file first as GeoJSON and GPKG drivers don't cleanly overwrite existing tables in place
        try
        {
            std::filesystem::remove(path);
        }
        catch (...)
        {
            FF::cout << "Cannot remove existing vector file before overwrite: " << path << std::endl;
        }
    }

    FF::cout << "save vector " << path << std::endl;

    const char *pszDriverName = format.c_str();
    GDALDriver *poDriver = GetGDALDriverManager()->GetDriverByName(pszDriverName);
    if (poDriver == nullptr)
    {
        FFLastError() = "Could not get vector file driver: " + format;
        return;
    }

    // --- Decide where to write (disk or memory) ---
    std::string targetPath = path;
    if (inmem)
    {
        std::string fname = std::filesystem::path(path).filename().string();
        targetPath = "/vsimem/" + fname;
        FF::cout << "Using in-memory vector creation: " << targetPath << std::endl;
    }

    GDALDataset *poDS = poDriver->Create(targetPath.c_str(), 0, 0, 0, GDT_Unknown, nullptr);
    if (poDS == nullptr)
    {
        FFLastError() = "Could not write to file: " + path + " using driver: " + format +
                   ". GDAL Error: " + CPLGetLastErrorMsg();
        return;
    }

    ToGDALDataset(poDS, sf);

    GDALClose(poDS);

    // --- If written in memory, copy out once ---
    if (inmem)
    {
        VSILFILE *fpSrc = VSIFOpenL(targetPath.c_str(), "rb");
        if (!fpSrc)
        {
            FFLastError() = "Could not open in-memory file: " + targetPath;
            return;
        }

        VSILFILE *fpDst = VSIFOpenL(path.c_str(), "wb");
        if (!fpDst)
        {
            FFLastError() = "Could not create output file on disk: " + path;
            VSIFCloseL(fpSrc);
            return;
        }

        const size_t bufSize = 32768;
        std::vector<GByte> buffer(bufSize);
        size_t nRead = 0;
        while ((nRead = VSIFReadL(buffer.data(), 1, bufSize, fpSrc)) > 0)
        {
            VSIFWriteL(buffer.data(), 1, nRead, fpDst);
        }

        VSIFCloseL(fpSrc);
        VSIFCloseL(fpDst);
        VSIUnlink(targetPath.c_str()); // clean up

        FF::cout << "Copied in-memory vector file to disk: " << path << std::endl;
    }

    FF::cout << "Vector file saved successfully to " << path << std::endl;
}

/**
 * @brief Saves a ShapeFile object to a PMTiles file with specified tiling options.
 *
 * @param sf Pointer to the ShapeFile object to save.
 * @param path The output file path for the .pmtiles file.
 * @param name The name string.
 * @param minZoom The minimum zoom level for tile generation.
 * @param maxZoom The maximum zoom level for tile generation.
 * @param maxFeaturesPerTile The maximum number of vector features to include in a single tile.
 * @param inmem Whether to use in-memory writing (/vsimem/) to avoid temporary file creation on disk.
 */
inline void SaveVectorPMTiles(ShapeFile *sf, std::string path, std::string name,
                              int minZoom = 0, int maxZoom = 14, int maxFeaturesPerTile = 10000,
                              bool inmem = true)
{
    FF::coutI << "Writing vector to " << path << std::endl;

    std::string format = "PMTILES";

    std::string dir = PathUtils::GetDirectory(path);
    if (dir.size() > 0)
    {
        try
        {
            std::filesystem::create_directories(dir);
        }
        catch (...)
        {
            FF::cout << "Could not create output directory: " << dir << std::endl;
        }
    }

    try
    {
        std::filesystem::remove(path);
    }
    catch (...)
    {
        FF::cout << "Could not remove existing vector file before overwrite: " << path << std::endl;
    }

    FF::cout << "save vector " << path << std::endl;

    GDALDriver *poDriver = GetGDALDriverManager()->GetDriverByName(format.c_str());
    if (poDriver == nullptr)
    {
        FFLastError() = "Could not get vector file driver: " + format;
        return;
    }

    // --- Creation options ---
    char **papszOptions = nullptr;
    papszOptions = CSLSetNameValue(papszOptions, "MINZOOM", std::to_string(minZoom).c_str());
    papszOptions = CSLSetNameValue(papszOptions, "MAXZOOM", std::to_string(maxZoom).c_str());
    papszOptions = CSLSetNameValue(papszOptions, "MAX_FEATURES_PER_TILE", std::to_string(maxFeaturesPerTile).c_str());
    papszOptions = CSLSetNameValue(papszOptions, "NAME", name.c_str());
    papszOptions = CSLSetNameValue(papszOptions, "DESCRIPTION", "FastFlood PMTile output");

    // --- Memory-based or direct file creation ---
    std::string targetPath = path;
    if (inmem)
    {
        // Use a /vsimem/ target for in-memory writing
        std::string fname = std::filesystem::path(path).filename().string();
        targetPath = "/vsimem/" + fname;
        FF::cout << "Using in-memory PMTiles creation: " << targetPath << std::endl;
    }

    GDALDataset *poDS = poDriver->Create(targetPath.c_str(), 0, 0, 0, GDT_Unknown, papszOptions);
    CSLDestroy(papszOptions);

    if (poDS == nullptr)
    {
        FFLastError() = "Could not write to file: " + path + " using driver: " + format +
                   ". GDAL Error: " + CPLGetLastErrorMsg();
        return;
    }

    // Write features
    ToGDALDataset(poDS, sf);

    GDALClose(poDS);

    // --- If written in memory, copy it out once ---
    if (inmem)
    {
        VSILFILE *fpSrc = VSIFOpenL(targetPath.c_str(), "rb");
        if (!fpSrc)
        {
            FFLastError() = "Could not open in-memory PMTiles: " + targetPath;
            return;
        }

        VSILFILE *fpDst = VSIFOpenL(path.c_str(), "wb");
        if (!fpDst)
        {
            FFLastError() = "Could not create output file on disk: " + path;
            VSIFCloseL(fpSrc);
            return;
        }

        const size_t bufSize = 32768;
        std::vector<GByte> buffer(bufSize);
        size_t nRead = 0;
        while ((nRead = VSIFReadL(buffer.data(), 1, bufSize, fpSrc)) > 0)
        {
            VSIFWriteL(buffer.data(), 1, nRead, fpDst);
        }

        VSIFCloseL(fpSrc);
        VSIFCloseL(fpDst);

        VSIUnlink(targetPath.c_str()); // cleanup
        FF::cout << "Copied in-memory PMTiles to disk: " << path << std::endl;
    }

    FF::cout << "Vector PMTiles saved successfully to " << path << std::endl;
}


inline ShapeFile* GetVectorLayerByName(ShapeFile * sf,std::string lname)
{
    ShapeFile* sfn= nullptr;
    for(int i = 0; i < sf->GetLayerCount(); i++)
    {
        if(sf->GetLayer(i)->GetName() == lname)
        {
            sfn = new ShapeFile();
            sfn->AddLayer(sf->GetLayer(i)->Copy());
            sfn->SetProjection(sf->GetProjection());
        }
    }
    return sfn;
}
inline void SaveVectorLayerByName(ShapeFile * sf,std::string lname, std::string path)
{
    ShapeFile* sfn= nullptr;
    for(int i = 0; i < sf->GetLayerCount(); i++)
    {
        if(sf->GetLayer(i)->GetName() == lname)
        {
            sfn = new ShapeFile();
            sfn->AddLayer(sf->GetLayer(i)->Copy());
        }
    }
    if(sfn != nullptr)
    {

        if(path.ends_with(".json") || path.ends_with(".geojson"))
        {
            SaveVector(sfn,path,"GeoJSON");
        }else
        {

            SaveVector(sfn,path,"ESRI Shapefile");
        }
        delete sfn;
    }
}
inline void SaveVector(ShapeFile * sf,std::string path, bool in_mem =false)
{
    if(path.ends_with(".json") || path.ends_with(".geojson") || path.ends_with(".JSON") || path.ends_with(".GEOJSON"))
    {
        SaveVector(sf,path,"GeoJSON",in_mem);
    }else if(path.ends_with(".gpkg") || path.ends_with(".GPKG"))
    {
        SaveVector(sf,path,"GPKG",in_mem);
    }else
    {

        SaveVector(sf,path,"ESRI Shapefile",in_mem);
    }
}
#endif // IOGDALSHAPE_H
