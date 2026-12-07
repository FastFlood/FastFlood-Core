#ifndef DEMCHANNEL_H
#define DEMCHANNEL_H

#include "../geospatial/map/map.h"
#include "../algorithms/rasteralgorithms/monotonicreconstruct.h"
#include "../algorithms/rasteralgorithms/spread.h"
#include "../algorithms/rasteralgorithms/spreadflow.h"
#include "../algorithms/rasteralgorithms/derivatives.h"
#include <map>
#include <set>
#include <unordered_set>
#include <unordered_map>
#include <string>
extern "C"
{

struct pl_vec2 {
  float x = 0.0;
  float y = 0.0;
  int direction = 0;
};




inline void ApplyConditionalLDD4Correction(GeoMapf*DEM,
        GeoMapf* GradX1,
        GeoMapf* GradX2,
        GeoMapf* GradY1,
        GeoMapf* GradY2,
        int iters,
        float dx,
        float min_drainchancor = 0.0,
        GeoMapf*RAININ = 0)
{

    GeoMapf * rtemp = RAININ? RAININ: GradX1->GetCopy1();
    //do flow accumulation
    GeoMapf * qdrain;



    qdrain = SpreadFlowMD2(rtemp,GradX1,GradX2,GradY1,GradY2,iters);

    double cellareakm = (dx * dx)/1000000.0;
    for (int r = 0; r < GradX1->Rows(); r++) {
    for (int c = 0; c < GradX1->Cols(); c++) {
        if (!pcr::isMV(DEM->data[r][c])) {

            if(qdrain->data[r][c] * cellareakm > min_drainchancor)
            {
                //see which one of the directions has the greatest outflow, and use that exclusively

                float gx1 = std::fabs(GradX1->data[r][c]);
                float gx2 = std::fabs(GradX2->data[r][c]);
                float gy1 = std::fabs(GradY1->data[r][c]);
                float gy2 = std::fabs(GradY2->data[r][c]);

                GradX1->data[r][c] = 0.0;
                GradX2->data[r][c] = 0.0;
                GradY1->data[r][c] = 0.0;
                GradY2->data[r][c] = 0.0;

                int retldd = 0;
                if(gx1 > 0.0)
                {
                    if(gy1 > 0.0)
                    {
                        if(gy1 > gx1)
                        {
                            retldd = 2;
                        }else{
                            retldd = 4;
                        }
                    }else if(gy2 > 0.0)
                    {
                        if(gy2 > gx1)
                        {
                            retldd = 8;
                        }else{
                            retldd = 4;
                        }
                    }else{
                        retldd = 4;

                    }
                }else if(gx2 > 0.0)
                {
                    if(gy1 > 0.0)
                    {
                        if(gy1 > gx2)
                        {
                            retldd = 2;
                        }else{
                            retldd = 6;
                        }
                    }else if(gy2 > 0.0)
                    {
                        if(gy2 > gx2)
                        {
                            retldd = 8;
                        }else{
                            retldd = 6;
                        }
                    }else{
                        retldd = 6;

                    }
                }else if(gy1 >0.0)
                {
                    retldd = 2;
                }else if(gy2 >0.0)
                {
                    retldd = 8;
                }

                if(retldd == 8)
                {
                    GradY2->data[r][c] = 1.0;
                }else if(retldd == 6)
                {
                    GradX2->data[r][c] = 1.0;
                }else if(retldd == 2)
                {
                    GradY1->data[r][c] = -1.0;

                }else if(retldd == 4)
                {
                    GradX1->data[r][c] = -1.0;
                }
            }
        }
    }
    }

    if(!RAININ)
    {
        SAFE_DELETE(rtemp);

    }
    SAFE_DELETE(qdrain);
}

inline void SweepSourcedThresholdDif(GeoMapf* DEM,
                                     GeoMapf* MASK,
                                     float threshold_mask,
                                     float threshold_dif,
                                     GeoMapf * ret_source_r,
                                     GeoMapf* ret_source_c,
                                     GeoMapf* ret_source_d,
                                     GeoMapf* DEM_MON = nullptr,
                                     float dx =1.0)
{


    auto slope_lambda = [&](GeoMapf* demmap, int r, int c){

        float z = demmap->data[r][c];
        float zx1=z;float zx2=z;float zy1=z;float zy2=z;
        if(!OUTORMV(demmap,r,c-1))
        {
            zx1 =demmap->data[r][c-1];
        }
        if(!OUTORMV(demmap,r+1,c))
        {
            zy2 =demmap->data[r+1][c];
        }
        if(!OUTORMV(demmap,r-1,c))
        {
            zy1 =demmap->data[r-1][c];
        }
        if(!OUTORMV(demmap,r,c+1))
        {
            zx2 =demmap->data[r][c+1];
        }
        return std::fabs(zx1-zx2) + std::fabs(zy1 - zy2);
    };

    for(int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask)
            {
                ret_source_r->data[r][c] = r;
                ret_source_c->data[r][c] = c;
                ret_source_d->data[r][c] = 0;

                //ret_source_cums->data[r][c] = 0;

            }else
            {
                ret_source_r->data[r][c] = 0;
                ret_source_c->data[r][c] = 0;

                //ret_source_cums->data[r][c] = 0;

                pcr::setMV(ret_source_d->data[r][c]);
            }
        }
    }

    if(DEM_MON != nullptr)
    {
        auto f = [&](int r, int c){
            float d = 1e31;
            if(!pcr::isMV(ret_source_d->data[r][c]))
            {
                d = ret_source_d->data[r][c];
            }
            if(!OUTORMV(ret_source_d,r-1,c))
            {
                if(((ret_source_d->data[r-1][c] +1)< d) && -(DEM->data[(int)(ret_source_r->data[r-1][c])][(int)(ret_source_c->data[r-1][c])] - DEM->data[r][c]) < threshold_dif )
                {
                    if(DEM_MON->data[r][c] < DEM_MON->data[r-1][c] && !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        d = ret_source_d->data[r-1][c]+1;
                        ret_source_d->data[r][c] = ret_source_d->data[r-1][c]+1;
                        ret_source_r->data[r][c] = ret_source_r->data[r-1][c];
                        ret_source_c->data[r][c] = ret_source_c->data[r-1][c];
                    }
                }
            }
            if(!OUTORMV(ret_source_d,r+1,c))
            {
                if(((ret_source_d->data[r+1][c] +1)< d)  && -(DEM->data[(int)(ret_source_r->data[r+1][c])][(int)(ret_source_c->data[r+1][c])] - DEM->data[r][c]) < threshold_dif )
                {
                    if(DEM_MON->data[r][c] < DEM_MON->data[r+1][c] && !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        d = ret_source_d->data[r+1][c]+1;
                        ret_source_d->data[r][c] = ret_source_d->data[r+1][c]+1;
                        ret_source_r->data[r][c] = ret_source_r->data[r+1][c];
                        ret_source_c->data[r][c] = ret_source_c->data[r+1][c];
                    }
                }
            }
            if(!OUTORMV(ret_source_d,r,c-1))
            {
                if(((ret_source_d->data[r][c-1] +1)< d)  && -(DEM->data[(int)(ret_source_r->data[r][c-1])][(int)(ret_source_c->data[r][c-1])] - DEM->data[r][c]) < threshold_dif )
                {
                    if(DEM_MON->data[r][c] < DEM_MON->data[r][c-1] && !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        d = ret_source_d->data[r][c-1]+1;
                        ret_source_d->data[r][c] = ret_source_d->data[r][c-1]+1;
                        ret_source_r->data[r][c] = ret_source_r->data[r][c-1];
                        ret_source_c->data[r][c] = ret_source_c->data[r][c-1];
                    }
                }
            }
            if(!OUTORMV(ret_source_d,r,c+1))
            {
                if(((ret_source_d->data[r][c+1] +1)< d)  && -(DEM->data[(int)(ret_source_r->data[r][c+1])][(int)(ret_source_c->data[r][c+1])] - DEM->data[r][c]) < threshold_dif )
                {
                    if(DEM_MON->data[r][c] < DEM_MON->data[r][c+1] && !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        d = ret_source_d->data[r][c+1]+1;
                        ret_source_d->data[r][c] = ret_source_d->data[r][c+1]+1;
                        ret_source_r->data[r][c] = ret_source_r->data[r][c+1];
                        ret_source_c->data[r][c] = ret_source_c->data[r][c+1];
                    }
                }
            }
        };
        for(int i =0; i < 6; i++)
        {
            for(int r = 0; r < DEM->Rows(); r++)
            {
                for(int c = 0; c < DEM->Cols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
            for(int r = DEM->Rows() -1; r >-1; r--)
            {
                for(int c = 0; c < DEM->Cols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
            for(int r = 0; r < DEM->Rows(); r++)
            {
                for(int c = DEM->Cols()-1; c >-1; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
            for(int r = DEM->Rows() -1; r >-1; r--)
            {
                for(int c = DEM->Cols()-1; c >-1; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
        }

    }else
    {
        auto f = [&](int r, int c){
            float d = 1e31;
            if(!pcr::isMV(ret_source_d->data[r][c]))
            {
                d = ret_source_d->data[r][c];
            }

            //get slope value to accumulate


            if(!OUTORMV(ret_source_d,r-1,c))
            {
                if(((ret_source_d->data[r-1][c]+1) < d) && (std::fabs(-(DEM->data[(int)(ret_source_r->data[r-1][c])][(int)(ret_source_c->data[r-1][c])] - DEM->data[r][c])) < threshold_dif ) )
                {
                    if( !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        float slope_h = slope_lambda(DEM,r,c);
                        float cums_h = dx * slope_h;
                        if(cums_h < 750.0)
                        {
                            d = ret_source_d->data[r-1][c]+1;
                            ret_source_d->data[r][c] = ret_source_d->data[r-1][c]+1;

                            ret_source_r->data[r][c] = ret_source_r->data[r-1][c];
                            ret_source_c->data[r][c] = ret_source_c->data[r-1][c];
                        }
                    }
                }
            }
            if(!OUTORMV(ret_source_d,r+1,c))
            {
                if(((ret_source_d->data[r+1][c]+1) < d)  && (std::fabs(-(DEM->data[(int)(ret_source_r->data[r+1][c])][(int)(ret_source_c->data[r+1][c])] - DEM->data[r][c])) < threshold_dif  ))
                {
                    if( !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        float slope_h = slope_lambda(DEM,r,c);
                        float cums_h = dx * slope_h;
                        if(cums_h < 750.0)
                        {

                            d = ret_source_d->data[r+1][c]+1;
                            ret_source_d->data[r][c] = ret_source_d->data[r+1][c]+1;

                            ret_source_r->data[r][c] = ret_source_r->data[r+1][c];
                            ret_source_c->data[r][c] = ret_source_c->data[r+1][c];
                        }
                    }
                }
            }
            if(!OUTORMV(ret_source_d,r,c-1))
            {
                if(((ret_source_d->data[r][c-1]+1) < d)  && (std::fabs(-(DEM->data[(int)(ret_source_r->data[r][c-1])][(int)(ret_source_c->data[r][c-1])] - DEM->data[r][c])) < threshold_dif ))
                {
                    if( !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {

                        float slope_h = slope_lambda(DEM,r,c);
                        float cums_h = dx * slope_h;
                        if(cums_h < 750.0)
                        {
                            d = ret_source_d->data[r][c-1]+1;
                            ret_source_d->data[r][c] = ret_source_d->data[r][c-1]+1;

                            ret_source_r->data[r][c] = ret_source_r->data[r][c-1];
                            ret_source_c->data[r][c] = ret_source_c->data[r][c-1];
                        }
                    }
                }
            }
            if(!OUTORMV(ret_source_d,r,c+1))
            {
                if(((ret_source_d->data[r][c+1]+1) < d)  && (std::fabs(-(DEM->data[(int)(ret_source_r->data[r][c+1])][(int)(ret_source_c->data[r][c+1])] - DEM->data[r][c])) < threshold_dif  ))
                {
                    if( !(!pcr::isMV(DEM->data[r][c]) && MASK->data[r][c] > threshold_mask))
                    {
                        float slope_h = slope_lambda(DEM,r,c);
                        float cums_h = dx * slope_h;
                        if(cums_h < 750.0)
                        {
                           d = ret_source_d->data[r][c+1]+1;
                            ret_source_d->data[r][c] = ret_source_d->data[r][c+1]+1;

                            ret_source_r->data[r][c] = ret_source_r->data[r][c+1];
                            ret_source_c->data[r][c] = ret_source_c->data[r][c+1];
                        }
                    }
                }
            }
        };
        for(int i =0; i < 10; i++)
        {
            for(int r = 0; r < DEM->Rows(); r++)
            {
                for(int c = 0; c < DEM->Cols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
            for(int r = DEM->Rows() -1; r >-1; r--)
            {
                for(int c = 0; c < DEM->Cols(); c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
            for(int r = 0; r < DEM->Rows(); r++)
            {
                for(int c = DEM->Cols()-1; c >-1; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
            for(int r = DEM->Rows() -1; r >-1; r--)
            {
                for(int c = DEM->Cols()-1; c >-1; c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]) )
                    {
                        f(r,c);
                    }
                }
            }
        }

    }



}

    inline GeoMapf* SubCatchmentIDS(GeoMapf* DEM,GeoMapf* GradX1, GeoMapf*GradX2,GeoMapf*GradY1, GeoMapf * GradY2, GeoMapf * Q,float threshold = 0.0)
{
    GeoMapf* cid = GradX1->GetCopy();
    cid->setAllMV();

    //detect outflow points
    auto is_outflow = [&](int r, int c)
    {
        if(!pcr::isMV(DEM->data[r][c]))
        {
            if(GradX1->data[r][c]<-1e-12)
            {
                if(!OUTORMV(DEM,r,c-1))
                {
                    if (Q->data[r][c-1] < threshold) {
                        return false;
                    }
                }
            }
            if(GradX2->data[r][c]>1e-12)
            {
                if(!OUTORMV(DEM,r,c+1))
                {
                    if (Q->data[r][c+1] < threshold) {
                        return false;
                    }
                }
            }
            if(GradY1->data[r][c]<-1e-12)
            {
                if(!OUTORMV(DEM,r-1,c))
                {
                    if (Q->data[r-1][c] < threshold) {
                        return false;
                    }
                }
            }
            if(GradY2->data[r][c]>1e-12)
            {
                if(!OUTORMV(DEM,r+1,c))
                {
                    if (Q->data[r+1][c] < threshold) {
                        return false;
                    }
                }
            }
            return true;
        }else
        {
            return false;
        }

        return false;
    };

    int id = 0;
    for(int r = 0; r < cid->Rows(); r++)
    {
        for(int c = 0; c < cid->Cols(); c++)
        {
            bool outflow = is_outflow(r,c);
            if(outflow)
            {
                //walk network to assign id

                cid->data[r][c] = id;

                //(the cells upstream of the outflow, over the faces of the cells, get its id)
                FHCellStack stack = {{r,c}};
                while(!stack.empty())
                {
                    const FHCellRC at = stack.back();
                    cid->data[at.r][at.c] = id;
                    FHStepUpstreamByFaces(GradX1,GradX2,GradY1,GradY2,cid,stack);
                }

                id++;
            }
        }
    }


    return cid;
}
inline GeoMapf* CatchmentIDS(GeoMapf* DEM,GeoMapf* GradX1, GeoMapf*GradX2,GeoMapf*GradY1, GeoMapf * GradY2)
{
    GeoMapf* cid = GradX1->GetCopy();
    cid->setAllMV();

    //detect outflow points
    auto is_outflow = [&](int r, int c)
    {
        if(!pcr::isMV(DEM->data[r][c]))
        {
            if(GradX1->data[r][c]<-1e-12)
            {
                if(!OUTORMV(DEM,r,c-1))
                {
                    return false;
                }
            }
            if(GradX2->data[r][c]>1e-12)
            {
                if(!OUTORMV(DEM,r,c+1))
                {
                    return false;
                }
            }
            if(GradY1->data[r][c]<-1e-12)
            {
                if(!OUTORMV(DEM,r-1,c))
                {
                    return false;
                }
            }
            if(GradY2->data[r][c]>1e-12)
            {
                if(!OUTORMV(DEM,r+1,c))
                {
                    return false;
                }
            }
            return true;
        }else
        {
            return false;
        }

        return false;
    };

    int id = 0;
    for(int r = 0; r < cid->Rows(); r++)
    {
        for(int c = 0; c < cid->Cols(); c++)
        {
            bool outflow = is_outflow(r,c);
            if(outflow)
            {
                //walk network to assign id

                cid->data[r][c] = id;

                //(the cells upstream of the outflow, over the faces of the cells, get its id)
                FHCellStack stack = {{r,c}};
                while(!stack.empty())
                {
                    const FHCellRC at = stack.back();
                    cid->data[at.r][at.c] = id;
                    FHStepUpstreamByFaces(GradX1,GradX2,GradY1,GradY2,cid,stack);
                }

                id++;
            }
        }
    }


    return cid;
}
struct PairHash {
    std::size_t operator()(const std::pair<int, int>& p) const {
        return std::hash<int>()(p.first) ^ (std::hash<int>()(p.second) << 1);
    }
};


inline float GetWindowMaximumCascaded3(GeoMapf*DEM,
                              int r,
                              int c,
                              int windowsize, // must be multiple of 3,
                            float fill = 0.0
                                       )
{
    if(windowsize <= 1)
    {

        if(!OUTORMV(DEM,r,c))
        {
            return DEM->data[r][c];
        }else
        {
            return fill;
        }
    }
    //cascaded window average for a certain location.
    //get region range
    //do nested calls 3x subgrids

    float z =fill;
    bool found = false;
    for(int i = 0; i < 3; i++)
    {
        for(int j = 0; j < 3; j++)
        {
            z = std::max(z,GetWindowMaximumCascaded3(DEM,r + (i-1) * (windowsize/3),c + (j-1) * (windowsize/3),windowsize/3,fill));
        }
    }

    return z;


}
inline float GetRiverWidth(GeoMapf*DEM,
                          int r,
                          int c,
                          float h,
                          float dx)
{
    //cascaded slope check
    float z= DEM->data[r][c];
    if(pcr::isMV(DEM->data[r][c]))
    {
        return dx;
    }

    bool x1_out = false;
    bool x2_out = false;
    bool y1_out = false;
    bool y2_out = false;

    int out_count = 0;

    float w = dx;
    int cs = 1;
    for(int i = 0; i < 5; i++)
    {
        int out_count_here = 0;
        //get 4-directional values
        //if one has larger delta than hcrit
        //consider that one side blocked, and stop counting width
        if(!x1_out && (GetWindowMaximumCascaded3(DEM,r,c+cs,cs,z + 2.0 * h) - z) > h)
        {
            w = w +((float)(cs))*dx * std::min(1.0f,h/(GetWindowMaximumCascaded3(DEM,r,c+cs,cs,z + 2.0 * h) - z));
            out_count_here += 1;
            x1_out = true;
            if(out_count + out_count_here >1)
            {
                return w;
            }
        }else
        {
            w = w +((float)(cs))*dx;
        }
        if(!x2_out && (GetWindowMaximumCascaded3(DEM,r,c-cs,cs,z + 2.0 * h) - z) > h)
        {
            w = w +((float)(cs))*dx * std::min(1.0f,h/(GetWindowMaximumCascaded3(DEM,r,c-cs,cs,z + 2.0 * h) - z));
            out_count_here += 1;
            x2_out = true;
            if(out_count + out_count_here >1)
            {
                return w;
            }
        }else
        {
            w = w +((float)(cs))*dx;
        }
        if(!y1_out && (GetWindowMaximumCascaded3(DEM,r-cs,c,cs,z + 2.0 * h) - z) > h)
        {
            w = w +((float)(cs))*dx * std::min(1.0f,h/(GetWindowMaximumCascaded3(DEM,r-cs,c,cs,z + 2.0 * h) - z));
            out_count_here += 1;
            y1_out = true;
            if(out_count + out_count_here >1)
            {
                return w;
            }
        }else
        {
            w = w +((float)(cs))*dx;
        }
        if(!y2_out && (GetWindowMaximumCascaded3(DEM,r+cs,c,cs,z + 2.0 * h) - z) > h)
        {

            w = w +((float)(cs))*dx * std::min(1.0f,h/(GetWindowMaximumCascaded3(DEM,r+cs,c,cs,z + 2.0 * h) - z));
            out_count_here += 1;
            y2_out = true;

            if(out_count + out_count_here >1)
            {
                return w;
            }
        }else
        {
            w = w +((float)(cs))*dx;
        }

        out_count += out_count_here;
        cs = cs * 3;
    }
    return w;

}

//adjusts a flow network based on the drainage area, and a height threshold and drainage area threshold
//adjusts the data in-place
//===========================================================================================================================
//River splits (anabranches and distributaries) from the permanent water of the bathymetry estimate
//
//The routing follows the elevation model, so where a river divides (a side channel around an island, a distributary) all
//water takes one branch. Splits are only made inside the mapped permanent water (OpenStreetMap water areas, or the SWOT
//reach widths; g_ff_riversplit_mask, the bathymetry depth > 0) and only to water that cannot be seen from the main river
//in a straight line through that water (16 directions, the full length): within one connected river or lake, and for a
//channel opening straight off the river, the water stays with the main river, so a wide river, a lake, a reservoir or a
//directly visible side channel never gives a split. Per branch (a connected piece of such hidden water):
//  - it touches the main river (drainage area >= g_ff_riversplit_minarea_km2, in the water) where it starts;
//  - the routing does not already carry water there (at most 10% of the main river);
//  - anabranch: it touches the main river again at least max(1 km, 10 cells) further, downstream (a larger drainage area),
//    in a separate contact; the branch is routed through the water to that point and back into the main river;
//    distributary (one contact): the routing of the branch itself leads at least that far away from the start;
//  - the main river itself stays in the water over that stretch (else the hidden water is the mapped channel of the main
//    river beside an offset routing path, not a branch);
//  - fraction: width^2 of the branch / (width^2 of the branch + width^2 of the main river), at most 0.5; branches
//    narrower than 1.5 cells or with less than 5% are left out.
//The splits are found once per grid (the routing of the input preparation) and applied to every routing on that grid
//(the same splits in the model). Robust: the work is bounded (a budget on the visibility search, all other steps linear),
//nothing is changed outside the split paths, and a split that would create a loop in the flow network is undone (a
//topological sort of the flow network before and after).
//===========================================================================================================================
inline int g_ff_riversplit = 1;                       //(-riversplit 0: off)
inline GeoMapf * g_ff_riversplit_mask = nullptr;       //(permanent water > 0 on the routing grid: the bathymetry depth)
inline float g_ff_riversplit_minarea_km2 = 500.0f;    //(the main river: at least this drainage area)
struct FFRiverSplit
{
    int rs = -1, cs = -1;          //(the main river cell where the split starts)
    std::vector<int> path;         //(the cells after it, r*cols+c: each sends all its water to the next; the last one keeps
                                   //its own routing)
    int rx = -1, cx = -1;          //(where the water of the branch returns or leaves)
    float frac = 0.0f, w_main = 0.0f, w_branch = 0.0f, area_km2 = 0.0f;
    int type = 0;                  //(1 anabranch, 2 distributary)
    bool applied = false;          //(applied to the last routing)
};
inline std::vector<FFRiverSplit> g_ff_riversplits;
inline int g_ff_riversplit_rows = -1, g_ff_riversplit_cols = -1;
inline bool g_ff_riversplit_have = false;
inline void FFRiverSplitReset()
{
    g_ff_riversplits.clear();
    g_ff_riversplit_have = false;
    g_ff_riversplit_rows = -1;
    g_ff_riversplit_cols = -1;
}

namespace ffrs
{
static const int DR4[4] = {0,0,-1,1};
static const int DC4[4] = {-1,1,0,0};
struct Net
{
    GeoMapf * DEM; GeoMapf * X1; GeoMapf * X2; GeoMapf * Y1; GeoMapf * Y2;
    int R, C;
    inline bool valid(int r, int c) const
    {
        if(r < 0 || c < 0 || r >= R || c >= C) return false;
        float a = DEM->data[r][c], b = X1->data[r][c], d = X2->data[r][c], e = Y1->data[r][c], f = Y2->data[r][c];
        return !pcr::isMV(a) && !pcr::isMV(b) && !pcr::isMV(d) && !pcr::isMV(e) && !pcr::isMV(f) &&
               std::isfinite(b) && std::isfinite(d) && std::isfinite(e) && std::isfinite(f);
    }
    //(the outgoing fractions to the left, right, up, down; 0 towards invalid cells)
    inline float out(int r, int c, float f[4]) const
    {
        f[0] = std::max(0.0f,-X1->data[r][c]);
        f[1] = std::max(0.0f,X2->data[r][c]);
        f[2] = std::max(0.0f,-Y1->data[r][c]);
        f[3] = std::max(0.0f,Y2->data[r][c]);
        float s = 0.0f;
        for(int k = 0; k < 4; k++)
        {
            if(!(f[k] > 1e-12f) || !valid(r + DR4[k],c + DC4[k])) f[k] = 0.0f;
            s += f[k];
        }
        return s;
    }
};

//topological order of the flow network (Kahn); cells in or below a loop are not ordered (inorder 0). With acc: the
//accumulation of acc along the order (acc holds the own contribution on entry).
inline void Topo(const Net & n, std::vector<char> & inorder, std::vector<float> * acc)
{
    const size_t N = (size_t)n.R * (size_t)n.C;
    std::vector<unsigned char> indeg(N,0);
    std::vector<int> order;
    order.reserve(N/4 + 16);
    inorder.assign(N,0);
    float f[4];
    for(int r = 0; r < n.R; r++)
    {
        for(int c = 0; c < n.C; c++)
        {
            if(!n.valid(r,c)) continue;
            n.out(r,c,f);
            for(int k = 0; k < 4; k++) if(f[k] > 0.0f) indeg[(size_t)(r + DR4[k]) * n.C + (c + DC4[k])]++;
        }
    }
    for(int r = 0; r < n.R; r++)
    {
        for(int c = 0; c < n.C; c++)
        {
            size_t i = (size_t)r * n.C + c;
            if(n.valid(r,c) && indeg[i] == 0) order.push_back((int)i);
        }
    }
    for(size_t h = 0; h < order.size(); h++)
    {
        int i = order[h];
        inorder[(size_t)i] = 1;
        int r = i / n.C, c = i % n.C;
        float s = n.out(r,c,f);
        for(int k = 0; k < 4; k++)
        {
            if(!(f[k] > 0.0f)) continue;
            size_t j = (size_t)(r + DR4[k]) * n.C + (c + DC4[k]);
            if(acc != nullptr && s > 0.0f) (*acc)[j] += (*acc)[(size_t)i] * f[k]/s;
            if(--indeg[j] == 0) order.push_back((int)j);
        }
    }
}

//the cells on loops: of the cells Kahn could not order (on or below a loop), those from which a loop is reachable
//again (peeling the cells without an outflow inside that set, repeatedly)
inline void CycleCells(const Net & n, const std::vector<char> & inorder, std::vector<char> & cyc)
{
    const size_t N = (size_t)n.R * (size_t)n.C;
    cyc.assign(N,0);
    std::vector<unsigned char> outd(N,0);
    std::vector<int> st;
    float f[4];
    for(size_t i = 0; i < N; i++)
    {
        int r = (int)(i / n.C), c = (int)(i % n.C);
        if(inorder[i] || !n.valid(r,c)) continue;
        cyc[i] = 1;
        n.out(r,c,f);
        for(int k = 0; k < 4; k++) if(f[k] > 0.0f && !inorder[(size_t)(r + DR4[k]) * n.C + (c + DC4[k])]) outd[i]++;
    }
    for(size_t i = 0; i < N; i++) if(cyc[i] && outd[i] == 0) st.push_back((int)i);
    while(!st.empty())
    {
        int i = st.back(); st.pop_back();
        if(!cyc[(size_t)i]) continue;
        cyc[(size_t)i] = 0;
        int r = i / n.C, c = i % n.C;
        //(its upstream neighbours inside the set lose an outflow)
        for(int k = 0; k < 4; k++)
        {
            int r2 = r + DR4[k], c2 = c + DC4[k];
            if(r2 < 0 || c2 < 0 || r2 >= n.R || c2 >= n.C) continue;
            size_t j = (size_t)r2 * n.C + c2;
            if(!cyc[j]) continue;
            n.out(r2,c2,f);
            int kb = k ^ 1;  //(the direction from the neighbour back to this cell)
            if(f[kb] > 0.0f && outd[j] > 0 && --outd[j] == 0) st.push_back((int)j);
        }
    }
}

//width (m) of the water through a cell: the shortest run of water cells through it of the four line directions
inline float MaskWidth(const std::vector<char> & M, int R, int C, int r, int c, float dx, int cap)
{
    static const int dr[4] = {0,1,1,1}, dc[4] = {1,0,1,-1};
    float best = 1e30f;
    for(int d = 0; d < 4; d++)
    {
        int n = 1;
        for(int sgn = -1; sgn <= 1; sgn += 2)
        {
            for(int k = 1; k <= cap; k++)
            {
                int r2 = r + sgn * k * dr[d], c2 = c + sgn * k * dc[d];
                if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C || !M[(size_t)r2 * C + c2]) break;
                n++;
            }
        }
        float len = (float)n * dx * ((dr[d] != 0 && dc[d] != 0)? 1.41421356f : 1.0f);
        best = std::min(best,len);
    }
    return best;
}

//direction to a 4-neighbour (0 left, 1 right, 2 up, 3 down), -1 if not a 4-neighbour
inline int Dir4(int C, int i, int j)
{
    int r = i / C, c = i % C, r2 = j / C, c2 = j % C;
    for(int k = 0; k < 4; k++) if(r + DR4[k] == r2 && c + DC4[k] == c2) return k;
    return -1;
}

//send a fraction (1 - keep) of the water of cell i to its 4-neighbour j, the rest by the existing fractions
inline void SendTo(Net & n, int i, int j, float keep)
{
    int r = i / n.C, c = i % n.C;
    int k = Dir4(n.C,i,j);
    if(k < 0) return;
    float f[4];
    float s = n.out(r,c,f);
    if(!(s > 0.0f)) keep = 0.0f;
    for(int q = 0; q < 4; q++) f[q] = (s > 0.0f)? keep * f[q]/s : 0.0f;
    f[k] += 1.0f - keep;
    float t = std::max(1e-12f,f[0] + f[1] + f[2] + f[3]);
    n.X1->data[r][c] = -f[0]/t;
    n.X2->data[r][c] = f[1]/t;
    n.Y1->data[r][c] = -f[2]/t;
    n.Y2->data[r][c] = f[3]/t;
}
}

//find the splits on this routing (see above); M: the permanent water, acc: drainage area in cells
inline void FFRiverSplitDetect(const ffrs::Net & net, const std::vector<char> & M, const std::vector<float> & acc, float dx,
                               std::vector<FFRiverSplit> & out, std::string & msg)
{
    using namespace ffrs;
    out.clear();
    const int R = net.R, C = net.C;
    const size_t N = (size_t)R * C;
    const float thrA = (float)(g_ff_riversplit_minarea_km2 * 1.0e6/((double)dx * dx));
    const float Dmin = std::max(1000.0f,10.0f * dx);
    const int L = (int)std::min(4000.0f,std::ceil(10000.0f/dx));
    const unsigned short INF = 65535;
    auto isP = [&](size_t i) { return M[i] && acc[i] >= thrA; };
    //1. visibility from the main river through the water in straight lines in 16 directions (every 22.5 degrees), over
    //the full length (up to 10 km): water that can be seen in a straight line through the water from the main river is
    //the same water body (a wide river, a lake, a side channel opening straight off it) and never gets a split; only
    //water that is hidden behind land (an island, a bend of the banks) can be a branch
    std::vector<unsigned short> vstep(N,INF);
    std::vector<signed char> vdir(N,-1);
    std::vector<int> vorig(N,-1);
    double dsx[16], dsy[16];
    for(int d = 0; d < 16; d++) { dsx[d] = std::cos(d * 3.14159265358979/8.0); dsy[d] = std::sin(d * 3.14159265358979/8.0); }
    size_t nP = 0;
    for(size_t i = 0; i < N; i++) if(isP(i)) { vstep[i] = 0; vorig[i] = (int)i; nP++; }
    if(nP == 0)
    {
        msg = "no main river (drainage area >= " + std::to_string((int)g_ff_riversplit_minarea_km2) + " km2) in the permanent water";
        return;
    }
    const double budget = 80.0 * (double)N + 4.0e7;
    double work = 0.0;
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            if(vstep[(size_t)r * C + c] != 0) continue;
            for(int d = 0; d < 16; d++)
            {
                int rp = r, cp = c;
                for(int k = 1; k <= L; k++)
                {
                    int r2 = r + (int)std::lround(k * dsy[d]), c2 = c + (int)std::lround(k * dsx[d]);
                    if(r2 == rp && c2 == cp) continue;
                    if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) break;
                    size_t j = (size_t)r2 * C + c2;
                    if(!M[j]) break;
                    //(a diagonal step only where one of the two cells beside it is water: no leaks through corners)
                    if(r2 != rp && c2 != cp && !M[(size_t)rp * C + c2] && !M[(size_t)r2 * C + cp]) break;
                    work += 1.0;
                    if((unsigned)k < vstep[j]) { vstep[j] = (unsigned short)k; vdir[j] = (signed char)d; vorig[j] = r * C + c; }
                    rp = r2; cp = c2;
                }
            }
            if(work > budget)
            {
                msg = "the visibility search exceeded its work budget, no splits";
                return;
            }
        }
    }
#ifdef FFRS_DEBUG
    FFRS_DEBUG(vstep,acc,thrA);
#endif
    //the main river cell a visible cell is seen from, and the straight line from it (4-connected)
    auto origin = [&](size_t v) -> size_t
    {
        return vorig[v] >= 0? (size_t)vorig[v] : v;
    };
    auto line = [&](size_t v, std::vector<int> & p)  //(cells after the origin up to v)
    {
        p.clear();
        int d = vdir[v];
        if(d < 0 || vorig[v] < 0) return;
        size_t s = (size_t)vorig[v];
        const int r0 = (int)(s / C), c0 = (int)(s % C);
        int rp = r0, cp = c0;
        for(int k = 1; k <= (int)vstep[v]; k++)
        {
            int r2 = r0 + (int)std::lround(k * dsy[d]), c2 = c0 + (int)std::lround(k * dsx[d]);
            if(r2 == rp && c2 == cp) continue;
            if(r2 != rp && c2 != cp)
            {
                size_t a = (size_t)rp * C + c2, b = (size_t)r2 * C + cp;
                p.push_back((int)(M[a]? a : b));
            }
            p.push_back(r2 * C + c2);
            rp = r2; cp = c2;
        }
    };
    //2. the hidden water in connected pieces (4-connected), each a candidate branch
    std::vector<char> seen(N,0), inB(N,0), used(N,0);
    std::vector<int> cells, contact, lp, walk;
    size_t n_isolated = 0, n_carries = 0, n_small = 0, n_returns = 0, n_narrow = 0, n_minor = 0, n_path = 0, n_main = 0, n_overlap = 0, n_cand = 0;
    auto dist = [&](size_t a, size_t b) -> float
    {
        float dr = (float)((int)(a / C) - (int)(b / C)), dc = (float)((int)(a % C) - (int)(b % C));
        return std::sqrt(dr * dr + dc * dc) * dx;
    };
    for(size_t i0 = 0; i0 < N && out.size() < 1000; i0++)
    {
        if(!M[i0] || vstep[i0] != INF || seen[i0]) continue;
        //(the piece)
        cells.clear();
        cells.push_back((int)i0);
        seen[i0] = 1;
        for(size_t h = 0; h < cells.size(); h++)
        {
            int r = cells[h] / C, c = cells[h] % C;
            for(int k = 0; k < 4; k++)
            {
                int r2 = r + DR4[k], c2 = c + DC4[k];
                if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) continue;
                size_t j = (size_t)r2 * C + c2;
                if(M[j] && vstep[j] == INF && !seen[j]) { seen[j] = 1; cells.push_back((int)j); }
            }
        }
        for(int q : cells) inB[(size_t)q] = 1;
        auto done = [&]() { for(int q : cells) inB[(size_t)q] = 0; };
        //(its contacts with the visible water: (branch cell, visible cell))
        contact.clear();
        float maxacc = 0.0f;
        int rmin = R, rmax = -1, cmin = C, cmax = -1;
        for(int q : cells)
        {
            maxacc = std::max(maxacc,acc[(size_t)q]);
            int r = q / C, c = q % C;
            rmin = std::min(rmin,r); rmax = std::max(rmax,r); cmin = std::min(cmin,c); cmax = std::max(cmax,c);
            for(int k = 0; k < 4; k++)
            {
                int r2 = r + DR4[k], c2 = c + DC4[k];
                if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) continue;
                size_t j = (size_t)r2 * C + c2;
                if(vstep[j] != INF && net.valid(r2,c2) && net.valid(r,c)) { contact.push_back(q); contact.push_back((int)j); }
            }
        }
        if(contact.empty()) { n_isolated++; done(); continue; }
        n_cand++;
        if(std::sqrt((float)(rmax - rmin) * (rmax - rmin) + (float)(cmax - cmin) * (cmax - cmin)) * dx < Dmin) { n_small++; done(); continue; }
        //(the start: the contact with the smallest main river drainage area, the shortest line)
        size_t ce = 0;
        for(size_t q = 2; q < contact.size(); q += 2)
        {
            size_t sq = origin((size_t)contact[q + 1]), sb = origin((size_t)contact[ce + 1]);
            if(acc[sq] < acc[sb] || (acc[sq] == acc[sb] && vstep[(size_t)contact[q + 1]] < vstep[(size_t)contact[ce + 1]])) ce = q;
        }
        const size_t e = (size_t)contact[ce], v = (size_t)contact[ce + 1];
        const size_t s = origin(v);
        const float As = acc[s];
        if(!isP(s)) { n_path++; done(); continue; }
        if(maxacc >= 0.1f * As) { n_carries++; done(); continue; }
        //(the contacts in clusters, 8-connected: an anabranch touches the main river at two separate places)
        //(the contacts in clusters, 8-connected: an anabranch touches the main river at two separate places)
        std::unordered_map<int,int> cl;
        cl.reserve(contact.size());
        for(size_t q = 0; q < contact.size(); q += 2) cl[contact[q]] = -1;
        int nclus = 0;
        for(auto & kv : cl)
        {
            if(kv.second >= 0) continue;
            kv.second = nclus;
            std::vector<int> st = {kv.first};
            while(!st.empty())
            {
                int x = st.back(); st.pop_back();
                int rx = x / C, cx = x % C;
                for(int a = -1; a <= 1; a++)
                {
                    for(int b = -1; b <= 1; b++)
                    {
                        int ry = rx + a, cy = cx + b;
                        if((a == 0 && b == 0) || ry < 0 || cy < 0 || ry >= R || cy >= C) continue;
                        auto it = cl.find(ry * C + cy);
                        if(it != cl.end() && it->second < 0) { it->second = nclus; st.push_back(it->first); }
                    }
                }
            }
            nclus++;
        }
        auto clus = [&](size_t q) { return cl[contact[q]]; };
        FFRiverSplit sp;
        sp.rs = (int)(s / C); sp.cs = (int)(s % C);
        sp.area_km2 = (float)((double)As * dx * dx/1.0e6);
        std::vector<int> route;        //(through the branch, from e)
        size_t xcell = e;              //(where the water returns or leaves)
        //anabranch: a separate contact downstream (a larger main river drainage area), far enough
        size_t ce2 = (size_t)-1;
        for(size_t q = 0; q < contact.size(); q += 2)
        {
            if(clus(q) == clus(ce)) continue;
            size_t s2 = origin((size_t)contact[q + 1]);
            if(!(acc[s2] > As) || dist((size_t)contact[q],e) < Dmin) continue;
            if(ce2 == (size_t)-1 || acc[s2] > acc[origin((size_t)contact[ce2 + 1])]) ce2 = q;
        }
        if(ce2 != (size_t)-1)
        {
            //(the shortest path through the branch from e to the other contact)
            const size_t e2 = (size_t)contact[ce2];
            std::vector<int> & bq = walk;
            bq.clear();
            bq.push_back((int)e);
            std::unordered_map<int,int> par;
            par.reserve(cells.size() * 2);
            par[(int)e] = -1;
            bool found = false;
            for(size_t h = 0; h < bq.size() && !found; h++)
            {
                int q = bq[h], r = q / C, c = q % C;
                for(int k = 0; k < 4; k++)
                {
                    int r2 = r + DR4[k], c2 = c + DC4[k];
                    if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) continue;
                    int j = r2 * C + c2;
                    if(!inB[(size_t)j] || !net.valid(r2,c2) || par.count(j)) continue;
                    par[j] = q;
                    if((size_t)j == e2) { found = true; break; }
                    bq.push_back(j);
                }
            }
            if(!found) { n_path++; done(); continue; }
            for(int q = (int)e2; q != -1; q = par[q]) route.push_back(q);
            std::reverse(route.begin(),route.end());
            route.push_back(contact[ce2 + 1]);   //(back into the visible water: the end, it keeps its routing)
            xcell = (size_t)contact[ce2 + 1];
            sp.type = 1;
        }else
        {
            //distributary: the routing of the branch leads away from the start
            size_t cur = e;
            std::unordered_set<int> vis;
            bool ok = false;
            for(size_t stp = 0; stp <= cells.size() + 1; stp++)
            {
                int r = (int)(cur / C), c = (int)(cur % C);
                float f[4];
                float sm = net.out(r,c,f);
                int kb = -1;
                for(int k = 0; k < 4; k++) if(f[k] > 0.0f && (kb < 0 || f[k] > f[kb])) kb = k;
                if(kb < 0 || !(sm > 0.0f))
                {
                    //(no outflow: the edge of the domain or the sea counts as leaving, an inner pit not)
                    bool edge = false;
                    for(int k = 0; k < 4; k++) if(!net.valid(r + DR4[k],c + DC4[k])) edge = true;
                    ok = edge;
                    xcell = cur;
                    break;
                }
                size_t nx = (size_t)(r + DR4[kb]) * C + (c + DC4[kb]);
                if(!inB[nx]) { xcell = nx; ok = true; break; }
                if(!vis.insert((int)nx).second) break;
                cur = nx;
            }
            if(!ok || dist(e,xcell) < Dmin) { n_returns++; done(); continue; }
            route.push_back((int)e);      //(the end: e keeps its routing)
            sp.type = 2;
        }
        //(the main river stays in the water over that stretch: else the hidden water is its mapped channel; and its
        //width: the median along it, not at the junction itself)
        std::vector<float> wmain;
        const int cap = (int)std::min(1000.0f,std::ceil(3000.0f/dx));
        {
            size_t cur = s;
            int nin = 0, ntot = 0;
            int len = (int)std::min(20000.0f,std::max(20.0f,2.0f * dist(e,xcell)/dx));
            for(int stp = 0; stp < len; stp++)
            {
                int r = (int)(cur / C), c = (int)(cur % C);
                float f[4];
                net.out(r,c,f);
                int kb = -1;
                for(int k = 0; k < 4; k++) if(f[k] > 0.0f && (kb < 0 || f[k] > f[kb])) kb = k;
                if(kb < 0) break;
                cur = (size_t)(r + DR4[kb]) * C + (c + DC4[kb]);
                ntot++;
                nin += M[cur]? 1 : 0;
                if(M[cur] && (stp % std::max(1,len/12)) == 0) wmain.push_back(MaskWidth(M,R,C,(int)(cur / C),(int)(cur % C),dx,cap));
            }
            if(ntot < 10 || nin < 0.8 * ntot) { n_main++; done(); continue; }
        }
        //(widths and the fraction)
        if(wmain.empty()) wmain.push_back(MaskWidth(M,R,C,(int)(s / C),(int)(s % C),dx,cap));
        std::nth_element(wmain.begin(),wmain.begin() + wmain.size()/2,wmain.end());
        sp.w_main = wmain[wmain.size()/2];
        std::vector<float> wb;
        size_t nb = route.size() > 1? route.size() - 1 : 1;
        for(size_t q = 0; q < nb; q += std::max<size_t>(1,nb/10))
        {
            size_t j = (size_t)route[q];
            if(inB[j]) wb.push_back(MaskWidth(M,R,C,(int)(j / C),(int)(j % C),dx,cap));
        }
        if(wb.empty()) wb.push_back(MaskWidth(M,R,C,(int)(e / C),(int)(e % C),dx,cap));
        std::nth_element(wb.begin(),wb.begin() + wb.size()/2,wb.end());
        sp.w_branch = wb[wb.size()/2];
        if(sp.w_branch < 1.5f * dx) { n_narrow++; done(); continue; }
        float wb2 = sp.w_branch * sp.w_branch, wm2 = sp.w_main * sp.w_main;
        sp.frac = std::min(0.5f,wb2/std::max(1e-6f,wb2 + wm2));
        if(sp.frac < 0.05f) { n_minor++; done(); continue; }
        //(the full path: the straight line from the main river cell through the visible water, then the route)
        line(v,lp);
        float pacc = 0.0f;
        for(int q : lp) pacc += acc[(size_t)q];
        if(pacc > 0.25f * As) { n_path++; done(); continue; }
        sp.path = lp;
        sp.path.insert(sp.path.end(),route.begin(),route.end());
        bool clash = false;
        for(int q : sp.path) if(used[(size_t)q] || (size_t)q == s) clash = true;
        if(clash || sp.path.empty()) { n_overlap++; done(); continue; }
        for(size_t q = 0; q + 1 < sp.path.size(); q++) used[(size_t)sp.path[q]] = 1;
        sp.rx = (int)(xcell / C); sp.cx = (int)(xcell % C);
        out.push_back(sp);
        done();
    }
    size_t n_ana = 0;
    for(const FFRiverSplit & q : out) n_ana += q.type == 1;
    msg = std::to_string(n_cand) + " hidden branches of the permanent water along main rivers (>= " +
          std::to_string((int)g_ff_riversplit_minarea_km2) + " km2): " + std::to_string(out.size()) + " splits (" +
          std::to_string(n_ana) + " side channels, " + std::to_string(out.size() - n_ana) + " distributaries); left out: " +
          std::to_string(n_carries) + " already carry flow, " + std::to_string(n_small) + " shorter than " +
          std::to_string((int)Dmin) + " m, " + std::to_string(n_returns) + " drain back near the start (tributaries, dead arms), " +
          std::to_string(n_main) + " are the mapped channel of the main river itself, " + std::to_string(n_narrow) +
          " narrower than 1.5 cells, " + std::to_string(n_minor) + " below 5% of the flow, " + std::to_string(n_path + n_overlap) +
          " without a clean path";
}

//apply the splits to a routing; a split that creates a loop in the flow network is undone. Returns the number applied.
inline int FFRiverSplitApply(ffrs::Net & net, std::vector<FFRiverSplit> & splits, int & n_loop, int & n_invalid)
{
    using namespace ffrs;
    const int C = net.C;
    n_loop = 0; n_invalid = 0;
    for(FFRiverSplit & sp : splits) sp.applied = false;
    std::vector<char> in0, in1;
    Topo(net,in0,nullptr);
    struct Saved { int i; float x1, x2, y1, y2; };
    std::vector<Saved> saved;
    auto save = [&](int i) { int r = i / C, c = i % C; saved.push_back({i,net.X1->data[r][c],net.X2->data[r][c],net.Y1->data[r][c],net.Y2->data[r][c]}); };
    auto restore = [&]()
    {
        for(size_t q = saved.size(); q-- > 0;)
        {
            int r = saved[q].i / C, c = saved[q].i % C;
            net.X1->data[r][c] = saved[q].x1; net.X2->data[r][c] = saved[q].x2;
            net.Y1->data[r][c] = saved[q].y1; net.Y2->data[r][c] = saved[q].y2;
        }
        saved.clear();
    };
    std::vector<char> want(splits.size(),1);
    for(size_t q = 0; q < splits.size(); q++)
    {
        const FFRiverSplit & sp = splits[q];
        bool ok = net.valid(sp.rs,sp.cs) && !sp.path.empty();
        int prev = sp.rs * C + sp.cs;
        for(int j : sp.path)
        {
            if(!ok) break;
            ok = net.valid(j / C,j % C) && Dir4(C,prev,j) >= 0 && in0[(size_t)j];
            prev = j;
        }
        if(!ok || !in0[(size_t)(sp.rs * C + sp.cs)]) { want[q] = 0; n_invalid++; }
    }
    for(int it = 0; it < 4; it++)
    {
        restore();
        for(size_t q = 0; q < splits.size(); q++)
        {
            FFRiverSplit & sp = splits[q];
            sp.applied = false;
            if(!want[q] || it == 3) continue;
            int s = sp.rs * C + sp.cs;
            save(s);
            for(size_t k = 0; k + 1 < sp.path.size(); k++) save(sp.path[k]);
            for(size_t k = 0; k + 1 < sp.path.size(); k++) SendTo(net,sp.path[k],sp.path[k + 1],0.0f);
            SendTo(net,s,sp.path[0],1.0f - sp.frac);
            sp.applied = true;
        }
        if(it == 3) break;
        Topo(net,in1,nullptr);
        std::vector<char> cyc;
        CycleCells(net,in1,cyc);
        bool bad_any = false;
        for(size_t q = 0; q < splits.size(); q++)
        {
            if(!splits[q].applied) continue;
            const FFRiverSplit & sp = splits[q];
            auto bad = [&](int i) { return cyc[(size_t)i] != 0; };
            bool b = bad(sp.rs * C + sp.cs);
            for(int j : sp.path) b = b || bad(j);
            if(b) { want[q] = 0; n_loop++; bad_any = true; }
        }
        //(also loops elsewhere, not through a split path: undo all)
        if(!bad_any)
        {
            bool other = false;
            const size_t N = in0.size();
            for(size_t i = 0; i < N && !other; i++) other = in0[i] && !in1[i];
            if(!other) break;
            for(size_t q = 0; q < splits.size(); q++) if(want[q]) { want[q] = 0; n_loop++; }
        }
    }
    int n = 0;
    for(const FFRiverSplit & sp : splits) n += sp.applied;
    return n;
}

//drop-in replacement of the former split search: finds the splits once per grid (the first routing given, normally the
//one of the input preparation) and applies them to this routing. DEMORG, DEM_MON and iters are not used any more.
inline void DoRiverSplitSearchAndPatch(GeoMapf*DEM,
                                       GeoMapf*DEMORG,
                                       GeoMapf*DEM_MON,
                                       GeoMapf*GradX1,
                                       GeoMapf*GradX2,
                                       GeoMapf*GradY1,
                                       GeoMapf*GradY2,
                                       //drainage area sources
                                       int n_sources,
                                       float * val_sources,
                                       float * row_sources,
                                       float * col_sources,
                                       float in_dx,
                                       int iters)
{
    (void)DEMORG; (void)DEM_MON; (void)iters;
    if(g_ff_riversplit <= 0 || DEM == nullptr || GradX1 == nullptr || GradX2 == nullptr || GradY1 == nullptr || GradY2 == nullptr)
    {
        return;
    }
    const int R = DEM->nrRows(), C = DEM->nrCols();
    for(GeoMapf * m : {GradX1,GradX2,GradY1,GradY2})
    {
        if(m->nrRows() != R || m->nrCols() != C) return;
    }
    const float dx = std::fabs(in_dx);
    if(!(dx > 0.0f) || !std::isfinite(dx) || R < 3 || C < 3) return;
    try
    {
        ffrs::Net net{DEM,GradX1,GradX2,GradY1,GradY2,R,C};
        if(!(g_ff_riversplit_have && g_ff_riversplit_rows == R && g_ff_riversplit_cols == C))
        {
            FFRiverSplitReset();
            g_ff_riversplit_have = true;
            g_ff_riversplit_rows = R;
            g_ff_riversplit_cols = C;
            GeoMapf * MK = g_ff_riversplit_mask;
            if(MK == nullptr || MK->nrRows() != R || MK->nrCols() != C)
            {
                FF::coutI << "River splits: no permanent water on this grid (bathymetry estimate off or not available), no splits" << std::endl;
                return;
            }
            const size_t N = (size_t)R * C;
            std::vector<char> M(N,0);
            size_t nm = 0;
            for(int r = 0; r < R; r++)
            {
                for(int c = 0; c < C; c++)
                {
                    float a = MK->data[r][c];
                    bool w = !pcr::isMV(a) && std::isfinite(a) && a > 0.01f && net.valid(r,c);   //(above 1 cm: the interpolated depth is not exactly 0 outside the water)
                    M[(size_t)r * C + c] = w;
                    nm += w;
                }
            }
            if(nm == 0)
            {
                FF::coutI << "River splits: no permanent water in the area, no splits" << std::endl;
                return;
            }
            std::vector<float> acc(N,0.0f);
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(net.valid(r,c)) acc[(size_t)r * C + c] = 1.0f;
            for(int i = 0; i < n_sources && val_sources != nullptr && row_sources != nullptr && col_sources != nullptr; i++)
            {
                int r = (int)row_sources[i], c = (int)col_sources[i];
                float val = std::max(0.0f,val_sources[i])/(float)((double)dx * dx/1.0e6);
                if(r >= 0 && c >= 0 && r < R && c < C && net.valid(r,c) && std::isfinite(val)) acc[(size_t)r * C + c] += val;
            }
            std::vector<char> inorder;
            ffrs::Topo(net,inorder,&acc);
            std::string msg;
            FFRiverSplitDetect(net,M,acc,dx,g_ff_riversplits,msg);
            FF::coutI << "River splits: " << msg << std::endl;
        }
        if(g_ff_riversplits.empty())
        {
            return;
        }
        int n_loop = 0, n_invalid = 0;
        int n = FFRiverSplitApply(net,g_ff_riversplits,n_loop,n_invalid);
        FF::coutI << "River splits: " << n << " of " << g_ff_riversplits.size() << " applied to the routing"
                  << ((n_loop + n_invalid) > 0? (" (" + std::to_string(n_loop) + " would create a loop, " + std::to_string(n_invalid) + " not valid on this routing)") : std::string(""))
                  << std::endl;
    }catch(...)
    {
        FF::coutI << "River splits: failed, routing unchanged" << std::endl;
    }
}



inline void EMSCRIPTEN_KEEPALIVE do_algo_channelshape(
     float * dem,
    int w, int h, float in_dx, float delta,
    int iters,
    int do_chancor, float min_drainchancor,
    float * pl_length, float * pl_pointsx, float * pl_pointsy, int n_sources, 
    //drainage area sources
    float * val_sources, float * row_sources, float * col_sources)
{
    if(!do_chancor)
    {
        return;
    }

    std::vector<std::vector<pl_vec2>> shape;

	GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);
	GeoMapf * GradX1 = DEM->GetCopy();
	GeoMapf * GradX2 = DEM->GetCopy();
	GeoMapf * GradY1 = DEM->GetCopy();
	GeoMapf * GradY2 = DEM->GetCopy();
	
	
	
	//get new normalized flux network
        //#pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    float gx1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                    float gx2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                    float gy1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                    float gy2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                    float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));

                    GradX1->data[r][c] = gx1/gtot;
                    GradX2->data[r][c] = gx2/gtot;
                    GradY1->data[r][c] = gy1/gtot;
                    GradY2->data[r][c] = gy2/gtot;

                } else
                {
                    pcr::setMV(GradX1->data[r][c]);
                    pcr::setMV(GradX2->data[r][c]);
                    pcr::setMV(GradY1->data[r][c]);
                    pcr::setMV(GradY2->data[r][c]);
                }
            }
        }

    
        //MaskedRaster<float> raster_data4();
        GeoMapf *Rain = DEM->GetCopy1();
 
        if(n_sources > 0)
        {
            for(int i = 0; i < n_sources; i++)
            {
                FF::cout << "in da:  "  << i << "  "  << val_sources[i] << "  " << row_sources[i] << "  " << col_sources[i]<<std::endl;
                int r = (int)(row_sources[i]);
                int c = (int)(col_sources[i]);
                float val = std::max(0.0f,val_sources[i]) /((in_dx * in_dx)/1000000.0); //convert km2 to pixels

                if(r >-1 && c> -1 && r < DEM->Rows() && c < DEM->Cols())
                {
                    FF::cout << "add " << val << std::endl;
                    Rain->data[r][c] += val;
                }
            }
        }

        //now, we might have to do some editing based on the selection of channel correction
        if(do_chancor >=1 )
        {
GeoMapf * GradX12 = GradX1->GetCopy();
	GeoMapf * GradX22 = GradX2->GetCopy();
	GeoMapf * GradY12 = GradY1->GetCopy();
	GeoMapf * GradY22 = GradY2->GetCopy();

             for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {
                        float gx1 = std::fabs(GradX12->data[r][c]);
                        float gx2 = std::fabs(GradX22->data[r][c]);
                        float gy1 = std::fabs(GradY12->data[r][c]);
                        float gy2 = std::fabs(GradY22->data[r][c]);

                        GradX12->data[r][c] = 0.0;
                        GradX22->data[r][c] = 0.0;
                        GradY12->data[r][c] = 0.0;
                        GradY22->data[r][c] = 0.0;

                        int retldd = 0;  
                        if(gx1 > gx2)
                        {
                            if(gy1 > gy2)
                            {
                                if(gx1 > gy1)
                                {
                                    retldd = 4;
                                    GradX12->data[r][c] = -1.0;
                                    GradX22->data[r][c] = 0.0;
                                    GradY12->data[r][c] = 0.0;
                                    GradY22->data[r][c] = 0.0;
                                }else{

                                    retldd = 8;
                                    GradX12->data[r][c] = 0.0;
                                    GradX22->data[r][c] = 0.0;
                                    GradY12->data[r][c] = -1.0;
                                    GradY22->data[r][c] = 0.0;
                                }
                            }else{
                                if(gx1 > gy2)
                                {
                                    retldd = 4;
                                    GradX12->data[r][c] = -1.0;
                                    GradX22->data[r][c] = 0.0;
                                    GradY12->data[r][c] = 0.0;
                                    GradY22->data[r][c] = 0.0;
                                }else{
                                    retldd = 2;
                                    GradX12->data[r][c] = 0.0;
                                    GradX22->data[r][c] = 0.0;
                                    GradY12->data[r][c] = 0.0;
                                    GradY22->data[r][c] = 1.0;
                                }

                            }

                        }else{

                            if(gy1 > gy2)
                            {
                                if(gx2 > gy1)
                                {
                                    retldd = 6;
                                    GradX12->data[r][c] = 0.0;
                                    GradX22->data[r][c] = 1.0;
                                    GradY12->data[r][c] = 0.0;
                                    GradY22->data[r][c] = 0.0;
                                }else{
                                    retldd = 8;
                                    GradX12->data[r][c] = 0.0;
                                    GradX22->data[r][c] = 0.0;
                                    GradY12->data[r][c] = -1.0;
                                    GradY22->data[r][c] = 0.0;

                                }
                            }else{
                                if(gx2 > gy2)
                                {
                                    retldd = 6;
                                    GradX12->data[r][c] = 0.0;
                                    GradX22->data[r][c] = 1.0;
                                    GradY12->data[r][c] = 0.0;
                                    GradY22->data[r][c] = 0.0;
                                }else{
                                    retldd = 2;
                                    GradX12->data[r][c] = 0.0;
                                    GradX22->data[r][c] = 0.0;
                                    GradY12->data[r][c] = 0.0;
                                    GradY22->data[r][c] = 1.0;
                                }

                            }
                        }
                }
            }
             }



            //do flow accumulation
            GeoMapf * qdrain;
            qdrain = SpreadFlowMD2(Rain,GradX12,GradX22,GradY12,GradY22,iters);
            double cellareakm = (in_dx * in_dx)/1000000.0;    
            for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    if(qdrain->data[r][c] * cellareakm > min_drainchancor)
                    {
                        //see which one of the directions has the greatest outflow, and use that exclusively

                        float gx1 = std::fabs(GradX1->data[r][c]);
                        float gx2 = std::fabs(GradX2->data[r][c]);
                        float gy1 = std::fabs(GradY1->data[r][c]);
                        float gy2 = std::fabs(GradY2->data[r][c]);

                        GradX1->data[r][c] = 0.0;
                        GradX2->data[r][c] = 0.0;
                        GradY1->data[r][c] = 0.0;
                        GradY2->data[r][c] = 0.0;

                        int retldd = 0;  
                        if(gx1 > gx2)
                        {
                            if(gy1 > gy2)
                            {
                                if(gx1 > gy1)
                                {
                                    retldd = 4;
                                    GradX1->data[r][c] = -1.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{

                                    retldd = 8;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = -1.0;
                                    GradY2->data[r][c] = 0.0;
                                }
                            }else{
                                if(gx1 > gy2)
                                {
                                    retldd = 4;
                                    GradX1->data[r][c] = -1.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{
                                    retldd = 2;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 1.0;
                                }

                            }

                        }else{

                            if(gy1 > gy2)
                            {
                                if(gx2 > gy1)
                                {
                                    retldd = 6;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 1.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{
                                    retldd = 8;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = -1.0;
                                    GradY2->data[r][c] = 0.0;

                                }
                            }else{
                                if(gx2 > gy2)
                                {
                                    retldd = 6;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 1.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{
                                    retldd = 2;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 1.0;
                                }

                            }
                        }
                        

                    }
                }
            }
            }

            GeoMapf *Mask = DEM->GetCopy0();
            for (int r = 0; r < DEM->Rows(); r++) {
                        for (int c = 0; c < DEM->Cols(); c++) {
                            if (!pcr::isMV(DEM->data[r][c])) {

                            //see if there is an incoming channel cell, if so, dont start the chain here

                            if(r > 0)
                            {
                                if(qdrain->data[r-1][c] * cellareakm > min_drainchancor && std::fabs(GradX2->data[r-1][c]) > 0.0)
                                {
                                    continue;
                                }
                            }
                            if(c > 0)
                            {
                                if(qdrain->data[r][c-1] * cellareakm > min_drainchancor && std::fabs(GradY2->data[r][c-1]) > 0.0)
                                {
                                    continue;
                                }
                            }
                            if(r < DEM->Rows()-1)
                            {
                                if(qdrain->data[r+1][c] * cellareakm > min_drainchancor && std::fabs(GradX1->data[r+1][c]) > 0.0)
                                {
                                    continue;
                                }
                            }
                            if(c < DEM->Cols()-1)
                            {
                                if(qdrain->data[r][c+1] * cellareakm > min_drainchancor && std::fabs(GradY1->data[r][c+1]) > 0.0)
                                {
                                    continue;
                                }
                            }

                            if(qdrain->data[r][c] * cellareakm > min_drainchancor && Mask->data[r][c] < 0.5)
                            {
                                
                                int r2= r;
                                int c2= c;
                                std::vector<pl_vec2> pl;
                                {
                                    pl_vec2 v;
                                    v.x = DEM->west() + c2 * DEM->cellSizeX();
                                    v.y = DEM->north() + r2 * DEM->cellSizeY();
                                    v.direction = 0;
                                    pl.push_back(v);
                                }

                                Mask->data[r][c] = 1.0;

                                int cell_seq_length =0;
                                int  cell_seq_length_same = 0;
                                bool nextcell = true;
                                
                                    int direction = 0;
                                    int direction_p = 0;
                                    int direction_pp = 0;

                                while(nextcell)
                                {
                                    cell_seq_length += 1;
                                    
                                    nextcell =false;
                                    //follow direction
                                    if(std::fabs(GradX1->data[r2][c2]) > 1e-6)
                                    {
                                        c2 = c2 -1;
                                        
                                        direction_p = direction;
                                        direction = 4;
                                    }else if(std::fabs(GradX2->data[r2][c2]) > 1e-6)
                                    {
                                        c2 = c2 +1;
                                        
                                        direction_p = direction;
                                        direction = 6;
                                    }else if(std::fabs(GradY1->data[r2][c2]) > 1e-6)
                                    {
                                        r2 = r2 -1;
                                        
                                        direction_p = direction;
                                        direction = 2;
                                    }else if(std::fabs(GradY2->data[r2][c2]) > 1e-6)
                                    {
                                        r2 = r2 +1;
                                        
                                        direction_p = direction;
                                        direction = 8;
                                    }
                                    if((r2 >= 0) && (c2 >= 0) && (r2 < DEM->Rows()) && (c2 < DEM->Cols()))
                                    {
                                        if(qdrain->data[r2][c2] * cellareakm > min_drainchancor && Mask->data[r2][c2] < 0.5 )
                                        {
                                            pl_vec2 v;
                                            v.x = DEM->west() + c2 * DEM->cellSizeX();
                                            v.y = DEM->north() + r2 * DEM->cellSizeY();
                                            v.direction = direction;

                                            int direction_diag = direction*10 + direction_p;

                                            bool is_diag = false;

                                            if(cell_seq_length >2)
                                            {
                                                if(direction == 4 && (direction_p == 8 || direction_p == 2))
                                                {
                                                    is_diag = true;
                                                }
                                                if(direction == 6 && (direction_p == 8 || direction_p == 2))
                                                {
                                                    is_diag = true;
                                                }
                                                if(direction == 8 && (direction_p == 4 || direction_p == 6))
                                                {
                                                    is_diag = true;
                                                }
                                                if(direction == 2 && (direction_p == 4 || direction_p == 6))
                                                {
                                                    is_diag = true;
                                                }
                                            }
                                            if(is_diag &&  cell_seq_length_same <= 1)
                                            {
                                                    pl.at(pl.size()-1).x = v.x;
                                                    pl.at(pl.size()-1).y = v.y;
                                                    pl.at(pl.size()-1).direction = direction_diag;
                                                    direction = direction_diag;

                                                    if(cell_seq_length > 3)
                                                    {
                                                        
                                                        if(pl.at(pl.size()-2).direction == direction_diag)
                                                        {
                                                            pl.erase(pl.begin() +pl.size()-2);
                                                        }
                                                    }

                                            }else
                                            {
                                                if(pl.at(pl.size()-1).direction == v.direction && cell_seq_length > 1)
                                                {
                                                     cell_seq_length_same += 1;
                                                    pl.at(pl.size()-1).x = v.x;
                                                    pl.at(pl.size()-1).y = v.y;
                                                    
                                                }else
                                                {
                                                     cell_seq_length_same = 0;
                                                    pl.push_back(v);
                                                }
                                            }
                                            
                                            nextcell = true;
                                            Mask->data[r2][c2] = 1.0;
                                        }else if(qdrain->data[r2][c2] * cellareakm > min_drainchancor && pl.size() > 0)
                                        {
                                            pl_vec2 v;
                                            v.x = DEM->west() + c2 * DEM->cellSizeX();
                                            v.y = DEM->north() + r2 * DEM->cellSizeY();
                                            v.direction = direction;

                                            //if(pl.at(pl.size()-1).direction == v.direction)
                                            {
                                                //pl.at(pl.size()-1).x = v.x;
                                                //pl.at(pl.size()-1).y = v.y;
                                                
                                            }//else
                                            {
                                                 cell_seq_length_same = 0;
                                                pl.push_back(v);
                                            }
                                            


                                        }
                                    }
                                }
                                if(pl.size() > 1)
                                {
                                    shape.push_back(pl);
                                }
                                
                            }
                        }
                }
            }

	delete GradX12;
	delete GradX22;
	delete GradY12;
	delete GradY22;
            delete Mask;
            delete qdrain;
            
        }

    int count_1 = 0;
    int count_max = DEM->Cols() * DEM->Rows();
    int count_2 = 0;

    for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
					int index = r* DEM->Cols() + c;
                pl_length[index] = 0.0;
                pl_pointsx[index] = 0.0;
                pl_pointsy[index] = 0.0;
            }
    }

    //output resulting shape
    for(int i = 0; i < shape.size(); i++)
    {
        //if there is insufficient place, we cant add a meaningfull channel segment anyway
        if(count_1 > count_max - 3)
        {
            break;
        }
        if(count_2 > count_max - 3)
        {
            break;
        }

        pl_length[count_1] = ((float)(shape.at(i).size()));

        count_1 ++;



        for(int j = 0; j < shape.at(i).size(); j++)
        {
            if(count_2 > count_max - 3)
            {
                break;
            }

            pl_pointsx[count_2] = shape.at(i).at(j).x;
            pl_pointsy[count_2] = shape.at(i).at(j).y;

            count_2 ++;
        }
    }
            
	delete Rain;
	delete GradX1;
	delete GradX2;
	delete GradY1;
	delete GradY2;
	delete DEM2;


}


