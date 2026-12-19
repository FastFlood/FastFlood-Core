#ifndef FF_SPREADFLOWH
#define FF_SPREADFLOWH

extern "C++"
{
#include <vector>
#include <memory>
#include <mutex>
#include <algorithm>
}

    
    
    
inline double Combine_M2(double n_a,double avg_a, double M2_a, double n_b, double avg_b, double M2_b)
{
    double n = n_a + n_b;
    double delta = std::fabs(avg_b - avg_a);
    double M2 = M2_a + M2_b + std::fabs((delta * delta)/n) * std::fabs( n_a *n_b);

    return M2;
}


inline GeoMapf * SpreadFlowMD2VarianceSweep(GeoMapf * source ,GeoMapf * source_acc, GeoMapf * prop_avg, GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max = 0)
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

    GeoMapf *map = source->GetCopy0();


    GeoMapf * M2 = source->GetCopy0();

    //initialize the map with friction values

   /* #pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 0.0;
                mx1->data[r][c] = fracx1->data[r][c] * source->data[r][c];
                my1->data[r][c] = fracy1->data[r][c] * source->data[r][c];
                mx2->data[r][c] = fracx2->data[r][c] * source->data[r][c];
                my2->data[r][c] = fracy2->data[r][c] * source->data[r][c];

            }
        }
    }
*/
    float dx = map->cellSize();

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
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        //get all incoming weights

                        //get all incoming averages

                        //get all incoming M2 values

                        double w_x1 = 0.0;
                        double av_x1 = 0.0;
                        double m2_x1 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(source->data[r][c-1]))
                            {
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * source_acc->data[r][c-1];
                                av_x1 = prop_avg->data[r][c-1];
                                m2_x1 = std::fabs(fracx2->data[r][c-1]) * M2->data[r][c-1];
                            }
                        }

                        double w_x2 = 0.0;
                        double av_x2 = 0.0;
                        double m2_x2 = 0.0;
                        if(c < map->data.nr_cols() - 1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(source->data[r][c+1]))
                            {
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * source_acc->data[r][c+1];
                                av_x2 = prop_avg->data[r][c+1];
                                m2_x2 = std::fabs(fracx1->data[r][c+1]) * M2->data[r][c+1];
                            }
                        }

                        double w_y1 = 0.0;
                        double av_y1 = 0.0;
                        double m2_y1 = 0.0;
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10)  && !pcr::isMV(source->data[r-1][c]))
                            {
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * source_acc->data[r-1][c];
                                av_y1 = prop_avg->data[r-1][c];
                                m2_y1 = std::fabs(fracy2->data[r-1][c]) * M2->data[r-1][c];
                            }
                        }

                        double w_y2 = 0.0;
                        double av_y2 = 0.0;
                        double m2_y2 = 0.0;
                        if(r < map->data.nr_rows() - 1)
                        {
                            if((std::fabs(fracy1->data[r+1][c])  > 1e-10) && !pcr::isMV(source->data[r+1][c]))
                            {
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * source_acc->data[r+1][c];
                                av_y2 = prop_avg->data[r+1][c];
                                m2_y2 = std::fabs(fracy1->data[r+1][c]) *M2->data[r+1][c];
                            }
                        }

                        double w_x = 0.0;
                        double av_x= 0.0;
                        double m2_x = 0.0;
                        double w_y = 0.0;
                        double av_y = 0.0;
                        double m2_y = 0.0;

                        //Combine_M2(double n_a,double avg_a, double M2_a, double n_b, double avg_b, double M2_b)

                        //M2->data[r][c] = m2_x1 + m2_x2 + m2_y1 + m2_y2 + 1.0;



                        if((w_x1 > 1e-10) && (w_x2 >  1e-10))
                        {
                            w_x = w_x1 + w_x2;
                            av_x = (w_x1 * av_x1 + w_x2 * av_x2)/std::max(1e-12,w_x);
                            m2_x = Combine_M2(w_x1,av_x1, m2_x1, w_x2,av_x2,m2_x2);

                        }else if (w_x2 >  1e-10)
                        {
                            w_x = w_x2;
                            av_x = av_x2;
                            m2_x = m2_x2;
                        }else if (w_x1 >  1e-10)
                        {
                            w_x = w_x1;
                            av_x = av_x1;
                            m2_x = m2_x1;
                        }

                        if((w_y2 >  1e-10) && (w_y1 >  1e-10))
                        {
                            w_y = w_y1 + w_y2;
                            av_y = (w_y1 * av_y1 + w_y2 * av_y2)/std::max(1e-12,w_y);
                            m2_y = Combine_M2(w_y1,av_y1, m2_y1, w_y2,av_y2,m2_y2);

                        }else if (w_y2 >  1e-10)
                        {
                            w_y = w_y2;
                            av_y = av_y2;
                            m2_y = m2_y2;
                        }else if (w_y1 >  1e-10)
                        {
                            w_y = w_y1;
                            av_y = av_y1;
                            m2_y = m2_y1;
                        }

                        if((w_x >  1e-10) && (w_y >  1e-10))
                        {
                            M2->data[r][c] = Combine_M2(w_y,av_y, m2_y, w_x,av_x,m2_x);

                        }else if(w_x > 1e-10 )
                        {
                            M2->data[r][c] = m2_x + 1.0;

                        }else if(w_y >  1e-10)
                        {
                            M2->data[r][c] = m2_y + 1.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {
                        //get all incoming weights

                        //get all incoming averages

                        //get all incoming M2 values

                        double w_x1 = 0.0;
                        double av_x1 = 0.0;
                        double m2_x1 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(source->data[r][c-1]))
                            {
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * source_acc->data[r][c-1];
                                av_x1 = prop_avg->data[r][c-1];
                                m2_x1 = std::fabs(fracx2->data[r][c-1]) * M2->data[r][c-1];
                            }
                        }

                        double w_x2 = 0.0;
                        double av_x2 = 0.0;
                        double m2_x2 = 0.0;
                        if(c < map->data.nr_cols() - 1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(source->data[r][c+1]))
                            {
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * source_acc->data[r][c+1];
                                av_x2 = prop_avg->data[r][c+1];
                                m2_x2 = std::fabs(fracx1->data[r][c+1]) * M2->data[r][c+1];
                            }
                        }

                        double w_y1 = 0.0;
                        double av_y1 = 0.0;
                        double m2_y1 = 0.0;
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10)  && !pcr::isMV(source->data[r-1][c]))
                            {
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * source_acc->data[r-1][c];
                                av_y1 = prop_avg->data[r-1][c];
                                m2_y1 = std::fabs(fracy2->data[r-1][c]) * M2->data[r-1][c];
                            }
                        }

                        double w_y2 = 0.0;
                        double av_y2 = 0.0;
                        double m2_y2 = 0.0;
                        if(r < map->data.nr_rows() - 1)
                        {
                            if((std::fabs(fracy1->data[r+1][c])  > 1e-10) && !pcr::isMV(source->data[r+1][c]))
                            {
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * source_acc->data[r+1][c];
                                av_y2 = prop_avg->data[r+1][c];
                                m2_y2 = std::fabs(fracy1->data[r+1][c]) *M2->data[r+1][c];
                            }
                        }

                        double w_x = 0.0;
                        double av_x= 0.0;
                        double m2_x = 0.0;
                        double w_y = 0.0;
                        double av_y = 0.0;
                        double m2_y = 0.0;

                        //Combine_M2(double n_a,double avg_a, double M2_a, double n_b, double avg_b, double M2_b)

                        //M2->data[r][c] = m2_x1 + m2_x2 + m2_y1 + m2_y2 + 1.0;



                        if((w_x1 > 1e-10) && (w_x2 >  1e-10))
                        {
                            w_x = w_x1 + w_x2;
                            av_x = (w_x1 * av_x1 + w_x2 * av_x2)/std::max(1e-12,w_x);
                            m2_x = Combine_M2(w_x1,av_x1, m2_x1, w_x2,av_x2,m2_x2);

                        }else if (w_x2 >  1e-10)
                        {
                            w_x = w_x2;
                            av_x = av_x2;
                            m2_x = m2_x2;
                        }else if (w_x1 >  1e-10)
                        {
                            w_x = w_x1;
                            av_x = av_x1;
                            m2_x = m2_x1;
                        }

                        if((w_y2 >  1e-10) && (w_y1 >  1e-10))
                        {
                            w_y = w_y1 + w_y2;
                            av_y = (w_y1 * av_y1 + w_y2 * av_y2)/std::max(1e-12,w_y);
                            m2_y = Combine_M2(w_y1,av_y1, m2_y1, w_y2,av_y2,m2_y2);

                        }else if (w_y2 >  1e-10)
                        {
                            w_y = w_y2;
                            av_y = av_y2;
                            m2_y = m2_y2;
                        }else if (w_y1 >  1e-10)
                        {
                            w_y = w_y1;
                            av_y = av_y1;
                            m2_y = m2_y1;
                        }

                        if((w_x >  1e-10) && (w_y >  1e-10))
                        {
                            M2->data[r][c] = Combine_M2(w_y,av_y, m2_y, w_x,av_x,m2_x);

                        }else if(w_x > 1e-10 )
                        {
                            M2->data[r][c] = m2_x + 1.0;

                        }else if(w_y >  1e-10)
                        {
                            M2->data[r][c] = m2_y + 1.0;
                        }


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
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {
                        //get all incoming weights

                        //get all incoming averages

                        //get all incoming M2 values

                        double w_x1 = 0.0;
                        double av_x1 = 0.0;
                        double m2_x1 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(source->data[r][c-1]))
                            {
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * source_acc->data[r][c-1];
                                av_x1 = prop_avg->data[r][c-1];
                                m2_x1 = std::fabs(fracx2->data[r][c-1]) * M2->data[r][c-1];
                            }
                        }

                        double w_x2 = 0.0;
                        double av_x2 = 0.0;
                        double m2_x2 = 0.0;
                        if(c < map->data.nr_cols() - 1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(source->data[r][c+1]))
                            {
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * source_acc->data[r][c+1];
                                av_x2 = prop_avg->data[r][c+1];
                                m2_x2 = std::fabs(fracx1->data[r][c+1]) * M2->data[r][c+1];
                            }
                        }

                        double w_y1 = 0.0;
                        double av_y1 = 0.0;
                        double m2_y1 = 0.0;
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10)  && !pcr::isMV(source->data[r-1][c]))
                            {
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * source_acc->data[r-1][c];
                                av_y1 = prop_avg->data[r-1][c];
                                m2_y1 = std::fabs(fracy2->data[r-1][c]) * M2->data[r-1][c];
                            }
                        }

                        double w_y2 = 0.0;
                        double av_y2 = 0.0;
                        double m2_y2 = 0.0;
                        if(r < map->data.nr_rows() - 1)
                        {
                            if((std::fabs(fracy1->data[r+1][c])  > 1e-10) && !pcr::isMV(source->data[r+1][c]))
                            {
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * source_acc->data[r+1][c];
                                av_y2 = prop_avg->data[r+1][c];
                                m2_y2 = std::fabs(fracy1->data[r+1][c]) *M2->data[r+1][c];
                            }
                        }

                        double w_x = 0.0;
                        double av_x= 0.0;
                        double m2_x = 0.0;
                        double w_y = 0.0;
                        double av_y = 0.0;
                        double m2_y = 0.0;

                        //Combine_M2(double n_a,double avg_a, double M2_a, double n_b, double avg_b, double M2_b)

                        //M2->data[r][c] = m2_x1 + m2_x2 + m2_y1 + m2_y2 + 1.0;



                        if((w_x1 > 1e-10) && (w_x2 >  1e-10))
                        {
                            w_x = w_x1 + w_x2;
                            av_x = (w_x1 * av_x1 + w_x2 * av_x2)/std::max(1e-12,w_x);
                            m2_x = Combine_M2(w_x1,av_x1, m2_x1, w_x2,av_x2,m2_x2);

                        }else if (w_x2 >  1e-10)
                        {
                            w_x = w_x2;
                            av_x = av_x2;
                            m2_x = m2_x2;
                        }else if (w_x1 >  1e-10)
                        {
                            w_x = w_x1;
                            av_x = av_x1;
                            m2_x = m2_x1;
                        }

                        if((w_y2 >  1e-10) && (w_y1 >  1e-10))
                        {
                            w_y = w_y1 + w_y2;
                            av_y = (w_y1 * av_y1 + w_y2 * av_y2)/std::max(1e-12,w_y);
                            m2_y = Combine_M2(w_y1,av_y1, m2_y1, w_y2,av_y2,m2_y2);

                        }else if (w_y2 >  1e-10)
                        {
                            w_y = w_y2;
                            av_y = av_y2;
                            m2_y = m2_y2;
                        }else if (w_y1 >  1e-10)
                        {
                            w_y = w_y1;
                            av_y = av_y1;
                            m2_y = m2_y1;
                        }

                        if((w_x >  1e-10) && (w_y >  1e-10))
                        {
                            M2->data[r][c] = Combine_M2(w_y,av_y, m2_y, w_x,av_x,m2_x);

                        }else if(w_x > 1e-10 )
                        {
                            M2->data[r][c] = m2_x + 1.0;

                        }else if(w_y >  1e-10)
                        {
                            M2->data[r][c] = m2_y + 1.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {
                        //get all incoming weights

                        //get all incoming averages

                        //get all incoming M2 values

                        double w_x1 = 0.0;
                        double av_x1 = 0.0;
                        double m2_x1 = 0.0;
                        if(c > 0)
                        {
                            if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(source->data[r][c-1]))
                            {
                                w_x1 = std::fabs(fracx2->data[r][c-1]) * source_acc->data[r][c-1];
                                av_x1 = prop_avg->data[r][c-1];
                                m2_x1 = std::fabs(fracx2->data[r][c-1]) * M2->data[r][c-1];
                            }
                        }

                        double w_x2 = 0.0;
                        double av_x2 = 0.0;
                        double m2_x2 = 0.0;
                        if(c < map->data.nr_cols() - 1)
                        {
                            if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(source->data[r][c+1]))
                            {
                                w_x2 = std::fabs(fracx1->data[r][c+1]) * source_acc->data[r][c+1];
                                av_x2 = prop_avg->data[r][c+1];
                                m2_x2 = std::fabs(fracx1->data[r][c+1]) * M2->data[r][c+1];
                            }
                        }

                        double w_y1 = 0.0;
                        double av_y1 = 0.0;
                        double m2_y1 = 0.0;
                        if(r > 0)
                        {
                            if((std::fabs(fracy2->data[r-1][c]) > 1e-10)  && !pcr::isMV(source->data[r-1][c]))
                            {
                                w_y1 = std::fabs(fracy2->data[r-1][c]) * source_acc->data[r-1][c];
                                av_y1 = prop_avg->data[r-1][c];
                                m2_y1 = std::fabs(fracy2->data[r-1][c]) * M2->data[r-1][c];
                            }
                        }

                        double w_y2 = 0.0;
                        double av_y2 = 0.0;
                        double m2_y2 = 0.0;
                        if(r < map->data.nr_rows() - 1)
                        {
                            if((std::fabs(fracy1->data[r+1][c])  > 1e-10) && !pcr::isMV(source->data[r+1][c]))
                            {
                                w_y2 = std::fabs(fracy1->data[r+1][c]) * source_acc->data[r+1][c];
                                av_y2 = prop_avg->data[r+1][c];
                                m2_y2 = std::fabs(fracy1->data[r+1][c]) *M2->data[r+1][c];
                            }
                        }

                        double w_x = 0.0;
                        double av_x= 0.0;
                        double m2_x = 0.0;
                        double w_y = 0.0;
                        double av_y = 0.0;
                        double m2_y = 0.0;

                        //Combine_M2(double n_a,double avg_a, double M2_a, double n_b, double avg_b, double M2_b)

                        //M2->data[r][c] = m2_x1 + m2_x2 + m2_y1 + m2_y2 + 1.0;



                        if((w_x1 > 1e-10) && (w_x2 >  1e-10))
                        {
                            w_x = w_x1 + w_x2;
                            av_x = (w_x1 * av_x1 + w_x2 * av_x2)/std::max(1e-12,w_x);
                            m2_x = Combine_M2(w_x1,av_x1, m2_x1, w_x2,av_x2,m2_x2);

                        }else if (w_x2 >  1e-10)
                        {
                            w_x = w_x2;
                            av_x = av_x2;
                            m2_x = m2_x2;
                        }else if (w_x1 >  1e-10)
                        {
                            w_x = w_x1;
                            av_x = av_x1;
                            m2_x = m2_x1;
                        }

                        if((w_y2 >  1e-10) && (w_y1 >  1e-10))
                        {
                            w_y = w_y1 + w_y2;
                            av_y = (w_y1 * av_y1 + w_y2 * av_y2)/std::max(1e-12,w_y);
                            m2_y = Combine_M2(w_y1,av_y1, m2_y1, w_y2,av_y2,m2_y2);

                        }else if (w_y2 >  1e-10)
                        {
                            w_y = w_y2;
                            av_y = av_y2;
                            m2_y = m2_y2;
                        }else if (w_y1 >  1e-10)
                        {
                            w_y = w_y1;
                            av_y = av_y1;
                            m2_y = m2_y1;
                        }

                        if((w_x >  1e-10) && (w_y >  1e-10))
                        {
                            M2->data[r][c] = Combine_M2(w_y,av_y, m2_y, w_x,av_x,m2_x);

                        }else if(w_x > 1e-10 )
                        {
                            M2->data[r][c] = m2_x + 1.0;

                        }else if(w_y >  1e-10)
                        {
                            M2->data[r][c] = m2_y + 1.0;
                        }

                    }


                }
            }

        }
        first = false;

    }

    #pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = M2->data[r][c]/std::max(1e-12f,source_acc->data[r][c]);
            }
        }
    }

    delete M2;

    return map;

}


