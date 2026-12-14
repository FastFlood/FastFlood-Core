
//10 is seemingly sufficient as a maximum, but could potentially be less
#define FF_QH_ITERS 10
#include "../../common/defines.h"
#include <queue>
#include <cstdio>
#include <vector>
#include <limits>
#include <string>
#include <algorithm>
#define MANNING_MULT_CSCPROF g_ff_manning_mult_cscprof

//optional output of the slope used in the cross-section conveyance (-slopeout): when g_ff_keep_slope_used is set, the
//last call of GetFlowCrossSectionalVolumeFromRiverDischargePreDistribute2 leaves its slope map (the reach slope where
//valid, otherwise the local estimate, minimum 1e-5) here; the CLI output writes it, the next call replaces it
#define FF_HAS_SLOPE_USED 1
inline bool g_ff_keep_slope_used = false;
inline GeoMapf * g_ff_slope_used = nullptr;
//(not owned) the depth of the estimated river bed carved into the elevation (bathymetry), set by the application: the
//reach slope adds it back to the elevation, so it follows the mapped water surface and not the carved bed, whose depth
//grows downstream (a false extra slope); ignored when the grid differs
inline GeoMapf * g_ff_reach_height_add = nullptr;
//reach slope method (-reachslope): flows from g_ff_reach_qnew m3/s get the long, adaptive reach fit on the water surface
//heights (below), smaller flows the former reach slope (the drop of the routing elevation over 10 river widths, at most
//2 km). -reachslope 0: all flows the former method (1e30), 1: from 1 m3/s, 2 (default): from 50 m3/s, the main rivers,
//where the former method gave the minimum slope on 60-95% of the cells; streams keep the former behaviour, which fitted
//the observed floods better (-reachslope_q sets the discharge)
inline float g_ff_reach_qnew = 50.0f;

inline void SolveManningRectangular(float height,float s, float width, float man, float &Q, float &A_start, float &P_start, int iters = 5)
{

    float s_sqrt = std::sqrt(s);
    float d2_3 = 2.0/3.0;

    //calculate minimal and maximal height/discharge
    float h_min = 0;
    float h_max = height;

    float P_max = width + height * 2.0 + P_start;
    float P_min = width + P_start;
    float A_min = 0.0 + A_start;
    float A_max = width * height + A_start;

    float q_min = A_min * std::pow(A_min/P_min,d2_3)*s_sqrt/man;
    float q_max = A_max * std::pow(A_max/P_max,d2_3)*s_sqrt/man;

    
    if(q_max < Q)
    {
        Q = q_max;
        A_start = A_max;
        P_start = P_max;
        return;
    }
    if(q_min > Q)
    {
        Q = q_min;
        A_start =A_min;
        P_start =P_min;
        return;
    }

    int iter = 0;
    while(iter < iters)
    {
        //best guess for good Q, since Q is proportional to H^5/3
         float h_middle = h_min + (Q-q_min)/std::max(0.000001f,q_max-q_min) * (h_max - h_min);

        float P_middle = width + h_middle * 2.0 + P_start;
        float A_middle = width * h_middle + A_start;

        float q_middle = A_middle * std::pow(A_middle/P_middle,d2_3)*s_sqrt/man;
        
        if(std::fabs(q_middle - Q) < 1e-6)
        {
            Q= Q;
            A_start = A_middle;
            P_start = P_middle;

            return;
        }
        
        //based on which position the value lies, replace either the min or max estimate
        if(q_middle < Q)
        {
            h_min = h_middle;
        }else
        {
            h_max = h_middle;
        }

        if(iter == iters - 1)
        {
            //return best estimate
            Q= Q;
            A_start = A_middle;
            P_start = P_middle;
            return;
        }

        iter ++;
    } 
    
    return;

}

inline void SolveManningTrapezoid(float s_lat,float s, float width, float man, float &Q, float &A_start, float &P_start, int iters = 5)
{
    float slat_inv = 1.0/std::max(0.0001f,s_lat);
    float s_sqrt = std::sqrt(s);
    float d2_3 = 2.0/3.0;

    //calculate minimal and maximal height/discharge
    float h_min = 0;
    float h_max = s_lat * width;

    float P_max = (P_start == 0.0? width:0.0) + 2.0 *std::sqrt(h_max*h_max + width *width) +P_start;
    float P_min = (P_start == 0.0? width:0.0) + P_start;
    float A_min = 0.0 + A_start;
    float A_max = width * h_max + h_max * width +A_start;

    float q_min = A_min * std::pow(A_min/P_min,d2_3)*s_sqrt/man;
    float q_max = A_max * std::pow(A_max/P_max,d2_3)*s_sqrt/man;

    if(q_max < Q)
    {
        Q = q_max;
        A_start = A_max;
        P_start = P_max;
        return;
    }
    if(q_min > Q)
    {
        Q = q_min;
        A_start =A_min;
        P_start =P_min;
        return;
    }

    int iter = 0;
    while(iter < iters)
    {
        //best guess for good Q, since Q is proportional to H^5/3
        //we dont actually do the power law here, its too expensive
        float h_middle = h_min + (Q-q_min)/std::max(0.000001f,q_max-q_min) * (h_max - h_min);

        float w = (slat_inv * h_middle);
        float P_middle =  (P_start == 0.0? width:0.0) + 2.0 *std::sqrt(h_middle*h_middle + w *w ) +P_start;
        float A_middle = (width * h_middle) + h_middle *w   +A_start;

        float q_middle = A_middle * std::pow(A_middle/P_middle,d2_3)*s_sqrt/man;
        
        if(std::fabs(q_middle - Q) < 1e-6)
        {
            Q= Q;
            A_start = A_middle;
            P_start = P_middle;

            return;
        }
        
        //based on which position the value lies, replace either the min or max estimate
        if(q_middle < Q)
        {
            h_min = h_middle;
            q_min = q_middle;
        }else
        {
            h_max = h_middle;
            q_max = q_middle;
        }

        if(iter == iters - 1)
        {
            //return best estimate
            Q= Q;
            A_start = A_middle;
            P_start = P_middle;
            return;
        }

        iter ++;
    } 
    
    return;
}

inline void SolveManningTrapezoidOS(float s_lat,float s, float width, float width_middle, float man, float &Q, float &A_start, float &P_start, int iters = 5, float sides = 2.0)
{
    float slat_inv = 1.0/std::max(0.0001f,s_lat);
    float s_sqrt = std::sqrt(s);
    float d2_3 = 2.0/3.0;

    //calculate minimal and maximal height/discharge
    float h_min = 0;
    float h_max = s_lat * width;

    float P_max = (P_start == 0.0? width:0.0) + sides *std::sqrt(h_max*h_max + width *width) +P_start;
    float P_min = (P_start == 0.0? width:0.0) + P_start;
    float A_min = 0.0 + A_start;
    float A_max = width_middle * h_max + h_max * width * 0.5 * sides +A_start;

    float q_min = A_min * std::pow(A_min/P_min,d2_3)*s_sqrt/man;
    float q_max = A_max * std::pow(A_max/P_max,d2_3)*s_sqrt/man;

    if(Q > 100)
    {
        //FF::cout << "test " << q_min << " " << q_max << " " << h_min << " " << h_max << std::endl;
    }

    if(q_max < Q)
    {
        Q = q_max;
        A_start = A_max;
        P_start = P_max;
        return;
    }
    if(q_min > Q)
    {
        Q = q_min;
        A_start =A_min;
        P_start =P_min;
        return;
    }

    int iter = 0;
    while(iter < iters)
    {
        //best guess for good Q, since Q is proportional to H^5/3
        float h_middle = h_min + (Q-q_min)/std::max(0.000001f,q_max-q_min) * (h_max - h_min);

        float w = (slat_inv * h_middle);
        float P_middle =  (P_start == 0.0? width:0.0) + sides *std::sqrt(h_middle*h_middle + w *w ) +P_start;
        float A_middle = (width_middle * h_middle) + h_middle *w * 0.5 * sides   +A_start;

        float q_middle = A_middle * std::pow(A_middle/P_middle,d2_3)*s_sqrt/man;
        
        if(std::fabs(q_middle - Q) < 1e-6)
        {
            Q= Q;
            A_start = A_middle;
            P_start = P_middle;

            return;
        }
        
        //based on which position the value lies, replace either the min or max estimate
        if(q_middle < Q)
        {
            h_min = h_middle;
            q_min = q_middle;
        }else
        {
            h_max = h_middle;
            q_max = q_middle;
        }

        if(iter == iters - 1)
        {
            //return best estimate
            Q= Q;
            A_start = A_middle;
            P_start = P_middle;
            return;
        }

        iter ++;
    } 
    
    return;
}


inline GeoMapf * GetFlowCrossSectionalVolumeFromRiverDischarge(GeoMapf * DEM,GeoMapf * q,  GeoMapf * N, GeoMapf * CHANW, GeoMapf * CHANH,GeoMapf * SLOPE, int iters)
{

    GeoMapf * DEMAVI = DEM->GetCopy();
    GeoMapf * DEMAVI2 = DEM->GetCopy();
    //GeoMapf * WHAVI = DEM->GetCopy0();
    /*GeoMapf * SlopeX1I = DEM->GetCopy0();
    GeoMapf * SlopeX1IP = DEM->GetCopy0();
    GeoMapf * SlopeX2I = DEM->GetCopy0();
    GeoMapf * SlopeX2IP = DEM->GetCopy0();
    GeoMapf * SlopeY1I = DEM->GetCopy0();
    GeoMapf * SlopeY1IP = DEM->GetCopy0();
    GeoMapf * SlopeY2I = DEM->GetCopy0();
    GeoMapf * SlopeY2IP = DEM->GetCopy0();

    GeoMapf * VMAXX1I = DEM->GetCopy0();
    GeoMapf * VMAXX2I = DEM->GetCopy0();
    GeoMapf * VMAXY1I = DEM->GetCopy0();
    GeoMapf * VMAXY2I = DEM->GetCopy0();*/
    GeoMapf * WidthI = DEM->GetCopy0();
    GeoMapf * q_estI = q->GetCopy0();
    GeoMapf * A_estI = q->GetCopy0();
    GeoMapf * P_estI = q->GetCopy0();


    //GeoMapf * DIRX = DEM->GetCopy0();
    //GeoMapf * DIRY = DEM->GetCopy0();
    //GeoMapf * DIRW = DEM->GetCopy0();

    float dx = std::fabs(DEM->cellSizeX());

   
    for(int i = 0; i < iters; i++)
    {
        //we look 2^i pixels away for slope
        float dxi = dx;

        //current with in logaritmic search
        dxi = dx * (1.0);
        if(i > 0)
        {
            dxi =dx * ((float)(std::pow(3,i)));
        }
        int idist = 1;
        if(i>0)
        {
            idist = std::pow(3,i);
        }


        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]) && (!(std::fabs(q_estI->data[r][c] - q->data[r][c]) < 1e-4)))
                {
                    float dem = DEM->data[r][c];
                    float z= dem;
                    float zx1;
                    float zx2;
                    float zy1;
                    float zy2;



                    if(i == 0)
                    {
                        if(c > 0)
                        {
                            zx1 = pcr::isMV(DEM->data[r][c-1])?dem:DEM->data[r][c-1];
                        }else {
                            zx1 = dem;
                        }
                        if(c < DEM->nrCols()-1)
                        {
                            zx2 = pcr::isMV(DEM->data[r][c+1])?dem:DEM->data[r][c+1];
                        }else {
                            zx2 = dem;
                        }
                        if(r > 0)
                        {
                            zy1 = pcr::isMV(DEM->data[r-1][c])?dem:DEM->data[r-1][c];
                        }else {
                            zy1 = dem;
                        }
                        if(r < DEM->nrRows()-1)
                        {
                            zy2 = pcr::isMV(DEM->data[r+1][c])?dem:DEM->data[r+1][c];
                        }else {
                            zy2 = dem;

                        }
                    }else
                    {
                        dem = DEMAVI->data[r][c];

                        if(c > idist)
                        {
                            zx1 = pcr::isMV(DEMAVI->data[r][c-idist])?dem:DEMAVI->data[r][c-idist];
                        }else {
                            zx1 = dem;
                        }
                        if(c < DEM->nrCols()-1-idist)
                        {
                            zx2 = pcr::isMV(DEMAVI->data[r][c+idist])?dem:DEMAVI->data[r][c+idist];
                        }else {
                            zx2 = dem;
                        }
                        if(r > idist)
                        {
                            zy1 = pcr::isMV(DEMAVI->data[r-idist][c])?dem:DEMAVI->data[r-idist][c];
                        }else {
                            zy1 = dem;
                        }
                        if(r < DEM->nrRows()-1-idist)
                        {
                            zy2 = pcr::isMV(DEMAVI->data[r+idist][c])?dem:DEMAVI->data[r+idist][c];
                        }else {
                            zy2 = dem;

                        }
                    }

                    float sx1 =(zx1 -z)/dxi;
                    float sy1 =(zy1 -z)/dxi;
                    float sx2 =(zx2 -z)/dxi;
                    float sy2 =(zy2 -z)/dxi;

                    //get direction of steepest descent
                    float ux = (sx1>sx2?-1.0 * sx1:1.0*sx2);
                    float uy = (sy1>sy2?-1.0 * sy1:1.0*sy2);
                    float norm = std::sqrt(ux*ux+uy*uy);
                    ux= ux/std::max(1e-12f,norm);
                    uy= uy/std::max(1e-12f,norm);

                    //get left and right slope values (multiply vectors by 2d rotation matrix of 90 and -90 degrees)
                    float ulx = -uy;
                    float uly = ux;
                    float urx = uy;
                    float ury = -ux;
                    float sl= ((ulx > 0.0?std::fabs(ulx)*sx2: std::fabs(ulx)*sx1)) + std::fabs((uly > 0.0?std::fabs(uly)*sy2: std::fabs(uly)*sy1));
                    float sr= ((urx > 0.0?std::fabs(urx)*sx2: std::fabs(urx)*sx1)) + std::fabs((ury > 0.0?std::fabs(ury)*sy2: std::fabs(ury)*sy1));
                    float zl = z + dxi * sl;
                    float zr = z + dxi * sr;

                    //did we already meet a volume larger then ours there?

                    //redistribute the volume and see if we have left-over
                

                    sl = sl * 4.0/3.0;
                    sr = sr * 4.0/3.0;
                    float s = std::max(1e-6,std::fabs(0.5*(sl + sr)));

                    //check channel
                    if( i == 0 && CHANW != nullptr)
                    {
                        if(CHANW->data[r][c] > 1e-10 && CHANH->data[r][c] > 1e-10)
                        {
                            float QN = q->data[r][c];
                            float AN = 0.0;
                            float PN = 0.0;
                            SolveManningRectangular(CHANH->data[r][c],std::max(1e-5f,SLOPE->data[r][c]), CHANW->data[r][c], (N->data[r][c]*MANNING_MULT_CSCPROF), QN,AN,PN,10);

                            q_estI->data[r][c] = std::min(q->data[r][c],QN);
                            A_estI->data[r][c] = AN;
                            P_estI->data[r][c] = PN;
                        }
                    }

                    //now check neighboring cells
                    float QN = q->data[r][c];
                    float AN = 0.0;
                    float PN = 0.0;
                    SolveManningTrapezoid(s,std::max(1e-5f,SLOPE->data[r][c]), dxi, N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,10);
                    
                    if(q->data[r][c] > 100)
                    {
                        //FF::cout << "do_trapezoid " << i << " " << r << " " << c << "  : " <<q->data[r][c] << " " <<  QN << " " << SLOPE->data[r][c] << " " << N->data[r][c] << " " << s << " " << dx << " " << AN << " " << AN/dx << std::endl;
                    }

                    q_estI->data[r][c] = std::min(q->data[r][c],QN);
                    A_estI->data[r][c] = AN;
                    P_estI->data[r][c] = PN;

                    //save left-overs
                    float z_avg = (zl + zr + z)/3.0;
                    DEMAVI2->data[r][c] = z_avg;
                }
            }
        }

        GeoMapf * temp = DEMAVI;
        DEMAVI = DEMAVI2;
        DEMAVI2 = temp;
    }

    /*#pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++)
    {
        for(int c = 0; c < DEM->Cols(); c++)
        {
            if(!pcr::isMV(DEM->data[r][c]) && DIRW->data[r][c] > 1e-8)
            {
                DIRX->data[r][c] = DIRX->data[r][c]/DIRW->data[r][c];
                DIRY->data[r][c] = DIRY->data[r][c]/DIRW->data[r][c];
            }
        }
    }*/


    //delete DIRW;

    delete DEMAVI;
    delete DEMAVI2;
    /*delete WHAVI;
    delete SlopeX1I;
    delete SlopeX1IP;
    delete SlopeX2I;
    delete SlopeX2IP;
    delete SlopeY1I;
    delete SlopeY1IP;
    delete SlopeY2I;
    delete SlopeY2IP;

    delete VMAXX1I;
    delete VMAXX2I;
    delete VMAXY1I;
    delete VMAXY2I;*/
    delete q_estI;
    delete P_estI;

    return A_estI;

}


inline float middleOfThree(float a, float b, float c)
{
    // Checking for b
    if ((a < b && b < c) || (c < b && b < a))
       return b;
 
    // Checking for a
    else if ((b < a && a < c) || (c < a && a < b))
       return a;
 
    else
       return c;
}


