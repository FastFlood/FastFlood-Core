#ifndef RASTERIZE_H
#define RASTERIZE_H

#include "gdal.h"
#include "ogr_spatialref.h"
#include "ogr_api.h"
#include "gdal_utils.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/shape/shapelayer.h"

#include <iostream>
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "ogr_spatialref.h"
#include "gdal_utils.h"
#include "gdal.h"

#include "../geospatial/map/map.h"
#include "../../io/iogdal.h"
#include "vectorwarp.h"

#include "../util/rasterize.h"
#include "../geospatial/shape/lineintersect.h"
// --- Start: RAII Deleters for Automatic Memory Management ---

// Custom deleter for GDALDataset objects to ensure GDALClose is called.
struct GdalDatasetDeleter {
    void operator()(GDALDataset* ds) const {
        if (ds != nullptr) {
            GDALClose(ds);
        }
    }
};

// Custom deleter for GDALRasterizeOptions to ensure they are freed.
struct GdalRasterizeOptionsDeleter {
    void operator()(GDALRasterizeOptions* opts) const {
        if (opts != nullptr) {
            GDALRasterizeOptionsFree(opts);
        }
    }
};

// --- End: RAII Deleters ---


inline void Rasterize(cTMapf * m, ShapeFile * f, std::string attribute, bool burn = false, float burn_value = 1.0, bool invert = false, bool all_touched = false, bool add = false, bool do_warp_if_needed = true)
{
    if(f->GetFeatureCount() == 0)
    {
        FF::cout << "Could not find features for rasterizing, skip!" << std::endl;

        return;
    }

    bool do_delete_warped_shapefile = false;

    // 1. Reproject vector data if its projection doesn't match the raster's
    if (do_warp_if_needed) {
        if (f->GetProjection().IsGeneric() || !f->GetProjection().IsValid()) {
            f->SetProjection(GeoProjection::GetFromEPSG(4326)); // Assume WGS84 if not specified
        }
        if (!f->GetProjection().IsEqualTo(GeoProjection::FromString(m->projectionstring()))) {
            FF::cout << "Vector projection does not match raster. Warping..." << std::endl;
            f = VectorWarp(f, GeoProjection::GetFromWKT(m->projectionstring()));
            do_delete_warped_shapefile = true; // Mark this new warped shapefile for deletion
        }
    }

    // 2. Prepare arguments for GDALRasterize
    // This vector will hold C-style strings that GDAL requires.
    std::vector<char*> args;
    if (burn) {
        args.push_back(strdup("-burn"));
        args.push_back(strdup(std::to_string(burn_value).c_str()));
    } else {
        args.push_back(strdup("-a"));
        args.push_back(strdup(attribute.c_str()));
    }
    if (invert) {
        args.push_back(strdup("-i"));
    }
    if (add) {
        args.push_back(strdup("-add"));
    }
    if (all_touched) {
        args.push_back(strdup("-at"));
    }
    args.push_back(nullptr); // The argument list must be null-terminated.

    // Using unique_ptr for automatic cleanup of the argument strings
    std::vector<std::unique_ptr<char, decltype(&free)>> managed_args;
    for(char* arg : args) {
        managed_args.emplace_back(arg, &free);
    }

    // Create the options object. Using unique_ptr for automatic cleanup.
    std::unique_ptr<GDALRasterizeOptions, GdalRasterizeOptionsDeleter> psOptions_ptr(
        GDALRasterizeOptionsNew(args.data(), nullptr)
    );

    // 3. Create an in-memory GDAL vector dataset from the ShapeFile
    GDALDriver* poVecDriver = GetGDALDriverManager()->GetDriverByName("Memory");
    if (poVecDriver == nullptr) {
        FF_ERROR("Could not get GDAL 'Memory' driver for vector data.");
        return;
    }
    // Using unique_ptr to ensure the dataset is closed automatically
    std::unique_ptr<GDALDataset, GdalDatasetDeleter> poDS_ptr(
        poVecDriver->Create("temp_vector", 0, 0, 0, GDT_Unknown, NULL)
    );
    if (poDS_ptr == nullptr) {
        FF_ERROR("Could not create in-memory vector dataset.");
        return;
    }
    ToGDALDataset(poDS_ptr.get(), f);

    // 4. Create an in-memory GDAL raster dataset from the target map 'm'
    GDALDriver* poRasDriver = GetGDALDriverManager()->GetDriverByName("MEM");
    if (poRasDriver == nullptr) {
        FF_ERROR("Could not get GDAL 'MEM' driver for raster data.");
        return;
    }
    const int nrRows{m->nrRows()};
    const int nrCols{m->nrCols()};
    // Using unique_ptr to ensure the dataset is closed automatically
    std::unique_ptr<GDALDataset, GdalDatasetDeleter> d_ptr(
        poRasDriver->Create("temp_raster", nrCols, nrRows, 1, GDT_Float32, nullptr)
    );
    if (d_ptr == nullptr) {
        FF_ERROR("Could not create in-memory raster dataset.");
        return;
    }
    ToGDALDataset(d_ptr.get(), m);

    // 5. Perform the rasterization
    GDALDatasetH raster_out_handle = d_ptr.get();
    GDALDatasetH vector_in_handle = poDS_ptr.get();
    int error = 0;

    // GDALRasterize burns the vector data onto the raster dataset provided.
    // The handle 'd_ptr' is modified in place.
    GDALRasterize(nullptr, raster_out_handle, vector_in_handle, psOptions_ptr.get(), &error);

    if (error != 0) {
        // Use CPLGetLastErrorMsg for a more descriptive error than just the integer code.
        FF_ERROR("Error during rasterization process. GDAL Error: " + std::string(CPLGetLastErrorMsg()));
        // Depending on severity, you might want to throw an exception here.
        // throw std::runtime_error("Rasterization failed.");
    }

    // 6. **CRITICAL FIX**: Read the data back from the (now modified) raster dataset into your map 'm'
    GDALRasterBand* result_band = d_ptr->GetRasterBand(1);
    if (result_band == nullptr) {
         FF_ERROR("Could not get raster band from result dataset.");
         throw std::runtime_error("Could not get raster band from result dataset.");
    }

    // Set a NoData value on the band before reading
    result_band->SetNoDataValue(-FLT_MAX);

    // Copy the pixel data from the in-memory GDAL dataset back to your cTMapf object.
    if (result_band->RasterIO(GF_Read, 0, 0, nrCols, nrRows, m->data[0],
            nrCols, nrRows, GDT_Float32, 0, 0) != CE_None) {
        FF_ERROR("Failed to read rasterized data back into map object.");
        throw std::runtime_error("Could not read raster band into map.");
    }

    // 7. Cleanup
    // All GDAL objects (datasets, options) are cleaned up automatically by their unique_ptr deleters.
    // The C-style strings in 'args' are freed by their unique_ptr deleters.

    if (do_delete_warped_shapefile) {
        delete f; // Clean up the temporary warped shapefile
    }
}

