#ifndef MAPTRIGONOMETRICS_H
#define MAPTRIGONOMETRICS_H

#include "map.h"

template<typename T>
GeoMap<T> *sin(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::sin(x);})));}
template<typename T>
GeoMap<T> *cos(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::cos(x);})));}
template<typename T>
GeoMap<T> *sinh(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::sinh(x);})));}
template<typename T>
GeoMap<T> *cosh(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::cosh(x);})));}
template<typename T>
GeoMap<T> *atan2(const GeoMap<T> *m1, const GeoMap<T> *m2){ return new GeoMap(std::move(MapArithmatic(*m1,*m2,[](const T &x, const T &y){return std::atan2(x,y);})));}
template<typename T>
GeoMap<T> *tan(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::tan(x);})));}
template<typename T>
GeoMap<T> *tanh(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::tanh(x);})));}
template<typename T>
GeoMap<T> *acos(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::acos(x);})));}
template<typename T>
GeoMap<T> *asin(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::asin(x);})));}
template<typename T>
GeoMap<T> *acosh(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::acosh(x);})));}
template<typename T>
GeoMap<T> *asinh(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::asinh(x);})));}
template<typename T>
GeoMap<T> *atan(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::atan(x);})));}
template<typename T>
GeoMap<T> *atanh(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::atanh(x);})));}
template<typename T>
GeoMap<T> *sqrt(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::sqrt(x);})));}
template<typename T>
GeoMap<T> *abs(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::abs(x);})));}
template<typename T>
GeoMap<T> *exp(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::exp(x);})));}
template<typename T>
GeoMap<T> *log(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::log(x);})));}
template<typename T>
GeoMap<T> *log10(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::log10(x);})));}
template<typename T>
GeoMap<T> *log2(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::log2(x);})));}
template<typename T>
GeoMap<T> *round(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::round(x);})));}
template<typename T>
GeoMap<T> *floor(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::floor(x);})));}
template<typename T>
GeoMap<T> *ceil(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::ceil(x);})));}
template<typename T>
GeoMap<T> *erf(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::erf(x);})));}
template<typename T>
GeoMap<T> *hypot(const GeoMap<T> *m1, const GeoMap<T> *m2){ return new GeoMap(std::move(MapArithmatic(*m1,*m2,[](const T &x, const T &y){return std::hypot(x,y);})));}
template<typename T>
GeoMap<T> *lgamma(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::lgamma(x);})));}
template<typename T>
GeoMap<T> *tgamma(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return std::tgamma(x);})));}
template<typename T>
GeoMap<T> *min(const GeoMap<T> *m1, const GeoMap<T> *m2){ return new GeoMap(std::move(MapArithmatic(*m1,*m2,[](const T &x, const T &y){return std::min(x,y);})));}
template<typename T>
GeoMap<T> *max(const GeoMap<T> *m1, const GeoMap<T> *m2){ return new GeoMap(std::move(MapArithmatic(*m1,*m2,[](const T &x, const T &y){return std::max(x,y);})));}
template<typename T>
GeoMap<T> *sign(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x){return x < 0.0? -1.0:1.0;})));}
template<typename T>
// 1 where a cell has no value (missing, not a number or infinite), 0 where it has one (also zero); the missing cells
// are seen as well, so this does not go through CallMapSingleFunc (which leaves them missing)
GeoMap<T> *IsMV(const GeoMap<T> *m)
{
    GeoMap<T> * res = m->GetCopy();
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++)
        {
            T x = m->data[r][c];
            res->data[r][c] = (pcr::isMV(x) || !std::isfinite(x))? (T)(1) : (T)(0);
        }
    }
    return res;
}
template<typename T>
GeoMap<T> *SetMV(const GeoMap<T> *m){ return new GeoMap(std::move(CallMapSingleFunc(*m,[](const T &x_notused){float x;pcr::setMV(x); return x;})));}


#endif // MAPTRIGONOMETRICS_H