inline std::vector<GeoMapf *> GetFlowCrossSectionalVolumeFromRiverDischargePreDistribute(GeoMapf * DEM,GeoMapf * q,  GeoMapf * N, GeoMapf * CHANW, GeoMapf * CHANH,GeoMapf * SLOPE, int iters)
{
    GeoMapf * WidthI = DEM->GetCopy0();
    GeoMapf * q_estI = q->GetCopy0();
    GeoMapf * A_estI = q->GetCopy0();
    GeoMapf * P_estI = q->GetCopy0();


    float dx = std::fabs(DEM->cellSizeX());

    std::vector<GeoMapf *> DEM_MAXI;
    for(int i = 0; i < iters; i++)
    {
        DEM_MAXI.push_back(DEM->GetCopy0());
    }

    std::vector<GeoMapf *> DEM_MAXL;
    for(int i = 0; i < iters; i++)
    {
        DEM_MAXL.push_back(DEM->GetCopy0());
    }

    std::vector<GeoMapf *> DEM_MAXR;
    for(int i = 0; i < iters; i++)
    {
        DEM_MAXR.push_back(DEM->GetCopy0());
    }

    std::vector<GeoMapf *> SR;
    for(int i = 0; i < iters; i++)
    {
        SR.push_back(DEM->GetCopy0());
    }


    std::vector<GeoMapf *> SL;
    for(int i = 0; i < iters; i++)
    {
        SL.push_back(DEM->GetCopy0());
    }


    std::vector<GeoMapf *> DEMAVI;
    for(int i = 0; i < iters; i++)
    {
        DEMAVI.push_back(DEM->GetCopy0());
    }

    std::vector<GeoMapf *> VolI;
    for(int i = 0; i < iters; i++)
    {
        VolI.push_back(DEM->GetCopy0());
    }

    std::vector<GeoMapf *> WX1;
    for(int i = 0; i < iters; i++)
    {
        WX1.push_back(DEM->GetCopy0());
    }
 std::vector<GeoMapf *> WX2;
    for(int i = 0; i < iters; i++)
    {
        WX2.push_back(DEM->GetCopy0());
    }
     std::vector<GeoMapf *> WY1;
    for(int i = 0; i < iters; i++)
    {
        WY1.push_back(DEM->GetCopy0());
    }
     std::vector<GeoMapf *> WY2;
    for(int i = 0; i < iters; i++)
    {
        WY2.push_back(DEM->GetCopy0());
    }
   
    for(int i = 0; i < iters; i++)
    {
        //we look 2^i pixels away for slope
        float dxi = dx;

        //current with in logaritmic search
        dxi = dx * (1.0);
        if(i > 0)
        {
            dxi =dx * ((float)(std::pow(3,i)));
        }
        int idist = 1;
        if(i>0)
        {
            idist = std::pow(3,i);
        }


        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    float dem = DEM->data[r][c];
                    float z= dem;
                    float zx1;
                    float zx2;
                    float zy1;
                    float zy2;

                    float zx1y1;
                    float zx1y2;
                    float zx2y1;
                    float zx2y2;


                    float zmax_x1 = dem;
                    float zmax_y1 = dem;
                    float zmax_x2 = dem;
                    float zmax_y2 = dem;

                    if(i == 0)
                    {
                        if(c > 0)
                        {
                            zx1 = pcr::isMV(DEM->data[r][c-1])?dem:DEM->data[r][c-1];
                        }else {
                            zx1 = dem;
                        }
                        if(c < DEM->nrCols()-1)
                        {
                            zx2 = pcr::isMV(DEM->data[r][c+1])?dem:DEM->data[r][c+1];
                        }else {
                            zx2 = dem;
                        }
                        if(r > 0)
                        {
                            zy1 = pcr::isMV(DEM->data[r-1][c])?dem:DEM->data[r-1][c];
                        }else {
                            zy1 = dem;
                        }
                        if(r < DEM->nrRows()-1)
                        {
                            zy2 = pcr::isMV(DEM->data[r+1][c])?dem:DEM->data[r+1][c];
                        }else {
                            zy2 = dem;
                        }

                        if(c > 0 && c < DEM->nrCols() - 1 && r > 0 && r < DEM->nrRows() - 1)
                        {
                            zx1y1 = pcr::isMV(DEM->data[r-1][c-1])?dem:DEM->data[r-1][c-1];
                            zx2y1 = pcr::isMV(DEM->data[r-1][c+1])?dem:DEM->data[r-1][c+1];
                            zx1y2 = pcr::isMV(DEM->data[r+1][c-1])?dem:DEM->data[r+1][c-1];
                            zx2y2 = pcr::isMV(DEM->data[r+1][c+1])?dem:DEM->data[r+1][c+1];

                        }

                        zmax_x1 = std::max(std::max(zx1y1,zx1),zx1y2);
                        zmax_x2 = std::max(std::max(zx2y1,zx2),zx2y2);
                        float zmax_x =std::max(std::max(z,zx1),zx2);
                        zmax_y1 = std::max(std::max(zx2y1,zy1),zx1y1);
                        zmax_y2 = std::max(std::max(zx1y2,zy2),zx2y2);
                        float zmax_y =std::max(std::max(z,zy1),zy2);

                        float zm_y = std::min(zmax_x,std::min(zmax_x1,zmax_x2));
                        float zm_x = std::min(zmax_y,std::min(zmax_y1,zmax_y2));

                        DEM_MAXI[i]->data[r][c] = std::max(zm_y,zm_x);
                    
                    }else
                    {
                        dem = DEMAVI[i-1]->data[r][c];

                        if(c > idist)
                        {
                            zx1 = pcr::isMV(DEMAVI[i-1]->data[r][c-idist])?dem:DEMAVI[i-1]->data[r][c-idist];
                        }else {
                            zx1 = dem;
                        }
                        if(c < DEM->nrCols()-1-idist)
                        {
                            zx2 = pcr::isMV(DEMAVI[i-1]->data[r][c+idist])?dem:DEMAVI[i-1]->data[r][c+idist];
                        }else {
                            zx2 = dem;
                        }
                        if(r > idist)
                        {
                            zy1 = pcr::isMV(DEMAVI[i-1]->data[r-idist][c])?dem:DEMAVI[i-1]->data[r-idist][c];
                        }else {
                            zy1 = dem;
                        }
                        if(r < DEM->nrRows()-1-idist)
                        {
                            zy2 = pcr::isMV(DEMAVI[i-1]->data[r+idist][c])?dem:DEMAVI[i-1]->data[r+idist][c];
                        }else {
                            zy2 = dem;

                        }


                         if(c > idist)
                        {
                            zmax_x1 = pcr::isMV(DEM_MAXI[i-1]->data[r][c-idist])?dem:DEM_MAXI[i-1]->data[r][c-idist];
                        }else {
                            zmax_x1 = dem;
                        }
                        if(c < DEM->nrCols()-1-idist)
                        {
                            zmax_x2 = pcr::isMV(DEM_MAXI[i-1]->data[r][c+idist])?dem:DEM_MAXI[i-1]->data[r][c+idist];
                        }else {
                            zmax_x2 = dem;
                        }
                        if(r > idist)
                        {
                            zmax_y1 = pcr::isMV(DEM_MAXI[i-1]->data[r-idist][c])?dem:DEM_MAXI[i-1]->data[r-idist][c];
                        }else {
                            zmax_y1 = dem;
                        }
                        if(r < DEM->nrRows()-1-idist)
                        {
                            zmax_y2 = pcr::isMV(DEM_MAXI[i-1]->data[r+idist][c])?dem:DEM_MAXI[i-1]->data[r+idist][c];
                        }else {
                            zmax_y2 = dem;

                        }


                        if(c >  idist && c < DEM->nrCols() -1-idist && r >  idist && r < DEM->nrRows()-1-idist)
                        {
                            zx1y1 = pcr::isMV(DEM_MAXI[i-1]->data[r- idist][c- idist])?dem:DEM_MAXI[i-1]->data[r- idist][c- idist];
                            zx2y1 = pcr::isMV(DEM_MAXI[i-1]->data[r- idist][c+ idist])?dem:DEM_MAXI[i-1]->data[r- idist][c+ idist];
                            zx1y2 = pcr::isMV(DEM_MAXI[i-1]->data[r+ idist][c- idist])?dem:DEM_MAXI[i-1]->data[r+ idist][c- idist];
                            zx2y2 = pcr::isMV(DEM_MAXI[i-1]->data[r+ idist][c+ idist])?dem:DEM_MAXI[i-1]->data[r+ idist][c+ idist];

                        }

                        zmax_x1 = std::max(std::max(zx1y1,zx1),zx1y2);
                        zmax_x2 = std::max(std::max(zx2y1,zx2),zx2y2);
                        float zmax_x =std::max(std::max(z,zx1),zx2);
                        zmax_y1 = std::max(std::max(zx2y1,zy1),zx1y1);
                        zmax_y2 = std::max(std::max(zx1y2,zy2),zx2y2);
                        float zmax_y =std::max(std::max(z,zy1),zy2);

                        float zm_y = std::min(zmax_x,std::min(zmax_x1,zmax_x2));
                        float zm_x = std::min(zmax_y,std::min(zmax_y1,zmax_y2));

                        DEM_MAXI[i]->data[r][c] = std::max(zm_y,zm_x);

                        //DEM_MAXI[i]->data[r][c] = std::max(std::max(zmax_x1,zmax_x2),std::max(zmax_y1,zmax_y2));

                    }

                    float sx1 =(zx1 -z)/dxi;
                    float sy1 =(zy1 -z)/dxi;
                    float sx2 =(zx2 -z)/dxi;
                    float sy2 =(zy2 -z)/dxi;

                    //get direction of steepest descent
                    float ux = (sx1<sx2?-1.0 * sx1:1.0*sx2);
                    float uy = (sy1<sy2?-1.0 * sy1:1.0*sy2);
                    float norm = std::sqrt(ux*ux+uy*uy);
                    if(norm < 1e-12)
                    {
                        ux = 1.0;
                        uy = 0.0;
                        norm = 1.0;
                    }
                    ux= ux/std::max(1e-12f,norm);
                    uy= uy/std::max(1e-12f,norm);

                    //get left and right slope values (multiply vectors by 2d rotation matrix of 90 and -90 degrees)
                    float ulx = -uy;
                    float uly = ux;
                    float urx = uy;
                    float ury = -ux;

                    float sl= ((ulx > 0.0?std::fabs(ulx)*sx2: std::fabs(ulx)*sx1)) + std::fabs((uly > 0.0?std::fabs(uly)*sy2: std::fabs(uly)*sy1));
                    float sr= ((urx > 0.0?std::fabs(urx)*sx2: std::fabs(urx)*sx1)) + std::fabs((ury > 0.0?std::fabs(ury)*sy2: std::fabs(ury)*sy1));
                    float zl = z + dxi * sl;
                    float zr = z + dxi * sr;
                    float zml = ((ulx > 0.0? ulx * zmax_x2 : -ulx * zmax_x1) + (uly > 0.0? uly * zmax_y2 : -uly * zmax_y1))/std::max(1e-10f,std::fabs(uly) + std::fabs(ulx));
                    float zmr = ((urx > 0.0? urx * zmax_x2 : -urx * zmax_x1) + (ury > 0.0? ury * zmax_y2 : -ury * zmax_y1))/std::max(1e-10f,std::fabs(ury) + std::fabs(urx));

                    SL[i]->data[r][c] = std::max(0.001f,sl);
                    SR[i]->data[r][c] = std::max(0.001f,sr);

                    DEM_MAXR[i]->data[r][c] = zmr;
                    DEM_MAXL[i]->data[r][c] = zml;



                    WX1[i]->data[r][c] = ulx/(std::fabs(std::fabs(ulx) + std::fabs(uly)));
                    WX2[i]->data[r][c] = urx/(std::fabs(std::fabs(urx) + std::fabs(ury)));
                    WY1[i]->data[r][c] = uly/(std::fabs(std::fabs(ulx) + std::fabs(uly)));
                    WY2[i]->data[r][c] = ury/(std::fabs(std::fabs(urx) + std::fabs(ury)));


                    //save left-overs
                    float z_avg = (zx1 + zx2 + z + zy1 + zy2 )/5.0;
                    DEMAVI[i]->data[r][c] = z_avg;

                }
            }
        }
    }


        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]) && (!(std::fabs(q_estI->data[r][c] - q->data[r][c]) < 1e-4)))
                {

                    float slope = std::max(1e-5f,SLOPE->data[r][c]);
                    float dem = DEM->data[r][c];
                    int i_left = 0;
                    int i_right = 0;
                    bool left_blocked = false;
                    bool right_blocked = false;
                    float dx_middle = dx;

                    float h_left = 0.0 ;
                    float h_right = 0.0;

                    while(i_left < iters && i_right < iters)//(i_left < iters && i_right < iters)
                    {
                        if((std::fabs(q_estI->data[r][c] - q->data[r][c]) < 1e-4))
                        {
                            break;
                        }


                        //we look 3^i pixels away for slope
                        float dxi_left = dx;
                        if(i_left > 0)
                        {
                            dxi_left =dx * ((float)(std::pow(3,i_left)));
                        }
                        int idist_left = 1;
                        if(i_left>0)
                        {
                            idist_left = std::pow(3,i_left);
                        }
                        float dxi_right = dx;
                        if(i_right > 0)
                        {
                            dxi_right =dx * ((float)(std::pow(3,i_right)));
                        }
                        int idist_right = 1;
                        if(i_right>0)
                        {
                            idist_right = std::pow(3,i_right);
                        }

                        float dxi_left_p = dxi_left;
                        if(i_left > 0)
                        {
                            dxi_left_p =dx * ((float)(std::pow(3,i_left-1)));
                        }else
                        {
                            dxi_left_p = dx;
                        }
                        int idist_left_p = idist_left;
                        if(i_left>0)
                        {
                            idist_left_p = std::pow(3,i_left-1);
                        }else
                        {
                            idist_left_p = 0;
                        }
                        float dxi_right_p = dxi_right;
                        if(i_right > 0)
                        {
                            dxi_right_p =dx * ((float)(std::pow(3,i_right-1)));
                        }else{
                            dxi_right_p = dx;
                        }
                        int idist_right_p = idist_right_p;
                        if(i_right>0)
                        {
                            idist_right_p = std::pow(3,i_right-1);
                        }else{
                            idist_right_p = 0;
                        }

                        int i_left_p = std::max(0,i_left-1);
                        int i_right_p = std::max(0,i_right-1);

                        //get current left and right slope, and current left and right barrier height, if any
                        float sl= SL[i_left]->data[r][c];
                        float sr= SR[i_right]->data[r][c];

                        float zml = DEM_MAXL[i_left]->data[r][c];
                        float zmr = DEM_MAXR[i_right]->data[r][c];

                        //how much does the barrier extend above our average piece-wise linear approximation?
                        float demav_left = i_left > 0?DEMAVI[i_left-1]->data[r][c]:dem;
                        float demav_right = i_right > 0? DEMAVI[i_right-1]->data[r][c] : dem;
                        float barrier_left = std::max(0.0f,zml - (demav_left));
                        float barrier_right = std::max(0.0f,zmr - (demav_right));

                        if(q->data[r][c] > 1000)
                        {
                            //FF::cout << "bh "  << q->data[r][c] << " " <<   i_left << " " << i_right <<  " " << dem << " " << demav_left << " " << demav_right << " " <<  barrier_left << " " << barrier_right << std::endl;
                        }

                        //check channel
                        if( i_left == 0 && i_right == 0 && CHANW != nullptr)
                        {
                            if(CHANW->data[r][c] > 1e-10 && CHANH->data[r][c] > 1e-10)
                            {
                                float QN = q->data[r][c];
                                float AN = 0.0;
                                float PN = 0.0;
                                SolveManningRectangular(CHANH->data[r][c],slope, CHANW->data[r][c], (N->data[r][c]*MANNING_MULT_CSCPROF), QN,AN,PN,10);

                                q_estI->data[r][c] = std::min(q->data[r][c],QN);
                                A_estI->data[r][c] = AN;
                                P_estI->data[r][c] = PN;

                                //add volume here
                                VolI[0]->data[r][c] += AN/dx;
                                
                            }
                        }

                        //we do a symmetrical trapezoid
                        sl = 0.5 * sl * 4.0/3.0;
                        sr = 0.5 * sr * 4.0/3.0;
                        float s = std::max(1e-3, std::fabs(0.5*(sl + sr)));

                        bool left_is_blocking = false;
                        bool right_is_blocking = false;

                        //if not 0 iteration, check if barriers contain?
                        if(i_left > 0 && i_right > 0)
                        {
                            //rectangular channel Q

                            if(barrier_left > 0.0)
                            {
                                float AN = A_estI->data[r][c] + 2.0 * barrier_left * (dxi_left_p + dxi_right_p);
                                float PN = P_estI->data[r][c] + 2.0 * barrier_left;

                                float QN = AN * std::pow(AN/PN,2.0/3.0)*std::sqrt(slope)/(N->data[r][c]*MANNING_MULT_CSCPROF);
                                if(QN > q->data[r][c])
                                {
                                    left_is_blocking = true;
                                }
                            }

                            if(barrier_right > 0.0)
                            {
                                float AN = A_estI->data[r][c] + 2.0 * barrier_right * (dxi_left_p + dxi_right_p);
                                float PN = P_estI->data[r][c] + 2.0 * barrier_right;

                                float QN = AN * std::pow(AN/PN,2.0/3.0)*std::sqrt(slope)/(N->data[r][c]*MANNING_MULT_CSCPROF);
                                if(QN > q->data[r][c])
                                {
                                    right_is_blocking = true;
                                }

                            }
                        }

                        //if so, set area and break
                        if(left_is_blocking && right_is_blocking)
                        {

                            //solve rectangular channel
                            float QN = q->data[r][c];
                            float AN = A_estI->data[r][c];
                            
                            float AN_O = AN;
                            float PN = P_estI->data[r][c];
                            SolveManningRectangular(std::max(barrier_left, barrier_right),slope, dxi_left_p + dxi_right_p, N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,10);
                            q_estI->data[r][c] = std::min(q->data[r][c],QN);
                            A_estI->data[r][c] = AN;
                            P_estI->data[r][c] = PN;

                            //area to volume
                            float vol = (AN - AN_O)/(dxi_left_p + dxi_right_p);

                            if(q->data[r][c] > 1000.0)
                            {
                                FF::cout << "blockb " << barrier_left << " " << barrier_right << " " << vol << " " << dxi_left_p + dxi_right_p << " " << dx_middle << q_estI->data[r][c] << " " << q->data[r][c] << " " << QN << std::endl;
                            }

                            //divide over left and right
                            //float w_l = dxi_left_p /std::max(0.0001f,(dxi_left_p + dxi_right_p));
                            //float w_r = dxi_right_p /std::max(0.0001f,(dxi_left_p + dxi_right_p));

                            //we look 3^i pixels away for slope
                            
                            //left x weight
                            //left x offset
                            if((c + (WX1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left_p > -1) && (c + (WX1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left_p < DEM->nrCols()))
                            {
                                VolI[i_left_p]->data[r][c + (WX1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left_p] += (dx/dxi_left_p) *vol * std::fabs(WX1[i_left_p]->data[r][c]);
                                //VolI[i_left_p]->data[r][c] += (dx/dxi_left_p) *vol * std::fabs(WX1[i_left_p]->data[r][c]);
                            }
                            if((c + (WX2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right_p > -1) && (c +  (WX2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right_p < DEM->nrCols()))
                            {
                                VolI[i_right_p]->data[r][c + (WX2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right_p] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r][c]);
                                //VolI[i_right_p]->data[r][c] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r][c]);
                            }

                            if((r + (WY1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left_p > -1) && (r + (WY1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left_p < DEM->nrRows()))
                            {
                                VolI[i_left_p]->data[r + (WY1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left_p][c] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r][c]);
                                //VolI[i_left_p]->data[r][c] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r][c]);
                            }
                            if((r + (WY2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right_p > -1) && (r +  (WY2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right_p < DEM->nrRows()))
                            {
                                VolI[i_right_p]->data[r + (WY2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right_p][c] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r][c]);
                                //VolI[i_right_p]->data[r][c] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r][c]);
                            }

                            break;


                        }

                        //pick a side, do one-sided
                        //prefer non-blocking
                        //then prefer lower i
                        bool do_left = true;
                        if(left_is_blocking || (barrier_left > barrier_right))
                        {
                            do_left = false;
                        }

                        //run one-sided trapezoid 
                        if(i_left == 0 && i_right == 0)
                        {

                            float QN = q->data[r][c];
                            float AN = A_estI->data[r][c];
                            float AO = AN;
                            float PN = P_estI->data[r][c];
                            SolveManningTrapezoid(s,slope, dxi_left,N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,10);
                            q_estI->data[r][c] = std::min(q->data[r][c],QN);
                            A_estI->data[r][c] = AN;
                            P_estI->data[r][c] = PN;

                            i_left = i_left + 1;
                            i_right = i_right + 1;
                            h_left += s * dxi_left;
                            h_right += s * dxi_left;
                            dx_middle += 2.0 * dx;                           
                        
                            float vol = (AN-AO)/(3.0*dx);
                            //add volume to cascades
                            //get all weights 

                            //normalize to 1

                            //add them

                            if((c + (WX1[i_left]->data[r][c]>0.0?1:-1) * idist_left > -1) && (c + (WX1[i_left]->data[r][c]>0.0?1:-1) * idist_left < DEM->nrCols()))
                            {
                                VolI[0]->data[r][c + (WX1[i_left]->data[r][c]>0.0?1:-1) * 1] += (dx/dxi_left) *vol * std::fabs(WX1[i_left]->data[r][c]);
                            }
                            if((c + (WX2[i_right]->data[r][c]>0.0?1:-1) * idist_right > -1) && (c +  (WX2[i_right]->data[r][c]>0.0?1:-1) * idist_right < DEM->nrCols()))
                            {
                                VolI[0]->data[r][c + (WX2[i_right]->data[r][c]>0.0?1:-1) * 1] += (dx/dxi_right) *vol * std::fabs(WX2[i_right]->data[r][c]);
                            }

                            if((r + (WY1[i_left]->data[r][c]>0.0?1:-1) * idist_left > -1) && (r + (WY1[i_left]->data[r][c]>0.0?1:-1) * idist_left < DEM->nrRows()))
                            {
                                VolI[0]->data[r + (WY1[i_left]->data[r][c]>0.0?1:-1) * 1][c] += (dx/dxi_left) *vol * std::fabs(WY1[i_left]->data[r][c]);
                            }
                            if((r + (WY2[i_right]->data[r][c]>0.0?1:-1) * idist_right > -1) && (r +  (WY2[i_right]->data[r][c]>0.0?1:-1) * idist_right < DEM->nrRows()))
                            {
                                VolI[0]->data[r + (WY2[i_right]->data[r][c]>0.0?1:-1) * 1][c] += (dx/dxi_right) *vol * std::fabs(WY2[i_right]->data[r][c]);
                            }


                        }else
                        {
                           
                           if(do_left)
                           {
                                float QN = q->data[r][c];
                                float AN = A_estI->data[r][c];
                                float AO = AN;
                                float PN = P_estI->data[r][c];
                                SolveManningTrapezoidOS(sl,slope, dxi_left, dx_middle,  N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,10,1.0);
                                q_estI->data[r][c] = std::min(q->data[r][c],QN);
                                A_estI->data[r][c] = AN;
                                P_estI->data[r][c] = PN;

                                h_left += s * dxi_left;
                                h_right += s * dxi_left;
                        
                                float vol = (AN-AO)/(dxi_right_p + dxi_left);
                                
                                dx_middle += dxi_left;   

                                if((c + (WX1[i_left]->data[r][c]>0.0?1:-1) * idist_left > -1) && (c + (WX1[i_left]->data[r][c]>0.0?1:-1) * idist_left < DEM->nrCols()))
                                {
                                    VolI[i_left]->data[r][c + (WX1[i_left]->data[r][c]>0.0?1:-1) * idist_left] += (dx/dxi_left) *vol * std::fabs(WX1[i_left]->data[r][c]);
                                }
                                if((c + (WX2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right > -1) && (c +  (WX2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right < DEM->nrCols()))
                                {
                                    //VolI[i_right_p]->data[r][c + (WX2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r][c]);
                                    //VolI[i_right_p]->data[r][c] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r][c]);
                                }

                                if((r + (WY1[i_left]->data[r][c]>0.0?1:-1) * idist_left > -1) && (r + (WY1[i_left]->data[r][c]>0.0?1:-1) * idist_left < DEM->nrRows()))
                                {
                                    VolI[i_left]->data[r + (WY1[i_left]->data[r][c]>0.0?1:-1) * idist_left][c] += (dx/dxi_left) *vol * std::fabs(WY1[i_left]->data[r][c]);
                                }
                                if((r + (WY2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right > -1) && (r +  (WY2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right < DEM->nrRows()))
                                {
                                    //VolI[i_right_p]->data[r + (WY2[i_right_p]->data[r][c]>0.0?1:-1) * idist_right][c] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r][c]);
                                    //VolI[i_right_p]->data[r][c] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r][c]);
                                }

                                
                                i_left = i_left + 1;    

                           }else{
                                float QN = q->data[r][c];
                                float AN = A_estI->data[r][c];
                                float AO = AN;
                                float PN = P_estI->data[r][c];
                                SolveManningTrapezoidOS(sr,slope, dxi_right, dx_middle,  N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,10,1.0);
                                q_estI->data[r][c] = std::min(q->data[r][c],QN);
                                A_estI->data[r][c] = AN;
                                P_estI->data[r][c] = PN;


                                h_left += s * dxi_right;    
                                h_right += s * dxi_right;                   
                        
                                float vol = (AN-AO)/(dxi_left_p + dxi_right);
                                
                                dx_middle += dxi_right;   

                                if((c + (WX1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left > -1) && (c + (WX1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left < DEM->nrCols()))
                                {
                                    //VolI[i_left_p]->data[r][c + (WX1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left] += (dx/dxi_left_p) * vol * std::fabs(WX1[i_left_p]->data[r][c]);

                                    //VolI[i_left_p]->data[r][c] += (dx/dxi_left_p) * vol * std::fabs(WX1[i_left_p]->data[r][c]);
                                    

                                }
                                if((c + (WX2[i_right]->data[r][c]>0.0?1:-1) * idist_right > -1) && (c +  (WX2[i_right]->data[r][c]>0.0?1:-1) * idist_right < DEM->nrCols()))
                                {
                                    VolI[i_right]->data[r][c + (WX2[i_right]->data[r][c]>0.0?1:-1) * idist_right] += (dx/dxi_right) * vol * std::fabs(WX2[i_right]->data[r][c]);
                                }

                                if((r + (WY1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left > -1) && (r + (WY1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left < DEM->nrRows()))
                                {
                                    //VolI[i_left_p]->data[r + (WY1[i_left_p]->data[r][c]>0.0?1:-1) * idist_left][c] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r][c]);

                                    //VolI[i_left_p]->data[r][c] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r][c]);
                                    
                                }
                                if((r + (WY2[i_right]->data[r][c]>0.0?1:-1) * idist_right > -1) && (r +  (WY2[i_right]->data[r][c]>0.0?1:-1) * idist_right < DEM->nrRows()))
                                {
                                    VolI[i_right]->data[r + (WY2[i_right]->data[r][c]>0.0?1:-1) * idist_right][c] += (dx/dxi_right) * vol * std::fabs(WY2[i_right]->data[r][c]);
                                }


                                i_right = i_right + 1;     

                           }

                        }
                    }
                }
            }
        }

    //now iterate backwards to re-distribute the water 
    for(int i = iters-1; i > 0; i--)
    {
        int idist = 1;
        if(i>0)
        {
            idist = std::pow(3,i-1);
        }

        #pragma omp parallel for collapse(2)
            for (int r = 0; r < DEM->Rows(); r++)
            {
                for(int c = 0; c < DEM->Cols(); c++)
                {
                    //if(!pcr::isMV(DEM->data[r][c])
                    {
                        //get water height
                        float vol = VolI[i]->data[r][c];
                        //rescale

                        //distribut over 9 sub-areas
                        if(r > -1 && r < DEM->Rows())
                        {
                            VolI[i-1]->data[r][c] += vol;
                        }
                        if(r-idist > -1 && r-idist < DEM->Rows())
                        {
                            VolI[i-1]->data[r-idist][c] += vol;
                        }
                        if(r+idist > -1 && r+idist < DEM->Rows())
                        {
                            VolI[i-1]->data[r+idist][c] += vol;
                        }
                        if(c+idist > -1 && c+idist < DEM->Cols())
                        {
                            VolI[i-1]->data[r][c+idist] += vol;
                        }
                        if(c-idist > -1 && c-idist < DEM->Cols())
                        {
                            VolI[i-1]->data[r][c-idist] += vol;
                        }
                        if(r-idist > -1 && r-idist < DEM->Rows() && c+idist > -1 && c+idist < DEM->Cols())
                        {
                            VolI[i-1]->data[r-idist][c + idist] += vol;
                        }
                        if(r+idist > -1 && r+idist < DEM->Rows() && c+idist > -1 && c+idist < DEM->Cols())
                        {
                            VolI[i-1]->data[r+idist][c + idist] += vol;
                        }
                        if(c-idist > -1 && c-idist < DEM->Cols() && r+idist > -1 && r+idist < DEM->Rows())
                        {
                            VolI[i-1]->data[r-idist][c-idist] += vol;
                        }
                        if(c-idist > -1 && c-idist < DEM->Cols() && r+idist > -1 && r+idist < DEM->Rows()) 
                        {
                            VolI[i-1]->data[r+idist][c-idist] += vol;
                        }
                    }
                }
            }
    }

    //delete all the maps we produced
    for(int i = 0; i < iters; i++)
    {
        delete DEM_MAXI[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete DEM_MAXL[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete DEM_MAXR[i];
    }
    for(int i = 0; i < iters; i++)
    {
       delete SR[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete SL[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete DEMAVI[i];
    }

    for(int i = 0; i < iters; i++)
    {
        delete WX1[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete WX2[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete WY1[i];
    }
    for(int i = 0; i < iters; i++)
    {
        delete WY2[i];
    }
    

    for(int i = 1; i < iters; i++)
    {
        delete VolI[i];
    }

    delete q_estI;
    delete P_estI;

    
    delete WidthI;


    return {A_estI,VolI[0]};

}



//backwater: water levels controlled from downstream, for the static cross sections (normal depth on the reach slope).
//Along the river network (cells with at least g_ff_bw_qmin m3/s), from the outlets upstream, the water level of a cell
//follows from the level of its downstream cell; at the sea (a river cell next to the masked sea inside the grid, or with
//-ocean the cells below the ocean level) the level starts from the sea level. Two methods (-backwater):
//Both work on the deviation from the own normal profile of the static model (its levels WL_n before this pass): the
//reference friction slope of a cell is the slope of that profile to its downstream cell, Sn = (WL_n - WL_n,d)/dx, and
//only the extra downstream level dWL_d = WL_d - WL_n,d is carried upstream. Without a downstream control nothing changes,
//whatever the internal profile of the static model is. At a junction with a much larger river (more than 1.5 times the
//discharge) the control is the level of that river itself: dWL_d = WL_d - (WL_n - S0 dx), its height above the own
//normal profile of the tributary continued to the junction (with the own reach slope S0 as the reference there).
// 2 (default) standard step: the energy equation between the cell and its downstream cell, as a deviation from the
//    normal state: E(WL) - E(WL_n) = E_d(WL_d) - E_d(WL_n,d) + dx/2 [(Sf(WL) - Sn) + (Sf_d(WL_d) - Sn_d)], with
//    E = WL + Q^2/(2 g A^2), and the area A and the conveyance K of a cross section of the elevation model perpendicular
//    to the flow (strips of one cell, Manning per strip, the wet strips connected to the river: channel and floodplain
//    together); Sf(WL) = Sn (K(WL_n) / K(WL))^2, so the friction falls as the real section grows (overbank flow). At a
//    junction with a much larger river the levels are equal (no velocity head or friction of the larger river). Solved
//    by bisection on the subcritical branch, only where the downstream level is raised (dWL_d > 1 cm): elsewhere no work.
//    -backwater_drawdown 1 also carries lowered levels (M2, e.g. towards a lower sea); default off.
// 1 simple: WL = WL_n + dWL_d - dx Sn (1 - (h_n / (h_n + dWL_d))^(10/3)) (wide channel power law; only raises).
// 0: off.
//Bounds (realistic, robust): a level never rises more than the downstream raise that causes it (an M1 curve only falls
//off upstream), nor more than g_ff_bw_maxraise (10 m); the effective slope is at least S_in/1000 (about 8 times the
//normal depth) and 1e-7. A junction or the sea is a control only when the bed of the downstream cell is not higher than
//the own bed (+10 cm; the flow path of the filled routing elevation crosses embankments, roads, bridge decks and spikes
//of the original elevation, which must not act as a receiving river or dam) and it is wet (at least 10 cm); its raise is
//at most the depth of the controlling river.
//Result: with SEFF (a copy of the slope map of the cross sections, from the caller) the effective friction slope of every
//river cell whose level changed: the slope at which the static cross section gives that level, S_in (K(WL_n)/K(WL))^2
//(standard step, from the section) or S_in (h_n/h)^(10/3) (simple). The caller runs the cascaded pre-distribution again
//with it, so the backwater water spreads over the floodplain by the same volume and cross-section logic as the normal
//flow (no separate lateral spreading), and limits the change of depth to the largest change of level returned here.
//Without SEFF the river cell depths are changed directly (tests). Returns the largest raise (and with drawdown the
//largest lowering, as the larger of the two) of a river level, 0 when nothing changed. g_ff_bw_lateral_m: the half width
//of the sections of the standard step.
inline int g_ff_backwater = 2;
inline bool g_ff_bw_drawdown = false;
inline float g_ff_bw_qmin = 1.0f;
inline float g_ff_bw_lateral_m = 2000.0f;
inline float g_ff_bw_maxraise = 10.0f;   //(-backwater_maxraise: the largest raise of a river level, m)
inline float FFBackwaterLevels(GeoMapf * Z, GeoMapf * H, GeoMapf * Q, GeoMapf * S0, GeoMapf * N, GeoMapf * GX1, GeoMapf * GX2,
                              GeoMapf * GY1, GeoMapf * GY2, float dx, float sea_level, bool ocean_on, float n_mult = 1.0f,
                              GeoMapf * SEFF = nullptr)
{
    if(g_ff_backwater <= 0 || Z == nullptr || H == nullptr || Q == nullptr || GX1 == nullptr || GX2 == nullptr || GY1 == nullptr || GY2 == nullptr)
    {
        return 0.0f;
    }
    const int rows = Z->nrRows(), cols = Z->nrCols();
    if(H->nrRows() != rows || H->nrCols() != cols || Q->nrRows() != rows || Q->nrCols() != cols)
    {
        return 0.0f;
    }
    if(SEFF != nullptr && (SEFF->nrRows() != rows || SEFF->nrCols() != cols))
    {
        SEFF = nullptr;
    }
    const bool step = g_ff_backwater >= 2;
    const float adx = std::max(1e-3f,std::fabs(dx));
    const double g = 9.81;
    const size_t ncell = (size_t)rows * (size_t)cols;
    auto valid = [&](int r, int c) -> bool
    {
        return r >= 0 && c >= 0 && r < rows && c < cols && !pcr::isMV(Z->data[r][c]) && std::isfinite(Z->data[r][c]);
    };
    auto qat = [&](int r, int c) -> float
    {
        float q = Q->data[r][c];
        return (!pcr::isMV(q) && std::isfinite(q))? std::max(0.0f,q) : 0.0f;
    };
    auto hat = [&](int r, int c) -> float
    {
        float h = H->data[r][c];
        return (!pcr::isMV(h) && std::isfinite(h))? std::max(0.0f,h) : 0.0f;
    };
    auto s0at = [&](int r, int c) -> float
    {
        if(S0 != nullptr && S0->nrRows() == rows && S0->nrCols() == cols && !pcr::isMV(S0->data[r][c]) && std::isfinite(S0->data[r][c])
           && S0->data[r][c] > 0.0f)
        {
            return S0->data[r][c];
        }
        return 1e-4f;
    };
    auto nat = [&](int r, int c) -> float
    {
        if(N != nullptr && N->nrRows() == rows && N->nrCols() == cols && !pcr::isMV(N->data[r][c]) && N->data[r][c] > 0.0f)
        {
            return N->data[r][c] * n_mult;
        }
        return 0.035f * n_mult;
    };
    //(the level of a cell in the static model)
    auto wlat = [&](int r, int c) -> float
    {
        return Z->data[r][c] + hat(r,c);
    };
    //with -ocean: the cells below the ocean level that are connected to the sea through cells below it (flood fill from
    //the edge of the grid and from the masked sea), so polders behind dikes are not filled; their level is at least the sea
    //level (also estuary channels with a bed below sea level)
    std::vector<char> oconn;
    if(ocean_on)
    {
        oconn.assign(ncell,0);
        std::vector<int> stack;
        auto seed = [&](int r, int c)
        {
            if(valid(r,c) && Z->data[r][c] < sea_level)
            {
                size_t j = (size_t)r * cols + c;
                if(!oconn[j]) { oconn[j] = 1; stack.push_back((int)j); }
            }
        };
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                if(!valid(r,c)) continue;
                bool edge = (r == 0 || c == 0 || r == rows - 1 || c == cols - 1);
                if(!edge)
                {
                    edge = !valid(r-1,c) || !valid(r+1,c) || !valid(r,c-1) || !valid(r,c+1);
                }
                if(edge) seed(r,c);
            }
        }
        const int dr4[4] = {-1,1,0,0}, dc4[4] = {0,0,-1,1};
        while(!stack.empty())
        {
            int j = stack.back(); stack.pop_back();
            int r = j / cols, c = j % cols;
            for(int k = 0; k < 4; k++) seed(r + dr4[k],c + dc4[k]);
        }
    }
    auto is_ocean = [&](size_t j) -> bool { return ocean_on && !oconn.empty() && oconn[j]; };
    //downstream cell of every river cell (largest flow fraction)
    std::vector<int> ds(ncell,-3);      //-3: not a river cell, -1: outlet
    std::vector<char> sea(ncell,0);
    #pragma omp parallel for
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(!valid(r,c) || qat(r,c) < g_ff_bw_qmin)
            {
                continue;
            }
            size_t i = (size_t)r * cols + c;
            bool at_sea = false;
            const int dr4[4] = {-1,1,0,0}, dc4[4] = {0,0,-1,1};
            for(int k = 0; k < 4; k++)
            {
                int r2 = r + dr4[k], c2 = c + dc4[k];
                if(r2 >= 0 && c2 >= 0 && r2 < rows && c2 < cols && pcr::isMV(Z->data[r2][c2]))
                {
                    at_sea = true;
                }
            }
            float fx1 = GX1->data[r][c], fx2 = GX2->data[r][c], fy1 = GY1->data[r][c], fy2 = GY2->data[r][c];
            int d = -1;
            if(!(pcr::isMV(fx1) || pcr::isMV(fx2) || pcr::isMV(fy1) || pcr::isMV(fy2)))
            {
                float a1 = std::fabs(fx1), a2 = std::fabs(fx2), a3 = std::fabs(fy1), a4 = std::fabs(fy2);
                float am = std::max(std::max(a1,a2),std::max(a3,a4));
                if(am > 1e-6f)
                {
                    int r2 = r, c2 = c;
                    if(am == a1) c2 = c - 1; else if(am == a2) c2 = c + 1; else if(am == a3) r2 = r - 1; else r2 = r + 1;
                    if(valid(r2,c2))
                    {
                        d = (int)((size_t)r2 * cols + c2);
                    }else if(r2 >= 0 && c2 >= 0 && r2 < rows && c2 < cols)
                    {
                        at_sea = true;
                    }
                }
            }
            ds[i] = d;
            sea[i] = at_sea? 1 : 0;
        }
    }
    //order: the number of steps to the outlet (downstream cells first); a cycle on a flat ends as an outlet
    std::vector<int> depth(ncell,-1);
    std::vector<int> path;
    for(size_t i0 = 0; i0 < ncell; i0++)
    {
        if(ds[i0] == -3 || depth[i0] >= 0)
        {
            continue;
        }
        path.clear();
        size_t i = i0;
        int base = 0;
        while(true)
        {
            if(depth[i] >= 0)
            {
                base = depth[i] + 1;
                break;
            }
            if(depth[i] == -2)
            {
                ds[i] = -1;
                base = 0;
                break;
            }
            depth[i] = -2;
            path.push_back((int)i);
            int d = ds[i];
            if(d < 0 || ds[(size_t)d] == -3)
            {
                base = 0;
                break;
            }
            i = (size_t)d;
        }
        for(int k = (int)path.size() - 1; k >= 0; k--)
        {
            size_t j = (size_t)path[k];
            if(depth[j] == -2)
            {
                depth[j] = base;
                base++;
            }
        }
    }
    std::vector<int> order;
    {
        int maxd = 0;
        for(size_t i = 0; i < ncell; i++) if(ds[i] != -3 && depth[i] >= 0) maxd = std::max(maxd,depth[i]);
        std::vector<int> cnt(maxd + 2,0);
        for(size_t i = 0; i < ncell; i++) if(ds[i] != -3 && depth[i] >= 0) cnt[depth[i] + 1]++;
        for(int k = 1; k < (int)cnt.size(); k++) cnt[k] += cnt[k-1];
        order.assign(cnt.back(),0);
        for(size_t i = 0; i < ncell; i++) if(ds[i] != -3 && depth[i] >= 0) order[cnt[depth[i]]++] = (int)i;
    }
    //normal levels (before any change)
    std::vector<float> wl_n(ncell,0.0f);
    for(size_t k = 0; k < order.size(); k++)
    {
        size_t i = (size_t)order[k];
        int r = (int)(i / cols), c = (int)(i % cols);
        wl_n[i] = wlat(r,c);
    }
    //reference friction slope: the slope of the own normal profile to the downstream cell (the reach slope at an outlet)
    std::vector<float> sn(ncell,0.0f);
    for(size_t k = 0; k < order.size(); k++)
    {
        size_t i = (size_t)order[k];
        int d = ds[i];
        int r = (int)(i / cols), c = (int)(i % cols);
        //(the sea with -ocean: a downstream cell connected to the sea below its level, the control)
        const bool d_sea = d >= 0 && is_ocean((size_t)d) && !is_ocean(i);
        if(d >= 0 && ds[(size_t)d] != -3 && !d_sea && !(qat(d / cols,d % cols) > 1.5f * qat(r,c) + 1.0f))
        {
            sn[i] = std::max(0.0f,(wl_n[i] - wl_n[(size_t)d])/adx);
        }else
        {
            sn[i] = s0at(r,c);
        }
    }
    //cross sections of the standard step: strips of one cell perpendicular to the flow, at most the lateral distance
    //each side, the strips connected to the river below the level (a ridge or levee above it closes the section)
    const int maxside = std::max(1,(int)std::ceil(std::max(adx,g_ff_bw_lateral_m)/adx));
    struct Sec { std::vector<float> z; std::vector<float> n; int ic = 0; };
    auto section = [&](size_t i, Sec & s, float zcap)
    {
        s.z.clear(); s.n.clear();
        int r = (int)(i / cols), c = (int)(i % cols);
        int d = ds[i];
        int pr = 1, pc = 0;     //(flow east/west: the section runs north-south)
        if(d >= 0)
        {
            int r2 = d / cols;
            if(r2 != r) { pr = 0; pc = 1; }
        }
        std::vector<float> left, leftn, right, rightn;
        for(int k = 1; k <= maxside; k++)
        {
            int r2 = r - k * pr, c2 = c - k * pc;
            if(!valid(r2,c2)) break;
            left.push_back(Z->data[r2][c2]); leftn.push_back(nat(r2,c2));
            if(Z->data[r2][c2] > zcap) break;
        }
        for(int k = 1; k <= maxside; k++)
        {
            int r2 = r + k * pr, c2 = c + k * pc;
            if(!valid(r2,c2)) break;
            right.push_back(Z->data[r2][c2]); rightn.push_back(nat(r2,c2));
            if(Z->data[r2][c2] > zcap) break;
        }
        for(int k = (int)left.size() - 1; k >= 0; k--) { s.z.push_back(left[k]); s.n.push_back(leftn[k]); }
        s.ic = (int)s.z.size();
        s.z.push_back(Z->data[r][c]); s.n.push_back(nat(r,c));
        for(size_t k = 0; k < right.size(); k++) { s.z.push_back(right[k]); s.n.push_back(rightn[k]); }
    };
    //area, conveyance and top width at a level (the wet strips connected to the centre)
    auto hydr = [&](const Sec & s, double wl, double & A, double & K, double & T)
    {
        A = 0.0; K = 0.0; T = 0.0;
        auto add = [&](int k) -> bool
        {
            double d = wl - s.z[k];
            if(!(d > 0.0)) return false;
            A += d * adx;
            K += (1.0/std::max(0.005,(double)s.n[k])) * std::pow(d,5.0/3.0) * adx;
            T += adx;
            return true;
        };
        if(!add(s.ic))
        {
            return;
        }
        for(int k = s.ic - 1; k >= 0; k--) if(!add(k)) break;
        for(int k = s.ic + 1; k < (int)s.z.size(); k++) if(!add(k)) break;
    };
    //per cell: the conveyance at the normal level and the area/conveyance at the final level (filled on demand)
    std::vector<float> kn_c(ncell,-1.0f), an_c(ncell,-1.0f), a_c(ncell,-1.0f), k_c(ncell,-1.0f);
    std::vector<float> wl_final(ncell,0.0f);
    for(size_t k = 0; k < order.size(); k++) wl_final[(size_t)order[k]] = wl_n[(size_t)order[k]];
    Sec sec_i, sec_d;
    auto ensure_final = [&](size_t j)
    {
        if(a_c[j] >= 0.0f) return;
        section(j,sec_d,std::max(wl_n[j],wl_final[j]) + 1.0f);
        double A,K,T;
        hydr(sec_d,wl_n[j],A,K,T);
        kn_c[j] = (float)std::max(1e-6,K);
        //(the same area scaling as at the cell itself: the normal velocity at most 3 m/s)
        const double asc = std::max(1.0,(double)qat((int)(j / cols),(int)(j % cols))/(3.0 * std::max(1e-6,A)));
        an_c[j] = (float)std::max(1e-6,A * asc);
        hydr(sec_d,wl_final[j],A,K,T);
        a_c[j] = (float)std::max(1e-6,A * asc);
        k_c[j] = (float)std::max(1e-6,K);
    };
    std::vector<float> wl_raise(ncell,0.0f);
    double max_change = 0.0;
    size_t n_raised = 0, n_lowered = 0, n_sea = 0, n_solved = 0;
    double sum_raise = 0.0;
    for(size_t k = 0; k < order.size(); k++)
    {
        size_t i = (size_t)order[k];
        int r = (int)(i / cols), c = (int)(i % cols);
        float z = Z->data[r][c];
        float wl0 = wl_n[i];
        float wl_new = wl0;
        float s0 = s0at(r,c);
        if((sea[i] || is_ocean(i)) && std::isfinite(sea_level))
        {
            n_sea++;
            wl_new = (g_ff_bw_drawdown && !is_ocean(i))? std::max(z + 0.01f,sea_level) : std::max(wl0,sea_level);
        }
        bool have_sec = false;
        double kn_i = 0.0;
        float dwl_cap = 0.0f;   //(the raise of the downstream control: the upper bound of the raise here)
        int d = ds[i];
        //(the sea with -ocean: the downstream cell is connected to the sea below its level, also when it is not a river cell)
        const bool d_sea_any = d >= 0 && is_ocean((size_t)d) && !is_ocean(i);
        if(d >= 0 && (ds[(size_t)d] != -3 || d_sea_any))
        {
            int r2 = d / cols, c2 = d % cols;
            size_t dd = (size_t)d;
            float wl_d = (ds[dd] != -3)? wl_final[dd] : wlat(r2,c2);
            //(a junction with a much larger river, or the sea with -ocean: its level above the own normal profile of the cell
            //continued to the junction / coast is the control)
            const bool d_sea = d_sea_any;
            if(d_sea)
            {
                wl_d = std::max(wl_d,sea_level);
            }
            //(a valid control: the downstream bed not higher than the own bed and the downstream cell wet; else the cell
            //is an embankment, road, bridge deck or spike that the filled routing passes)
            const float zd = Z->data[r2][c2];
            const float hd = std::max(0.0f,wl_d - zd);
            const bool control_ok = (zd <= z + 0.1f) && (hd >= 0.1f || d_sea);
            const bool junction = d_sea || qat(r2,c2) > 1.5f * qat(r,c) + 1.0f;
            float dwl_d = junction? wl_d - (wl0 - sn[i] * adx) : wl_d - wl_n[dd];
            if(junction)
            {
                //(not a valid control: no backwater from it; else at most the depth of the controlling river)
                dwl_d = control_ok? std::min(dwl_d,d_sea? dwl_d : hd) : 0.0f;
            }
            dwl_d = std::min(dwl_d,g_ff_bw_maxraise);
            //(only where the downstream level is raised, or lowered with drawdown: elsewhere no work)
            bool active = dwl_d > 0.01f || (g_ff_bw_drawdown && dwl_d < -0.01f);
            dwl_cap = std::max(0.0f,dwl_d);
            if(active && step)
            {
                n_solved++;
                float q = qat(r,c), qd = qat(r2,c2);
                ensure_final(dd);
                float zcap = std::max(wl0,wl_d) + 5.0f + sn[i] * adx;
                section(i,sec_i,zcap);
                double An,Kn,Tn;
                hydr(sec_i,wl0,An,Kn,Tn);
                An = std::max(1e-6,An);
                Kn = std::max(1e-6,Kn);
                //(the transect of the DEM need not carry the discharge (a coarse or carved bed, a section of a few cells
                //for thousands of m3/s): its area is scaled so the normal velocity is at most 3 m/s, else the velocity
                //head becomes meters and the bisection runs into the supercritical branch, raising every cell upstream)
                const double ascale = std::max(1.0,(double)q/(3.0 * An));
                An *= ascale;
                have_sec = true;
                kn_i = Kn;
                const double sni = sn[i];
                const double En = wl0 + (double)q * q/(2.0 * g * An * An);
                //(downstream: the change of its energy and of its friction from the normal state)
                double dEd, dSfd;
                if(junction)
                {
                    //(a junction with a much larger river: equal levels, without its velocity head and friction)
                    dEd = dwl_d;
                    dSfd = 0.0;
                }else
                {
                    double Ed = wl_d + (double)qd * qd/(2.0 * g * (double)a_c[dd] * a_c[dd]);
                    double Edn = wl_n[dd] + (double)qd * qd/(2.0 * g * (double)an_c[dd] * an_c[dd]);
                    dEd = Ed - Edn;
                    double kr = (double)kn_c[dd]/std::max(1e-6,(double)k_c[dd]);
                    dSfd = (double)sn[dd] * (kr * kr - 1.0);
                }
                auto f = [&](double wl, double & fr) -> double
                {
                    double A,K,T;
                    hydr(sec_i,wl,A,K,T);
                    A = std::max(1e-6,A * ascale); K = std::max(1e-9,K); T = std::max((double)adx,T);
                    double sf = sni * (Kn/K) * (Kn/K);
                    fr = (double)q/A * std::sqrt(T/(g * A));
                    double E = wl + (double)q * q/(2.0 * g * A * A);
                    return (E - En) - dEd - 0.5 * adx * ((sf - sni) + dSfd);
                };
                double lo = std::max((double)z + 0.01,(double)wl0 + std::min(0.0,(double)dwl_d) - 2.0);
                //(upper bound: the raise of the downstream control, which only decays upstream)
                double hi = (double)wl0 + std::max(0.0,(double)dwl_d);
                double frl, frh;
                double flo = f(lo,frl), fhi = f(hi,frh);
                //(no subcritical root below the bound: the simple decay of the raise instead of keeping it in full)
                double hn_s = std::max(0.01,(double)(wl0 - z));
                double dd_s = std::max(0.0,(double)dwl_d);
                double wl_s = wl0 + dd_s - adx * sn[i] * (1.0 - std::pow(hn_s/(hn_s + dd_s),10.0/3.0));
                if(fhi > 0.0 && frh < 1.0)
                {
                    if(flo >= 0.0 && frl < 1.0)
                    {
                        wl_s = lo;
                    }else
                    {
                        for(int it = 0; it < 40 && hi - lo > 0.002; it++)
                        {
                            double mid = 0.5 * (lo + hi);
                            double frm;
                            double fm = f(mid,frm);
                            //(the subcritical branch: a root below critical flow moves the bracket up)
                            if(fm > 0.0 && frm < 1.0) hi = mid; else lo = mid;
                        }
                        wl_s = 0.5 * (lo + hi);
                    }
                }
                //(drawdown: the solution may lie below the normal level; at the sea not below the sea level)
                wl_new = g_ff_bw_drawdown? std::max(sea[i]? wl_new : -1e30f,(float)wl_s) : std::max(wl_new,std::max(wl0,(float)wl_s));
            }else if(active && !step && dwl_d > 0.0f)
            {
                double hn = std::max(0.01,(double)(wl0 - z));
                double phi = std::pow(hn/(hn + (double)dwl_d),10.0/3.0);
                wl_new = std::max(wl_new,(float)(wl0 + dwl_d - adx * sn[i] * (1.0 - phi)));
            }
        }
        //(bound: never more than the raise of the downstream control; at the sea the sea level is the control)
        //(the raise of a subcritical backwater curve only decays upstream: no growth from cell to cell, which over
        //thousands of cells added up to hundreds of meters)
        if(!sea[i] && !is_ocean(i) && wl_new > wl0 + dwl_cap)
        {
            wl_new = wl0 + dwl_cap;
        }
        if(wl_new > wl0 + g_ff_bw_maxraise)
        {
            wl_new = wl0 + g_ff_bw_maxraise;
        }
        wl_final[i] = wl_new;
        if(std::fabs(wl_new - wl0) > 0.005f)
        {
            if(wl_new > wl0)
            {
                wl_raise[i] = wl_new - wl0;
                n_raised++;
                sum_raise += wl_new - wl0;
                max_change = std::max(max_change,(double)(wl_new - wl0));
            }else
            {
                n_lowered++;
                max_change = std::max(max_change,(double)(wl0 - wl_new));
            }
            if(SEFF != nullptr)
            {
                //(the effective friction slope that gives this level in the static cross section)
                double ratio;
                if(have_sec)
                {
                    double A,K,T;
                    hydr(sec_i,wl_new,A,K,T);
                    double kr = kn_i/std::max(1e-9,K);
                    ratio = kr * kr;
                }else
                {
                    double hn = std::max(0.01,(double)(wl0 - z));
                    double h = std::max(0.01,(double)(wl_new - z));
                    ratio = std::pow(hn/h,10.0/3.0);
                }
                ratio = std::max(1e-3,std::min(1000.0,ratio));
                SEFF->data[r][c] = (float)std::max(1e-7,std::min(1.0,(double)s0at(r,c) * ratio));
            }else
            {
                H->data[r][c] = std::max(0.0f,wl_new - z);
            }
        }
    }
    FF::coutI << "Backwater (" << (step? "standard step" : "simple") << "): " << n_raised << " river cells raised (mean "
             << (n_raised > 0? sum_raise/n_raised : 0.0) << " m), " << n_lowered << " lowered, " << n_solved
             << " step solutions, " << n_sea << " at the sea (level " << sea_level << " m), largest change " << max_change
             << " m" << (SEFF != nullptr? "; effective slopes for the pre-distribution" : "") << std::endl;
    return (float)max_change;
}

//reach slope along the flow path, for the conveyance of the cross sections. The path follows the largest flow fraction of
//the routing (GradX1/X2/Y1/Y2, from the filled elevation) downstream of every cell, and stops at the edge, at a missing
//value, or where it joins a much larger flow (more than 3 times the discharge of the cell + 1 m3/s): floodplain cells and
//side streams get the slope of their own path towards the river, river cells the slope along the river.
//For streams and rivers (from 1 m3/s) the heights along the path come from the original (unfilled) elevation (DEMH, the
//water surface: without the channel cut and the carved bed; the routing elevation DEMR if not given), for smaller flows
//from the routing elevation as before (the original heights over their short reach are noise: too steep slopes and too
//shallow water on the floodplain):
//the filled routing elevation is a staircase on lowland rivers (long stretches with the fill gradient of about 1e-5 behind
//every bump in the elevation data, then a drop), so the drop over a reach on it was mostly zero, and 60-95% of the main
//river cells got the minimum slope of 1e-5 (2 - 2.7 times too deep water). The slope is the least squares fit of the
//height against the distance along the path (the standard estimate of a river slope from noisy elevation data); where
//that is not positive, the drop of the routing elevation over the path.
//The reach is 10 times the width of the river (hydraulic geometry, width = 2.5 q^0.5) up to 1 m3/s, rising to 100 times
//at 100 m3/s and more, at least 3 cells, at most 20 km and 2000 cells: small flows a short, local reach (as before, cheap),
//rivers 2.5 - 20 km. Streams and rivers (from 1 m3/s) continue beyond it until the path has dropped at least 2 m (at most
//20 km), so the drop is well above the noise of the elevation (metres) also on flat lowland streams. Missing value where no reach
//can be followed (pits, the edge): the cross-section then estimates its own slope. Range 1e-5 to 1.
inline GeoMapf * FFReachSlope(GeoMapf * DEMR, GeoMapf * GX1, GeoMapf * GX2, GeoMapf * GY1, GeoMapf * GY2, GeoMapf * Q, float dx, GeoMapf * DEMH = nullptr)
{
    if(DEMR == nullptr || GX1 == nullptr || GX2 == nullptr || GY1 == nullptr || GY2 == nullptr)
    {
        return nullptr;
    }
    GeoMapf * out = DEMR->GetCopy0();
    const int rows = DEMR->nrRows();
    const int cols = DEMR->nrCols();
    if(DEMH != nullptr && (DEMH->nrRows() != rows || DEMH->nrCols() != cols))
    {
        DEMH = nullptr;
    }
    const float adx = std::max(1e-3f,std::fabs(dx));
    auto height = [&](int r, int c) -> float
    {
        if(DEMH != nullptr)
        {
            float z = DEMH->data[r][c];
            if(!pcr::isMV(z) && std::isfinite(z))
            {
                return z;
            }
        }
        return DEMR->data[r][c];
    };
    #pragma omp parallel for schedule(monotonic:dynamic,4)
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float z0r = DEMR->data[r][c];
            if(pcr::isMV(z0r))
            {
                pcr::setMV(out->data[r][c]);
                continue;
            }
            float q = 0.0f;
            if(Q != nullptr && r < Q->nrRows() && c < Q->nrCols() && !pcr::isMV(Q->data[r][c]) && std::isfinite(Q->data[r][c]))
            {
                q = std::max(0.0f,Q->data[r][c]);
            }
            float width = 2.5f * std::sqrt(q);
            if(!(q >= g_ff_reach_qnew))
            {
                //the former reach slope: the drop of the routing elevation over 10 river widths (at least 3 cells, at
                //most 2 km), minimum 1e-5
                const float reach0 = std::min(2000.0f,std::max(3.0f * adx,10.0f * width));
                const int nmax0 = std::min(2000,(int)std::ceil(reach0/adx));
                int rr = r, cc = c;
                float len = 0.0f;
                float zend = z0r;
                for(int k = 0; k < nmax0; k++)
                {
                    float fx1 = GX1->data[rr][cc], fx2 = GX2->data[rr][cc], fy1 = GY1->data[rr][cc], fy2 = GY2->data[rr][cc];
                    if(pcr::isMV(fx1) || pcr::isMV(fx2) || pcr::isMV(fy1) || pcr::isMV(fy2))
                    {
                        break;
                    }
                    float a1 = std::fabs(fx1), a2 = std::fabs(fx2), a3 = std::fabs(fy1), a4 = std::fabs(fy2);
                    float am = std::max(std::max(a1,a2),std::max(a3,a4));
                    if(!(am > 1e-6f))
                    {
                        break;
                    }
                    int r2 = rr, c2 = cc;
                    if(am == a1) c2 = cc - 1; else if(am == a2) c2 = cc + 1; else if(am == a3) r2 = rr - 1; else r2 = rr + 1;
                    if(r2 < 0 || c2 < 0 || r2 >= rows || c2 >= cols || pcr::isMV(DEMR->data[r2][c2]))
                    {
                        break;
                    }
                    if(Q != nullptr && k > 0)
                    {
                        float q2 = Q->data[r2][c2];
                        if(!pcr::isMV(q2) && std::isfinite(q2) && q2 > 3.0f * q + 1.0f)
                        {
                            break;
                        }
                    }
                    rr = r2;
                    cc = c2;
                    len += adx;
                    zend = DEMR->data[rr][cc];
                }
                if(len > 0.0f && std::isfinite(z0r - zend))
                {
                    out->data[r][c] = std::max(1e-5f,std::min(1.0f,(z0r - zend)/len));
                }else
                {
                    pcr::setMV(out->data[r][c]);
                }
                continue;
            }
            //(reach in river widths: 10 up to 1 m3/s, as before, rising to 100 at 100 m3/s and more: only streams and rivers
            //get the long reach, the many small flow cells stay local and cheap)
            float wmult = 10.0f + 90.0f * std::clamp(std::log10(std::max(1.0f,q)) * 0.5f,0.0f,1.0f);
            float reach = std::min(20000.0f,std::max(3.0f * adx,wmult * width));
            int nmax = std::min(2000,(int)std::ceil(reach/adx));
            const bool use_h = (DEMH != nullptr) && q >= 1.0f;
            //(streams and rivers: beyond that reach the path continues until it has dropped at least 2 m on the routing
            //elevation, at most 20 km: then the drop is well above the noise of the elevation (metres), also on flat
            //lowland streams; steep streams stop at the first reach)
            const int nmax_ext = use_h? std::max(nmax,std::min(2000,(int)std::ceil(20000.0f/adx))) : nmax;
            int rr = r, cc = c;
            float len = 0.0f;
            float zendr = z0r;
            //least squares sums of the height against the distance along the path (double: long reaches, large heights)
            double z0 = use_h? height(r,c) : z0r;
            double sn = 1.0, ss = 0.0, sz = 0.0, sss = 0.0, ssz = 0.0;
            for(int k = 0; k < nmax_ext; k++)
            {
                if(k >= nmax && (z0r - zendr) >= 2.0f)
                {
                    break;
                }
                float fx1 = GX1->data[rr][cc], fx2 = GX2->data[rr][cc], fy1 = GY1->data[rr][cc], fy2 = GY2->data[rr][cc];
                if(pcr::isMV(fx1) || pcr::isMV(fx2) || pcr::isMV(fy1) || pcr::isMV(fy2))
                {
                    break;
                }
                float a1 = std::fabs(fx1), a2 = std::fabs(fx2), a3 = std::fabs(fy1), a4 = std::fabs(fy2);
                float am = std::max(std::max(a1,a2),std::max(a3,a4));
                if(!(am > 1e-6f))
                {
                    break;
                }
                int r2 = rr, c2 = cc;
                if(am == a1) c2 = cc - 1; else if(am == a2) c2 = cc + 1; else if(am == a3) r2 = rr - 1; else r2 = rr + 1;
                if(r2 < 0 || c2 < 0 || r2 >= rows || c2 >= cols || pcr::isMV(DEMR->data[r2][c2]))
                {
                    break;
                }
                //stop where the path joins a much larger flow (a floodplain cell or side stream reaching the river)
                if(Q != nullptr && k > 0)
                {
                    float q2 = Q->data[r2][c2];
                    if(!pcr::isMV(q2) && std::isfinite(q2) && q2 > 3.0f * q + 1.0f)
                    {
                        break;
                    }
                }
                rr = r2;
                cc = c2;
                len += adx;
                zendr = DEMR->data[rr][cc];
                double zh = (double)(use_h? height(rr,cc) : DEMR->data[rr][cc]) - z0;
                sn += 1.0;
                ss += len;
                sz += zh;
                sss += (double)(len) * (double)(len);
                ssz += (double)(len) * zh;
            }
            if(len > 0.0f && std::isfinite(z0r - zendr))
            {
                double s_fit = 0.0;
                double den = sn * sss - ss * ss;
                if(sn >= 3.0 && den > 0.0)
                {
                    s_fit = -(sn * ssz - ss * sz)/den;
                }else
                {
                    s_fit = -(sz/std::max(1.0,sn - 1.0))/std::max(1e-3,(double)(len));
                }
                double s_route = (z0r - zendr)/len;
                double s = (std::isfinite(s_fit) && s_fit > 0.0)? s_fit : s_route;
                out->data[r][c] = (float)(std::max(1e-5,std::min(1.0,s)));
            }else
            {
                pcr::setMV(out->data[r][c]);
            }
        }
    }
    return out;
}

//---------------------------------------------------------------------------------------------------------------------------
//Slope of the large rivers (-slopemin_da, default 1000 km2; 0: off). The reach slope above comes from the water surface of
//the elevation model, but over a reservoir, a hydro-flattened lidar river or a lake that surface is still water: nearly
//flat (1e-5 - 5e-5), while the flood flows with a much larger energy slope. With the minimum slope the water of a large
//river is then 2 - 3 times too deep (13 m instead of 6 m over a 4 km wide floodplain for 9000 m3/s), and the result
//depends on whether the elevation data has a flattened water surface or a noisy one. For river cells (>= 1 m3/s) with a
//drainage area of at least g_ff_slopemin_da km2:
// 1. the slope of the valley floor (a smoothed local minimum of the original terrain beside the river over about 500 m,
//    without the river cells, so not the still water surface and not bridges or levees) fitted by least squares along the flow path over 100 river widths
//    (hydraulic geometry), 5 - 20 km, the same path as the reach slope;
// 2. at least S_min = g_ff_slopemin_c * A^-g_ff_slopemin_e (A in km2; 0.0035 A^-0.35: 3e-4 at 1000 km2, 1e-4 at 22000 km2,
//    3e-5 at 1e6 km2, the order of the slopes of large lowland rivers).
//The slope of the cell becomes max(S_min, valley slope) (the reach slope where no valley slope can be fitted).
inline float g_ff_slopemin_da = 1000.0f;
inline float g_ff_slopemin_c = 0.0035f;
inline float g_ff_slopemin_e = 0.35f;
inline float FFRiverSlopeMin(double da_km2)
{
    if(!(da_km2 > 0.0)) return 0.0f;
    return (float)(g_ff_slopemin_c * std::pow(da_km2,-(double)g_ff_slopemin_e));
}
inline std::string FFLargeRiverSlope(GeoMapf * S, const std::vector<float> & DAkm2, GeoMapf * ZV, GeoMapf * GX1, GeoMapf * GX2,
                                     GeoMapf * GY1, GeoMapf * GY2, GeoMapf * Q, float dx)
{
    if(S == nullptr || ZV == nullptr || GX1 == nullptr || GX2 == nullptr || GY1 == nullptr || GY2 == nullptr || Q == nullptr) return "";
    const int R = S->nrRows(), C = S->nrCols();
    const size_t N = (size_t)R * C;
    if(ZV->nrRows() != R || ZV->nrCols() != C || Q->nrRows() != R || Q->nrCols() != C || DAkm2.size() != N || !(g_ff_slopemin_da > 0.0f)) return "";
    const float adx = std::max(1e-3f,std::fabs(dx));
    std::vector<char> big(N,0);
    size_t nbig = 0;
    for(size_t i = 0; i < N; i++)
    {
        float q = Q->data[i / C][i % C];
        if(pcr::isMV(q) || !(q >= 1.0f) || pcr::isMV(S->data[i / C][i % C])) continue;
        if(DAkm2[i] >= g_ff_slopemin_da) { big[i] = 1; nbig++; }
    }
    if(nbig == 0) return "";
    //(the valley floor beside the river: the minimum over a square of about 500 m of the terrain without the river cells
    //(their water surface is what is not trusted), then its mean over the same square)
    const int h = std::max(1,(int)std::lround(250.0f/adx));
    std::vector<float> z(N), t(N), vf(N);
    for(size_t i = 0; i < N; i++)
    {
        float v = ZV->data[i / C][i % C];
        float q = Q->data[i / C][i % C];
        bool riv = !pcr::isMV(q) && q >= 1.0f;
        z[i] = (riv || pcr::isMV(v) || !std::isfinite(v))? std::numeric_limits<float>::infinity() : v;
    }
    #pragma omp parallel for schedule(static)
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            float m = std::numeric_limits<float>::infinity();
            for(int k = std::max(0,c - h); k <= std::min(C - 1,c + h); k++) m = std::min(m,z[(size_t)r * C + k]);
            t[(size_t)r * C + c] = m;
        }
    }
    #pragma omp parallel for schedule(static)
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            float m = std::numeric_limits<float>::infinity();
            for(int k = std::max(0,r - h); k <= std::min(R - 1,r + h); k++) m = std::min(m,t[(size_t)k * C + c]);
            vf[(size_t)r * C + c] = m;
        }
    }
    //(mean over the square with prefix sums, finite values only)
    {
        std::vector<double> ps((size_t)(R + 1) * (C + 1),0.0), pn((size_t)(R + 1) * (C + 1),0.0);
        for(int r = 0; r < R; r++)
        {
            double rs = 0.0, rn = 0.0;
            for(int c = 0; c < C; c++)
            {
                float v = vf[(size_t)r * C + c];
                if(std::isfinite(v)) { rs += v; rn += 1.0; }
                ps[(size_t)(r + 1) * (C + 1) + c + 1] = ps[(size_t)r * (C + 1) + c + 1] + rs;
                pn[(size_t)(r + 1) * (C + 1) + c + 1] = pn[(size_t)r * (C + 1) + c + 1] + rn;
            }
        }
        for(int r = 0; r < R; r++)
        {
            for(int c = 0; c < C; c++)
            {
                int r0 = std::max(0,r - h), r1 = std::min(R,r + h + 1), c0 = std::max(0,c - h), c1 = std::min(C,c + h + 1);
                auto box = [&](const std::vector<double> & a){ return a[(size_t)r1 * (C + 1) + c1] - a[(size_t)r0 * (C + 1) + c1] - a[(size_t)r1 * (C + 1) + c0] + a[(size_t)r0 * (C + 1) + c0]; };
                double n = box(pn);
                t[(size_t)r * C + c] = n > 0.0? (float)(box(ps)/n) : std::numeric_limits<float>::infinity();
            }
        }
        vf.swap(t);
    }
    std::vector<float> snew(N,-1.0f);
    #pragma omp parallel for schedule(monotonic:dynamic,64)
    for(int ii = 0; ii < (int)N; ii++)
    {
        const size_t i = (size_t)ii;
        if(!big[i]) continue;
        const int r = (int)(i / C), c = (int)(i % C);
        const float q = Q->data[r][c];
        const float width = 2.5f * std::sqrt(std::max(0.0f,q));
        const float reach = std::clamp(100.0f * width,5000.0f,20000.0f);
        const int nmax = std::min(4000,(int)std::ceil(reach/adx));
        //(least squares of the valley floor against the distance along the path; cells without a floor value (wide
        //water) are passed but not fitted)
        double sn = 0.0, ss = 0.0, sz = 0.0, sss = 0.0, ssz = 0.0;
        if(std::isfinite(vf[i])) { sn = 1.0; }
        double z0 = std::isfinite(vf[i])? (double)vf[i] : std::numeric_limits<double>::quiet_NaN();
        float len = 0.0f, lfit0 = -1.0f, lfit1 = -1.0f;
        if(std::isfinite(vf[i])) lfit0 = 0.0f;
        int rr = r, cc = c;
        {
            for(int k = 0; k < nmax; k++)
            {
                float fx1 = GX1->data[rr][cc], fx2 = GX2->data[rr][cc], fy1 = GY1->data[rr][cc], fy2 = GY2->data[rr][cc];
                if(pcr::isMV(fx1) || pcr::isMV(fx2) || pcr::isMV(fy1) || pcr::isMV(fy2)) break;
                float a1 = std::fabs(fx1), a2 = std::fabs(fx2), a3 = std::fabs(fy1), a4 = std::fabs(fy2);
                float am = std::max(std::max(a1,a2),std::max(a3,a4));
                if(!(am > 1e-6f)) break;
                int r2 = rr, c2 = cc;
                if(am == a1) c2 = cc - 1; else if(am == a2) c2 = cc + 1; else if(am == a3) r2 = rr - 1; else r2 = rr + 1;
                if(r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) break;
                float zv = vf[(size_t)r2 * C + c2];
                rr = r2; cc = c2;
                len += adx;
                if(!std::isfinite(zv)) continue;
                if(!std::isfinite(z0)) z0 = zv;
                if(lfit0 < 0.0f) lfit0 = len;
                lfit1 = len;
                double zh = (double)zv - z0;
                sn += 1.0; ss += len; sz += zh; sss += (double)len * len; ssz += (double)len * zh;
            }
        }
        double sv = -1.0;
        double den = sn * sss - ss * ss;
        //(a fit over at least 2 km of valley floor)
        if(lfit0 >= 0.0f && lfit1 - lfit0 >= 2000.0f && sn >= 3.0 && den > 0.0) sv = -(sn * ssz - ss * sz)/den;
        float sold = S->data[r][c];
        double sest = (std::isfinite(sv) && sv > 0.0)? sv : (double)sold;
        double smin = FFRiverSlopeMin(DAkm2[i]);
        snew[i] = (float)std::clamp(std::max(smin,sest),1e-5,1.0);
    }
    std::vector<float> so, sn2;
    size_t nraise = 0, nlower = 0;
    for(size_t i = 0; i < N; i++)
    {
        if(!(snew[i] > 0.0f)) continue;
        float & sc = S->data[i / C][i % C];
        so.push_back(sc); sn2.push_back(snew[i]);
        if(snew[i] > sc * 1.01f) nraise++; else if(snew[i] < sc * 0.99f) nlower++;
        sc = snew[i];
    }
    auto med = [](std::vector<float> & v) -> float { if(v.empty()) return 0.0f; std::nth_element(v.begin(),v.begin() + (long)(v.size()/2),v.end()); return v[v.size()/2]; };
    char buf[400];
    float mo = med(so), mn = med(sn2);
    std::snprintf(buf,sizeof(buf),"Slope of the large rivers (>= %.0f km2, -slopemin_da): %zu river cells, median slope %.2e -> %.2e (valley floor over 5 - 20 km, at least %.4f A^-%.2f); %zu raised, %zu lowered",
                  (double)g_ff_slopemin_da,so.size(),(double)mo,(double)mn,(double)g_ff_slopemin_c,(double)g_ff_slopemin_e,nraise,nlower);
    return std::string(buf);
}

//---------------------------------------------------------------------------------------------------------------------------
//Flow length of the four-direction routing (-flowlen, default on). The routing moves water only along the grid axes, so a
//river at an angle theta to the grid runs through a staircase of cells: per true length L it passes L (|cos| + |sin|)/dx
//cells (at 45 degrees two steps of dx for a true distance of sqrt(2) dx). The pre-distribution stores in every river cell
//the volume of its cross section over the cell length dx, so a diagonal river held up to sqrt(2) times too much water,
//depending on the orientation of the grid. Each river cell represents only dx/(|cos| + |sin|) of true river length: the
//volumes are scaled by that factor, with the direction of the river from the routing averaged (weighted by the
//discharge) over a window of +-g_ff_flowlen_radius cells, so the staircase gives the mean direction of the river.
//---------------------------------------------------------------------------------------------------------------------------
inline int g_ff_flowlen = 1;
inline int g_ff_flowlen_radius = 4;
inline GeoMapf * g_ff_flowlen_fac = nullptr;   //(set around the pre-distribution, see fastflood.h)

inline GeoMapf * FFFlowLengthFactor(GeoMapf * GX1, GeoMapf * GX2, GeoMapf * GY1, GeoMapf * GY2, GeoMapf * Q)
{
    if(GX1 == nullptr || GX2 == nullptr || GY1 == nullptr || GY2 == nullptr || Q == nullptr) return nullptr;
    const int R = Q->nrRows(), C = Q->nrCols();
    for(GeoMapf * m : {GX1,GX2,GY1,GY2})
    {
        if(m->nrRows() != R || m->nrCols() != C) return nullptr;
    }
    const int k = std::max(1,g_ff_flowlen_radius);
    const size_t N = (size_t)R * C;
    //(the discharge-weighted flow vector per cell, then a box sum (separable, linear))
    std::vector<double> sx(N,0.0), sy(N,0.0), tx(N,0.0), ty(N,0.0);
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            float x1 = GX1->data[r][c], x2 = GX2->data[r][c], y1 = GY1->data[r][c], y2 = GY2->data[r][c], q = Q->data[r][c];
            if(pcr::isMV(x1) || pcr::isMV(x2) || pcr::isMV(y1) || pcr::isMV(y2) || pcr::isMV(q) || !std::isfinite(q) || !(q > 0.0f)) continue;
            size_t i = (size_t)r * C + c;
            sx[i] = (double)q * ((double)std::max(0.0f,x2) - (double)std::max(0.0f,-x1));
            sy[i] = (double)q * ((double)std::max(0.0f,y2) - (double)std::max(0.0f,-y1));
        }
    }
    for(int r = 0; r < R; r++)
    {
        double ax = 0.0, ay = 0.0;
        for(int c = -k; c < C; c++)
        {
            int ca = c + k, cr = c - k - 1;
            if(ca < C) { ax += sx[(size_t)r * C + ca]; ay += sy[(size_t)r * C + ca]; }
            if(cr >= 0) { ax -= sx[(size_t)r * C + cr]; ay -= sy[(size_t)r * C + cr]; }
            if(c >= 0) { tx[(size_t)r * C + c] = ax; ty[(size_t)r * C + c] = ay; }
        }
    }
    std::fill(sx.begin(),sx.end(),0.0);
    std::fill(sy.begin(),sy.end(),0.0);
    for(int c = 0; c < C; c++)
    {
        double ax = 0.0, ay = 0.0;
        for(int r = -k; r < R; r++)
        {
            int ra = r + k, rr = r - k - 1;
            if(ra < R) { ax += tx[(size_t)ra * C + c]; ay += ty[(size_t)ra * C + c]; }
            if(rr >= 0) { ax -= tx[(size_t)rr * C + c]; ay -= ty[(size_t)rr * C + c]; }
            if(r >= 0) { sx[(size_t)r * C + c] = ax; sy[(size_t)r * C + c] = ay; }
        }
    }
    GeoMapf * F = Q->GetCopy0();
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            size_t i = (size_t)r * C + c;
            double ax = std::fabs(sx[i]), ay = std::fabs(sy[i]);
            double f = 1.0;
            if(ax + ay > 0.0)
            {
                f = std::sqrt(ax * ax + ay * ay)/(ax + ay);
            }
            F->data[r][c] = (float)std::max(0.7071,std::min(1.0,f));
        }
    }
    return F;
}

//---------------------------------------------------------------------------------------------------------------------------
//Water-level pre-distribution of the rivers. -predist 3 (default): the blend below; 2: the levels for the rivers and the
//cascade for the other flow; 1: the cascaded cross sections for all flow (former).
//The cascade spreads the volume of each cross section sideways in steps along the grid axes from the routing cell, which
//makes the flood extent depend on the orientation of the grid and on which cell the routing took. Here the rivers
//(discharge >= g_ff_predist_qmin) get a water level instead, which is spread over the terrain:
// 1. per river cell a cross section perpendicular to the river direction (the routing direction averaged over +-4 cells,
//    weighted by the discharge), sampled from the elevation with bilinear interpolation (every cell for 20 cells, then
//    every 2, 4, 8, 16 cells, the highest point between the samples kept for the connection); only the wet part
//    connected to the river counts. The water level that carries the discharge (Manning per strip, minus what the 1D
//    channel carries) by bisection. Every other cell along the river (the four-direction staircase alternates the
//    parity of row + column) takes the level of its downstream neighbour plus the slope over the true length.
// 2. backwater (-backwater) on these river levels, then a running median along the main stem (about 1.5 widths) and
//    never rising downstream.
//Which flow gets a water level: the rivers and streams, not the flow over streets and fields (see FFLevelRiverCells).
// 3. spreading: from all river cells at once, highest level first (a priority queue). A step to a neighbour (8
//    directions, true distances; diagonal only where one of the cells beside it is wet) lowers the level by the river
//    slope times the downstream part of the step; sideways and upstream it stays. A cell is wet when its elevation is
//    below the level that reaches it and it keeps the highest one: no assignment to the nearest river, so at confluences
//    and between streams the highest water surface wins, and barriers in the terrain (also those of the user) hold.
//    The spreading of a river cell stops at max(1 km, 4 wet widths), at most 20 km; for small streams the 1 km shrinks
//    with the drainage area (see FFLevelSpreadLimit).
// 4. volume check: the water within 5 x 5 blocks of 32 x 32 cells against the volume of the cross sections of the river
//    cells there times their true river length (a river over parallel cells: each cell its share of the discharge);
//    above 1.5 times the depths of the middle block are scaled down (blocks without river cells nearby are kept).
//The small flow (below the threshold) keeps the cascade (fastflood.h: the cascade on that flow only, the larger depth
//of the two per cell).
//Blend (-predist 3, default): a level is the right answer close to a river (water finds its level, backwater), but far
//from it every enclosed low spot of the terrain (courtyards, low blocks, meadows behind a dike opening) fills to the full
//river level with sharp edges, where the cascade gives a gradual fringe. So the cascade runs on all flow and the depth is
//w H_level + (1 - w) H_cascade, with w from the distance over which the level spread to the cell (FFLevelBlendWeight).
//---------------------------------------------------------------------------------------------------------------------------
inline int g_ff_predist = 3;
//steady-state compensation (fastflood.h): the velocity of the contributing area is taken at a reference runoff rate
//(mm/h) instead of the event's own runoff, V_ref = V (R_ref / R_up)^vexp with R_up the mean runoff rate upstream of the
//cell. With the event velocity the contributing fraction grew with the event size, and the peaks grew too steeply with
//the return period (fit on ~1200 CAMELS and HydroBASINS catchments: R_ref 19 mm/h). 0 = the event velocity (former).
//vexp follows the velocity law of the compensation (V ~ Q^0.25)
inline float g_ff_sscomp_rref = 19.1f;
//pre-calibration Manning multiplier of the rivers (-precalib, calib_pre_1_17_man) on the model grid, for the roughness of
//the 1D channels (fastflood.h); nullptr: none
inline GeoMapf * g_ff_precalib_man = nullptr;
inline float g_ff_sscomp_vexp = 0.25f;
inline float g_ff_predist_qmin = 1.0f;

//The weight of the level in the blend (-predist 3): 1 within the river (half its bankfull width, from the drainage area,
//else half the wet width of its cross section, at most 100 m, plus one cell), falling linearly to 0 over
//max(g_ff_predist_blend_m, 2 bankfull widths) beyond that; dist is the distance over which the level spread to the cell.
inline float g_ff_predist_blend_m = 200.0f;
inline float FFLevelBlendWeight(float dist, float bankfull_width, float wet_width, float dx)
{
    const float w_river = bankfull_width > 0.0f? bankfull_width : std::min(200.0f,wet_width);
    const float core = 0.5f * w_river + std::fabs(dx);
    const float fade = std::max(g_ff_predist_blend_m,2.0f * w_river);
    if(dist <= core) return 1.0f;
    return std::clamp(1.0f - (dist - core)/fade,0.0f,1.0f);
}

//Which flow gets a water level. A discharge threshold alone makes every street that carries 1 m3/s of rain water a
//"river" (a 100-year storm gives that from half a km2 of city); its level is then spread over the flat urban terrain
//around it and fills whole districts, where the cascade keeps the water in the street profiles. So a cell gets a water
//level when it carries at least g_ff_predist_qmin m3/s and
// - drains at least g_ff_predist_da km2 (-predist_da, default 10; the drainage area does not grow with the storm, the
//   discharge does), or
// - lies on a mapped waterway (g_ff_predist_waterway, set by the application: OpenStreetMap rivers and canals and the
//   permanent water of the bathymetry estimate), so a canal or a mapped stream in a city keeps its level.
//All other flow keeps the cascade. Without a drainage area map the discharge threshold alone decides, as before.
inline float g_ff_predist_da = 10.0f;
inline GeoMapf * g_ff_predist_waterway = nullptr;
//the depressions drawn by the user (> 0.5: cells lowered by the user's elevation shapes; set by the application, not
//owned): the steady model stores water in every depression that holds such cells, whatever its size and also without
//-ddepr; it does not route over them as filled before they are full
inline GeoMapf * g_ff_user_depr = nullptr;

//The spreading of small streams stays close to them: a flooded stream should not fill the flat streets around it.
//Rivers (drainage area of at least g_ff_predist_spread_da km2, default 100, or unknown) spread up to max(1 km, 4 wet
//widths), at most 20 km. Below that the limit is max(L0, 10 bankfull widths), never more than the river limit: L0
//shrinks from 1 km at g_ff_predist_spread_da to 0 at g_ff_predist_da (log scale), the bankfull width comes from the
//drainage area (hydraulic geometry as in the bathymetry estimate: Q = 0.5 A^0.75, W = 7.2 Q^0.5). The wet width of the
//cross section is not used for small streams: on flat (urban) terrain without banks it is the whole plain. At least
//3 cells.
inline float g_ff_predist_spread_da = 100.0f;

//the drainage area of every cell (km2) from the accumulated number of cells and the accumulated drainage area of the
//inflows (in cells, as the model accumulates them); either map may be missing
inline std::vector<float> FFDrainageAreaKm2(GeoMapf * acc_cells, GeoMapf * acc_inflow, double cell_m)
{
    GeoMapf * ref = acc_cells != nullptr? acc_cells : acc_inflow;
    if(ref == nullptr) return {};
    const int R = ref->nrRows(), C = ref->nrCols();
    const double cell_km2 = cell_m * cell_m/1.0e6;
    std::vector<float> da((size_t)R * C,0.0f);
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            double cells = 0.0;
            for(GeoMapf * m : {acc_cells,acc_inflow})
            {
                if(m == nullptr || m->nrRows() != R || m->nrCols() != C) continue;
                const float v = m->data[r][c];
                if(!pcr::isMV(v) && std::isfinite(v)) cells += v;
            }
            da[(size_t)r * C + c] = (float)(cells * cell_km2);
        }
    }
    return da;
}

//the cells that get a water level (see g_ff_predist_da above); 1 = level, 0 = cascade
inline std::vector<char> FFLevelRiverCells(GeoMapf * Q, const std::vector<float> & DAkm2, GeoMapf * WATERWAY = g_ff_predist_waterway)
{
    if(Q == nullptr) return {};
    const int R = Q->nrRows(), C = Q->nrCols();
    const size_t N = (size_t)R * C;
    const bool use_da = DAkm2.size() == N && g_ff_predist_da > 0.0f;
    const bool use_ww = WATERWAY != nullptr && WATERWAY->nrRows() == R && WATERWAY->nrCols() == C;
    std::vector<char> level(N,0);
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            const size_t i = (size_t)r * C + c;
            const float q = Q->data[r][c];
            if(pcr::isMV(q) || !std::isfinite(q) || q < g_ff_predist_qmin) continue;
            if(!use_da)
            {
                level[i] = 1;
                continue;
            }
            const bool large = DAkm2[i] >= g_ff_predist_da;
            const float w = use_ww? WATERWAY->data[r][c] : 0.0f;
            const bool mapped = !pcr::isMV(w) && w > 0.5f;
            level[i] = (large || mapped)? 1 : 0;
        }
    }
    return level;
}

