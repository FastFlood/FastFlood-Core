#ifndef CsfMapH
#define CsfMapH


#include "../common/object.h"
#include "masked_raster.h"
#include <functional>
#include <iostream>
#include <cmath>
#include "../util/fhmath.h"
#ifndef FASTFLOOD_WASM
#include "../util/serialization.h"
#endif
#include "../geospatial/shape/boundingbox.h"
#include "../util/stringutil.h"
#include "../geoobject.h"

#define FOR_ROW_COL_MV(map) for(int r = 0; r < map->nrRows(); r++)\
    for (int c = 0; c < map->nrCols(); c++)\
    if(!pcr::isMV(map->data[r][c]))

#define FOR_ROW_COL(map) for(int r = 0; r < map->nrRows(); r++)\
    for (int c = 0; c < map->nrCols(); c++)\

#define MAPMATH_PI 3.14159f

#define Drc data[r][c]

#define FH_ASMAP_BOOLFROMFLOAT(x) (x>0.5f?true:false)

#ifndef SWAPMAP
#define SWAPMAP(x, y) do { GeoMap * SWAP = x; x = y; y = SWAP; } while (0)
#endif

static inline bool FuzzyCompare(double p1, double p2)
{
    return (std::abs(p1 - p2) * 1000000000000. <= std::min(std::abs(p1), std::abs(p2)));
}

static inline bool FuzzyCompare(float p1, float p2)
{
    return (std::abs(p1 - p2) * 100000.f <= std::min(std::abs(p1), std::abs(p2)));
}

//forward declaration of class
template<typename T>
class GeoMap;

//forward declaration of map arithmatic base function
template<typename T, typename G, typename Callable>
GeoMap<T> MapArithmatic(const GeoMap<T>&,const GeoMap<T>&,const Callable &F);
//forward declaration of map arithmatic base function
template<typename T, typename G, typename Callable>
GeoMap<T> MapRealArithmatic(const GeoMap<T>&,const G&,const Callable &F);

//forward declaration of map arithmatic base function
template<typename T, typename Callable>
void MapArithmaticInPlace(GeoMap<T>&,const GeoMap<T>&,const Callable &F);
//forward declaration of map arithmatic base function
template<typename T, typename Callable>
void MapRealArithmaticInPlace(GeoMap<T>&,const T&,const Callable &F);

template<typename T,  typename Callable>
GeoMap<T> CallMapSingleFunc(GeoMap<T> * m,const Callable &f);

typedef struct RasterBandStats
{
    double min = 0.0;
    double max = 0.0;
    double stdev = 0.0;
    double mean = 0.0;
    int band = 0;
    int n_mv = 0;
    int rows = 1;
    int cols = 1;
    double dx = 1.0;
    double dy = 1.0;
} RasterBandStats;

typedef struct GeoMapProps
{
    bool can_be_read = false;
    std::string file_path = "";
    int sizex = 0.0;
    int sizey = 0.0;
    int bands = 0;
    int band = 0;
    bool is_ldd = false;
    double cellsizex = 0.0;
    double cellsizey = 0.0;

    std::string projection;

    double uly = 0.0;
    double ulx = 0.0;

    bool equals(GeoMapProps p);

} GeoMapProps;


/*!
    @brief      GeoMap: a raster map, a grid of cells of type T with its place on the earth.
    @todo       The data member must be made private.

    A GeoMap holds the cell values, the georeference (origin, cell size, coordinate system) and the name of the map.
    GeoMapf (float) is the map type of the models, the tools and the scripts (Map in scripts); GeoMapd, GeoMapi, ...
    are defined at the end of this file. Reading and writing are in io/ (iogdal.h).
*/

template<typename T = float>
class GeoMap : public GeoObject, public Object
{

public:

std::string m_projection = "";


    //! The actual raster.
    MaskedRaster<T> data;

    std::string m_FileName =  "";
    bool m_IsLDD = false;
                   GeoMap               ()=default;
				   
                   GeoMap 			   (float * datain,
                                        int width, int height,
                                        float north, float west,
                                        float dx, float dy,
                                        std::string projection ="");
					
                   GeoMap               (MaskedRaster<float>&& data,
                                        bool is_ldd = false);
										
                   GeoMap               (MaskedRaster<float>&& data,
										std::string projection,
                                        std::string mapName,
                                        bool is_ldd = false);

                   GeoMap               (GeoMap<T> const& other)=default;

                   GeoMap               (GeoMap<T> && other)=default;

                   ~GeoMap              (){}//=default;

    inline GeoMap&  operator=           (GeoMap const& other)
    {
        //assignment operator,
        //what if this object is reference counted,
        //it should not copy the reference count as well
        data = other.data;
        m_IsLDD = other.m_IsLDD;
        m_FileName = other.m_FileName;
        //the coordinate system goes with the cells (a map of a script, Map m = LoadMap(...), kept none before)
        m_projection = other.m_projection;
        this->SetProjection(m_projection);
        m_BoundingBox = other.m_BoundingBox;
        return *this;
    }

    GeoMap&         operator=           (GeoMap&& other)=default;

    int            nrRows              () const;

    int            nrCols              () const;

    double         north               () const;
    double         west                () const;
    double         cellSize            () const;
    double         cellSizeX            () const;
    double         cellSizeY            () const;

    double CellSizeXApproximateMeters();
    double CellSizeYApproximateMeters();
    void           setnorth            (double);
    void           setwest             (double);
    void           setcellSizeX        (double);
    void           setcellSizeY        (double);

    T              val_min             ();
    T              val_max             ();

    T              DerX                (int r, int c);
    T              DerY                (int r, int c);
    void           setAllMV            ();
    void           setAllValue         (T value);

    void           MakeMap             (GeoMap *dup,
                                        REAL4 value);

    LSMVector2     GetPixelLngLat       (int r, int c);

    T              GetPixelCovered      (int r, int c, float cover = 0.0);
    T              Sample              (double x, double y) const;
    T              SampleLinear              (double x, double y) const;
    T              SampleLinearPS              (double x, double y) const;
    T              SampleCubic              (double x, double y);
    GeoMap*         GetCopy             () const;
    GeoMap*         GetCopy0             () const;
    std::shared_ptr<GeoMap>    GetCopySP1             () const;
    std::shared_ptr<GeoMap>    GetCopySP0             () const;
    std::shared_ptr<GeoMap>    GetCopySP             () const;
    std::shared_ptr<GeoMap>    GetCopySP             (double val) const;
    GeoMap*         GetCopy0Cascade             (int pixel_scale_mult) const;
    GeoMap*         GetCopy1             () const;
    GeoMap*         GetCopy1Masked             () const;
    GeoMap*         GetCopyMask          () const;

    bool                CheckIsEdgeOfMaskedDomain   (size_t r, size_t c);
    std::string         projectionstring                  ()                      const;
    void                setprojectionstring               (std::string proj);
    BoundingBox         GetExtent                   ();
    RasterBandStats     GetRasterBandStats          (bool stdev = false);

    //iterators and loops
public:

    inline virtual GeoProjection GetProjection() override
    {
        return GeoProjection::FromString(m_projection);
    }

    template<typename Callable>
    inline void ForEach(Callable &&f)
    {
        GeoMap<T> * map1=  this;
        #if(FF_OMP)
            #pragma omp parallel for collapse(2)
            for(int r = 0; r < map1->data.nr_rows();r++)
            {
                for(int c = 0; c < map1->data.nr_cols();c++)
                {
                    if(!pcr::isMV(map1->data[r][c]))
                    {
                        f(r,c);
                    }
                }
            }

        #else
            GetTPool().parallel_for(0,map1->data.nr_rows(),[&](int r)
            {
                for(int c = 0; c < map1->data.nr_cols();c++)
                {
                    if(!pcr::isMV(map1.data[r][c]))
                    {
                        f(r,c);
                    }
                }

            });

        #endif

    }
    //Operators for arithmatic
public:

    inline GeoMap<T> &Assign(const GeoMap &in)
    {
        *this= in;
        //a map of a script that is a file (a.tif = ...): saved now
        OnAssign();
        return *this;
    }