inline cTMapf * RasterizeGetCopy(cTMapf * m,ShapeFile * f,std::string attribute, bool burn = false, float burn_value = 1.0, bool invert = false, bool all_touched = false,bool add = false)
{
    cTMapf * m2 = m->GetCopy();

    Rasterize(m2,f,attribute,burn,burn_value,invert,all_touched,add);

    return m2;
}


inline void WalkPolyLinesOnRaster(cTMapf * m, ShapeFile * f, std::function<void(int,int,ShapeLayer * , Feature *, LSMShape* )>func,bool ony_do_edgepixels = true, bool enter_only = false, bool reverse = false)
{
    //Critical, assumes same CRS system!!
    BoundingBox extent = m->GetExtent();

    for(size_t l = 0; l < f->GetLayerCount(); l++)
    {
        ShapeLayer * lay = f->GetLayer(l);
        for(size_t i = 0; i < lay->GetFeatureCount(); i++)
        {
            Feature*f = lay->GetFeature(i);
            for(size_t k = 0; k < f->GetShapeCount(); k++)
            {
                LSMShape * s = f->GetShape(k);
                //TODO: fix extent of shapes, not updated automatically
                //if(s->GetBoundingBox().Overlaps(extent))
                {
                    int pcount = s->GetVertexCount();
                    for(int j = 0; j < pcount-1; j++)
                    {
                        //start and end point
                        LSMVector2 p1 = s->GetVertex(j);
                        LSMVector2 p2 = s->GetVertex(j+1);

                        if(reverse)
                        {
                            p1 = s->GetVertex(pcount-1 - j);
                            p2 = s->GetVertex(pcount-1 - j-1);
                        }

                        //alter them to the bounding box outlines of the map
                        std::optional<std::pair<LSMVector2, LSMVector2>> line_inbox = Geometry::LineBoxIntersect(p1,p2,extent);

                        //now do a line rasterizing algorithm and walk
                        if(line_inbox || extent.Contains(p1.x,p1.y) || extent.Contains(p2.x,p2.y))
                        {
                            int r0 = std::floor((p1.y - m->north())/m->cellSizeY());
                            int c0 = std::floor((p1.x - m->west())/m->cellSizeX());
                            int r1 = std::floor((p2.y - m->north())/m->cellSizeY());
                            int c1 = std::floor((p2.x - m->west())/m->cellSizeX());

                            //!!this can alter the line, dont do this
                            //r0 = std::max(0, std::min(target->nrRows()-1,r0));
                            //r1 = std::max(0, std::min(target->nrRows()-1,r1));
                            //c0 = std::max(0, std::min(target->nrCols()-1,c0));
                            //c1 = std::max(0, std::min(target->nrCols()-1,c1));

                            size_t max_iter = std::max(m->nrRows(),m->nrCols());
                            size_t iter_count = 0;
                            bool first= true;
                            bool is_prev_outormv = false;
                            Bresenham_Drawline(c0,r0,c1,r1,[&](int c, int r, int c0, int r0){

                                iter_count ++;
                                if(iter_count > max_iter)
                                {
                                    FF::cout << "shape rasterization stopped due to incorrect transsform of coordinates " <<std::endl;
                                    return false;
                                }

                                if(c > -1 && c < m->nrCols() && r > -1 && r < m->nrRows())
                                {
                                    bool do_pixel = !ony_do_edgepixels;
                                    if(ony_do_edgepixels )
                                    {
                                        do_pixel = m->CheckIsEdgeOfMaskedDomain(r,c);
                                    }
                                    if(do_pixel)
                                    {
                                        if(enter_only)
                                        {
                                            //if(iter_count < 3)
                                            //{
                                            //   do_pixel=true;
                                            //}else{
                                                do_pixel = is_prev_outormv;
                                            //}
                                        }
                                    }
                                    //FF::cout << r << " " << c << " " << is_prev_outormv << " " << enter_only << " " << do_pixel << " " << iter_count << " MV:" << OUTORMV(m,r,c) << std::endl;
                                    is_prev_outormv = OUTORMV(m,r,c);
                                    if(do_pixel)
                                    {
                                        func(r,c,lay,f,s);
                                    }

                                }else
                                {
                                    is_prev_outormv = true;
                                }
                                first =false;

                                return true;
                            });

                        }

                    }
                }

            }
        }
    }


}

