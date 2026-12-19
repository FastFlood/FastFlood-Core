#ifndef ALGORITHMS_H
#define ALGORITHMS_H


#include "map.h"
#include "../shape/shapefile.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../io/iogdal.h"

#if FF_HAS_OPENCV
#include <opencv2/opencv.hpp>
#else
#include <cmath>
#endif

#if FF_HAS_OPENCV
inline static GeoMapf * BilateralFilter(GeoMapf * Map, int size,  float sigma_space, float sigma_val)
{

    cv::Mat original_ = cv::Mat(Map->nrRows(),Map->nrCols(), CV_32F,0.0);

    for(int r = 0; r < Map->nrRows(); r++)
    {
        for(int c = 0; c < Map->nrCols(); c++)
        {
            if(!pcr::isMV(Map->data[r][c]))
            {
                original_.at<float>(r,c) = Map->data[r][c];
            }else
            {
                original_.at<float>(r,c) = 0.0;
            }
        }
    }


    cv::Mat result_;
    bilateralFilter(original_,result_,size,sigma_val,sigma_space);

    GeoMapf * res = Map->GetCopy0();


    for(int r = 0; r < Map->nrRows(); r++)
    {
        for(int c = 0; c < Map->nrCols(); c++)
        {
            res->data[r][c] = result_.at<float>(r,c);
        }
    }

    return res;

}
#else
// the bilateral filter without OpenCV (WebAssembly, builds without it): as cv::bilateralFilter, a window of size cells
// (diameter), weights of the distance (sigma_space, cells) and of the difference of the values (sigma_val); missing
// cells take no part and stay missing
inline static GeoMapf * BilateralFilter(GeoMapf * Map, int size,  float sigma_space, float sigma_val)
{
    GeoMapf * res = Map->GetCopy0();
    int rad = std::max(1,size/2);
    double ss = 2.0 * std::max(1e-6f,sigma_space) * std::max(1e-6f,sigma_space), sv = 2.0 * std::max(1e-6f,sigma_val) * std::max(1e-6f,sigma_val);
    int rows = Map->nrRows(), cols = Map->nrCols();
    #pragma omp parallel for
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float v = Map->data[r][c];
            if(pcr::isMV(v)) { pcr::setMV(res->data[r][c]); continue; }
            double sw = 0.0, sum = 0.0;
            for(int dr = -rad; dr <= rad; dr++)
            {
                int rr = r + dr;
                if(rr < 0 || rr >= rows) continue;
                for(int dc = -rad; dc <= rad; dc++)
                {
                    int cc = c + dc;
                    if(cc < 0 || cc >= cols) continue;
                    float w2 = Map->data[rr][cc];
                    if(pcr::isMV(w2)) continue;
                    double w = std::exp(-(dr * dr + dc * dc)/ss - (double)(w2 - v) * (w2 - v)/sv);
                    sw += w;
                    sum += w * w2;
                }
            }
            res->data[r][c] = (float)(sw > 0.0? sum/sw : v);
        }
    }
    return res;
}
#endif