    //template<typename G>
    inline GeoMap<T> operator+(const GeoMap<T> & in) const
    {
        return MapArithmatic(*this,in,[](const T & l, const T & r){
            return (T)(l+r);
        });
    }
    inline GeoMap<T>* OpAdd(const GeoMap<T> * in) const
    {
        GeoMap<T> ret =MapArithmatic(*this,*in,[](const T & l, const T & r)->T{
            return (T)(l+r);
        });
        return new GeoMap<T>(std::move(ret));
    }

    inline GeoMap<T> operator-(const GeoMap<T> & in) const
    {
        return MapArithmatic(*this,in,[](const T & l, const T & r){
            return (T)(l-r);
        });
    }
    inline GeoMap<T>* OpSub(const GeoMap<T> * in) const
    {
        return new GeoMap<T>(std::move(MapArithmatic(*this,*in,[](const T & l, const T & r){
            return (T)(l-r);
        })));
    }

    inline GeoMap<T> operator*(const GeoMap<T> & in) const
    {
        return MapArithmatic(*this,in,[](const T & l, const T & r){
            return (T)(l*r);
        });
    }
    inline GeoMap<T>* OpMul(const GeoMap<T> * in) const
    {
        return new GeoMap<T>(std::move(MapArithmatic(*this,*in,[](const T & l, const T & r){
            return (T)(l*r);
        })));
    }
    inline GeoMap<T> operator/(const GeoMap<T> & in) const
    {
        return MapArithmatic(*this,in,[](const T & l, const T & r){
            return (T)(l/r);
        });
    }
    inline GeoMap<T>* OpDiv(const GeoMap<T> * in) const
    {
        return new GeoMap<T>(std::move(MapArithmatic(*this,*in,[](const T & l, const T & r){
            return (T)(l/r);
        })));
    }

