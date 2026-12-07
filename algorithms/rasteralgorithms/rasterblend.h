#ifndef RASTERBLEND_H
#define RASTERBLEND_H

#include "map/map.h"
#include "mapdistance.h"

//Values are written back into DEM,
//so the corrected updated DEM is returned through the first parameter
inline void BlendNationalDEMIntoGlobalDEM(GeoMapf* /*out*/ DEM , GeoMapf * DEMN, float pixdist_blend = 100)
{

    //we want to find areas that have data for DEM, and not for DEMN
    //this could be a whole bunch of different areas containing water (like in the AHN DTM)
    //this would cause strange elevation differences around those,
    //better to first fill gaps?
    std::shared_ptr<GeoMapf> demdif = std::shared_ptr<GeoMapf>(DEM->GetCopy0());

    //then get the distance field
    std::shared_ptr<GeoMapf> mask = std::shared_ptr<GeoMapf>(DEM->GetCopy0());
    GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
    {
        for(int c = 0; c < DEM->nrCols(); c++)
        {
            if(!std::isnormal(DEMN->data[r][c]))
            {
                pcr::setMV(DEMN->data[r][c]);
            }
            if (DEMN->data[r][c] > 1e10 || DEMN->data[r][c] <  -1e10) {
                pcr::setMV(DEMN->data[r][c]);
            }

            if(!pcr::isMV(DEMN->data[r][c]))
            {
                mask->data[r][c] = 1.0;
            }else
            {
                mask->data[r][c] = 0.0;
            }
            if(!pcr::isMV(DEMN->data[r][c]) && !pcr::isMV(DEM->data[r][c]))
            {
                demdif->data[r][c] = DEMN->data[r][c] - DEM->data[r][c];
            }else
            {
                pcr::setMV(demdif->data[r][c]);
            }
        }
    });
    GetTPool().waitext();

    float dx =1;
    std::shared_ptr<GeoMapf> dist = EikonalSolve(mask,dx,4);

    //interpolate outwards the differences
    MapDataFill(demdif.get(),pixdist_blend,10,false);
    //writeRaster(*dist.get(),"demdist.tif");
    //writeRaster(*demdif,"demdif.tif");

    //then based on distance blend it
    GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
    {
        for(int c = 0; c < DEM->nrCols(); c++)
        {
            if(!pcr::isMV(DEMN->data[r][c]))
            {
                DEM->data[r][c] = DEMN->data[r][c];
            }else if(!pcr::isMV(DEM->data[r][c]))
            {
                float distv= pixdist_blend;
                if(!pcr::isMV(dist->data[r][c]))
                {
                    distv = std::max(0.f, std::min(pixdist_blend,dist->data[r][c]));
                }
                float w = 1.0 - distv/std::max(1.0f,pixdist_blend);

                float demo = DEM->data[r][c];
                if(!pcr::isMV(demdif->data[r][c]))
                {
                    DEM->data[r][c] = (DEM->data[r][c] + demdif->data[r][c])* w + (1.0-w) * DEM->data[r][c];
                }
                if ((pcr::isMV(DEM->data[r][c]) || !std::isnormal(DEM->data[r][c]) || DEM->data[r][c] > 1e10f || DEM->data[r][c] < -1e10f)) {
                    DEM->data[r][c] = demo;
                }

            }else
            {
                pcr::setMV(DEM->data[r][c]);
            }

        }
    });
    GetTPool().waitext();

}

#endif // RASTERBLEND_H