inline GeoMapf * SpreadFlowMD2CulvertSweep(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max ,GeoMapf * CULVERTID, std::vector<float>  &CULVERTFRAC, std::vector<int>  CULVERTRS, std::vector<int>  CULVERTCS, std::vector<int>  CULVERTRT, std::vector<int> CULVERTCT)
{
    //printf("start spread flow md2 %f %f %f \n", source->cellSizeX(), source->cellSizeY(), source->cellSize());
    //MaskedRaster<float> raster_data(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    //printf("start spread flow md22 \n");
    
	GeoMapf *mx1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data2();
    GeoMapf *mx2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data3(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data4(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //MaskedRaster<float> raster_data5(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //printf("start spread flow md23\n");
    

    //initialize the map with friction values

    //#pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 0.0;
                mx1->data[r][c] = fracx1->data[r][c] * source->data[r][c];
                my1->data[r][c] = fracy1->data[r][c] * source->data[r][c];
                mx2->data[r][c] = fracx2->data[r][c] * source->data[r][c];
                my2->data[r][c] = fracy2->data[r][c] * source->data[r][c];

            }
        }
    }

    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter ++;
        change = false;

        if(iter%2 == 0)
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                           //FF::cout << "culvert cell found " << r << " " << c <<  std::endl;

                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }
                            
                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] * 1.0;
                                //FF::coutI << "culverts " << r << " " << c << " " << qtoth << " " << frac_culv << "  target " << target_r << "  " << target_c << std::endl;


                                add += qtoth * frac_culv;

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                            }

                        }




                        if((r+1 < map->data.nr_rows()) && myf2 > 1e-10)
                        {
                            {
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;
                                map->data[r][c] += myf2;

                            }

                            my2->data[r][c] = 0.0;
                        }

                        if((c+1 < map->data.nr_cols()) && mxf2 > 1e-10)
                        {
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;
                                map->data[r][c] += mxf2;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                           //FF::cout << "culvert cell found " << r << " " << c <<  std::endl;

                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }
                            
                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] * 1.0;

                                add += qtoth * frac_culv;

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                            }

                        }

                        if((r-1 > -1) && myf1 < -1e-10)
                        {
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;
                                map->data[r][c] -= myf1;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if((c-1 > -1) && mxf1 < -1e-10)
                        {
                            {
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;
                                map->data[r][c] -= mxf1;

                            }

                            mx1->data[r][c] = 0.0;
                        }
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
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                           //FF::cout << "culvert cell found " << r << " " << c <<  std::endl;

                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }
                            
                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] * 1.0;

                                add += qtoth * frac_culv;

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                            }

                        }

                        if((r+1 < map->data.nr_rows()) && myf2 > 1e-10)
                        {
                            {
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;
                                map->data[r][c] += myf2;

                            }

                            my2->data[r][c] = 0.0;
                        }
                        if((c-1 > -1) && mxf1 < -1e-10)
                        {
                            {
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;
                                map->data[r][c] -= mxf1;

                            }

                            mx1->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                           //FF::cout << "culvert cell found " << r << " " << c <<  std::endl;

                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }
                            
                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] * 1.0;

                                add += qtoth * frac_culv;

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                            }

                        }

                        if((r-1 > -1) && myf1 < -1e-10)
                        {
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;
                                map->data[r][c] -= myf1;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if((c+1 < map->data.nr_cols()) && mxf2 > 1e-10)
                        {
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;
                                map->data[r][c] += mxf2;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }


                }
            }

        }
        first = false;

    }

    delete mx1;
    delete my1;
    delete mx2;
    delete my2;

    //printf("start spread flow md24\n");
    
	
    return map;

}


/*
 * Flow accumulation in a fixed processing order
 *
 * The flow fractions (fracx1 <= 0 to the left, fracx2 >= 0 to the right, fracy1 <= 0 up, fracy2 >= 0 down) come from a
 * monotonic elevation model, so water only moves downhill and the flow network has no loops. Processing the cells in
 * topological order (every cell after all cells that send water to it) gives each cell its complete inflow before it
 * passes it on, so one pass gives the result the alternating sweeps of SpreadFlowMD2Sweep converge to. The sweeps need
 * an extra pair for every change of flow direction along a path and stop after iter_max iterations, which could leave
 * long meandering rivers incomplete.
 * The order depends only on the fractions, so it is built once (BuildFlowOrder, Kahn's algorithm) and can be shared by
 * all accumulations with the same fractions (RegisterFlowOrder). When the fractions do contain a loop (not every cell
 * gets an order), the sweeps are used instead.
 */
struct FFFlowOrder
{
    int rows = 0;
    int cols = 0;
    std::vector<int> order;   //cell index (r * cols + c) in processing order
    bool complete = false;    //all cells ordered (no loops)
};

//the four flow fractions of a cell, missing values count as no flow
inline void GetFlowFractions(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int r, int c, float &fx1, float &fx2, float &fy1, float &fy2)
{
    fx1 = fracx1->data[r][c];
    fx2 = fracx2->data[r][c];
    fy1 = fracy1->data[r][c];
    fy2 = fracy2->data[r][c];
    if(pcr::isMV(fx1)) fx1 = 0.0f;
    if(pcr::isMV(fx2)) fx2 = 0.0f;
    if(pcr::isMV(fy1)) fy1 = 0.0f;
    if(pcr::isMV(fy2)) fy2 = 0.0f;
}