    inline GeoMap<T> operator^(const GeoMap<T> & in) const
    {
        return MapArithmatic(*this,in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        });
    }
    inline GeoMap<T>* OpPow(const GeoMap<T> * in) const
    {
        return new GeoMap<T>(std::move(MapArithmatic(*this,*in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        })));
    }

    inline GeoMap<T> operator%(const GeoMap<T> & in) const
    {
        return MapArithmatic(*this,in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        });
    }
    inline GeoMap<T>* OpMod(const GeoMap<T> * in) const
    {
        return new GeoMap<T>(std::move(MapArithmatic(*this,*in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        })));
    }

    inline GeoMap<T> operator+(const T & in) const
    {
        return MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l+r);
        });
    }
    inline GeoMap<T>* OpAdd(const T & in) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l+r);
        })));
    }

    inline GeoMap<T> operator-(const T & in) const
    {
        return MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l-r);
        });
    }
    inline GeoMap<T>* OpSub(const T & in) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l-r);
        })));
    }

    inline GeoMap<T> operator*(const T & in) const
    {
        return MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l*r);
        });
    }
    inline GeoMap<T>* OpMul(const T & in) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l*r);
        })));
    }
    inline GeoMap<T> operator/(const T & in) const
    {
        return MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l/r);
        });
    }
    inline GeoMap<T>* OpDiv(const T & in) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(l/r);
        })));
    }
    inline GeoMap<T> operator^(const T & in) const
    {
        return MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        });
    }
    inline GeoMap<T>* OpPow(const T & in) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        })));
    }
    inline GeoMap<T> operator%(const T & in) const
    {
        return MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        });
    }
    inline GeoMap<T>* OpMod(const T & in) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic<T,T>(*this,in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        })));
    }


    //template<typename G>
    inline GeoMap<T> &operator+=(const GeoMap<T> & in)
    {
        MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l+r);
        });
        return this;
    }
    inline GeoMap<T>* OpAddAssign(const GeoMap<T> * in)
    {
        MapArithmaticInPlace(*this,*in,[](const T & l, const T & r){
            return (T)(l+r);
        });
        return this;
    }

    inline GeoMap<T> &operator-=(const GeoMap<T> & in)
    {
        return MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l-r);
        });
    }
    inline GeoMap<T>* OpSubAssign(const GeoMap<T> * in)
    {
        MapArithmaticInPlace(*this,*in,[](const T & l, const T & r){
            return (T)(l-r);
        });
        return this;
    }

    inline GeoMap<T> &operator*=(const GeoMap<T> & in)
    {
        MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l*r);
        });
        return this;
    }
    inline GeoMap<T>* OpMulAssign(const GeoMap<T> * in)
    {
        MapArithmaticInPlace(*this,*in,[](const T & l, const T & r){
            return (T)(l*r);
        });
        return this;
    }
    inline GeoMap<T> &operator/=(const GeoMap<T> & in)
    {
        MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l/r);
        });
        return this;
    }
    inline GeoMap<T>* OpDivAssign(const GeoMap<T> * in)
    {
        MapArithmaticInPlace(*this,*in,[](const T & l, const T & r){
            return (T)(l/r);
        });
        return this;
    }

    inline GeoMap<T> &operator^=(const GeoMap<T> & in)
    {
        MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        });
        return this;
    }
    inline GeoMap<T>* OpPowAssign(const GeoMap<T> * in)
    {
        MapArithmaticInPlace(*this,*in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        });
        return this;
    }

    inline GeoMap<T> &operator%=(const GeoMap<T> & in)
    {
        MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        });
        return this;
    }
    inline GeoMap<T>* OpModAssign(const GeoMap<T> * in)
    {
        MapArithmaticInPlace(*this,*in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        });
        return this;
    }

    inline GeoMap<T> &operator+=(const T & in)
    {
        MapArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l+r);
        });
        return this;
    }
    inline GeoMap<T>* OpAddAssign(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l+r);
        });
        return this;
    }

    inline GeoMap<T> &operator-=(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l-r);
        });
        return this;
    }
    inline GeoMap<T>* OpSubAssign(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l-r);
        });
        return this;
    }

    inline GeoMap<T> &operator*=(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l*r);
        });
        return this;
    }
    inline GeoMap<T>* OpMulAssign(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l*r);
        });
        return this;
    }
    inline GeoMap<T> &operator/=(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l/r);
        });
        return this;
    }
    inline GeoMap<T>* OpDivAssign(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(l/r);
        });
        return this;
    }
    inline GeoMap<T> &operator^=(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        });
        return this;
    }
    inline GeoMap<T>* OpPowAssign(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(std::pow(l,r));
        });
        return this;
    }
    inline GeoMap<T> &operator%=(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        });
        return this;
    }
    inline GeoMap<T>* OpModAssign(const T & in)
    {
        MapRealArithmaticInPlace(*this,in,[](const T & l, const T & r){
            return (T)(std::fmod(l,r));
        });
        return this;
    }

    inline GeoMap<T> * EqualTo(const GeoMap<T> *other) const
    {
        std::function<T(T,T)> eqfunc = [](T a, T b){return (FuzzyCompare(a,b)? 1.0f: 0.0f);};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,eqfunc)));
    }
    inline GeoMap<T> * LargerThen(const GeoMap<T> *other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a > b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,compfunc)));
    }
    inline GeoMap<T> * SmallerThen(const GeoMap<T> *other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a < b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,compfunc)));
    }
    inline GeoMap<T> * NotEqualTo(const GeoMap<T> *other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a != b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,compfunc)));
    }
    inline GeoMap<T> * LargerEqualThen(const GeoMap<T> *other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a >= b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,compfunc)));
    }
    inline GeoMap<T> * SmallerEqualThen(const GeoMap<T> *other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a <= b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,compfunc)));
    }
    inline GeoMap<T> * EqualTo(const T &other) const
    {

        std::function<T(T,T)> compfunc = [](T a, T b){return (FuzzyCompare(a,b)? 1.0f: 0.0f);};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * LargerThen(const T &other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a > b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));

    }
    inline GeoMap<T> * SmallerThen(const T &other) const
    {

        std::function<T(T,T)> compfunc = [](T a, T b){return (a < b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * NotEqualTo(const T &other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a != b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * LargerEqualThen(const T &other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a >= b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * SmallerEqualThen  (const T &other) const
    {
        std::function<T(T,T)> compfunc = [](T a, T b){return (a <= b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }

    inline GeoMap<T> * And               (const T &other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) && FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }
    inline GeoMap<T> * Or                (const T &other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) || FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }
    inline GeoMap<T> * Xor               (const T &other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) ^ FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }

    inline GeoMap<T> * And               (const GeoMap * other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) && FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,func)));
    }
    inline GeoMap<T> * Or                (const GeoMap * other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) || FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,func)));

    }
    inline GeoMap<T> * Xor               (const GeoMap * other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) ^ FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapArithmatic(*this,*other,func)));
    }
    inline GeoMap<T> * AndAssign              (const T &other)
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) && FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        MapRealArithmaticInPlace(*this,other,func);
        return this;
    }
    inline GeoMap<T> * OrAssign                (const T &other)
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) || FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        MapRealArithmaticInPlace(*this,other,func);
        return this;
    }
    inline GeoMap<T> * XorAssign               (const T &other)
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) ^ FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        MapRealArithmaticInPlace(*this,other,func);
        return this;
    }
    inline GeoMap<T> * AndAssign               (const GeoMap * other)
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) && FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        MapArithmaticInPlace(*this,*other,func);
        return this;
    }
    inline GeoMap<T> * OrAssign                (const GeoMap * other)
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) || FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        MapArithmaticInPlace(*this,*other,func);
        return this;

    }
    inline GeoMap<T> * XorAssign               (const GeoMap * other)
    {
        std::function<T(T,T)> func = [](T a, T b){return (FH_ASMAP_BOOLFROMFLOAT(a) ^ FH_ASMAP_BOOLFROMFLOAT(b))? 1.0f:0.0f;};
        MapArithmaticInPlace(*this,*other,func);
        return this;
    }
    inline GeoMap<T> * Negate () const
    {
        std::function<T(T,T)> func = [](T a, T b){return (!(FH_ASMAP_BOOLFROMFLOAT(a)) )? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,1,func)));
    }
    inline GeoMap<T> * OpMod_r(const T& other) const
    {
        std::function<T(T,T)> func = [](T a, T b){return std::fmod(b,a);};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }

    inline GeoMap<T> * OpAdd_r(const T& other) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,std::plus<T>())));
    }
    inline GeoMap<T> * OpMul_r(const T& other) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,std::multiplies<T>())));
    }
    inline GeoMap<T> * OpSub_r(const T& other) const
    {
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,[](T a, T b){return b-a;})));
    }
    inline GeoMap<T> * OpDiv_r(const T& other) const
    {
        std::function<T(T,T)> func = [](const T& a, const T& b){return b/a;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }
    inline GeoMap<T> * OpPow_r(const T& other) const
    {
        std::function<T(T,T)> func = [](const T& a, const T& b){return std::pow(b,a);};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }
    inline GeoMap<T> * LargerThen_r      (const T &other) const
    {
        std::function<T(T,T)> compfunc = [](const T& a, const T& b){return (b > a)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * SmallerThen_r     (const T &other) const
    {
        std::function<T(T,T)> compfunc = [](const T& a, const T& b){return (b < a)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * NotEqualTo_r      (const T& other) const
    {
        std::function<T(T,T)> compfunc = [](const T& a, const T& b){return (a != b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * LargerEqualThen_r (const T& other) const
    {
        std::function<T(T,T)> compfunc = [](const T& a, const T& b){return (a >= b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * SmallerEqualThen_r(const T& other) const
    {
        std::function<T(T,T)> compfunc = [](const T& a, const T& b){return (a <= b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * EqualTo_r         (const T& other) const
    {
        std::function<T(T,T)> compfunc = [](const T& a, const T& b){return (a == b)? 1.0f: 0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,compfunc)));
    }
    inline GeoMap<T> * And_r (const T& other) const
    {
        std::function<T(T,T)> func = [](const T& a, const T& b){return (FH_ASMAP_BOOLFROMFLOAT(b) && FH_ASMAP_BOOLFROMFLOAT(a))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }
    inline GeoMap<T> * Or_r  (const T& other) const
    {
        std::function<T(T,T)> func = [](const T& a, const T& b){return (FH_ASMAP_BOOLFROMFLOAT(b) || FH_ASMAP_BOOLFROMFLOAT(a))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }
    inline GeoMap<T> * Xor_r (const T& other) const
    {
        std::function<T(T,T)> func = [](const T& a, const T& b){return (FH_ASMAP_BOOLFROMFLOAT(b) ^ FH_ASMAP_BOOLFROMFLOAT(a))? 1.0f:0.0f;};
        return new GeoMap<T>(std::move(MapRealArithmatic(*this,other,func)));
    }

    inline virtual void OnAssign()
    {

    }
public:

    float&         Value (int r, int c);
    int            Rows              ();
    int            Cols              ();
    float          North             ();
    float          West              ();
    float          CellSize          ();
    GeoMapProps     GetRasterProps      ();



};

//typedefs for commonly used template types

typedef GeoMap<float> GeoMapf;
typedef GeoMap<double> GeoMapd;
typedef GeoMap<int> GeoMapi;
typedef GeoMap<long int> GeoMapl;
typedef GeoMap<unsigned long int> GeoMapul;
typedef GeoMap<unsigned int> GeoMapui;


//serialization

template<typename T>
std::string to_string(std::shared_ptr<GeoMap<T>> data, bool do_compress = true);
std::shared_ptr<GeoMapf> from_string(std::string x);

//some base global functions to deal with GeoMap manipulation, non-algebraic or algorithmic related
template<typename T>
static void DeNormalizeMapInPlace(GeoMap<T> *m, double min, double max);
template<typename T>
static void NormalizeMapInPlace(GeoMap<T> *m, double &min, double &max);

template<typename T>
static GeoMap<T> * NormalizeMap(GeoMap<T> *m, double &min, double &max);

template<typename T>
inline bool OUTORMV(GeoMap<T> * map, int r, int c);



//==========================================================
//                  Implementation details for
//                  templated map class
//==========================================================


#include "../util/base64.h"
#include "../external/gzip/decompress.hpp"
#include "../external/gzip/compress.hpp"
#include "../external/gzip/utils.hpp"
#include "../external/json/josn.h"


template<typename T>
inline std::string to_string(std::shared_ptr<GeoMap<T>> data, bool do_compress)
{
    if(!data)
    {
        return "NULL";
    }
    std::string encoded = base64_encode((BYTE*)(data->data[0]), sizeof(float) * data->data.nr_rows() * data->data.nr_cols());
    std::string compressed_data = encoded;
    if(do_compress)
    {
        compressed_data = gzip::compress(encoded.data(), encoded.size());

    }

    return std::string("{") +
           " data:"+compressed_data
          +" rows:"+ to_string(data->data.nr_rows())
          +" cols:"+ to_string(data->data.nr_cols())
          +" cellsizex:"+ to_string(data->cellSizeX())
          +" cellsizey:"+ to_string(data->cellSizeY())
          +" north:"+ to_string(data->north())
          +" west:"+ to_string(data->west())
          +" projection: " + data->projection()
          +" compress:"+ (do_compress? "true":"false") + "}";
}

inline std::shared_ptr<GeoMapf> from_string(std::string x)
{
    // Check if compressed. Can check both gzip and zlib.
    nlohmann::json obj = nlohmann::json::parse(x);
    std::vector<BYTE> bytes;

    if(obj.contains("data"))
    {
        std::string data = obj["data"].template get<std::string>();

        const char * compressed_pointer = data.data();

        bool c = gzip::is_compressed(compressed_pointer, data.size()); // false
        std::string decompressed_data = gzip::decompress(compressed_pointer, data.size());
        bytes = base64_decode(decompressed_data);
    }else
    {
        return nullptr;
    }

    //get number of rows and columns
    if(obj.contains("rows") && obj.contains("cols") && obj.contains("cellsizex")
             && obj.contains("cellsizey")
             && obj.contains("north")  && obj.contains("west")&& obj.contains("projection"))
    {

        size_t rows = obj["rows"].template get<size_t>();
        size_t cols = obj["cols"].template get<size_t>();
        double dx = obj["cellsizex"].template get<double>();
        double dy = obj["cellsizey"].template get<double>();
        double north = obj["north"].template get<double>();
        double west = obj["west"].template get<double>();
        std::string projection = obj["projection"].template get<std::string>();

        GeoMapf * map = new GeoMapf((float*)(bytes.data()),cols,rows,north,west,dx,dy,projection);

        return std::shared_ptr<GeoMapf>(map);

    }

    return nullptr;
}




inline bool GeoMapProps::equals(GeoMapProps p)
{
    if(p.can_be_read != can_be_read)
    {
        return false;
    }
    if(sizex != p.sizex)
    {
        return false;
    }
    if(sizey != p.sizey)
    {
        return false;
    }
    if(bands != p.bands)
    {
        return false;
    }
    if(is_ldd != p.is_ldd)
    {
        return false;
    }
    if(cellsizex != p.cellsizex)
    {
        return false;
    }
    if(cellsizey != p.cellsizey)
    {
        return false;
    }
    if(projection != p.projection)
    {
        return false;
    }
    if(ulx != p.ulx)
    {
        return false;
    }
    if(uly != p.uly)
    {
        return false;
    }
    return true;
}


template<typename T>
inline GeoMapProps     GeoMap<T>::GetRasterProps      ()
{
    GeoMapProps p;

    p.ulx = west();
    p.uly = north();
    p.band = 0;
    p.bands = 1;
    p.sizex = nrCols();
    p.sizey = nrRows();
    p.is_ldd = m_IsLDD;
    p.projection = projectionstring();
    p.cellsizex = cellSizeX();
    p.cellsizey = cellSizeY();
    p.can_be_read = m_FileName.size() == 0?false:true;
    p.file_path = m_FileName;

    return p;
}

template<typename T>
inline RasterBandStats GeoMap<T>::GetRasterBandStats(bool do_stdev)
{
    RasterBandStats r;

    float hmax = -1e31f;
    float hmin = 1e31f;
    float havg = 0.0f;
    float n = 0.0;
    float stdev = 0.0;

    int n_mv = 0;
    for(int r = 0; r < this->nrRows(); r++)
    {
        for (int c = 0; c < this->nrCols(); c++)
        {


        if(!pcr::isMV(this->data[r][c]))
        {
            if(std::isfinite(this->data[r][c]) && !std::isnan((this->data[r][c])))
            {
                n++;
                havg += (this->data[r][c]);
                hmax = std::max(hmax,this->data[r][c]);
                hmin = std::min(hmin,this->data[r][c]);
            }else {
                n_mv ++;
            }
        }else {
            n_mv++;
        }
        }
    }

    n = std::max(1.0f,n);

    if(do_stdev)
    {
        FOR_ROW_COL_MV(this)
        {
            if(std::isfinite(this->data[r][c]) && !std::isnan((this->data[r][c])))
            {
                stdev += (this->data[r][c] -havg)*(this->data[r][c] -havg);
            }
        }
        stdev = stdev/n;
    }else {
        stdev = 0.35 * (hmax-hmin);
    }

    r.mean = havg/n;
    r.min = hmin;
    r.max = hmax;
    r.stdev = std::sqrt(stdev);
    r.n_mv = n_mv;

    return r;

}
template<typename T>
inline GeoMap<T>::GeoMap(float * datain, int width, int height, float innorth, float inwest, float dx,float dy, std::string projection)
{
    data = MaskedRaster<float>(height,width, innorth,inwest,dx,dy);
    if(datain != nullptr)
    {

        for(int r = 0; r < height; r++)
        {
            for(int c = 0; c < width; c++)
            {
                int index = r * width + c;
                if(datain[index] < -1e30)
                {
                    pcr::setMV(data[r][c]);
                }else{

                data[r][c] = datain[index];
                }
            }
        }
    }else{
        for(int r = 0; r < height; r++)
        {
            for(int c = 0; c < width; c++)
            {

                data[r][c] = 0.0;

            }
        }

    }

    this->m_projection = projection;
    this->SetProjection(m_projection);
    m_BoundingBox = BoundingBox(west(),west() + cellSizeX()*((double)(nrCols())),north(),north() + cellSizeY()*((double)(nrRows())));
}

template<typename T>
inline GeoMap<T>::GeoMap(
    MaskedRaster<float>&& data,
        bool is_ldd)

    : data(std::forward<MaskedRaster<float>>(data))

{

    m_BoundingBox = BoundingBox(west(),west() + cellSizeX()*((double)(nrCols())),north(),north() + cellSizeY()*((double)(nrRows())));
}
template<typename T>
inline GeoMap<T>::GeoMap(
    MaskedRaster<float>&& data,
    std::string project,
    std::string name,
        bool is_ldd)

    : data(std::forward<MaskedRaster<float>>(data))

{

    m_projection = project;
    SetProjection(m_Projection);
    m_BoundingBox = BoundingBox(west(),west() + cellSizeX()*((double)(nrCols())),north(),north() + cellSizeY()*((double)(nrRows())));

}
template<typename T>
inline int GeoMap<T>::nrRows() const
{
    return static_cast<int>(data.nr_rows());
}

template<typename T>
inline int GeoMap<T>::nrCols() const
{
    return static_cast<int>(data.nr_cols());
}
template<typename T>
inline double GeoMap<T>::north() const
{
    return data.north();
}
template<typename T>
inline double GeoMap<T>::west() const
{
    return data.west();
}

template<typename T>
inline double GeoMap<T>::cellSize() const
{
    return data.cell_size();
}
template<typename T>
inline double GeoMap<T>::cellSizeX() const
{
    return data.cell_sizeX();
}

template<typename T>
inline double GeoMap<T>::CellSizeXApproximateMeters()
{
    double dx = std::fabs(data.cell_sizeX());
    GeoProjection p = GeoProjection::GetFromWKT(projectionstring());

    bool is_geographic = false;
    if(p.IsValid() && !p.IsProjected())
    {
        is_geographic = true;
    } else if(dx < 0.5 && std::fabs(North()) <= 90.0 && std::fabs(North() + (((float)Rows()) * cellSizeY())) <= 90.0)
    {
        is_geographic = true;
    }

    if(is_geographic)
    {
        float ymin = North();
        float ymax = North() + (((float)Rows()) * cellSizeY());
        dx = dx * 111321.0 * std::cos(0.5* (ymin + ymax) * 3.14159/180.0);
    }

    /*if(p.IsValid() && p.GetEPSG() == 3857)
    {
        GeoCoordTransformer *tr = nullptr;
        //conver to local coordinates and then pixel row/col
        tr = GeoCoordTransformer::GetCoordTransformer(p,GeoProjection::GetFromEPSG(4326));
        float ymin = g_input.ff_ret_WH->North();
        float ymax = g_input.ff_ret_WH->North() + (((float)g_input.ff_ret_WH->Rows()) * g_input.ff_ret_WH->cellSizeY());
        LSMVector2 ul = tr->Transform(LSMVector2(0, ymin ));
        LSMVector2 br = tr->Transform(LSMVector2(0, ymax ));
        double lat  = 0.5*(ul.y +br.y);
        double corr = 1.0/std::max(0.00001,std::cos(3.14159 * lat/180.0));
        delete tr;
        dx = dx*corr;
    }*/

    return dx;
}

template<typename T>
inline double GeoMap<T>::CellSizeYApproximateMeters()
{
    double dy = std::fabs(data.cell_sizeY());
    GeoProjection p = GeoProjection::GetFromWKT(projectionstring());

    bool is_geographic = false;
    if(p.IsValid() && !p.IsProjected())
    {
        is_geographic = true;
    } else if(dy < 0.5 && std::fabs(North()) <= 90.0 && std::fabs(North() + (((float)Rows()) * cellSizeY())) <= 90.0)
    {
        is_geographic = true;
    }

    if(is_geographic)
    {
        dy = dy * 111321.0;
    }

    return dy;
}

template<typename T>
inline double GeoMap<T>::cellSizeY() const
{
    return data.cell_sizeY();
}
template<typename T>
inline void GeoMap<T>::setnorth(double x)
{
    data._north = x;

}
template<typename T>
inline void GeoMap<T>::setwest(double x)
{

    data._west = x;
}
template<typename T>
inline void GeoMap<T>::setcellSizeX(double x)
{

    data._cell_size= x;
    data._cell_sizeX= x;
    m_BoundingBox = BoundingBox(west(),west() + cellSizeX()*((double)(nrCols())),north(),north() + cellSizeY()*((double)(nrRows())));
}
template<typename T>
inline void GeoMap<T>::setcellSizeY(double x)
{
    data._cell_sizeY= x;
    m_BoundingBox = BoundingBox(west(),west() + cellSizeX()*((double)(nrCols())),north(),north() + cellSizeY()*((double)(nrRows())));
}
template<typename T>
inline void GeoMap<T>::setAllMV()
{
    data.set_all_mv();
}
template<typename T>
inline void GeoMap<T>::setAllValue(T val)
{
    this->ForEach([this,val](size_t r, size_t c)
    {
        this->data[r][c] = val;
    });
}

// make a new map according to dup as a mask and filled with value
template<typename T>
inline void GeoMap<T>::MakeMap(
    GeoMap *dup,
    REAL4 value)
{
  if (dup == nullptr)
    return;

  data = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
      dup->west(), dup->cellSizeX(),dup->cellSizeY());

  data.set_all_mv();

  for(int r=0; r < nrRows(); r++)
    for(int c=0; c < nrCols(); c++)
      if (!pcr::isMV(dup->data[r][c]))
        {
          data[r][c] = value;
        }
  m_BoundingBox = BoundingBox(west(),west() + cellSizeX()*((double)(nrCols())),north(),north() + cellSizeY()*((double)(nrRows())));

}
template<typename T>
inline GeoMap<T> * GeoMap<T>::GetCopy() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //   dup->west(), dup->cellSizeX(),dup->cellSizeY());

    GeoMap<T> * m = new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),this->projectionstring());

    m->setAllMV();

    for(int r=0; r < m->nrRows(); r++)
    {
      for(int c=0; c < m->nrCols(); c++)
      {
        if (!pcr::isMV(data[r][c]))
          {
            m->data[r][c] = data[r][c];
          }
      }
    }

    return m;
}
template<typename T>
inline GeoMap<T> * GeoMap<T>::GetCopyMask() const
{
    const GeoMap<T> * dup = this;
    MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY());

    GeoMap<T> * m = new GeoMap<T>(std::move(datac),false);
    m->setAllMV();

    for(int r=0; r < m->nrRows(); r++)
    {
      for(int c=0; c < m->nrCols(); c++)
      {
        if (!pcr::isMV(data[r][c]))
          {
            m->data[r][c] = 1.0;
          }else {
            m->data[r][c] = 0.0;
        }
      }
    }

    return m;
}

template<typename T>
inline std::shared_ptr<GeoMap<T>> GeoMap<T>::GetCopySP(double val) const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    std::shared_ptr<GeoMap<T>> sp = std::shared_ptr<GeoMap<T>>(new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),dup->projectionstring()));
    for(int r=0; r < sp->nrRows(); r++)
    {
        for(int c=0; c < sp->nrCols(); c++)
        {
            if (!pcr::isMV(data[r][c]))
            {
                sp->data[r][c] = val;
            }
        }
    }
    return sp;
}


template<typename T>
inline std::shared_ptr<GeoMap<T>> GeoMap<T>::GetCopySP() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    std::shared_ptr<GeoMap<T>> sp = std::shared_ptr<GeoMap<T>>(new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),dup->projectionstring()));
    for(int r=0; r < sp->nrRows(); r++)
        {
          for(int c=0; c < sp->nrCols(); c++)
          {
            if (!pcr::isMV(data[r][c]))
              {
                sp->data[r][c] = data[r][c];
              }
          }
        }
    return sp;
}
template<typename T>
inline std::shared_ptr<GeoMap<T>> GeoMap<T>::GetCopySP1() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    std::shared_ptr<GeoMap<T>> sp = std::shared_ptr<GeoMap<T>>(new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),dup->projectionstring()));

    for(int r=0; r < sp->nrRows(); r++)
    {
      for(int c=0; c < sp->nrCols(); c++)
      {
        if (!pcr::isMV(data[r][c]))
          {
            sp->data[r][c] = 1.0;//data[r][c];
          }
      }
    }
    return sp;
}
template<typename T>
inline std::shared_ptr<GeoMap<T>> GeoMap<T>::GetCopySP0() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    std::shared_ptr<GeoMap<T>> sp = std::shared_ptr<GeoMap<T>>(new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),dup->projectionstring()));

    /*for(int r=0; r < sp->nrRows(); r++)
    {
      for(int c=0; c < sp->nrCols(); c++)
      {
        if (!pcr::isMV(data[r][c]))
          {
            sp->data[r][c] = 0.0;//data[r][c];
          }
      }
    }*/
    return sp;
}
template<typename T>
inline GeoMap<T> * GeoMap<T>::GetCopy0() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    GeoMap<T> * m = new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),dup->projectionstring());

    return m;
}
template<typename T>
inline GeoMap<T> * GeoMap<T>::GetCopy0Cascade(int pixel_scale_mult) const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());
    int n_cols = dup->nrCols()/pixel_scale_mult;
    int n_rows = dup->nrRows()/pixel_scale_mult;
    if(n_cols * pixel_scale_mult < dup->nrCols())
    {
        n_cols +=1;
    }
    if(n_rows * pixel_scale_mult < dup->nrRows())
    {
        n_rows +=1;
    }
    GeoMap<T> * m = new GeoMap<T>(nullptr, n_cols,n_rows, dup->north(),
        dup->west(), dup->cellSizeX()*((float)pixel_scale_mult),dup->cellSizeY()*((float)pixel_scale_mult),this->projectionstring());

    return m;
}
template<typename T>
inline GeoMap<T> * GeoMap<T>::GetCopy1Masked() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    GeoMap<T> * m = new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),this->projectionstring());


    for(int r=0; r < m->nrRows(); r++)
    {
      for(int c=0; c < m->nrCols(); c++)
      {
        if (!pcr::isMV(data[r][c]))
          {
            m->data[r][c] = 1.0;
          }else {
            pcr::setMV(m->data[r][c]);
        }
      }
    }

    return m;
}

