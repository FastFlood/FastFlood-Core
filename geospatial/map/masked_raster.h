#pragma once
#include "../common/pcrtypes.h"
#include <cmath>
#include <type_traits>
#include "raster.h"
#include "iostream"

#define FOR_ROW_COL_RASTER_MV(map) for(int r = 0; r < map->nr_rows(); r++)\
    for (int c = 0; c < map->nr_cols(); c++)\
    if(!pcr::isMV(map[r][c]))

#define FOR_ROW_COL_RASTER(map) for(int r = 0; r < map->nr_rows(); r++)\
    for (int c = 0; c < map->nr_cols(); c++)


template<
    typename T>
class MaskedRaster:
    public Raster<T>
{

public:

                   MaskedRaster        ();

                   MaskedRaster        (std::initializer_list<
                                            std::initializer_list<T>> const&
                                                values);

                   MaskedRaster        (size_t nr_rows,
                                        size_t nr_cols,
                                        double north=0.0,
                                        double west=0.0,
                                        double cell_size=1.0);

                   MaskedRaster        (size_t nr_rows,
                                        size_t nr_cols,
                                        double north,
                                        double west,
                                        double cell_sizeX,
                                        double cell_sizeY);

                   MaskedRaster        (MaskedRaster const& other)=default;

                   MaskedRaster        (MaskedRaster&& other)=default;

    virtual        ~MaskedRaster       ()=default;

    MaskedRaster&  operator=           (MaskedRaster const& other)=default;

    MaskedRaster&  operator=           (MaskedRaster&& other)=default;

    bool           is_mv               (size_t index) const;

    bool           is_mv               (size_t row,
                                        size_t col) const;

    void           set_mv              (size_t index);

    void           set_mv              (size_t row,
                                        size_t col);

    void           set_all_mv          ();

    void           replace_with_mv     (T const& value);
    void           replace_nonfinite_with_mv();
    void           offsetscale         (T const& scale,T const& offset);
private:

};


template<
    typename T>
inline MaskedRaster<T>::MaskedRaster()

    : Raster<T>()

{
}


template<
    typename T>
inline MaskedRaster<T>::MaskedRaster(
    std::initializer_list<std::initializer_list<T>> const& values)

    : Raster<T>(values)

{
}


template<
    typename T>
inline MaskedRaster<T>::MaskedRaster(
    size_t nr_rows,
    size_t nr_cols,
    double north,
    double west,
    double cell_size)

    : Raster<T>(nr_rows, nr_cols, north, west, cell_size)

{
}


template<
    typename T>
inline MaskedRaster<T>::MaskedRaster(
    size_t nr_rows,
    size_t nr_cols,
    double north,
    double west,
    double cell_sizeX,
    double cell_sizeY)

    : Raster<T>(nr_rows, nr_cols, north, west, cell_sizeX,cell_sizeY)

{
}


template<
    typename T>
inline bool MaskedRaster<T>::is_mv(
    size_t index) const
{
    return pcr::isMV<T>(this->cell(index));
}


template<
    typename T>
inline bool MaskedRaster<T>::is_mv(
    size_t row,
    size_t col) const
{
    return pcr::isMV<T>(this->cell(row, col));
}


template<
    typename T>
inline void MaskedRaster<T>::set_mv(
    size_t index)
{
    pcr::setMV<T>(this->cell(index));
}


template<
    typename T>
inline void MaskedRaster<T>::set_mv(
    size_t row,
    size_t col)
{
    pcr::setMV<T>(this->cell(row, col));
}


template<
    typename T>
inline void MaskedRaster<T>::set_all_mv()
{
    pcr::setMV<T>(&this->cell(0), this->nr_cells());
}


template<
    typename T>
inline void MaskedRaster<T>::replace_with_mv(
    T const& value)
{
    T* it = &this->cell(0);

    for(size_t i = 0; i < this->nr_cells(); ++i, ++it) {
        if(*it == value) {
            pcr::setMV(*it);
        }
    }
}

//NaN and +-Inf become missing values (floating point rasters only). A file may mark its nodata as NaN (common for
//lidar and GIS exports) or contain NaN without any nodata value: replace_with_mv compares with ==, which never matches
//NaN, and the missing value check (pcr::isMV) only knows its own bit pattern, so such cells would otherwise enter the
//model as valid elevations or values and spread garbage through every step that only checks pcr::isMV.
template<
    typename T>
inline void MaskedRaster<T>::replace_nonfinite_with_mv()
{
    if constexpr (std::is_floating_point_v<T>) {
        T* it = &this->cell(0);
        for(size_t i = 0; i < this->nr_cells(); ++i, ++it) {
            if(!pcr::isMV(*it) && !std::isfinite(*it)) {
                pcr::setMV(*it);
            }
        }
    }
}

template<
    typename T>
inline void MaskedRaster<T>::offsetscale(
    T const& scale,T const& offset)
{
    T* it = &this->cell(0);

    for(size_t i = 0; i < this->nr_cells(); ++i, ++it) {
        {
            (*it) = (*it)*scale + offset;
        }
    }
}

