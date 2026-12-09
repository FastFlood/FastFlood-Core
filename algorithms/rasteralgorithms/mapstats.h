#ifndef MAPSTATS_H
#define MAPSTATS_H

#include <mutex>
#include <limits>
#include "../geospatial/map/map.h"
#include "../common/defines.h"
//====================
// Map Stats
// Contains some simple GeoMap
// analysis functions
// both for in-map placement and reduction functions
// all multithreaded
// operators on two floats: min/max/+/-


// adds to an atomic double (std::atomic<double>::operator+= is of C++20, and not in every standard library, such as
// that of Emscripten): a compare-and-swap loop, as the library does it
inline void MapStatsAtomicAdd(std::atomic<double> & x, double y)
{
    double cur = x.load(std::memory_order_relaxed);
    while(!x.compare_exchange_weak(cur,cur + y,std::memory_order_relaxed))
    {
    }
}

//c++ had std::atomic<float>::fetch_min and fetch_max
//we are not using these yet, but they should be interesting

//OpenMP Implementation with reduction clause,
//not used here, in favor of a more generic but slightly slower implementation
//using the lock-free work-stealing threadpool
/*#if FF_OMP

    double total = 0.0;


    #pragma omp parallel for collapse(2) reduction(+:total)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
            }else
            {
                total += Other->data[r][c];

            }
        }
    }


    #pragma omp parallel for collapse(2)
    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                map->data[r][c] = total;
            }
        }
    }


#else*/
template <typename T, typename Callable, typename CallableAtomic>
inline double MapReduceByOperatorMultiThreaded(const GeoMap<T>* map, Callable && f, CallableAtomic && g, double init = 0.0)
{

    //every row starts at the neutral value init of the operator (0 for sums, +-infinity for a minimum or maximum),
    //rows without values are left out
    std::atomic<double> result = init;
    std::mutex m;
    GetTPool().parallel_for(0,map->nrRows(),[&](size_t j){

        double resultj = init;
        bool has = false;
        size_t r = j;
        for(size_t c = 0; c < map->nrCols(); c++)
        {
            if(!pcr::isMV(map->data[r][c]))
            {
                resultj = f(resultj, map->data[r][c]);
                has = true;
            }
        }
        if(has)
        {
            std::lock_guard<std::mutex> lock(m);
            g(result,resultj);
        }

    });
    GetTPool().waitext();

    return result.load();

}



template <typename T, typename Callable, typename CallableAtomic>
inline double MapReduceByOperatorMultiThreadedCounted(const GeoMap<T> *map, Callable && f, CallableAtomic && g, size_t & count, double init = 0.0)
{

    //(as MapReduceByOperatorMultiThreaded: every row starts at the neutral value init)
    std::atomic<double> result = init;
    std::atomic<size_t> count_t = 0;
    std::mutex m;
    GetTPool().parallel_for(0,map->nrRows(),[&](size_t j){


        double resultj = init;
        size_t r = j;
        size_t counth = 0;
        for(size_t c = 0; c < map->nrCols(); c++)
        {
            if(!pcr::isMV(map->data[r][c]))
            {
                resultj = f(resultj, map->data[r][c]);
                counth ++;
            }
        }

        count_t += counth;
        if(counth > 0)
        {
            std::lock_guard<std::mutex> lock(m);
            g(result,resultj);
        }

    });

    GetTPool().waitext();
    count = count_t;
    return result.load();

}

template <typename T, typename Callable, typename CallableAtomic>
inline GeoMap<T>* MapWindowReduceByOperatorMultiThreadedCounted(const GeoMap<T> *map, double windowsize, Callable && f, CallableAtomic && g, double init = 0.0)
{
    GeoMap<T>* res = map->GetCopy();

    GetTPool().parallel_for(0,map->nrRows(),[&](size_t j){


        int r = j;
        for(int c = 0; c < map->nrCols(); c++)
        {
            if(!pcr::isMV(map->data[r][c]))
            {
                //now do window
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/map->cellSize())));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,map->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,map->nrCols()-1);

                double w =0.0;

                //(the start of the reduction: 0 for sums, +-infinity for the minimum and maximum)
                double resultj = init;
                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(map->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {
                                w += 1.0f;

                                resultj = f(resultj,map->data[rn][cn],1.0);
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * map->cellSize();
                                float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/map->cellSize()) + 0.5f)));
                                w += wrncn;

                                resultj = f(resultj,map->data[rn][cn],wrncn);
                            }
                        }
                    }
                }
                if(w > 1e-12f)
                {
                    double finalresj= g(resultj,w);
                    res->data[r][c] = finalresj;

                }else
                {
                    pcr::setMV(res->data[r][c]);
                }


            }
        }


    });
    GetTPool().waitext();

    return res;

}
inline GeoMapf * MapWindowAverage(const GeoMapf * map, const double radius)
{
    return MapWindowReduceByOperatorMultiThreadedCounted(map,radius,
    [](const double &x, const double &y,  const double & w)
    {
        return x+w*y;
    },[](const double &x, const double &w)
    {
        return x/std::max(1e-12,w);
    });

}
inline GeoMapf * MapWindowTotal(const GeoMapf * map, const double radius)
{
    return MapWindowReduceByOperatorMultiThreadedCounted(map,radius,
    [](const double &x, const double &y,  const double & w)
    {
        return x+w*y;
    },[](const double &x, const double &w)
    {
        return x;
    });
}
inline GeoMapf * MapWindowMinimum(const GeoMapf * map, const double radius)
{
    return MapWindowReduceByOperatorMultiThreadedCounted(map,radius,
    [](const double &x, const double &y,  const double & w)
    {
        return std::min(x,y);
    },[](const double &x, const double &w)
    {
        return x;
    },std::numeric_limits<double>::infinity());
}
inline GeoMapf * MapWindowMaximum(const GeoMapf * map, const double radius)
{
    return MapWindowReduceByOperatorMultiThreadedCounted(map,radius,
    [](const double &x, const double &y,  const double & w)
    {
        return std::max(x,y);
    },[](const double &x, const double &w)
    {
        return x;
    },-std::numeric_limits<double>::infinity());
}