template<typename T>
inline GeoMap<T> * GeoMap<T>::GetCopy1() const
{
    const GeoMap<T> * dup = this;
    //MaskedRaster<REAL4> datac = MaskedRaster<REAL4>(dup->nrRows(), dup->nrCols(), dup->north(),
    //    dup->west(), dup->cellSizeX(),dup->cellSizeY());

    GeoMap<T> * m = new GeoMap<T>(nullptr, dup->nrCols(),dup->nrRows(), dup->north(),
        dup->west(), dup->cellSizeX(),dup->cellSizeY(),this->projectionstring());


    for(int r=0; r < m->nrRows(); r++)
    {
      for(int c=0; c < m->nrCols(); c++)
      {
        if (!pcr::isMV(data[r][c]))
          {
            m->data[r][c] = 1.0;
          }else {
            m->data[r][c] = 0.0;
        }
      }
    }

    return m;
}

template<typename T>
inline float& GeoMap<T>::Value(int r, int c)
{
    return this->data[r][c];
}

template<typename T>
inline int GeoMap<T>::Rows()
{
    return this->nrRows();
}
template<typename T>
inline int GeoMap<T>::Cols()
{
    return this->nrCols();
}
template<typename T>
inline float GeoMap<T>::North()
{
    return this->north();

}
template<typename T>
inline float GeoMap<T>::West()
{
    return this->west();

}
template<typename T>
inline float GeoMap<T>::CellSize()
{
    return this->cellSize();

}

