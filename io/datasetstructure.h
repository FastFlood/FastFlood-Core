#ifndef DATASETSTRUCTURE_H
#define DATASETSTRUCTURE_H

/*
 * The inside of a data file as a tree, for the structure explorer of the interface and the tool DataStructure:
 * NetCDF, HDF5, GRIB, Zarr and the other multidimensional formats of GDAL as groups with their variables (arrays),
 * dimensions and attributes (with the range of the coordinates of each dimension); other rasters as their bands, and
 * the subdatasets; vector files as their layers and fields. Only the structure and the small coordinate variables are
 * read, not the data.
 */

#include <string>
#include <vector>
#include <memory>
#include <sstream>
#include <algorithm>
#include <cmath>
#include <functional>
#include "gdal_priv.h"
#include "ogrsf_frmts.h"

struct DSAttribute
{
    std::string name;
    std::string value;
};

struct DSDimension
{
    std::string name;
    unsigned long long size = 0;
    std::string type;                    // HORIZONTAL_X, HORIZONTAL_Y, TEMPORAL, VERTICAL, ...
    std::string range;                   // the first and last value of its coordinate variable, with the unit
};

struct DSNode
{
    std::string kind;                    // file, group, array, band, layer, subdataset
    std::string name;
    std::string full_name;               // the path inside the file (/group/var), or the name GDAL opens
    std::string type;                    // the data type (Float32, Int16, String, ...), the geometry type of a layer
    std::string unit;
    std::string nodata;
    std::string crs;                     // the name of the coordinate system
    std::vector<DSDimension> dims;       // of an array (in its order), of a group (its own)
    std::vector<DSAttribute> attributes; // also the fields of a layer (name: type)
    unsigned long long count = 0;        // the values of an array, the features of a layer
    std::vector<DSNode> children;
    std::string open_as;                 // what to give OpenFile to see it as a map (empty: not as a map)
};

namespace dsstruct_detail
{

inline std::string Trim(std::string s, size_t max = 400)
{
    if(s.size() > max) s = s.substr(0,max) + "...";
    return s;
}

inline std::string Num(double v)
{
    std::ostringstream o;
    o.precision(8);
    o << v;
    return o.str();
}

inline std::string AttrValue(const std::shared_ptr<GDALAttribute> & a)
{
    if(!a) return "";
    const GDALExtendedDataType & t = a->GetDataType();
    if(t.GetClass() == GEDTC_STRING)
    {
        const char * s = a->ReadAsString();
        return s? Trim(s) : std::string();
    }
    if(t.GetClass() == GEDTC_NUMERIC)
    {
        std::vector<double> v = a->ReadAsDoubleArray();
        std::string r;
        for(size_t i = 0; i < v.size() && i < 12; i++) r += (i? ", " : "") + Num(v[i]);
        if(v.size() > 12) r += ", ... (" + std::to_string(v.size()) + " values)";
        return r;
    }
    return "(compound)";
}

inline std::string TypeName(const GDALExtendedDataType & t)
{
    if(t.GetClass() == GEDTC_STRING) return "String";
    if(t.GetClass() == GEDTC_COMPOUND) return "Compound";
    return GDALGetDataTypeName(t.GetNumericDataType());
}

// the first and last value of a 1D coordinate variable (with its unit)
inline std::string Range(const std::shared_ptr<GDALMDArray> & v)
{
    if(!v || v->GetDimensionCount() != 1) return "";
    unsigned long long n = v->GetDimensions()[0]->GetSize();
    if(n == 0) return "";
    if(v->GetDataType().GetClass() != GEDTC_NUMERIC) return "";
    double a = 0.0, b = 0.0;
    GUInt64 s0[1] = {0}, s1[1] = {n - 1};
    size_t c[1] = {1};
    if(!v->Read(s0,c,nullptr,nullptr,GDALExtendedDataType::Create(GDT_Float64),&a)) return "";
    if(!v->Read(s1,c,nullptr,nullptr,GDALExtendedDataType::Create(GDT_Float64),&b)) return "";
    std::string unit = v->GetUnit();
    std::string r = Num(a) + " to " + Num(b);
    if(n > 1) r += ", step " + Num((b - a) / (double)(n - 1));
    if(!unit.empty()) r += " " + unit;
    return r;
}

inline std::vector<DSDimension> Dims(const std::vector<std::shared_ptr<GDALDimension>> & ds)
{
    std::vector<DSDimension> v;
    for(const auto & d : ds)
    {
        if(!d) continue;
        DSDimension x;
        x.name = d->GetName();
        x.size = d->GetSize();
        x.type = d->GetType();
        if(!d->GetDirection().empty()) x.type += (x.type.empty()? "" : " ") + d->GetDirection();
        x.range = Range(d->GetIndexingVariable());
        v.push_back(x);
    }
    return v;
}

inline DSNode Group(const std::shared_ptr<GDALGroup> & g, const std::string & path, const std::string & file, int depth)
{
    DSNode n;
    n.kind = "group";
    n.name = path == "/"? "/" : g->GetName();
    n.full_name = path;
    for(const auto & a : g->GetAttributes()) n.attributes.push_back({a->GetName(),AttrValue(a)});
    n.dims = Dims(g->GetDimensions());
    for(const std::string & an : g->GetMDArrayNames())
    {
        std::shared_ptr<GDALMDArray> a = g->OpenMDArray(an);
        if(!a) continue;
        DSNode c;
        c.kind = "array";
        c.name = an;
        c.full_name = a->GetFullName();
        c.type = TypeName(a->GetDataType());
        c.unit = a->GetUnit();
        bool has_nd = false;
        double nd = a->GetNoDataValueAsDouble(&has_nd);
        if(has_nd) c.nodata = Num(nd);
        std::shared_ptr<OGRSpatialReference> sr = a->GetSpatialRef();
        if(sr) c.crs = sr->GetName()? sr->GetName() : "";
        c.dims = Dims(a->GetDimensions());
        c.count = 1;
        for(const DSDimension & d : c.dims) c.count *= std::max<unsigned long long>(1,d.size);
        for(const auto & at : a->GetAttributes()) c.attributes.push_back({at->GetName(),AttrValue(at)});
        //(an array of two or more dimensions can be a map: GDAL opens it by its name inside the file)
        if(c.dims.size() >= 2)
        {
            c.open_as = c.full_name;
        }
        n.children.push_back(c);
    }
    if(depth < 16)
    {
        for(const std::string & gn : g->GetGroupNames())
        {
            std::shared_ptr<GDALGroup> sg = g->OpenGroup(gn);
            if(sg) n.children.push_back(Group(sg,(path == "/"? "/" : path + "/") + gn,file,depth + 1));
        }
    }
    return n;
}

}

