#ifndef RASTERSTATISTICS_H
#define RASTERSTATISTICS_H


#include <algorithm>
#include "../geospatial/map/map.h"

inline double RasterCohensKappa(GeoMapf * Inventory,GeoMapf * Model, float threshold)
{
    if(!(Inventory->data.nr_rows() ==  Model->data.nr_rows() && Inventory->data.nr_cols() == Model->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match for Raster Cohens Kappa Caluclation");
        throw -1;
    }

    double n_yy = 0.0;
    double n_yn = 0.0;
    double n_ny = 0.0;
    double n_nn = 0.0;

    for(int r = 0; r < Model->data.nr_rows();r++)
    {
        for(int c = 0; c < Model->data.nr_cols();c++)
        {
            if(pcr::isMV(Model->data[r][c]) || pcr::isMV(Inventory->data[r][c]))
            {

            }else {

                if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  < threshold)
                {
                    n_nn += 1.0;

                }else if(Inventory->data[r][c] >= 0.5f && Model->data[r][c]  < threshold)
                {
                    n_yn += 1.0;

                }else if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  >= threshold)
                {
                    n_ny += 1.0;
                }else {

                    n_yy += 1.0;
                }

            }
        }
    }

    double total = n_nn + n_yn + n_ny + n_yy;
    if(total > 0.0)
    {
        double p_e = ((n_nn + n_ny)/total)* ((n_nn + n_yn)/total) + ((n_yy + n_ny)/total)* ((n_yy + n_yn)/total);
        double p_0 = ((n_yy + n_nn)/total);
        double cohens_kappa = (p_0 - p_e)/std::max(1e-10,1.0-p_e);
        return cohens_kappa;
    }else {
        return 0.0;
    }

}

inline double RasterContinuousCohensKappa(GeoMapf * Inventory,GeoMapf * Model, double threshold)
{

    if(!(Inventory->data.nr_rows() ==  Model->data.nr_rows() && Inventory->data.nr_cols() == Model->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match for continuous cohens kappa calculation");
        throw -1;
    }

    double n_yy = 0.0;
    double n_yn = 0.0;
    double n_ny = 0.0;
    double n_nn = 0.0;

    for(int r = 0; r < Model->data.nr_rows();r++)
    {
        for(int c = 0; c < Model->data.nr_cols();c++)
        {
            if(pcr::isMV(Model->data[r][c]) || pcr::isMV(Inventory->data[r][c]))
            {

            }else {

                if(Inventory->data[r][c] < 0.5f && Model->data[r][c] < threshold)
                {
                    float error = 0.5 * Model->data[r][c]/threshold;
                    n_nn += 1.0 - error;
                    n_ny += error;

                }else if(Inventory->data[r][c] >= 0.5f && Model->data[r][c]  < threshold)
                {
                    float error = 1.0 -0.5 * Model->data[r][c]/threshold;
                    n_yn += error;
                    n_yy += 1.0-error;

                }else if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  >= threshold)
                {
                    float error = 0.5 + 0.5 * (1.0-exp(-(Model->data[r][c] - threshold)));
                    n_ny += error;
                    n_nn += 1.0 - error;
                }else {

                    n_yy += 1.0;
                }

            }
        }
    }

    double total = n_nn + n_yn + n_ny + n_yy;
    if(total > 0.0)
    {
        double p_e = ((n_nn + n_ny)/total)* ((n_nn + n_yn)/total) + ((n_yy + n_ny)/total)* ((n_yy + n_yn)/total);
        double p_0 = ((n_yy + n_nn)/total);
        double cohens_kappa = (p_0 - p_e)/std::max(1e-10,1.0-p_e);
        return cohens_kappa;
    }else {
        return 0.0;
    }
}