//the bankfull width (m) of a river with the given drainage area (km2), hydraulic geometry
inline float FFBankfullWidth(float da_km2)
{
    if(!(da_km2 > 0.0f)) return 0.0f;
    const float q_bankfull = 0.5f * std::pow(da_km2,0.75f);
    return 7.2f * std::sqrt(q_bankfull);
}

//the spreading limit (m) of a river cell with the given wet width of its cross section (m) and drainage area (km2;
//<= 0: unknown, the river limit), see g_ff_predist_spread_da above
inline float FFLevelSpreadLimit(float wet_width, float da_km2, float dx)
{
    const float min_limit = 3.0f * std::fabs(dx);
    const float river_limit = std::clamp(std::max(1000.0f,4.0f * wet_width),min_limit,20000.0f);
    const bool small_stream = da_km2 > 0.0f && da_km2 < g_ff_predist_spread_da && g_ff_predist_da > 0.0f &&
                              g_ff_predist_spread_da > g_ff_predist_da;
    if(!small_stream) return river_limit;
    //(L0: 0 at g_ff_predist_da, 1 km at g_ff_predist_spread_da, log scale)
    const float t = std::log(std::max(da_km2,g_ff_predist_da)/g_ff_predist_da)/std::log(g_ff_predist_spread_da/g_ff_predist_da);
    const float l0 = 1000.0f * std::clamp(t,0.0f,1.0f);
    const float stream_limit = std::max(l0,10.0f * FFBankfullWidth(da_km2));
    return std::clamp(stream_limit,min_limit,river_limit);
}

