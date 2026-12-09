#ifndef FHGISANALYSIS_H
#define FHGISANALYSIS_H

/*
 * The GIS tools (terrain, sun, streams, surfaces, imagery, networks, vector cleaning, series and decisions): every
 * tool is also a script function of the same name (with the maps of several bands as names in the data). Here also
 * script functions with arrays of maps, the flow network of LddInfNetwork, and the position of the sun.
 */

#include "fhsolartools.h"
#include "../geospatial/genericcrs.h"
#include "fhlandformtools.h"
#include "fhstreamtools.h"
#include "fhsurfacetools.h"
#include "fhimagerytools.h"
#include "fhnetworkanalysis.h"
#include "fhvectorcleantools.h"
#include "fhseriestools.h"
#include "fhimagefilters.h"
#include "fhremotesensing.h"
#include "fhhazardterrain.h"
#include "fhtables.h"
#include "fhpointtools.h"
#include "fhcnn.h"
#include "fh3dtools.h"
#include "fhnetworkimpact.h"
#include "fhpatchmatch.h"
#include "fhterraininpaint.h"
#include "../scripting/workingdirectory.h"
#include "../util/platform/pathutils.h"
#include "../io/iogdal.h"
#include "../scripting/extensions/scriptregistry.h"
#include "../external/angelscript/scriptarray.h"
#include "../scripting/extensions/scriptmap.h"
#include "fhscriptcall.h"

// (defined in fhgisanalysis.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterGisTools();