inline double GetAverageFractionalDeviation(GeoMapf * q_obs, GeoMapf * q_model)
{
    if(!(q_obs->data.nr_rows() == q_model->data.nr_rows() && q_obs->data.nr_cols() == q_model->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match for raster accuracy calculation");
        throw -1;
    }
    double ratio_final = 0.0;
    double count = 0.0;
    for(int r = 0; r < q_model->data.nr_rows();r++)
    {
        for(int c = 0; c < q_model->data.nr_cols();c++)
        {
            if(!pcr::isMV(q_obs->data[r][c]) && !pcr::isMV(q_model->data[r][c]) && q_obs->data[r][c] > 1e-5)
            {
                double qobs = q_obs->data[r][c];
                double qmodel = q_model->data[r][c];
                std::cout << "compare discharge/wh for calibration " << qobs << " " << qmodel << std::endl;
                double ratio = std::max(qobs/std::max(1e-12,qmodel),
                                        qmodel/std::max(1e-12,qobs));
                ratio_final += ratio;
                count += 1.0;
            }
        }
    }
    if(count > 0.5){
        return std::max(0.0,(ratio_final/count)- 1.0) ;
    }
    return 0.0;
}

inline double RasterAccuracy(GeoMapf * Inventory,GeoMapf * Model, float threshold = 0.5)
{
    if(!(Inventory->data.nr_rows() ==  Model->data.nr_rows() && Inventory->data.nr_cols() == Model->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match for raster accuracy calculation");
        throw -1;
    }

    double n_yy = 0.0;
    double n_yn = 0.0;
    double n_ny = 0.0;
    double n_nn = 0.0;

    for(int r = 0; r < Model->data.nr_rows();r++)
    {
        for(int c = 0; c < Model->data.nr_cols();c++)
        {
            if(pcr::isMV(Model->data[r][c]) || pcr::isMV(Inventory->data[r][c]))
            {

            }else {

                if(Inventory->data[r][c] < 0.5 && Model->data[r][c]  < threshold)
                {
                    n_nn += 1.0;

                }else if(Inventory->data[r][c] >= 0.5f && Model->data[r][c]  < threshold)
                {
                    n_yn += 1.0;

                }else if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  >= threshold)
                {
                    n_ny += 1.0;
                }else {

                    n_yy += 1.0;
                }

            }
        }
    }

    double total = n_nn + n_yn + n_ny + n_yy;
    if(total > 0.0)
    {
        return (n_nn + n_yy)/total;
    }else {
        return 0.0;
    }

}

inline double RasterPrecisionRecall(GeoMapf * Inventory,GeoMapf * Model)
{
    if(!(Inventory->data.nr_rows() ==  Model->data.nr_rows() && Inventory->data.nr_cols() == Model->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match for precision recall calculation");
        throw -1;
    }

    double n_yy = 0.0;
    double n_yn = 0.0;
    double n_ny = 0.0;
    double n_nn = 0.0;

    for(int r = 0; r < Model->data.nr_rows();r++)
    {
        for(int c = 0; c < Model->data.nr_cols();c++)
        {
            if(pcr::isMV(Model->data[r][c]) || pcr::isMV(Inventory->data[r][c]))
            {

            }else {

                if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  < 0.5f)
                {
                    n_nn += 1.0;

                }else if(Inventory->data[r][c] >= 0.5f && Model->data[r][c]  < 0.5f)
                {
                    n_yn += 1.0;

                }else if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  >= 0.5f)
                {
                    n_ny += 1.0;
                }else {

                    n_yy += 1.0;
                }

            }
        }
    }

    double P = n_yy/std::max(1e-12,n_ny + n_yy);
    double R = n_yy/std::max(1e-12,n_ny + n_yn);

    return 2.0 * P *R/std::max(1e-12,P+R);

}


inline double RasterContinuousPrecisionRecall(GeoMapf * Inventory,GeoMapf * Model, double threshold)
{

    if(!(Inventory->data.nr_rows() ==  Model->data.nr_rows() && Inventory->data.nr_cols() == Model->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match continuous precision recall calculation");
        throw -1;
    }

    double n_yy = 0.0;
    double n_yn = 0.0;
    double n_ny = 0.0;
    double n_nn = 0.0;

    for(int r = 0; r < Model->data.nr_rows();r++)
    {
        for(int c = 0; c < Model->data.nr_cols();c++)
        {
            if(pcr::isMV(Model->data[r][c]) || pcr::isMV(Inventory->data[r][c]))
            {

            }else {

                if(Inventory->data[r][c] < 0.5f && Model->data[r][c] < threshold)
                {
                    float error = 0.5 * Model->data[r][c]/threshold;
                    n_nn += 1.0 - error;
                    n_ny += error;

                }else if(Inventory->data[r][c] >= 0.5f && Model->data[r][c]  < threshold)
                {
                    float error = 1.0 -0.5 * Model->data[r][c]/threshold;
                    n_yn += error;
                    n_yy += 1.0-error;

                }else if(Inventory->data[r][c] < 0.5f && Model->data[r][c]  >= threshold)
                {
                    float error = 0.5 + 0.5 * (1.0-exp(-(Model->data[r][c] - threshold)));
                    n_ny += error;
                    n_nn += 1.0 - error;
                }else {

                    n_yy += 1.0;
                }

            }
        }
    }

    double P = n_yy/std::max(1e-12,n_ny + n_yy);
    double R = n_yy/std::max(1e-12,n_ny + n_yn);

    return 2.0 * P *R/std::max(1e-12,P+R);

}

#endif // RASTERSTATISTICS_H
