#ifndef TIMESERIES_H
#define TIMESERIES_H

#include "elementwiseoperateable.h"

template<typename T>
class TimeSeries : public ElementWiseOperateAble<T>
{
private:
    std::vector<T> m_Data;

public:
    inline TimeSeries(size_t size = 0, T value = 0)
    {

    }
};

using TimeSeriesD = TimeSeries<double>;
using TimeSeriesF = TimeSeries<float>;
using TimeSeriesI = TimeSeries<int>;
using TimeSeriesUI = TimeSeries<unsigned int>;
using TimeSeriesC = TimeSeries<char>;
using TimeSeriesUC = TimeSeries<unsigned char>;

#endif // TIMESERIES_H