inline static void RasterWarp(GeoMapf * target, std::vector<GeoMapf *> inputmaps, std::string interpolation)
{

    FF::cout << "rasterwarp " << interpolation << std::endl;
    CPLStringList sl;
    sl.AddString("overwrite");
    sl.AddString("-r");
    sl.AddString(interpolation.data());
    sl.AddNameValue("r",interpolation.data());
    sl.AddNameValue("-r",interpolation.data());

    //the options of gdalwarp: the resampling method and its short form (as before), in a CPLStringList (GDAL copies
    //them; no string literals as char *)
    const char * method = "bilinear";
    const char * shortopt = "-rb";
    if(interpolation == "nearest") { method = "nearest"; shortopt = "-rn"; }
    else if(interpolation == "cubic" || interpolation == "bicubic") { method = "cubic"; shortopt = "-rc"; }
    else if(interpolation == "cubicspline") { method = "cubicspline"; shortopt = "-rcs"; }
    else if(interpolation == "lanczos") { method = "lanczos"; shortopt = "-rl"; }
    else if(interpolation == "average") { method = "average"; shortopt = "-ra"; }
    CPLStringList warpargs;
    warpargs.AddString("-overwrite");
    warpargs.AddString("-r");
    warpargs.AddString(method);
    warpargs.AddString(shortopt);
    GDALWarpAppOptions *warpoptions = GDALWarpAppOptionsNew(warpargs.List(),nullptr);


    GDALDriver *poDriver;

    poDriver = GetGDALDriverManager()->GetDriverByName(
        "MEM");
    if( poDriver == NULL )
    {
        FF::cout << "Error in warping map, driver MEM not found" <<std::endl;
        return;
    }

    int const nrRows{target->nrRows()};
    int const nrCols{target->nrCols()};
    int const nrBands{1};
    GDALDataset * d = poDriver->Create("temp2",
                  nrCols, nrRows, nrBands, GDT_Float32, nullptr);

       FF::cout << "rasterwarp2" << std::endl;

    ToGDALDataset(d,target);
    GDALDatasetH TargetRaster = d->ToHandle(d);


       FF::cout << "rasterwarp3" << std::endl;
    std::vector<GDALDatasetH> SourceRasters;
    std::vector<GDALDataset *> SourceRastersP;
    for(int i = 0; i < inputmaps.size(); i++)
    {
        std::string name = "tempin_"+ std::to_string(i);
        GeoMapf * m = inputmaps.at(i);

        int const snrRows{m->nrRows()};
        int const snrCols{m->nrCols()};
        int const snrBands{1};
        GDALDataset * d2 = poDriver->Create("temp2",
                      snrCols, snrRows, snrBands, GDT_Float32, nullptr);

        ToGDALDataset(d2,m);
        SourceRastersP.push_back(d2);
        SourceRasters.push_back(d2->ToHandle(d2));


    }
   FF::cout << "rasterwarp4 " << std::endl;
    int error = 0;

    GDALDatasetH out = GDALWarp(nullptr,TargetRaster,SourceRasters.size(),SourceRasters.data(),warpoptions,&error);
   FF::cout << "rasterwarp5 " << error << std::endl;
    auto band = d->GetRasterBand(1);
    band->SetNoDataValue(-FLT_MAX);
    if(band->RasterIO(GF_Read, 0, 0, nrCols, nrRows, target->data[0],
            nrCols, nrRows, GDT_Float32, 0, 0) != CE_None) {
        FF::cout << "Raster band " << 1 << " cannot be read." << std::endl;
        throw 1;
    }
   FF::cout << "rasterwarp6" << std::endl;
    GDALClose( (GDALDataset*) d );
    for(int i = 0; i < SourceRasters.size(); i++)
    {
        GDALClose( (GDALDataset*) SourceRastersP.at(i));
    }

    GDALWarpAppOptionsFree(warpoptions);


    if(out == nullptr)
    {
        FF::cout << "Could not complete warping operation" << std::endl;
        throw 1;
    }

}

inline static GeoMapf* RasterWarpGetCopy(GeoMapf * target, GeoMapf * inputmaps, std::string interpolation)
{
    GeoMapf * targetn = target->GetCopy();
    RasterWarp(targetn,{inputmaps},interpolation);
    return targetn;

}

inline static GeoMapf* RasterWarpGetCopy(GeoMapf * target, std::vector<GeoMapf *> inputmaps, std::string interpolation)
{
    GeoMapf * targetn = target->GetCopy();
    RasterWarp(targetn,inputmaps,interpolation);
    return targetn;

}
//MULTI-BAND WARP, not a multi-input warp. So all target bands are assumed exact same position, and same for all in bands
inline void WarpMapToTarget(std::vector<GeoMapf *> target, std::vector<GeoMapf*> in, std::string interpolation = "cubic")
{
    for(int i = 0; i < target.size(); i++)
    {
        RasterWarp(target[i],{in[i]},interpolation);
    }
}

