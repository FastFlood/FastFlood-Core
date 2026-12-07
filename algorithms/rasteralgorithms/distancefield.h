#ifndef FF_DISTANCEFIELD_H
#define FF_DISTANCEFIELD_H

#include <cmath>
#include <memory>
#include "../../geospatial/map/map.h"

inline float absMax(float a, float b)
{
    a = std::fabs(a);
    if(std::fabs(b) < a)
    {
        return b<0.0? -a:a;
    }
    return b;
}
inline float absMin(float a, float b)
{
    //(std::fabs: a plain abs of floats can be the abs of ints, which compares the whole numbers only)
    return std::fabs(a) < std::fabs(b) ? a : b;
}

inline float negSign(float v)
{
    return v < 0.0 ? -1.0 : 1.0;
}


inline float eikonal1d(float h, float v, float g)
{
    float hv = absMin(h, v);
    return hv + g * negSign(hv);
}

inline float eikonal2d(float h, float v, float g)
{
    float hv = h + v;
    float d = hv*hv - 2.0 * (h*h + v*v - g*g);
    if (d < g*g) return 1e30f;
    return 0.5 * (hv + sqrt(d) * negSign(hv));
}


inline std::shared_ptr<GeoMapf> EikonalSolve(std::shared_ptr<GeoMapf> mask, float dx, int iter_max)
{
    if(iter_max <= 0)
    {
        iter_max = std::max(mask->nrRows(),mask->nrCols());
    }

    GeoMapf * res = mask->GetCopy0();

    bool stop =false;
    int i = 0;
    int i2 = 0;

    //#pragma omp for collapse(2)
    for(int r = 0; r < res->data.nr_rows();r++)
    {
        for(int c = 0; c < res->data.nr_cols();c++)
        {

            if(!pcr::isMV(res->data[r][c]))
            {
                if(mask->data[r][c] >= 0.5f)
                {
                    res->data[r][c] = 0.0f;
                    //resN->data[r][c] = 0.0f;
                }else
                {

                    res->data[r][c] = 1e30f;
                    //resN->data[r][c] = 1e30f;
                }
            }

        }
    }

    //#pragma omp parallel private(stop) shared(i)
    {
        double _dx = std::fabs(res->cellSizeX());
        double _dy = std::fabs(res->cellSizeY());




        //#pragma omp critical
        {
            i = 0;

        }


        while( true)
        {
            //#pragma omp single
            {

                stop = false;
                i = i+1;
            }

            //#pragma omp barrier

            bool do_stop = false;

            //#pragma omp critical
            {
                i2 = i;
                if(i2>= iter_max)
                {
                    stop = true;
                    do_stop = true;
                }
            }

            //#pragma omp barrier

            if(do_stop)
            {
                break;
            }


            float progress = ((float)(i))/std::max(1.0f,((float)(iter_max)));


            //#pragma omp for collapse(2)
            for(int r = 0; r < res->data.nr_rows();r++)
            {
                for(int c = 0; c < res->data.nr_cols();c++)
                {
                    //Get Q Total

                    if(!pcr::isMV(res->data[r][c]))
                    {
                        float dis = res->data[r][c];
                        float dis_x1 = OUTORMV(res,r,c-1)?dis:res->data[r][c-1];
                        float dis_x2 = OUTORMV(res,r,c+1)?dis:res->data[r][c+1];
                        float dis_y1 = OUTORMV(res,r-1,c)?dis:res->data[r-1][c];
                        float dis_y2 = OUTORMV(res,r+1,c)?dis:res->data[r+1][c];

                        float h = absMin(dis_x1,dis_x2);
                        float v = absMin(dis_y1,dis_y2);

                        float cur = dis;

                        float e1 = eikonal1d(h,v,dx);
                        float e2 = eikonal2d(h,v,dx);

                        float newv = absMin(e1,e2);
                        res->data[r][c] = absMin(newv,cur);

                    }
                }
            }
            for(int r = res->data.nr_rows()-1; r>-1;r--)
            {
                for(int c = 0; c < res->data.nr_cols();c++)
                {
                    //Get Q Total

                    if(!pcr::isMV(res->data[r][c]))
                    {
                        float dis = res->data[r][c];
                        float dis_x1 = OUTORMV(res,r,c-1)?dis:res->data[r][c-1];
                        float dis_x2 = OUTORMV(res,r,c+1)?dis:res->data[r][c+1];
                        float dis_y1 = OUTORMV(res,r-1,c)?dis:res->data[r-1][c];
                        float dis_y2 = OUTORMV(res,r+1,c)?dis:res->data[r+1][c];

                        float h = absMin(dis_x1,dis_x2);
                        float v = absMin(dis_y1,dis_y2);

                        float cur = dis;

                        float e1 = eikonal1d(h,v,dx);
                        float e2 = eikonal2d(h,v,dx);

                        float newv = absMin(e1,e2);
                        res->data[r][c] = absMin(newv,cur);

                    }
                }
            }
            for(int r = 0; r < res->data.nr_rows();r++)
            {
                for(int c = res->data.nr_cols()-1; c >-1 ;c--)
                {
                    //Get Q Total

                    if(!pcr::isMV(res->data[r][c]))
                    {
                        float dis = res->data[r][c];
                        float dis_x1 = OUTORMV(res,r,c-1)?dis:res->data[r][c-1];
                        float dis_x2 = OUTORMV(res,r,c+1)?dis:res->data[r][c+1];
                        float dis_y1 = OUTORMV(res,r-1,c)?dis:res->data[r-1][c];
                        float dis_y2 = OUTORMV(res,r+1,c)?dis:res->data[r+1][c];

                        float h = absMin(dis_x1,dis_x2);
                        float v = absMin(dis_y1,dis_y2);

                        float cur = dis;

                        float e1 = eikonal1d(h,v,dx);
                        float e2 = eikonal2d(h,v,dx);

                        float newv = absMin(e1,e2);
                        res->data[r][c] = absMin(newv,cur);

                    }
                }
            }
            for(int r = res->data.nr_rows()-1; r>-1;r--)
            {
                for(int c = res->data.nr_cols()-1; c >-1 ;c--)
                {
                    //Get Q Total

                    if(!pcr::isMV(res->data[r][c]))
                    {
                        float dis = res->data[r][c];
                        float dis_x1 = OUTORMV(res,r,c-1)?dis:res->data[r][c-1];
                        float dis_x2 = OUTORMV(res,r,c+1)?dis:res->data[r][c+1];
                        float dis_y1 = OUTORMV(res,r-1,c)?dis:res->data[r-1][c];
                        float dis_y2 = OUTORMV(res,r+1,c)?dis:res->data[r+1][c];

                        float h = absMin(dis_x1,dis_x2);
                        float v = absMin(dis_y1,dis_y2);

                        float cur = dis;

                        float e1 = eikonal1d(h,v,dx);
                        float e2 = eikonal2d(h,v,dx);

                        float newv = absMin(e1,e2);
                        res->data[r][c] = absMin(newv,cur);

                    }
                }
            }




            //#pragma omp barrier

        }

       //#pragma omp barrier

    }

    float maxdist = 0.0;
    for(int r = 0; r < res->data.nr_rows();r++)
    {
        for(int c = 0; c < res->data.nr_cols();c++)
        {
            if(!pcr::isMV(res->data[r][c]))
            {

                if(res->data[r][c] < 0.9e30f)
                {
                    maxdist = std::max(maxdist,res->data[r][c]);
                }
            }
        }
    }

    //#pragma omp for collapse(2)
    for(int r = 0; r < res->data.nr_rows();r++)
    {
        for(int c = 0; c < res->data.nr_cols();c++)
        {
            if(res->data[r][c] >= 1e30f)
            {
               res->data[r][c] = maxdist;
            }
        }
    }


    return std::shared_ptr<GeoMapf>(res);
}


