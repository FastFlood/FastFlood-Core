// The Python module of FastHazard (fasthazard._core; python/, CMake option FH_PYTHON): maps and shapes as Python
// objects (maps share their values with numpy, shapes give GeoJSON), every tool of the program by its name, the data
// sources and catalogs to download data, and pictures of maps (fhpy_render.h). The Python package (python/fasthazard)
// makes this easy to use with numpy, matplotlib, rasterio and geopandas; this file is the stable part beneath it.

#include <pybind11/pybind11.h>
#include <pybind11/numpy.h>
#include <pybind11/stl.h>

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <atomic>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <stdexcept>
#include <cstdint>
#include <cstring>

#include "common/defines.h"
#include "io/iogdal.h"
#include "io/iogdalshape.h"
#include "io/datasetio.h"
#include "common/registry/toolregistry.h"
#include "common/registry/datacatalog.h"
#include "common/registry/clitools.h"
#include "common/globalffdataconstants.h"
#include "geospatial/map/algorithms.h"
#include "visualization/fhunicode.h"
#include "visualization/fhdatasources.h"
#include "visualization/fhopendata.h"
#include "util/session.h"
#include "app/fh/hazardmodels.h"
#include "fhpy_render.h"
#include "external/nanovg/stb_image_write.h"

namespace py = pybind11;

// the tools of the program (uiscripttools.cpp of the interface library)
void FHRegisterUITools();