inline std::shared_ptr<FFFlowOrder> BuildFlowOrder(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2)
{
    std::shared_ptr<FFFlowOrder> fo = std::make_shared<FFFlowOrder>();
    int rows = fracx1->data.nr_rows();
    int cols = fracx1->data.nr_cols();
    fo->rows = rows;
    fo->cols = cols;
    int n = rows * cols;
    std::vector<unsigned char> indeg(n,0);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float fx1, fx2, fy1, fy2;
            GetFlowFractions(fracx1,fracx2,fracy1,fracy2,r,c,fx1,fx2,fy1,fy2);
            if(fx2 > 0.0f && c+1 < cols) indeg[r * cols + c+1]++;
            if(fx1 < 0.0f && c-1 > -1) indeg[r * cols + c-1]++;
            if(fy2 > 0.0f && r+1 < rows) indeg[(r+1) * cols + c]++;
            if(fy1 < 0.0f && r-1 > -1) indeg[(r-1) * cols + c]++;
        }
    }
    fo->order.reserve(n);
    for(int i = 0; i < n; i++)
    {
        if(indeg[i] == 0)
        {
            fo->order.push_back(i);
        }
    }
    //the order vector itself is the queue
    for(size_t k = 0; k < fo->order.size(); k++)
    {
        int i = fo->order[k];
        int r = i / cols;
        int c = i % cols;
        float fx1, fx2, fy1, fy2;
        GetFlowFractions(fracx1,fracx2,fracy1,fracy2,r,c,fx1,fx2,fy1,fy2);
        if(fx2 > 0.0f && c+1 < cols){ int j = i + 1; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(fx1 < 0.0f && c-1 > -1){ int j = i - 1; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(fy2 > 0.0f && r+1 < rows){ int j = i + cols; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(fy1 < 0.0f && r-1 > -1){ int j = i - cols; if(--indeg[j] == 0) fo->order.push_back(j); }
    }
    fo->complete = ((int)(fo->order.size()) == n);
    return fo;
}

//the processing orders shared by all accumulations with the same fractions (see RegisterFlowOrder): one per set of
//fractions, so runs of a model at the same time keep their own
struct FFFlowOrderEntry
{
    GeoMapf * key[4] = {nullptr,nullptr,nullptr,nullptr};
    std::shared_ptr<FFFlowOrder> order;
    std::vector<int> link_key;            //culvert links of the linked order
    std::shared_ptr<FFFlowOrder> linked;  //the order with culvert links (see GetFlowOrderLinked)

    bool Is(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2) const
    {
        return key[0] == fracx1 && key[1] == fracx2 && key[2] == fracy1 && key[3] == fracy2 && order
                && order->rows == fracx1->data.nr_rows() && order->cols == fracx1->data.nr_cols();
    }
};
struct FFFlowOrderRegistry
{
    std::mutex m;
    std::vector<FFFlowOrderEntry> entries;

    FFFlowOrderEntry * Find(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2)
    {
        for(FFFlowOrderEntry & e : entries)
        {
            if(e.Is(fracx1,fracx2,fracy1,fracy2)) return &e;
        }
        return nullptr;
    }
};
inline FFFlowOrderRegistry & GetFlowOrderRegistry()
{
    static FFFlowOrderRegistry reg;
    return reg;
}

/*
 * @brief
 * Build the processing order of a set of flow fractions once, for all following calls of SpreadFlowMD2 with exactly these
 * fraction maps. The fractions must not change until ReleaseFlowOrder is called with them (call it before changing or
 * deleting them; FFFlowOrderRegistration does both).
 */
inline void RegisterFlowOrder(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2)
{
    std::shared_ptr<FFFlowOrder> fo = BuildFlowOrder(fracx1,fracx2,fracy1,fracy2);
    FFFlowOrderRegistry & reg = GetFlowOrderRegistry();
    std::lock_guard<std::mutex> lock(reg.m);
    reg.entries.erase(std::remove_if(reg.entries.begin(),reg.entries.end(),[&](const FFFlowOrderEntry & e)
        { return e.key[0] == fracx1 && e.key[1] == fracx2 && e.key[2] == fracy1 && e.key[3] == fracy2; }),reg.entries.end());
    FFFlowOrderEntry e;
    e.key[0] = fracx1;
    e.key[1] = fracx2;
    e.key[2] = fracy1;
    e.key[3] = fracy2;
    e.order = fo;
    reg.entries.push_back(std::move(e));
}
inline void ReleaseFlowOrder(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2)
{
    FFFlowOrderRegistry & reg = GetFlowOrderRegistry();
    std::lock_guard<std::mutex> lock(reg.m);
    reg.entries.erase(std::remove_if(reg.entries.begin(),reg.entries.end(),[&](const FFFlowOrderEntry & e)
        { return e.key[0] == fracx1 && e.key[1] == fracx2 && e.key[2] == fracy1 && e.key[3] == fracy2; }),reg.entries.end());
}
//the order of a set of fractions while it exists: registered when made, released by Release() or at the end of its scope
class FFFlowOrderRegistration
{
public:
    FFFlowOrderRegistration(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2) : m_Key{fracx1,fracx2,fracy1,fracy2}
    {
        RegisterFlowOrder(fracx1,fracx2,fracy1,fracy2);
    }
    ~FFFlowOrderRegistration() { Release(); }
    void Release()
    {
        if(m_Key[0] == nullptr) return;
        ReleaseFlowOrder(m_Key[0],m_Key[1],m_Key[2],m_Key[3]);
        m_Key[0] = m_Key[1] = m_Key[2] = m_Key[3] = nullptr;
    }
    FFFlowOrderRegistration(const FFFlowOrderRegistration &) = delete;
    FFFlowOrderRegistration & operator=(const FFFlowOrderRegistration &) = delete;
private:
    GeoMapf * m_Key[4];
};
//the registered order for these fractions, or a new one
inline std::shared_ptr<FFFlowOrder> GetFlowOrder(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2)
{
    {
        FFFlowOrderRegistry & reg = GetFlowOrderRegistry();
        std::lock_guard<std::mutex> lock(reg.m);
        if(FFFlowOrderEntry * e = reg.Find(fracx1,fracx2,fracy1,fracy2))
        {
            return e->order;
        }
    }
    return BuildFlowOrder(fracx1,fracx2,fracy1,fracy2);
}

//accumulation by alternating sweeps until nothing changes (the original method, see SpreadFlowMD2)
inline GeoMapf * SpreadFlowMD2Sweep(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max = 0)
{
    //printf("start spread flow md2 %f %f %f \n", source->cellSizeX(), source->cellSizeY(), source->cellSize());
    //MaskedRaster<float> raster_data(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    //printf("start spread flow md22 \n");
    
	GeoMapf *mx1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data2();
    GeoMapf *mx2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data3(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data4(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //MaskedRaster<float> raster_data5(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //printf("start spread flow md23\n");
    

    //initialize the map with friction values

    //#pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 0.0;
                mx1->data[r][c] = fracx1->data[r][c] * source->data[r][c];
                my1->data[r][c] = fracy1->data[r][c] * source->data[r][c];
                mx2->data[r][c] = fracx2->data[r][c] * source->data[r][c];
                my2->data[r][c] = fracy2->data[r][c] * source->data[r][c];

            }
        }
    }

    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter ++;
        change = false;

        if(iter%2 == 0)
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];
                        map->data[r][c] += std::max(0.0f,myf2);
                        map->data[r][c] += std::max(0.0f,mxf2);
                        if((r+1 < map->data.nr_rows()) && myf2 > 1e-10)
                        {
                            {
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;
                            }
                        }
                        if((c+1 < map->data.nr_cols()) && mxf2 > 1e-10)
                        {
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;
                            }
                        }

                        my2->data[r][c] = 0.0;
                        mx2->data[r][c] = 0.0;
                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];
                        map->data[r][c] -= std::min(0.0f,myf1);
                        map->data[r][c] -= std::min(0.0f,mxf1);

                        if((r-1 > -1) && myf1 < -1e-10)
                        {
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                        }

                        if((c-1 > -1) && mxf1 < -1e-10)
                        {
                            {
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                        }
                        my1->data[r][c] = 0.0;
                        mx1->data[r][c] = 0.0;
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
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];
                        map->data[r][c] += std::max(0.0f,myf2);
                        map->data[r][c] -= std::min(0.0f,mxf1);
                        if((r+1 < map->data.nr_rows()) && myf2 > 1e-10)
                        {
                            {
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                        }
                        if((c-1 > -1) && mxf1 < -1e-10)
                        {
                            {
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                        }
                        my2->data[r][c] = 0.0;
                        mx1->data[r][c] = 0.0;

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];
                        map->data[r][c] += std::max(0.0f,mxf2);
                        map->data[r][c] -= std::min(0.0f,myf1);
                        if((r-1 > -1) && myf1 < -1e-10)
                        {
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                        }

                        if((c+1 < map->data.nr_cols()) && mxf2 > 1e-10)
                        {
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                        }

                        my1->data[r][c] = 0.0;
                        mx2->data[r][c] = 0.0;
                    }


                }
            }

        }
        first = false;

    }

    delete mx1;
    delete my1;
    delete mx2;
    delete my2;

    //printf("start spread flow md24\n");
    
	
    return map;

}

/*
 * @brief
 * Flow accumulation of source along the flow fractions: the value of a cell is all water that leaves it, the source of
 * the cell plus everything that flows in, times the sum of its outgoing fractions (as SpreadFlowMD2Sweep: flow over the
 * edge of the grid is counted in the cell, flow below 1e-10 is not passed on, flow into missing values is lost).
 * Computed in one pass in topological order (see FFFlowOrder), with the same result as the converged sweeps up to
 * rounding (the order of the additions differs). iter_max is only used when the fractions contain a loop and the sweeps
 * are used instead.
 */
inline GeoMapf * SpreadFlowMD2(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max = 0)
{
    std::shared_ptr<FFFlowOrder> fo = GetFlowOrder(fracx1,fracx2,fracy1,fracy2);
    if(!fo || !fo->complete || fo->rows != source->data.nr_rows() || fo->cols != source->data.nr_cols())
    {
        return SpreadFlowMD2Sweep(source,fracx1,fracx2,fracy1,fracy2,iter_max);
    }

    int rows = fo->rows;
    int cols = fo->cols;
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());

    //water arriving in each cell
    std::vector<float> inflow(((size_t)(rows)) * ((size_t)(cols)),0.0f);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = 0.0;
            }
        }
    }

    for(int i : fo->order)
    {
        int r = i / cols;
        int c = i % cols;
        float v_points = source->data[r][c];
        if(pcr::isMV(v_points))
        {
            continue;
        }
        float t = v_points + inflow[i];
        float fx1, fx2, fy1, fy2;
        GetFlowFractions(fracx1,fracx2,fracy1,fracy2,r,c,fx1,fx2,fy1,fy2);
        float mxf1 = fx1 * t;
        float myf1 = fy1 * t;
        float mxf2 = fx2 * t;
        float myf2 = fy2 * t;

        map->data[r][c] += std::max(0.0f,myf2);
        map->data[r][c] += std::max(0.0f,mxf2);
        map->data[r][c] -= std::min(0.0f,myf1);
        map->data[r][c] -= std::min(0.0f,mxf1);

        if(r+1 < rows && myf2 > 1e-10)
        {
            inflow[i + cols] += myf2;
        }
        if(c+1 < cols && mxf2 > 1e-10)
        {
            inflow[i + 1] += mxf2;
        }
        if(r-1 > -1 && myf1 < -1e-10)
        {
            inflow[i - cols] -= myf1;
        }
        if(c-1 > -1 && mxf1 < -1e-10)
        {
            inflow[i - 1] -= mxf1;
        }
    }
    return map;
}