#include "../geospatial/geocoordtransform.h"

inline void RasterizeGetShapeProps(ShapeFile * s, std::string attrib_name, cTMapf * prop) {
    //make the float buffers:
    for(int i = 0; i < s->GetLayerCount(); i++)
    {
        ShapeLayer * l = s->GetLayer(i);
        std::vector<float> point;
        std::vector<float> lengths;
        std::vector<float> types;
        std::vector<size_t> fids;
        double in_dx;
        int shapes = 0;

        l->AddAttribute(attrib_name,ATTRIBUTE_TYPE_FLOAT64);
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(s->GetProjection(),prop->GetProjection());

        auto addpoint  = [&](LSMVector2 p)
        {
            if(tr != nullptr)
            {
                if(!tr->IsGeneric())
                {
                    LSMVector2 pn = tr->Transform(p);
                    pn = LSMVector2((pn.x- prop->west())/prop->cellSizeX(),(pn.y- prop->north())/prop->cellSizeY());
                    point.push_back(pn.x);
                    point.push_back(pn.y);
                }else
                {
                    p = LSMVector2((p.x- prop->west())/prop->cellSizeX(),(p.y- prop->north())/prop->cellSizeY());
                    point.push_back(p.x);
                    point.push_back(p.y);
                }
            }else
            {
                p = LSMVector2((p.x- prop->west())/prop->cellSizeX(),(p.y- prop->north())/prop->cellSizeY());
                point.push_back(p.x);
                point.push_back(p.y);
            }
        };

        for(int i = 0; i < l->GetFeatureCount(); i++)
        {
            if(l->GetFeature(i)->GetShapeCount() >0)
            {
                LSMShape * s = l->GetFeature(i)->GetShape(0);

                if(s->GetType() == LISEM_SHAPE_POINT)
                {
                    //type is 2
                    types.push_back(2.0);
                    lengths.push_back(2.0);
                    fids.push_back(i);
                    LSMPoint * sp = (LSMPoint *)(s);
                    addpoint(LSMVector2(sp->GetX(),sp->GetY()));
                    addpoint(LSMVector2(sp->GetX() + sp->GetRadius(),sp->GetY()));

                }else if(s->GetType() == LISEM_SHAPE_LINE)
                {
                    //type is 0
                    types.push_back(0.0);
                    fids.push_back(i);
                    LSMLine * sp = (LSMLine *)(s);
                    lengths.push_back(sp->GetVertexCount());
                    for(int k = 0; k < sp->GetVertexCount();k++)
                    {
                        addpoint(sp->GetVertex(k));
                    }

                }if(s->GetType() == LISEM_SHAPE_POLYGON)
                {
                    //type is 1
                    types.push_back(0.0);
                    fids.push_back(i);
                    LSMPolygon * sp = (LSMPolygon *)(s);
                    lengths.push_back(sp->GetVertexCount());
                    for(int k = 0; k < sp->GetVertexCount();k++)
                    {
                        addpoint(sp->GetVertex(k));
                    }

                }if(s->GetType() == LISEM_SHAPE_MULTIPOINT)
                {
                    //type is 2
                    LSMMultiPoint * sp = (LSMMultiPoint *)(s);
                    if(sp->GetPointCount() > 0)
                    {
                        LSMPoint * spp = sp->GetPoint(0);
                        types.push_back(2.0);
                        fids.push_back(i);
                        lengths.push_back(2.0);
                        addpoint(LSMVector2(spp->GetX(),spp->GetY()));
                        addpoint(LSMVector2(spp->GetX() + spp->GetRadius(),spp->GetY()));
                    }

                }else if(s->GetType() == LISEM_SHAPE_MULTILINE)
                {
                    //type is 2
                    LSMMultiLine * sp = (LSMMultiLine *)(s);
                    if(sp->GetLineCount() > 0)
                    {
                        LSMLine * spp = sp->GetLine(0);
                        types.push_back(0.0);
                        fids.push_back(i);
                        lengths.push_back(spp->GetVertexCount());
                        for(int k = 0; k < spp->GetVertexCount();k++)
                        {
                            addpoint(spp->GetVertex(k));
                        }
                    }

                }if(s->GetType() == LISEM_SHAPE_MULTIPOLYGON)
                {
                    //type is 2
                    LSMMultiPolygon * sp = (LSMMultiPolygon *)(s);
                    if(sp->GetPolygonCount() > 0)
                    {
                        LSMPolygon * spp = sp->GetPolygon(0);
                        types.push_back(1.0);
                        fids.push_back(i);
                        lengths.push_back(spp->GetVertexCount());
                        for(int k = 0; k < spp->GetVertexCount();k++)
                        {
                            addpoint(spp->GetVertex(k));
                        }
                    }
                }
            }
        }

        shapes = types.size();
        std::vector<float>value;
        value.resize(shapes);

        do_raster_shape_props(prop->data[0],prop->Cols(),prop->Rows(),point.data(),value.data(),lengths.data(),types.data(),in_dx,shapes);

        //now set the feature attributes appropriately
        for(int i = 0; i < value.size(); i++)
        {
            l->SetFeatureAttribute(fids[i],attrib_name,value[i]);
        }

    }
}