inline static GeoMapf * RasterMerge(std::vector<GeoMapf *> inputmaps, std::string interpolation)
{
    //first get a target map that encompasses all the input maps

    if(inputmaps.size() == 0)
    {
        FF_ERROR("Can not merge an empty list of maps");

    }
    BoundingBox b = inputmaps.at(0)->GetBoundingBox();
    double dx = std::abs(inputmaps.at(0)->cellSizeX());
    double dy = std::abs(inputmaps.at(0)->cellSizeY());
    bool dx_is_neg = false;
    bool dy_is_neg = false;
    for(int i = 0; i < inputmaps.size(); i++)
    {
        b.MergeWith(inputmaps.at(i)->GetBoundingBox());

        if(inputmaps.at(i)->cellSizeX() < 0.0)
        {
            dx_is_neg = true;
        }
        if(inputmaps.at(i)->cellSizeY() < 0.0)
        {
            dy_is_neg = true;
        }

        dx = std::min(dx,std::abs(inputmaps.at(i)->cellSizeX()));
        dy = std::min(dy,std::abs(inputmaps.at(i)->cellSizeY()));
    }


    int rows = std::max(1,((int)(b.GetSizeY()/dy)));
    int cols = std::max(1,((int)(b.GetSizeX()/dx)));

    double west = dx_is_neg? b.GetMaxX():b.GetMinX();
    double north = dy_is_neg? b.GetMaxY():b.GetMinY();
    double cell_size = dx_is_neg? -dx:dx;
    double cell_sizeY  = dy_is_neg? -dy:dy;

    MaskedRaster<float> raster_data(rows,cols, north,west , cell_size, cell_sizeY );
    GeoMapf *target = new GeoMapf(std::move(raster_data),inputmaps.at(0)->GetProjection().GetWKT(),"");

    RasterWarp(target,inputmaps,interpolation);

    return target;
}