inline GeoMapf * SpreadFlowMD2DepressionSweep(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max, GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, bool store_depressionvol, float scale_in, GeoMapf* scale_adjust_mask, float scale_adjust_scale)
{

    //FF::cout << "spread with depression "<< DEPRESSIONVOLS.size() << " " << DEPRESSIONCVOLS.size() << " " << std::endl;

    std::vector<float> temp;
    std::vector<float> *DEPRESSIONCVOLSH;
    if(!store_depressionvol)
    {
        for(int i = 0; i < DEPRESSIONCVOLS.size(); i++)
        {
            temp.push_back(0.0);
        }
        DEPRESSIONCVOLSH = &temp;
    }else
    {
        DEPRESSIONCVOLSH = &DEPRESSIONCVOLS;
    }
    //FF::cout << "spread with depression "<< DEPRESSIONVOLS.size() << " " << DEPRESSIONCVOLS.size() << " " << DEPRESSIONCVOLSH->size() << std::endl;


    GeoMapf *mx1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data2();
    GeoMapf *mx2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data3(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data4(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //MaskedRaster<float> raster_data5(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    

    //initialize the map with friction values

    //#pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 0.0;
                mx1->data[r][c] = fracx1->data[r][c] * source->data[r][c];
                my1->data[r][c] = fracy1->data[r][c] * source->data[r][c];
                mx2->data[r][c] = fracx2->data[r][c] * source->data[r][c];
                my2->data[r][c] = fracy2->data[r][c] * source->data[r][c];

            }
        }
    }

    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
        iter ++;
        change = false;

        if(iter%2 == 0)
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float scale = scale_in;
                    if(scale_adjust_mask)
                    {
                        float area = scale_adjust_mask->data[r][c]*scale_adjust_scale*scale_adjust_scale;
                        scale = std::max(scale,sqrt(area));
                    }
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];


                        if(myf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,myf2)*scale < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,myf2*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,myf2*scale) * (frac_depr);

                                        myf2 = myf2 * (1.0-frac_depr);
                                    }
                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                }
                               
                            }

                            map->data[r][c] += myf2;
                            if((r+1 < map->data.nr_rows()))
                            {
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                            my2->data[r][c] = 0.0;
                        }

                        if( mxf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,mxf2)*scale < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,mxf2*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,mxf2*scale) *  (frac_depr);

                                        mxf2 = mxf2 * (1.0-frac_depr);
                                    }
                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                    }
                            }

                            map->data[r][c] += mxf2;
                            if((c+1 < map->data.nr_cols()))
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float scale = scale_in;
                    if(scale_adjust_mask)
                    {
                        float area = scale_adjust_mask->data[r][c]*scale_adjust_scale*scale_adjust_scale;
                        scale = std::max(scale,sqrt(area));
                    }
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];



                        if( myf1 < -1e-10)
                        {

                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                 if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,-myf1)*scale < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-myf1*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-myf1*scale) *  (frac_depr);

                                        myf1 = myf1 * (1.0-frac_depr);
                                    }

                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                }
                            }
                            map->data[r][c] -= myf1;
                            if((r-1 > -1))
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if(mxf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                 if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,-mxf1)*scale < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-mxf1*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-mxf1*scale) *  (frac_depr);

                                        mxf1 = mxf1 * (1.0-frac_depr);
                                    }
                                }else{
                                        //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                    }
                            }
                            map->data[r][c] -= mxf1;
                            if((c-1 > -1))
                            {

                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                            mx1->data[r][c] = 0.0;
                        }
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
                    float scale = scale_in;
                    if(scale_adjust_mask)
                    {
                        float area = scale_adjust_mask->data[r][c]*scale_adjust_scale*scale_adjust_scale;
                        scale = std::max(scale,sqrt(area));
                    }
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];


                        if(myf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                
                                 if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,myf2*scale) < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,myf2*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,myf2*scale) *  (frac_depr);

                                        myf2 = myf2 * (1.0-frac_depr);
                                    }
                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                }
                            }
                            map->data[r][c] += myf2;
                            if((r+1 < map->data.nr_rows())){
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                            my2->data[r][c] = 0.0;
                        }
                        if(mxf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                               
                                 if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                     float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,-mxf1*scale) < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-mxf1*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-mxf1*scale) *  (frac_depr);

                                        mxf1 = mxf1 * (1.0-frac_depr);
                                    }
                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                }
                            }
                            map->data[r][c] -= mxf1;
                            if((c-1 > -1)){
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                            mx1->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float scale = scale_in;
                    if(scale_adjust_mask)
                    {
                        float area = scale_adjust_mask->data[r][c]*scale_adjust_scale*scale_adjust_scale;
                        scale = std::max(scale,sqrt(area));
                    }
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];



                        if(myf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                
                                 if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,-myf1*scale) < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-myf1*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-myf1*scale) *  (frac_depr);

                                        myf1 = myf1 * (1.0-frac_depr);
                                    }
                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                }
                            }
                            map->data[r][c] -= myf1;
                            if((r-1 > -1))
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if(mxf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                
                                 if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
                                {
                                    float vol = DEPRESSIONVOLS.at(id);
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    if(cvol < vol - 0.0001)
                                    {
                                        if(std::max(0.0f,mxf2)*scale < vol - cvol)
                                        {
                                            frac_depr = 1.0;
                                        }else
                                        {
                                            frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,mxf2*scale));
                                        }

                                        DEPRESSIONCVOLSH->at(id) += std::max(0.0f,mxf2*scale) *  (frac_depr);

                                        mxf2 = mxf2 * (1.0-frac_depr);
                                    }
                                }else{
                                    //FF::cout << "depression id not found " << id << "  " << DEPRESSIONVOLS.size() << std::endl;
                                }
                            }

                            map->data[r][c] += mxf2;
                            if((c+1 < map->data.nr_cols())){
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }


                }
            }

        }
        first = false;

    }

    delete mx1;
    delete my1;
    delete mx2;
    delete my2;

    return map;

}



inline GeoMapf * SpreadFlowMD2DepressionReservoirSweep(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max, GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, bool store_depressionvol, GeoMapf * RESERVOIRID, std::vector<float> & RESERVOIRCVOLS, std::vector<float> & RESERVOIRINFLOW, std::vector<float> & RESERVOIRCAPPASS, std::vector<float> &RESERVOIRCAP, float scale)
{

    FF::cout << "reservoirID map " << RESERVOIRID << " " <<  DEPRESSIONID <<  std::endl;

    //writeRaster(*RESERVOIRID,"resid.tif");
    //writeRaster(*DEPRESSIONID,"deprid.tif");

    FF::cout << "spread with depression and reservoir"<< DEPRESSIONVOLS.size() << " " << DEPRESSIONCVOLS.size() << " " <<RESERVOIRCVOLS.size() << " " << RESERVOIRCAP.size() <<  std::endl;

    std::vector<float> temp;
    std::vector<float> temp2;
    std::vector<float> *DEPRESSIONCVOLSH;
    std::vector<float> *RESERVOIRCVOLSH;
    if(!store_depressionvol)
    {
        for(int i = 0; i < DEPRESSIONCVOLS.size(); i++)
        {
            temp.push_back(0.0);
            
        }
        for(int i = 0; i < RESERVOIRCVOLS.size(); i++)
        {
            FF::cout << "capacity " << i << " " << RESERVOIRCAP.at(i) << " " << RESERVOIRCAPPASS.at(i) << std::endl;
            temp2.push_back(RESERVOIRCVOLS.at(i));
        }
        DEPRESSIONCVOLSH = &temp;
        RESERVOIRCVOLSH = &temp2;
    }else
    {
        DEPRESSIONCVOLSH = &DEPRESSIONCVOLS;
        RESERVOIRCVOLSH = &RESERVOIRCVOLS;
    }
    for(int i = 0; i < RESERVOIRCVOLS.size(); i++) {
        FF::cout << "capacity " << i << " " << RESERVOIRCAP.at(i) << " " << RESERVOIRCAPPASS.at(i) << std::endl;
    }

    GeoMapf *mx1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data2();
    GeoMapf *mx2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data3(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data4(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //MaskedRaster<float> raster_data5(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    

    //initialize the map with friction values
    //#pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 0.0;
                mx1->data[r][c] = fracx1->data[r][c] * source->data[r][c];
                my1->data[r][c] = fracy1->data[r][c] * source->data[r][c];
                mx2->data[r][c] = fracx2->data[r][c] * source->data[r][c];
                my2->data[r][c] = fracy2->data[r][c] * source->data[r][c];

            }
        }
    }

    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
       
        iter ++;
        change = false;

        if(iter%2 == 0)
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {

                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];


                        if( myf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,myf2)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,myf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,myf2*scale) * (frac_depr);

                                    myf2 = myf2 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = myf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf2 = Q - added_vol / scale;
                                    }
                                }
                            }

                            map->data[r][c] += myf2;
                            if((r+1 < map->data.nr_rows())){
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                            my2->data[r][c] = 0.0;
                        }

                        if(mxf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,mxf2)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,mxf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,mxf2*scale) *  (frac_depr);

                                    mxf2 = mxf2 * (1.0-frac_depr);
                                }
                            }
                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = mxf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf2 = Q - added_vol / scale;
                                    }
                                }
                            }
                            map->data[r][c] += mxf2;
                            if((c+1 < map->data.nr_cols())){
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];



                        if(myf1 < -1e-10)
                        {

                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-myf1)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-myf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-myf1*scale) *  (frac_depr);

                                    myf1 = myf1 * (1.0-frac_depr);
                                }
                            }
                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -myf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= myf1;
                            if((r-1 > -1))
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if(mxf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-mxf1)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-mxf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-mxf1*scale) *  (frac_depr);

                                    mxf1 = mxf1 * (1.0-frac_depr);
                                }
                                
                            }
                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -mxf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= mxf1;
                            if((c-1 > -1)){
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                            mx1->data[r][c] = 0.0;
                        }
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
                    
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];


                        if(myf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                               
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,myf2*scale) < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,myf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,myf2*scale) *  (frac_depr);

                                    myf2 = myf2 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = myf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf2 = Q - added_vol / scale;
                                    }
                                }
                            }

                            map->data[r][c] += myf2;
                            if((r+1 < map->data.nr_rows())){
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                            my2->data[r][c] = 0.0;
                        }
                        if(mxf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-mxf1*scale) < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-mxf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-mxf1*scale) *  (frac_depr);

                                    mxf1 = mxf1 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -mxf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= mxf1;
                            if((c-1 > -1)){
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                            mx1->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];



                        if(myf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-myf1*scale) < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-myf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-myf1*scale) *  (frac_depr);

                                    myf1 = myf1 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -myf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= myf1;
                            if(r-1 > -1)
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if( mxf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,mxf2)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,mxf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,mxf2*scale) *  (frac_depr);

                                    mxf2 = mxf2 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = mxf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf2 = Q - added_vol / scale;
                                    }
                                }
                            }

                            map->data[r][c] += mxf2;
                            if((c+1 < map->data.nr_cols()))
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }


                }
            }

        }
        first = false;

    }

    delete mx1;
    delete my1;
    delete mx2;
    delete my2;

    ////printf("spread with depression and reservoir done");
    return map;

}



