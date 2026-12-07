#pragma once


inline GeoMapf * AS_SoilDepthSolve(std::vector<GeoMapf*> dinf,GeoMapf * DEM, GeoMapf * prod, GeoMapf * thickness, GeoMapf * mov, GeoMapf * flowwidth, int iter_max = 0, bool do_accu = true)
{
    //source is the source material,
    //prop are the properties of which we want to get the variance
    //
    /*MaskedRaster<float> raster_data(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *mx1 = new GeoMapf(std::move(raster_data),source->projection(),"");
    MaskedRaster<float> raster_data2(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my1 = new GeoMapf(std::move(raster_data2),source->projection(),"");
    MaskedRaster<float> raster_data3(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *mx2 = new GeoMapf(std::move(raster_data3),source->projection(),"");
    MaskedRaster<float> raster_data4(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my2 = new GeoMapf(std::move(raster_data4),source->projection(),"");
    */

    GeoMapf * map = prod->GetCopy0();
    GeoMapf * material = prod->GetCopy1();
    GeoMapf * fracx1 = dinf[0];
    GeoMapf * fracx2 = dinf[1];
    GeoMapf * fracy1 = dinf[2];
    GeoMapf * fracy2 = dinf[3];

    float dx = map->cellSize();
    GeoMapf * slope = prod->GetCopy0();
    //get average distance, N and velocity
    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {
                float SlopeX = UF2D_Derivative(DEM,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_LR);
                float SlopeY = UF2D_Derivative(DEM,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_LR);
                float Slope = std::fabs(SlopeX) + std::fabs(SlopeY);
                slope->data[r][c] = std::max(1e-4f,Slope/dx);
            }
        }
    }

    GeoMapf * accq;
    if(do_accu)
    {
        accq = SpreadFlowMD2(material,dinf[0],dinf[1],dinf[2],dinf[3],iter_max);
        float accmax = 0.0;
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {
                    accmax = std::max(accq->data[r][c],accmax);
                }
            }
        }
        accmax = std::max(1e-6f,accmax);
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++) {
            for (int c = 0; c < DEM->Cols(); c++) {
                if (!pcr::isMV(DEM->data[r][c])) {
                    accq->data[r][c] = std::sqrt(accq->data[r][c]/accmax);
                }
            }
        }

    }
    GeoMapf * sd = prod->GetCopy1();