namespace fhpy
{

// --- the objects -------------------------------------------------------------------------------------------------------

// a map (a raster of floats with its place and coordinate system)
struct PyMap
{
    Ref<GeoMapf> ref;
    explicit PyMap(GeoMapf * m) : ref(m) {}
    GeoMapf * M() const { return const_cast<GeoMapf *>(ref.Get()); }
};

// shapes (points, lines, polygons with attributes)
struct PyShapes
{
    Ref<ShapeFile> ref;
    explicit PyShapes(ShapeFile * s) : ref(s) {}
    ShapeFile * S() const { return const_cast<ShapeFile *>(ref.Get()); }
};

// other data of the tools: tables and texts
struct PyData
{
    std::shared_ptr<DataItem> item;
};

// --- helpers -----------------------------------------------------------------------------------------------------------

// a file in the temporary folder with a name nobody else uses
inline std::filesystem::path TempFile(const std::string & ext)
{
    static std::atomic<unsigned long long> n{0};
    std::error_code ec;
    std::filesystem::path d = std::filesystem::temp_directory_path(ec);
    std::ostringstream o;
    o << "fasthazard_" << std::hex << (unsigned long long)(reinterpret_cast<uintptr_t>(&n)) << "_" << n++ << ext;
    return d / o.str();
}

inline std::string ReadText(const std::filesystem::path & p)
{
    std::ifstream f(p,std::ios::binary);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

// a coordinate system as WKT from a text (EPSG:4326, 4326, WKT, PROJ); empty for none
inline std::string WktOf(const std::string & crs)
{
    if(crs.empty()) return std::string();
    std::string s = crs;
    if(s.find_first_not_of("0123456789") == std::string::npos) s = "EPSG:" + s;
    GeoProjection p = GeoProjection::FromUserInput(s);
    if(!p.IsValid() || p.IsGeneric())
    {
        throw py::value_error("Not a coordinate system: " + crs);
    }
    return p.GetWKT();
}

// the missing values of numpy (NaN) as the missing values of the program (the tools test for those)
inline void FixMissing(GeoMapf * m)
{
    float * d = m->data.data();
    size_t n = (size_t)(m->nrRows()) * (size_t)(m->nrCols());
    for(size_t i = 0; i < n; i++)
    {
        if(std::isnan(d[i]) && !pcr::isMV(d[i])) pcr::setMV(d[i]);
    }
}

inline std::shared_ptr<DataItem> ItemOf(const PyMap & m, const std::string & name)
{
    FixMissing(m.M());
    auto it = std::make_shared<TypedDataItem<GeoMapf>>(DataHolder<GeoMapf>(m.M()),"Map",DataKind::Raster);
    it->SetName(name);
    return it;
}

inline std::shared_ptr<DataItem> ItemOf(const PyShapes & s, const std::string & name)
{
    auto it = std::make_shared<TypedDataItem<ShapeFile>>(DataHolder<ShapeFile>(s.S()),"Shapes",DataKind::Vector);
    it->SetName(name);
    return it;
}

// a data item of a tool as a Python object
inline py::object ObjectOf(const std::shared_ptr<DataItem> & it)
{
    if(!it) return py::none();
    if(GeoMapf * m = it->As<GeoMapf>()) return py::cast(std::make_shared<PyMap>(m));
    if(ShapeFile * s = it->As<ShapeFile>()) return py::cast(std::make_shared<PyShapes>(s));
    auto d = std::make_shared<PyData>();
    d->item = it;
    return py::cast(d);
}

// saves a data item with its type (the format from the extension of the path, or a GDAL driver)
inline void SaveItem(const DataItem & it, const std::string & path, const std::string & driver)
{
    const DataTypeInfo * t = DataTypeRegistry::Get().Find(it.Type());
    if(t == nullptr || !t->save)
    {
        throw std::runtime_error("This data can not be saved");
    }
    bool ok = false;
    {
        py::gil_scoped_release nogil;
        ok = t->save(it,path,driver);
    }
    if(!ok)
    {
        throw std::runtime_error("Could not save " + path);
    }
}

// the area of a tuple (west, south, east, north)
inline BoundingBox BoxOf(const std::vector<double> & b)
{
    if(b.size() != 4 || !(b[2] > b[0]) || !(b[3] > b[1]))
    {
        throw py::value_error("An area is (west, south, east, north) with west < east and south < north");
    }
    return BoundingBox(b[0],b[2],b[1],b[3]);
}

// longitude and latitude to web mercator
inline void ToMercator(double lon, double lat, double & x, double & y)
{
    const double R = 6378137.0;
    lat = std::clamp(lat,-85.05112878,85.05112878);
    x = R * lon * M_PI/180.0;
    y = R * std::log(std::tan(M_PI/4.0 + lat * M_PI/360.0));
}

// --- maps --------------------------------------------------------------------------------------------------------------

inline std::shared_ptr<PyMap> MapFromArray(py::array arr, std::vector<double> t, const std::string & crs, py::object nodata)
{
    py::array_t<float,py::array::c_style | py::array::forcecast> a(arr);
    if(a.ndim() != 2)
    {
        throw py::value_error("A map is a 2D array (rows, columns)");
    }
    if(t.size() < 6)
    {
        throw py::value_error("The transform has 6 numbers: (cell width, 0, west, 0, -cell height, north), as rasterio");
    }
    if(t[1] != 0.0 || t[3] != 0.0)
    {
        throw py::value_error("Rotated transforms are not supported");
    }
    if(t[0] == 0.0 || t[4] == 0.0)
    {
        throw py::value_error("The cell size in the transform is 0");
    }
    size_t R = (size_t)(a.shape(0)), C = (size_t)(a.shape(1));
    if(R == 0 || C == 0)
    {
        throw py::value_error("The array is empty");
    }
    std::string wkt = WktOf(crs);
    MaskedRaster<float> raster(R,C,t[5],t[2],t[0],t[4]);
    bool has_nd = !nodata.is_none();
    float nd = has_nd? nodata.cast<float>() : 0.0f;
    const float * src = a.data();
    float * dst = raster.data();
    for(size_t i = 0; i < R * C; i++)
    {
        float v = src[i];
        if(std::isnan(v) || (has_nd && v == nd)) pcr::setMV(dst[i]);
        else dst[i] = v;
    }
    GeoMapf * m = new GeoMapf(std::move(raster),wkt,"",false);
    m->setprojectionstring(wkt);
    return std::make_shared<PyMap>(m);
}

inline std::shared_ptr<PyMap> ReadMap(const std::string & path, int band)
{
    GeoMapf * m = nullptr;
    std::string err;
    {
        py::gil_scoped_release nogil;
        try
        {
            m = readRaster(path,std::max(0,band - 1));
        }catch(std::exception & e)
        {
            err = e.what();
        }catch(...)
        {
            err = "unknown error";
        }
    }
    if(m == nullptr)
    {
        throw std::runtime_error("Could not read the map " + path + (err.empty()? std::string() : ": " + err));
    }
    return std::make_shared<PyMap>(m);
}

// --- shapes ------------------------------------------------------------------------------------------------------------

inline std::shared_ptr<PyShapes> ReadShapes(const std::string & path)
{
    ShapeFile * s = nullptr;
    {
        py::gil_scoped_release nogil;
        try
        {
            s = LoadVector(path);
        }catch(...)
        {
            s = nullptr;
        }
    }
    if(s == nullptr)
    {
        throw std::runtime_error("Could not read the shapes " + path);
    }
    return std::make_shared<PyShapes>(s);
}

inline std::string ShapesToGeoJson(const PyShapes & s)
{
    std::filesystem::path p = TempFile(".geojson");
    {
        py::gil_scoped_release nogil;
        SaveVector(s.S(),fhutf8::PathText(p),"GeoJSON");
    }
    std::string t = ReadText(p);
    std::error_code ec;
    std::filesystem::remove(p,ec);
    if(t.empty())
    {
        throw std::runtime_error("Could not convert the shapes to GeoJSON");
    }
    return t;
}

inline std::shared_ptr<PyShapes> ShapesFromGeoJson(const std::string & text)
{
    std::filesystem::path p = TempFile(".geojson");
    {
        std::ofstream f(p,std::ios::binary);
        f << text;
    }
    std::shared_ptr<PyShapes> s;
    try
    {
        s = ReadShapes(fhutf8::PathText(p));
    }catch(...)
    {
        std::error_code ec;
        std::filesystem::remove(p,ec);
        throw;
    }
    std::error_code ec;
    std::filesystem::remove(p,ec);
    return s;
}

// --- tools -------------------------------------------------------------------------------------------------------------

inline py::dict ParamDict(const ToolParam & p)
{
    py::dict d;
    d["name"] = p.name;
    d["label"] = p.Label();
    d["description"] = p.description;
    d["type"] = ParamTypeName(p.type);
    d["data_type"] = p.data_type;
    d["default"] = p.default_value;
    d["optional"] = p.optional || !p.default_value.empty() || p.type == ParamType::Bool;
    d["choices"] = p.choices;
    d["unit"] = p.unit;
    d["min"] = p.min;
    d["max"] = p.max;
    d["group"] = p.group;
    return d;
}

inline py::list Tools()
{
    py::list l;
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        py::dict d;
        d["id"] = t->id;
        d["name"] = t->name;
        d["category"] = t->category;
        d["description"] = t->description;
        d["keywords"] = t->keywords;
        d["origin"] = t->origin;
        py::list ps;
        for(const ToolParam & p : t->params) ps.append(ParamDict(p));
        d["params"] = ps;
        py::list os;
        for(const ToolOutputInfo & o : t->outputs)
        {
            py::dict od;
            od["name"] = o.name;
            od["data_type"] = o.data_type;
            od["description"] = o.description;
            os.append(od);
        }
        d["outputs"] = os;
        l.append(d);
    }
    return l;
}

// runs a tool with arguments by name; returns (outputs as [(name, object)], result text, log lines)
inline py::tuple RunTool(const std::string & id, py::dict kwargs)
{
    const ToolInfo * info = GetToolRegistry().Find(id);
    if(info == nullptr)
    {
        throw py::value_error("No tool " + id + " (see fasthazard.tools.list())");
    }
    ToolContext ctx;
    ctx.add_to_catalog = false;
    for(auto kv : kwargs)
    {
        std::string name = py::str(kv.first);
        py::handle v = kv.second;
        if(v.is_none()) continue;
        const ToolParam * p = info->Param(name);
        if(p == nullptr)
        {
            throw py::value_error("The tool " + id + " has no parameter " + name);
        }
        if(py::isinstance<PyMap>(v)) ctx.args.Set(name,ItemOf(v.cast<PyMap &>(),name));
        else if(py::isinstance<PyShapes>(v)) ctx.args.Set(name,ItemOf(v.cast<PyShapes &>(),name));
        else if(py::isinstance<PyData>(v)) ctx.args.Set(name,v.cast<PyData &>().item);
        else if(py::isinstance<py::bool_>(v)) ctx.args.Set(name,v.cast<bool>());
        else if(py::isinstance<py::int_>(v) || py::isinstance<py::float_>(v)) ctx.args.Set(name,v.cast<double>());
        else if(py::isinstance<py::str>(v)) ctx.args.Set(name,v.cast<std::string>());
        else if(p->type == ParamType::Region && py::isinstance<py::sequence>(v))
        {
            ctx.args.Set(name,BoxOf(v.cast<std::vector<double>>()));
        }else if(py::isinstance<py::sequence>(v))
        {
            //(a list of values as the text of the program: separated by ;)
            std::string s;
            for(py::handle x : v) s += (s.empty()? "" : ";") + std::string(py::str(x));
            ctx.args.Set(name,s);
        }else
        {
            ctx.args.Set(name,std::string(py::str(v)));
        }
    }
    bool ok = false;
    {
        py::gil_scoped_release nogil;
        ok = GetToolRegistry().Run(id,ctx);
    }
    if(!ok)
    {
        std::string log;
        for(const std::string & l : ctx.LogLines()) log += "\n  " + l;
        throw std::runtime_error(info->name + ": " + (ctx.error.empty()? std::string("failed") : ctx.error) + (log.empty()? std::string() : "\nLog:" + log));
    }
    py::list outs;
    for(const std::shared_ptr<DataItem> & o : ctx.Outputs())
    {
        outs.append(py::make_tuple(o->Name(),ObjectOf(o)));
    }
    return py::make_tuple(outs,ctx.result_text,ctx.LogLines());
}

// --- data sources ------------------------------------------------------------------------------------------------------

inline py::list DataSources()
{
    py::list l;
    for(const FHDataSource & d : FHDataSources())
    {
        py::dict x;
        x["id"] = d.id;
        x["title"] = d.title;
        x["category"] = d.category;
        x["unit"] = d.unit;
        x["description"] = d.description;
        x["bands"] = d.band_labels;
        l.append(x);
    }
    return l;
}

inline py::list Fetch(const std::string & id, std::vector<double> bounds, int pixels)
{
    const FHDataSource * d = FHFindDataSource(id);
    if(d == nullptr)
    {
        throw py::value_error("No data source " + id + " (see fasthazard.datasources())");
    }
    BoundingBox b = BoxOf(bounds);
    double x0, y0, x1, y1;
    ToMercator(b.GetMinX(),b.GetMinY(),x0,y0);
    ToMercator(b.GetMaxX(),b.GetMaxY(),x1,y1);
    std::vector<GeoMapf *> maps;
    std::string err;
    {
        py::gil_scoped_release nogil;
        maps = FHFetchDataSource(*d,BoundingBox(x0,x1,y0,y1),std::clamp(pixels,16,16384),err);
    }
    if(maps.empty())
    {
        throw std::runtime_error("No data of " + d->title + (err.empty()? std::string() : ": " + err));
    }
    py::list l;
    for(GeoMapf * m : maps) l.append(std::make_shared<PyMap>(m));
    return l;
}

inline py::list ReadCog(const std::string & url, std::vector<double> bounds, double res, int max_cells)
{
    BoundingBox b = BoxOf(bounds);
    std::vector<GeoMapf *> maps;
    std::string err;
    {
        py::gil_scoped_release nogil;
        maps = fhod::ReadCogArea(url,b,res,std::clamp(max_cells,16,65536),err);
    }
    if(maps.empty())
    {
        throw std::runtime_error(err.empty()? std::string("No data") : err);
    }
    py::list l;
    for(GeoMapf * m : maps) l.append(std::make_shared<PyMap>(m));
    return l;
}

inline py::dict ItemDict(const fhod::StacItem & it)
{
    py::dict d;
    d["key"] = it.key;
    d["catalog"] = it.catalog;
    d["collection"] = it.collection;
    d["id"] = it.id;
    d["datetime"] = it.datetime;
    d["cloud"] = it.cloud;
    d["bounds"] = std::vector<double>{it.bbox.GetMinX(),it.bbox.GetMinY(),it.bbox.GetMaxX(),it.bbox.GetMaxY()};
    py::list assets;
    for(const auto & a : fhod::Assets(it)) assets.append(py::make_tuple(a.first,a.second));
    d["assets"] = assets;
    return d;
}

inline fhod::StacItem ItemOfKey(const std::string & key)
{
    fhod::StacItem it;
    if(!fhod::ItemOf(key,it))
    {
        throw py::value_error("No item " + key + " (search for it first: stac_search)");
    }
    return it;
}

// --- pictures ----------------------------------------------------------------------------------------------------------

inline void PngWrite(void * ctx, void * data, int size)
{
    std::string * s = (std::string *)(ctx);
    s->append((const char *)(data),(size_t)(size));
}

inline py::array_t<unsigned char> RenderArray(py::list layers, py::dict opts)
{
    std::vector<RenderMap> maps;
    std::vector<RenderShapes> shapes;
    std::vector<py::object> keep;
    for(py::handle h : layers)
    {
        py::dict l = h.cast<py::dict>();
        py::object o = l["data"];
        keep.push_back(o);
        if(py::isinstance<PyMap>(o))
        {
            RenderMap m;
            m.map = o.cast<PyMap &>().M();
            if(l.contains("cmap") && !l["cmap"].is_none()) m.cmap = l["cmap"].cast<std::string>();
            if(l.contains("lut") && !l["lut"].is_none()) m.lut = l["lut"].cast<std::vector<std::array<float,4>>>();
            if(l.contains("vmin") && !l["vmin"].is_none()) m.vmin = l["vmin"].cast<double>();
            if(l.contains("vmax") && !l["vmax"].is_none()) m.vmax = l["vmax"].cast<double>();
            if(l.contains("opacity")) m.opacity = l["opacity"].cast<float>();
            if(l.contains("shade")) m.shade = l["shade"].cast<bool>();
            maps.push_back(m);
        }else if(py::isinstance<PyShapes>(o))
        {
            RenderShapes s;
            s.shapes = o.cast<PyShapes &>().S();
            if(l.contains("attribute") && !l["attribute"].is_none()) s.attribute = l["attribute"].cast<std::string>();
            if(l.contains("color") && !l["color"].is_none())
            {
                std::vector<float> c = l["color"].cast<std::vector<float>>();
                if(c.size() >= 3)
                {
                    s.has_color = true;
                    s.color = {c[0],c[1],c[2]};
                }
            }
            shapes.push_back(s);
        }else
        {
            throw py::type_error("A layer of a picture is a Map or Shapes");
        }
    }
    RenderOptions o;
    if(opts.contains("width")) o.width = opts["width"].cast<int>();
    if(opts.contains("height") && !opts["height"].is_none()) o.height = opts["height"].cast<int>();
    if(opts.contains("title") && !opts["title"].is_none()) o.title = opts["title"].cast<std::string>();
    if(opts.contains("label") && !opts["label"].is_none()) o.label = opts["label"].cast<std::string>();
    if(opts.contains("colorbar")) o.colorbar = opts["colorbar"].cast<bool>();
    if(opts.contains("crs") && !opts["crs"].is_none()) o.crs = WktOf(opts["crs"].cast<std::string>());
    if(opts.contains("font") && !opts["font"].is_none()) o.font = opts["font"].cast<std::string>();
    if(opts.contains("bounds") && !opts["bounds"].is_none())
    {
        std::vector<double> b = opts["bounds"].cast<std::vector<double>>();
        BoxOf(b);
        o.has_bounds = true;
        for(int i = 0; i < 4; i++) o.bounds[i] = b[(size_t)(i)];
    }
    if(opts.contains("relief") && !opts["relief"].is_none())
    {
        py::object r = opts["relief"];
        keep.push_back(r);
        o.relief = r.cast<PyMap &>().M();
    }
    Rendered img;
    {
        py::gil_scoped_release nogil;
        img = Render(maps,shapes,o);
    }
    if(!img.error.empty())
    {
        throw std::runtime_error(img.error);
    }
    py::array_t<unsigned char> a({(py::ssize_t)(img.h),(py::ssize_t)(img.w),(py::ssize_t)(4)});
    std::memcpy(a.mutable_data(),img.rgba.data(),img.rgba.size());
    return a;
}

inline py::bytes PngOf(py::array_t<unsigned char,py::array::c_style | py::array::forcecast> a)
{
    if(a.ndim() != 3 || (a.shape(2) != 3 && a.shape(2) != 4))
    {
        throw py::value_error("An image is an array (rows, columns, 3 or 4)");
    }
    std::string png;
    int w = (int)(a.shape(1)), h = (int)(a.shape(0)), n = (int)(a.shape(2));
    stbi_write_png_to_func(PngWrite,&png,w,h,n,a.data(),w * n);
    return py::bytes(png);
}

inline py::list Colormaps()
{
    py::list l;
    for(const FHGradientPreset & g : FHGradients()) l.append(g.name);
    return l;
}

// the folders of the program: the hazard model programs, the runs
inline void SetPrograms(const std::string & folder)
{
    GetCommandLineSettings().program_dir = folder;
}

inline void Init()
{
    static bool done = false;
    if(done) return;
    done = true;
    InitializeGDAL();
    RegisterDefaultDataTypes();
    FHRegisterUITools();
    RegisterHazardModelTools();
}

} // namespace fhpy

