#include "scriptfield3d.h"
#include "scriptstats.h"
#include <algorithm>
#include <sstream>
#include <memory>
#include <cctype>
#include <set>
#include "../../external/angelscript/angelscript.h"
#include "../../external/angelscript/scriptarray.h"
#include "../../geospatial/map/map.h"
#include "gdal_priv.h"
#include "ogr_spatialref.h"
#include "cpl_string.h"
#include "../../util/textnumber.h"
#include "fhscriptcall.h"

namespace
{

const double NaN = std::numeric_limits<double>::quiet_NaN();

void Fail(const std::string & e)
{
    asIScriptContext * c = asGetActiveContext();
    if(c != nullptr) c->SetException(e.c_str());
}

std::vector<double> ToVector(const CScriptArray * a)
{
    std::vector<double> v;
    for(asUINT i = 0; a != nullptr && i < a->GetSize(); i++) v.push_back(*static_cast<const double*>(a->At(i)));
    return v;
}

CScriptArray * NewArray(const std::vector<double> & v)
{
    asIScriptContext * c = asGetActiveContext();
    if(c == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(c->GetEngine()->GetTypeInfoByDecl("array<double>"),(asUINT)(v.size()));
    for(asUINT i = 0; i < v.size(); i++) *static_cast<double*>(a->At(i)) = v[i];
    return a;
}

CScriptArray * NewStringArray(const std::vector<std::string> & v)
{
    asIScriptContext * c = asGetActiveContext();
    if(c == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(c->GetEngine()->GetTypeInfoByDecl("array<string>"),(asUINT)(v.size()));
    for(asUINT i = 0; i < v.size(); i++) *static_cast<std::string*>(a->At(i)) = v[i];
    return a;
}

bool Ascending(const std::vector<double> & l)
{
    if(l.empty()) return false;
    for(size_t i = 1; i < l.size(); i++) if(!(l[i] > l[i - 1])) return false;
    return true;
}

// a field on the grid of a map
FHScriptField3D * FromGrid(const GeoMapf * g, const std::vector<double> & levels, float value)
{
    FHScriptField3D * f = new FHScriptField3D();
    f->nx = g->nrCols();
    f->ny = g->nrRows();
    f->nz = (int)(levels.size());
    f->west = g->west();
    f->north = g->north();
    f->dx = g->cellSizeX();
    f->dy = g->cellSizeY();
    f->crs = const_cast<GeoMapf *>(g)->GetProjection().GetWKT();
    f->levels = levels;
    f->Allocate(value);
    return f;
}

// a map on the grid of a field
GeoMapf * MapOf(const FHScriptField3D & f)
{
    MaskedRaster<float> raster(f.ny,f.nx,f.north,f.west,f.dx,f.dy);
    GeoMapf m(std::move(raster),f.crs,"",false);
    GeoMapf * r = new GeoMapf(std::move(m));
    for(int rr = 0; rr < f.ny; rr++) for(int c = 0; c < f.nx; c++) pcr::setMV(r->data[rr][c]);
    return r;
}

float FromMap(const GeoMapf * m, int r, int c)
{
    float v = m->data[r][c];
    return (pcr::isMV(v) || !std::isfinite(v))? std::numeric_limits<float>::quiet_NaN() : v;
}

void SetMapValue(GeoMapf * m, int r, int c, double v)
{
    if(std::isfinite(v)) m->data[r][c] = (float)(v);
    else pcr::setMV(m->data[r][c]);
}

bool SameGrid(const FHScriptField3D & a, const FHScriptField3D & b, const char * what)
{
    if(a.nx != b.nx || a.ny != b.ny || a.nz != b.nz)
    {
        Fail(std::string(what) + ": the fields have different grids");
        return false;
    }
    return true;
}

// --- creating -----------------------------------------------------------------------------------------------------------

FHScriptField3D * F3Create(const GeoMapf * grid, const CScriptArray * levels, double value)
{
    std::vector<double> l = ToVector(levels);
    if(!Ascending(l)) { Fail("Field3DCreate: the heights of the levels must go up"); return new FHScriptField3D(); }
    return FromGrid(grid,l,(float)(value));
}

FHScriptField3D * F3FromMaps(const CScriptArray * maps, const CScriptArray * levels)
{
    std::vector<double> l = ToVector(levels);
    if(maps == nullptr || maps->GetSize() == 0 || maps->GetSize() != l.size() || !Ascending(l))
    {
        Fail("Field3DFromMaps: give one map for every level, with heights that go up");
        return new FHScriptField3D();
    }
    const GeoMapf * g = *static_cast<GeoMapf * const *>(maps->At(0));
    if(g == nullptr) { Fail("Field3DFromMaps: no map"); return new FHScriptField3D(); }
    FHScriptField3D * f = FromGrid(g,l,std::numeric_limits<float>::quiet_NaN());
    for(int k = 0; k < f->nz; k++)
    {
        const GeoMapf * m = *static_cast<GeoMapf * const *>(maps->At((asUINT)(k)));
        if(m == nullptr) continue;
        for(int r = 0; r < f->ny; r++)
            for(int c = 0; c < f->nx; c++)
            {
                //(maps of another grid: the value at the center of the cell)
                double x = f->west + (c + 0.5) * f->dx, y = f->north + (r + 0.5) * f->dy;
                int mc = (int)(std::floor((x - m->west()) / m->cellSizeX())), mr = (int)(std::floor((y - m->north()) / m->cellSizeY()));
                if(mr >= 0 && mc >= 0 && mr < m->nrRows() && mc < m->nrCols()) f->values[f->Index(c,r,k)] = FromMap(m,mr,mc);
            }
    }
    return f;
}

// the parts of the options: name=value;name=value
std::string Option(const std::string & options, const std::string & key)
{
    std::stringstream ss(options);
    std::string part;
    while(std::getline(ss,part,';'))
    {
        size_t e = part.find('=');
        if(e == std::string::npos) continue;
        std::string k = part.substr(0,e), v = part.substr(e + 1);
        k.erase(std::remove(k.begin(),k.end(),' '),k.end());
        while(!v.empty() && v.front() == ' ') v.erase(v.begin());
        while(!v.empty() && v.back() == ' ') v.pop_back();
        if(k == key) return v;
    }
    return "";
}

std::vector<double> NumberList(const std::string & s)
{
    std::vector<double> r;
    std::stringstream ss(s);
    std::string p;
    while(std::getline(ss,p,','))
    {
        { double v = 0.0; if(TryParseNumber(p,v)) r.push_back(v); }
    }
    return r;
}

std::string Lower(std::string s)
{
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    return s;
}

// the role of a dimension: x, y, z, t or ""
std::string DimRole(const std::shared_ptr<GDALDimension> & d)
{
    std::string t = Lower(d->GetType()), n = Lower(d->GetName());
    if(t == "horizontal_x" || n == "x" || n == "lon" || n == "longitude" || n == "west_east" || n == "rlon" || n == "easting" || n == "nx") return "x";
    if(t == "horizontal_y" || n == "y" || n == "lat" || n == "latitude" || n == "south_north" || n == "rlat" || n == "northing" || n == "ny") return "y";
    if(t == "vertical" || n == "z" || n == "lev" || n == "level" || n == "levels" || n == "height" || n == "depth" || n == "alt" || n == "altitude" ||
       n == "plev" || n == "pressure" || n == "isobaric" || n == "bottom_top" || n == "nz" || n == "layer" || n == "elevation") return "z";
    if(t == "temporal" || n == "time" || n == "t") return "t";
    return "";
}

// the arrays of a group and its subgroups
void Arrays(const std::shared_ptr<GDALGroup> & g, std::vector<std::shared_ptr<GDALMDArray>> & out)
{
    if(!g) return;
    for(const std::string & n : g->GetMDArrayNames())
    {
        std::shared_ptr<GDALMDArray> a = g->OpenMDArray(n);
        if(a) out.push_back(a);
    }
    for(const std::string & n : g->GetGroupNames()) Arrays(g->OpenGroup(n),out);
}

std::vector<double> ReadCoordinates(const std::shared_ptr<GDALDimension> & d)
{
    std::vector<double> v;
    std::shared_ptr<GDALMDArray> iv = d->GetIndexingVariable();
    size_t n = (size_t)(d->GetSize());
    if(iv && iv->GetDimensionCount() == 1)
    {
        v.resize(n);
        GUInt64 start = 0;
        size_t count = n;
        if(!iv->Read(&start,&count,nullptr,nullptr,GDALExtendedDataType::Create(GDT_Float64),v.data())) v.clear();
    }
    if(v.empty())
    {
        for(size_t i = 0; i < n; i++) v.push_back((double)(i));
    }
    return v;
}

// a field from a multidimensional file (NetCDF, HDF5, Zarr); false when the file is not one
bool LoadMultidim(const std::string & file, const std::string & variable, const std::string & options, FHScriptField3D & f, std::string & err)
{
    std::unique_ptr<GDALDataset> ds(GDALDataset::Open(file.c_str(),GDAL_OF_MULTIDIM_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    if(!ds) return false;
    std::shared_ptr<GDALGroup> root = ds->GetRootGroup();
    std::vector<std::shared_ptr<GDALMDArray>> arrays;
    Arrays(root,arrays);
    std::shared_ptr<GDALMDArray> arr;
    for(const auto & a : arrays)
    {
        std::string n = a->GetName(), fn = a->GetFullName();
        if(!variable.empty())
        {
            if(n == variable || fn == variable || fn == "/" + variable) { arr = a; break; }
            continue;
        }
        //(the first variable with x, y and a level)
        std::set<std::string> roles;
        for(const auto & d : a->GetDimensions()) roles.insert(DimRole(d));
        if(roles.count("x") && roles.count("y") && roles.count("z")) { arr = a; break; }
    }
    if(!arr)
    {
        err = variable.empty()? "No variable with x, y and a vertical dimension in " + file + " (Field3DVariables lists them)" : "No variable '" + variable + "' in " + file;
        return true;
    }
    const auto & dims = arr->GetDimensions();
    int ix = -1, iy = -1, iz = -1;
    for(size_t i = 0; i < dims.size(); i++)
    {
        std::string r = DimRole(dims[i]);
        if(r == "x" && ix < 0) ix = (int)(i);
        else if(r == "y" && iy < 0) iy = (int)(i);
        else if(r == "z" && iz < 0) iz = (int)(i);
    }
    //(without a known vertical dimension, a remaining dimension that is not time)
    if(iz < 0)
    {
        for(size_t i = 0; i < dims.size(); i++) if((int)(i) != ix && (int)(i) != iy && DimRole(dims[i]) != "t") { iz = (int)(i); break; }
    }
    if(ix < 0 || iy < 0)
    {
        err = "The variable " + arr->GetName() + " has no x and y dimensions";
        return true;
    }
    std::vector<GUInt64> start(dims.size(),0);
    std::vector<size_t> count(dims.size(),1);
    int t_index = 0;
    std::string ts = Option(options,"time");
    if(!ts.empty()) TryParseNumber(ts, t_index);
    for(size_t i = 0; i < dims.size(); i++)
    {
        if((int)(i) == ix || (int)(i) == iy || (int)(i) == iz) count[i] = (size_t)(dims[i]->GetSize());
        else if(DimRole(dims[i]) == "t") start[i] = (GUInt64)(std::clamp<GUInt64>((GUInt64)(std::max(0,t_index)),0,dims[i]->GetSize() - 1));
    }
    int nx = (int)(count[(size_t)(ix)]), ny = (int)(count[(size_t)(iy)]), nz = iz >= 0? (int)(count[(size_t)(iz)]) : 1;
    std::vector<float> raw((size_t)(nx) * ny * nz);
    if(!arr->Read(start.data(),count.data(),nullptr,nullptr,GDALExtendedDataType::Create(GDT_Float32),raw.data()))
    {
        err = "Could not read " + arr->GetName();
        return true;
    }
    //(the strides of the dimensions in the buffer: the last dimension changes fastest)
    std::vector<size_t> stride(dims.size(),1);
    for(int i = (int)(dims.size()) - 2; i >= 0; i--) stride[(size_t)(i)] = stride[(size_t)(i) + 1] * count[(size_t)(i) + 1];
    std::vector<double> xs = ReadCoordinates(dims[(size_t)(ix)]), ys = ReadCoordinates(dims[(size_t)(iy)]);
    std::vector<double> zs = iz >= 0? ReadCoordinates(dims[(size_t)(iz)]) : std::vector<double>{0.0};
    std::vector<double> lv = NumberList(Option(options,"levels"));
    if(lv.size() == (size_t)(nz)) zs = lv;
    bool flip_y = ys.size() > 1 && ys.back() > ys.front();
    bool flip_z = zs.size() > 1 && zs.back() < zs.front();
    double dxx = xs.size() > 1? (xs.back() - xs.front()) / (double)(xs.size() - 1) : 1.0;
    double dyy = ys.size() > 1? std::fabs(ys.back() - ys.front()) / (double)(ys.size() - 1) : 1.0;
    f.nx = nx;
    f.ny = ny;
    f.nz = nz;
    f.dx = dxx;
    f.dy = -dyy;
    f.west = xs.front() - dxx * 0.5;
    f.north = std::max(ys.front(),ys.back()) + dyy * 0.5;
    f.levels.clear();
    for(int k = 0; k < nz; k++) f.levels.push_back(zs[(size_t)(flip_z? nz - 1 - k : k)]);
    if(!Ascending(f.levels))
    {
        f.levels.clear();
        for(int k = 0; k < nz; k++) f.levels.push_back((double)(k));
    }
    f.name = arr->GetName();
    f.Allocate(std::numeric_limits<float>::quiet_NaN());
    bool has_nd = false;
    double nd = arr->GetNoDataValueAsDouble(&has_nd);
    bool has_scale = false, has_offset = false;
    double scale = arr->GetScale(&has_scale), offset = arr->GetOffset(&has_offset);
    for(int k = 0; k < nz; k++)
        for(int r = 0; r < ny; r++)
            for(int c = 0; c < nx; c++)
            {
                size_t src = (size_t)(c) * stride[(size_t)(ix)] + (size_t)(r) * stride[(size_t)(iy)] + (iz >= 0? (size_t)(k) * stride[(size_t)(iz)] : 0);
                float v = raw[src];
                if(!std::isfinite(v) || (has_nd && (double)(v) == nd)) continue;
                double vv = v;
                if(has_scale) vv *= scale;
                if(has_offset) vv += offset;
                int rr = flip_y? ny - 1 - r : r;
                int kk = flip_z? nz - 1 - k : k;
                f.values[f.Index(c,rr,kk)] = (float)(vv);
            }
    std::shared_ptr<OGRSpatialReference> srs = arr->GetSpatialRef();
    if(srs)
    {
        char * wkt = nullptr;
        srs->exportToWkt(&wkt);
        if(wkt) { f.crs = wkt; CPLFree(wkt); }
    }else
    {
        std::string xn = Lower(dims[(size_t)(ix)]->GetName());
        if(xn == "lon" || xn == "longitude")
        {
            OGRSpatialReference s;
            s.importFromEPSG(4326);
            char * wkt = nullptr;
            s.exportToWkt(&wkt);
            if(wkt) { f.crs = wkt; CPLFree(wkt); }
        }
    }
    return true;
}

// a field from a raster with bands (GeoTIFF, COG, or NetCDF read as bands)
bool LoadBands(const std::string & file, const std::string & options, FHScriptField3D & f, std::string & err)
{
    std::unique_ptr<GDALDataset> ds(GDALDataset::Open(file.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    if(!ds)
    {
        err = "Could not open " + file;
        return false;
    }
    int nb = ds->GetRasterCount();
    if(nb < 1)
    {
        err = "No bands in " + file;
        return false;
    }
    double gt[6] = {0,1,0,0,0,-1};
    ds->GetGeoTransform(gt);
    f.nx = ds->GetRasterXSize();
    f.ny = ds->GetRasterYSize();
    f.nz = nb;
    f.west = gt[0];
    f.north = gt[3];
    f.dx = gt[1];
    f.dy = gt[5];
    if(ds->GetProjectionRef() != nullptr) f.crs = ds->GetProjectionRef();
    //the heights: the option, the levels saved by Field3DSave, the descriptions of the bands, or 0, 1, 2, ...
    std::vector<double> lv = NumberList(Option(options,"levels"));
    if(lv.size() != (size_t)(nb))
    {
        const char * m = ds->GetMetadataItem("FH_LEVELS");
        lv = m? NumberList(m) : std::vector<double>();
    }
    if(lv.size() != (size_t)(nb))
    {
        lv.clear();
        for(int b = 1; b <= nb; b++)
        {
            try { lv.push_back(std::stod(ds->GetRasterBand(b)->GetDescription())); } catch(...) { break; }
        }
    }
    if(lv.size() != (size_t)(nb) || !Ascending(lv))
    {
        lv.clear();
        for(int b = 0; b < nb; b++) lv.push_back((double)(b));
    }
    f.levels = lv;
    f.name = std::string(CPLGetBasename(file.c_str()));
    f.Allocate(std::numeric_limits<float>::quiet_NaN());
    std::vector<float> buf((size_t)(f.nx) * f.ny);
    for(int b = 1; b <= nb; b++)
    {
        GDALRasterBand * band = ds->GetRasterBand(b);
        if(band->RasterIO(GF_Read,0,0,f.nx,f.ny,buf.data(),f.nx,f.ny,GDT_Float32,0,0) != CE_None) continue;
        int has_nd = 0;
        double nd = band->GetNoDataValue(&has_nd);
        int hs = 0, ho = 0;
        double sc = band->GetScale(&hs), of = band->GetOffset(&ho);
        for(size_t i = 0; i < buf.size(); i++)
        {
            float v = buf[i];
            if(!std::isfinite(v) || (has_nd && (double)(v) == nd)) continue;
            f.values[(size_t)(b - 1) * buf.size() + i] = (float)((hs? v * sc : v) + (ho? of : 0.0));
        }
    }
    return true;
}

FHScriptField3D * F3Load(const std::string & file, const std::string & variable, const std::string & options)
{
    FHScriptField3D * f = new FHScriptField3D();
    std::string err;
    std::string low = Lower(file);
    bool tif = low.size() > 4 && (low.compare(low.size() - 4,4,".tif") == 0 || (low.size() > 5 && low.compare(low.size() - 5,5,".tiff") == 0));
    bool multidim = !tif && LoadMultidim(file,variable,options,*f,err);
    if(!multidim) LoadBands(file,options,*f,err);
    if(!err.empty() || f->nz == 0)
    {
        Fail("Field3DLoad: " + (err.empty()? std::string("could not read ") + file : err));
    }
    return f;
}

CScriptArray * F3Variables(const std::string & file)
{
    std::vector<std::string> out;
    std::unique_ptr<GDALDataset> ds(GDALDataset::Open(file.c_str(),GDAL_OF_MULTIDIM_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    if(ds)
    {
        std::vector<std::shared_ptr<GDALMDArray>> arrays;
        Arrays(ds->GetRootGroup(),arrays);
        for(const auto & a : arrays)
        {
            std::string s = a->GetFullName() + " (";
            const auto & dims = a->GetDimensions();
            for(size_t i = 0; i < dims.size(); i++) s += (i? ", " : "") + dims[i]->GetName() + " " + std::to_string((unsigned long long)(dims[i]->GetSize()));
            out.push_back(s + ")");
        }
    }else
    {
        std::unique_ptr<GDALDataset> r(GDALDataset::Open(file.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
        if(r)
        {
            out.push_back(std::to_string(r->GetRasterCount()) + " bands of " + std::to_string(r->GetRasterXSize()) + " x " + std::to_string(r->GetRasterYSize()));
            CSLConstList sub = r->GetMetadata("SUBDATASETS");
            for(int i = 0; sub && sub[i]; i++) out.push_back(sub[i]);
        }else
        {
            Fail("Field3DVariables: could not open " + file);
        }
    }
    return NewStringArray(out);
}

bool F3Save(const FHScriptField3D * f, const std::string & file)
{
    std::string low = Lower(file);
    bool nc = low.size() > 3 && low.compare(low.size() - 3,3,".nc") == 0;
    if(nc)
    {
        GDALDriver * drv = GetGDALDriverManager()->GetDriverByName("netCDF");
        if(drv == nullptr) { Fail("Field3DSave: no NetCDF driver"); return false; }
        std::unique_ptr<GDALDataset> ds(drv->CreateMultiDimensional(file.c_str(),nullptr,nullptr));
        if(!ds) { Fail("Field3DSave: could not create " + file); return false; }
        std::shared_ptr<GDALGroup> g = ds->GetRootGroup();
        auto dz = g->CreateDimension("z","VERTICAL","UP",(GUInt64)(f->nz),nullptr);
        auto dyd = g->CreateDimension("y","HORIZONTAL_Y","",(GUInt64)(f->ny),nullptr);
        auto dxd = g->CreateDimension("x","HORIZONTAL_X","",(GUInt64)(f->nx),nullptr);
        if(!dz || !dyd || !dxd) { Fail("Field3DSave: could not make the dimensions"); return false; }
        auto coord = [&](const std::shared_ptr<GDALDimension> & d, const char * name, const std::vector<double> & v)
        {
            auto a = g->CreateMDArray(name,{d},GDALExtendedDataType::Create(GDT_Float64),nullptr);
            if(!a) return;
            GUInt64 st = 0;
            size_t cnt = v.size();
            a->Write(&st,&cnt,nullptr,nullptr,GDALExtendedDataType::Create(GDT_Float64),v.data());
            d->SetIndexingVariable(a);
        };
        std::vector<double> xs, ys;
        for(int c = 0; c < f->nx; c++) xs.push_back(f->west + (c + 0.5) * f->dx);
        for(int r = 0; r < f->ny; r++) ys.push_back(f->north + (r + 0.5) * f->dy);
        coord(dz,"z",f->levels);
        coord(dyd,"y",ys);
        coord(dxd,"x",xs);
        std::string vn;
        for(char ch : f->name) vn.push_back(std::isalnum((unsigned char)(ch))? ch : '_');
        if(vn.empty() || std::isdigit((unsigned char)(vn[0]))) vn = "v" + vn;
        auto a = g->CreateMDArray(vn,{dz,dyd,dxd},GDALExtendedDataType::Create(GDT_Float32),nullptr);
        if(!a) { Fail("Field3DSave: could not make the variable"); return false; }
        float nd = -9999.0f;
        a->SetNoDataValue((double)(nd));
        if(!f->crs.empty())
        {
            OGRSpatialReference s;
            if(s.importFromWkt(f->crs.c_str()) == OGRERR_NONE) a->SetSpatialRef(&s);
        }
        std::vector<float> data(f->values);
        for(float & v : data) if(!std::isfinite(v)) v = nd;
        GUInt64 st[3] = {0,0,0};
        size_t cnt[3] = {(size_t)(f->nz),(size_t)(f->ny),(size_t)(f->nx)};
        if(!a->Write(st,cnt,nullptr,nullptr,GDALExtendedDataType::Create(GDT_Float32),data.data()))
        {
            Fail("Field3DSave: could not write " + file);
            return false;
        }
        return true;
    }
    //a band per level: GeoTIFF, or a Cloud Optimized GeoTIFF for .cog or a name with cog
    bool cog = low.find(".cog") != std::string::npos || low.find("_cog") != std::string::npos;
    GDALDriver * mem = GetGDALDriverManager()->GetDriverByName(cog? "MEM" : "GTiff");
    if(mem == nullptr) { Fail("Field3DSave: no GeoTIFF driver"); return false; }
    char ** opts = nullptr;
    if(!cog) opts = CSLSetNameValue(opts,"COMPRESS","DEFLATE");
    std::unique_ptr<GDALDataset> ds(mem->Create(cog? "" : file.c_str(),f->nx,f->ny,f->nz,GDT_Float32,opts));
    CSLDestroy(opts);
    if(!ds) { Fail("Field3DSave: could not create " + file); return false; }
    double gt[6] = {f->west,f->dx,0.0,f->north,0.0,f->dy};
    ds->SetGeoTransform(gt);
    if(!f->crs.empty()) ds->SetProjection(f->crs.c_str());
    std::string lv;
    for(int k = 0; k < f->nz; k++)
    {
        std::ostringstream o;
        o << f->levels[(size_t)(k)];
        lv += (k? "," : "") + o.str();
        GDALRasterBand * b = ds->GetRasterBand(k + 1);
        b->SetDescription(o.str().c_str());
        b->SetNoDataValue(-9999.0);
        std::vector<float> buf(f->values.begin() + (long)((size_t)(k) * f->nx * f->ny),f->values.begin() + (long)((size_t)(k + 1) * f->nx * f->ny));
        for(float & v : buf) if(!std::isfinite(v)) v = -9999.0f;
        if(b->RasterIO(GF_Write,0,0,f->nx,f->ny,buf.data(),f->nx,f->ny,GDT_Float32,0,0) != CE_None)
        {
            Fail("Field3DSave: could not write level " + o.str() + " to " + file);
            return false;
        }
    }
    ds->SetMetadataItem("FH_LEVELS",lv.c_str());
    ds->SetMetadataItem("FH_TERRAIN_FOLLOWING",f->terrain_following? "1" : "0");
    if(cog)
    {
        GDALDriver * cd = GetGDALDriverManager()->GetDriverByName("COG");
        if(cd == nullptr) { Fail("Field3DSave: no COG driver"); return false; }
        char ** co = CSLSetNameValue(nullptr,"COMPRESS","DEFLATE");
        std::unique_ptr<GDALDataset> out(cd->CreateCopy(file.c_str(),ds.get(),FALSE,co,nullptr,nullptr));
        CSLDestroy(co);
        if(!out) { Fail("Field3DSave: could not write " + file); return false; }
    }
    return true;
}

// --- values -------------------------------------------------------------------------------------------------------------

int F3Nx(const FHScriptField3D * f) { return f->nx; }
int F3Ny(const FHScriptField3D * f) { return f->ny; }
int F3Nz(const FHScriptField3D * f) { return f->nz; }
double F3Level(const FHScriptField3D * f, int k) { return k >= 0 && k < f->nz? f->levels[(size_t)(k)] : NaN; }
CScriptArray * F3Levels(const FHScriptField3D * f) { return NewArray(f->levels); }
std::string F3Name(const FHScriptField3D * f) { return f->name; }
void F3SetName(FHScriptField3D * f, const std::string & n) { f->name = n; }

bool In(const FHScriptField3D * f, int c, int r, int k)
{
    if(c < 0 || r < 0 || k < 0 || c >= f->nx || r >= f->ny || k >= f->nz)
    {
        Fail("Field3D: the cell (" + std::to_string(c) + ", " + std::to_string(r) + ", " + std::to_string(k) + ") is outside the field");
        return false;
    }
    return true;
}
double F3Get(const FHScriptField3D * f, int c, int r, int k) { return In(f,c,r,k)? (double)(f->At(c,r,k)) : NaN; }
void F3Set(FHScriptField3D * f, int c, int r, int k, double v) { if(In(f,c,r,k)) f->values[f->Index(c,r,k)] = (float)(v); }
double F3Sample(const FHScriptField3D * f, double x, double y, double z) { return f->Sample(x,y,z); }

GeoMapf * F3GetLevel(const FHScriptField3D * f, int k)
{
    GeoMapf * m = MapOf(*f);
    if(k < 0 || k >= f->nz) { Fail("Field3D.GetLevel: no level " + std::to_string(k)); return m; }
    for(int r = 0; r < f->ny; r++) for(int c = 0; c < f->nx; c++) SetMapValue(m,r,c,f->At(c,r,k));
    return m;
}

void F3SetLevel(FHScriptField3D * f, int k, const GeoMapf * m)
{
    if(k < 0 || k >= f->nz) { Fail("Field3D.SetLevel: no level " + std::to_string(k)); return; }
    if(m->nrRows() != f->ny || m->nrCols() != f->nx) { Fail("Field3D.SetLevel: the map has another size"); return; }
    for(int r = 0; r < f->ny; r++) for(int c = 0; c < f->nx; c++) f->values[f->Index(c,r,k)] = FromMap(m,r,c);
}

// a horizontal slice at a height (between levels interpolated)
GeoMapf * F3Slice(const FHScriptField3D * f, double z)
{
    GeoMapf * m = MapOf(*f);
    double kf = f->LevelIndex(z);
    if(kf < 0.0 || kf > (double)(f->nz - 1)) return m;
    int k0 = (int)(std::floor(kf)), k1 = std::min(f->nz - 1,k0 + 1);
    double w = kf - k0;
    for(int r = 0; r < f->ny; r++)
        for(int c = 0; c < f->nx; c++)
        {
            double a = f->At(c,r,k0), b = f->At(c,r,k1);
            SetMapValue(m,r,c,k1 == k0? a : a * (1.0 - w) + b * w);
        }
    return m;
}

// statistics over the levels of every column
GeoMapf * F3Vertical(const FHScriptField3D * f, int what)
{
    GeoMapf * m = MapOf(*f);
    for(int r = 0; r < f->ny; r++)
        for(int c = 0; c < f->nx; c++)
        {
            double acc = 0.0, best = NaN, at = NaN, wsum = 0.0;
            int n = 0;
            for(int k = 0; k < f->nz; k++)
            {
                double v = f->At(c,r,k);
                if(!std::isfinite(v)) continue;
                //(the thickness of a level: half way to the levels above and below)
                double lo = k > 0? 0.5 * (f->levels[(size_t)(k)] + f->levels[(size_t)(k) - 1]) : f->levels[0];
                double hi = k + 1 < f->nz? 0.5 * (f->levels[(size_t)(k)] + f->levels[(size_t)(k) + 1]) : f->levels[(size_t)(k)];
                double th = std::max(0.0,hi - lo);
                if(what == 0 && (!std::isfinite(best) || v > best)) { best = v; at = f->levels[(size_t)(k)]; }
                if(what == 1 && (!std::isfinite(best) || v < best)) best = v;
                acc += what == 2? v * th : v;
                wsum += th;
                n++;
            }
            double out = NaN;
            if(n > 0)
            {
                if(what == 0 || what == 1) out = best;
                else if(what == 2) out = acc;                         //(integral, value times meters)
                else if(what == 3) out = wsum > 0.0? 0.0 : acc / n;   //(replaced below)
                else if(what == 4) out = at;
            }
            if(what == 3 && n > 0)
            {
                //(the mean weighted by the thickness of the levels, the plain mean for a single level)
                double s = 0.0, ws = 0.0;
                for(int k = 0; k < f->nz; k++)
                {
                    double v = f->At(c,r,k);
                    if(!std::isfinite(v)) continue;
                    double lo = k > 0? 0.5 * (f->levels[(size_t)(k)] + f->levels[(size_t)(k) - 1]) : f->levels[0];
                    double hi = k + 1 < f->nz? 0.5 * (f->levels[(size_t)(k)] + f->levels[(size_t)(k) + 1]) : f->levels[(size_t)(k)];
                    double th = std::max(1e-9,hi - lo);
                    s += v * th;
                    ws += th;
                }
                out = s / ws;
            }
            SetMapValue(m,r,c,out);
        }
    return m;
}
GeoMapf * F3VMax(const FHScriptField3D * f) { return F3Vertical(f,0); }
GeoMapf * F3VMin(const FHScriptField3D * f) { return F3Vertical(f,1); }
GeoMapf * F3VIntegral(const FHScriptField3D * f) { return F3Vertical(f,2); }
GeoMapf * F3VMean(const FHScriptField3D * f) { return F3Vertical(f,3); }
GeoMapf * F3VHeightOfMax(const FHScriptField3D * f) { return F3Vertical(f,4); }

// a vertical transect along a line: a map of n columns and a row per level (the highest at the top); its cells are 1 x 1
GeoMapf * F3Transect(const FHScriptField3D * f, double x0, double y0, double x1, double y1, int n)
{
    n = std::max(2,n);
    MaskedRaster<float> raster(f->nz,n,(double)(f->nz),0.0,1.0,-1.0);
    GeoMapf tm(std::move(raster),"","",false);
    GeoMapf * m = new GeoMapf(std::move(tm));
    for(int k = 0; k < f->nz; k++)
        for(int i = 0; i < n; i++)
        {
            double t = (double)(i) / (double)(n - 1);
            double v = f->Sample(x0 + (x1 - x0) * t,y0 + (y1 - y0) * t,f->levels[(size_t)(k)]);
            SetMapValue(m,f->nz - 1 - k,i,v);
        }
    return m;
}

// sets the cells whose centers are in a box (x, y in the coordinates of the grid, z heights) to a value
void F3SetBox(FHScriptField3D * f, double x0, double y0, double z0, double x1, double y1, double z1, double v)
{
    double xa = std::min(x0,x1), xb = std::max(x0,x1), ya = std::min(y0,y1), yb = std::max(y0,y1), za = std::min(z0,z1), zb = std::max(z0,z1);
    for(int k = 0; k < f->nz; k++)
    {
        double z = f->levels[(size_t)(k)];
        if(z < za || z > zb) continue;
        for(int r = 0; r < f->ny; r++)
        {
            double y = f->north + (r + 0.5) * f->dy;
            if(y < ya || y > yb) continue;
            for(int c = 0; c < f->nx; c++)
            {
                double x = f->west + (c + 0.5) * f->dx;
                if(x >= xa && x <= xb) f->values[f->Index(c,r,k)] = (float)(v);
            }
        }
    }
}

// sets the cells of a range of columns, rows and levels (indices, inclusive) to a value
void F3SetCells(FHScriptField3D * f, int c0, int r0, int k0, int c1, int r1, int k1, double v)
{
    for(int k = std::max(0,std::min(k0,k1)); k <= std::min(f->nz - 1,std::max(k0,k1)); k++)
        for(int r = std::max(0,std::min(r0,r1)); r <= std::min(f->ny - 1,std::max(r0,r1)); r++)
            for(int c = std::max(0,std::min(c0,c1)); c <= std::min(f->nx - 1,std::max(c0,c1)); c++)
                f->values[f->Index(c,r,k)] = (float)(v);
}

void F3SetGround(FHScriptField3D * f, const GeoMapf * g, bool tf)
{
    f->ground.assign((size_t)(f->nx) * f->ny,std::numeric_limits<float>::quiet_NaN());
    for(int r = 0; r < f->ny; r++)
        for(int c = 0; c < f->nx; c++)
        {
            double x = f->west + (c + 0.5) * f->dx, y = f->north + (r + 0.5) * f->dy;
            int gc = (int)(std::floor((x - g->west()) / g->cellSizeX())), gr = (int)(std::floor((y - g->north()) / g->cellSizeY()));
            if(gr >= 0 && gc >= 0 && gr < g->nrRows() && gc < g->nrCols()) f->ground[(size_t)(r) * f->nx + c] = FromMap(g,gr,gc);
        }
    f->terrain_following = tf;
}

GeoMapf * F3Ground(const FHScriptField3D * f)
{
    GeoMapf * m = MapOf(*f);
    if(f->ground.size() == (size_t)(f->nx) * f->ny)
        for(int r = 0; r < f->ny; r++) for(int c = 0; c < f->nx; c++) SetMapValue(m,r,c,f->ground[(size_t)(r) * f->nx + c]);
    return m;
}

// statistics of all cells
double F3Stat(const FHScriptField3D * f, int what)
{
    double s = 0.0, mn = NaN, mx = NaN;
    size_t n = 0;
    for(float v : f->values)
    {
        if(!std::isfinite(v)) continue;
        s += v;
        mn = std::isfinite(mn)? std::min(mn,(double)(v)) : v;
        mx = std::isfinite(mx)? std::max(mx,(double)(v)) : v;
        n++;
    }
    switch(what)
    {
        case 0: return mn;
        case 1: return mx;
        case 2: return n? s / (double)(n) : NaN;
        case 3: return s;
        default: return (double)(n);
    }
}
double F3Min(const FHScriptField3D * f) { return F3Stat(f,0); }
double F3Max(const FHScriptField3D * f) { return F3Stat(f,1); }
double F3Mean(const FHScriptField3D * f) { return F3Stat(f,2); }
double F3Sum(const FHScriptField3D * f) { return F3Stat(f,3); }
double F3Count(const FHScriptField3D * f) { return F3Stat(f,4); }

std::string F3Info(const FHScriptField3D * f)
{
    std::ostringstream o;
    o << f->name << ": " << f->nx << " x " << f->ny << " cells, " << f->nz << " levels (";
    for(int k = 0; k < f->nz && k < 12; k++) o << (k? ", " : "") << f->levels[(size_t)(k)];
    if(f->nz > 12) o << ", ...";
    o << " m" << (f->terrain_following? " above the ground" : "") << "), cell " << f->dx << " x " << std::fabs(f->dy)
      << ", values " << F3Min(f) << " to " << F3Max(f) << " (" << (long long)(F3Count(f)) << " cells with a value)";
    return o.str();
}

// --- arithmetic ---------------------------------------------------------------------------------------------------------

template<typename OP>
FHScriptField3D * Combine(const FHScriptField3D * a, const FHScriptField3D & b, OP op, const char * what)
{
    FHScriptField3D * r = a->EmptyLike(0.0f);
    if(!SameGrid(*a,b,what)) return r;
    for(size_t i = 0; i < r->values.size(); i++) r->values[i] = (float)(op((double)(a->values[i]),(double)(b.values[i])));
    return r;
}
template<typename OP>
FHScriptField3D * Scalar(const FHScriptField3D * a, OP op)
{
    FHScriptField3D * r = a->EmptyLike(0.0f);
    for(size_t i = 0; i < r->values.size(); i++) r->values[i] = (float)(op((double)(a->values[i])));
    return r;
}
FHScriptField3D * F3Add(const FHScriptField3D * a, const FHScriptField3D & b) { return Combine(a,b,[](double x, double y){ return x + y; },"Adding"); }
FHScriptField3D * F3Sub(const FHScriptField3D * a, const FHScriptField3D & b) { return Combine(a,b,[](double x, double y){ return x - y; },"Subtracting"); }
FHScriptField3D * F3Mul(const FHScriptField3D * a, const FHScriptField3D & b) { return Combine(a,b,[](double x, double y){ return x * y; },"Multiplying"); }
FHScriptField3D * F3Div(const FHScriptField3D * a, const FHScriptField3D & b) { return Combine(a,b,[](double x, double y){ return y != 0.0? x / y : NaN; },"Dividing"); }
FHScriptField3D * F3AddS(const FHScriptField3D * a, double s) { return Scalar(a,[s](double x){ return x + s; }); }
FHScriptField3D * F3SubS(const FHScriptField3D * a, double s) { return Scalar(a,[s](double x){ return x - s; }); }
FHScriptField3D * F3SubSR(const FHScriptField3D * a, double s) { return Scalar(a,[s](double x){ return s - x; }); }
FHScriptField3D * F3MulS(const FHScriptField3D * a, double s) { return Scalar(a,[s](double x){ return x * s; }); }
FHScriptField3D * F3DivS(const FHScriptField3D * a, double s) { return Scalar(a,[s](double x){ return s != 0.0? x / s : NaN; }); }
FHScriptField3D * F3Neg(const FHScriptField3D * a) { return Scalar(a,[](double x){ return -x; }); }
FHScriptField3D * F3Clamp(const FHScriptField3D * a, double lo, double hi) { return Scalar(a,[lo,hi](double x){ return std::isfinite(x)? std::clamp(x,lo,hi) : x; }); }
FHScriptField3D * F3Abs(const FHScriptField3D * a) { return Scalar(a,[](double x){ return std::fabs(x); }); }
FHScriptField3D * F3Above(const FHScriptField3D * a, double t) { return Scalar(a,[t](double x){ return std::isfinite(x)? (x >= t? 1.0 : 0.0) : x; }); }
FHScriptField3D * F3Copy(const FHScriptField3D * a) { return Scalar(a,[](double x){ return x; }); }
// the values where a mask is not 0 (and has a value), else none
FHScriptField3D * F3Mask(const FHScriptField3D * a, const FHScriptField3D & m) { return Combine(a,m,[](double x, double y){ return (std::isfinite(y) && y != 0.0)? x : NaN; },"Mask"); }
// the cells without a value get one
FHScriptField3D * F3Fill(const FHScriptField3D * a, double v) { return Scalar(a,[v](double x){ return std::isfinite(x)? x : v; }); }

FHScriptField3D * F3Magnitude2(const FHScriptField3D & u, const FHScriptField3D & v) { return Combine(&u,v,[](double x, double y){ return std::sqrt(x * x + y * y); },"Field3DMagnitude"); }
FHScriptField3D * F3Magnitude3(const FHScriptField3D & u, const FHScriptField3D & v, const FHScriptField3D & w)
{
    FHScriptField3D * r = u.EmptyLike(0.0f);
    if(!SameGrid(u,v,"Field3DMagnitude") || !SameGrid(u,w,"Field3DMagnitude")) return r;
    for(size_t i = 0; i < r->values.size(); i++)
    {
        double a = u.values[i], b = v.values[i], c = w.values[i];
        r->values[i] = (float)(std::sqrt(a * a + b * b + c * c));
    }
    return r;
}

// --- helpers of 3D space ------------------------------------------------------------------------------------------------

// solid (inside) where the level is at or below a surface (elevation, or elevation plus buildings), air above; heights
// above sea level
FHScriptField3D * F3Voxelize(const GeoMapf * surface, const CScriptArray * levels, double inside, double outside)
{
    std::vector<double> l = ToVector(levels);
    if(!Ascending(l)) { Fail("Field3DVoxelize: the heights of the levels must go up"); return new FHScriptField3D(); }
    FHScriptField3D * f = FromGrid(surface,l,(float)(outside));
    for(int r = 0; r < f->ny; r++)
        for(int c = 0; c < f->nx; c++)
        {
            float s = FromMap(surface,r,c);
            for(int k = 0; k < f->nz; k++)
            {
                if(!std::isfinite(s)) f->values[f->Index(c,r,k)] = std::numeric_limits<float>::quiet_NaN();
                else if(l[(size_t)(k)] <= s) f->values[f->Index(c,r,k)] = (float)(inside);
            }
        }
    return f;
}

// levels evenly spaced from the lowest to the highest point of a map (for voxelizing)
CScriptArray * F3LevelsFor(const GeoMapf * m, double step, double above)
{
    double lo = 1e300, hi = -1e300;
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
    {
        float v = m->data[r][c];
        if(pcr::isMV(v) || !std::isfinite(v)) continue;
        lo = std::min(lo,(double)(v));
        hi = std::max(hi,(double)(v));
    }
    std::vector<double> l;
    if(!(step > 0.0) || hi < lo) { Fail("Field3DLevelsFor: a step above 0 and a map with values"); return NewArray(l); }
    double start = std::floor(lo / step) * step + step * 0.5;
    for(double z = start; z <= hi + above && l.size() < 4096; z += step) l.push_back(z);
    return NewArray(l);
}

// inverse distance interpolation of points (x, y in the coordinates of the grid, z heights as the levels) to the cells;
// vertical_scale > 1 makes vertical distances count more (layered data); max_distance > 0 leaves cells farther away empty
FHScriptField3D * F3Idw(const GeoMapf * grid, const CScriptArray * levels, const CScriptArray * xa, const CScriptArray * ya, const CScriptArray * za,
                        const CScriptArray * va, double power, double max_distance, double vertical_scale, int nearest)
{
    std::vector<double> l = ToVector(levels), x = ToVector(xa), y = ToVector(ya), z = ToVector(za), v = ToVector(va);
    if(!Ascending(l)) { Fail("Field3DInterpolate: the heights of the levels must go up"); return new FHScriptField3D(); }
    if(x.empty() || x.size() != y.size() || x.size() != z.size() || x.size() != v.size())
    {
        Fail("Field3DInterpolate: give x, y, z and values of the same length");
        return new FHScriptField3D();
    }
    FHScriptField3D * f = FromGrid(grid,l,std::numeric_limits<float>::quiet_NaN());
    nearest = std::max(1,std::min(nearest,(int)(x.size())));
    double md2 = max_distance > 0.0? max_distance * max_distance : 1e300;
    size_t ncell = (size_t)(f->nx) * f->ny * f->nz;
#pragma omp parallel for schedule(dynamic,64)
    for(long long i = 0; i < (long long)(ncell); i++)
    {
        int c = (int)(i % f->nx), r = (int)((i / f->nx) % f->ny), k = (int)(i / ((long long)(f->nx) * f->ny));
        double cx = f->west + (c + 0.5) * f->dx, cy = f->north + (r + 0.5) * f->dy, cz = l[(size_t)(k)];
        //(the nearest points: a small sorted list)
        std::vector<std::pair<double,double>> best;
        best.reserve((size_t)(nearest) + 1);
        for(size_t p = 0; p < x.size(); p++)
        {
            if(!std::isfinite(v[p])) continue;
            double ddx = x[p] - cx, ddy = y[p] - cy, ddz = (z[p] - cz) * vertical_scale;
            double d2 = ddx * ddx + ddy * ddy + ddz * ddz;
            if(d2 > md2) continue;
            if((int)(best.size()) < nearest || d2 < best.back().first)
            {
                auto it = std::upper_bound(best.begin(),best.end(),std::make_pair(d2,0.0),[](const auto & a, const auto & b){ return a.first < b.first; });
                best.insert(it,{d2,v[p]});
                if((int)(best.size()) > nearest) best.pop_back();
            }
        }
        if(best.empty()) continue;
        if(best.front().first < 1e-18)
        {
            f->values[(size_t)(i)] = (float)(best.front().second);
            continue;
        }
        double s = 0.0, ws = 0.0;
        for(const auto & b : best)
        {
            double w = 1.0 / std::pow(std::sqrt(b.first),power);
            s += w * b.second;
            ws += w;
        }
        f->values[(size_t)(i)] = (float)(s / ws);
    }
    return f;
}

// the field on other levels (linear between levels; outside the old levels no value)
FHScriptField3D * F3Regrid(const FHScriptField3D * f, const CScriptArray * levels)
{
    std::vector<double> l = ToVector(levels);
    FHScriptField3D * r = f->EmptyLike(0.0f);
    if(!Ascending(l)) { Fail("Field3DRegrid: the heights of the levels must go up"); return r; }
    r->nz = (int)(l.size());
    r->levels = l;
    r->Allocate(std::numeric_limits<float>::quiet_NaN());
    for(int k = 0; k < r->nz; k++)
    {
        double kf = f->LevelIndex(l[(size_t)(k)]);
        if(kf < 0.0 || kf > (double)(f->nz - 1)) continue;
        int k0 = (int)(std::floor(kf)), k1 = std::min(f->nz - 1,k0 + 1);
        double w = kf - k0;
        for(int rr = 0; rr < f->ny; rr++)
            for(int c = 0; c < f->nx; c++)
            {
                double a = f->At(c,rr,k0), b = f->At(c,rr,k1);
                r->values[r->Index(c,rr,k)] = (float)(k0 == k1? a : a * (1.0 - w) + b * w);
            }
    }
    return r;
}

// the field on the grid of a map (trilinear; the coordinate systems must be the same)
FHScriptField3D * F3Resample(const FHScriptField3D * f, const GeoMapf * grid)
{
    FHScriptField3D * r = FromGrid(grid,f->levels,std::numeric_limits<float>::quiet_NaN());
    r->terrain_following = f->terrain_following;
    r->name = f->name;
    for(int k = 0; k < r->nz; k++)
        for(int rr = 0; rr < r->ny; rr++)
            for(int c = 0; c < r->nx; c++)
                r->values[r->Index(c,rr,k)] = (float)(f->Sample(r->west + (c + 0.5) * r->dx,r->north + (rr + 0.5) * r->dy,r->levels[(size_t)(k)]));
    if(!f->ground.empty())
    {
        r->ground.assign((size_t)(r->nx) * r->ny,std::numeric_limits<float>::quiet_NaN());
        for(int rr = 0; rr < r->ny; rr++)
            for(int c = 0; c < r->nx; c++)
            {
                int gc = (int)(std::floor((r->west + (c + 0.5) * r->dx - f->west) / f->dx)), gr = (int)(std::floor((r->north + (rr + 0.5) * r->dy - f->north) / f->dy));
                if(gr >= 0 && gc >= 0 && gr < f->ny && gc < f->nx) r->ground[(size_t)(rr) * r->nx + c] = f->ground[(size_t)(gr) * f->nx + gc];
            }
    }
    return r;
}

// the mean of the cells within a box of (2 radius + 1) cells in every direction (cells without a value are left out)
FHScriptField3D * F3Smooth(const FHScriptField3D * f, int radius, int vertical_radius)
{
    FHScriptField3D * r = f->EmptyLike(0.0f);
    radius = std::max(0,radius);
    vertical_radius = std::max(0,vertical_radius);
#pragma omp parallel for
    for(int k = 0; k < f->nz; k++)
        for(int rr = 0; rr < f->ny; rr++)
            for(int c = 0; c < f->nx; c++)
            {
                if(!std::isfinite(f->At(c,rr,k))) { r->values[r->Index(c,rr,k)] = f->At(c,rr,k); continue; }
                double s = 0.0;
                int n = 0;
                for(int kk = std::max(0,k - vertical_radius); kk <= std::min(f->nz - 1,k + vertical_radius); kk++)
                    for(int r2 = std::max(0,rr - radius); r2 <= std::min(f->ny - 1,rr + radius); r2++)
                        for(int c2 = std::max(0,c - radius); c2 <= std::min(f->nx - 1,c + radius); c2++)
                        {
                            float v = f->At(c2,r2,kk);
                            if(std::isfinite(v)) { s += v; n++; }
                        }
                r->values[r->Index(c,rr,k)] = (float)(s / std::max(1,n));
            }
    return r;
}

// whether this build can read and write a format (netcdf, hdf5, zarr, gtiff, cog)
bool F3FormatAvailable(const std::string & format)
{
    std::string f = Lower(format);
    const char * d = f == "netcdf" || f == "nc"? "netCDF" : (f == "hdf5" || f == "h5"? "HDF5" : (f == "zarr"? "Zarr" : (f == "cog"? "COG" : "GTiff")));
    return GetGDALDriverManager()->GetDriverByName(d) != nullptr;
}

FHScriptField3D * F3Factory()
{
    return new FHScriptField3D();
}

} // namespace

// --- the field ----------------------------------------------------------------------------------------------------------

double FHScriptField3D::LevelIndex(double h) const
{
    if(nz == 0 || h < levels.front() - 1e-9) return -1.0;
    if(h > levels.back() + 1e-9) return (double)(nz);
    for(int i = 0; i + 1 < nz; i++)
    {
        if(h <= levels[(size_t)(i) + 1]) return i + (h - levels[(size_t)(i)]) / std::max(1e-12,levels[(size_t)(i) + 1] - levels[(size_t)(i)]);
    }
    return (double)(nz - 1);
}

double FHScriptField3D::Sample(double x, double y, double z) const
{
    if(nx == 0 || ny == 0 || nz == 0) return NaN;
    double fc = (x - west) / dx - 0.5, fr = (y - north) / dy - 0.5;
    double fk = LevelIndex(z);
    if(fc < -0.5 || fr < -0.5 || fc > nx - 0.5 || fr > ny - 0.5 || fk < 0.0 || fk > nz - 1) return NaN;
    fc = std::clamp(fc,0.0,(double)(nx - 1));
    fr = std::clamp(fr,0.0,(double)(ny - 1));
    int c0 = (int)(std::floor(fc)), r0 = (int)(std::floor(fr)), k0 = (int)(std::floor(fk));
    int c1 = std::min(nx - 1,c0 + 1), r1 = std::min(ny - 1,r0 + 1), k1 = std::min(nz - 1,k0 + 1);
    double wc = fc - c0, wr = fr - r0, wk = fk - k0;
    //(the cells around the place; those without a value are left out and the weights of the others scaled up)
    double s = 0.0, ws = 0.0;
    for(int a = 0; a < 2; a++) for(int b = 0; b < 2; b++) for(int e = 0; e < 2; e++)
    {
        int cc = a? c1 : c0, rr = b? r1 : r0, kk = e? k1 : k0;
        double w = (a? wc : 1.0 - wc) * (b? wr : 1.0 - wr) * (e? wk : 1.0 - wk);
        float v = At(cc,rr,kk);
        if(w <= 0.0 || !std::isfinite(v)) continue;
        s += w * v;
        ws += w;
    }
    return ws > 1e-12? s / ws : NaN;
}

FHScriptField3D * FHScriptField3D::EmptyLike(float v) const
{
    FHScriptField3D * f = new FHScriptField3D();
    f->name = name;
    f->nx = nx; f->ny = ny; f->nz = nz;
    f->west = west; f->north = north; f->dx = dx; f->dy = dy;
    f->crs = crs;
    f->levels = levels;
    f->terrain_following = terrain_following;
    f->ground = ground;
    f->Allocate(v);
    return f;
}

void RegisterScriptField3D(asIScriptEngine * engine)
{
    const char * cl = "Field3D";
    int r = engine->RegisterObjectType("Field3D",0,asOBJ_REF);
    if(r < 0) return;
    engine->RegisterObjectBehaviour("Field3D",asBEHAVE_FACTORY,"Field3D@ f()",FH_SCRIPT_FUNCTION(F3Factory));
    engine->RegisterObjectBehaviour("Field3D",asBEHAVE_ADDREF,"void f()",FH_SCRIPT_METHOD(FHScriptField3D,AddRef));
    engine->RegisterObjectBehaviour("Field3D",asBEHAVE_RELEASE,"void f()",FH_SCRIPT_METHOD(FHScriptField3D,Release));
    ScriptStatsAddDoc({"Field3D",cl,"A three-dimensional field: values on the columns and rows of a map grid and on levels (heights in meters, above the ground when it has one and is terrain following). From Field3DCreate, Field3DLoad (NetCDF, HDF5, Zarr, multi-band GeoTIFF/COG), Field3DFromMaps, Field3DVoxelize or Field3DInterpolate; shown with Field3DShow."});
    auto met = [engine,cl](const char * decl, const asSFuncPtr & f, const char * desc)
    {
        int rr = engine->RegisterObjectMethod("Field3D",decl,f,FH_SCRIPT_CONV_OBJFIRST);
        if(rr >= 0 && desc != nullptr) ScriptStatsAddDoc({std::string("Field3D.") + decl,cl,desc});
    };
    auto reg = [engine,cl](const char * decl, const asSFuncPtr & f, const char * desc)
    {
        int rr = engine->RegisterGlobalFunction(decl,f,FH_SCRIPT_CONV_CDECL);
        if(rr >= 0) ScriptStatsAddDoc({decl,cl,desc});
    };
    met("int Columns() const",FH_SCRIPT_PTR_OBJFIRST(F3Nx),"The number of columns (x).");
    met("int Rows() const",FH_SCRIPT_PTR_OBJFIRST(F3Ny),"The number of rows (y, from the north).");
    met("int Levels() const",FH_SCRIPT_PTR_OBJFIRST(F3Nz),"The number of levels.");
    met("double LevelHeight(int level) const",FH_SCRIPT_PTR_OBJFIRST(F3Level),"The height of a level (m).");
    met("array<double>@ LevelHeights() const",FH_SCRIPT_PTR_OBJFIRST(F3Levels),"The heights of the levels (m), from the lowest.");
    met("string Name() const",FH_SCRIPT_PTR_OBJFIRST(F3Name),"The name (of the variable when loaded).");
    met("void SetName(const string &in name)",FH_SCRIPT_PTR_OBJFIRST(F3SetName),"Sets the name.");
    met("double Get(int column, int row, int level) const",FH_SCRIPT_PTR_OBJFIRST(F3Get),"The value of a cell (from 0; NaN: none).");
    met("void Set(int column, int row, int level, double value)",FH_SCRIPT_PTR_OBJFIRST(F3Set),"Sets the value of a cell.");
    met("double Sample(double x, double y, double z) const",FH_SCRIPT_PTR_OBJFIRST(F3Sample),"The value at any place, interpolated between the 8 cells around it (trilinear): x and y in the coordinates of the grid, z a height as the levels; NaN outside.");
    met("Map@ GetLevel(int level) const",FH_SCRIPT_PTR_OBJFIRST(F3GetLevel),"A level as a map.");
    met("void SetLevel(int level, const Map &in map)",FH_SCRIPT_PTR_OBJFIRST(F3SetLevel),"Sets a level from a map of the same size.");
    met("Map@ Slice(double height) const",FH_SCRIPT_PTR_OBJFIRST(F3Slice),"A horizontal slice at a height, interpolated between the levels.");
    met("Map@ VerticalMax() const",FH_SCRIPT_PTR_OBJFIRST(F3VMax),"The highest value of every column.");
    met("Map@ VerticalMin() const",FH_SCRIPT_PTR_OBJFIRST(F3VMin),"The lowest value of every column.");
    met("Map@ VerticalMean() const",FH_SCRIPT_PTR_OBJFIRST(F3VMean),"The mean of every column, weighted by the thickness of the levels.");
    met("Map@ VerticalIntegral() const",FH_SCRIPT_PTR_OBJFIRST(F3VIntegral),"The sum over every column of the values times the thickness of their levels (value times meters).");
    met("Map@ HeightOfMax() const",FH_SCRIPT_PTR_OBJFIRST(F3VHeightOfMax),"The height of the highest value of every column.");
    met("Map@ Transect(double x0, double y0, double x1, double y1, int samples = 200) const",FH_SCRIPT_PTR_OBJFIRST(F3Transect),"A vertical section along a line as a map: a column per sample along the line, a row per level (the highest at the top).");
    met("void SetBox(double x0, double y0, double z0, double x1, double y1, double z1, double value)",FH_SCRIPT_PTR_OBJFIRST(F3SetBox),"Sets the cells whose centers are in a box to a value (x, y in the coordinates of the grid, z heights): obstacles, sources, masks.");
    met("void SetCells(int column0, int row0, int level0, int column1, int row1, int level1, double value)",FH_SCRIPT_PTR_OBJFIRST(F3SetCells),"Sets a block of cells (indices from 0, inclusive) to a value.");
    met("void SetGround(const Map &in elevation, bool terrain_following = true)",FH_SCRIPT_PTR_OBJFIRST(F3SetGround),"The ground of the field; terrain_following: the heights of the levels are above it.");
    met("Map@ Ground() const",FH_SCRIPT_PTR_OBJFIRST(F3Ground),"The ground as a map (missing when there is none).");
    met("double Min() const",FH_SCRIPT_PTR_OBJFIRST(F3Min),"The lowest value.");
    met("double Max() const",FH_SCRIPT_PTR_OBJFIRST(F3Max),"The highest value.");
    met("double Mean() const",FH_SCRIPT_PTR_OBJFIRST(F3Mean),"The mean of the cells with a value.");
    met("double Sum() const",FH_SCRIPT_PTR_OBJFIRST(F3Sum),"The sum of the cells with a value.");
    met("double Count() const",FH_SCRIPT_PTR_OBJFIRST(F3Count),"The number of cells with a value.");
    met("string Info() const",FH_SCRIPT_PTR_OBJFIRST(F3Info),"A description: the grid, the levels and the range of the values.");
    met("Field3D@ Clamp(double low, double high) const",FH_SCRIPT_PTR_OBJFIRST(F3Clamp),"The values limited to a range.");
    met("Field3D@ Abs() const",FH_SCRIPT_PTR_OBJFIRST(F3Abs),"The absolute values.");
    met("Field3D@ Above(double threshold) const",FH_SCRIPT_PTR_OBJFIRST(F3Above),"1 where the value is at or above the threshold, else 0.");
    met("Field3D@ Mask(const Field3D &in mask) const",FH_SCRIPT_PTR_OBJFIRST(F3Mask),"The values where the mask is not 0, else none.");
    met("Field3D@ Fill(double value) const",FH_SCRIPT_PTR_OBJFIRST(F3Fill),"The cells without a value get a value.");
    met("Field3D@ Copy() const",FH_SCRIPT_PTR_OBJFIRST(F3Copy),"A copy.");
    met("Field3D@ opAdd(const Field3D &in) const",FH_SCRIPT_PTR_OBJFIRST(F3Add),nullptr);
    met("Field3D@ opSub(const Field3D &in) const",FH_SCRIPT_PTR_OBJFIRST(F3Sub),nullptr);
    met("Field3D@ opMul(const Field3D &in) const",FH_SCRIPT_PTR_OBJFIRST(F3Mul),nullptr);
    met("Field3D@ opDiv(const Field3D &in) const",FH_SCRIPT_PTR_OBJFIRST(F3Div),nullptr);
    met("Field3D@ opAdd(double) const",FH_SCRIPT_PTR_OBJFIRST(F3AddS),nullptr);
    met("Field3D@ opAdd_r(double) const",FH_SCRIPT_PTR_OBJFIRST(F3AddS),nullptr);
    met("Field3D@ opSub(double) const",FH_SCRIPT_PTR_OBJFIRST(F3SubS),nullptr);
    met("Field3D@ opSub_r(double) const",FH_SCRIPT_PTR_OBJFIRST(F3SubSR),nullptr);
    met("Field3D@ opMul(double) const",FH_SCRIPT_PTR_OBJFIRST(F3MulS),nullptr);
    met("Field3D@ opMul_r(double) const",FH_SCRIPT_PTR_OBJFIRST(F3MulS),nullptr);
    met("Field3D@ opDiv(double) const",FH_SCRIPT_PTR_OBJFIRST(F3DivS),nullptr);
    met("Field3D@ opNeg() const",FH_SCRIPT_PTR_OBJFIRST(F3Neg),nullptr);
    reg("Field3D@ Field3DCreate(const Map &in grid, const array<double> &in levels, double value = 0)",FH_SCRIPT_PTR_FUNCTION(F3Create),"A field on the grid of a map with levels at heights (m, going up), every cell set to a value.");
    reg("Field3D@ Field3DFromMaps(const array<Map@> &in maps, const array<double> &in levels)",FH_SCRIPT_PTR_FUNCTION(F3FromMaps),"A field from a map for every level (from the lowest) on the grid of the first; other maps are sampled at its cells.");
    reg("Field3D@ Field3DLoad(const string &in file, const string &in variable = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(F3Load),"A field from a file: NetCDF, HDF5 or Zarr (a variable with x, y and a vertical dimension; the first such variable when none is given) or a raster with a band per level (GeoTIFF, Cloud Optimized GeoTIFF). Options: time=<index> (of a variable with time), levels=<h0,h1,...> (the heights, when the file has none).");
    reg("array<string>@ Field3DVariables(const string &in file)",FH_SCRIPT_PTR_FUNCTION(F3Variables),"The variables of a NetCDF, HDF5 or Zarr file with their dimensions (or the bands and subdatasets of a raster).");
    reg("bool Field3DSave(const Field3D &in field, const string &in file)",FH_SCRIPT_PTR_FUNCTION(F3Save),"Saves a field: .nc as NetCDF (dimensions z, y, x), .tif as GeoTIFF with a band per level, a name with .cog or _cog as a Cloud Optimized GeoTIFF; the heights are kept.");
    reg("bool Field3DFormatAvailable(const string &in format)",FH_SCRIPT_PTR_FUNCTION(F3FormatAvailable),"Whether this build reads and writes a format: netcdf, hdf5, zarr, gtiff or cog (the formats depend on the GDAL the program was built with).");
    reg("Field3D@ Field3DVoxelize(const Map &in surface, const array<double> &in levels, double inside = 1, double outside = 0)",FH_SCRIPT_PTR_FUNCTION(F3Voxelize),"Voxels of a surface (an elevation, or elevation plus building heights): inside where the level (a height above sea level) is at or below the surface, outside above it.");
    reg("array<double>@ Field3DLevelsFor(const Map &in map, double step, double above = 0)",FH_SCRIPT_PTR_FUNCTION(F3LevelsFor),"Levels every step meters from the lowest to the highest value of a map (and above meters higher), for Field3DVoxelize.");
    reg("Field3D@ Field3DInterpolate(const Map &in grid, const array<double> &in levels, const array<double> &in x, const array<double> &in y, const array<double> &in z, const array<double> &in values, double power = 2, double max_distance = 0, double vertical_scale = 1, int nearest = 12)",FH_SCRIPT_PTR_FUNCTION(F3Idw),"Inverse distance interpolation of points in 3D to a field: the nearest points weighted by 1 / distance^power; vertical_scale > 1 makes vertical distances count more (layered data such as soundings and boreholes); max_distance > 0 leaves cells farther from any point empty.");
    reg("Field3D@ Field3DRegrid(const Field3D &in field, const array<double> &in levels)",FH_SCRIPT_PTR_FUNCTION(F3Regrid),"The field on other levels, linear between the old levels.");
    reg("Field3D@ Field3DResample(const Field3D &in field, const Map &in grid)",FH_SCRIPT_PTR_FUNCTION(F3Resample),"The field on the grid of a map (trilinear), in the same coordinate system.");
    reg("Field3D@ Field3DSmooth(const Field3D &in field, int radius = 1, int vertical_radius = 1)",FH_SCRIPT_PTR_FUNCTION(F3Smooth),"The mean within a box of cells around every cell.");
    reg("Field3D@ Field3DMagnitude(const Field3D &in u, const Field3D &in v)",FH_SCRIPT_PTR_FUNCTIONPR(F3Magnitude2,(const FHScriptField3D &,const FHScriptField3D &),FHScriptField3D *),"The length of vectors from their components (speed from u and v).");
    reg("Field3D@ Field3DMagnitude(const Field3D &in u, const Field3D &in v, const Field3D &in w)",FH_SCRIPT_PTR_FUNCTIONPR(F3Magnitude3,(const FHScriptField3D &,const FHScriptField3D &,const FHScriptField3D &),FHScriptField3D *),"The length of 3D vectors from their components.");
}