inline std::shared_ptr<GeoMapf> MapSpreadM(std::shared_ptr<GeoMapf>  points ,std::shared_ptr<GeoMapf>  friction_start,std::shared_ptr<GeoMapf>  friction)
{

    if(!(friction_start->data.nr_rows() ==  points->data.nr_rows() && friction_start->data.nr_cols() ==  points->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match");
        throw -1;
    }

    if(!(friction->data.nr_rows() ==  points->data.nr_rows() && friction->data.nr_cols() ==  points->data.nr_cols()))
    {
        FF_ERROR("Numbers of rows and column do not match");
        throw -1;
    }

    std::shared_ptr<GeoMapf> map = points->GetCopySP0();


    //initialize the map with friction values
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(points->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else if(FH_ASMAP_BOOLFROMFLOAT(points->data[r][c]))
            {
                float v_fricstart = friction_start->data[r][c];
                map->data[r][c] = v_fricstart;

            }else {
                map->data[r][c] = 1e31;
            }
        }
    }


    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change)
    {
        iter ++;
        change = false;


        //first we move in right-lower direction
        for(int r = 0; r < map->data.nr_rows();r++)
        {
            for(int c = 0; c < map->data.nr_cols();c++)
            {
                float v_points = points->data[r][c];
                float v_current = map->data[r][c];
                float v_fric = friction->data[r][c];

                if(!pcr::isMV(v_points))
                {
                    if((r-1 > -1))
                    {
                        float vn_points = points->data[r-1][c];
                        float vn_fric = friction->data[r-1][c];
                        float vn_current = map->data[r-1][c];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric))*dx);

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;


                        }
                    }

                    if((c-1 > -1))
                    {
                        float vn_points = points->data[r][c-1];
                        float vn_fric = friction->data[r][c-1];
                        float vn_current = map->data[r][c-1];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric))*dx);

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;
                        }
                    }
                }
            }
        }

        //then we move in left-upper direction
        for(int r = map->data.nr_rows()-1; r > -1 ;r--)
        {
            for(int c = map->data.nr_cols()-1; c > -1 ;c--)
            {
                float v_points = points->data[r][c];
                float v_current = map->data[r][c];
                float v_fric = friction->data[r][c];

                if(!pcr::isMV(v_points))
                {
                    if((r+1 < map->data.nr_rows()))
                    {
                        float vn_points = points->data[r+1][c];
                        float vn_fric = friction->data[r+1][c];
                        float vn_current = map->data[r+1][c];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric))*dx);

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;


                        }
                    }

                    if((c+1 < map->data.nr_cols()))
                    {
                        float vn_points = points->data[r][c+1];
                        float vn_fric = friction->data[r][c+1];
                        float vn_current = map->data[r][c+1];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric))*dx);

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;
                        }
                    }
                }

            }
        }

        first = false;

    }

    return map;


}