inline static std::vector<GeoMapf *> RasterProject(std::vector<GeoMapf *> inputmaps, GeoProjection * p, std::string interpolation)
{

    FF::coutI << "rasterproject, similar to warp, but target raster is determined by algorithm" << std::endl;
    CPLStringList sl;
    sl.AddString("overwrite");
    sl.AddNameValue("s",interpolation.c_str());


    GDALWarpAppOptions *warpoptions = GDALWarpAppOptionsNew(sl.List(),nullptr);

    GDALDriver *poDriver;

    poDriver = GetGDALDriverManager()->GetDriverByName(
        "MEM");
    if( poDriver == NULL )
    {
        FF_ERROR("Could not get raster file driver for memory");
        throw 1;
    }

        FF::coutI << "Creating Source Datasets" << std::endl;
     std::vector<GDALDatasetH> SourceRasters;
     std::vector<GDALDataset *> SourceRastersP;

     GeoMapf * mtemp = inputmaps.at(0);

     int const snrRows{mtemp->nrRows()};
     int const snrCols{mtemp->nrCols()};
     int const snrBands{static_cast<int>(inputmaps.size())};
     GDALDataset * d2 = poDriver->Create("temp2",
                   snrCols, snrRows, snrBands, GDT_Float32, nullptr);
     SourceRastersP.push_back(d2);
     SourceRasters.push_back(d2->ToHandle(d2));


     FF::coutI << "Uploading Source Datasets" << std::endl;

     for(int i = 0; i < inputmaps.size(); i++)
     {
         std::string name = "tempin_"+ to_string<int>(i);
         GeoMapf * m = inputmaps.at(i);
         ToGDALDataset(d2,m,i+1);
     }


     FF::coutI << "creating transformer" << std::endl;

    // Create a transformer that maps from source pixel/line coordinates
    // to destination georeferenced coordinates (not destination
    // pixel line).  We do that by omitting the destination dataset
    // handle (setting it to NULL).
    void *hTransformArg;
    hTransformArg =
        GDALCreateGenImgProjTransformer( SourceRasters.at(0), NULL, NULL, p->GetWKT().c_str(),
                                         FALSE, 0, 1 );
    CPLAssert( hTransformArg != NULL );


    FF::coutI << "creating output definition" << std::endl;


    // Get approximate output georeferenced bounds and resolution for file.
    double transformation[6];
    int nPixels=0, nLines=0;
    CPLErr eErr;
    eErr = GDALSuggestedWarpOutput( SourceRasters.at(0),
                                    GDALGenImgProjTransform, hTransformArg,
                                    transformation, &nPixels, &nLines );
    CPLAssert( eErr == CE_None );
    GDALDestroyGenImgProjTransformer( hTransformArg );

    FF::coutI << "creating output gdal dataset " << nPixels << " " << nLines << " " << std::endl;

    GDALDataset * d = poDriver->Create("temp2",
                  nPixels, nLines, inputmaps.size(), GDT_Float32, nullptr);

    d->SetGeoTransform(transformation);
    d->SetProjection(p->GetWKT().c_str());


    FF::coutI << "making output bands" << std::endl;


    std::vector<GeoMapf *> targets;

    for(int i = 0; i< inputmaps.size(); i++)
    {
        double const west{transformation[0]};
        double const north{transformation[3]};
        double const cell_size{transformation[1]};
        double const cell_sizeY{transformation[5]};

        MaskedRaster<float> raster_data(nLines, nPixels, north,west , cell_size, cell_sizeY );
        GeoMapf *target = new GeoMapf(std::move(raster_data),p->GetWKT(),"");
        targets.push_back(target);
    }

    GDALDatasetH TargetRaster = d->ToHandle(d);


   FF::coutI << "actual warping" << std::endl;
    int error = 0;

    GDALDatasetH out = GDALWarp(nullptr,TargetRaster,1,SourceRasters.data(),warpoptions,&error);

    FF::coutI << "Loading gdal results into maps" << std::endl;

    for(int i = 0; i < inputmaps.size(); i++)
    {
        auto band = d->GetRasterBand(i+1);
        band->SetNoDataValue(-FLT_MAX);

        if(band->RasterIO(GF_Read, 0, 0, nPixels, nLines, targets[i]->data[0],
                nPixels, nLines, GDT_Float32, 0, 0) != CE_None) {
            FF_ERROR(std::string("Raster band ") + to_string<int>(i) + " cannot be read.");
            throw 1;
        }
    }


   FF::coutI << "rasterwarp6" << std::endl;
    GDALClose( (GDALDataset*) d );
    for(int i = 0; i < SourceRasters.size(); i++)
    {
        GDALClose( (GDALDataset*) SourceRastersP.at(i));
    }

    GDALWarpAppOptionsFree(warpoptions);


    if(out == nullptr)
    {
        FF_ERROR("Could not complete warping operation");
        throw 1;
    }

    return targets;

}

inline GeoMapf * RasterProject(GeoMapf * input, GeoProjection * proj, std::string interpolation)
{


    std::vector<GeoMapf *> bands = RasterProject(std::vector<GeoMapf*>({input}),proj,interpolation);

    return bands.at(0);
}


inline GeoMapf * FillRasterClassValues(GeoMapf * LU, std::vector<int> classes, std::vector<double> vals, double backupval = 0.0)
{

    GeoMapf * ret = LU->GetCopy0();
    for(int r = 0; r < LU->nrRows();r++)
    {
        for(int c = 0; c < LU->nrCols();c++)
        {
             ret->data[r][c] = backupval;

             for(int i = 0; i < std::min(vals.size(),classes.size()); i++)
             {
                 float classv = classes[i];
                 if(LU->data[r][c] > classv - 0.5 && LU->data[r][c] < classv + 0.5)
                 {
                     ret->data[r][c] = vals[i];
                    break;
                 }
             }

            if(pcr::isMV(ret->data[r][c]))
            {
                ret->data[r][c] = backupval;
            }
        }
    }

    return ret;


}