template<typename T>
inline T GeoMap<T>::SampleLinearPS(double x, double y) const
{
    float ans = 0.0;

    float x_pix = x;
    float y_pix = y;

    //get closest pixel


    int xpix = x_pix;
    int ypix = y_pix;

    float x_frac = 1.0-(x_pix - (double)(xpix));
    float y_frac =  (cellSizeY() < 0)? 1.0-(y_pix - (double)(ypix)) : (y_pix - (double)(ypix));

    ypix = (cellSizeY() < 0? ypix + 1 : ypix);

    int xpix_x = xpix+(cellSizeX() > 0?1:-1);
    int ypix_y = ypix+(cellSizeY() > 0?1:-1);

    T val_x1y1,val_x1y2,val_x2y1,val_x2y2;

    int tmv =0;
    T tvaltemp = 0.0;
    int bmv =0;
    T bvaltemp = 0.0;

    if(!((xpix < 0)|| (xpix > (nrCols() - 1)) || (ypix < 0)|| (ypix > (nrRows() - 1))))
    {
       val_x1y1 = data[ypix][xpix];
       if(pcr::isMV(val_x1y1))
       {
           tmv ++;
       }else {
           tvaltemp = val_x1y1;
        }
    }else {
       pcr::setMV(val_x1y1);
       tmv ++;
    }

    if(!((xpix_x < 0)|| (xpix_x > (nrCols() - 1)) || (ypix < 0)|| (ypix > (nrRows() - 1))))
    {
       val_x2y1 = data[ypix][xpix_x];
       if(pcr::isMV(val_x2y1))
       {
           tmv ++;
       }else {
           tvaltemp = val_x2y1;
        }
    }else {
       pcr::setMV(val_x2y1);
       tmv ++;
    }

    if(!((xpix < 0)|| (xpix > (nrCols() - 1)) || (ypix_y < 0)|| (ypix_y > (nrRows() - 1))))
    {
       val_x1y2 = data[ypix_y][xpix];
       if(pcr::isMV(val_x1y2))
       {
           bmv ++;
       }else {
           bvaltemp = val_x1y2;
        }
    }else {
       pcr::setMV(val_x1y2);
       bmv ++;
    }

    if(!((xpix_x < 0)|| (xpix_x > (nrCols() - 1)) || (ypix_y < 0)|| (ypix_y > (nrRows() - 1))))
    {
       val_x2y2 = data[ypix_y][xpix_x];
       if(pcr::isMV(val_x2y2))
       {
           bmv ++;
       }else {
           bvaltemp = val_x2y2;
        }
    }else {
       pcr::setMV(val_x2y2);
       bmv++;
    }

    if((tmv == 2) && (bmv == 2))
    {
        float val;
        pcr::setMV(val);
        return val;

    }else if((tmv == 1) && (bmv == 2))
    {
        return tvaltemp;
    }else if((tmv == 2) && (bmv == 1))
    {
        return bvaltemp;
    }else if((tmv == 0) && (bmv == 2))
    {
        return x_frac * val_x2y1 + (1.0-x_frac)* val_x1y1;
    }else if((tmv == 2) && (bmv == 0))
    {
        return x_frac * val_x1y2 + (1.0-x_frac)* val_x2y2;
    }else if((tmv == 1) && (bmv == 0))
    {
        return y_frac * ( x_frac * val_x1y2 + (1.0-x_frac)* val_x2y2) + (1.0-y_frac)* tvaltemp;
    }else if((tmv == 1) && (bmv == 1))
    {
        return y_frac * bvaltemp + (1.0-y_frac)* tvaltemp;
    }else if((tmv == 0) && (bmv == 1))
    {
        return y_frac * bvaltemp + (1.0-y_frac)* ( x_frac * val_x1y1 + (1.0-x_frac)* val_x2y1) ;
    }else if((tmv == 0) && (bmv == 0))
    {
        return y_frac * ( x_frac * val_x1y2 + (1.0-x_frac)* val_x2y2) + (1.0-y_frac)* ( x_frac * val_x1y1 + (1.0-x_frac)* val_x2y1) ;
    }

    return data[ypix][xpix];
}
template<typename T>
inline T GeoMap<T>::SampleLinear(double x, double y) const
{
    float ans = 0.0;

    float x_pix = (x - west())/cellSizeX();
    float y_pix = (y - north())/cellSizeY();

    //get closest pixel


    int xpix = x_pix;
    int ypix = y_pix;

    float x_frac = 1.0-(x_pix - (double)(xpix));
    float y_frac =  (cellSizeY() < 0)? 1.0-(y_pix - (double)(ypix)) : (y_pix - (double)(ypix));

    ypix = (cellSizeY() < 0? ypix + 1 : ypix);

    int xpix_x = xpix+(cellSizeX() > 0?1:-1);
    int ypix_y = ypix+(cellSizeY() > 0?1:-1);

    T val_x1y1,val_x1y2,val_x2y1,val_x2y2;

    int tmv =0;
    T tvaltemp = 0.0;
    int bmv =0;
    T bvaltemp = 0.0;

    if(!((xpix < 0)|| (xpix > (nrCols() - 1)) || (ypix < 0)|| (ypix > (nrRows() - 1))))
    {
       val_x1y1 = data[ypix][xpix];
       if(pcr::isMV(val_x1y1))
       {
           tmv ++;
       }else {
           tvaltemp = val_x1y1;
        }
    }else {
       pcr::setMV(val_x1y1);
       tmv ++;
    }

    if(!((xpix_x < 0)|| (xpix_x > (nrCols() - 1)) || (ypix < 0)|| (ypix > (nrRows() - 1))))
    {
       val_x2y1 = data[ypix][xpix_x];
       if(pcr::isMV(val_x2y1))
       {
           tmv ++;
       }else {
           tvaltemp = val_x2y1;
        }
    }else {
       pcr::setMV(val_x2y1);
       tmv ++;
    }

    if(!((xpix < 0)|| (xpix > (nrCols() - 1)) || (ypix_y < 0)|| (ypix_y > (nrRows() - 1))))
    {
       val_x1y2 = data[ypix_y][xpix];
       if(pcr::isMV(val_x1y2))
       {
           bmv ++;
       }else {
           bvaltemp = val_x1y2;
        }
    }else {
       pcr::setMV(val_x1y2);
       bmv ++;
    }

    if(!((xpix_x < 0)|| (xpix_x > (nrCols() - 1)) || (ypix_y < 0)|| (ypix_y > (nrRows() - 1))))
    {
       val_x2y2 = data[ypix_y][xpix_x];
       if(pcr::isMV(val_x2y2))
       {
           bmv ++;
       }else {
           bvaltemp = val_x2y2;
        }
    }else {
       pcr::setMV(val_x2y2);
       bmv++;
    }

    if((tmv == 2) && (bmv == 2))
    {
        float val;
        pcr::setMV(val);
        return val;

    }else if((tmv == 1) && (bmv == 2))
    {
        return tvaltemp;
    }else if((tmv == 2) && (bmv == 1))
    {
        return bvaltemp;
    }else if((tmv == 0) && (bmv == 2))
    {
        return x_frac * val_x2y1 + (1.0-x_frac)* val_x1y1;
    }else if((tmv == 2) && (bmv == 0))
    {
        return x_frac * val_x1y2 + (1.0-x_frac)* val_x2y2;
    }else if((tmv == 1) && (bmv == 0))
    {
        return y_frac * ( x_frac * val_x1y2 + (1.0-x_frac)* val_x2y2) + (1.0-y_frac)* tvaltemp;
    }else if((tmv == 1) && (bmv == 1))
    {
        return y_frac * bvaltemp + (1.0-y_frac)* tvaltemp;
    }else if((tmv == 0) && (bmv == 1))
    {
        return y_frac * bvaltemp + (1.0-y_frac)* ( x_frac * val_x1y1 + (1.0-x_frac)* val_x2y1) ;
    }else if((tmv == 0) && (bmv == 0))
    {
        return y_frac * ( x_frac * val_x1y2 + (1.0-x_frac)* val_x2y2) + (1.0-y_frac)* ( x_frac * val_x1y1 + (1.0-x_frac)* val_x2y1) ;
    }

    return data[ypix][xpix];
}
template<typename T>
inline T GeoMap<T>::GetPixelCovered(int r, int c, float cover)
{
    T ret = cover;

    if(r > -1 && r< nrRows() && c > -1 && c < nrCols())
    {
        T val = data[r][c];
        if(!pcr::isMV(val))
        {
            ret = val;
        }
    }
    return ret;
}
template<typename T>
inline T GeoMap<T>::SampleCubic(double x, double y)
{
    // calculate coordinates -> also need to offset by half a pixel to keep image from shifting down and left half a pixel

    x = (x - 0.5 * cellSizeX() - west())/cellSizeX();
    y = (y - 0.5 * cellSizeY() - north())/cellSizeY();

    int xint = int(x);
    T xfract = std::fabs((x - floor(x)));//(cellSizeY() > 0?  std::fabs((x - floor(x))) : 1.0 - std::fabs((x - floor(x))));

    int yint = int(y);
    T yfract = std::fabs((y - floor(y)));// (cellSizeY() > 0? std::fabs( (y - floor(y))) : 1.0 - std::fabs( (y - floor(y))));
    T value;

    if(!((xint < 0)|| (xint > (nrCols() - 1)) || (yint < 0)|| (yint> (nrRows() - 1))))
    {

        value = data[yint][xint];

    }else {
        T x;
        pcr::setMV(x);
        return x;
    }

    int signx = 1.0;//(cellSizeX() > 0? 1:-1);
    int signy = 1.0;//(cellSizeY() > 0? 1:-1);

    // 1st row
    float p00 = GetPixelCovered(yint-signy*1,xint-signx*1,value);
    float p10 = GetPixelCovered(yint-signy*1,xint+signx*0,value);//GetPixelClamped(image, xint + 0, yint - 1);
    float p20 = GetPixelCovered(yint-signy*1,xint+signx*1,value);//GetPixelClamped(image, xint + 1, yint - 1);
    float p30 = GetPixelCovered(yint-signy*1,xint+signx*2,value);//GetPixelClamped(image, xint + 2, yint - 1);

    // 2nd row
    float p01 = GetPixelCovered(yint+signy*0,xint-signx*1,value);//GetPixelClamped(image, xint - 1, yint + 0);
    float p11 = GetPixelCovered(yint+signy*0,xint+signx*0,value);//GetPixelClamped(image, xint + 0, yint + 0);
    float p21 = GetPixelCovered(yint+signy*0,xint+signx*1,value);//GetPixelClamped(image, xint + 1, yint + 0);
    float p31 = GetPixelCovered(yint+signy*0,xint+signx*2,value);//GetPixelClamped(image, xint + 2, yint + 0);

    // 3rd row
    auto p02 = GetPixelCovered(yint+signy*1,xint-signx*1,value);//GetPixelClamped(image, xint - 1, yint + 1);
    auto p12 = GetPixelCovered(yint+signy*1,xint+signx*0,value);//GetPixelClamped(image, xint + 0, yint + 1);
    auto p22 = GetPixelCovered(yint+signy*1,xint+signx*1,value);//GetPixelClamped(image, xint + 1, yint + 1);
    auto p32 = GetPixelCovered(yint+signy*1,xint+signx*2,value);//GetPixelClamped(image, xint + 2, yint + 1);

    // 4th row
    float p03 = GetPixelCovered(yint+signy*2,xint-signx*1,value);//GetPixelClamped(image, xint - 1, yint + 2);
    float p13 = GetPixelCovered(yint+signy*2,xint+signx*0,value);//GetPixelClamped(image, xint + 0, yint + 2);
    float p23 = GetPixelCovered(yint+signy*2,xint+signx*1,value);//GetPixelClamped(image, xint + 1, yint + 2);
    float p33 = GetPixelCovered(yint+signy*2,xint+signx*2,value);//GetPixelClamped(image, xint + 2, yint + 2);

    // interpolate bi-cubically!

    float col0 = FHMath::CubicHermite(p00, p10, p20, p30, xfract);
    float col1 = FHMath::CubicHermite(p01, p11, p21, p31, xfract);
    float col2 = FHMath::CubicHermite(p02, p12, p22, p32, xfract);
    float col3 = FHMath::CubicHermite(p03, p13, p23, p33, xfract);
    float valuen = FHMath::CubicHermite(col0, col1, col2, col3, yfract);

    return valuen;

}


