#ifndef VECTORWARP_H
#define VECTORWARP_H

#include "gdal.h"
#include "ogr_spatialref.h"
#include "ogr_api.h"
#include "gdal_utils.h"
#include <iostream>
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "ogr_spatialref.h"
#include "gdal_utils.h"
#include "gdal.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/shape/shapelayer.h"

#include "../geospatial/map/map.h"


inline static ShapeFile * VectorWarp(ShapeFile * s_in,GeoProjection p_out,bool segmentize = false,double dist_max = 1.0, bool simplify = false, double dist_threshold = 1.0)
{
    std::vector<char*> args;
    if(segmentize)
    {
        args.push_back(strdup(("-segmentize")));
        args.push_back(strdup((to_string<double>(dist_max).c_str())));
    }if(simplify)
    {
        args.push_back(strdup(("-simplify")));
        args.push_back(strdup((to_string<double>(dist_threshold).c_str())));
    }
    //if(!(s_in->GetProjection().IsEqualTo(p_out)))
    {
        args.push_back(strdup(("-t_srs")));
        std::string temp = p_out.toString();//p_out.GetWKT();//((std::string("EPSG:") + to_string<int>(p_out.GetEPSG())));
        args.push_back(strdup(temp.c_str()));
    }

    args.push_back(strdup("-s_srs"));
    std::string srcSRS = s_in->GetProjection().toString();//"EPSG:" + to_string<int>(s_in->GetProjection().GetEPSG());
    args.push_back(strdup(srcSRS.c_str()));

    args.push_back(nullptr);
    GDALVectorTranslateOptions *warpoptions = GDALVectorTranslateOptionsNew(args.data(),nullptr);

    GDALDriver *poDriver;

    std::vector<GDALDatasetH> SourceVectors;
    std::vector<GDALDataset *> SourceVectorsP;
    const char *pszDriverName = "Memory";

    poDriver = GetGDALDriverManager()->GetDriverByName(pszDriverName );
    if( poDriver == NULL )
    {
        FF::cout << "Could not get vector file driver for memory" << std::endl;
        return new ShapeFile();
    }

    GDALDataset *poDS;

    poDS = poDriver->Create("temp1", 0, 0, 0, GDT_Unknown, NULL );
    if( poDS == NULL )
    {
        FF::cout << "Could not write to file: temp1 using driver: memory" << std::endl;
        return new ShapeFile();
    }

    GDALDataset * d = poDriver->Create("temp1", 0, 0, 0, GDT_Unknown, NULL );
    if( poDS == NULL )
    {
        FF::cout << "Could not write to file: temp1 using driver: memory" << std::endl;
        return new ShapeFile();
    }

    GDALDatasetH TargetVector = d->ToHandle(d);

    //convert my own data to gdal structure
    ToGDALDataset(poDS,s_in);


    SourceVectorsP.push_back(poDS);
    SourceVectors.push_back(poDS->ToHandle(poDS));


    int error = 0;
    GDALDatasetH out = GDALVectorTranslate(nullptr,TargetVector,1,SourceVectors.data(),warpoptions,&error);

    ShapeFile * target = FromGDALDataset(d);

    GDALClose( (GDALDataset*) d );
    for(int i = 0; i < SourceVectors.size(); i++)
    {
        GDALClose( (GDALDataset*) SourceVectorsP.at(i));
    }

    GDALVectorTranslateOptionsFree(warpoptions);


    if(out == nullptr)
    {
        FF::cout << std::string("Could not complete vector warping operation") + std::string(simplify?" with simplification": "") + std::string(segmentize?" with segmentation": "") << std::endl;
        return new ShapeFile();
    }

    target->SetProjection(p_out);
    return target;

}

inline static ShapeFile * VectorWarp(ShapeFile * in_s,GeoProjection * out)
{
    return VectorWarp(in_s,*out);
}


inline static ShapeFile * Simplify(ShapeFile * in_s, float dist_threshold)
{
    return VectorWarp(in_s,(in_s->GetProjection()),false,0.0,true,dist_threshold);
}

inline static ShapeFile * Segmentize(ShapeFile * in_s, float dist_max)
{
    return VectorWarp(in_s,(in_s->GetProjection()),true,dist_max);
}



#endif // VECTORWARP_H