namespace fhgisapi
{

// the maps of an array: of handles (array<Map@>) or of maps (array<Map>, as LoadMapBandList gives)
inline std::vector<const GeoMapf *> Maps(const CScriptArray * a)
{
    std::vector<const GeoMapf *> v;
    if(a == nullptr) return v;
    bool handles = (a->GetElementTypeId() & asTYPEID_OBJHANDLE) != 0;
    for(asUINT i = 0; i < a->GetSize(); i++)
    {
        const GeoMapf * m = handles? *(GeoMapf * const *)(a->At(i)) : (const GeoMapf *)(a->At(i));
        v.push_back(m);
    }
    return v;
}

// --- bands of files and the multi-band image functions ---

inline CScriptArray * Array(const std::vector<GeoMapf *> & maps);

inline std::string ScriptPath(const std::string & f) { return PathUtils::isRelativePath(f)? GetWorkingDir() + f : f; }
inline int MapBandCountS(const std::string & file)
{
    GDALDataset * d = (GDALDataset *)(GDALOpen(ScriptPath(file).c_str(),GA_ReadOnly));
    if(d == nullptr) { ScriptSetException("Can not open " + file); return 0; }
    int n = d->GetRasterCount();
    GDALClose(d);
    return n;
}
// false (with a script exception) when bands of a file are too large to hold in memory: more than a quarter of it;
// then streaming in blocks is the way (MapStream, ToolStream, KernelStream)
inline bool FitsInMemory(const std::string & file, int bands)
{
    GDALDataset * d = (GDALDataset *)(GDALOpen(ScriptPath(file).c_str(),GA_ReadOnly));
    if(d == nullptr) return true;
    double bytes = (double)(d->GetRasterXSize()) * (double)(d->GetRasterYSize()) * 4.0 * std::max(1,bands);
    GDALClose(d);
    double ram = (double)(CPLGetUsablePhysicalRAM());
    if(ram > 0 && bytes > 0.25 * ram)
    {
        ScriptSetException(file + ": " + std::to_string((int)(bytes / 1e6)) + " MB for " + std::to_string(std::max(1,bands)) + " band(s) is more than a quarter of the memory (" + std::to_string((int)(ram / 1e6)) + " MB); process it in blocks with MapStream, ToolStream or KernelStream (for example KernelStream(\"out = (a - b) / (a + b)\", \"a=" + file + ":8; b=" + file + ":4\", \"ndvi.tif\"))");
        return false;
    }
    return true;
}
// a band of a file (1 is the first, as in GDAL)
inline GeoMapf * LoadMapBandS(const std::string & file, int band)
{
    if(!FitsInMemory(file,1)) return nullptr;
    int n = MapBandCountS(file);
    if(band < 1 || band > n) { ScriptSetException("The file " + file + " has bands 1 to " + std::to_string(n) + ", not " + std::to_string(band)); return nullptr; }
    GeoMapf * m = readRaster(ScriptPath(file),band - 1);
    if(m == nullptr) ScriptSetException("Can not read band " + std::to_string(band) + " of " + file);
    return m;
}
// a map written into a band of an existing file (with its rows and columns)
inline bool SaveMapBandS(const GeoMapf * m, const std::string & file, int band)
{
    GDALDataset * d = (GDALDataset *)(GDALOpen(ScriptPath(file).c_str(),GA_Update));
    if(d == nullptr) { ScriptSetException("Can not open " + file + " to write (it must exist; SaveMap makes a new file)"); return false; }
    bool ok = false;
    if(band < 1 || band > d->GetRasterCount()) ScriptSetException("The file " + file + " has bands 1 to " + std::to_string(d->GetRasterCount()));
    else if(d->GetRasterXSize() != m->nrCols() || d->GetRasterYSize() != m->nrRows()) ScriptSetException("The map needs the size of the file: " + std::to_string(d->GetRasterXSize()) + " x " + std::to_string(d->GetRasterYSize()));
    else
    {
        GDALRasterBand * b = d->GetRasterBand(band);
        int has = 0;
        double nd = b->GetNoDataValue(&has);
        std::vector<float> row(m->nrCols());
        ok = true;
        for(int r = 0; r < m->nrRows() && ok; r++)
        {
            for(int c = 0; c < m->nrCols(); c++) { float v = m->data[r][c]; row[c] = fhgis::IsMV(v)? (has? (float)(nd) : std::nanf("")) : v; }
            ok = b->RasterIO(GF_Write,0,r,m->nrCols(),1,row.data(),m->nrCols(),1,GDT_Float32,0,0) == CE_None;
        }
        if(!ok) ScriptSetException("Can not write band " + std::to_string(band) + " of " + file);
    }
    GDALClose(d);
    return ok;
}

// all bands of a file as array<Map> (bands[0] is band 1)
inline CScriptArray * LoadMapBandListS(const std::string & file)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    int n = MapBandCountS(file);
    if(n < 1 || !FitsInMemory(file,n)) return nullptr;
    asITypeInfo * ti = ctx->GetEngine()->GetTypeInfoByDecl("array<Map>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(n));
    for(int b = 0; b < n; b++)
    {
        GeoMapf * m = readRaster(ScriptPath(file),b);
        if(m == nullptr) { ScriptSetException("Can not read band " + std::to_string(b + 1) + " of " + file); a->Release(); return nullptr; }
        a->SetValue((asUINT)(b),m);
        delete m;
    }
    return a;
}
// maps (of the same rows and columns) as the bands of a new file
inline bool SaveMapBandsS(const CScriptArray * maps, const std::string & file)
{
    std::vector<const GeoMapf *> m = Maps(maps);
    if(m.empty()) { ScriptSetException("No maps to save"); return false; }
    for(const GeoMapf * x : m) if(x == nullptr || !fhgis::SameGrid(x,m[0])) { ScriptSetException("The bands need the same rows and columns"); return false; }
    std::string path = ScriptPath(file);
    GDALDriver * drv = GetGDALDriverManager()->GetDriverByName("GTiff");
    GDALDataset * d = drv == nullptr? nullptr : drv->Create(path.c_str(),m[0]->nrCols(),m[0]->nrRows(),(int)(m.size()),GDT_Float32,nullptr);
    if(d == nullptr) { ScriptSetException("Can not make " + file); return false; }
    double gt[6] = {m[0]->data.west(),m[0]->data.cell_size(),0.0,m[0]->data.north(),0.0,m[0]->data.cell_sizeY()};
    d->SetGeoTransform(gt);
    std::string prj = m[0]->projectionstring();
    if(!IsGenericCRSName(prj)) d->SetProjection(prj.c_str());
    bool ok = true;
    std::vector<float> row(m[0]->nrCols());
    for(size_t b = 0; b < m.size() && ok; b++)
    {
        GDALRasterBand * rb = d->GetRasterBand((int)(b) + 1);
        rb->SetNoDataValue(-9999.0);
        for(int r = 0; r < m[b]->nrRows() && ok; r++)
        {
            for(int c = 0; c < m[b]->nrCols(); c++) { float v = m[b]->data[r][c]; row[c] = fhgis::IsMV(v)? -9999.0f : v; }
            ok = rb->RasterIO(GF_Write,0,r,m[b]->nrCols(),1,row.data(),m[b]->nrCols(),1,GDT_Float32,0,0) == CE_None;
        }
    }
    GDALClose(d);
    if(!ok) ScriptSetException("Can not write " + file);
    return ok;
}
// map[band]: a band of the file the map was read from (file names as values: s2.tif[8] is band 8 of s2.tif, 1 is the
// first band); assigned to (s2.tif[8] = ...), it writes that band of the file
inline GeoMapf * MapBandOfFileS(GeoMapf * self, int band)
{
    AS_Map * am = dynamic_cast<AS_Map *>(self);
    std::string path = am == nullptr? std::string() : (!am->AS_BandFilePath.empty()? am->AS_BandFilePath : am->AS_FileName);
    if(path.empty() && self != nullptr) path = self->m_FileName;   //(LoadMap keeps the file a map was read from)
    if(path.empty())
    {
        ScriptSetException("map[band] needs a map read from a file: a file name (s2.tif[8]) or a map of LoadMap (s2 = LoadMap(file); s2[8]); for other maps LoadMapBand(file, band)");
        return nullptr;
    }
    GeoMapf * b = LoadMapBandS(path,band);
    if(b == nullptr) return nullptr;
    AS_Map * out = new AS_Map();
    out->Assign(*b);
    delete b;
    out->AS_FileName = path;
    out->AS_writeonassign = true;
    out->AS_writefunc = [band](GeoMapf * m, std::string p)
    {
        if(m == nullptr || !SaveMapBandS(m,p,band)) throw std::runtime_error("Can not write band " + std::to_string(band) + " of " + p);
    };
    return out;
}

inline std::vector<fhfilt::Grid> BandGrids(const CScriptArray * a)
{
    std::vector<fhfilt::Grid> g;
    std::vector<const GeoMapf *> m = Maps(a);
    if(m.empty()) { ScriptSetException("No bands"); return g; }
    for(const GeoMapf * x : m)
    {
        if(x == nullptr || !fhgis::SameGrid(x,m[0])) { ScriptSetException("The bands need the same rows and columns"); g.clear(); return g; }
        g.push_back(fhfilt::FromMap(x));
    }
    return g;
}
inline const GeoMapf * FirstMap(const CScriptArray * a) { std::vector<const GeoMapf *> m = Maps(a); return m.empty()? nullptr : m[0]; }

// spectral indices of bands (array, in the order of the sensor)
inline CScriptArray * SpectralIndicesS(const CScriptArray * bands, const std::string & indices, const std::string & sensor, const std::string & positions)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty()) return nullptr;
    fhrs::Sensor s;
    std::string err;
    if(!fhrs::SensorOf(sensor,s,err) || !fhrs::ApplyBandText(positions,s,err)) { ScriptSetException(err); return nullptr; }
    std::vector<fhfilt::Grid> out;
    if(!fhrs::ComputeIndices(fhfilt::Ptrs(g),s,fhrs::ListOf(indices),out,err)) { ScriptSetException(err); return nullptr; }
    std::vector<GeoMapf *> m;
    for(auto & x : out) m.push_back(fhfilt::ToMap(x,FirstMap(bands)));
    return Array(m);
}
// statistics of a series of maps with their dates (YYYY-MM-DD); options: at=, from=, to= (anomaly)
inline CScriptArray * TimeSeriesMS(const CScriptArray * maps, const CScriptArray * masks, const CScriptArray * dates, const std::string & method, const std::string & options)
{
    std::vector<fhfilt::Grid> g = BandGrids(maps);
    if(g.empty()) return nullptr;
    std::vector<fhfilt::Grid> gm;
    if(masks != nullptr && masks->GetSize() > 0) { gm = BandGrids(masks); if(gm.size() != g.size()) { ScriptSetException("A mask for every map is needed"); return nullptr; } }
    std::vector<std::string> d;
    for(asUINT i = 0; dates && i < dates->GetSize(); i++) d.push_back(*(const std::string *)(dates->At(i)));
    std::string dl;
    for(const std::string & x : d) dl += (dl.empty()? "" : ",") + x;
    std::vector<double> t;
    std::string err;
    if(!fhrs::DatesOf(std::vector<std::string>(g.size(),""),dl,t,err)) { ScriptSetException(err); return nullptr; }
    ToolArgs a;
    ScriptParseToolArgs(options,a);
    fhrs::SeriesSpec sp;
    sp.method = method;
    sp.at = fhrs::OptDate(a.GetText("at","")); sp.from = fhrs::OptDate(a.GetText("from","")); sp.to = fhrs::OptDate(a.GetText("to",""));
    std::vector<fhfilt::Grid> out;
    if(!fhrs::SeriesOfCells(fhfilt::Ptrs(g),fhfilt::Ptrs(gm),t,sp,out,err)) { ScriptSetException(err); return nullptr; }
    std::vector<GeoMapf *> m;
    for(auto & x : out) m.push_back(fhfilt::ToMap(x,FirstMap(maps)));
    return Array(m);
}
inline CScriptArray * TimeSeriesS(const CScriptArray * maps, const CScriptArray * dates, const std::string & method, const std::string & options) { return TimeSeriesMS(maps,nullptr,dates,method,options); }
// a tool that writes a file (files of any size, streamed): the arguments as name=value; the file written
inline std::string RunFileTool(const std::string & id, const std::string & args)
{
    const ToolInfo * t = GetToolRegistry().Find(id);
    if(t == nullptr) { ScriptSetException("No tool " + id); return ""; }
    ToolContext ctx;
    ctx.add_to_catalog = false;
    ScriptParseToolArgs(args,ctx.args);
    t->ApplyDefaults(ctx.args);
    if(!t->Run(ctx)) { ScriptSetException(id + ": " + ctx.error); return ""; }
    return ctx.result_text;
}
inline std::string SpectralIndicesStreamS(const std::string & file, const std::string & indices, const std::string & sensor, const std::string & output, const std::string & options)
{
    return RunFileTool("SpectralIndices","file=" + ScriptPath(file) + ";indices=" + indices + ";sensor=" + sensor + ";output=" + ScriptPath(output) + (options.empty()? "" : ";" + options));
}
inline std::string TimeSeriesStreamS(const std::string & files, const std::string & method, const std::string & output, const std::string & options)
{
    std::string list;
    for(const std::string & f : fhstream::Split(files,';')) list += (list.empty()? "" : ";") + ScriptPath(f);
    //(the files of the options in the working folder too: masks and folder)
    ToolArgs o;
    ScriptParseToolArgs(options,o);
    std::string a = "method=" + method + ";output=" + ScriptPath(output);
    for(const char * k : {"dates","at","from","to","block","pattern"}) if(o.Has(k)) a += std::string(";") + k + "=" + o.GetText(k,"");
    if(o.Has("folder")) a += ";folder=" + ScriptPath(o.GetText("folder",""));
    std::string masks;
    for(const std::string & f : fhstream::Split(o.GetText("masks",""),';')) masks += (masks.empty()? "" : ";") + ScriptPath(f);
    //(lists last: a list continues over the ; separators)
    if(!masks.empty()) a += ";masks=" + masks;
    return RunFileTool("TimeSeries",a + ";files=" + list);
}
inline CScriptArray * DenoiseNLMeansS(const CScriptArray * bands, double h, int patch, int search)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty()) return nullptr;
    std::vector<fhfilt::Grid> o = fhfilt::NonLocalMeans(fhfilt::Ptrs(g),h,patch,search);
    std::vector<GeoMapf *> out;
    for(auto & x : o) out.push_back(fhfilt::ToMap(x,FirstMap(bands)));
    CScriptArray * a = Array(out);
    return a;
}
inline GeoMapf * SuperpixelsSLICS(const CScriptArray * bands, int segments, double compactness)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty()) return nullptr;
    return fhfilt::LabelMap(fhfilt::SLIC(fhfilt::Ptrs(g),segments,compactness,10),FirstMap(bands));
}
inline GeoMapf * GraphSegmentationS(const CScriptArray * bands, double scale, int min_size)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty()) return nullptr;
    return fhfilt::LabelMap(fhfilt::GraphSegments(fhfilt::Ptrs(g),scale,min_size),FirstMap(bands));
}
inline GeoMapf * FloodFillS(const CScriptArray * bands, ShapeFile * seeds, double tolerance, bool floating)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty() || seeds == nullptr) return nullptr;
    const GeoMapf * m0 = FirstMap(bands);
    bool w = false;
    ShapeFile * s2 = fhgis::LikeMap(seeds,m0,w);
    std::vector<std::pair<int,int>> sd;
    for(auto & p : fhgis::FeaturePoints(s2)) { int r, c; if(fhgis::CellOf(m0,p.first,p.second,r,c)) sd.push_back({r,c}); else sd.push_back({-1,-1}); }
    fhgis::Free(s2,w);
    return fhfilt::LabelMap(fhfilt::FloodFill(fhfilt::Ptrs(g),sd,tolerance,floating,true),m0);
}
inline CScriptArray * SAMResult(const CScriptArray * bands, const std::vector<std::vector<double>> & refs, const std::vector<int> & codes, double max_angle)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty()) return nullptr;
    std::vector<int> cls;
    fhfilt::Grid ang;
    fhfilt::SpectralAngle(fhfilt::Ptrs(g),refs,max_angle,cls,ang);
    for(int & c : cls) if(c > 0) c = codes[(size_t)(c - 1)];
    std::vector<GeoMapf *> out = {fhfilt::LabelMap(cls,FirstMap(bands)),fhfilt::ToMap(ang,FirstMap(bands))};
    CScriptArray * a = Array(out);
    return a;
}
inline CScriptArray * SpectralAngleMapperTS(const CScriptArray * bands, const GeoMapf * training, double max_angle)
{
    std::vector<fhfilt::Grid> g = BandGrids(bands);
    if(g.empty()) return nullptr;
    if(!fhgis::SameGrid(training,FirstMap(bands))) { ScriptSetException("The training map needs the rows and columns of the bands"); return nullptr; }
    std::map<int,std::pair<std::vector<double>,double>> sums;
    for(int r = 0; r < g[0].h; r++) for(int c = 0; c < g[0].w; c++)
    {
        float x = training->data[r][c];
        if(fhgis::IsMV(x) || x <= 0) continue;
        bool ok = true;
        for(auto & b : g) if(std::isnan(b.At(r,c))) ok = false;
        if(!ok) continue;
        auto & s = sums[(int)(std::lround(x))];
        if(s.first.empty()) s.first.assign(g.size(),0.0);
        for(size_t q = 0; q < g.size(); q++) s.first[q] += g[q].At(r,c);
        s.second += 1;
    }
    std::vector<std::vector<double>> refs;
    std::vector<int> codes;
    for(auto & kv : sums) { std::vector<double> v = kv.second.first; for(double & x : v) x /= kv.second.second; refs.push_back(v); codes.push_back(kv.first); }
    if(refs.empty()) { ScriptSetException("No training cells"); return nullptr; }
    return SAMResult(bands,refs,codes,max_angle);
}
inline CScriptArray * SpectralAngleMapperSS(const CScriptArray * bands, const std::string & spectra, double max_angle)
{
    std::vector<std::vector<double>> refs;
    std::vector<int> codes;
    std::stringstream ss(spectra);
    std::string part;
    size_t nb = Maps(bands).size();
    while(std::getline(ss,part,';')) { std::vector<double> v = fhgis::Numbers(part); if(v.empty()) continue; if(v.size() != nb) { ScriptSetException("A spectrum needs a value per band"); return nullptr; } refs.push_back(v); codes.push_back((int)(refs.size())); }
    if(refs.empty()) { ScriptSetException("No spectra"); return nullptr; }
    return SAMResult(bands,refs,codes,max_angle);
}