inline GeoMapf * SpreadFlowMD2DepressionReservoirCulvertSweep(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max, GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, bool store_depressionvol, GeoMapf * RESERVOIRID, std::vector<float> & RESERVOIRCVOLS, std::vector<float> & RESERVOIRINFLOW, std::vector<float> & RESERVOIRCAPPASS, std::vector<float> &RESERVOIRCAP, 
    GeoMapf * CULVERTID, std::vector<float>  &CULVERTQ, std::vector<float> &CULVERTF, std::vector<float>  &CULVERTFRAC,std::vector<float>  &CULVERTQTOT, std::vector<int>  CULVERTRS, std::vector<int>  CULVERTCS, std::vector<int>  CULVERTRT, std::vector<int> CULVERTCT,float scale, GeoMapf * drainage, GeoMapf * drainage_tot)
{

    FF::cout << "CukvertID map " << RESERVOIRID << " " <<  DEPRESSIONID <<  std::endl;
    FF::cout << "spread with depression and reservoir"<< DEPRESSIONVOLS.size() << " " << DEPRESSIONCVOLS.size() << " " <<RESERVOIRCVOLS.size() << " " << RESERVOIRCAP.size() <<  std::endl;

    std::vector<float> temp;
    std::vector<float> temp2;
    std::vector<float> *DEPRESSIONCVOLSH;
    std::vector<float> *RESERVOIRCVOLSH;

    //std::vector<float> CULVERTQTOT;

    //for(int i = 0; i < CULVERTQ.size(); i++) 
    ///{
    //    CULVERTQTOT.push(0.0);
    //}

    if(!store_depressionvol)
    {
        for(int i = 0; i < DEPRESSIONCVOLS.size(); i++)
        {
            temp.push_back(0.0);
            
        }
        for(int i = 0; i < RESERVOIRCVOLS.size(); i++)
        {
            FF::cout << "reservoir capacity " << i << " " << RESERVOIRCAP.at(i) << " " << RESERVOIRCAPPASS.at(i) << std::endl;
            temp2.push_back(RESERVOIRCVOLS.at(i));
        }
        DEPRESSIONCVOLSH = &temp;
        RESERVOIRCVOLSH = &temp2;
    }else
    {
        DEPRESSIONCVOLSH = &DEPRESSIONCVOLS;
        RESERVOIRCVOLSH = &RESERVOIRCVOLS;
    }
    GeoMapf *mx1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data2();
    GeoMapf *mx2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data3(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my1 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    //MaskedRaster<float> raster_data4(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *my2 = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    
    //MaskedRaster<float> raster_data5(source->data.nr_rows(), source->data.nr_cols(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());//std::move(raster_data),source->projection(),"");
    

    //initialize the map with friction values
    //#pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = 0.0;
                mx1->data[r][c] = fracx1->data[r][c] * source->data[r][c];
                my1->data[r][c] = fracy1->data[r][c] * source->data[r][c];
                mx2->data[r][c] = fracx2->data[r][c] * source->data[r][c];
                my2->data[r][c] = fracy2->data[r][c] * source->data[r][c];

            }
        }
    }

    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change && ((iter_max <= 0) || (iter_max > 0 && iter < iter_max)))
    {
       
        iter ++;
        change = false;

        if(iter%2 == 0)
        {

            //first we move in right-lower direction
            for(int r = 0; r < map->data.nr_rows();r++)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {

                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];

                        if(drainage != nullptr)
                        {
                            if(drainage->data[r][c] > 1e-11)
                            {
                                float room = std::max(0.0f, drainage->data[r][c] - drainage_tot->data[r][c]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_sd = std::max(0.0f,std::min(1.0f,room/std::max(0.0001f,qtoth)));

                                //FF::cout << " sd: "  << drainage->data[r][c] << " "  << qtoth << " "  << room << "  " << frac_sd <<std::endl;

                                mx1->data[r][c] = (1.0-frac_sd) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_sd) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_sd) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_sd) * my2->data[r][c];
                                   
                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c]; 
                                drainage_tot->data[r][c] += qtoth * frac_sd;

                            }

                        }

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                           //FF::cout << "culvert cell found " << r << " " << c <<  std::endl;

                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }

                            //FF::cout << " source?  " << is_source << "  " << target_r << " " << target_c << std::endl;

                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                               
                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float room = std::max(0.0f,CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] * std::min(1.0f,room/std::max(0.0001f,qtoth));

                                //FF::cout << "culvert cell found and valid source " << CULVERTFRAC[idc] << " " <<   room << " " << frac_culv << " " << CULVERTQ[idc] << " " << CULVERTQTOT[idc] << " " << map->data[r][c] << std::endl;


                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                    
                                add += qtoth * frac_culv;
                                CULVERTQTOT[idc] += qtoth * frac_culv;
                                

                                //connect this to any depressions or reservoirs, that can also outflow through the culvert
                                if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                                {
                                    int id = DEPRESSIONID->data[r][c];
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    DEPRESSIONCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                if(!pcr::isMV(RESERVOIRID->data[r][c]))
                                {
                                    int id = RESERVOIRID->data[r][c];
                                    float cvol = RESERVOIRCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    RESERVOIRCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                //redistribute the added discharge into the culvert to the target cell
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];

                            }

                        }

                        if(myf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,myf2)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,myf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,myf2*scale) * (frac_depr);

                                    myf2 = myf2 * (1.0-frac_depr);
                                }

                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = myf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf2 = Q - added_vol / scale;
                                    }
                                }
                            }

                            map->data[r][c] += myf2;
                            if((r+1 < map->data.nr_rows())){
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                            my2->data[r][c] = 0.0;
                        }

                        if(mxf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,mxf2)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,mxf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,mxf2*scale) *  (frac_depr);

                                    mxf2 = mxf2 * (1.0-frac_depr);
                                }
                            }
                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = mxf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf2 = Q - added_vol / scale;
                                    }
                                }
                            }
                            map->data[r][c] += mxf2;
                            if((c+1 < map->data.nr_cols()))
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = map->data.nr_cols()-1; c > -1 ;c--)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];

                        if(drainage != nullptr)
                        {
                            if(drainage->data[r][c] > 1e-11)
                            {
                                float room = std::max(0.0f, drainage->data[r][c] - drainage_tot->data[r][c]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_sd = std::max(0.0f,std::min(1.0f,room/std::max(0.0001f,qtoth)));

                                mx1->data[r][c] = (1.0-frac_sd) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_sd) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_sd) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_sd) * my2->data[r][c];
                                    
                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                                drainage_tot->data[r][c] += qtoth * frac_sd;

                            }

                        }

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }

                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float room = std::max(0.0f,CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] *std::min(1.0f,room/std::max(0.0001f,qtoth));

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                    
                                add += qtoth * frac_culv;
                                CULVERTQTOT[idc] += qtoth * frac_culv;
                                

                                //connect this to any depressions or reservoirs, that can also outflow through the culvert
                                if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                                {
                                    int id = DEPRESSIONID->data[r][c];
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    DEPRESSIONCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                if(!pcr::isMV(RESERVOIRID->data[r][c]))
                                {
                                    int id = RESERVOIRID->data[r][c];
                                    float cvol = RESERVOIRCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    RESERVOIRCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                //redistribute the added discharge into the culvert to the target cell
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];

                            }

                        }

                        if(myf1 < -1e-10)
                        {

                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-myf1)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-myf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-myf1*scale) *  (frac_depr);

                                    myf1 = myf1 * (1.0-frac_depr);
                                }
                            }
                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -myf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= myf1;
                            if((r-1 > -1))
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if(mxf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-mxf1)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-mxf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-mxf1*scale) *  (frac_depr);

                                    mxf1 = mxf1 * (1.0-frac_depr);
                                }
                                
                            }
                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -mxf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= mxf1;
                            if((c-1 > -1))
                            {
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                            mx1->data[r][c] = 0.0;
                        }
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
                    
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];
                        if(drainage != nullptr)
                        {
                            if(drainage->data[r][c] > 1e-11)
                            {
                                float room = std::max(0.0f, drainage->data[r][c] - drainage_tot->data[r][c]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_sd = std::max(0.0f,std::min(1.0f,room/std::max(0.0001f,qtoth)));

                                mx1->data[r][c] = (1.0-frac_sd) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_sd) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_sd) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_sd) * my2->data[r][c];
                                    
                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                                drainage_tot->data[r][c] += qtoth * frac_sd;

                            }

                        }

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }

                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float room = std::max(0.0f,CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] *std::min(1.0f,room/std::max(0.0001f,qtoth));

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                    
                                add += qtoth * frac_culv;
                                CULVERTQTOT[idc] += qtoth * frac_culv;
                                

                                //connect this to any depressions or reservoirs, that can also outflow through the culvert
                                if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                                {
                                    int id = DEPRESSIONID->data[r][c];
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    DEPRESSIONCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                if(!pcr::isMV(RESERVOIRID->data[r][c]))
                                {
                                    int id = RESERVOIRID->data[r][c];
                                    float cvol = RESERVOIRCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    RESERVOIRCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                //redistribute the added discharge into the culvert to the target cell
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];

                            }

                        }

                        if( myf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                               
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,myf2*scale) < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,myf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,myf2*scale) *  (frac_depr);

                                    myf2 = myf2 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = myf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf2 = Q - added_vol / scale;
                                    }
                                }
                            }

                            map->data[r][c] += myf2;
                            if((r+1 < map->data.nr_rows()))
                            {
                                mx1->data[r+1][c] += myf2 * fracx1->data[r+1][c];
                                my1->data[r+1][c] += myf2 * fracy1->data[r+1][c];
                                mx2->data[r+1][c] += myf2 * fracx2->data[r+1][c];
                                my2->data[r+1][c] += myf2 * fracy2->data[r+1][c];

                                change  = true;

                            }

                            my2->data[r][c] = 0.0;
                        }
                        if(mxf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-mxf1*scale) < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-mxf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-mxf1*scale) *  (frac_depr);

                                    mxf1 = mxf1 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -mxf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= mxf1;
                            if((c-1 > -1))
                            {
                                mx1->data[r][c-1] -= mxf1 * fracx1->data[r][c-1];
                                my1->data[r][c-1] -= mxf1 * fracy1->data[r][c-1];
                                mx2->data[r][c-1] -= mxf1 * fracx2->data[r][c-1];
                                my2->data[r][c-1] -= mxf1 * fracy2->data[r][c-1];
                                change  = true;

                            }

                            mx1->data[r][c] = 0.0;
                        }

                    }
                }
            }

            //then we move in left-upper direction
            for(int r = map->data.nr_rows()-1; r > -1 ;r--)
            {
                for(int c = 0; c < map->data.nr_cols();c++)
                {
                    float v_points = source->data[r][c];
                    if(!pcr::isMV(v_points))
                    {

                        float mxf1 = mx1->data[r][c];
                        float myf1 = my1->data[r][c];
                        float mxf2 = mx2->data[r][c];
                        float myf2 = my2->data[r][c];
                        if(drainage != nullptr)
                        {
                            if(drainage->data[r][c] > 1e-11)
                            {
                                float room = std::max(0.0f, drainage->data[r][c] - drainage_tot->data[r][c]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_sd = std::max(0.0f,std::min(1.0f,room/std::max(0.0001f,qtoth)));

                                mx1->data[r][c] = (1.0-frac_sd) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_sd) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_sd) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_sd) * my2->data[r][c];
                                    
                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];
                                drainage_tot->data[r][c] += qtoth * frac_sd;

                            }

                        }

                        if(CULVERTID->data[r][c] >= 0.0)
                        {
                            bool is_source = false;
                            int target_r = 0;
                            int target_c = 0;
                            for(int i = 0; i < CULVERTRS.size(); i++)
                            {
                                if(r ==  CULVERTRS[i] && c == CULVERTCS[i])
                                {
                                    is_source = true;
                                    target_r = CULVERTRT[i];
                                    target_c = CULVERTCT[i];
                                    break;
                                }
                            }

                            if(is_source && target_r > -1 && target_c > -1 && target_r < map->data.nr_rows() && target_c < map->data.nr_cols())
                            {

                                float add = 0.0;
                                int idc = CULVERTID->data[r][c];
                                float room = std::max(0.0f,CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                                float frac_culv = CULVERTFRAC[idc] *std::min(1.0f,room/std::max(0.0001f,qtoth));

                                mx1->data[r][c] = (1.0-frac_culv) * mx1->data[r][c];
                                my1->data[r][c] = (1.0-frac_culv) * my1->data[r][c];
                                mx2->data[r][c] = (1.0-frac_culv) * mx2->data[r][c];
                                my2->data[r][c] = (1.0-frac_culv) * my2->data[r][c];
                                    
                                add += qtoth * frac_culv;
                                CULVERTQTOT[idc] += qtoth * frac_culv;
                                

                                //connect this to any depressions or reservoirs, that can also outflow through the culvert
                                if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                                {
                                    int id = DEPRESSIONID->data[r][c];
                                    float cvol = DEPRESSIONCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    DEPRESSIONCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                if(!pcr::isMV(RESERVOIRID->data[r][c]))
                                {
                                    int id = RESERVOIRID->data[r][c];
                                    float cvol = RESERVOIRCVOLSH->at(id);
                                    float available = std::max(0.0f, cvol);

                                    room = std::max(0.0f, CULVERTQ[idc] * CULVERTF[idc] - CULVERTQTOT[idc]);
                                    float transfer = std::min(available / scale, room);

                                    add += transfer;
                                    CULVERTQTOT[idc] += transfer;
                                    RESERVOIRCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                                }

                                //redistribute the added discharge into the culvert to the target cell
                                mx1->data[target_r][target_c] += add * fracx1->data[target_r][target_c];
                                my1->data[target_r][target_c] += add * fracy1->data[target_r][target_c];
                                mx2->data[target_r][target_c] += add * fracx2->data[target_r][target_c];
                                my2->data[target_r][target_c] += add * fracy2->data[target_r][target_c];

                                map->data[r][c] += add;

                                mxf1 = mx1->data[r][c];
                                myf1 = my1->data[r][c];
                                mxf2 = mx2->data[r][c];
                                myf2 = my2->data[r][c];

                            }

                        }


                        if(myf1 < -1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,-myf1*scale) < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,-myf1*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,-myf1*scale) *  (frac_depr);

                                    myf1 = myf1 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = -myf1;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        myf1 = -(Q - added_vol / scale);
                                    }
                                }
                            }
                            map->data[r][c] -= myf1;
                            if((r-1 > -1))
                            {
                                mx1->data[r-1][c] -= myf1 * fracx1->data[r-1][c];
                                my1->data[r-1][c] -= myf1 * fracy1->data[r-1][c];
                                mx2->data[r-1][c] -= myf1 * fracx2->data[r-1][c];
                                my2->data[r-1][c] -= myf1 * fracy2->data[r-1][c];
                                change  = true;

                            }

                            my1->data[r][c] = 0.0;
                        }

                        if(mxf2 > 1e-10)
                        {
                            if(!pcr::isMV(DEPRESSIONID->data[r][c]))
                            {
                                float frac_depr = 0.0;
                                int id = DEPRESSIONID->data[r][c];
                                float vol = DEPRESSIONVOLS.at(id);
                                float cvol = DEPRESSIONCVOLSH->at(id);
                                if(cvol < vol - 0.0001)
                                {
                                    if(std::max(0.0f,mxf2)*scale < vol - cvol)
                                    {
                                        frac_depr = 1.0;
                                    }else
                                    {
                                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,mxf2*scale));
                                    }

                                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,mxf2*scale) *  (frac_depr);

                                    mxf2 = mxf2 * (1.0-frac_depr);
                                }
                            }

                            if(!pcr::isMV(RESERVOIRID->data[r][c]))
                            {
                                int id = RESERVOIRID->data[r][c];
                                float vol = RESERVOIRCAPPASS.at(id);
                                float vol2 = RESERVOIRCAP.at(id);
                                float cvol = RESERVOIRCVOLSH->at(id);

                                if (cvol < vol2 - 0.0001f)
                                {
                                    float Q = mxf2;
                                    float excess_flow = std::max(0.0f, Q - vol);
                                    if (excess_flow > 1e-10f)
                                    {
                                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                                        float potential_vol = excess_flow * scale;
                                        float added_vol = std::min(potential_vol, max_add_vol);

                                        RESERVOIRCVOLSH->at(id) += added_vol;
                                        RESERVOIRINFLOW[id] += added_vol;
                                        mxf2 = Q - added_vol / scale;
                                    }
                                }
                            }

                            map->data[r][c] += mxf2;
                            if((c+1 < map->data.nr_cols()))
                            {
                                mx1->data[r][c+1] += mxf2 * fracx1->data[r][c+1];
                                my1->data[r][c+1] += mxf2 * fracy1->data[r][c+1];
                                mx2->data[r][c+1] += mxf2 * fracx2->data[r][c+1];
                                my2->data[r][c+1] += mxf2 * fracy2->data[r][c+1];
                                change  = true;

                            }

                            mx2->data[r][c] = 0.0;
                        }

                    }


                }
            }

        }
        first = false;

    }

    delete mx1;
    delete my1;
    delete mx2;
    delete my2;



    ////printf("spread with depression and reservoir done");
    return map;

}