inline GeoMapf * FFLevelPreDistribute(GeoMapf * Z, GeoMapf * Q, GeoMapf * NM, GeoMapf * GX1, GeoMapf * GX2, GeoMapf * GY1, GeoMapf * GY2,
                                     GeoMapf * S, GeoMapf * CHANW, GeoMapf * CHANH, float dx, float n_mult, float sea_level,
                                     bool ocean_on, std::string & msg,
                                     const std::vector<char> * level_cells = nullptr,   //(FFLevelRiverCells; nullptr: by discharge)
                                     const std::vector<float> * DAkm2 = nullptr,        //(drainage area, for the spreading limit)
                                     std::vector<float> * blend_weight = nullptr)       //(out, -predist 3: weight of the level per cell)
{
    msg = "";
    if(Z == nullptr || Q == nullptr || GX1 == nullptr || GX2 == nullptr || GY1 == nullptr || GY2 == nullptr) return nullptr;
    const int R = Z->nrRows(), C = Z->nrCols();
    for(GeoMapf * m : {Q,GX1,GX2,GY1,GY2})
    {
        if(m->nrRows() != R || m->nrCols() != C) return nullptr;
    }
    if(NM != nullptr && (NM->nrRows() != R || NM->nrCols() != C)) NM = nullptr;
    if(S != nullptr && (S->nrRows() != R || S->nrCols() != C)) S = nullptr;
    if(CHANW == nullptr || CHANH == nullptr || CHANW->nrRows() != R || CHANW->nrCols() != C || CHANH->nrRows() != R || CHANH->nrCols() != C)
    {
        CHANW = nullptr; CHANH = nullptr;
    }
    const float adx = std::max(1e-3f,std::fabs(dx));
    const size_t N = (size_t)R * C;
    if(level_cells != nullptr && level_cells->size() != N) level_cells = nullptr;
    if(DAkm2 != nullptr && DAkm2->size() != N) DAkm2 = nullptr;
    auto valid = [&](int r, int c) -> bool
    {
        if(r < 0 || c < 0 || r >= R || c >= C) return false;
        float z = Z->data[r][c];
        return !pcr::isMV(z) && std::isfinite(z);
    };
    auto qat = [&](size_t i) -> float
    {
        float q = Q->data[i / C][i % C];
        return (pcr::isMV(q) || !std::isfinite(q))? 0.0f : q;
    };
    static const int dr4[4] = {0,0,-1,1}, dc4[4] = {-1,1,0,0};
    //(the downstream cell: the largest fraction)
    std::vector<int> ds(N,-1);
    std::vector<char> riv(N,0);
    size_t nriv = 0;
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            if(!valid(r,c)) continue;
            size_t i = (size_t)r * C + c;
            float f[4] = {-GX1->data[r][c],GX2->data[r][c],-GY1->data[r][c],GY2->data[r][c]};
            int kb = -1;
            for(int k = 0; k < 4; k++)
            {
                if(pcr::isMV(f[k]) || !(f[k] > 1e-6f) || !valid(r + dr4[k],c + dc4[k])) continue;
                if(kb < 0 || f[k] > f[kb]) kb = k;
            }
            if(kb >= 0) ds[i] = (r + dr4[kb]) * C + (c + dc4[kb]);
            const bool is_river = level_cells != nullptr? (*level_cells)[i] != 0 : qat(i) >= g_ff_predist_qmin;
            if(is_river) { riv[i] = 1; nriv++; }
        }
    }
    GeoMapf * H = Z->GetCopy0();
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(!valid(r,c)) pcr::setMV(H->data[r][c]);
    if(nriv == 0)
    {
        msg = "no river cells";
        return H;
    }
    //1. the river direction: the routing direction averaged over +-k cells, weighted by the discharge
    std::vector<float> ux(N,0.0f), uy(N,0.0f);
    {
        const int k = 4;
        std::vector<double> sx(N,0.0), sy(N,0.0), tx(N,0.0), ty(N,0.0);
        for(int r = 0; r < R; r++)
        {
            for(int c = 0; c < C; c++)
            {
                size_t i = (size_t)r * C + c;
                float q = qat(i);
                if(!valid(r,c) || !(q > 0.0f)) continue;
                float x1 = GX1->data[r][c], x2 = GX2->data[r][c], y1 = GY1->data[r][c], y2 = GY2->data[r][c];
                if(pcr::isMV(x1) || pcr::isMV(x2) || pcr::isMV(y1) || pcr::isMV(y2)) continue;
                sx[i] = (double)q * ((double)std::max(0.0f,x2) - (double)std::max(0.0f,-x1));
                sy[i] = (double)q * ((double)std::max(0.0f,y2) - (double)std::max(0.0f,-y1));
            }
        }
        for(int r = 0; r < R; r++)
        {
            double ax = 0.0, ay = 0.0;
            for(int c = -k; c < C; c++)
            {
                int ca = c + k, cr = c - k - 1;
                if(ca < C) { ax += sx[(size_t)r * C + ca]; ay += sy[(size_t)r * C + ca]; }
                if(cr >= 0) { ax -= sx[(size_t)r * C + cr]; ay -= sy[(size_t)r * C + cr]; }
                if(c >= 0) { tx[(size_t)r * C + c] = ax; ty[(size_t)r * C + c] = ay; }
            }
        }
        for(int c = 0; c < C; c++)
        {
            double ax = 0.0, ay = 0.0;
            for(int r = -k; r < R; r++)
            {
                int ra = r + k, rr = r - k - 1;
                if(ra < R) { ax += tx[(size_t)ra * C + c]; ay += ty[(size_t)ra * C + c]; }
                if(rr >= 0) { ax -= tx[(size_t)rr * C + c]; ay -= ty[(size_t)rr * C + c]; }
                if(r >= 0) { sx[(size_t)r * C + c] = ax; sy[(size_t)r * C + c] = ay; }
            }
        }
        for(size_t i = 0; i < N; i++)
        {
            if(!riv[i]) continue;
            double a = std::sqrt(sx[i] * sx[i] + sy[i] * sy[i]);
            if(a > 0.0) { ux[i] = (float)(sx[i]/a); uy[i] = (float)(sy[i]/a); }
            else if(ds[i] >= 0) { ux[i] = (float)((ds[i] % C) - (int)(i % C)); uy[i] = (float)((ds[i] / C) - (int)(i / C)); }
            else { ux[i] = 1.0f; uy[i] = 0.0f; }
        }
    }
    auto lenf_at = [&](size_t i) -> float
    {
        float f = 1.0f/std::max(1.0f,std::fabs(ux[i]) + std::fabs(uy[i]));
        return std::max(0.7071f,std::min(1.0f,f));
    };
    auto zbil = [&](double x, double y) -> float
    {
        //(x: column, y: row, at cell centres)
        int c0 = (int)std::floor(x), r0 = (int)std::floor(y);
        double fx = x - c0, fy = y - r0;
        float v[4];
        int rr[4] = {r0,r0,r0 + 1,r0 + 1}, cc[4] = {c0,c0 + 1,c0,c0 + 1};
        double w[4] = {(1 - fx) * (1 - fy),fx * (1 - fy),(1 - fx) * fy,fx * fy};
        double s = 0.0, ws = 0.0;
        for(int k = 0; k < 4; k++)
        {
            if(w[k] <= 1e-9) continue;
            if(!valid(rr[k],cc[k])) return std::numeric_limits<float>::quiet_NaN();
            v[k] = Z->data[rr[k]][cc[k]];
            s += w[k] * v[k]; ws += w[k];
        }
        return ws > 0.0? (float)(s/ws) : std::numeric_limits<float>::quiet_NaN();
    };
    //(the cross sections)
    std::vector<float> L(N,-1e30f), Aw(N,0.0f), Ww(N,0.0f), Sl(N,1e-5f), dch(N,0.0f), shr(N,1.0f), qtr(N,0.0f);
    std::vector<char> solved(N,0), trunc(N,0);
    const float Hcap = 30.0f;
    const int Kmax = (int)std::min(1000.0f,std::ceil(4000.0f/adx));
    struct Smp { float z, zmax, w; };
    std::vector<Smp> side[2];
    size_t n_solved = 0, n_cap = 0;
    auto solve_cell = [&](size_t i)
    {
        const int r = (int)(i / C), c = (int)(i % C);
        const float zc = Z->data[r][c];
        float s = (S != nullptr)? S->data[r][c] : 1e-4f;
        if(pcr::isMV(s) || !std::isfinite(s) || !(s > 0.0f)) s = 1e-4f;
        s = std::max(1e-5f,s);
        Sl[i] = s;
        float n = (NM != nullptr)? NM->data[r][c] : 0.035f;
        if(pcr::isMV(n) || !(n > 0.0f)) n = 0.035f;
        n = std::max(0.005f,n * n_mult);
        //(the discharge of the river: the flow across the cross-section line through this cell, within the band of
        //river cells around it; on a grid at an angle the routing divides a river over parallel cells, each carrying
        //a part. Exact for the four-direction routing: the flow from the cells just upstream of the line, 0 < -d <= 1
        //cell along the river, to the cells beyond it)
        float q = qat(i);
        {
            const double nx0 = -uy[i], ny0 = ux[i];
            int bnd[2] = {0,0};
            for(int sd = 0; sd < 2; sd++)
            {
                const double sg = sd == 0? 1.0 : -1.0;
                for(int k = 1; k <= 25; k++)
                {
                    int rr = (int)std::lround(r + sg * ny0 * k), cc = (int)std::lround(c + sg * nx0 * k);
                    if(!valid(rr,cc) || qat((size_t)rr * C + cc) < std::max(g_ff_predist_qmin,0.01f * q)) break;
                    bnd[sd] = k;
                }
            }
            const int B = std::max(bnd[0],bnd[1]) + 1;
            double flux = 0.0;
            for(int rr = r - B - 2; rr <= r + B + 2; rr++)
            {
                for(int cc = c - B - 2; cc <= c + B + 2; cc++)
                {
                    if(!valid(rr,cc)) continue;
                    const double px = cc - c, py = rr - r;
                    const double d = px * ux[i] + py * uy[i];
                    const double t = px * nx0 + py * ny0;
                    if(!(d <= 0.0 && d > -1.0) || std::fabs(t) > B + 0.5) continue;
                    const size_t j = (size_t)rr * C + cc;
                    const double qj = qat(j);
                    if(!(qj > 0.0)) continue;
                    float f[4] = {-GX1->data[rr][cc],GX2->data[rr][cc],-GY1->data[rr][cc],GY2->data[rr][cc]};
                    double fs = 0.0;
                    for(int k = 0; k < 4; k++) if(!pcr::isMV(f[k]) && f[k] > 0.0f) fs += f[k];
                    if(!(fs > 0.0)) continue;
                    for(int k = 0; k < 4; k++)
                    {
                        if(pcr::isMV(f[k]) || !(f[k] > 0.0f)) continue;
                        const double d2 = (px + dc4[k]) * ux[i] + (py + dr4[k]) * uy[i];
                        if(d2 > 0.0) flux += qj * f[k]/fs;
                    }
                }
            }
            if(flux > q) { shr[i] = (float)(q/flux); q = (float)flux; }
        }
        qtr[i] = q;
        //(the 1D channel carries its part below the elevation model)
        float qe = q;
        if(CHANW != nullptr)
        {
            float w = CHANW->data[r][c], h = CHANH->data[r][c];
            if(!pcr::isMV(w) && !pcr::isMV(h) && w > 1e-10f && h > 1e-10f)
            {
                double A = (double)w * h, P = (double)w + 2.0 * h;
                double qc = A * std::pow(A/P,2.0/3.0) * std::sqrt((double)s)/n;
                double used = std::min((double)q,qc);
                double Au = (qc > 0.0)? A * std::pow(used/qc,0.6) : 0.0;
                qe = (float)std::max(0.0,(double)q - qc);
                dch[i] = (float)(Au * lenf_at(i)/adx);
            }
        }
        if(!(qe > 1e-6f))
        {
            L[i] = zc; Aw[i] = 0.0f; Ww[i] = adx; solved[i] = 1;
            return;
        }
        //(samples on both sides, perpendicular to the river)
        const double nx = -uy[i], ny = ux[i];
        char edge[2] = {0,0};
        for(int sd = 0; sd < 2; sd++)
        {
            side[sd].clear();
            const double sg = sd == 0? 1.0 : -1.0;
            float zmax = zc;
            int k = 1, step = 1, next = 1;
            while(k <= Kmax)
            {
                float z = zbil(c + sg * nx * k,r + sg * ny * k);
                if(!std::isfinite(z))
                {
                    //(the edge of the domain or missing data: cut off if the water reaches it, see below)
                    edge[sd] = 1;
                    break;
                }
                zmax = std::max(zmax,z);
                if(k == next)
                {
                    side[sd].push_back({z,zmax,(float)(step * adx)});
                    if(k >= 20 && k < 40) step = 2;
                    else if(k >= 40 && k < 80) step = 4;
                    else if(k >= 80 && k < 160) step = 8;
                    else if(k >= 160) step = 16;
                    next = k + step;
                }
                if(zmax > zc + Hcap) break;
                k++;
            }
        }
        //(a side cut off by the edge of the domain or missing data continues with the slope of its last part, not
        //below it, to the full length; a side without any point takes the other side)
        for(int sd = 0; sd < 2; sd++)
        {
            if(!edge[sd]) continue;
            std::vector<Smp> & sv = side[sd];
            if(sv.empty())
            {
                if(!side[1 - sd].empty() && !edge[1 - sd]) sv = side[1 - sd];
                continue;
            }
            float zl = sv.back().z, zm = sv.back().zmax;
            float sl = 0.0f;
            if(sv.size() >= 2) sl = std::max(0.0f,(sv.back().z - sv[sv.size() - 2].z)/std::max(adx,sv.back().w));
            float dist = 0.0f;
            const float wstep = 16.0f * adx;
            for(int t = 0; t < 200 && dist < Kmax * adx; t++)
            {
                dist += wstep;
                float z = zl + sl * dist;
                zm = std::max(zm,z);
                sv.push_back({z,zm,wstep});
                if(zm > zc + Hcap) break;
            }
            trunc[i] = 1;
        }
        auto flow = [&](double W, double & A, double & Wid) -> double
        {
            double K = 0.0;
            A = 0.0; Wid = 0.0;
            if(W > zc)
            {
                double h = W - zc;
                K += adx * std::pow(h,5.0/3.0); A += adx * h; Wid += adx;
            }
            for(int sd = 0; sd < 2; sd++)
            {
                for(const Smp & p : side[sd])
                {
                    if(p.zmax >= W) break;
                    double h = W - p.z;
                    if(h <= 0.0) continue;
                    K += p.w * std::pow(h,5.0/3.0); A += p.w * h; Wid += p.w;
                }
            }
            return K * std::sqrt((double)s)/n;
        };
        double lo = zc + 1e-3, hi = zc + Hcap, A = 0.0, Wd = 0.0;
        if(flow(hi,A,Wd) < qe)
        {
            n_cap++;
        }else
        {
            for(int it = 0; it < 40 && hi - lo > 1e-3; it++)
            {
                double mid = 0.5 * (lo + hi);
                if(flow(mid,A,Wd) < qe) lo = mid; else hi = mid;
            }
        }
        flow(hi,A,Wd);
        L[i] = (float)hi; Aw[i] = (float)A; Ww[i] = (float)std::max((double)adx,Wd);
        solved[i] = 1;
        n_solved++;
    };
    for(size_t i = 0; i < N; i++)
    {
        if(riv[i] && (((i / C) + (i % C)) & 1) == 0) solve_cell(i);
    }
    for(size_t i = 0; i < N; i++)
    {
        if(!riv[i] || solved[i]) continue;
        int d = ds[i];
        if(d >= 0 && riv[(size_t)d] && solved[(size_t)d] && qat(i) <= qat((size_t)d) + 1e-6f && qat(i) >= 0.8f * qat((size_t)d))
        {
            const int r = (int)(i / C), c = (int)(i % C);
            float s = (S != nullptr)? S->data[r][c] : 1e-4f;
            if(pcr::isMV(s) || !std::isfinite(s) || !(s > 0.0f)) s = 1e-4f;
            s = std::max(1e-5f,s);
            Sl[i] = s;
            L[i] = std::max(Z->data[r][c] + 1e-3f,L[(size_t)d] + s * adx * lenf_at(i));
            Aw[i] = Aw[(size_t)d]; Ww[i] = Ww[(size_t)d]; shr[i] = shr[(size_t)d]; qtr[i] = std::max(qat(i),qtr[(size_t)d]);
            trunc[i] = trunc[(size_t)d];
            //(the channel part as for a solved cell)
            if(CHANW != nullptr) dch[i] = dch[(size_t)d];
            solved[i] = 1;
        }else
        {
            solve_cell(i);
        }
    }
    //2. backwater on the river levels, smoothing along the main stem, never rising downstream
    double bw = 0.0;
    if(g_ff_backwater > 0)
    {
        GeoMapf * HR = Z->GetCopy0();
        for(size_t i = 0; i < N; i++)
        {
            int r = (int)(i / C), c = (int)(i % C);
            if(!valid(r,c)) { pcr::setMV(HR->data[r][c]); continue; }
            HR->data[r][c] = riv[i]? std::max(0.0f,L[i] - Z->data[r][c]) : 0.0f;
        }
        GeoMapf * SS = (S != nullptr)? S : Z->GetCopy0();
        if(S == nullptr) for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) SS->data[r][c] = 1e-4f;
        //(the discharge of the river, not of the cell: a river divided over parallel cells would otherwise give false
        //confluences of a cell with the "larger" river next to it)
        GeoMapf * QR = Q->GetCopy();
        for(size_t i = 0; i < N; i++) if(riv[i] && qtr[i] > 0.0f) QR->data[i / C][i % C] = qtr[i];
        bw = FFBackwaterLevels(Z,HR,QR,SS,NM,GX1,GX2,GY1,GY2,adx,sea_level,ocean_on,n_mult,nullptr);
        delete QR;
        for(size_t i = 0; i < N; i++)
        {
            if(!riv[i]) continue;
            int r = (int)(i / C), c = (int)(i % C);
            float h = HR->data[r][c];
            if(!pcr::isMV(h) && std::isfinite(h)) L[i] = std::max(L[i],Z->data[r][c] + h);
        }
        if(SS != S) delete SS;
        delete HR;
    }
    std::vector<int> mu(N,-1);
    for(size_t i = 0; i < N; i++)
    {
        if(!riv[i] || ds[i] < 0 || !riv[(size_t)ds[i]]) continue;
        size_t d = (size_t)ds[i];
        if(mu[d] < 0 || qat(i) > qat((size_t)mu[d])) mu[d] = (int)i;
    }
    {
        std::vector<float> Ls(L);
        std::vector<float> win;
        for(size_t i = 0; i < N; i++)
        {
            if(!riv[i]) continue;
            int k = (int)std::max(1.0f,std::min(8.0f,std::round(1.5f * Ww[i]/adx)));
            win.clear();
            win.push_back(L[i]);
            int j = (int)i;
            for(int t = 0; t < k; t++) { j = ds[(size_t)j]; if(j < 0 || !riv[(size_t)j]) break; win.push_back(L[(size_t)j]); }
            j = (int)i;
            for(int t = 0; t < k; t++) { j = mu[(size_t)j]; if(j < 0) break; win.push_back(L[(size_t)j]); }
            std::nth_element(win.begin(),win.begin() + win.size()/2,win.end());
            Ls[i] = std::max(Z->data[i / C][i % C],win[win.size()/2]);
        }
        L.swap(Ls);
        //(never rising downstream, in topological order of the river network: a cell is at most the highest of the
        //river cells flowing into it)
        std::vector<int> indeg(N,0), maxup_src(N,-1);
        std::vector<float> maxup(N,-1e30f);
        for(size_t i = 0; i < N; i++)
        {
            if(riv[i] && ds[i] >= 0 && riv[(size_t)ds[i]]) indeg[(size_t)ds[i]]++;
        }
        std::vector<int> qq;
        qq.reserve(nriv);
        for(size_t i = 0; i < N; i++) if(riv[i] && indeg[i] == 0) qq.push_back((int)i);
        for(size_t h = 0; h < qq.size(); h++)
        {
            size_t i = (size_t)qq[h];
            const float zi = Z->data[i / C][i % C];
            if(maxup[i] > -1e29f) L[i] = std::max(zi,std::min(L[i],maxup[i]));
            int d = ds[i];
            if(d >= 0 && riv[(size_t)d])
            {
                maxup[(size_t)d] = std::max(maxup[(size_t)d],L[i]);
                if(--indeg[(size_t)d] == 0) qq.push_back(d);
            }
        }
    }
    //(cross sections cut off by the edge of the domain, as at an inflow where the river crosses the edge at an angle:
    //their level is not trusted above the level of the first full cross section downstream plus the slope over the
    //distance along the river (after the backwater and the smoothing, so it holds for the final levels); a cut off
    //section continued with too narrow a profile otherwise sets a high level that floods the floodplain around it)
    size_t n_trunc_cap = 0;
    {
        const int kmax_walk = (int)std::min(4000.0f,std::ceil(20000.0f/adx));
        std::vector<float> Lc(L);
        for(size_t i = 0; i < N; i++)
        {
            if(!riv[i] || !trunc[i]) continue;
            double dist = 0.0;
            int j = (int)i;
            int ref = -1;
            for(int t = 0; t < kmax_walk; t++)
            {
                dist += (double)adx * (double)lenf_at((size_t)j);
                j = ds[(size_t)j];
                if(j < 0 || !riv[(size_t)j]) break;
                if(!trunc[(size_t)j]) { ref = j; break; }
            }
            if(ref < 0) continue;
            const float zi = Z->data[i / C][i % C];
            double cap = (double)L[(size_t)ref] + (double)Sl[i] * dist;
            if((double)L[i] > cap + 1e-3)
            {
                Lc[i] = std::max(zi,(float)cap);
                n_trunc_cap++;
            }
        }
        L.swap(Lc);
    }
    //3. spreading: highest level first
    struct Item { double l; int cell; int src; float dist; };
    auto cmp = [](const Item & a, const Item & b) { return a.l < b.l; };
    std::priority_queue<Item,std::vector<Item>,decltype(cmp)> pq(cmp);
    std::vector<double> lev(N,-1e30);
    std::vector<int> own(N,-1);
    std::vector<float> spread_dist(N,0.0f);   //(the distance over which the winning level reached the cell)
    for(size_t i = 0; i < N; i++)
    {
        if(riv[i] && L[i] > Z->data[i / C][i % C] + 1e-3f) pq.push({(double)L[i],(int)i,(int)i,0.0f});
    }
    static const int dr8[8] = {0,0,-1,1,-1,-1,1,1}, dc8[8] = {-1,1,0,0,-1,1,-1,1};
    size_t npop = 0;
    while(!pq.empty())
    {
        Item it = pq.top();
        pq.pop();
        if(!(it.l > lev[(size_t)it.cell])) continue;
        lev[(size_t)it.cell] = it.l;
        own[(size_t)it.cell] = it.src;
        spread_dist[(size_t)it.cell] = it.dist;
        npop++;
        const int r = it.cell / C, c = it.cell % C;
        const size_t s = (size_t)it.src;
        const float dmax = FFLevelSpreadLimit(Ww[s],DAkm2 != nullptr? (*DAkm2)[s] : -1.0f,adx);
        for(int k = 0; k < 8; k++)
        {
            int r2 = r + dr8[k], c2 = c + dc8[k];
            if(!valid(r2,c2)) continue;
            const bool diag = k >= 4;
            const float step = diag? 1.41421356f * adx : adx;
            const float nd = it.dist + step;
            if(nd > dmax) continue;
            const float proj = (float)(dc8[k] * ux[s] + dr8[k] * uy[s]) * adx;
            //(1 mm per km, in double precision: of equal levels the nearer river cell wins)
            const double ln = it.l - (double)Sl[s] * std::max(0.0f,proj) - 1e-6 * step;
            const float z2 = Z->data[r2][c2];
            if(!(z2 < ln - 1e-3)) continue;
            if(diag)
            {
                bool a = valid(r2,c) && Z->data[r2][c] < ln;
                bool b = valid(r,c2) && Z->data[r][c2] < ln;
                if(!a && !b) continue;
            }
            size_t j = (size_t)r2 * C + c2;
            if(ln > lev[j]) pq.push({ln,(int)j,it.src,nd});
        }
    }
    //4. depths and the volume check per block
    const int T = 32;
    const int TR = (R + T - 1)/T, TC = (C + T - 1)/T;
    std::vector<double> E((size_t)TR * TC,0.0), SV((size_t)TR * TC,0.0);
    for(size_t i = 0; i < N; i++)
    {
        if(!riv[i]) continue;
        int r = (int)(i / C), c = (int)(i % C);
        //(a river divided over parallel cells: each counts its share of the cross section)
        E[(size_t)(r/T) * TC + (c/T)] += (double)Aw[i] * adx * lenf_at(i) * shr[i];
    }
    for(size_t i = 0; i < N; i++)
    {
        if(own[i] < 0) continue;
        int r = (int)(i / C), c = (int)(i % C);
        double h = (double)lev[i] - Z->data[r][c];
        if(!(h > 0.0)) continue;
        SV[(size_t)(r/T) * TC + (c/T)] += h * adx * adx;
    }
    std::vector<float> fac((size_t)TR * TC,1.0f);
    size_t n_scaled = 0;
    for(int tr = 0; tr < TR; tr++)
    {
        for(int tc = 0; tc < TC; tc++)
        {
            double e = 0.0, sv = 0.0;
            for(int a = -2; a <= 2; a++) for(int b = -2; b <= 2; b++)
            {
                int r2 = tr + a, c2 = tc + b;
                if(r2 < 0 || c2 < 0 || r2 >= TR || c2 >= TC) continue;
                e += E[(size_t)r2 * TC + c2]; sv += SV[(size_t)r2 * TC + c2];
            }
            if(e > 0.0 && sv > 1.5 * e) { fac[(size_t)tr * TC + tc] = (float)(1.5 * e/sv); n_scaled++; }
        }
    }
    size_t nwet = 0;
    double vtot = 0.0;
    for(size_t i = 0; i < N; i++)
    {
        int r = (int)(i / C), c = (int)(i % C);
        if(!valid(r,c)) continue;
        double h = 0.0;
        if(own[i] >= 0)
        {
            h = std::max(0.0,(double)lev[i] - Z->data[r][c]);
            h *= fac[(size_t)(r/T) * TC + (c/T)];
        }
        h += dch[i];
        H->data[r][c] = (float)h;
        if(h > 0.0) { nwet++; vtot += h * adx * adx; }
    }
    if(blend_weight != nullptr)
    {
        //(the weight of the level per cell for the blend with the cascade; 0 where the level did not reach)
        blend_weight->assign(N,0.0f);
        for(size_t i = 0; i < N; i++)
        {
            if(own[i] < 0) continue;
            const size_t s = (size_t)own[i];
            const float wbf = DAkm2 != nullptr? FFBankfullWidth((*DAkm2)[s]) : 0.0f;
            (*blend_weight)[i] = riv[i]? 1.0f : FFLevelBlendWeight(spread_dist[i],wbf,Ww[s],adx);
        }
    }
    std::string which = " river cells (>= " + std::to_string(g_ff_predist_qmin) + " m3/s";
    if(level_cells != nullptr) which += ", draining >= " + std::to_string(g_ff_predist_da) + " km2 or on a mapped waterway";
    msg = std::to_string(nriv) + which + "), " + std::to_string(n_solved) +
          " cross sections (" + std::to_string(n_cap) + " at the 30 m cap, " + std::to_string(n_trunc_cap) +
          " cut off by the domain edge lowered to the level downstream), backwater " + std::to_string(bw) + " m, " +
          std::to_string(nwet) + " wet cells, " + std::to_string((long long)vtot) + " m3, " + std::to_string(n_scaled) +
          " blocks of 32 x 32 cells scaled down by the volume check";
    return H;
}