inline void EMSCRIPTEN_KEEPALIVE do_algo_channelda(
    float * da,  float * dem,
    int w, int h, float in_dx, float delta,
    int iters,
    int do_chancor, float min_drainchancor,
    //drainage area sources
    int n_sources,float * val_sources, float * row_sources, float * col_sources)
{
    GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);
    GeoMapf * GradX1 = DEM->GetCopy();
    GeoMapf * GradX2 = DEM->GetCopy();
    GeoMapf * GradY1 = DEM->GetCopy();
    GeoMapf * GradY2 = DEM->GetCopy();



    //writeRaster(*DEM2,"drainindemmon.tif");

    //get new normalized flux network
        //#pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    float gx1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                    float gx2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                    float gy1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                    float gy2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                    float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));

                    GradX1->data[r][c] = gx1/gtot;
                    GradX2->data[r][c] = gx2/gtot;
                    GradY1->data[r][c] = gy1/gtot;
                    GradY2->data[r][c] = gy2/gtot;

                } else
                {
                    pcr::setMV(GradX1->data[r][c]);
                    pcr::setMV(GradX2->data[r][c]);
                    pcr::setMV(GradY1->data[r][c]);
                    pcr::setMV(GradY2->data[r][c]);
                }
            }
        }



        //MaskedRaster<float> raster_data4();
        GeoMapf *Rain = DEM->GetCopy1();

        if(n_sources > 0)
        {
            for(int i = 0; i < n_sources; i++)
            {
                int r = (int)(row_sources[i]);
                int c = (int)(col_sources[i]);
                float val = std::max(0.0f,val_sources[i]) /((in_dx * in_dx)/1000000.0); //convert km2 to pixels

                if(r >-1 && c> -1 && r < DEM->Rows() && c < DEM->Cols())
                {
                    Rain->data[r][c] += val;
                }
            }
        }
        //now, we might have to do some editing based on the selection of channel correction
        if(do_chancor >=1 )
        {
            //do flow accumulation
            GeoMapf * qdrain;
            qdrain = SpreadFlowMD2(Rain,GradX1,GradX2,GradY1,GradY2,iters);
            double cellareakm = (in_dx * in_dx)/1000000.0;
            for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    if(qdrain->data[r][c] * cellareakm > min_drainchancor)
                    {
                        //see which one of the directions has the greatest outflow, and use that exclusively

                        float gx1 = std::fabs(GradX1->data[r][c]);
                        float gx2 = std::fabs(GradX2->data[r][c]);
                        float gy1 = std::fabs(GradY1->data[r][c]);
                        float gy2 = std::fabs(GradY2->data[r][c]);

                        GradX1->data[r][c] = 0.0;
                        GradX2->data[r][c] = 0.0;
                        GradY1->data[r][c] = 0.0;
                        GradY2->data[r][c] = 0.0;

                        int retldd = 0;
                        if(gx1 > 0.0)
                        {
                            if(gy1 > 0.0)
                            {
                                if(gy1 > gx1)
                                {
                                    retldd = 2;
                                }else{
                                    retldd = 4;
                                }
                            }else if(gy2 > 0.0)
                            {
                                if(gy2 > gx1)
                                {
                                    retldd = 8;
                                }else{
                                    retldd = 4;
                                }
                            }else{
                                retldd = 4;

                            }
                        }else if(gx2 > 0.0)
                        {
                            if(gy1 > 0.0)
                            {
                                if(gy1 > gx2)
                                {
                                    retldd = 2;
                                }else{
                                    retldd = 6;
                                }
                            }else if(gy2 > 0.0)
                            {
                                if(gy2 > gx2)
                                {
                                    retldd = 8;
                                }else{
                                    retldd = 6;
                                }
                            }else{
                                retldd = 6;

                            }
                        }else if(gy1 >0.0)
                        {
                            retldd = 2;
                        }else if(gy2 >0.0)
                        {
                            retldd = 8;
                        }

                        if(retldd == 8)
                        {
                            GradY2->data[r][c] = 1.0;
                        }else if(retldd == 6)
                        {
                            GradX2->data[r][c] = 1.0;
                        }else if(retldd == 2)
                        {
                            GradY1->data[r][c] = -1.0;

                        }else if(retldd == 4)
                        {
                            GradX1->data[r][c] = -1.0;
                        }


                    }
                }
            }
            }


            delete qdrain;

        }


        //do flow accumulation
        GeoMapf * q;

        q = SpreadFlowMD2(Rain,GradX1,GradX2,GradY1,GradY2,iters);


        for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                    int index = r* DEM->Cols() + c;
                if(!pcr::isMV(DEM->data[r][c]))
                {

                    double cellareakm = (in_dx * in_dx)/1000000.0;
                    da[index] = q->data[r][c] * cellareakm;
                }else{
                    da[index] = 0.0;

                }
            }
        }

    delete Rain;
    delete GradX1;
    delete GradX2;
    delete GradY1;
    delete GradY2;
    delete DEM2;
    delete q;


}