#define NUM_ITERS_SOIL_RHAPSON 25

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter ++;
        //change = false;

        if(iter%2 == 0)
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = prod->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        //get local production

                        //get all incoming movement
                        //quadratic with depth

                        //get all outgoing movement
                        //quadratic with depth

                        //eroion induced term, sqrt(norm(accuflux))

                        //get local soil balance

                        double w_x1 = 0.0;
                        double w_x2 = 0.0;
                        double w_y1 = 0.0;
                        double w_y2 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(prod->data[r][c-1]))
                            {
                                float h = sd->data[r][c-1];
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * slope->data[r][c-1] * h*h*h;
                            }
                        }
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10) && !pcr::isMV(prod->data[r-1][c]))
                            {
                                float h = sd->data[r-1][c];
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * slope->data[r-1][c] * h*h*h;
                            }
                        }
                        if(c < map->nrCols()-1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(prod->data[r][c+1]))
                            {
                                float h = sd->data[r][c+1];
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * slope->data[r][c+1] * h*h*h;
                            }
                        }
                        if(r < map->nrRows()-1)
                        {
                            if((std::fabs(fracy1->data[r+1][c]) > 1e-10) && !pcr::isMV(prod->data[r+1][c]))
                            {
                                float h = sd->data[r+1][c];
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * slope->data[r+1][c] * h*h*h;
                            }
                        }

                        float A = dx*dx* prod->data[r][c];
                        float x0 = thickness->data[r][c];
                        float a = 0.0;
                        float b = dx*(slope->data[r][c]);
                        float cc= 0.0;//
                        if(do_accu)
                        {
                            a= mov->data[r][c] *dx*(w_x1 + w_x2 + w_y1 + w_y2);
                            cc = accq->data[r][c] * dx*dx;
                        }

                        //now solve A*Exp[-x/x0] + a *(x_upstream - x) - b x^3 + c = 0.0 for h
                        float x = std::max(0.001f,sd->data[r][c]);

                        for(int i = 0; i < NUM_ITERS_SOIL_RHAPSON; i++)
                        {
                            float h2 = x * x;
                            float xrel = x/x0;
                            float Aexp = A *exp(-xrel);
                            float fval = Aexp + a-b*h2*x + cc;
                            float fdval =  -(xrel) * Aexp -3.0 * b*h2;

                            if(x > 1000.0)
                            {
                                float fval1000 = A*exp(-1000.0/x0) + a - b * 1000000000.0 + cc;
                                if(fval1000 < 0.0)
                                {
                                    x = 1000.0;
                                    continue;
                                }
                            }
                            if(std::fabs(fdval)<1e-10)
                            {
                                break;
                            }
                            float xn = x - fval/fdval;
                            if(std::fabs(xn - x) < 1e-6)
                            {
                                break;
                            }
                            x = std::min(1e6f,std::max(1e-6f,xn));
                        }

                        sd->data[r][c] = x;

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = prod->data[r][c];
                    if(!pcr::isMV(v_points))
                    {
                        //get local production

                        //get all incoming movement
                        //quadratic with depth

                        //get all outgoing movement
                        //quadratic with depth

                        //eroion induced term, sqrt(norm(accuflux))

                        //get local soil balance

                        double w_x1 = 0.0;
                        double w_x2 = 0.0;
                        double w_y1 = 0.0;
                        double w_y2 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(prod->data[r][c-1]))
                            {
                                float h = sd->data[r][c-1];
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * slope->data[r][c-1] * h*h*h;
                            }
                        }
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10) && !pcr::isMV(prod->data[r-1][c]))
                            {
                                float h = sd->data[r-1][c];
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * slope->data[r-1][c] * h*h*h;
                            }
                        }
                        if(c < map->nrCols()-1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(prod->data[r][c+1]))
                            {
                                float h = sd->data[r][c+1];
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * slope->data[r][c+1] * h*h*h;
                            }
                        }
                        if(r < map->nrRows()-1)
                        {
                            if((std::fabs(fracy1->data[r+1][c]) > 1e-10) && !pcr::isMV(prod->data[r+1][c]))
                            {
                                float h = sd->data[r+1][c];
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * slope->data[r+1][c] * h*h*h;
                            }
                        }

                        float A = dx*dx * prod->data[r][c];
                        float x0 = thickness->data[r][c];
                        float a = 0.0;
                        float b = dx*(slope->data[r][c]);
                        float cc= 0.0;//
                        if(do_accu)
                        {
                            a= mov->data[r][c] *dx*(w_x1 + w_x2 + w_y1 + w_y2);;
                            cc = accq->data[r][c] * dx*dx;
                        }
                        //now solve A*Exp[-x/x0] + a - b h^3 + c = 0.0 for h
                        float x = std::max(0.001f,sd->data[r][c]);

                        for(int i = 0; i < NUM_ITERS_SOIL_RHAPSON; i++)
                        {
                            float h2 = x * x;
                            float xrel = x/x0;
                            float Aexp = A *exp(-xrel);
                            float fval = Aexp + a-b*h2*x + cc;
                            float fdval =  -(xrel) * Aexp -3.0 * b*h2;

                            if(x > 1000.0)
                            {
                                float fval1000 = A*exp(-1000.0/x0) + a - b * 1000000000.0 + cc;
                                if(fval1000 < 0.0)
                                {
                                    x = 1000.0;
                                    continue;
                                }
                            }

                            if(std::fabs(fdval)<1e-10)
                            {
                                break;
                            }
                            float xn = x - fval/fdval;
                            if(std::fabs(xn - x) < 1e-6)
                            {
                                break;
                            }
                            x = std::min(1e6f,std::max(1e-6f,xn));
                        }

                        sd->data[r][c] = x;
                    }


                }
            }
        }else
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = prod->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        //get local production

                        //get all incoming movement
                        //quadratic with depth

                        //get all outgoing movement
                        //quadratic with depth

                        //eroion induced term, sqrt(norm(accuflux))

                        //get local soil balance

                        double w_x1 = 0.0;
                        double w_x2 = 0.0;
                        double w_y1 = 0.0;
                        double w_y2 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(prod->data[r][c-1]))
                            {
                                float h = sd->data[r][c-1];
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * slope->data[r][c-1] * h*h*h;
                            }
                        }
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10) && !pcr::isMV(prod->data[r-1][c]))
                            {
                                float h = sd->data[r-1][c];
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * slope->data[r-1][c] * h*h*h;
                            }
                        }
                        if(c < map->nrCols()-1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(prod->data[r][c+1]))
                            {
                                float h = sd->data[r][c+1];
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * slope->data[r][c+1] * h*h*h;
                            }
                        }
                        if(r < map->nrRows()-1)
                        {
                            if((std::fabs(fracy1->data[r+1][c]) > 1e-10) && !pcr::isMV(prod->data[r+1][c]))
                            {
                                float h = sd->data[r+1][c];
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * slope->data[r+1][c] * h*h*h;
                            }
                        }

                        float A = dx*dx * prod->data[r][c];
                        float x0 = thickness->data[r][c];
                        float a = 0.0;//mov->data[r][c] *dx*(w_x1 + w_x2 + w_y1 + w_y2);
                        float b = dx*(slope->data[r][c]);
                        float cc= 0.0;//
                        if(do_accu)
                        {
                            a= mov->data[r][c] *dx*(w_x1 + w_x2 + w_y1 + w_y2);
                            cc= accq->data[r][c] * dx*dx;
                        }
                        //now solve A*Exp[-x/x0] + a - b h^3 + c = 0.0 for h
                        float x = std::max(0.001f,sd->data[r][c]);

                        for(int i = 0; i < NUM_ITERS_SOIL_RHAPSON; i++)
                        {
                            float h2 = x * x;
                            float xrel = x/x0;
                            float Aexp = A *exp(-xrel);
                            float fval = Aexp + a-b*h2*x + cc;
                            float fdval =  -(xrel) * Aexp -3.0 * b*h2;

                            if(x > 1000.0)
                            {
                                float fval1000 = A*exp(-1000.0/x0) + a - b * 1000000000.0 + cc;
                                if(fval1000 < 0.0)
                                {
                                    x = 1000.0;
                                    continue;
                                }
                            }

                            if(std::fabs(fdval)<1e-10)
                            {
                                break;
                            }
                            float xn = x - fval/fdval;
                            if(std::fabs(xn - x) < 1e-6)
                            {
                                break;
                            }
                            x = std::min(1e6f,std::max(1e-6f,xn));
                        }

                        sd->data[r][c] = x;

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = prod->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        //get local production

                        //get all incoming movement
                        //quadratic with depth

                        //get all outgoing movement
                        //quadratic with depth

                        //eroion induced term, sqrt(norm(accuflux))

                        //get local soil balance

                        double w_x1 = 0.0;
                        double w_x2 = 0.0;
                        double w_y1 = 0.0;
                        double w_y2 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(prod->data[r][c-1]))
                            {
                                float h = sd->data[r][c-1];
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * slope->data[r][c-1] * h*h*h;
                            }
                        }
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10) && !pcr::isMV(prod->data[r-1][c]))
                            {
                                float h = sd->data[r-1][c];
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * slope->data[r-1][c] * h*h*h;
                            }
                        }
                        if(c < map->nrCols()-1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(prod->data[r][c+1]))
                            {
                                float h = sd->data[r][c+1];
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * slope->data[r][c+1] * h*h*h;
                            }
                        }
                        if(r < map->nrRows()-1)
                        {
                            if((std::fabs(fracy1->data[r+1][c]) > 1e-10) && !pcr::isMV(prod->data[r+1][c]))
                            {
                                float h = sd->data[r+1][c];
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * slope->data[r+1][c] * h*h*h;
                            }
                        }

                        float A = dx*dx * prod->data[r][c];
                        float x0 = thickness->data[r][c];
                        float a = 0.0;
                        float b = dx*(slope->data[r][c]);
                        float cc= 0.0;//
                        if(do_accu)
                        {
                            a= mov->data[r][c] *dx*(w_x1 + w_x2 + w_y1 + w_y2);
                            cc = accq->data[r][c] * dx*dx;
                        }
                        //now solve A*Exp[-x/x0] + a - b h^3 + c = 0.0 for h
                        float x = std::max(0.001f,sd->data[r][c]);

                        for(int i = 0; i < NUM_ITERS_SOIL_RHAPSON; i++)
                        {
                            float h2 = x * x;
                            float xrel = x/x0;
                            float Aexp = A *exp(-xrel);
                            float fval = Aexp + a-b*h2*x + cc;
                            float fdval =  -(xrel) * Aexp -3.0 * b*h2;

                            if(x > 1000.0)
                            {
                                float fval1000 = A*exp(-1000.0/x0) + a - b * 1000000000.0 + cc;
                                if(fval1000 < 0.0)
                                {
                                    x = 1000.0;
                                    continue;
                                }
                            }

                            if(std::fabs(fdval)<1e-10)
                            {
                                break;
                            }
                            float xn = x - fval/fdval;
                            if(std::fabs(xn - x) < 1e-6)
                            {
                                break;
                            }
                            x = std::min(1e6f,std::max(1e-6f,xn));
                        }

                        sd->data[r][c] = x;
                    }


                }
            }

        }
        first = false;

    }

    if(do_accu)
    {
        delete accq;
    }
    delete material;
    delete slope;
    delete map;

    return sd;
}