// an array of maps for the script (every map with one reference, held by the array)
inline CScriptArray * Array(const std::vector<GeoMapf *> & maps)
{
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    asITypeInfo * ti = ctx->GetEngine()->GetTypeInfoByDecl("array<Map@>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(maps.size()));
    for(size_t i = 0; i < maps.size(); i++)
    {
        maps[i]->incRef();
        *(GeoMapf **)(a->At((asUINT)(i))) = maps[i];
    }
    return a;
}

// runs a tool with the maps of an array as the names of temporary data in a text parameter, and other arguments;
// returns copies of the output maps (the caller owns them)
inline std::vector<GeoMapf *> RunWithMaps(const std::string & id, const std::string & param, const std::vector<const GeoMapf *> & maps, const std::string & args, std::map<std::string,const GeoMapf *> extra = {})
{
    const ToolInfo * t = GetToolRegistry().Find(id);
    if(t == nullptr) { ScriptSetException("No tool " + id); return {}; }
    static std::atomic<int> counter{0};
    std::vector<std::string> names;
    std::string list;
    for(const GeoMapf * m : maps)
    {
        if(m == nullptr) { ScriptSetException(id + ": a map in the array is null"); return {}; }
        std::string n = "__fhgis_" + std::to_string(counter++);
        GetDataCatalog().Set<GeoMapf>(m->GetCopy(),n,"");
        names.push_back(n);
        list += (list.empty()? "" : ",") + n;
    }
    ToolContext ctx;
    ctx.add_to_catalog = false;
    ScriptParseToolArgs(args,ctx.args);
    ctx.args.Set(param,std::any(list));
    for(auto & kv : extra) ctx.args.Set(kv.first,std::any(const_cast<GeoMapf *>(kv.second)));
    t->ApplyDefaults(ctx.args);
    bool ok = t->Run(ctx);
    for(const std::string & n : names) GetDataCatalog().Remove(n);
    if(!ok) { ScriptSetException(id + ": " + ctx.error); return {}; }
    std::vector<GeoMapf *> out;
    for(auto & o : ctx.Outputs()) if(GeoMapf * m = o->As<GeoMapf>()) out.push_back(m->GetCopy());
    return out;
}

inline GeoMapf * First(std::vector<GeoMapf *> v)
{
    if(v.empty()) return nullptr;
    for(size_t i = 1; i < v.size(); i++) delete v[i];
    return v[0];
}

inline GeoMapf * SeriesStatisticsS(const CScriptArray * maps, const std::string & method, const std::string & options)
{
    return First(RunWithMaps("SeriesStatistics","maps",Maps(maps),"method=" + method + (options.empty()? "" : ";" + options)));
}
inline GeoMapf * KMeansClustersS(const CScriptArray * bands, int classes, const std::string & options)
{
    return First(RunWithMaps("KMeansClusters","bands",Maps(bands),"classes=" + std::to_string(classes) + (options.empty()? "" : ";" + options)));
}
inline CScriptArray * PrincipalComponentsS(const CScriptArray * bands, int n, const std::string & options)
{
    std::vector<GeoMapf *> v = RunWithMaps("PrincipalComponents","bands",Maps(bands),"components=" + std::to_string(n) + (options.empty()? "" : ";" + options));
    return Array(v);
}
inline GeoMapf * MaximumLikelihoodS(const CScriptArray * bands, const GeoMapf * training)
{
    return First(RunWithMaps("MaximumLikelihood","bands",Maps(bands),"",{{"training",training}}));
}
inline GeoMapf * SegmentationS(const CScriptArray * bands, double threshold, int min_size)
{
    return First(RunWithMaps("Segmentation","bands",Maps(bands),"threshold=" + std::to_string(threshold) + ";min_size=" + std::to_string(min_size)));
}
inline GeoMapf * MultiCriteriaS(const CScriptArray * maps, const std::string & weights, const std::string & options)
{
    //(the weights are given or, with / or ; in them, pairwise comparisons)
    std::string w = weights.find(';') != std::string::npos? "comparisons=" + weights : "weights=" + weights;
    std::vector<const GeoMapf *> m = Maps(maps);
    return First(RunWithMaps("MultiCriteria","maps",m,(weights.empty()? std::string() : w) + (options.empty()? "" : ";" + options)));
}

// the 4 fraction network of LddInfNetwork
inline bool NetOf(const CScriptArray * net, fhflow::Network & n)
{
    std::vector<const GeoMapf *> f = Maps(net);
    if(f.size() != 4) { ScriptSetException("The network needs the 4 maps of LddInfNetwork"); return false; }
    for(auto * m : f) if(m == nullptr || !fhgis::SameGrid(m,f[0])) { ScriptSetException("The maps of the network need the same rows and columns"); return false; }
    n = fhflow::FromFractions(f[0],f[1],f[2],f[3]);
    return true;
}
inline GeoMapf * FlowStatisticS(const CScriptArray * net, const GeoMapf * material, const std::string & statistic)
{
    fhflow::Network n;
    if(!NetOf(net,n)) return nullptr;
    if(!fhgis::SameGrid(material,*(GeoMapf * const *)(net->At(0)))) { ScriptSetException("The material needs the rows and columns of the network"); return nullptr; }
    return fhflow::ToMap(n,material,fhflow::Accumulate(n,fhflow::Values(material),statistic));
}
inline CScriptArray * CatchmentsNetworkS(const CScriptArray * net, const GeoMapf * outlets)
{
    fhflow::Network n;
    if(!NetOf(net,n)) return nullptr;
    if(!fhgis::SameGrid(outlets,*(GeoMapf * const *)(net->At(0)))) { ScriptSetException("The outlets need the rows and columns of the network"); return nullptr; }
    std::vector<int> target(n.N(),0);
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++) { float v = outlets->data[r][c]; if(!fhgis::IsMV(v) && v > 0) target[(size_t)(n.Index(r,c))] = (int)(v); }
    std::vector<double> share;
    std::vector<int> label;
    fhflow::Shares(n,target,share,label);
    for(size_t i = 0; i < n.N(); i++) if(share[i] < 0.5) label[i] = 0;
    return Array({fhflow::ToMapI(n,outlets,label),fhflow::ToMap(n,outlets,share)});
}
inline GeoMapf * DownstreamDistanceS(const CScriptArray * net, const GeoMapf * targets)
{
    fhflow::Network n;
    if(!NetOf(net,n)) return nullptr;
    std::vector<char> t(n.N(),0);
    for(int r = 0; r < n.R; r++) for(int c = 0; c < n.C; c++) { float v = targets->data[r][c]; t[(size_t)(n.Index(r,c))] = !fhgis::IsMV(v) && v != 0.0f; }
    std::vector<double> d, v;
    fhflow::Downstream(n,t,{},d,v);
    return fhflow::ToMap(n,targets,d);
}

} // namespace fhgisapi