inline GeoMapf * MapWindowMajority(const GeoMapf * Other,const double WindowSize)
{

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/Other->cellSize())));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                std::vector<int> classes;
                std::vector<float> vals;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {
                                w += 1.0f;

                                bool found = false;
                                int class_current = (int)Other->data[rn][cn];
                                int i;
                                for(i= 0; i < classes.size(); i++)
                                {
                                    if(class_current == classes.at(i))
                                    {
                                        found = true;
                                        break;
                                    }

                                }

                                if(found)
                                {
                                    vals.at(i) += 1.0;
                                }else
                                {
                                    i = classes.size();
                                    classes.push_back(class_current);
                                    vals.push_back(0.0);
                                    vals.at(i) += 1.0;
                                }

                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));
                                w += wrncn;

                                bool found = false;
                                int class_current = (int)Other->data[rn][cn];
                                int i;
                                for(i= 0; i < classes.size(); i++)
                                {
                                    if(class_current == classes.at(i))
                                    {
                                        found = true;
                                        break;
                                    }

                                }

                                if(found)
                                {
                                    vals.at(i) += wrncn;
                                }else
                                {
                                    i = classes.size();
                                    classes.push_back(class_current);
                                    vals.push_back(0.0);
                                    vals.at(i) += wrncn;
                                }

                            }
                        }

                    }
                }


                if(w > 0.0f)
                {
                    double max = vals.at(0);
                    int index = 0;

                    for(int i = 0; i < vals.size(); i++)
                    {
                        if(vals.at(i) > max){
                            index = i;
                            max = vals.at(i);
                        }
                    }
                    map->data[r][c] = classes.at(index);
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }
    return map;


}

inline GeoMapf * MapWindowVariance(const GeoMapf * Other,const double WindowSize)
{

    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/Other->cellSize())));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {
                                w += 1.0f;
                                val += Other->data[rn][cn];
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));
                                w += wrncn;
                                val += wrncn * Other->data[rn][cn];
                            }
                        }

                    }
                }

                float mean =val/w;

                float variance = 0.0;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {

                                variance += (Other->data[rn][cn]-mean)*(Other->data[rn][cn]-mean);
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));

                                variance += wrncn *(Other->data[rn][cn]-mean)*(Other->data[rn][cn]-mean);
                            }
                        }

                    }
                }

                variance = variance/w;

                if(w > 0.0f)
                {
                    map->data[r][c] =std::sqrt(variance);
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }
    return map;


}

inline GeoMapf * MapWindowStandardDeviation(const GeoMapf * Other,const double WindowSize)
{


    MaskedRaster<float> raster_data(Other->data.nr_rows(), Other->data.nr_cols(), Other->data.north(), Other->data.west(), Other->data.cell_size(),Other->data.cell_sizeY());
    GeoMapf *map = new GeoMapf(std::move(raster_data),Other->projectionstring(),"");

    for(int r = 0; r < Other->data.nr_rows();r++)
    {
        for(int c = 0; c < Other->data.nr_cols();c++)
        {
            if(pcr::isMV(Other->data[r][c]))
            {
                pcr::setMV(map->data[r][c]);
            }else
            {
                float windowsize = WindowSize;
                int cells = std::max(0,(int)(std::floor(0.5*windowsize/Other->cellSize())));

                int rbegin = std::max(r-cells,0);
                int rend = std::min(r+cells,Other->nrRows()-1);
                int cbegin = std::max(c-cells,0);
                int cend = std::min(c+cells,Other->nrCols()-1);

                float val = 0.0f;
                float w = 0.0f;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {
                                w += 1.0f;
                                val += Other->data[rn][cn];
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));
                                w += wrncn;
                                val += wrncn * Other->data[rn][cn];
                            }
                        }

                    }
                }

                float mean =val/w;

                float variance = 0.0;

                for(int rn = rbegin; rn < rend + 1; rn++)
                {
                    for(int cn = cbegin; cn < cend + 1; cn++)
                    {
                        if(!pcr::isMV(Other->data[rn][cn]))
                        {

                            if(rn == r && cn == c)
                            {

                                variance += (Other->data[rn][cn]-mean)*(Other->data[rn][cn]-mean);
                            }else
                            {
                                float dist = (float)(std::min(std::abs(c - cn),std::abs(r - rn))) * Other->cellSize();
                                float wrncn = std::max(0.0,std::min(1.0,(((windowsize-dist)/Other->cellSize()) + 0.5f)));

                                variance += wrncn *(Other->data[rn][cn]-mean)*(Other->data[rn][cn]-mean);
                            }
                        }

                    }
                }

                variance = variance/w;

                if(w > 0.0f)
                {
                    map->data[r][c] =variance;
                }else {
                    pcr::setMV(map->data[r][c]);
                }
            }
        }
    }
    return map;


}