template<typename T>
inline T GeoMap<T>::Sample(double x, double y) const
{
    float ans = 0.0;

    float x_pix = (x - west())/cellSizeX();
    float y_pix = (y - north())/cellSizeY();

    //get closest pixel

    int xpix = x_pix;
    int ypix = y_pix;

    if((xpix < 0)|| (xpix > (nrCols() - 1)))
    {
        pcr::setMV(ans);
        return ans;
    }
    if((ypix < 0)|| (ypix > (nrRows() - 1)))
    {
        pcr::setMV(ans);
        return ans;
    }

    return data[ypix][xpix];
}


template<typename T>
inline T GeoMap<T>::DerX( int r, int c)
{
    GeoMap<T> *m =this;
    if(m != nullptr)
    {

        float val = 0.0;
        float val1 = 0.0;
        float val2 = 0.0;
        if(r > 0 && c > 0 && r < m->nrRows() && c < m->nrCols())
        {
            val = m->data[r][c];
            if(pcr::isMV(val))
            {
                val = 0.0;
            }
        }
        if(r > 0 && c-1 > 0 && r < m->nrRows() && c-1 < m->nrCols())
        {
            val1 = m->data[r][c-1];
            if(pcr::isMV(val1))
            {
                val1 = val;
            }
        }
        if(r > 0 && c+1 > 0 && r < m->nrRows() && c+1 < m->nrCols())
        {
            val2 = m->data[r][c+1];
            if(pcr::isMV(val2))
            {
                val2 = val;
            }
        }
        return 0.5 * ((val2 - val) + (val - val1));
    }
    return 0.0;
}
template<typename T>
inline T GeoMap<T>::DerY( int r, int c)
{
    GeoMap<T> *m =this;
    if(m != nullptr)
    {

        float val = 0.0;
        float val1 = 0.0;
        float val2 = 0.0;
        if(r > 0 && c > 0 && r < m->nrRows() && c < m->nrCols())
        {
            val = m->data[r][c];
            if(pcr::isMV(val))
            {
                val = 0.0;
            }
        }
        if(r-1 > 0 && c > 0 && r-1 < m->nrRows() && c < m->nrCols())
        {
            val1 = m->data[r-1][c];
            if(pcr::isMV(val1))
            {
                val1 = val;
            }
        }
        if(r+1 > 0 && c > 0 && r+1 < m->nrRows() && c < m->nrCols())
        {
            val2 = m->data[r+1][c];
            if(pcr::isMV(val2))
            {
                val2 = val;
            }
        }
        return 0.5 * ((val2 - val) + (val - val1));
    }
    return 0.0;
}