inline int ParseAndPutQin(std::string ff_input_qin1,std::string ff_input_qin2,std::string ff_input_qin3,GeoMapf * rainmap, float dx)
{
    size_t n_proc = 0;
    double qin_lat = std::stod(ff_input_qin1,&n_proc);
    if(n_proc == 0)
    {
        FFLastError() = "Can not parse number for discharge boundary condition";
        return -1;
    }
    double qin_lng = std::stod(ff_input_qin2,&n_proc);
    if(n_proc == 0)
    {
        FFLastError() = "Can not parse number for discharge boundary condition";
        return -1;
    }
    double qin_q = std::stod(ff_input_qin3,&n_proc);
    if(n_proc == 0)
    {
        FFLastError() = "Can not parse number for discharge boundary condition";
        return -1;
    }

    LSMVector2 pnew = LSMVector2(qin_lat,qin_lng);

    if(rainmap->projectionstring().size() == 0)
    {
        FF::cout << "Warning: Target projection for qin point empty, assuming input is in local coordinates" <<std::endl;
    }
    //input should be lat/lon
    GeoProjection p1 = GeoProjection::GetFromEPSG(4326);
    //FF::cout << "Target projection for qin point: " + rainmap->projection() <<std::endl;
    GeoProjection p2 = GeoProjection::GetFromWKT(rainmap->projectionstring());
    if(p2.IsValid())
    {
        //conver to local coordinates and then pixel row/col
        GeoCoordTransformer *tr = GeoCoordTransformer::GetCoordTransformer(p1,p2);
        //add this to the rainfall map
        pnew = tr->Transform(LSMVector2(qin_lat,qin_lng));
        delete tr;
    }else
    {
        FF::cout << "Warning: Target projection for qin point invalid, assuming input is in local coordinates" <<std::endl;
    }

    int r = (pnew.y - rainmap->north())/rainmap->cellSizeY();
    int c = (pnew.x - rainmap->west())/rainmap->cellSizeX();

    FF::cout << "Qin target: " << r << " " << c << " q:"  << qin_q <<std::endl;

    if(r > -1 && c > -1 && r < rainmap->nrRows() && c < rainmap->nrCols())
    {
        FF::cout << "write value " << qin_q * 3600.0 * 1000.0/(std::fabs(dx)*std::fabs(dx)) << std::endl;
        rainmap->data[r][c] += qin_q * 3600.0 * 1000.0/(std::fabs(dx)*std::fabs(dx));
    }

    return 0;
}

inline GeoMapf * ChannelizeMinDEM(GeoMapf * DEM, ShapeFile * s)
{
    GeoMapf * ret = DEM->GetCopy();
    GeoMapf * mask = DEM->GetCopy0();

    //get a list of polylines
    Rasterize(mask,s,"",true,1.0,false,true,false);


    float DEM_min = 1e31;
    float DEM_chan_max = -1e31;
    bool found = false;
    bool found_ch = false;
    for(int r = 0; r < ret->nrRows();r++)
    {
        for(int c = 0; c < ret->nrCols();c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                if(!found)
                {
                    found = true;
                }
                DEM_min = std::min(DEM_min,DEM->data[r][c]);
                if(mask->data[r][c] > 0.5f)
                {
                    if(!found_ch)
                    {
                        found_ch =true;
                    }
                    DEM_chan_max = std::max(DEM_chan_max,DEM->data[r][c]);
                }
            }
        }
    }
    //fill the values

    if(found && found_ch)
    {
        float dif = DEM_chan_max - DEM_min;
        for(int r = 0; r < ret->nrRows();r++)
        {
            for(int c = 0; c < ret->nrCols();c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    if(mask->data[r][c] > 0.5f)
                    {
                        ret->data[r][c] -= dif;
                    }
                }
            }
        }
    }

    //return the new map
    delete mask;
    return ret;



}
#endif // ALGORITHMS_H