// the tree of a file (error: why it could not be read)
inline DSNode DatasetStructure(const std::string & file, std::string & error)
{
    using namespace dsstruct_detail;
    DSNode root;
    root.kind = "file";
    root.name = file;
    root.full_name = file;
    //multidimensional: groups, arrays, dimensions
    GDALDataset * md = (GDALDataset *)(GDALOpenEx(file.c_str(),GDAL_OF_MULTIDIM_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    if(md != nullptr)
    {
        root.type = md->GetDriver()? md->GetDriver()->GetDescription() : "";
        std::shared_ptr<GDALGroup> g = md->GetRootGroup();
        if(g)
        {
            DSNode r = Group(g,"/",file,0);
            r.kind = "group";
            root.children.push_back(r);
        }
        GDALClose(md);
    }
    //classic: bands, subdatasets, layers
    std::vector<std::pair<std::string,std::string>> subs;
    GDALDataset * ds = (GDALDataset *)(GDALOpenEx(file.c_str(),GDAL_OF_RASTER | GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
    if(ds == nullptr && md == nullptr)
    {
        error = "GDAL can not read " + file + (CPLGetLastErrorMsg()[0]? std::string(": ") + CPLGetLastErrorMsg() : std::string());
        return root;
    }
    if(ds != nullptr)
    {
        if(root.type.empty() && ds->GetDriver()) root.type = ds->GetDriver()->GetDescription();
        CSLConstList md0 = ds->GetMetadata();
        for(CSLConstList p = md0; p && *p; p++)
        {
            std::string kv = *p;
            size_t e = kv.find('=');
            if(e != std::string::npos) root.attributes.push_back({kv.substr(0,e),Trim(kv.substr(e + 1))});
        }
        //subdatasets (NetCDF and HDF variables as GDAL opens them)
        CSLConstList sd = ds->GetMetadata("SUBDATASETS");
        for(CSLConstList p = sd; p && *p; p++)
        {
            std::string kv = *p;
            size_t e = kv.find('=');
            if(e == std::string::npos) continue;
            std::string k = kv.substr(0,e), v = kv.substr(e + 1);
            size_t u = k.rfind('_');
            if(u == std::string::npos) continue;
            std::string field = k.substr(u + 1);
            std::string idx = k.substr(0,u);
            auto it = std::find_if(subs.begin(),subs.end(),[&](const auto & x) { return x.first.rfind(idx + "|",0) == 0; });
            if(field == "NAME") subs.push_back({idx + "|" + v,""});
            else if(field == "DESC" && it != subs.end()) it->second = v;
        }
        for(const auto & s : subs)
        {
            DSNode c;
            c.kind = "subdataset";
            c.full_name = s.first.substr(s.first.find('|') + 1);
            c.open_as = c.full_name;
            c.name = s.second.empty()? c.full_name : s.second;
            root.children.push_back(c);
        }
        //bands (when there are no subdatasets)
        if(subs.empty() && ds->GetRasterCount() > 0)
        {
            const OGRSpatialReference * sr = ds->GetSpatialRef();
            for(int b = 1; b <= ds->GetRasterCount(); b++)
            {
                GDALRasterBand * rb = ds->GetRasterBand(b);
                DSNode c;
                c.kind = "band";
                c.name = "Band " + std::to_string(b) + (rb->GetDescription() && rb->GetDescription()[0]? std::string(": ") + rb->GetDescription() : std::string());
                c.full_name = std::to_string(b);
                c.type = GDALGetDataTypeName(rb->GetRasterDataType());
                c.unit = rb->GetUnitType()? rb->GetUnitType() : "";
                int has = 0;
                double nd = rb->GetNoDataValue(&has);
                if(has) c.nodata = Num(nd);
                if(sr && sr->GetName()) c.crs = sr->GetName();
                c.dims = {{"y",(unsigned long long)(ds->GetRasterYSize()),"HORIZONTAL_Y",""},{"x",(unsigned long long)(ds->GetRasterXSize()),"HORIZONTAL_X",""}};
                c.count = (unsigned long long)(ds->GetRasterXSize()) * ds->GetRasterYSize();
                GDALColorInterp ci = rb->GetColorInterpretation();
                if(ci != GCI_Undefined) c.attributes.push_back({"color",GDALGetColorInterpretationName(ci)});
                CSLConstList bm = rb->GetMetadata();
                for(CSLConstList p = bm; p && *p; p++)
                {
                    std::string kv = *p;
                    size_t e = kv.find('=');
                    if(e != std::string::npos) c.attributes.push_back({kv.substr(0,e),Trim(kv.substr(e + 1))});
                }
                c.open_as = file;
                root.children.push_back(c);
            }
        }
        //layers and their fields
        for(int i = 0; i < ds->GetLayerCount(); i++)
        {
            OGRLayer * l = ds->GetLayer(i);
            DSNode c;
            c.kind = "layer";
            c.name = l->GetName();
            c.full_name = l->GetName();
            c.type = OGRGeometryTypeToName(l->GetGeomType());
            c.count = (unsigned long long)(std::max<GIntBig>(0,l->GetFeatureCount(FALSE)));
            if(l->GetSpatialRef() && l->GetSpatialRef()->GetName()) c.crs = l->GetSpatialRef()->GetName();
            OGRFeatureDefn * fd = l->GetLayerDefn();
            for(int f = 0; f < fd->GetFieldCount(); f++) c.attributes.push_back({fd->GetFieldDefn(f)->GetNameRef(),OGRFieldDefn::GetFieldTypeName(fd->GetFieldDefn(f)->GetType())});
            c.open_as = file;
            root.children.push_back(c);
        }
        GDALClose(ds);
    }
    //(the arrays of the groups open as maps by their subdataset)
    std::function<void(DSNode &)> link = [&](DSNode & n)
    {
        if(n.kind == "array" && !n.open_as.empty())
        {
            std::string found;
            for(const auto & s : subs)
            {
                std::string sn = s.first.substr(s.first.find('|') + 1);
                auto ends = [&](const std::string & t) { return !t.empty() && sn.size() >= t.size() && sn.compare(sn.size() - t.size(),t.size(),t) == 0; };
                if(ends(":" + n.full_name) || ends(":/" + n.full_name) || ends(":" + n.name)) { found = sn; break; }
            }
            n.open_as = found;
        }
        for(DSNode & c : n.children) link(c);
    };
    for(DSNode & c : root.children) link(c);
    return root;
}

// the tree as indented text (the tool DataStructure, the console)
inline void DatasetStructureText(const DSNode & n, std::ostringstream & o, int depth = 0)
{
    std::string ind(depth * 2,' ');
    o << ind << n.kind << " " << n.name;
    if(!n.type.empty()) o << "  [" << n.type << "]";
    if(!n.dims.empty())
    {
        o << "  (";
        for(size_t i = 0; i < n.dims.size(); i++) o << (i? ", " : "") << n.dims[i].name << "=" << n.dims[i].size;
        o << ")";
    }
    if(!n.unit.empty()) o << "  " << n.unit;
    o << "\n";
    for(const DSDimension & d : n.dims) if(!d.range.empty()) o << ind << "    " << d.name << ": " << d.range << "\n";
    for(const DSAttribute & a : n.attributes) o << ind << "    @" << a.name << " = " << a.value << "\n";
    for(const DSNode & c : n.children) DatasetStructureText(c,o,depth + 1);
}

#endif