inline double MapMinimumRed(const GeoMapf * map)
{

    size_t count = 0;
    std::mutex l;
    double min = MapReduceByOperatorMultiThreadedCounted(map,
        [&](const float &x, const float &y){return std::min(x,y);},
        [&](std::atomic<double>&x, const double &y){ l.lock(); x = std::min(x.load(),y); l.unlock();},
        count, std::numeric_limits<double>::infinity()
    );
    if(count == 0)
    {
        pcr::setMV(min);
    }
    return min;
}
inline double MapMaximumRed(const GeoMapf * map)
{
    size_t count = 0;
    std::mutex l;
    double min = MapReduceByOperatorMultiThreadedCounted(map,
        [&](const float &x, const float &y){return std::max(x,y);},
        [&](std::atomic<double>&x, const double &y){ l.lock(); x = std::max(x.load(),y); l.unlock();},
        count, -std::numeric_limits<double>::infinity()
    );
    if(count == 0)
    {
        pcr::setMV(min);
    }
    return min;
}
inline double MapTotalRed(const GeoMapf * map)
{
    return MapReduceByOperatorMultiThreaded(map,
        [](const float &x, const float &y){return x+y;},
        [](std::atomic<double>&x, const double &y){ MapStatsAtomicAdd(x,y);}
    );
}
inline double MapAverageRed(const GeoMapf * map)
{
    size_t count = 0;
    double total = MapReduceByOperatorMultiThreadedCounted(map,
        [](const float &x, const float &y){return x+y;},
        [](std::atomic<double>&x, const double &y){ MapStatsAtomicAdd(x,y);},
            count
    );
    return total/((double)(std::max((size_t)1,count)));
}

inline double MapMajorityRed(const GeoMapf * map)
{
    double ret = 0.0;
    float val = 0.0f;
    float w = 0.0f;

    std::vector<int> classes;
    std::vector<float> vals;
    for(int r = 0; r < map->data.nr_rows();r++)
    {
        for(int c = 0; c < map->data.nr_cols();c++)
        {
            if(!pcr::isMV(map->data[r][c]))
            {
                w += 1.0;
                bool found = false;
                int class_current = (int)map->data[r][c];
                int i;
                for(i= 0; i < classes.size(); i++)
                {
                    if(class_current == classes.at(i))
                    {
                        found = true;
                        break;
                    }

                }

                if(found)
                {
                    vals.at(i) += 1.0;
                }else
                {
                    i = classes.size();
                    classes.push_back(class_current);
                    vals.push_back(0.0);
                    vals.at(i) += 1.0;
                }
            }
        }
    }

    if(w > 0.0f)
    {
        double max = vals.at(0);
        int index = 0;

        for(int i = 0; i < vals.size(); i++)
        {
            if(vals.at(i) > max){
                index = i;
                max = vals.at(i);
            }
        }
        ret = classes.at(index);
    }else {
        pcr::setMV(ret);
    }
    return ret;
}
inline double MapVarianceRed(const GeoMapf * map)
{
    double avg = MapAverageRed(map);
    size_t count = 0;
    double total = MapReduceByOperatorMultiThreadedCounted(map,
        [&](const float &x, const float &y){return x+(y-avg)*(y-avg);},
        [&](std::atomic<double>&x, const double &y){ MapStatsAtomicAdd(x,y);},
        count
    );
    return total/((double)(std::max((size_t)1,count)));
}

inline double MapStandardDeviationRed(const GeoMapf * map)
{
    return std::sqrt(MapVarianceRed(map));
}

inline GeoMapf * MapMinimum(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapMinimumRed(map));
}
inline GeoMapf * MapMaximum(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapMaximumRed(map));
}
inline GeoMapf * MapTotal(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapTotalRed(map));
}
inline GeoMapf * MapAverage(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapAverageRed(map));
}
inline GeoMapf * MapMajority(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapMajorityRed(map));
}
inline GeoMapf * MapStandardDeviation(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapStandardDeviationRed(map));
}
inline GeoMapf * MapVariance(const GeoMapf * map)
{
    return MakeMapCopy(map,(float)MapVarianceRed(map));
}


#endif // MAPSTATS_H