/*
 * Ordered versions of the accumulations with structures (culverts, storm drains, depressions, reservoirs) and of the
 * variance accumulation
 *
 * Same processing order as SpreadFlowMD2 (see FFFlowOrder). A culvert adds a link from its inlet cell to its outlet cell,
 * so the outlet is processed after everything that drains to the inlet. Every cell is handled once with its complete
 * inflow, so storm drains, culverts, depressions and reservoirs get the total flow of a cell instead of the parts that
 * arrive in each sweep. Where no capacity limits the flow this is the result the sweeps converge to. Where a capacity does
 * limit the flow the result can differ a bit from the sweeps: the sweeps compare every arriving part on its own with the
 * pass-through capacity of a reservoir (so many small parts can all pass), and which cell fills a shared depression first
 * depends on the sweep direction. The original sweep versions (...Sweep) are used when the links make a loop.
 */

//the culvert links that the sweeps use: the first culvert in the list with an inlet on a cell with a culvert id, with an outlet inside the grid
inline void GetCulvertLinks(GeoMapf * source, GeoMapf * CULVERTID, std::vector<int> &CULVERTRS, std::vector<int> &CULVERTCS, std::vector<int> &CULVERTRT, std::vector<int> &CULVERTCT, int n_ids, std::vector<int> &link_from, std::vector<int> &link_to, std::vector<int> &link_id)
{
    int rows = source->data.nr_rows();
    int cols = source->data.nr_cols();
    int n = std::min(CULVERTRS.size(),std::min(CULVERTCS.size(),std::min(CULVERTRT.size(),CULVERTCT.size())));
    for(int i = 0; i < n; i++)
    {
        int r = CULVERTRS[i];
        int c = CULVERTCS[i];
        if(r < 0 || c < 0 || r >= rows || c >= cols)
        {
            continue;
        }
        //the sweeps take the first culvert with this inlet
        bool is_first = true;
        for(int j = 0; j < i; j++)
        {
            if(CULVERTRS[j] == r && CULVERTCS[j] == c)
            {
                is_first = false;
                break;
            }
        }
        if(!is_first || !(CULVERTID->data[r][c] >= 0.0))
        {
            continue;
        }
        int idc = CULVERTID->data[r][c];
        int target_r = CULVERTRT[i];
        int target_c = CULVERTCT[i];
        if(idc < n_ids && target_r > -1 && target_c > -1 && target_r < rows && target_c < cols)
        {
            link_from.push_back(r * cols + c);
            link_to.push_back(target_r * cols + target_c);
            link_id.push_back(idc);
        }
    }
}