using namespace fhpy;

PYBIND11_MODULE(_core,m)
{
    m.doc() = "FastHazard: maps, shapes, tools, data sources and pictures (the C++ part of the package fasthazard)";
    Init();

    py::class_<PyMap,std::shared_ptr<PyMap>>(m,"Map",py::buffer_protocol(),"A map: a raster of numbers with its place (transform) and coordinate system. Missing values are NaN.")
        .def(py::init(&MapFromArray),py::arg("array"),py::arg("transform"),py::arg("crs") = "",py::arg("nodata") = py::none(),
             "A map from a 2D array, a transform as rasterio (cell width, 0, west, 0, -cell height, north) and a coordinate system (EPSG:4326, WKT, ...). NaN and nodata become missing values.")
        .def_buffer([](PyMap & p) -> py::buffer_info
        {
            GeoMapf * mm = p.M();
            return py::buffer_info(mm->data.data(),sizeof(float),py::format_descriptor<float>::format(),2,
                                   {(py::ssize_t)(mm->nrRows()),(py::ssize_t)(mm->nrCols())},
                                   {(py::ssize_t)(sizeof(float) * mm->nrCols()),(py::ssize_t)(sizeof(float))});
        })
        .def_property_readonly("array",[](py::object self)
        {
            PyMap & p = self.cast<PyMap &>();
            GeoMapf * mm = p.M();
            return py::array_t<float>({(py::ssize_t)(mm->nrRows()),(py::ssize_t)(mm->nrCols())},
                                      {(py::ssize_t)(sizeof(float) * mm->nrCols()),(py::ssize_t)(sizeof(float))},mm->data.data(),self);
        },"The values as a numpy array, shared with the map (no copy): changes go into the map. Missing values are NaN.")
        .def_property_readonly("rows",[](const PyMap & p){ return p.M()->nrRows(); })
        .def_property_readonly("cols",[](const PyMap & p){ return p.M()->nrCols(); })
        .def_property_readonly("shape",[](const PyMap & p){ return py::make_tuple(p.M()->nrRows(),p.M()->nrCols()); })
        .def_property_readonly("transform",[](const PyMap & p)
        {
            GeoMapf * mm = p.M();
            return py::make_tuple(mm->cellSizeX(),0.0,mm->west(),0.0,mm->cellSizeY(),mm->north());
        },"The transform as rasterio and affine: (cell width, 0, west, 0, -cell height, north)")
        .def_property_readonly("crs",[](const PyMap & p){ return p.M()->projectionstring(); },"The coordinate system (WKT; empty when unknown)")
        .def_property_readonly("epsg",[](const PyMap & p) -> py::object
        {
            GeoProjection g = p.M()->GetProjection();
            int e = (g.IsValid() && !g.IsGeneric())? g.GetEPSG() : 0;
            return e > 0? py::object(py::int_(e)) : py::object(py::none());
        })
        .def_property_readonly("bounds",[](const PyMap & p)
        {
            GeoMapf * mm = p.M();
            double x0 = mm->west(), x1 = mm->west() + mm->cellSizeX() * mm->nrCols();
            double y0 = mm->north(), y1 = mm->north() + mm->cellSizeY() * mm->nrRows();
            return py::make_tuple(std::min(x0,x1),std::min(y0,y1),std::max(x0,x1),std::max(y0,y1));
        },"(west, south, east, north) in the coordinate system of the map")
        .def("copy",[](const PyMap & p){ return std::make_shared<PyMap>(p.M()->GetCopy()); },"A copy of the map")
        .def("save",[](const PyMap & p, const std::string & path, const std::string & driver)
        {
            SaveItem(*ItemOf(p,"map"),path,driver);
        },py::arg("path"),py::arg("driver") = "","Saves the map (GeoTIFF, COG, ... from the extension, or a GDAL driver)")
        .def("__repr__",[](const PyMap & p)
        {
            GeoMapf * mm = p.M();
            std::ostringstream o;
            GeoProjection g = mm->GetProjection();
            int e = (g.IsValid() && !g.IsGeneric())? g.GetEPSG() : 0;
            o << "<fasthazard.Map " << mm->nrRows() << " x " << mm->nrCols() << ", cell " << std::fabs(mm->cellSizeX()) << (e > 0? ", EPSG:" + std::to_string(e) : std::string()) << ">";
            return o.str();
        });

    py::class_<PyShapes,std::shared_ptr<PyShapes>>(m,"Shapes","Shapes: points, lines or polygons with attributes, in a coordinate system")
        .def_property_readonly("crs",[](const PyShapes & s){ GeoProjection g = s.S()->GetProjection(); return (g.IsValid() && !g.IsGeneric())? g.GetWKT() : std::string(); })
        .def_property_readonly("bounds",[](const PyShapes & s)
        {
            BoundingBox b = s.S()->GetAndCalcBoundingBox();
            return py::make_tuple(b.GetMinX(),b.GetMinY(),b.GetMaxX(),b.GetMaxY());
        })
        .def_property_readonly("attributes",[](const PyShapes & s)
        {
            std::vector<std::string> a;
            if(s.S()->GetLayerCount() > 0)
            {
                ShapeLayer * l = s.S()->GetLayer(0);
                for(int i = 0; i < l->GetNumberOfAttributes(); i++) a.push_back(l->GetAttributeName(i));
            }
            return a;
        },"The names of the attributes")
        .def("__len__",[](const PyShapes & s)
        {
            size_t n = 0;
            for(int i = 0; i < s.S()->GetLayerCount(); i++) n += (size_t)(s.S()->GetLayer(i)->GetFeatureCount());
            return n;
        })
        .def("to_geojson",&ShapesToGeoJson,"The shapes as a GeoJSON text")
        .def("save",[](const PyShapes & s, const std::string & path, const std::string & driver)
        {
            SaveItem(*ItemOf(s,"shapes"),path,driver);
        },py::arg("path"),py::arg("driver") = "","Saves the shapes (GeoPackage, GeoJSON, Shapefile, ... from the extension, or a GDAL driver)")
        .def("__repr__",[](const PyShapes & s)
        {
            size_t n = 0;
            for(int i = 0; i < s.S()->GetLayerCount(); i++) n += (size_t)(s.S()->GetLayer(i)->GetFeatureCount());
            return "<fasthazard.Shapes " + std::to_string(n) + " features>";
        });

    py::class_<PyData,std::shared_ptr<PyData>>(m,"Data","Other data of the tools: a table or a text")
        .def_property_readonly("kind",[](const PyData & d){ return std::string(DataKindName(d.item->Kind())); })
        .def_property_readonly("name",[](const PyData & d){ return d.item->Name(); })
        .def("text",[](const PyData & d)
        {
            //(the table as CSV, the text as it is)
            std::filesystem::path p = TempFile(d.item->Kind() == DataKind::Table? ".csv" : ".txt");
            SaveItem(*d.item,fhutf8::PathText(p),"");
            std::string t = ReadText(p);
            std::error_code ec;
            std::filesystem::remove(p,ec);
            return t;
        },"The table as CSV, or the text")
        .def("save",[](const PyData & d, const std::string & path){ SaveItem(*d.item,path,""); });

    m.def("read_map",&ReadMap,py::arg("path"),py::arg("band") = 1,"Reads a raster file (GeoTIFF, COG, ... anything GDAL reads); band from 1");
    m.def("read_shapes",&ReadShapes,py::arg("path"),"Reads a vector file (GeoPackage, GeoJSON, Shapefile, ...)");
    m.def("shapes_from_geojson",&ShapesFromGeoJson,py::arg("text"),"Shapes from a GeoJSON text");
    m.def("tools",&Tools,"All tools: their ids, names, categories, descriptions, parameters and outputs");
    m.def("run_tool",&RunTool,py::arg("id"),py::arg("kwargs"),"Runs a tool: returns ([(name, output)], result text, log)");
    m.def("datasources",&DataSources,"The data sources of FastHazard (elevation, land use, soils, climate, ...)");
    m.def("fetch",&Fetch,py::arg("source"),py::arg("bounds"),py::arg("pixels") = 1024,"Maps of a data source for an area (west, south, east, north in longitude and latitude)");
    m.def("read_cog",&ReadCog,py::arg("url"),py::arg("bounds"),py::arg("resolution") = 0.0,py::arg("max_cells") = 4096,
          "The part of a cloud optimized GeoTIFF (an url) for an area (longitude, latitude): one map per band");
    m.def("stac_catalogs",[]()
    {
        py::list l;
        for(const fhod::StacCatalog & c : fhod::Catalogs()) l.append(py::make_tuple(c.id,c.title,c.note));
        return l;
    });
    m.def("stac_collections",[](const std::string & catalog)
    {
        std::string err;
        std::vector<std::pair<std::string,std::string>> c;
        {
            py::gil_scoped_release nogil;
            c = fhod::Collections(catalog,err);
        }
        if(c.empty() && !err.empty()) throw std::runtime_error(err);
        return c;
    },py::arg("catalog"));
    m.def("stac_search",[](const std::string & catalog, std::vector<std::string> collections, std::vector<double> bounds, const std::string & datetime, double max_cloud, int limit)
    {
        fhod::StacQuery q;
        q.catalog = catalog;
        q.collections = collections;
        q.area = BoxOf(bounds);
        q.datetime = datetime;
        q.max_cloud = max_cloud;
        q.limit = limit;
        std::string err;
        std::vector<fhod::StacItem> items;
        {
            py::gil_scoped_release nogil;
            items = fhod::Search(q,err);
        }
        if(items.empty() && !err.empty()) throw std::runtime_error(err);
        py::list l;
        for(const fhod::StacItem & it : items) l.append(ItemDict(it));
        return l;
    },py::arg("catalog"),py::arg("collections"),py::arg("bounds"),py::arg("datetime") = "",py::arg("max_cloud") = -1.0,py::arg("limit") = 50);
    m.def("stac_load",[](const std::string & key, const std::string & asset, std::vector<double> bounds, double res, int max_cells)
    {
        fhod::StacItem it = ItemOfKey(key);
        fhod::json assets = it.raw.value("assets",fhod::json::object());
        if(!assets.contains(asset)) throw py::value_error("The item has no asset " + asset);
        std::string err;
        std::string url = fhod::AssetUrl(it,assets[asset].value("href",""),err);
        if(url.empty()) throw std::runtime_error(err);
        return ReadCog(url,bounds,res,max_cells);
    },py::arg("key"),py::arg("asset"),py::arg("bounds"),py::arg("resolution") = 0.0,py::arg("max_cells") = 4096);
    m.def("download",[](const std::string & url, const std::string & folder)
    {
        std::string err, path;
        {
            py::gil_scoped_release nogil;
            path = fhod::Download(url,folder,err);
        }
        if(path.empty()) throw std::runtime_error(err);
        return path;
    },py::arg("url"),py::arg("folder") = "");
    m.def("login",[](const std::string & key)
    {
        GetSessionManager().UseKey(key);
        GetCommandLineSettings().key = key;
        return GetSessionManager().Current().signed_in;
    },py::arg("key"),"Uses a FastHazard key for the data and the hazard models");
    // the account (fasthazard/credentials.py): signing in with the user name and password, the session remembered in
    // the credential store of the system (the same as the program's: signed in there, signed in here), and what the
    // session is, without its secrets (no key or token ever goes back to Python)
    m.def("sign_in",[](const std::string & user, const std::string & password, bool remember)
    {
        std::string err;
        bool ok;
        {
            py::gil_scoped_release nogil;
            ok = GetSessionManager().SignIn(user,password,remember,err);
        }
        if(!ok) throw std::runtime_error(err.empty()? "Could not sign in" : err);
        GetCommandLineSettings().key = GetSessionManager().Key();
        return true;
    },py::arg("user"),py::arg("password"),py::arg("remember") = false);
    m.def("restore",[]()
    {
        std::string err;
        bool ok;
        {
            py::gil_scoped_release nogil;
            ok = GetSessionManager().Restore(err);
        }
        if(ok) GetCommandLineSettings().key = GetSessionManager().Key();
        return ok;
    },"Signs in with the session remembered on this computer (by the program or by login(remember=True))");
    m.def("has_remembered",[](){ return GetSessionManager().HasRemembered(); });
    m.def("sign_out",[](bool forget)
    {
        //(forget: also the remembered session, of the program too; else only this process)
        if(forget) GetSessionManager().SignOut();
        else GetSessionManager().UseKey("");
        GetCommandLineSettings().key.clear();
    },py::arg("forget") = false);
    m.def("session",[]()
    {
        UserSession u = GetSessionManager().Current();
        py::dict d;
        d["signed_in"] = u.signed_in;
        d["kind"] = !u.signed_in? "none" : (u.key_only? "key" : "account");
        d["user"] = u.key_only? std::string() : u.username;
        d["plan"] = u.plan;
        d["has_key"] = !u.cli_key.empty();
        d["remembered_where"] = GetSessionManager().RememberedWhere();
        return d;
    },"The session, without its secrets");
    m.def("set_programs",&SetPrograms,py::arg("folder"),"The folder with the programs of the hazard models (fastflood, fastslide, ...)");
    m.def("set_runs",[](const std::string & folder){ GetCommandLineSettings().run_dir = folder; },py::arg("folder"),"The folder in which the hazard models make a folder for every run");
    m.def("render",&RenderArray,py::arg("layers"),py::arg("options"),"A picture of maps and shapes as an RGBA array");
    m.def("png",&PngOf,py::arg("image"),"An RGB(A) array as PNG bytes");
    m.def("colormaps",&Colormaps,"The colour gradients of the program");
}
