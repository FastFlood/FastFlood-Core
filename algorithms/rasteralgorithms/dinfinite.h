#ifndef DINFINITE_H
#define DINFINITE_H

inline std::vector<GeoMapf*> GetDInfiniteNetwork(GeoMapf * DEM, float delta, int iters)
{
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,delta,iters);//SpreadDirectionalAbsMaxMD(Seeds,DEM,GradX1,GradX2,GradY1,GradY2);
    GeoMapf * GradX1 = DEM->GetCopy0();
    GeoMapf * GradX2 = DEM->GetCopy0();
    GeoMapf * GradY1 = DEM->GetCopy0();
    GeoMapf * GradY2 = DEM->GetCopy0();

    //get new normalized flux network
    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {

                float gx1 =std::min(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                float gx2 =std::max(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                float gy1 =std::min(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                float gy2 =std::max(0.0,-UF2D_Derivative_scaled(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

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

    return {GradX1,GradX2,GradY1,GradY2};
}

inline GeoMapf * AccufluxDInfinite(std::vector<GeoMapf*> dinf,GeoMapf* material, int iters)
{

    GeoMapf * q = SpreadFlowMD2(material,dinf[0],dinf[1],dinf[2],dinf[3],iters);

    return q;
}
inline GeoMapf * AccufluxDInfinitef(std::vector<GeoMapf*> dinf,float material, int iters)
{

    GeoMapf * matmap = dinf[0]->GetCopy0();
    for (int r = 0; r < matmap->Rows(); r++) {
        for (int c = 0; c < matmap->Cols(); c++) {
            matmap->data[r][c] = material;
        }
    }

    GeoMapf * q = SpreadFlowMD2(matmap,dinf[0],dinf[1],dinf[2],dinf[3],iters);

    delete matmap;
    return q;
}

inline GeoMapf * DInfiniteVariance(std::vector<GeoMapf*> dinf,GeoMapf * prop_avg,GeoMapf * m, GeoMapf * macc, int iters)
{


    //
    GeoMapf * q =  SpreadFlowMD2Variance(m,macc,prop_avg,dinf[0],dinf[1],dinf[2],dinf[3],iters);


    return q;
}

inline GeoMapf * AccufluxAverageMaterialDistance(std::vector<GeoMapf*> dinf,GeoMapf * material, int iters)
{
    GeoMapf * q = SpreadFlowMD2(material,dinf[0],dinf[1],dinf[2],dinf[3],iters);
    GeoMapf * qq = SpreadFlowMD2(q,dinf[0],dinf[1],dinf[2],dinf[3],iters);

    #pragma omp parallel for collapse(2)
    for (int r = 0; r < q->Rows(); r++) {
        for (int c = 0; c < q->Cols(); c++) {
            if (!pcr::isMV(q->data[r][c]))
            {
                q->data[r][c] = qq->data[r][c]/std::max(1e-12f,q->data[r][c]);
            }
        }
    }

    delete qq;

    return q;
}

inline GeoMapf * AccufluxVarianceMaterialDistance(std::vector<GeoMapf*> dinf,GeoMapf* material, int iters)
{
   

    GeoMapf * q = SpreadFlowMD2(material,dinf[0],dinf[1],dinf[2],dinf[3],iters);
    GeoMapf * qq = SpreadFlowMD2(q,dinf[0],dinf[1],dinf[2],dinf[3],iters);
    GeoMapf * q3 = q->GetCopy0();
    GeoMapf * q4 = q->GetCopy0();
    GeoMapf * q5 = q->GetCopy0();

    #pragma omp parallel for collapse(2)
    for (int r = 0; r < q->Rows(); r++) {
        for (int c = 0; c < q->Cols(); c++) {
            if (!pcr::isMV(q->data[r][c]))
            {
                //get the average travel distance for each pixel
                q3->data[r][c] = q->cellSizeX() * qq->data[r][c]/std::max(1e-12f,q->data[r][c]);


            }
        }
    }



    delete qq;
    delete q;
    return q;
}

#endif