inline void EMSCRIPTEN_KEEPALIVE do_algo_channeldim(
    float * width, float * height, float * dem,
    int w, int h, float in_dx, float delta,
    int iters, float channel_a, float channel_b, float channel_c, float channel_d,
    int do_chancor, float min_drainchancor, float * qdata,
    //drainage area sources
    int n_sources,float * val_sources, float * row_sources, float * col_sources)
{
	GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,/*0.00001*/delta,iters);
	GeoMapf * GradX1 = DEM->GetCopy();
	GeoMapf * GradX2 = DEM->GetCopy();
	GeoMapf * GradY1 = DEM->GetCopy();
	GeoMapf * GradY2 = DEM->GetCopy();
	
	
	//get new normalized flux network
        //#pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    float gx1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                    float gx2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                    float gy1 =std::min(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                    float gy2 =std::max(0.0,-UF2D_Derivative_scaled_filldelta(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                    float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));

                    GradX1->data[r][c] = gx1/gtot;
                    GradX2->data[r][c] = gx2/gtot;
                    GradY1->data[r][c] = gy1/gtot;
                    GradY2->data[r][c] = gy2/gtot;

                } else
                {
                    pcr::setMV(GradX1->data[r][c]);
                    pcr::setMV(GradX2->data[r][c]);
                    pcr::setMV(GradY1->data[r][c]);
                    pcr::setMV(GradY2->data[r][c]);
                }
            }
        }



        //MaskedRaster<float> raster_data4();
        GeoMapf *Rain = DEM->GetCopy1();

        if(n_sources > 0)
        {
            for(int i = 0; i < n_sources; i++)
            {
                int r = (int)(row_sources[i]);
                int c = (int)(col_sources[i]);
                float val = std::max(0.0f,val_sources[i]) /((in_dx * in_dx)/1000000.0); //convert km2 to pixels

                if(r >-1 && c> -1 && r < DEM->Rows() && c < DEM->Cols())
                {
                    Rain->data[r][c] += val;
                }
            }
        }
        //now, we might have to do some editing based on the selection of channel correction
        if(do_chancor >=1 )
        {
            //do flow accumulation
            GeoMapf * qdrain;
            qdrain = SpreadFlowMD2(Rain,GradX1,GradX2,GradY1,GradY2,iters);
            double cellareakm = (in_dx * in_dx)/1000000.0;    
            for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {

                    if(qdrain->data[r][c] * cellareakm > min_drainchancor)
                    {
                        //see which one of the directions has the greatest outflow, and use that exclusively

                        float gx1 = std::fabs(GradX1->data[r][c]);
                        float gx2 = std::fabs(GradX2->data[r][c]);
                        float gy1 = std::fabs(GradY1->data[r][c]);
                        float gy2 = std::fabs(GradY2->data[r][c]);

                        GradX1->data[r][c] = 0.0;
                        GradX2->data[r][c] = 0.0;
                        GradY1->data[r][c] = 0.0;
                        GradY2->data[r][c] = 0.0;

                        int retldd = 0;  
                        if(gx1 > gx2)
                        {
                            if(gy1 > gy2)
                            {
                                if(gx1 > gy1)
                                {
                                    retldd = 4;
                                    GradX1->data[r][c] = -1.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{

                                    retldd = 8;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = -1.0;
                                    GradY2->data[r][c] = 0.0;
                                }
                            }else{
                                if(gx1 > gy2)
                                {
                                    retldd = 4;
                                    GradX1->data[r][c] = -1.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{
                                    retldd = 2;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 1.0;
                                }

                            }

                        }else{

                            if(gy1 > gy2)
                            {
                                if(gx2 > gy1)
                                {
                                    retldd = 6;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 1.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{
                                    retldd = 8;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = -1.0;
                                    GradY2->data[r][c] = 0.0;

                                }
                            }else{
                                if(gx2 > gy2)
                                {
                                    retldd = 6;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 1.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 0.0;
                                }else{
                                    retldd = 2;
                                    GradX1->data[r][c] = 0.0;
                                    GradX2->data[r][c] = 0.0;
                                    GradY1->data[r][c] = 0.0;
                                    GradY2->data[r][c] = 1.0;
                                }

                            }
                        }
                        

                    }
                }
            }
            }


            delete qdrain;
            
        }
		
		
        //do flow accumulation
        GeoMapf * q;
	
        q = SpreadFlowMD2(Rain,GradX1,GradX2,GradY1,GradY2,iters);
			
                
        if(qdata != 0)
        {
            for(int r = 0; r < DEM->Rows(); r++) {
                for(int c = 0; c < DEM->Cols(); c++)
                {
                    int index = r* DEM->Cols() + c;
                    qdata[index] = 0.0;

                }
            }

        }

		for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
					int index = r* DEM->Cols() + c;
                if(!pcr::isMV(DEM->data[r][c]))
                {
					
					width[index] = channel_a *std::pow((q->data[r][c]*in_dx*in_dx/1000000.0),channel_b);
					height[index] = channel_c *std::pow((q->data[r][c]*in_dx*in_dx/1000000.0),channel_d);
                    if(qdata != 0)
                    {
                        qdata[index] = q->data[r][c]*in_dx*in_dx/1000000.0;
                    }
				}else{
					width[index] = 0.0;
					height[index] = 0.0;
                    if(qdata != 0)
                    {   
                        qdata[index] = q->data[r][c]*in_dx*in_dx/1000000.0;
                    }
				}
			}
		}
	
	delete Rain;
	delete GradX1;
	delete GradX2;
	delete GradY1;
	delete GradY2;
	delete DEM2;
	
	
}
}