inline void RasterizeGetShapePropsTot(ShapeFile * s, std::string attrib_name, cTMapf * prop, float mult = 1.0) {
    //make the float buffers:
    for(int i = 0; i < s->GetLayerCount(); i++)
    {
        ShapeLayer * l = s->GetLayer(i);
        std::vector<float> point;
        std::vector<float> lengths;
        std::vector<float> types;
        std::vector<size_t> fids;
        double in_dx;
        int shapes = 0;

        l->AddAttribute(attrib_name,ATTRIBUTE_TYPE_FLOAT64);
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(s->GetProjection(),prop->GetProjection());

        auto addpoint  = [&](LSMVector2 p)
        {
            if(tr != nullptr)
            {
                if(!tr->IsGeneric())
                {
                    LSMVector2 pn = tr->Transform(p);
                    pn = LSMVector2((pn.x- prop->west())/prop->cellSizeX(),(pn.y- prop->north())/prop->cellSizeY());
                    point.push_back(pn.x);
                    point.push_back(pn.y);
                }else
                {
                    p = LSMVector2((p.x- prop->west())/prop->cellSizeX(),(p.y- prop->north())/prop->cellSizeY());
                    point.push_back(p.x);
                    point.push_back(p.y);
                }
            }else
            {
                p = LSMVector2((p.x- prop->west())/prop->cellSizeX(),(p.y- prop->north())/prop->cellSizeY());
                point.push_back(p.x);
                point.push_back(p.y);
            }
        };

        for(int i = 0; i < l->GetFeatureCount(); i++)
        {
            if(l->GetFeature(i)->GetShapeCount() >0)
            {
                LSMShape * s = l->GetFeature(i)->GetShape(0);

                if(s->GetType() == LISEM_SHAPE_POINT)
                {
                    //type is 2
                    types.push_back(2.0);
                    lengths.push_back(2.0);
                    fids.push_back(i);
                    LSMPoint * sp = (LSMPoint *)(s);
                    addpoint(LSMVector2(sp->GetX(),sp->GetY()));
                    addpoint(LSMVector2(sp->GetX() + sp->GetRadius(),sp->GetY()));

                }else if(s->GetType() == LISEM_SHAPE_LINE)
                {
                    //type is 0
                    types.push_back(0.0);
                    fids.push_back(i);
                    LSMLine * sp = (LSMLine *)(s);
                    lengths.push_back(sp->GetVertexCount());
                    for(int k = 0; k < sp->GetVertexCount();k++)
                    {
                        addpoint(sp->GetVertex(k));
                    }

                }if(s->GetType() == LISEM_SHAPE_POLYGON)
                {
                    //type is 1
                    types.push_back(0.0);
                    fids.push_back(i);
                    LSMPolygon * sp = (LSMPolygon *)(s);
                    lengths.push_back(sp->GetVertexCount());
                    for(int k = 0; k < sp->GetVertexCount();k++)
                    {
                        addpoint(sp->GetVertex(k));
                    }

                }if(s->GetType() == LISEM_SHAPE_MULTIPOINT)
                {
                    //type is 2
                    LSMMultiPoint * sp = (LSMMultiPoint *)(s);
                    if(sp->GetPointCount() > 0)
                    {
                        LSMPoint * spp = sp->GetPoint(0);
                        types.push_back(2.0);
                        fids.push_back(i);
                        lengths.push_back(2.0);
                        addpoint(LSMVector2(spp->GetX(),spp->GetY()));
                        addpoint(LSMVector2(spp->GetX() + spp->GetRadius(),spp->GetY()));
                    }

                }else if(s->GetType() == LISEM_SHAPE_MULTILINE)
                {
                    //type is 2
                    LSMMultiLine * sp = (LSMMultiLine *)(s);
                    if(sp->GetLineCount() > 0)
                    {
                        LSMLine * spp = sp->GetLine(0);
                        types.push_back(0.0);
                        fids.push_back(i);
                        lengths.push_back(spp->GetVertexCount());
                        for(int k = 0; k < spp->GetVertexCount();k++)
                        {
                            addpoint(spp->GetVertex(k));
                        }
                    }

                }if(s->GetType() == LISEM_SHAPE_MULTIPOLYGON)
                {
                    //type is 2
                    LSMMultiPolygon * sp = (LSMMultiPolygon *)(s);
                    if(sp->GetPolygonCount() > 0)
                    {
                        LSMPolygon * spp = sp->GetPolygon(0);
                        types.push_back(1.0);
                        fids.push_back(i);
                        lengths.push_back(spp->GetVertexCount());
                        for(int k = 0; k < spp->GetVertexCount();k++)
                        {
                            addpoint(spp->GetVertex(k));
                        }
                    }
                }
            }
        }

        shapes = types.size();
        std::vector<float>value;
        value.resize(shapes);

        do_raster_shape_props_tot(prop->data[0],prop->Cols(),prop->Rows(),point.data(),value.data(),lengths.data(),types.data(),in_dx,shapes,mult);

        //now set the feature attributes appropriately
        for(int i = 0; i < value.size(); i++)
        {
            l->SetFeatureAttribute(fids[i],attrib_name,value[i]);
        }

    }
}

 /*   inline void EMSCRIPTEN_KEEPALIVE do_raster_shape_props(float*data_dem,int w, int h, float * point,
    float * values, float * lengths, float * types, float in_dx, int shapes)


*/





#endif // RASTERIZE_H