inline std::vector<GeoMapf *> GetFlowCrossSectionalVolumeFromRiverDischargePreDistribute2(GeoMapf * DEM,GeoMapf * q,  GeoMapf * N, GeoMapf * CHANW, GeoMapf * CHANH,GeoMapf * SLOPE, int iters, float quality_p, GeoMapf * FlowWL = nullptr, GeoMapf * FlowWR = nullptr)
{
    GeoMapf * test = q->GetCopy0();

    GeoMapf * q_estI = q->GetCopy0();
    GeoMapf * A_estI = q->GetCopy0();
    GeoMapf * P_estI = q->GetCopy0();
    
    float dx = std::fabs(DEM->cellSizeX());

    std::vector<GeoMapf *> DEM_MAXI;
    std::vector<GeoMapf *> DEM_MAXL;
    std::vector<GeoMapf *> DEM_MAXR;
    std::vector<GeoMapf *> SR;
    std::vector<GeoMapf *> SL;
    std::vector<GeoMapf *> DEMAVI;
    std::vector<GeoMapf *> VolI;
    std::vector<GeoMapf *> WX1;
    std::vector<GeoMapf *> WF;   //(true across-flow distance per grid step at each level, see the lateral factor below)
    std::vector<GeoMapf *> WX2;
    std::vector<GeoMapf *> WY1;
    std::vector<GeoMapf *> WY2;

    int i_cascade_scale = 1;
    for(int i = 0; i < iters; i++)
    {
        if(i>0)
        {
            i_cascade_scale *= 3;
            DEM_MAXI.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            DEM_MAXL.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            DEM_MAXR.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            SR.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            SL.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            DEMAVI.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            VolI.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            WX1.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            WF.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            WX2.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            WY1.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            WY2.push_back(DEM->GetCopy0Cascade(i_cascade_scale));
            FF::cout <<  i << " cascade : " << DEM_MAXI[i]->Cols() << " " << DEM_MAXI[i]->Rows()<<std::endl;
        }else{
            DEM_MAXI.push_back(DEM->GetCopy());
            DEM_MAXL.push_back(DEM->GetCopy());
            DEM_MAXR.push_back(DEM->GetCopy());
            SR.push_back(DEM->GetCopy0());
            SL.push_back(DEM->GetCopy0());
            DEMAVI.push_back(DEM->GetCopy());
            VolI.push_back(DEM->GetCopy0());
            WX1.push_back(DEM->GetCopy0());
            WF.push_back(DEM->GetCopy0());
            WX2.push_back(DEM->GetCopy0());
            WY1.push_back(DEM->GetCopy0());
            WY2.push_back(DEM->GetCopy0());
            FF::cout <<  i << " cascade : " << DEM_MAXI[i]->Cols() << " " << DEM_MAXI[i]->Rows()<<std::endl;
        }
    }

    FF::cout << "do dem prepare " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        //we look 2^i pixels away for slope
        float dxi = dx;

        //current with in logaritmic search
        dxi = dx * (1.0);
        if(i > 0)
        {
            dxi =dx * ((float)(std::pow(3,i)));
        }
        int idist = 1;
        if(i>0)
        {
            idist = std::pow(3,i);
        }

        GeoMapf * mask = DEM_MAXI[i];
        GeoMapf * mask_p = mask;
        if(i > 0)
        {
            mask_p = DEM_MAXI[i-1];
        }

        #pragma omp parallel for collapse(2)
        for (int r = 0; r < mask->Rows(); r++)
        {
            for(int c = 0; c < mask->Cols(); c++)
            {
                //first get the DEM values
                
                {
                    GeoMapf * DEMAVIP;
                    GeoMapf * DEMMAXIP;
                    if( i == 0)
                    {
                        DEMAVIP = DEM;
                    }else
                    {
                        DEMAVIP = DEMAVI[i-1];
                    }

                    if( i == 0)
                    {
                        DEMMAXIP = DEM;
                    }else
                    {
                        DEMMAXIP= DEM_MAXI[i-1];
                    }

                    int r_ip = r *3 + 1;
                    int c_ip = c *3 + 1;

                    if( i == 0)
                    {
                        r_ip = r;
                        c_ip = c;
                    }
                    float z  = 0.0;
                    pcr::setMV(z);
                    if(r_ip > -1 && c_ip > -1 && r_ip < mask_p->nrRows() && c_ip < mask_p->nrCols())
                    {
                        z = DEMAVIP->data[r_ip][c_ip];
                    }
                    float zm = z;
                    if(r_ip > -1 && c_ip > -1 && r_ip < mask_p->nrRows() && c_ip < mask_p->nrCols())
                    {
                        zm = DEMMAXIP->data[r_ip][c_ip];
                    }
                    if(!pcr::isMV(z))
                    {
                        

                        float zx1 = z;
                        float zx2 = z;
                        float zy1 = z;
                        float zy2 = z;

                        float zx1y1 = z;
                        float zx1y2 = z;
                        float zx2y1 = z;
                        float zx2y2 = z;

                        float zmx1 = z;
                        float zmx2 = z;
                        float zmy1 = z;
                        float zmy2 = z;

                        float zmx1y1 = z;
                        float zmx1y2 = z;
                        float zmx2y1 = z;
                        float zmx2y2 = z;

                        if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < mask_p->nrRows() && c_ip < mask_p->nrCols())
                        {
                            zy1 = DEMAVIP->data[r_ip-1][c_ip];
                            if(pcr::isMV(zy1))
                            {
                                zy1 = z;
                            }
                        }
                        if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < mask_p->nrRows() && c_ip < mask_p->nrCols())
                        {
                            zy2 = DEMAVIP->data[r_ip+1][c_ip];
                            if(pcr::isMV(zy2))
                            {
                                zy2 = z;
                            }
                        }
                        if(r_ip > -1 && c_ip-1 > -1 && r_ip < mask_p->nrRows() && c_ip-1 < mask_p->nrCols())
                        {
                            zx1 = DEMAVIP->data[r_ip][c_ip-1];
                            if(pcr::isMV(zx1))
                            {
                                zx1 = z;
                            }
                        }
                        if(r_ip > -1 && c_ip+1 > -1 && r_ip < mask_p->nrRows() && c_ip+1 < mask_p->nrCols())
                        {
                            zx2 = DEMAVIP->data[r_ip][c_ip+1];
                            if(pcr::isMV(zx2))
                            {
                                zx2 = z;
                            }
                        }

                        if(r_ip > 0 && c_ip > 0 && r_ip < mask_p->nrRows()-1 && c_ip < mask_p->nrCols()-1)
                        {
                            zx1y1 = DEMAVIP->data[r_ip-1][c_ip-1];
                            if(pcr::isMV(zx1y1))
                            {
                                zx1y1 = z;
                            }
                            zx1y2 = DEMAVIP->data[r_ip+1][c_ip-1];
                            if(pcr::isMV(zx1y2))
                            {
                                zx1y2 = z;
                            }
                            zx2y1 = DEMAVIP->data[r_ip-1][c_ip+1];
                            if(pcr::isMV(zx2y1))
                            {
                                zx2y1 = z;
                            }
                            zx2y2 = DEMAVIP->data[r_ip+1][c_ip+1];
                            if(pcr::isMV(zx2y2))
                            {
                                zx2y2 = z;
                            }
                        }

                        if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < mask_p->nrRows() && c_ip < mask_p->nrCols())
                        {
                            zmy1 = DEMMAXIP->data[r_ip-1][c_ip];
                            if(pcr::isMV(zmy1))
                            {
                                zmy1 = z;
                            }
                        }
                        if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < mask_p->nrRows() && c_ip < mask_p->nrCols())
                        {
                            zmy2 = DEMMAXIP->data[r_ip+1][c_ip];
                            if(pcr::isMV(zmy2))
                            {
                                zmy2 = z;
                            }
                        }
                        if(r_ip > -1 && c_ip-1 > -1 && r_ip < mask_p->nrRows() && c_ip-1 < mask_p->nrCols())
                        {
                            zmx1 = DEMMAXIP->data[r_ip][c_ip-1];
                            if(pcr::isMV(zmx1))
                            {
                                zmx1 = z;
                            }
                        }
                        if(r_ip > -1 && c_ip+1 > -1 && r_ip < mask_p->nrRows() && c_ip+1 < mask_p->nrCols())
                        {
                            zmx2 = DEMMAXIP->data[r_ip][c_ip+1];
                            if(pcr::isMV(zmx2))
                            {
                                zmx2 = z;
                            }
                        }

                        if(r_ip > 0 && c_ip > 0 && r_ip < mask_p->nrRows()-1 && c_ip < mask_p->nrCols()-1)
                        {
                            zmx1y1 = DEMMAXIP->data[r_ip-1][c_ip-1];
                            if(pcr::isMV(zmx1y1))
                            {
                                zmx1y1 = z;
                            }
                            zmx1y2 = DEMMAXIP->data[r_ip+1][c_ip-1];
                            if(pcr::isMV(zmx1y2))
                            {
                                zmx1y2 = z;
                            }
                            zmx2y1 = DEMMAXIP->data[r_ip-1][c_ip+1];
                            if(pcr::isMV(zmx2y1))
                            {
                                zmx2y1 = z;
                            }
                            zmx2y2 = DEMMAXIP->data[r_ip+1][c_ip+1];
                            if(pcr::isMV(zmx2y2))
                            {
                                zmx2y2 = z;
                            }
                        }


                        if(i !=0)
                        {
                            DEMAVI[i]->data[r][c] = (zx1 + zx2 + zy1 + zy2 + zx1y1 + zx1y2 + zx2y1 + zx2y2 + z)/9.0f;
                        }
                        if(i !=0)
                        {
                            DEM_MAXI[i]->data[r][c] = std::max(std::max(std::max(std::max(std::max(std::max(std::max(std::max(zm,zmx1),zmx2),zmy1),zmy2),zmx1y1),zmx1y2),zmx2y1),zmx2y2);
                        }

                        float zmax_x1 = std::max(zmx1,std::max(zmx1y1,zmx1y2));
                        float zmax_x2 = std::max(zmx2,std::max(zmx2y1,zmx2y2));
                        float zmax_y1 = std::max(zmy1,std::max(zmx1y1,zmx2y1));
                        float zmax_y2 = std::max(zmy2,std::max(zmx1y2,zmx2y2));

                        float sx1 =(zx1 -z)/dxi;
                        float sy1 =(zy1 -z)/dxi;
                        float sx2 =(zx2 -z)/dxi;
                        float sy2 =(zy2 -z)/dxi;

                        //get direction of steepest descent
                        float ux = (sx1<sx2?-1.0 * sx1:1.0*sx2);
                        float uy = (sy1<sy2?-1.0 * sy1:1.0*sy2);
                        float norm = std::sqrt(ux*ux+uy*uy);
                        if(norm < 1e-12)
                        {
                            ux = 1.0;
                            uy = 0.0;
                            norm = 1.0;
                        }
                        ux= ux/std::max(1e-12f,norm);
                        uy= uy/std::max(1e-12f,norm);

                        //get left and right slope values (multiply vectors by 2d rotation matrix of 90 and -90 degrees)
                        float ulx = -uy;
                        float uly = ux;
                        float urx = uy;
                        float ury = -ux;

                        float sl= ((ulx > 0.0?std::fabs(ulx)*sx2: std::fabs(ulx)*sx1)) + std::fabs((uly > 0.0?std::fabs(uly)*sy2: std::fabs(uly)*sy1));
                        float sr= ((urx > 0.0?std::fabs(urx)*sx2: std::fabs(urx)*sx1)) + std::fabs((ury > 0.0?std::fabs(ury)*sy2: std::fabs(ury)*sy1));
                        float zl = z + dxi * sl;
                        float zr = z + dxi * sr;
                        float zml = ((ulx > 0.0? ulx * zmax_x2 : -ulx * zmax_x1) + (uly > 0.0? uly * zmax_y2 : -uly * zmax_y1))/std::max(1e-10f,std::fabs(uly) + std::fabs(ulx));
                        float zmr = ((urx > 0.0? urx * zmax_x2 : -urx * zmax_x1) + (ury > 0.0? ury * zmax_y2 : -ury * zmax_y1))/std::max(1e-10f,std::fabs(ury) + std::fabs(urx));

                        SL[i]->data[r][c] = std::max(0.001f,sl);
                        SR[i]->data[r][c] = std::max(0.001f,sr);

                        DEM_MAXR[i]->data[r][c] = zmr;
                        DEM_MAXL[i]->data[r][c] = zml;

                        WX1[i]->data[r][c] = ulx/std::max(0.001f,std::fabs(std::fabs(ulx) + std::fabs(uly)));
                        WX2[i]->data[r][c] = urx/std::max(0.001f,std::fabs(std::fabs(urx) + std::fabs(ury)));
                        WY1[i]->data[r][c] = uly/std::max(0.001f,std::fabs(std::fabs(ulx) + std::fabs(uly)));
                        WY2[i]->data[r][c] = ury/std::max(0.001f,std::fabs(std::fabs(urx) + std::fabs(ury)));
                        //(lateral factor, -flowlen: the neighbours across the flow are taken along x and y in the
                        //proportion |ulx| : |uly| of the unit vector across the flow, so a step of dxi lies on average only
                        //dxi/(|ulx| + |uly|) across the flow (up to sqrt(2) less at 45 degrees)); clamped to [1/sqrt(2), 1]
                        WF[i]->data[r][c] = std::max(0.7071f,std::min(1.0f,1.0f/std::max(1.0f,std::fabs(ulx) + std::fabs(uly))));

                    }
                }
            }
        }
    }

    //the slope of the conveyance: the reach slope along the flow path given as input (FFReachSlope), where it is valid;
    //elsewhere the estimate below from the averaged elevation (the two lowest neighbours, along the river)
    GeoMapf * SLOPE_IN = SLOPE;
    SLOPE = SLOPE->GetCopy0();
    const bool use_lenf = g_ff_flowlen > 0 && g_ff_flowlen_fac != nullptr && g_ff_flowlen_fac->nrRows() == DEM->Rows() && g_ff_flowlen_fac->nrCols() == DEM->Cols();
    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for(int c = 0; c < DEM->Cols(); c++) {

            if (!pcr::isMV(DEM->data[r][c])) {
                //use min(iters-1,3);
                int i_target =3;
                if (dx > 50) {
                    i_target = 2;
                }if (dx > 100) {
                    i_target = 1;
                }if (dx > 200) {
                    i_target = 0;
                }

                int i_left = std::min(iters-1,i_target);

                //get coordinates

                int r_il = std::max(0,std::min(DEMAVI[i_left]->Rows()-1,(int)(r/(i_left == 0? 1: std::pow(3,std::max(0,i_left))))));
                int c_il = std::max(0,std::min(DEMAVI[i_left]->Cols()-1,(int)(c/(i_left == 0? 1: std::pow(3,std::max(0,i_left))))));

                float z= DEMAVI[i_left]->data[r_il][c_il];
                if (pcr::isMV(z)) {
                    z = DEM->data[r][c];
                }

                float z_x1 = z;
                float z_x2 = z;
                float z_y1 = z;
                float z_y2 = z;

                if (r_il > 0) {
                    if (!pcr::isMV(DEMAVI[i_left]->data[r_il-1][c_il])) {
                        z_y1 = DEMAVI[i_left]->data[r_il-1][c_il];
                    }
                }
                if (c_il > 0) {
                    if (!pcr::isMV(DEMAVI[i_left]->data[r_il][c_il-1])) {
                        z_x1 = DEMAVI[i_left]->data[r_il][c_il-1];
                    }
                }
                if (r_il < DEMAVI[i_left]->Rows() -1) {
                    if (!pcr::isMV(DEMAVI[i_left]->data[r_il+1][c_il])) {
                        z_y2 = DEMAVI[i_left]->data[r_il+1][c_il];
                    }
                }
                if (c_il < DEMAVI[i_left]->Cols() - 1) {
                    if (!pcr::isMV(DEMAVI[i_left]->data[r_il][c_il+1])) {
                        z_x2 = DEMAVI[i_left]->data[r_il][c_il+1];
                    }
                }
                std::array<float, 4> values = {z_x1, z_x2, z_y1, z_y2};
                // 2. Sort the array in ascending order
                std::sort(values.begin(), values.end());
                float smallest = values[0];
                float second_smallest = values[1];
                //the neighbours are one cell of this level away (3^i_left pixels): the two lowest, along the river, are
                //two cells apart (this used 3^(i_left-1) pixels, which made the slope 3 times too steep)
                float dxi = dx * ((float)(std::pow(3,std::max(0,i_left))));
                //(minimum 1e-5; it was 1e-2, which made the water too shallow on lowland rivers)
                float s_est = std::max(1e-5f,std::fabs(smallest - second_smallest)/(2.0f*dxi));
                float s_in = (SLOPE_IN != nullptr && r < SLOPE_IN->nrRows() && c < SLOPE_IN->nrCols())? SLOPE_IN->data[r][c] : 0.0f;
                if(!pcr::isMV(s_in) && std::isfinite(s_in) && s_in > 0.0f)
                {
                    //(the reach slope has its own minimum of 1e-5; lower values are effective friction slopes of the
                    //backwater, FFBackwaterLevels, at least 1e-7)
                    SLOPE->data[r][c] = std::max(1e-7f,s_in);
                }else
                {
                    SLOPE->data[r][c] = s_est;
                }
            }

        }
    }
    FF::cout << "do actual distribution " << std::endl;
        
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]) && (!(std::fabs(q_estI->data[r][c] - q->data[r][c]) < 1e-4)))
                {
                    //(the true river length of this cell for the four-direction routing, see FFFlowLengthFactor)
                    const float lenf = use_lenf? g_ff_flowlen_fac->data[r][c] : 1.0f;
                    float slope = std::max(1e-7f,SLOPE->data[r][c]);
                    float dem = DEM->data[r][c];
                    int i_left = 0;
                    int i_right = 0;
                    bool left_blocked = false;
                    bool right_blocked = false;
                    //(true across-flow distances, -flowlen: at the finest level the river direction averaged along the
                    //river (the staircase of the four-direction routing), at the coarser levels the direction of that level)
                    auto wlat = [&](int lev, int rl, int cl) -> float
                    {
                        if(!(g_ff_flowlen > 0)) return 1.0f;
                        if(lev <= 0) return use_lenf? lenf : 1.0f;
                        if(lev >= (int)WF.size() || rl < 0 || cl < 0 || rl >= WF[lev]->nrRows() || cl >= WF[lev]->nrCols()) return 1.0f;
                        float w = WF[lev]->data[rl][cl];
                        return (pcr::isMV(w) || !(w > 0.5f) || w > 1.0f)? 1.0f : w;
                    };
                    const float wf0 = wlat(0,r,c);
                    float dx_middle = dx * wf0;

                    float h_left = 0.0 ;
                    float h_right = 0.0;
                    if(r == 261 && c== 105)
                    {
                        //std::cout << "sus pixel " << q->data[r][c] << std::endl;
                    }

                    while(i_left < iters && i_right < iters)//(i_left < iters && i_right < iters)
                    {
                        if((std::fabs(q_estI->data[r][c] - q->data[r][c]) < 1e-4))
                        {
                            break;
                        }

                        //we look 3^i pixels away for slope
                        float dxi_left = dx;
                        if(i_left > 0)
                        {
                            dxi_left =dx * ((float)(std::pow(3,i_left)));
                        }
                        int idist_left = 1;
                        if(i_left>0)
                        {
                            idist_left = std::pow(3,i_left);
                        }
                        float dxi_right = dx;
                        if(i_right > 0)
                        {
                            dxi_right =dx * ((float)(std::pow(3,i_right)));
                        }
                        int idist_right = 1;
                        if(i_right>0)
                        {
                            idist_right = std::pow(3,i_right);
                        }

                        float dxi_left_p = dxi_left;
                        if(i_left > 0)
                        {
                            dxi_left_p =dx * ((float)(std::pow(3,i_left-1)));
                        }else
                        {
                            dxi_left_p = dx;
                        }
                        int idist_left_p = idist_left;
                        if(i_left>0)
                        {
                            idist_left_p = std::pow(3,i_left-1);
                        }else
                        {
                            idist_left_p = 0;
                        }
                        float dxi_right_p = dxi_right;
                        if(i_right > 0)
                        {
                            dxi_right_p =dx * ((float)(std::pow(3,i_right-1)));
                        }else{
                            dxi_right_p = dx;
                        }
                        int idist_right_p = idist_right;
                        if(i_right>0)
                        {
                            idist_right_p = std::pow(3,i_right-1);
                        }else{
                            idist_right_p = 0;
                        }

                        if(FlowWL != nullptr)
                        {
                            FlowWL->data[r][c] = std::max(dx,dxi_left);
                        }
                           if(FlowWR != nullptr)
                        {
                            FlowWR->data[r][c] = std::max(dx,dxi_right);
                        }                 


                        int i_left_p = std::max(0,i_left-1);
                        int i_right_p = std::max(0,i_right-1);
                        
                        int r_il = std::max(0,std::min(DEMAVI[i_left]->Rows()-1,(int)(r/(i_left == 0? 1: std::pow(3,std::max(0,i_left))))));
                        int c_il = std::max(0,std::min(DEMAVI[i_left]->Cols()-1,(int)(c/(i_left == 0? 1: std::pow(3,std::max(0,i_left))))));
                        int r_ir = std::max(0,std::min(DEMAVI[i_right]->Rows()-1,(int)(r/(i_right == 0? 1: std::pow(3,std::max(0,i_right))))));
                        int c_ir = std::max(0,std::min(DEMAVI[i_right]->Cols()-1,(int)(c/(i_right == 0? 1: std::pow(3,std::max(0,i_right))))));
                        int r_ilp = std::max(0,std::min(DEMAVI[i_left_p]->Rows()-1,(int)(r/(i_left < 2? 1: std::pow(3,std::max(0,i_left-1))))));
                        int c_ilp = std::max(0,std::min(DEMAVI[i_left_p]->Cols()-1,(int)(c/(i_left < 2? 1: std::pow(3,std::max(0,i_left-1))))));
                        int r_irp = std::max(0,std::min(DEMAVI[i_right_p]->Rows()-1,(int)(r/(i_right < 2? 1: std::pow(3,std::max(0,i_right-1))))));
                        int c_irp = std::max(0,std::min(DEMAVI[i_right_p]->Cols()-1,(int)(c/(i_right < 2? 1: std::pow(3,std::max(0,i_right-1))))));
                        
                        //(true distances across the flow for the hydraulics; the volumes keep the grid distances, over which
                        //they are spread)
                        //(position in the block, -flowlen: at a coarse level the neighbouring block lies one block width
                        //from the block centre, but the river cell can sit anywhere in its block, so the real distance to
                        //the block on each side is 0.5 to 1.5 block widths, depending on where the grid falls; the step
                        //distance of each side is scaled by its real distance (along x and y, weighted as the volumes))
                        auto boff = [&](int lev, int rl, int cl, GeoMapf * wx, GeoMapf * wy) -> float
                        {
                            if(!(g_ff_flowlen > 0) || lev <= 0) return 1.0f;
                            if(rl < 0 || cl < 0 || rl >= wx->nrRows() || cl >= wx->nrCols()) return 1.0f;
                            const double B = std::pow(3.0,lev);
                            const float fx = wx->data[rl][cl], fy = wy->data[rl][cl];
                            if(pcr::isMV(fx) || pcr::isMV(fy)) return 1.0f;
                            const double ax = std::fabs(fx), ay = std::fabs(fy);
                            if(!(ax + ay > 0.0)) return 1.0f;
                            const double cn = (cl + (fx > 0.0f? 1 : -1)) * B + 0.5 * (B - 1.0);
                            const double rn = (rl + (fy > 0.0f? 1 : -1)) * B + 0.5 * (B - 1.0);
                            const double ox = std::fabs(cn - (double)c)/B, oy = std::fabs(rn - (double)r)/B;
                            const double o = (ax * ox + ay * oy)/(ax + ay);
                            return (float)std::max(0.5,std::min(1.5,o));
                        };
                        const float tl = dxi_left * (i_left == 0? wf0 : wlat(i_left,r_il,c_il) * boff(i_left,r_il,c_il,WX1[i_left],WY1[i_left]));
                        const float tr = dxi_right * (i_right == 0? wf0 : wlat(i_right,r_ir,c_ir) * boff(i_right,r_ir,c_ir,WX2[i_right],WY2[i_right]));
                        const float tlp = dxi_left_p * (i_left_p == 0? wf0 : wlat(i_left_p,r_ilp,c_ilp) * boff(i_left_p,r_ilp,c_ilp,WX1[i_left_p],WY1[i_left_p]));
                        const float trp = dxi_right_p * (i_right_p == 0? wf0 : wlat(i_right_p,r_irp,c_irp) * boff(i_right_p,r_irp,c_irp,WX2[i_right_p],WY2[i_right_p]));
                        //get current left and right slope, and current left and right barrier height, if any
                        float sl= SL[i_left]->data[r_il][c_il];
                        float sr= SR[i_right]->data[r_ir][c_ir];
                        if(pcr::isMV(sl))
                        {
                            sl = 0.001f;
                        }
                        if(pcr::isMV(sr))
                        {
                            sr = 0.001f;
                        }

                        float zml = std::max(
                            DEM_MAXL[i_left]->data[std::max(0,std::min(WY1[i_left]->Rows()-1,r_il + (WY1[i_left]->data[r_il][c_il]>0.0?1:-1)))][c_il]
                            ,std::max(
                                DEM_MAXL[i_left]->data[r_il][std::max(0,std::min(WY1[i_left]->Cols()-1,c_il + (WX1[i_left]->data[r_il][c_il]>0.0?1:-1)))]
                                ,DEM_MAXL[i_left]->data[r_il][c_il])
                                );
                        float zmr = std::max(
                                    DEM_MAXR[i_right]->data[std::max(0,std::min(WY1[i_right]->Rows()-1,r_ir + (WY2[i_right]->data[r_ir][c_ir]>0.0?1:-1)))][c_ir]
                                ,std::max(
                                    DEM_MAXR[i_right]->data[r_ir][std::max(0,std::min(WX2[i_right]->Cols()-1,c_ir + (WX2[i_right]->data[r_ir][c_ir]>0.0?1:-1)))]
                                ,DEM_MAXR[i_right]->data[r_ir][c_ir])
                                );
                        if(pcr::isMV(zml))
                        {
                            zml = dem+ 0.001f;
                        }
                        if(pcr::isMV(zmr))
                        {
                            zmr = dem + 0.001f;
                        }

                        //how much does the barrier extend above our average piece-wise linear approximation?
                        float demav_left = i_left > 0?DEMAVI[i_left]->data[r_il][c_il]:dem;
                        float demav_right = i_right > 0? DEMAVI[i_right]->data[r_ir][c_ir] : dem;
                        float barrier_left = std::max(0.0f,zml - (dem + h_left));
                        float barrier_right = std::max(0.0f,zmr - (dem + h_right));

                        if(q->data[r][c] > 50)
                        {
                            //FF::cout << i_left << " " << i_right  << "  " <<  i_left_p << " " << i_right_p << " " <<  r << " " << c << " " << r_il << " " << c_il << " " << r_ir << " " << c_ir << " prev " << " " << r_ilp << " " << c_ilp << " " << r_irp << " " << c_irp << std::endl;
                            //FF::cout << "bh "  << q->data[r][c] << " " <<   i_left << " " << i_right <<  " dem: " << dem << " dev:" << demav_left << " " << demav_right << " b:" <<  barrier_left << " " << barrier_right <<  " z:" << zml << " " << zmr <<  "  wh:" << h_left << std::endl;
                        }

                        //check channel
                        if( i_left == 0 && i_right == 0 && CHANW != nullptr)
                        {
                            if(CHANW->data[r][c] > 1e-10 && CHANH->data[r][c] > 1e-10)
                            {
                                float QN = q->data[r][c];
                                float AN = 0.0;
                                float PN = 0.0;
                                SolveManningRectangular(CHANH->data[r][c],slope, CHANW->data[r][c], N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,FF_QH_ITERS);

                                q_estI->data[r][c] = std::min(q->data[r][c],QN);
                                A_estI->data[r][c] = AN;
                                P_estI->data[r][c] = PN;

                                //add volume here
                                VolI[0]->data[r][c] += lenf * AN/dx;
                                
                            }
                            
                            if((std::fabs(q_estI->data[r][c] - q->data[r][c]) < 1e-4))
                            {
                                break;
                            }
                        }


                        //we do a symmetrical trapezoid
                        sl = 0.5 * sl * 4.0/3.0;
                        sr = 0.5 * sr * 4.0/3.0;
                        float s = std::max(1e-3, std::fabs(0.5*(sl + sr)));

                        bool left_is_blocking = false;
                        bool right_is_blocking = false;

                        //if not 0 iteration, check if barriers contain?
                        if(i_left > 0 || i_right > 0)
                        {
                            //rectangular channel Q

                            if(barrier_left > 0.0)
                            {
                                float AN = A_estI->data[r][c] + 2.0 * barrier_left * (tlp + trp);
                                float PN = P_estI->data[r][c] + 2.0 * barrier_left;

                                float QN = AN * std::pow(AN/PN,2.0/3.0)*std::sqrt(slope)/(N->data[r][c]*MANNING_MULT_CSCPROF);
                                if(QN > q->data[r][c])
                                {
                                    left_is_blocking = true;
                                }
                            }

                            if(barrier_right > 0.0)
                            {
                                float AN = A_estI->data[r][c] + 2.0 * barrier_right * (tlp + trp);
                                float PN = P_estI->data[r][c] + 2.0 * barrier_right;

                                float QN = AN * std::pow(AN/PN,2.0/3.0)*std::sqrt(slope)/(N->data[r][c]*MANNING_MULT_CSCPROF);
                                if(QN > q->data[r][c])
                                {
                                    right_is_blocking = true;
                                }

                            }
                        }

                        //FF::cout << "do distribution" <<std::endl;

                        //if so, set area and break
                        if(left_is_blocking && right_is_blocking && (i_left > 0 || i_right > 0))
                        {

                            //solve rectangular channel
                            float QN = q->data[r][c];
                            float AN = A_estI->data[r][c];
                            
                            float AN_O = AN;
                            float PN = P_estI->data[r][c];
                            SolveManningRectangular(std::max(barrier_left, barrier_right),slope, tlp + trp, N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,FF_QH_ITERS);
                            q_estI->data[r][c] = std::min(q->data[r][c],QN);
                            A_estI->data[r][c] = AN;
                            P_estI->data[r][c] = PN;

                            test->data[r][c] += AN;

                            //area to volume
                            float vol = (AN - AN_O)/(dxi_left_p + dxi_right_p) * lenf;

                            if(q->data[r][c] > 50.0)
                            {
                                //FF::cout << "blockb " << barrier_left << " " << barrier_right << " " << vol << " " << dxi_left_p + dxi_right_p << " " << dx_middle << q_estI->data[r][c] << " " << q->data[r][c] << " " << QN << std::endl;
                            }

                            //FF::cout << "blocked " << std::endl;

                            if(r == 261 && c== 105)
                            {
                                //std::cout << "sus pixelbb " << AN << " " << test->data[r][c] << " " << q_estI->data[r][c] << " " << vol << std::endl;

                            }
                            //divide over left and right
                            //float w_l = dxi_left_p /std::max(0.0001f,(dxi_left_p + dxi_right_p));
                            //float w_r = dxi_right_p /std::max(0.0001f,(dxi_left_p + dxi_right_p));

                            //we look 3^i pixels away for slope
                            
                            //left x weight
                            //left x offset
                            
                            if((c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) > -1) && (c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)  < DEMAVI[i_left_p]->nrCols()))
                            {
                                VolI[i_left_p]->data[r_ilp][c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)] += (dx/dxi_left_p) *vol * std::fabs(WX1[i_left_p]->data[r_ilp][c_ilp]);
                            }
                            if((c_irp + (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) > -1) && (c_irp +  (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) < DEMAVI[i_right_p]->nrCols()))
                            {
                                VolI[i_right_p]->data[r_irp][c_irp + (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1)] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r_irp][c_irp]);
                            }
                            if((r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) > -1) && (r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) < DEMAVI[i_left_p]->nrRows()))
                            {
                                VolI[i_left_p]->data[r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)][c_ilp] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r_ilp][c_ilp]);
                            }
                            if((r_irp + (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) > -1) && (r_irp +  (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) < DEMAVI[i_right_p]->nrRows()))
                            {
                                VolI[i_right_p]->data[r_irp + (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1)][c_irp] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r_irp][c_irp]);
                            }

                            break;
                        }else if(std::min(barrier_left, barrier_right) > 1e-12f  && (i_left > 0 || i_right > 0))
                        {
                            //solve rectangular channel
                            float QN = q->data[r][c];
                            float AN = A_estI->data[r][c];

                            float AN_O = AN;
                            float PN = P_estI->data[r][c];
                            SolveManningRectangular(std::min(barrier_left, barrier_right),slope, tlp + trp, N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,FF_QH_ITERS);
                            q_estI->data[r][c] = std::min(q->data[r][c],QN);
                            A_estI->data[r][c] = AN;
                            P_estI->data[r][c] = PN;

                            test->data[r][c] += AN;

                            //area to volume
                            float vol = (AN - AN_O)/(dxi_left_p + dxi_right_p) * lenf;
                            if(r == 261 && c== 105)
                            {
                                //std::cout << "sus pixelbnew " << AN << " " << test->data[r][c] << " " << q_estI->data[r][c] << " " << vol << std::endl;

                            }
                            if(q->data[r][c] > 50.0)
                            {
                                //FF::cout << "blockb " << barrier_left << " " << barrier_right << " " << vol << " " << dxi_left_p + dxi_right_p << " " << dx_middle << q_estI->data[r][c] << " " << q->data[r][c] << " " << QN << std::endl;
                            }

                            h_left += std::min(barrier_left, barrier_right);
                            h_right += std::min(barrier_left, barrier_right);
                            //FF::cout << "blocked " << std::endl;

                            //divide over left and right
                            //float w_l = dxi_left_p /std::max(0.0001f,(dxi_left_p + dxi_right_p));
                            //float w_r = dxi_right_p /std::max(0.0001f,(dxi_left_p + dxi_right_p));

                            //we look 3^i pixels away for slope

                            //left x weight
                            //left x offset

                            if((c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) > -1) && (c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)  < DEMAVI[i_left_p]->nrCols()))
                            {
                                VolI[i_left_p]->data[r_ilp][c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)] += (dx/dxi_left_p) *vol * std::fabs(WX1[i_left_p]->data[r_ilp][c_ilp]);
                            }
                            if((c_irp + (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) > -1) && (c_irp +  (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) < DEMAVI[i_right_p]->nrCols()))
                            {
                                VolI[i_right_p]->data[r_irp][c_irp + (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1)] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r_irp][c_irp]);
                            }
                            if((r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) > -1) && (r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) < DEMAVI[i_left_p]->nrRows()))
                            {
                                VolI[i_left_p]->data[r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)][c_ilp] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r_ilp][c_ilp]);
                            }
                            if((r_irp + (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) > -1) && (r_irp +  (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) < DEMAVI[i_right_p]->nrRows()))
                            {
                                VolI[i_right_p]->data[r_irp + (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1)][c_irp] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r_irp][c_irp]);
                            }
                        }

                        //pick a side, do one-sided
                        //prefer non-blocking
                        //then prefer lower i
                        //(it took the left side on every tie: with no barriers on either side, the common case on a
                        //floodplain, all lateral spreading went to the left of the flow direction, level after level. Now:
                        //a side that blocks is not taken; else the side with the clearly lower bank (5 cm); else the
                        //clearly flatter side (25%); else the side that has spread less, so both sides grow in turn; an
                        //exact tie alternates over the cells)
                        bool do_left = true;
                        if(left_is_blocking != right_is_blocking)
                        {
                            do_left = !left_is_blocking;
                        }else if(std::fabs(barrier_left - barrier_right) > 0.05f)
                        {
                            do_left = barrier_left < barrier_right;
                        }else if(std::fabs(sl - sr) > 0.25f * std::max(sl,sr))
                        {
                            do_left = sl < sr;
                        }else if(i_left != i_right)
                        {
                            do_left = i_left < i_right;
                        }else
                        {
                            do_left = ((r + c) & 1) == 0;
                        }

                        //run one-sided trapezoid 
                        if(i_left == 0 && i_right == 0)
                        {

                            float QN = q->data[r][c];
                            float AN = A_estI->data[r][c];
                            float AO = AN;
                            float PN = P_estI->data[r][c];
                            SolveManningTrapezoid(s,slope, tl,N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,FF_QH_ITERS);
                            q_estI->data[r][c] = std::min(q->data[r][c],QN);
                            A_estI->data[r][c] = AN;
                            P_estI->data[r][c] = PN;

                            test->data[r][c] += AN;
                            i_left = i_left + 1;
                            i_right = i_right + 1;
                            h_left += s * tl;
                            h_right += s * tr;
                            dx_middle += 2.0 * dx * wf0;                           
                        
                            float vol = (AN-AO)/(dxi_left + dxi_right) * lenf;

                            if(r == 261 && c== 105)
                            {
                                //std::cout << "sus pixelfirst " << AN << " " <<  test->data[r][c]<< "  " << vol<< std::endl;

                            }


                            if(q->data[r][c] >25.0)
                            {
                                //FF::cout << "middle " << r << " " << c << " " << q->data[r][c] << " " << slope << " " << s << " "<< dxi_left<< " " << N->data[r][c]<< " " << vol << " " << AN << " " << AO << " " << dx <<  std::endl;
                                //FF::cout << r_il << " " << c_il << " " << r_ir << " " << c_ir << std::endl;
                            }
                
                            if((c + (WX1[0]->data[r][c]>0.0?1:-1) > -1) && (c + (WX1[0]->data[r][c]>0.0?1:-1)  < DEMAVI[0]->nrCols()))
                            {
                                VolI[0]->data[r][c] += (dx/dxi_left) *vol * 0.5*  std::fabs(WX1[0]->data[r][c]);
                            }
                            if((c + (WX2[0]->data[r][c]>0.0?1:-1) > -1) && (c +  (WX2[0]->data[r][c]>0.0?1:-1) < DEMAVI[0]->nrCols()))
                            {
                                VolI[0]->data[r][c ] += (dx/dxi_right) *vol *0.5*  std::fabs(WX2[0]->data[r][c]);
                            }
                            if((r + (WY1[0]->data[r][c]>0.0?1:-1) > -1) && (r + (WY1[0]->data[r][c]>0.0?1:-1) < DEMAVI[0]->nrRows()))
                            {
                                VolI[0]->data[r ][c] += (dx/dxi_left) *vol *0.5*  std::fabs(WY1[0]->data[r][c]);
                            }
                            if((r + (WY2[0]->data[r][c]>0.0?1:-1) > -1) && (r +  (WY2[0]->data[r][c]>0.0?1:-1) < DEMAVI[0]->nrRows()))
                            {
                                VolI[0]->data[r ][c] += (dx/dxi_right) *vol *0.5*  std::fabs(WY2[0]->data[r][c]);
                            }


                        }else
                        {
                           
                           if(do_left)
                           {
                                float QN = q->data[r][c];
                                float AN = A_estI->data[r][c];
                                float AO = AN;
                                float PN = P_estI->data[r][c];
                                SolveManningTrapezoidOS(sl,slope, tl, dx_middle,  N->data[r][c]*MANNING_MULT_CSCPROF, QN,AN,PN,FF_QH_ITERS,1.0);
                                q_estI->data[r][c] = std::min(q->data[r][c],QN);
                                A_estI->data[r][c] = AN;
                                P_estI->data[r][c] = PN;

                                test->data[r][c] += AN;

                                h_left += s * tl;
                                h_right += s * tl;
                        
                                float vol = (AN-AO)/(dxi_right_p + dxi_left) * lenf;
                                if(r == 261 && c== 105)
                                {
                                    //std::cout << "sus pixell " << AN <<  " " << test->data[r][c]<<" " << q_estI->data[r][c] <<  " " << vol << std::endl;

                                }
                                dx_middle += tl;   

                                if(q->data[r][c] >25.0)
                                {
                                    //FF::cout << "middle " << r << " " << c << " " << q->data[r][c] << " " << slope << " " << s << " "<< dxi_left<< " " << N->data[r][c]<< " " << vol << " " << AN << " " << AO << " " << dx <<  std::endl;
                                    //FF::cout << "left "<< i_left << " " << i_right << " " << i_left_p << " " << i_right_p <<  std::endl;
                                    //FF::cout << r_il << " " << c_il << " " << r_ir << " " << c_ir << " " << r_ilp << " " << c_ilp << std::endl;
                                }

                                if((c_il + (WX1[i_left]->data[r_il][c_il]>0.0?1:-1) > -1) && (c_il + (WX1[i_left]->data[r_il][c_il]>0.0?1:-1)  < DEMAVI[i_left]->nrCols()))
                                {
                                    VolI[i_left]->data[r_il][c_il + (WX1[i_left]->data[r_il][c_il]>0.0?1:-1)] += (dx/dxi_left) *vol * std::fabs(WX1[i_left]->data[r_il][c_il]);
                                }
                                if((c_irp + (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) > -1) && (c_irp +  (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) < DEMAVI[i_right_p]->nrCols()))
                                {
                                    VolI[i_right_p]->data[r_irp][c_irp + (WX2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1)] += (dx/dxi_right_p) *vol * std::fabs(WX2[i_right_p]->data[r_irp][c_irp]);
                                }
                                if((r_il + (WY1[i_left]->data[r_il][c_il]>0.0?1:-1) > -1) && (r_il + (WY1[i_left]->data[r_il][c_il]>0.0?1:-1) < DEMAVI[i_left]->nrRows()))
                                {
                                    VolI[i_left]->data[r_il + (WY1[i_left]->data[r_il][c_il]>0.0?1:-1)][c_il] += (dx/dxi_left) *vol * std::fabs(WY1[i_left]->data[r_il][c_il]);
                                }
                                if((r_irp + (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) > -1) && (r_irp +  (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1) < DEMAVI[i_right_p]->nrRows()))
                                {
                                    VolI[i_right_p]->data[r_irp + (WY2[i_right_p]->data[r_irp][c_irp]>0.0?1:-1)][c_irp] += (dx/dxi_right_p) *vol * std::fabs(WY2[i_right_p]->data[r_irp][c_irp]);
                                }

                                i_left = i_left + 1;    

                           }else{
                                float QN = q->data[r][c];
                                float AN = A_estI->data[r][c];
                                float AO = AN;
                                float PN = P_estI->data[r][c];
                                SolveManningTrapezoidOS(sr,slope, tr, dx_middle,  (N->data[r][c]*MANNING_MULT_CSCPROF), QN,AN,PN,FF_QH_ITERS,1.0);
                                q_estI->data[r][c] = std::min(q->data[r][c],QN);
                                A_estI->data[r][c] = AN;
                                P_estI->data[r][c] = PN;

                                test->data[r][c] += AN;
                                h_left += s * tr;    
                                h_right += s * tr;                   
                        
                                float vol = (AN-AO)/(dxi_left_p+dxi_right) * lenf;

                                if(r == 261 && c== 105)
                                {
                                    //std::cout << "sus pixelr " << AN <<  " " << test->data[r][c]<<" " << q_estI->data[r][c] <<  " " << vol << std::endl;

                                }
                                dx_middle += tr; 

                                if(q->data[r][c] >25.0)
                                {
                                    //FF::cout << "middle " << r << " " << c << " " << q->data[r][c] << " " << slope << " " << s << " "<< dxi_left<< " " << N->data[r][c]<< " " << vol << " " << AN << " " << AO << " " << dx <<  std::endl;
                                    //FF::cout << "right "<< i_left << " " << i_right << " " << i_left_p << " " << i_right_p <<  std::endl;
                                    //FF::cout << r_il << " " << c_il << " " << r_ir << " " << c_ir << " " << r_ilp << " " << c_ilp << std::endl;
                                }  

                                if((c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) > -1) && (c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)  < DEMAVI[i_left_p]->nrCols()))
                                {
                                    VolI[i_left_p]->data[r_ilp][c_ilp + (WX1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)] += (dx/dxi_left_p) *vol * std::fabs(WX1[i_left_p]->data[r_ilp][c_ilp]);
                                }
                                if((c_ir + (WX2[i_right]->data[r_ir][c_ir]>0.0?1:-1) > -1) && (c_ir +  (WX2[i_right]->data[r_ir][c_ir]>0.0?1:-1) < DEMAVI[i_right]->nrCols()))
                                {
                                    VolI[i_right]->data[r_ir][c_ir + (WX2[i_right]->data[r_ir][c_ir]>0.0?1:-1)] += (dx/dxi_right) *vol * std::fabs(WX2[i_right]->data[r_ir][c_ir]);
                                }
                                 if((r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) > -1) && (r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1) < DEMAVI[i_left_p]->nrRows()))
                                {
                                    VolI[i_left_p]->data[r_ilp + (WY1[i_left_p]->data[r_ilp][c_ilp]>0.0?1:-1)][c_ilp] += (dx/dxi_left_p) *vol * std::fabs(WY1[i_left_p]->data[r_ilp][c_ilp]);
                                }
                                if((r_ir + (WY2[i_right]->data[r_ir][c_ir]>0.0?1:-1) > -1) && (r_ir +  (WY2[i_right]->data[r_ir][c_ir]>0.0?1:-1) < DEMAVI[i_right]->nrRows()))
                                {
                                    VolI[i_right]->data[r_ir + (WY2[i_right]->data[r_ir][c_ir]>0.0?1:-1)][c_ir] += (dx/dxi_right) *vol * std::fabs(WY2[i_right]->data[r_ir][c_ir]);
                                }

                                i_right = i_right + 1;     
                           }
                        }
                    }
                }
            }
        }

    //writeRaster(*test,"test.tif");

    FF::cout << "get average flow heights " << std::endl;
    /*for (int r = 0; r < DEMAVI[0]->Rows(); r++)
    {
        for(int c = 0; c < DEMAVI[0]->Cols(); c++)
        {
            if(( r/36 < DEMAVI[4]->Rows()-1) && (c/36 < DEMAVI[4]->Cols() -1))
            {
                VolI[0]->data[r][c] = DEM_MAXI[4]->data[r/36][c/36];
            }//else{
             //   VolI[0]->data[r][c] = 0.0;
            //}
        }
    }*/


    FF::cout << "do dem prepare " << std::endl;
    for(int i = 1; i < iters; i++)
    {
        
        FF::cout << "add wh av to dem av " << i << std::endl;

        GeoMapf * mask = DEM_MAXI[i];
        GeoMapf * mask_p = mask;
        if(i > 0)
        {
            mask_p = DEM_MAXI[i-1];
        }

        #pragma omp parallel for collapse(2)
        for (int r = 0; r < mask->Rows(); r++)
        {
            for(int c = 0; c < mask->Cols(); c++)
            {
                //first get the DEM values
                {
                    GeoMapf * DEMAVIP;
                    if( i == 1 || i == 0)
                    {
                        DEMAVIP = VolI[0];
                    }else
                    {
                        DEMAVIP = WX1[i-1];
                    }

                    int r_ip = r *3 + 1;
                    int c_ip = c *3 + 1;

                    if( i == 0)
                    {
                        r_ip = r;
                        c_ip = c;
                    }
                    float z  = 0.0;
                    pcr::setMV(z);
                    if(r_ip > -1 && c_ip > -1 && r_ip < mask_p->nrRows() && c_ip < mask_p->nrCols())
                    {
                        z = DEMAVIP->data[r_ip][c_ip];
                    }
                    
                    if(!pcr::isMV(z))
                    {
                        float zx1 = z;
                        float zx2 = z;
                        float zy1 = z;
                        float zy2 = z;

                        float zx1y1 = z;
                        float zx1y2 = z;
                        float zx2y1 = z;
                        float zx2y2 = z;

                        if(r_ip-1 > -1 && c_ip > -1 && r_ip-1 < mask_p->nrRows() && c_ip < mask_p->nrCols())
                        {
                            zy1 = DEMAVIP->data[r_ip-1][c_ip];
                            if(pcr::isMV(zy1))
                            {
                                zy1 = z;
                            }
                        }
                        if(r_ip+1 > -1 && c_ip > -1 && r_ip+1 < mask_p->nrRows() && c_ip < mask_p->nrCols())
                        {
                            zy2 = DEMAVIP->data[r_ip+1][c_ip];
                            if(pcr::isMV(zy2))
                            {
                                zy2 = z;
                            }
                        }
                        if(r_ip > -1 && c_ip-1 > -1 && r_ip < mask_p->nrRows() && c_ip-1 < mask_p->nrCols())
                        {
                            zx1 = DEMAVIP->data[r_ip][c_ip-1];
                            if(pcr::isMV(zx1))
                            {
                                zx1 = z;
                            }
                        }
                        if(r_ip > -1 && c_ip+1 > -1 && r_ip < mask_p->nrRows() && c_ip+1 < mask_p->nrCols())
                        {
                            zx2 = DEMAVIP->data[r_ip][c_ip+1];
                            if(pcr::isMV(zx2))
                            {
                                zx2 = z;
                            }
                        }

                        if(r_ip > 0 && c_ip > 0 && r_ip < mask_p->nrRows()-1 && c_ip < mask_p->nrCols()-1)
                        {
                            zx1y1 = DEMAVIP->data[r_ip-1][c_ip-1];
                            if(pcr::isMV(zx1y1))
                            {
                                zx1y1 = z;
                            }
                            zx1y2 = DEMAVIP->data[r_ip+1][c_ip-1];
                            if(pcr::isMV(zx1y2))
                            {
                                zx1y2 = z;
                            }
                            zx2y1 = DEMAVIP->data[r_ip-1][c_ip+1];
                            if(pcr::isMV(zx2y1))
                            {
                                zx2y1 = z;
                            }
                            zx2y2 = DEMAVIP->data[r_ip+1][c_ip+1];
                            if(pcr::isMV(zx2y2))
                            {
                                zx2y2 = z;
                            }
                        }

                        if(i !=0)
                        {
                            WX1[i]->data[r][c] = ((zx1 + zx2 + zy1 + zy2 + zx1y1 + zx1y2 + zx2y1 + zx2y2 + z)/9.0f);
                        }
                    }
                }
            }
        }

        if(i > 0)
        {
            #pragma omp parallel for collapse(2)
            for (int r = 0; r < mask->Rows(); r++)
            {
                for(int c = 0; c < mask->Cols(); c++)
                {
                    if(!pcr::isMV(DEMAVI[i]->data[r][c]))
                    {
                        DEMAVI[i]->data[r][c] = DEMAVI[i]->data[r][c] + WX1[i]->data[r][c];
            
                    }

                }
            }
        }

        if(i > 0)
        {
            #pragma omp parallel for collapse(2)
            for (int r = 0; r < mask->Rows(); r++)
            {
                for(int c = 0; c < mask->Cols(); c++)
                {
                    WX1[i]->data[r][c] = WX1[i]->data[r][c] + VolI[i]->data[r][c];

                }
            }
        }
                
    }

    /*for (int r0 = 0; r0 < DEMAVI[0]->Rows(); r0++)
    {
        for(int c0 = 0; c0 < DEMAVI[0]->Cols(); c0++)
        {
            if(r0/9 < DEM_MAXI[2]->Rows() && c0/9 < DEM_MAXI[2]->Cols())
            {

                VolI[0]->data[r0][c0] = DEM_MAXI[2]->data[r0/9][c0/9];
            }
        }
    }*/


    //number of iterations to use for each layer of the cascading structure

    
    std::vector<int> iters_p = {(int)(quality_p * 15.0),(int)(quality_p *30.0),(int)(quality_p *30),(int)(quality_p*30),(int)(quality_p * 15),(int)(quality_p*15),(int)(quality_p * 5),6,6,6,6};
    //now iterate backwards to re-distribute the water 
    for(int i = iters-1; i > 0; i--)
    {
        if(i < iters -1)
        {
            //now do a small diffusive max wave
            FF::cout << "diffusive max wave cascade: " << i <<  " " << iters_p[i] << std::endl;
            FF::cout << DEMAVI[i]->Rows() << " " << DEMAVI[i]->Cols() << " " << DEM_MAXI[i]->Rows() << " " << DEM_MAXI[i]->Cols() << " " << VolI[i]->Rows() << " " << VolI[i]->Cols() << std::endl;
            GeoMapf * res = DiffusiveMaxWaveCascade(DEMAVI[i],DEM_MAXI[i],VolI[i],iters_p[i],0.25);
            FF::cout << "replace data " << i << std::endl;

            //replace the local values
            for (int r0 = 0; r0 < DEMAVI[i]->Rows(); r0++)
            {
                for(int c0 = 0; c0 < DEMAVI[i]->Cols(); c0++)
                {
                    VolI[i]->data[r0][c0] = res->data[r0][c0];
                }
            }
            FF::cout << "done: " << i << std::endl;

            delete res;
        }

        int idist = 1;
        //#pragma omp parallel for collapse(2)
            for (int r0 = 0; r0 < DEMAVI[i]->Rows(); r0++)
            {
                for(int c0 = 0; c0 < DEMAVI[i]->Cols(); c0++)
                {
                    //if(!pcr::isMV(DEM->data[r][c])
                    {
                        //get water height
                        float vol = VolI[i]->data[r0][c0];
                        //rescale

                        int r = (r0 * 3) + 1;
                        int c = (c0 * 3) + 1;

                        //distribut over 9 sub-areas
                        if((r > -1) && (r < DEMAVI[i-1]->Rows()) && (c > -1) && (c < DEMAVI[i-1]->Cols()))
                        {
                            VolI[i-1]->data[r][c] += vol;
                        }
                        if((r-1 > -1) && (r-1 < DEMAVI[i-1]->Rows()) && (c > -1) && (c < DEMAVI[i-1]->Cols()))
                        {
                            VolI[i-1]->data[r-1][c] += vol;
                        }
                        if((r+1 > -1) && (r+1 < DEMAVI[i-1]->Rows()) && (c > -1) && (c < DEMAVI[i-1]->Cols()))
                        {
                            VolI[i-1]->data[r+1][c] += vol;
                        }
                        if((c+1 > -1) && (c+1 < DEMAVI[i-1]->Cols()) && (r > -1) && (r < DEMAVI[i-1]->Rows())) 
                        {
                            VolI[i-1]->data[r][c+1] += vol;
                        }
                        if((c-1 > -1) && (c-1 < DEMAVI[i-1]->Cols()) && (r > -1) && (r < DEMAVI[i-1]->Rows()))
                        {
                            VolI[i-1]->data[r][c-1] += vol;
                        }
                        if((r-1 > -1) && (r-1 < DEMAVI[i-1]->Rows()) && (c+1 > -1) && (c+1 < DEMAVI[i-1]->Cols()))
                        {
                            VolI[i-1]->data[r-1][c + 1] += vol;
                        }
                        if((r+1 > -1) && (r+1 < DEMAVI[i-1]->Rows()) && (c+1 > -1) && (c+1 < DEMAVI[i-1]->Cols()))
                        {
                            VolI[i-1]->data[r+1][c + 1] += vol;
                        }
                        if((c-1 > -1) && (c-1 < DEMAVI[i-1]->Cols()) && (r+1 > -1) && (r+1 < DEMAVI[i-1]->Rows()))
                        {
                            VolI[i-1]->data[r-1][c-1] += vol;
                        }
                        if((c-1 > -1) && (c-1 < DEMAVI[i-1]->Cols()) && (r+1 > -1) && (r+1 < DEMAVI[i-1]->Rows())) 
                        {
                            VolI[i-1]->data[r+1][c-1] += vol;
                        }
                    }
                }
            }
    }

    FF::cout << "delete layers " << std::endl;

    //delete all the maps we produced
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete DEM_MAXI[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete DEM_MAXL[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete DEM_MAXR[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
       delete SR[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete SL[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete DEMAVI[i];
    }
    FF::cout << "del1 " << std::endl;
    
    for(int i = 0; i < iters; i++)
    {
        FF::cout << " i " << i << WX1[i] << std::endl;
        delete WX1[i];
        delete WF[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete WX2[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete WY1[i];
    }
    FF::cout << "del1 " << std::endl;
    for(int i = 0; i < iters; i++)
    {
        delete WY2[i];
    }
    FF::cout << "del1 " << std::endl;


    delete q_estI;
    delete P_estI;
    delete A_estI;
    //we replaced slope with a temporary copy, so we own that memory and should delete it (or keep it for -slopeout)
    if(g_ff_keep_slope_used)
    {
        if(g_ff_slope_used != nullptr)
        {
            delete g_ff_slope_used;
        }
        g_ff_slope_used = SLOPE;
    }else
    {
        delete SLOPE;
    }

    return VolI;

}