//processing order with extra links (from -> to) next to the flow fractions
inline std::shared_ptr<FFFlowOrder> BuildFlowOrderLinked(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, const std::vector<int> &link_from, const std::vector<int> &link_to)
{
    std::shared_ptr<FFFlowOrder> fo = std::make_shared<FFFlowOrder>();
    int rows = fracx1->data.nr_rows();
    int cols = fracx1->data.nr_cols();
    fo->rows = rows;
    fo->cols = cols;
    int n = rows * cols;
    std::vector<int> indeg(n,0);
    std::vector<unsigned char> has_link(n,0);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            float fx1, fx2, fy1, fy2;
            GetFlowFractions(fracx1,fracx2,fracy1,fracy2,r,c,fx1,fx2,fy1,fy2);
            if(fx2 > 0.0f && c+1 < cols) indeg[r * cols + c+1]++;
            if(fx1 < 0.0f && c-1 > -1) indeg[r * cols + c-1]++;
            if(fy2 > 0.0f && r+1 < rows) indeg[(r+1) * cols + c]++;
            if(fy1 < 0.0f && r-1 > -1) indeg[(r-1) * cols + c]++;
        }
    }
    for(size_t l = 0; l < link_from.size(); l++)
    {
        indeg[link_to[l]]++;
        has_link[link_from[l]] = 1;
    }
    fo->order.reserve(n);
    for(int i = 0; i < n; i++)
    {
        if(indeg[i] == 0)
        {
            fo->order.push_back(i);
        }
    }
    for(size_t k = 0; k < fo->order.size(); k++)
    {
        int i = fo->order[k];
        int r = i / cols;
        int c = i % cols;
        float fx1, fx2, fy1, fy2;
        GetFlowFractions(fracx1,fracx2,fracy1,fracy2,r,c,fx1,fx2,fy1,fy2);
        if(fx2 > 0.0f && c+1 < cols){ int j = i + 1; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(fx1 < 0.0f && c-1 > -1){ int j = i - 1; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(fy2 > 0.0f && r+1 < rows){ int j = i + cols; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(fy1 < 0.0f && r-1 > -1){ int j = i - cols; if(--indeg[j] == 0) fo->order.push_back(j); }
        if(has_link[i])
        {
            //only a few culverts, so just look through the list
            for(size_t l = 0; l < link_from.size(); l++)
            {
                if(link_from[l] == i)
                {
                    int j = link_to[l];
                    if(--indeg[j] == 0) fo->order.push_back(j);
                }
            }
        }
    }
    fo->complete = ((int)(fo->order.size()) == n);
    return fo;
}

//the order with culvert links, kept next to the registered order while the links stay the same (see RegisterFlowOrder)
inline std::shared_ptr<FFFlowOrder> GetFlowOrderLinked(GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, const std::vector<int> &link_from, const std::vector<int> &link_to)
{
    if(link_from.size() == 0)
    {
        return GetFlowOrder(fracx1,fracx2,fracy1,fracy2);
    }
    std::vector<int> key = link_from;
    key.insert(key.end(),link_to.begin(),link_to.end());
    FFFlowOrderRegistry & reg = GetFlowOrderRegistry();
    bool registered = false;
    {
        std::lock_guard<std::mutex> lock(reg.m);
        FFFlowOrderEntry * e = reg.Find(fracx1,fracx2,fracy1,fracy2);
        registered = e != nullptr;
        if(registered && e->linked && e->link_key == key)
        {
            return e->linked;
        }
    }
    std::shared_ptr<FFFlowOrder> fo = BuildFlowOrderLinked(fracx1,fracx2,fracy1,fracy2,link_from,link_to);
    if(registered)
    {
        std::lock_guard<std::mutex> lock(reg.m);
        if(FFFlowOrderEntry * e = reg.Find(fracx1,fracx2,fracy1,fracy2))
        {
            e->link_key = key;
            e->linked = fo;
        }
    }
    return fo;
}

/*
 * @brief
 * One pass of flow accumulation in the order fo, with the structures of the sweep versions. Pointers that are nullptr
 * switch a structure off.
 * count_edge: flow over the edge of the grid counts in the cell (depression versions) or not (culvert version)
 * CULVERTQ, CULVERTF, CULVERTQTOT: culvert capacity, without these the culvert takes CULVERTFRAC of the flow
 * scale_adjust_mask: per cell scale as SpreadFlowMD2Depression
 */
inline GeoMapf * SpreadFlowMD2OrderedStructures(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, FFFlowOrder * fo, bool count_edge,
    const std::vector<int> &link_from, const std::vector<int> &link_to, const std::vector<int> &link_id, std::vector<float> * CULVERTFRAC, std::vector<float> * CULVERTQ, std::vector<float> * CULVERTF, std::vector<float> * CULVERTQTOT,
    GeoMapf * DEPRESSIONID, std::vector<float> * DEPRESSIONVOLS, std::vector<float> * DEPRESSIONCVOLSH,
    GeoMapf * RESERVOIRID, std::vector<float> * RESERVOIRCVOLSH, std::vector<float> * RESERVOIRINFLOW, std::vector<float> * RESERVOIRCAPPASS, std::vector<float> * RESERVOIRCAP,
    float scale_in, GeoMapf * scale_adjust_mask, float scale_adjust_scale, GeoMapf * drainage, GeoMapf * drainage_tot)
{
    int rows = fo->rows;
    int cols = fo->cols;
    GeoMapf *map = new GeoMapf(nullptr, source->data.nr_cols(),source->data.nr_rows(), source->data.north(), source->data.west(), source->data.cell_size(),source->data.cell_sizeY());

    //water arriving in each cell
    std::vector<float> inflow(((size_t)(rows)) * ((size_t)(cols)),0.0f);
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = 0.0;
            }
        }
    }

    //culvert inlet per cell
    std::vector<int> link_of;
    if(link_from.size() > 0)
    {
        link_of.resize(((size_t)(rows)) * ((size_t)(cols)),-1);
        for(size_t l = 0; l < link_from.size(); l++)
        {
            link_of[link_from[l]] = (int)l;
        }
    }

    //depression and reservoir storage of one outgoing flow q (positive) of cell r,c, returns what flows on
    auto store_flow = [&](float q, int r, int c, float scale) -> float
    {
        if(DEPRESSIONID != nullptr && !pcr::isMV(DEPRESSIONID->data[r][c]))
        {
            int id = DEPRESSIONID->data[r][c];
            if(id > -1 && id < DEPRESSIONVOLS->size() && id < DEPRESSIONCVOLSH->size())
            {
                float frac_depr = 0.0;
                float vol = DEPRESSIONVOLS->at(id);
                float cvol = DEPRESSIONCVOLSH->at(id);
                if(cvol < vol - 0.0001)
                {
                    if(std::max(0.0f,q)*scale < vol - cvol)
                    {
                        frac_depr = 1.0;
                    }else
                    {
                        frac_depr = std::max(0.0001f,vol-cvol)/(std::max(0.001f,q*scale));
                    }
                    DEPRESSIONCVOLSH->at(id) += std::max(0.0f,q*scale) * (frac_depr);
                    q = q * (1.0-frac_depr);
                }
            }
        }
        if(RESERVOIRID != nullptr && !pcr::isMV(RESERVOIRID->data[r][c]))
        {
            int id = RESERVOIRID->data[r][c];
            if(id > -1 && id < RESERVOIRCVOLSH->size() && id < RESERVOIRCAP->size() && id < RESERVOIRCAPPASS->size() && id < RESERVOIRINFLOW->size())
            {
                float vol = RESERVOIRCAPPASS->at(id);
                float vol2 = RESERVOIRCAP->at(id);
                float cvol = RESERVOIRCVOLSH->at(id);
                if (cvol < vol2 - 0.0001f)
                {
                    float Q = q;
                    float excess_flow = std::max(0.0f, Q - vol);
                    if (excess_flow > 1e-10f)
                    {
                        float max_add_vol = std::max(0.0f, vol2 - cvol);
                        float potential_vol = excess_flow * scale;
                        float added_vol = std::min(potential_vol, max_add_vol);
                        RESERVOIRCVOLSH->at(id) += added_vol;
                        RESERVOIRINFLOW->at(id) += added_vol;
                        q = Q - added_vol / scale;
                    }
                }
            }
        }
        return q;
    };

    //neighbour per direction, same order of the flows in a cell as the right-lower sweep: down, right, up, left
    const int dr[4] = {1,0,-1,0};
    const int dc[4] = {0,1,0,-1};

    for(int i : fo->order)
    {
        int r = i / cols;
        int c = i % cols;
        float v_points = source->data[r][c];
        if(pcr::isMV(v_points))
        {
            continue;
        }
        float scale = scale_in;
        if(scale_adjust_mask)
        {
            float area = scale_adjust_mask->data[r][c]*scale_adjust_scale*scale_adjust_scale;
            scale = std::max(scale,std::sqrt(area));
        }

        float t = v_points + inflow[i];
        float fx1, fx2, fy1, fy2;
        GetFlowFractions(fracx1,fracx2,fracy1,fracy2,r,c,fx1,fx2,fy1,fy2);
        float mxf1 = fx1 * t;
        float myf1 = fy1 * t;
        float mxf2 = fx2 * t;
        float myf2 = fy2 * t;

        //storm drains take what fits in the remaining capacity
        if(drainage != nullptr && drainage_tot != nullptr)
        {
            if(drainage->data[r][c] > 1e-11)
            {
                float room = std::max(0.0f, drainage->data[r][c] - drainage_tot->data[r][c]);
                float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
                float frac_sd = std::max(0.0f,std::min(1.0f,room/std::max(0.0001f,qtoth)));
                mxf1 = (1.0-frac_sd) * mxf1;
                myf1 = (1.0-frac_sd) * myf1;
                mxf2 = (1.0-frac_sd) * mxf2;
                myf2 = (1.0-frac_sd) * myf2;
                drainage_tot->data[r][c] += qtoth * frac_sd;
            }
        }

        //culvert inlet takes its fraction of the flow, but not more than the remaining culvert capacity (if given).
        //the sweeps take CULVERTFRAC * min(1,room/q) of every part that arrives, and again of what is still waiting
        //at the next visit, which fills the culvert up to its capacity, so the total flow uses min(CULVERTFRAC,room/q)
        int l = (link_of.size() > 0)? link_of[i] : -1;
        int idc = -1;
        float add = 0.0;
        if(l > -1)
        {
            idc = link_id[l];
            float qtoth = std::fabs(mxf1)+std::fabs(mxf2)+std::fabs(myf1)+std::fabs(myf2);
            float frac_culv = CULVERTFRAC->at(idc) * 1.0;
            if(CULVERTQ != nullptr)
            {
                float room = std::max(0.0f,CULVERTQ->at(idc) * CULVERTF->at(idc) - CULVERTQTOT->at(idc));
                frac_culv = std::min(CULVERTFRAC->at(idc),room/std::max(0.0001f,qtoth));
                CULVERTQTOT->at(idc) += qtoth * frac_culv;
            }
            mxf1 = (1.0-frac_culv) * mxf1;
            myf1 = (1.0-frac_culv) * myf1;
            mxf2 = (1.0-frac_culv) * mxf2;
            myf2 = (1.0-frac_culv) * myf2;
            add += qtoth * frac_culv;
        }

        //outgoing flows, stored in depressions and reservoirs first
        float q[4] = {myf2, mxf2, -myf1, -mxf1};
        for(int k = 0; k < 4; k++)
        {
            if(q[k] > 1e-10)
            {
                int rn = r + dr[k];
                int cn = c + dc[k];
                bool inside = (rn > -1 && cn > -1 && rn < rows && cn < cols);
                float qk = q[k];
                if(DEPRESSIONID != nullptr || RESERVOIRID != nullptr)
                {
                    qk = store_flow(qk,r,c,scale);
                }
                if(inside || count_edge)
                {
                    map->data[r][c] += qk;
                }
                if(inside)
                {
                    inflow[rn * cols + cn] += qk;
                }
            }
        }

        if(l > -1)
        {
            //with a capacity, the culvert also empties the depression or reservoir at the inlet (the sweeps do this on their next visit)
            if(CULVERTQ != nullptr)
            {
                if(DEPRESSIONID != nullptr && !pcr::isMV(DEPRESSIONID->data[r][c]))
                {
                    int id = DEPRESSIONID->data[r][c];
                    if(id > -1 && id < DEPRESSIONCVOLSH->size())
                    {
                        float cvol = DEPRESSIONCVOLSH->at(id);
                        float available = std::max(0.0f, cvol);
                        float room = std::max(0.0f, CULVERTQ->at(idc) * CULVERTF->at(idc) - CULVERTQTOT->at(idc));
                        float transfer = std::min(available / scale, room);
                        add += transfer;
                        CULVERTQTOT->at(idc) += transfer;
                        DEPRESSIONCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                    }
                }
                if(RESERVOIRID != nullptr && !pcr::isMV(RESERVOIRID->data[r][c]))
                {
                    int id = RESERVOIRID->data[r][c];
                    if(id > -1 && id < RESERVOIRCVOLSH->size())
                    {
                        float cvol = RESERVOIRCVOLSH->at(id);
                        float available = std::max(0.0f, cvol);
                        float room = std::max(0.0f, CULVERTQ->at(idc) * CULVERTF->at(idc) - CULVERTQTOT->at(idc));
                        float transfer = std::min(available / scale, room);
                        add += transfer;
                        CULVERTQTOT->at(idc) += transfer;
                        RESERVOIRCVOLSH->at(id) = std::max(0.0f, cvol - transfer * scale);
                    }
                }
            }
            map->data[r][c] += add;
            inflow[link_to[l]] += add;
        }
    }
    return map;
}

/*
 * @brief
 * Flow accumulation with culverts: the inlet cell of a culvert sends CULVERTFRAC of its flow to the outlet cell, the rest
 * follows the fractions. Ordered version of SpreadFlowMD2CulvertSweep (same result as the converged sweeps up to rounding),
 * iter_max is only used when the sweeps are needed.
 */
inline GeoMapf * SpreadFlowMD2Culvert(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max ,GeoMapf * CULVERTID, std::vector<float>  &CULVERTFRAC, std::vector<int>  CULVERTRS, std::vector<int>  CULVERTCS, std::vector<int>  CULVERTRT, std::vector<int> CULVERTCT)
{
    std::vector<int> link_from;
    std::vector<int> link_to;
    std::vector<int> link_id;
    GetCulvertLinks(source,CULVERTID,CULVERTRS,CULVERTCS,CULVERTRT,CULVERTCT,CULVERTFRAC.size(),link_from,link_to,link_id);
    std::shared_ptr<FFFlowOrder> fo = GetFlowOrderLinked(fracx1,fracx2,fracy1,fracy2,link_from,link_to);
    if(!fo || !fo->complete || fo->rows != source->data.nr_rows() || fo->cols != source->data.nr_cols())
    {
        return SpreadFlowMD2CulvertSweep(source,fracx1,fracx2,fracy1,fracy2,iter_max,CULVERTID,CULVERTFRAC,CULVERTRS,CULVERTCS,CULVERTRT,CULVERTCT);
    }
    return SpreadFlowMD2OrderedStructures(source,fracx1,fracx2,fracy1,fracy2,fo.get(),false,
            link_from,link_to,link_id,&CULVERTFRAC,nullptr,nullptr,nullptr,
            nullptr,nullptr,nullptr,
            nullptr,nullptr,nullptr,nullptr,nullptr,
            1.0f,nullptr,1.0f,nullptr,nullptr);
}

/*
 * @brief
 * Flow accumulation with depressions that store flow up to their volume. Ordered version of SpreadFlowMD2DepressionSweep,
 * iter_max is only used when the sweeps are needed.
 */
inline GeoMapf * SpreadFlowMD2Depression(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max, GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, bool store_depressionvol, float scale_in, GeoMapf* scale_adjust_mask, float scale_adjust_scale)
{
    std::shared_ptr<FFFlowOrder> fo = GetFlowOrder(fracx1,fracx2,fracy1,fracy2);
    if(!fo || !fo->complete || fo->rows != source->data.nr_rows() || fo->cols != source->data.nr_cols())
    {
        return SpreadFlowMD2DepressionSweep(source,fracx1,fracx2,fracy1,fracy2,iter_max,DEPRESSIONID,DEPRESSIONVOLS,DEPRESSIONCVOLS,store_depressionvol,scale_in,scale_adjust_mask,scale_adjust_scale);
    }
    std::vector<float> temp;
    std::vector<float> *DEPRESSIONCVOLSH;
    if(!store_depressionvol)
    {
        temp.resize(DEPRESSIONCVOLS.size(),0.0);
        DEPRESSIONCVOLSH = &temp;
    }else
    {
        DEPRESSIONCVOLSH = &DEPRESSIONCVOLS;
    }
    std::vector<int> no_links;
    return SpreadFlowMD2OrderedStructures(source,fracx1,fracx2,fracy1,fracy2,fo.get(),true,
            no_links,no_links,no_links,nullptr,nullptr,nullptr,nullptr,
            DEPRESSIONID,&DEPRESSIONVOLS,DEPRESSIONCVOLSH,
            nullptr,nullptr,nullptr,nullptr,nullptr,
            scale_in,scale_adjust_mask,scale_adjust_scale,nullptr,nullptr);
}

/*
 * @brief
 * Flow accumulation with depressions and reservoirs. Ordered version of SpreadFlowMD2DepressionReservoirSweep, iter_max
 * is only used when the sweeps are needed.
 */