template<typename T>
inline bool GeoMap<T>::CheckIsEdgeOfMaskedDomain(size_t r, size_t c){
    if(r == 0 || c == 0 || r  == nrRows()- 1 || c == nrCols() -1)
    {
        if(!pcr::isMV(data[r][c]))
        {
            return true;
        }else
        {
            return false;
        }
    }
    if(pcr::isMV(data[r][c]))
    {
        return false;
    }

    if(pcr::isMV(data[std::max((size_t)0,std::min((size_t)nrRows(),r))][std::max((size_t)0,std::min((size_t)nrCols(),c+1))]))
    {
        return true;
    }
    if(pcr::isMV(data[std::max((size_t)0,std::min((size_t)nrRows(),r))][std::max((size_t)0,std::min((size_t)nrCols(),c-1))]))
    {
        return true;
    }
    if(pcr::isMV(data[std::max((size_t)0,std::min((size_t)nrRows(),r+1))][std::max((size_t)0,std::min((size_t)nrCols(),c))]))
    {
        return true;
    }
    if(pcr::isMV(data[std::max((size_t)0,std::min((size_t)nrRows(),r-1))][std::max((size_t)0,std::min((size_t)nrCols(),c))]))
    {
        return true;
    }
    return false;
}
template<typename T>
inline std::string GeoMap<T>::projectionstring() const
{
    return m_projection;
}
template<typename T>
inline void GeoMap<T>::setprojectionstring(std::string proj)
{
    m_projection = proj;
}
template<typename T>
inline BoundingBox GeoMap<T>::GetExtent()
{
    return BoundingBox(west(),west() +cellSizeX()*((double)(nrCols())),north(), north() +cellSizeY()*((double)(nrRows())));
}




template<typename T>
inline void DeNormalizeMapInPlace(GeoMap<T> *m, double min, double max)
{

    bool found = false;
    //get minimum and maximum
    for(int r = 0; r < m->data.nr_rows();r++)
    {
        for(int c = 0; c < m->data.nr_cols();c++)
        {
            if(!pcr::isMV(m->data[r][c]))
            {
                m->data[r][c] = min + (max-min) * m->data[r][c];
            }
        }
    }
}
template<typename T>
inline void NormalizeMapInPlace(GeoMap<T> *m, double &min, double &max)
{

    bool found = false;
    //get minimum and maximum
    for(int r = 0; r < m->data.nr_rows();r++)
    {
        for(int c = 0; c < m->data.nr_cols();c++)
        {
            if(!pcr::isMV(m->data[r][c]))
            {
                if(!found)
                {
                    min = m->data[r][c];
                    max = m->data[r][c];
                    found = true;
                }else {

                    min = std::min(min,(double)m->data[r][c]);
                    max = std::max(max,(double)m->data[r][c]);
                }
            }
        }
    }
    //normalize values between zero and 1
    if(max > min)
    {
        for(int r = 0; r < m->data.nr_rows();r++)
        {
            for(int c = 0; c < m->data.nr_cols();c++)
            {
                if(!pcr::isMV(m->data[r][c]))
                {
                    m->data[r][c] = std::min(1.0,std::max(0.0,(m->data[r][c] - min)/(max-min)));
                }else {
                    pcr::setMV(m->data[r][c]);
                }
            }
        }
    }
}

