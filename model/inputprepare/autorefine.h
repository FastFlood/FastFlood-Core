#ifndef AUTOREFINE_H
#define AUTOREFINE_H

#include "map/map.h"
#include "rasteralgorithms/gridresample.h"
inline GeoMapf * GetFastFloodPrimaryModelOptimizedDEM(GeoMapf*DEM,int size_target = 1200)
{
    //get resolution in meters
    //float cs = DEM->CellSizeXApproximateMeters();
    //get max of rows or cols
    int max_rowcol = std::max(DEM->Rows(),DEM->Cols());

    int factor = std::max(2,(int)std::ceil(((float)(max_rowcol))/((float)(size_target))));

    GeoMapf * DEMLR;
    if(max_rowcol < 350)
    {
        DEMLR =  DEM->GetCopy();

    }else
    {
        DEMLR =  DEM->GetCopy0Cascade(factor);
        CreateMapCascadeAvg(DEM,DEMLR,factor);
    }
    //our optimum is at least 0.5 what the user gave,
    //or at most 1000x1000 px

    //Can we do a nice integer resampling to the smallest version that fits our criteria
    //so, at least a factor 2, but at most a factor that makes it just smaller than 1000px


    return DEMLR;
}

inline std::shared_ptr<GeoMapf> ResampleOptionalMapWithSameRatio(std::shared_ptr<GeoMapf> input, std::shared_ptr<GeoMapf> dem_hr, std::shared_ptr<GeoMapf> dem_lr)
{
    if(input == nullptr)
    {
        return std::shared_ptr<GeoMapf>(nullptr);
    }
    int factor = ((int)dem_hr->nrCols())/std::max(1,(int)(dem_lr->nrCols()));
    GeoMapf * INPUTLR = dem_lr->GetCopy0();
    CreateMapCascadeAvg(input.get(),INPUTLR,factor);
    return std::shared_ptr<GeoMapf>(INPUTLR);
}



#endif // AUTOREFINE_H