inline GeoMapf * SpreadFlowMD2DepressionReservoir(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max, GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, bool store_depressionvol, GeoMapf * RESERVOIRID, std::vector<float> & RESERVOIRCVOLS, std::vector<float> & RESERVOIRINFLOW, std::vector<float> & RESERVOIRCAPPASS, std::vector<float> &RESERVOIRCAP, float scale)
{
    std::shared_ptr<FFFlowOrder> fo = GetFlowOrder(fracx1,fracx2,fracy1,fracy2);
    if(!fo || !fo->complete || fo->rows != source->data.nr_rows() || fo->cols != source->data.nr_cols())
    {
        return SpreadFlowMD2DepressionReservoirSweep(source,fracx1,fracx2,fracy1,fracy2,iter_max,DEPRESSIONID,DEPRESSIONVOLS,DEPRESSIONCVOLS,store_depressionvol,RESERVOIRID,RESERVOIRCVOLS,RESERVOIRINFLOW,RESERVOIRCAPPASS,RESERVOIRCAP,scale);
    }
    std::vector<float> temp;
    std::vector<float> temp2;
    std::vector<float> *DEPRESSIONCVOLSH;
    std::vector<float> *RESERVOIRCVOLSH;
    if(!store_depressionvol)
    {
        temp.resize(DEPRESSIONCVOLS.size(),0.0);
        temp2 = RESERVOIRCVOLS;
        DEPRESSIONCVOLSH = &temp;
        RESERVOIRCVOLSH = &temp2;
    }else
    {
        DEPRESSIONCVOLSH = &DEPRESSIONCVOLS;
        RESERVOIRCVOLSH = &RESERVOIRCVOLS;
    }
    std::vector<int> no_links;
    return SpreadFlowMD2OrderedStructures(source,fracx1,fracx2,fracy1,fracy2,fo.get(),true,
            no_links,no_links,no_links,nullptr,nullptr,nullptr,nullptr,
            DEPRESSIONID,&DEPRESSIONVOLS,DEPRESSIONCVOLSH,
            RESERVOIRID,RESERVOIRCVOLSH,&RESERVOIRINFLOW,&RESERVOIRCAPPASS,&RESERVOIRCAP,
            scale,nullptr,1.0f,nullptr,nullptr);
}

/*
 * @brief
 * Flow accumulation with depressions, reservoirs, culverts with a capacity and storm drains (drainage, with the drained
 * total in drainage_tot). Ordered version of SpreadFlowMD2DepressionReservoirCulvertSweep, iter_max is only used when the
 * sweeps are needed.
 */
inline GeoMapf * SpreadFlowMD2DepressionReservoirCulvert(GeoMapf * source ,GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max, GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, bool store_depressionvol, GeoMapf * RESERVOIRID, std::vector<float> & RESERVOIRCVOLS, std::vector<float> & RESERVOIRINFLOW, std::vector<float> & RESERVOIRCAPPASS, std::vector<float> &RESERVOIRCAP,
    GeoMapf * CULVERTID, std::vector<float>  &CULVERTQ, std::vector<float> &CULVERTF, std::vector<float>  &CULVERTFRAC,std::vector<float>  &CULVERTQTOT, std::vector<int>  CULVERTRS, std::vector<int>  CULVERTCS, std::vector<int>  CULVERTRT, std::vector<int> CULVERTCT,float scale, GeoMapf * drainage, GeoMapf * drainage_tot)
{
    std::vector<int> link_from;
    std::vector<int> link_to;
    std::vector<int> link_id;
    int n_ids = std::min(CULVERTFRAC.size(),std::min(CULVERTQ.size(),std::min(CULVERTF.size(),CULVERTQTOT.size())));
    GetCulvertLinks(source,CULVERTID,CULVERTRS,CULVERTCS,CULVERTRT,CULVERTCT,n_ids,link_from,link_to,link_id);
    std::shared_ptr<FFFlowOrder> fo = GetFlowOrderLinked(fracx1,fracx2,fracy1,fracy2,link_from,link_to);
    if(!fo || !fo->complete || fo->rows != source->data.nr_rows() || fo->cols != source->data.nr_cols())
    {
        return SpreadFlowMD2DepressionReservoirCulvertSweep(source,fracx1,fracx2,fracy1,fracy2,iter_max,DEPRESSIONID,DEPRESSIONVOLS,DEPRESSIONCVOLS,store_depressionvol,RESERVOIRID,RESERVOIRCVOLS,RESERVOIRINFLOW,RESERVOIRCAPPASS,RESERVOIRCAP,
                CULVERTID,CULVERTQ,CULVERTF,CULVERTFRAC,CULVERTQTOT,CULVERTRS,CULVERTCS,CULVERTRT,CULVERTCT,scale,drainage,drainage_tot);
    }
    FF::cout << "spread with depression and reservoir"<< DEPRESSIONVOLS.size() << " " << DEPRESSIONCVOLS.size() << " " <<RESERVOIRCVOLS.size() << " " << RESERVOIRCAP.size() <<  std::endl;
    std::vector<float> temp;
    std::vector<float> temp2;
    std::vector<float> *DEPRESSIONCVOLSH;
    std::vector<float> *RESERVOIRCVOLSH;
    if(!store_depressionvol)
    {
        temp.resize(DEPRESSIONCVOLS.size(),0.0);
        temp2 = RESERVOIRCVOLS;
        DEPRESSIONCVOLSH = &temp;
        RESERVOIRCVOLSH = &temp2;
    }else
    {
        DEPRESSIONCVOLSH = &DEPRESSIONCVOLS;
        RESERVOIRCVOLSH = &RESERVOIRCVOLS;
    }
    return SpreadFlowMD2OrderedStructures(source,fracx1,fracx2,fracy1,fracy2,fo.get(),true,
            link_from,link_to,link_id,&CULVERTFRAC,&CULVERTQ,&CULVERTF,&CULVERTQTOT,
            DEPRESSIONID,&DEPRESSIONVOLS,DEPRESSIONCVOLSH,
            RESERVOIRID,RESERVOIRCVOLSH,&RESERVOIRINFLOW,&RESERVOIRCAPPASS,&RESERVOIRCAP,
            scale,nullptr,1.0f,drainage,drainage_tot);
}

//the M2 of one cell from the M2 of its upstream neighbours (the update of SpreadFlowMD2VarianceSweep)
inline void VarianceCellM2(GeoMapf * source ,GeoMapf * source_acc, GeoMapf * prop_avg, GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, GeoMapf * M2, int r, int c)
{
    int rows = source->data.nr_rows();
    int cols = source->data.nr_cols();
    double w_x1 = 0.0;
    double av_x1 = 0.0;
    double m2_x1 = 0.0;
    if(c > 0)
    {
        if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(source->data[r][c-1]))
        {
            w_x1 = std::fabs(fracx2->data[r][c-1]) * source_acc->data[r][c-1];
            av_x1 = prop_avg->data[r][c-1];
            m2_x1 = std::fabs(fracx2->data[r][c-1]) * M2->data[r][c-1];
        }
    }
    double w_x2 = 0.0;
    double av_x2 = 0.0;
    double m2_x2 = 0.0;
    if(c < cols - 1)
    {
        if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(source->data[r][c+1]))
        {
            w_x2 = std::fabs(fracx1->data[r][c+1]) * source_acc->data[r][c+1];
            av_x2 = prop_avg->data[r][c+1];
            m2_x2 = std::fabs(fracx1->data[r][c+1]) * M2->data[r][c+1];
        }
    }
    double w_y1 = 0.0;
    double av_y1 = 0.0;
    double m2_y1 = 0.0;
    if(r > 0)
    {
        if((std::fabs(fracy2->data[r-1][c]) > 1e-10)  && !pcr::isMV(source->data[r-1][c]))
        {
            w_y1 = std::fabs(fracy2->data[r-1][c]) * source_acc->data[r-1][c];
            av_y1 = prop_avg->data[r-1][c];
            m2_y1 = std::fabs(fracy2->data[r-1][c]) * M2->data[r-1][c];
        }
    }
    double w_y2 = 0.0;
    double av_y2 = 0.0;
    double m2_y2 = 0.0;
    if(r < rows - 1)
    {
        if((std::fabs(fracy1->data[r+1][c])  > 1e-10) && !pcr::isMV(source->data[r+1][c]))
        {
            w_y2 = std::fabs(fracy1->data[r+1][c]) * source_acc->data[r+1][c];
            av_y2 = prop_avg->data[r+1][c];
            m2_y2 = std::fabs(fracy1->data[r+1][c]) *M2->data[r+1][c];
        }
    }
    double w_x = 0.0;
    double av_x= 0.0;
    double m2_x = 0.0;
    double w_y = 0.0;
    double av_y = 0.0;
    double m2_y = 0.0;
    if((w_x1 > 1e-10) && (w_x2 >  1e-10))
    {
        w_x = w_x1 + w_x2;
        av_x = (w_x1 * av_x1 + w_x2 * av_x2)/std::max(1e-12,w_x);
        m2_x = Combine_M2(w_x1,av_x1, m2_x1, w_x2,av_x2,m2_x2);
    }else if (w_x2 >  1e-10)
    {
        w_x = w_x2;
        av_x = av_x2;
        m2_x = m2_x2;
    }else if (w_x1 >  1e-10)
    {
        w_x = w_x1;
        av_x = av_x1;
        m2_x = m2_x1;
    }
    if((w_y2 >  1e-10) && (w_y1 >  1e-10))
    {
        w_y = w_y1 + w_y2;
        av_y = (w_y1 * av_y1 + w_y2 * av_y2)/std::max(1e-12,w_y);
        m2_y = Combine_M2(w_y1,av_y1, m2_y1, w_y2,av_y2,m2_y2);
    }else if (w_y2 >  1e-10)
    {
        w_y = w_y2;
        av_y = av_y2;
        m2_y = m2_y2;
    }else if (w_y1 >  1e-10)
    {
        w_y = w_y1;
        av_y = av_y1;
        m2_y = m2_y1;
    }
    if((w_x >  1e-10) && (w_y >  1e-10))
    {
        M2->data[r][c] = Combine_M2(w_y,av_y, m2_y, w_x,av_x,m2_x);
    }else if(w_x > 1e-10 )
    {
        M2->data[r][c] = m2_x + 1.0;
    }else if(w_y >  1e-10)
    {
        M2->data[r][c] = m2_y + 1.0;
    }
}

/*
 * @brief
 * Variance of a property along the flow (M2 divided by the accumulated source). Ordered version of
 * SpreadFlowMD2VarianceSweep: every cell gets its M2 once, after all its upstream cells. The sweeps never stop by
 * themselves, they run iter_max iterations, so this is the result for a large iter_max. iter_max is only used when the
 * sweeps are needed.
 */
inline GeoMapf * SpreadFlowMD2Variance(GeoMapf * source ,GeoMapf * source_acc, GeoMapf * prop_avg, GeoMapf * fracx1, GeoMapf * fracx2, GeoMapf * fracy1,GeoMapf * fracy2, int iter_max = 0)
{
    std::shared_ptr<FFFlowOrder> fo = GetFlowOrder(fracx1,fracx2,fracy1,fracy2);
    if(!fo || !fo->complete || fo->rows != source->data.nr_rows() || fo->cols != source->data.nr_cols())
    {
        return SpreadFlowMD2VarianceSweep(source,source_acc,prop_avg,fracx1,fracx2,fracy1,fracy2,iter_max);
    }
    int cols = fo->cols;
    GeoMapf *map = source->GetCopy0();
    GeoMapf * M2 = source->GetCopy0();
    for(int i : fo->order)
    {
        int r = i / cols;
        int c = i % cols;
        if(!pcr::isMV(source->data[r][c]))
        {
            VarianceCellM2(source,source_acc,prop_avg,fracx1,fracx2,fracy1,fracy2,M2,r,c);
        }
    }
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(source->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else {
                map->data[r][c] = M2->data[r][c]/std::max(1e-12f,source_acc->data[r][c]);
            }
        }
    }
    delete M2;
    return map;
}



#endif