template<typename T>
inline GeoMap<T> * NormalizeMap(GeoMap<T> *m, double &min, double &max)
{
    GeoMap<T> * res = m->GetCopy();

    bool found = false;
    //get minimum and maximum
    for(int r = 0; r < m->data.nr_rows();r++)
    {
        for(int c = 0; c < m->data.nr_cols();c++)
        {
            if(!pcr::isMV(m->data[r][c]))
            {
                if(!found)
                {
                    min = m->data[r][c];
                    max = m->data[r][c];
                    found = true;
                }else {

                    min = std::min(min,(double)m->data[r][c]);
                    max = std::max(max,(double)m->data[r][c]);
                }
            }
        }
    }
    //normalize values between zero and 1
    if(max > min)
    {
        for(int r = 0; r < m->data.nr_rows();r++)
        {
            for(int c = 0; c < m->data.nr_cols();c++)
            {
                if(!pcr::isMV(m->data[r][c]))
                {
                    res->data[r][c] = std::min(1.0,std::max(0.0,(res->data[r][c] - min)/(max-min)));
                }
            }
        }
    }

    return res;
}

template<typename T>
inline bool OUTORSMALLER(GeoMap<T> * map, int r, int c, double crit)
{
    if(r<0 || c< 0|| r>map->nrRows()-1 || c > map->nrCols()-1)
    {
        return true;
    }
    if(!pcr::isMV(map->data[r][c]) && map->data[r][c] < crit)
    {
        return true;
    }
    return false;
}


template<typename T>
inline bool OUTORMV(GeoMap<T> * map, int r, int c)
{
    if(r<0 || c< 0|| r>map->nrRows()-1 || c > map->nrCols()-1)
    {
        return true;
    }
    if(pcr::isMV(map->data[r][c]))
    {
        return true;
    }
    return false;
}

template<typename T>
inline bool OUTORMV(std::shared_ptr<GeoMap<T>> map, int r, int c)
{
    if(r<0 || c< 0|| r>map->nrRows()-1 || c > map->nrCols()-1)
    {
        return true;
    }
    if(pcr::isMV(map->data[r][c]))
    {
        return true;
    }
    return false;
}

#include "geocoordtransform.h"

template<typename T>
LSMVector2  GeoMap<T>::GetPixelLngLat       (int r, int c)
{
    GeoProjection pfrom = GeoProjection::FromString(this->projectionstring());
    GeoProjection pto = GeoProjection::GetFromEPSG(4326);
    std::shared_ptr<GeoCoordTransformer>tr = GeoCoordTransformer::GetCoordTransformerSP(pfrom,pto);

    if(tr)
    {
        return tr->Transform(LSMVector2(this->west() + c * this->cellSizeX(),this->north() + r * this->cellSizeY()));
    }else
    {
        return LSMVector2(this->west() + c * this->cellSizeX(),this->north() + r * this->cellSizeY());
    }

}

//===========================================================
//          Map Arithmatic
//===========================================================


//forward declaration of map arithmatic base function
template<typename T, typename Callable>
GeoMap<T> MapArithmatic(const GeoMap<T> &map1,const GeoMap<T> &map2,const Callable &f)
{
    if(!(map1.nrRows() == map2.nrRows() && map1.nrCols() == map2.nrCols()))
    {
        throw std::runtime_error("Error for raster arithmatic, mismatch rows and columns; m1: " + to_string<int>(map1.nrCols()) +  "x" + to_string<int>(map1.nrRows()) +" m2: "+ to_string<int>(map2.nrCols()) +  "x" + to_string<int>(map2.nrRows()));
    }
    GeoMap<T> ret = map1;

#if(FF_OMP)
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < map1.data.nr_rows();r++)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2.data[r][c]) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2.data[r][c]);
            }
        }
    }

#else
    GetTPool().parallel_for(0,map1.data.nr_rows(),[&](int r)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2.data[r][c]) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2.data[r][c]);
            }
        }

    });

    GetTPool().waitext();

#endif

    return ret;
}


//forward declaration of map arithmatic base function
template<typename T, typename G, typename Callable>
GeoMap<T> MapRealArithmatic(const GeoMap<T> &map1,const G &map2,const Callable &f)
{
    GeoMap<T> ret = map1;

#if(FF_OMP)
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < map1.data.nr_rows();r++)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2);
            }
        }
    }

#else
    GetTPool().parallel_for(0,map1.data.nr_rows(),[&](int r)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2);
            }
        }

    });
    GetTPool().waitext();

#endif

    return ret;
}

//forward declaration of map arithmatic base function
template<typename T, typename Callable>
void MapArithmaticInPlace(GeoMap<T> &map1,const GeoMap<T> &map2,const Callable &f)
{
    if(!(map1.nrRows() == map2.nrRows() && map1.nrCols() == map2.nrCols()))
    {
        throw std::runtime_error("Error for raster arithmatic, mismatch rows and columns; m1: " + to_string<int>(map1.nrCols()) +  "x" + to_string<int>(map1.nrRows()) +" m2: "+ to_string<int>(map2.nrCols()) +  "x" + to_string<int>(map2.nrRows()));
    }
    GeoMap<T> &ret = map1;

#if(FF_OMP)
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < map1.data.nr_rows();r++)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2.data[r][c]) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2.data[r][c]);
            }
        }
    }

#else
    GetTPool().parallel_for(0,map1.data.nr_rows(),[&](int r)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2.data[r][c]) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2.data[r][c]);
            }
        }

    });
    GetTPool().waitext();

#endif

}


//forward declaration of map arithmatic base function
template<typename T, typename Callable>
void MapRealArithmaticInPlace(GeoMap<T> &map1,const T &map2,const Callable &f)
{
    GeoMap<T> &ret = map1;

#if(FF_OMP)
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < map1.data.nr_rows();r++)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2);
            }
        }
    }

#else
    GetTPool().parallel_for(0,map1.data.nr_rows(),[&](int r)
    {
        for(int c = 0; c < map1.data.nr_cols();c++)
        {
            if(pcr::isMV(map1.data[r][c]) || pcr::isMV(map2) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(map1.data[r][c],map2);
            }
        }

    });
    GetTPool().waitext();

#endif

}

template<typename T,  typename Callable>
GeoMap<T> CallMapSingleFunc(const GeoMap<T> & m,const Callable &f)
{
    GeoMap<T> ret = m;

#if(FF_OMP)
    #pragma omp parallel for collapse(2)
    for(int r = 0; r < m.data.nr_rows();r++)
    {
        for(int c = 0; c < m.data.nr_cols();c++)
        {
            if(pcr::isMV(m.data[r][c]) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(m.data[r][c]);
            }
        }
    }

#else
    GetTPool().parallel_for(0,m.data.nr_rows(),[&](int r)
    {
        for(int c = 0; c < m.data.nr_cols();c++)
        {
            if(pcr::isMV(m.data[r][c]) )
            {
                pcr::setMV(ret.data[r][c]);
            }else
            {
                ret.data[r][c] = f(m.data[r][c]);
            }
        }

    });
    GetTPool().waitext();

#endif

    return ret;
}

template <typename T>
inline GeoMap<T>* MakeMapCopy(const GeoMap<T> * m, T val)
{
    GeoMap<T> * m2= m->GetCopy();
    m2->setAllValue(val);
    return m2;
}



inline void Safe_Delete_MapVector(std::vector<GeoMapf*>v)
{
    for(int i = 0; i < v.size(); i++)
    {
        if(!(v[i] == nullptr))
        {
            delete v[i];
        }
    }


}

#endif