inline void EMSCRIPTEN_KEEPALIVE do_algo_channelshape_grads(
     float * dem,
    int w, int h, float in_dx, float delta,
    int iters,
    int do_chancor, float min_drainchancor,
    float * pl_length, float * pl_pointsx, float * pl_pointsy,
    float * pl_da,
    float * pl_q,
    float * pl_ss,
    float * pl_quv,
    float * pl_cl,
    float * pl_qb,
    int n_sources,
    //drainage area sources
    float * val_sources, float * row_sources, float * col_sources,
    float * d_gradx1,float * d_gradx2,float * d_grady1,float * d_grady2,float * d_gradq,
    float * d_gradqp,
    float * d_gradss,
    float * d_gradquv,
    float * d_gradqcl,
    float * d_gradqb,
    float csc = 1.0)
{

    std::vector<std::vector<pl_vec2>> shape;
    std::vector<float> shape_da;
    std::vector<float> shape_qp;
    std::vector<float> shape_ss;
    std::vector<float> shape_quv;
    std::vector<float> shape_qcl;
    std::vector<float> shape_cl;
    std::vector<float> shape_qb;
    double cellareakm = 1.0;//(in_dx * in_dx)/1000000.0;

    GeoMapf * DEM = new GeoMapf(dem,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * GradX1 = new GeoMapf(d_gradx1,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * GradX2 = new GeoMapf(d_gradx2,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * GradY1 = new GeoMapf(d_grady1,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * GradY2 = new GeoMapf(d_grady2,w,h,0.0,0.0, in_dx,- in_dx);
    GeoMapf * qdrain = new GeoMapf(d_gradq,w,h,0.0,0.0, in_dx,- in_dx);


    //writeRaster(*qdrain,"qdraintest.tif");
    GeoMapf * qp = 0;
    GeoMapf * qss = 0;
    GeoMapf * quv = 0;
    GeoMapf * qcl = 0;
    GeoMapf * qb = 0;
    if (d_gradqp != nullptr)
    {
        qp = new GeoMapf(d_gradqp,w,h,0.0,0.0, in_dx,- in_dx);
        qss = new GeoMapf(d_gradss,w,h,0.0,0.0, in_dx,- in_dx);
        quv = new GeoMapf(d_gradquv,w,h,0.0,0.0, in_dx,- in_dx);
        qcl = new GeoMapf(d_gradqcl,w,h,0.0,0.0, in_dx,- in_dx);
        qb = new GeoMapf(d_gradqb,w,h,0.0,0.0, in_dx,- in_dx);
    }
    //writeRaster(*qdrain,"draintest.tif");
    GeoMapf *Mask = DEM->GetCopy0();
    for (int r = 0; r < DEM->Rows(); r++) {
                for (int c = 0; c < DEM->Cols(); c++) {
                    if (!pcr::isMV(DEM->data[r][c])) {

                    //see if there is an incoming channel cell, if so, dont start the chain here
                    if(qdrain->data[r][c] > min_drainchancor* cellareakm  && Mask->data[r][c] < 0.5)
                    {

                        if(r > 0)
                        {
                            if(qdrain->data[r-1][c] > min_drainchancor* cellareakm  && std::fabs(GradY2->data[r-1][c]) > 0.0)
                            {
                                continue;
                            }
                        }
                        if(c > 0)
                        {
                            if(qdrain->data[r][c-1]  > min_drainchancor* cellareakm && std::fabs(GradX2->data[r][c-1]) > 0.0)
                            {
                                continue;
                            }
                        }
                        if(r < DEM->Rows()-1)
                        {
                            if(qdrain->data[r+1][c] > min_drainchancor* cellareakm  && std::fabs(GradY1->data[r+1][c]) > 0.0)
                            {
                                continue;
                            }
                        }
                        if(c < DEM->Cols()-1)
                        {
                            if(qdrain->data[r][c+1] > min_drainchancor* cellareakm  && std::fabs(GradX1->data[r][c+1]) > 0.0)
                            {
                                continue;
                            }
                        }



                        int r2= r;
                        int c2= c;
                        std::vector<pl_vec2> pl;
                        float total_da = 0.0;

                        float total_qp = 0.0;
                        float total_ss = 0.0;
                        float total_quv = 0.0;
                        float total_qcl = 0.0;
                        float total_qb = 0.0;

                        float total_da_n = 0.0;

                        float qdrain_p = 0.0;
                        {
                            pl_vec2 v;
                            v.x = DEM->west() + c2 * DEM->cellSizeX();
                            v.y = DEM->north() +r2 * DEM->cellSizeY();
                            v.direction = 0;
                            total_da += qdrain->data[r][c];
                            qdrain_p =  qdrain->data[r][c];
                            total_da_n += 1.0;
                            if (qss != nullptr) {
                                total_qp += qp->data[r][c];
                                total_ss += qss->data[r][c];
                                total_quv += quv->data[r][c];
                                total_qcl += qcl->data[r][c];
                                total_qb += qb->data[r][c];
                            }

                            pl.push_back(v);
                        }

                        Mask->data[r][c] = 1.0;

                        int cell_seq_length =0;
                        int  cell_seq_length_same = 0;
                        bool nextcell = true;

                        int direction = 0;
                        int direction_p = 0;
                        int direction_pp = 0;

                        while(nextcell )
                        {

                            int r20 = r2;
                            int c20 = c2;
                            cell_seq_length += 1;

                            if (cell_seq_length % 10 == 0 ) {

                                shape_da.push_back((((total_da * in_dx * in_dx)/1000000.0)/std::max(1.0f,total_da_n)));
                                if (qss != nullptr) {
                                    shape_qp.push_back((total_qp/std::max(1.0f,total_da_n)));
                                    shape_ss.push_back((total_ss/std::max(1.0f,total_da_n)));
                                    shape_quv.push_back((total_quv/std::max(1.0f,total_da_n)));
                                    shape_qcl.push_back((total_qcl/std::max(1.0f,total_da_n)));
                                    shape_qb.push_back((total_qb/std::max(1.0f,total_da_n)));
                                }
                                shape.push_back(pl);

                                pl_vec2 last = pl.back();
                                pl = {last};

                                total_da = 0.0;
                                total_qp = 0.0;
                                total_ss = 0.0;
                                total_quv = 0.0;
                                total_qcl = 0.0;
                                total_qb = 0.0;

                                cell_seq_length = 0;
                                cell_seq_length_same = 0;
                                total_da_n = 0.0;


                            }
                            nextcell =false;

                            int dc = 0;
                            int dr = 0;
                            float size_c = 0;
                            float size_r = 0;

                            //follow direction
                            if(std::fabs(GradX1->data[r20][c20]) > std::fabs(GradX2->data[r20][c20]))
                            {
                                dc =-1;
                                size_c = std::fabs(GradX1->data[r20][c20]);


                            }else if (std::fabs(GradX2->data[r20][c20]) > 1e-6)
                            {
                                dc = 1;
                                size_c = std::fabs(GradX2->data[r20][c20]);

                            }

                            if(std::fabs(GradY1->data[r20][c20]) > std::fabs(GradY2->data[r20][c20]))
                            {
                                dr = -1;
                                size_r = std::fabs(GradY1->data[r20][c20]);
                            }else if(std::fabs(GradY2->data[r20][c20]) > 1e-6)
                            {
                                dr = 1;
                                size_r = std::fabs(GradY2->data[r20][c20]);
                            }

                            if (size_c > size_r) {
                                c2 = c2 + dc;
                                direction_p = direction;
                                direction = dc < 0? 4: 6;
                            }else {
                                r2 = r2 + dr;
                                direction_p = direction;
                                direction = dr < 0? 2: 8;
                            }

                            if (r2 == r20 && c2 == c20)
                            {
                                break;
                            }



                            if((r2 >= 0) && (c2 >= 0) && (r2 < DEM->Rows()) && (c2 < DEM->Cols()))
                            {

                                if (cell_seq_length > 0.5 && qdrain->data[r2][c2] > 2.0 * qdrain_p ) {

                                    shape_da.push_back((((total_da * in_dx * in_dx)/1000000.0)/std::max(1.0f,total_da_n)));
                                    if (qss != nullptr) {
                                        shape_qp.push_back((total_qp/std::max(1.0f,total_da_n)));
                                        shape_ss.push_back((total_ss/std::max(1.0f,total_da_n)));
                                        shape_quv.push_back((total_quv/std::max(1.0f,total_da_n)));
                                        shape_qcl.push_back((total_qcl/std::max(1.0f,total_da_n)));
                                        shape_qb.push_back((total_qb/std::max(1.0f,total_da_n)));
                                    }
                                    shape.push_back(pl);

                                    pl_vec2 last = pl.back();
                                    pl = {last};

                                    total_da = 0.0;
                                    total_qp = 0.0;
                                    total_ss = 0.0;
                                    total_quv = 0.0;
                                    total_qcl = 0.0;
                                    total_qb = 0.0;

                                    cell_seq_length = 0;
                                    cell_seq_length_same = 0;
                                    total_da_n = 0.0;

                                }

                                if(qdrain->data[r2][c2] > min_drainchancor* cellareakm  && pl.size() > 0 && Mask->data[r2][c2] < 0.5)
                                {
                                    total_da += qdrain->data[r2][c2];
                                    qdrain_p =  qdrain->data[r2][c2];
                                    if (qss != nullptr) {
                                        total_qp += qp->data[r2][c2];
                                        total_ss += qss->data[r2][c2];
                                        total_quv += quv->data[r2][c2];
                                        total_qcl += qcl->data[r2][c2];
                                        total_qb += qb->data[r2][c2];
                                    }
                                    total_da_n += 1.0;
                                    pl_vec2 v;
                                    v.x = DEM->west() + c2* DEM->cellSizeX();
                                    v.y = DEM->north() + r2* DEM->cellSizeY();
                                    v.direction = direction;

                                    //if(pl.at(pl.size()-1).direction == v.direction)
                                    {
                                        //pl.at(pl.size()-1).x = v.x;
                                        //pl.at(pl.size()-1).y = v.y;

                                    }//else
                                    {
                                         cell_seq_length_same = 0;
                                        pl.push_back(v);
                                    }

                                    Mask->data[r2][c2] = 1.0;
                                    nextcell = true;


                                }else if ( pl.size() > 0) {

                                    //total_da += qdrain->data[r2][c2];
                                    //total_da_n += 1.0;
                                    pl_vec2 v;
                                    v.x = DEM->west() + c2 * DEM->cellSizeX();
                                    v.y = DEM->north() + r2 * DEM->cellSizeY();
                                    v.direction = direction;

                                    //if(pl.at(pl.size()-1).direction == v.direction)
                                    {
                                        //pl.at(pl.size()-1).x = v.x;
                                        //pl.at(pl.size()-1).y = v.y;

                                    }//else
                                    {
                                        cell_seq_length_same = 0;
                                        pl.push_back(v);
                                    }

                                }

                            }
                        }
                        if(pl.size() > 1)
                        {
                            shape_da.push_back(((total_da * in_dx * in_dx)/1000000.0)/std::max(1.0f,total_da_n));
                            if (qss != nullptr) {
                                shape_qp.push_back((total_qp/std::max(1.0f,total_da_n)));
                                shape_ss.push_back((total_ss/std::max(1.0f,total_da_n)));
                                shape_quv.push_back((total_quv/std::max(1.0f,total_da_n)));
                                shape_qcl.push_back((total_qcl/std::max(1.0f,total_da_n)));
                                shape_qb.push_back((total_qb/std::max(1.0f,total_da_n)));
                            }

                            shape.push_back(pl);
                        }

                    }
                }
        }

    }

    delete Mask;

    int count_1 = 0;
    int count_max = DEM->Cols() * DEM->Rows();
    int count_2 = 0;

    for(int r = 0; r < DEM->Rows(); r++) {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                    int index = r* DEM->Cols() + c;
                pl_length[index] = 0.0;
                pl_pointsx[index] = 0.0;
                pl_pointsy[index] = 0.0;
            }
    }

    //output resulting shape
    for(int i = 0; i < shape.size(); i++)
    {
        //if there is insufficient place, we cant add a meaningfull channel segment anyway
        if(count_1 > count_max - 3)
        {
            break;
        }
        if(count_2 > count_max - 3)
        {
            break;
        }

        pl_length[count_1] = ((float)(shape.at(i).size()));
        pl_da[count_1] = ((float)(shape_da.at(i)));

        if (qss != nullptr)
        {
            pl_q[count_1] = ((float)(shape_qp.at(i)));
            pl_ss[count_1] = ((float)(shape_ss.at(i)));
            pl_quv[count_1] = ((float)(shape_quv.at(i)));
            pl_cl[count_1] = ((float)(shape_qcl.at(i)));
            pl_qb[count_1] = ((float)(shape_qb.at(i)));
        }

        count_1 ++;



        for(int j = 0; j < shape.at(i).size(); j++)
        {
            if(count_2 > count_max - 3)
            {
                break;
            }

            pl_pointsx[count_2] = shape.at(i).at(j).x;
            pl_pointsy[count_2] = shape.at(i).at(j).y;

            count_2 ++;
        }
    }
}


#endif