inline std::shared_ptr<GeoMapf> MapSpread(std::shared_ptr<GeoMapf> points ,std::shared_ptr<GeoMapf> friction_start,float friction)
{
    MaskedRaster<float> raster_data(points->data.nr_rows(), points->data.nr_cols(), points->data.north(), points->data.west(), points->data.cell_size(),points->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),points->projectionstring(),"");


    //initialize the map with friction values
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(pcr::isMV(points->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else if((points->data[r][c] > 0.5))
            {
                float v_fricstart = friction_start->data[r][c];
                map->data[r][c] = v_fricstart;

            }else {
                map->data[r][c] = 1e31;
            }
        }
    }


    float dx = map->cellSize();

    //we keep iterating through this algorithm untill there is no change left to make
    bool change = true;
    bool first = true;

    int iter = 0;

    while(change)
    {
        iter ++;
        change = false;


        //first we move in right-lower direction
        for(int r = 0; r < map->data.nr_rows();r++)
        {
            for(int c = 0; c < map->data.nr_cols();c++)
            {
                float v_points = points->data[r][c];
                float v_current = map->data[r][c];
                float v_fric = friction;

                if(!pcr::isMV(v_points))
                {
                    if((r-1 > -1))
                    {
                        float vn_points = points->data[r-1][c];
                        float vn_fric = friction;
                        float vn_current = map->data[r-1][c];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric)));

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;


                        }
                    }

                    if((c-1 > -1))
                    {
                        float vn_points = points->data[r][c-1];
                        float vn_fric = friction;
                        float vn_current = map->data[r][c-1];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric)));

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;
                        }
                    }
                }
            }
        }

        //then we move in left-upper direction
        for(int r = map->data.nr_rows()-1; r > -1 ;r--)
        {
            for(int c = map->data.nr_cols()-1; c > -1 ;c--)
            {
                float v_points = points->data[r][c];
                float v_current = map->data[r][c];
                float v_fric = friction;

                if(!pcr::isMV(v_points))
                {
                    if((r+1 < map->data.nr_rows()))
                    {
                        float vn_points = points->data[r+1][c];
                        float vn_fric = friction;
                        float vn_current = map->data[r+1][c];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric)));

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;


                        }
                    }

                    if((c+1 < map->data.nr_cols()))
                    {
                        float vn_points = points->data[r][c+1];
                        float vn_fric = friction;
                        float vn_current = map->data[r][c+1];

                        float v_new = vn_current + std::fabs((0.5f * (vn_fric + v_fric)));

                        if(v_new < v_current)
                        {
                            change  = true;
                            map->data[r][c] = v_new;
                            v_current = v_new;
                        }
                    }
                }

            }
        }

        first = false;

    }

    return std::shared_ptr<GeoMapf>(map);


}


#endif