// map[band] of a map of a file (s2.tif[8] - s2.tif[4]; s2.tif[8] = ... writes the band); map[r, c] stays the value
// of a cell
inline void FHRegisterMapBandIndex(asIScriptEngine * engine)
{
    int r = engine->RegisterObjectMethod("Map","Map@+ opIndex(int band)",FH_SCRIPT_OBJFIRST(fhgisapi::MapBandOfFileS));
    assert(r >= 0);
    (void)(r);
}

template<typename REG>
inline void FHRegisterGisScripting(const REG & reg)
{
    using namespace fhgisapi;
    reg("Map@+ SeriesStatistics(const array<Map@> &in maps, const string &in method = \"average\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(SeriesStatisticsS),"Statistics/Series","A statistic per cell over a series of maps (as the tool SeriesStatistics): average, median, minimum, maximum, range, stddev, variance, sum, count, slope, offset, r2, count_above, first_above, min_index, max_index, quantile, gdd; options x=2000,2001,..., threshold, upper, quantile.");
    reg("Map@+ KMeansClusters(const array<Map@> &in bands, int classes = 5, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(KMeansClustersS),"Imagery","Unsupervised classes of bands (k-means); options iterations, sample, seed, standardize.");
    reg("array<Map@>@ PrincipalComponents(const array<Map@> &in bands, int components = 3, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(PrincipalComponentsS),"Imagery","The principal components of bands; options standardize=false for the covariances.");
    reg("Map@+ MaximumLikelihood(const array<Map@> &in bands, const Map &in training)",FH_SCRIPT_PTR_FUNCTION(MaximumLikelihoodS),"Imagery","Supervised classes of bands from a training map (class codes > 0).");
    reg("Map@+ Segmentation(const array<Map@> &in bands, double threshold = 0.1, int min_size = 5)",FH_SCRIPT_PTR_FUNCTION(SegmentationS),"Imagery","Objects of similar neighbouring cells (region growing).");
    reg("Map@+ MultiCriteria(const array<Map@> &in criteria, const string &in weights = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(MultiCriteriaS),"Statistics/Series","Weighted overlay of criteria: weights 0.5,0.3,0.2 or pairwise comparisons \"1,3,5; 1/3,1,2; 1/5,1/2,1\" (AHP); options invert=, scaling=minmax|none, aggregation=weighted_sum|weighted_product.");
    reg("Map@+ FlowStatistic(const array<Map@> &in network, const Map &in material, const string &in statistic = \"sum\")",FH_SCRIPT_PTR_FUNCTION(FlowStatisticS),"Hydrology","Accumulates a material over the flow network of LddInfNetwork: sum, maximum, minimum or average of the cells upstream (the network is sorted in levels, every level in parallel).");
    reg("array<Map@>@ CatchmentsNetwork(const array<Map@> &in network, const Map &in outlets)",FH_SCRIPT_PTR_FUNCTION(CatchmentsNetworkS),"Hydrology","The catchments of outlets (a map of ids > 0) over the flow network of LddInfNetwork: [catchment ids, share of the water that reaches an outlet].");
    reg("Map@+ DownstreamDistance(const array<Map@> &in network, const Map &in targets)",FH_SCRIPT_PTR_FUNCTION(DownstreamDistanceS),"Hydrology","The distance (m) along the flow network of LddInfNetwork to the target cells (a value other than 0), averaged over the directions.");
    reg("int MapBandCount(const string &in file)",FH_SCRIPT_PTR_FUNCTION(MapBandCountS),"Data/Files","The number of bands of a raster file.");
    reg("Map@+ LoadMapBand(const string &in file, int band)",FH_SCRIPT_PTR_FUNCTION(LoadMapBandS),"Data/Files","One band of a raster file (1 is the first band, as in GDAL); with file names as values also s2.tif[8]. All bands at once: LoadMapBandList(file) gives an array; bands[0] is band 1, and bands[7][r, c] the value of band 8 at a row and column.");
    reg("bool SaveMapBand(const Map &in map, const string &in file, int band)",FH_SCRIPT_PTR_FUNCTION(SaveMapBandS),"Data/Files","Writes a map into one band (1 is the first) of an existing raster file of the same size; the other bands stay as they are. SaveMapBands(array of maps, file) writes a new file with a band per map.");
    reg("array<Map>@ LoadMapBandList(const string &in file)",FH_SCRIPT_PTR_FUNCTION(LoadMapBandListS),"Data/Files","All bands of a raster file as an array of maps: bands[0] is band 1, bands[7][r, c] the value of band 8 at a row and column.");
    reg("array<Map@>@ SpectralIndices(const array<Map> &in bands, const string &in indices = \"ndvi\", const string &in sensor = \"sentinel2\", const string &in positions = \"\")",FH_SCRIPT_PTR_FUNCTION(SpectralIndicesS),"Imagery/Remote sensing","Spectral indices (ndvi, ndwi, mndwi, nbr, ndbi, savi, evi, ndmi, ndsi, gndvi, ndre, msavi, bsi, awei, awei_sh; separated by commas) of the bands of a sensor in its order (LoadMapBandList of a Sentinel-2 or Landsat file); positions changes where bands are (red=3, nir=4) and the reflectance scale and offset. One map per index.");
    reg("array<Map@>@ SpectralIndices(const array<Map@> &in bands, const string &in indices = \"ndvi\", const string &in sensor = \"sentinel2\", const string &in positions = \"\")",FH_SCRIPT_PTR_FUNCTION(SpectralIndicesS),"Imagery/Remote sensing","As SpectralIndices for an array of map handles.");
    reg("string SpectralIndicesStream(const string &in file, const string &in indices, const string &in sensor, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(SpectralIndicesStreamS),"Imagery/Remote sensing","Spectral indices of a raster file of any size (streamed in blocks) into a file with a band per index; options: positions=, block=.");
    reg("array<Map@>@ TimeSeries(const array<Map> &in maps, const array<string> &in dates, const string &in method = \"median\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TimeSeriesS),"Imagery/Time series","Statistics per cell of maps with their dates (YYYY-MM-DD): median, mean, max, min, std, count, date_max, date_min, trend (slope per year and p value), trend_p, anomaly (options at=, from=, to=), month_mean (12 maps).");
    reg("array<Map@>@ TimeSeries(const array<Map@> &in maps, const array<string> &in dates, const string &in method = \"median\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TimeSeriesS),"Imagery/Time series","As TimeSeries for an array of map handles.");
    reg("array<Map@>@ TimeSeries(const array<Map> &in maps, const array<Map> &in masks, const array<string> &in dates, const string &in method = \"median\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TimeSeriesMS),"Imagery/Time series","TimeSeries with a mask per date (1 = not valid, for example clouds): a cloud free composite is method median with the cloud masks.");
    reg("string TimeSeriesStream(const string &in files, const string &in method, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TimeSeriesStreamS),"Imagery/Time series","TimeSeries of raster files of any size (separated by ;, dates from the names or options dates=), streamed in blocks into output; options masks=, at=, from=, to=, block=.");
    reg("bool SaveMapBands(const array<Map> &in bands, const string &in file)",FH_SCRIPT_PTR_FUNCTION(SaveMapBandsS),"Data/Files","Maps of the same rows and columns as the bands of a new GeoTIFF file (band 1 is bands[0]).");
    reg("bool SaveMapBands(const array<Map@> &in bands, const string &in file)",FH_SCRIPT_PTR_FUNCTION(SaveMapBandsS),"Data/Files","Maps of the same rows and columns as the bands of a new GeoTIFF file (band 1 is bands[0]).");
    reg("array<Map@>@ DenoiseNLMeans(const array<Map@> &in bands, double h = 0, int patch = 3, int search = 10)",FH_SCRIPT_PTR_FUNCTION(DenoiseNLMeansS),"Imagery/Filters","Non-local means denoising of several bands at once (as fastNlMeansDenoisingColored): the patches are compared over all bands; h: strength (0: from the noise), patch and search: half widths in cells.");
    reg("Map@+ SuperpixelsSLIC(const array<Map@> &in bands, int segments = 200, double compactness = 10)",FH_SCRIPT_PTR_FUNCTION(SuperpixelsSLICS),"Imagery/Segmentation","Superpixels (SLIC) of several bands.");
    reg("Map@+ GraphSegmentation(const array<Map@> &in bands, double scale = 1, int min_size = 20)",FH_SCRIPT_PTR_FUNCTION(GraphSegmentationS),"Imagery/Segmentation","Graph based segmentation (Felzenszwalb) of several bands.");
    reg("Map@+ FloodFill(const array<Map@> &in bands, const Shapes &in seeds, double tolerance = 1, bool floating = false)",FH_SCRIPT_PTR_FUNCTION(FloodFillS),"Imagery/Segmentation","Flood fill from seed points over several bands: the distance over the bands at most tolerance.");
    reg("array<Map@>@ SpectralAngleMapper(const array<Map@> &in bands, const Map &in training, double max_angle = 10)",FH_SCRIPT_PTR_FUNCTION(SpectralAngleMapperTS),"Imagery/Segmentation","The spectral angle mapper with the mean spectra of the classes of a training map: [classes, angle in degrees].");
    reg("array<Map@>@ SpectralAngleMapper(const array<Map@> &in bands, const string &in spectra, double max_angle = 10)",FH_SCRIPT_PTR_FUNCTION(SpectralAngleMapperSS),"Imagery/Segmentation","The spectral angle mapper with reference spectra \"0.1,0.2,0.4; 0.05,0.1,0.1\" (a value per band, ; between the classes): [classes, angle in degrees].");
    //(the same functions for arrays of maps, as LoadMapBandList gives: array<Map>)
    {
        static const char * decls[][2] = {
            {"Map@+ SeriesStatistics(const array<Map> &in maps, const string &in method = \"average\", const string &in options = \"\")","S"},
            {"Map@+ KMeansClusters(const array<Map> &in bands, int classes = 5, const string &in options = \"\")","K"},
            {"array<Map@>@ PrincipalComponents(const array<Map> &in bands, int components = 3, const string &in options = \"\")","P"},
            {"Map@+ MaximumLikelihood(const array<Map> &in bands, const Map &in training)","M"},
            {"Map@+ Segmentation(const array<Map> &in bands, double threshold = 0.1, int min_size = 5)","G"},
            {"Map@+ MultiCriteria(const array<Map> &in criteria, const string &in weights = \"\", const string &in options = \"\")","C"},
            {"array<Map@>@ DenoiseNLMeans(const array<Map> &in bands, double h = 0, int patch = 3, int search = 10)","N"},
            {"Map@+ SuperpixelsSLIC(const array<Map> &in bands, int segments = 200, double compactness = 10)","L"},
            {"Map@+ GraphSegmentation(const array<Map> &in bands, double scale = 1, int min_size = 20)","F"},
            {"Map@+ FloodFill(const array<Map> &in bands, const Shapes &in seeds, double tolerance = 1, bool floating = false)","D"},
            {"array<Map@>@ SpectralAngleMapper(const array<Map> &in bands, const Map &in training, double max_angle = 10)","T"},
            {"array<Map@>@ SpectralAngleMapper(const array<Map> &in bands, const string &in spectra, double max_angle = 10)","X"}};
        for(auto & d : decls)
        {
            asSFuncPtr f;
            switch(d[1][0])
            {
                case 'S': f = FH_SCRIPT_PTR_FUNCTION(SeriesStatisticsS); break;
                case 'K': f = FH_SCRIPT_PTR_FUNCTION(KMeansClustersS); break;
                case 'P': f = FH_SCRIPT_PTR_FUNCTION(PrincipalComponentsS); break;
                case 'M': f = FH_SCRIPT_PTR_FUNCTION(MaximumLikelihoodS); break;
                case 'G': f = FH_SCRIPT_PTR_FUNCTION(SegmentationS); break;
                case 'C': f = FH_SCRIPT_PTR_FUNCTION(MultiCriteriaS); break;
                case 'N': f = FH_SCRIPT_PTR_FUNCTION(DenoiseNLMeansS); break;
                case 'L': f = FH_SCRIPT_PTR_FUNCTION(SuperpixelsSLICS); break;
                case 'F': f = FH_SCRIPT_PTR_FUNCTION(GraphSegmentationS); break;
                case 'D': f = FH_SCRIPT_PTR_FUNCTION(FloodFillS); break;
                case 'T': f = FH_SCRIPT_PTR_FUNCTION(SpectralAngleMapperTS); break;
                default: f = FH_SCRIPT_PTR_FUNCTION(SpectralAngleMapperSS); break;
            }
            reg(d[0],f,"Imagery","As the function with array<Map@>, for the bands of LoadMapBandList.");
        }
    }
    reg("double SunElevation(double lon, double lat, const string &in date, const string &in time, double utc_offset = -99)",FH_SCRIPT_PTR_FUNCTION(fhsun::SunElevationS),"Terrain/Sun","The elevation of the sun above the horizon (degrees) at a place, date (yyyy-mm-dd) and local time (hh:mm); utc_offset -99: the longitude / 15.");
    reg("double SunAzimuth(double lon, double lat, const string &in date, const string &in time, double utc_offset = -99)",FH_SCRIPT_PTR_FUNCTION(fhsun::SunAzimuthS),"Terrain/Sun","The azimuth of the sun (degrees clockwise from the north) at a place, date and local time.");
    reg("double DayLength(double lon, double lat, const string &in date)",FH_SCRIPT_PTR_FUNCTION(fhsun::DayLengthS),"Terrain/Sun","The hours between sunrise and sunset at a place on a date.");
}

#endif // FHGISANALYSIS_H
