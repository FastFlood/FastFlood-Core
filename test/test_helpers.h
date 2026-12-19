#ifndef FH_TEST_HELPERS_H
#define FH_TEST_HELPERS_H

/*
 * Helpers of the unit and feature tests: the start of GDAL and PROJ, a folder for the files of a test, and synthetic
 * data (elevation models, rivers as polygons, points) so the tests run offline and the results are known.
 */

#include <string>
#include <vector>
#include <cmath>
#include <fstream>
#include <filesystem>
#include <memory>
#include <cstdlib>
#include <functional>
#include <set>
#include <mutex>
#include <sstream>
#include <thread>
#include <gtest/gtest.h>
#include "gdal_priv.h"
#include "common/fferror.h"
#include "common/ffrun.h"
#include "geospatial/map/map.h"
#include "geospatial/geoprojection.h"
#include "io/iogdal.h"
#include "io/iogdalshape.h"
#include "proj.h"

#ifndef FH_TEST_OUTPUT_DIR
#define FH_TEST_OUTPUT_DIR "test_output"
#endif
#ifndef FH_TEST_DATA_DIR
#define FH_TEST_DATA_DIR "data"
#endif
#ifndef FH_TEST_PROJ_DIR
#define FH_TEST_PROJ_DIR "."
#endif

// GDAL and PROJ once (the drivers, and proj.db next to the programs)
inline void FHTestInit()
{
    static bool done = false;
    if(done) return;
    done = true;
    std::string pd = FH_TEST_PROJ_DIR;
    std::string cwd = std::filesystem::current_path().string();
    const char * paths[2] = {pd.c_str(),cwd.c_str()};
    if(std::getenv("PROJ_DATA") == nullptr && std::getenv("PROJ_LIB") == nullptr)
    {
        proj_context_set_search_paths(PJ_DEFAULT_CTX,2,paths);
    }
#if FF_HAS_GDAL
    PreInitializeGDAL(std::filesystem::current_path().string());
    InitializeGDAL();
#endif
}

// a folder for the files of a test (made empty); also initializes GDAL and PROJ (ctest runs every test in a process
// of its own, the folder is the first thing a test makes)
inline std::string FHTestDir(const std::string & name)
{
    FHTestInit();
    std::filesystem::path p = std::filesystem::path(FH_TEST_OUTPUT_DIR) / name;
    std::error_code ec;
    std::filesystem::remove_all(p,ec);
    std::filesystem::create_directories(p,ec);
    // forward slashes: the folder goes into scripts, where a backslash starts an escape, and Windows takes them too
    return p.generic_string();
}

// the projection of the synthetic data (Dutch RD New, meters)
inline std::string FHTestWKT()
{
    static std::string w = GeoProjection::GetFromEPSG(28992).GetWKT();
    return w;
}

// a valley sloping east (1 m/km) with side slopes, rows x cols cells of dx meters; with channel: a channel of 1 m deep
// and 3 cells wide along the bottom
inline GeoMapf * FHTestValley(int rows = 120, int cols = 160, double dx = 10.0, bool channel = false, double x0 = 150000.0, double y0 = 450000.0)
{
    GeoMapf * m = new GeoMapf(MaskedRaster<float>(rows,cols,y0,x0,dx,-dx),FHTestWKT(),"");
    double yc = 0.5 * rows * dx;
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            double x = c * dx, y = r * dx;
            double z = 20.0 - 0.001 * x + 0.03 * std::fabs(y - yc);
            if(channel && std::fabs(y - yc) <= 1.5 * dx) z -= 1.0;
            m->data[r][c] = (float)(z);
        }
    }
    return m;
}

// a bowl (lowest in the middle): water collects, nothing leaves
inline GeoMapf * FHTestBowl(int rows = 60, int cols = 60, double dx = 10.0)
{
    GeoMapf * m = new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),"");
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            double dr = r - 0.5 * rows, dc = c - 0.5 * cols;
            m->data[r][c] = (float)(10.0 + 0.002 * (dr * dr + dc * dc) * dx);
        }
    return m;
}

// a map of one value on the grid of ref
inline GeoMapf * FHTestConstant(GeoMapf * ref, float v)
{
    GeoMapf * m = ref->GetCopy0();
    for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) m->data[r][c] = v;
    return m;
}

// a GeoJSON file with polygons (rings of x, y in the projection of the test data) and an attribute value
inline std::string FHTestPolygons(const std::string & file, const std::vector<std::vector<std::pair<double,double>>> & polys, const std::vector<double> & values = {})
{
    std::ofstream f(file);
    f.precision(12);
    f << "{\"type\":\"FeatureCollection\",\"crs\":{\"type\":\"name\",\"properties\":{\"name\":\"EPSG:28992\"}},\"features\":[";
    for(size_t i = 0; i < polys.size(); i++)
    {
        if(i) f << ",";
        f << "{\"type\":\"Feature\",\"properties\":{\"value\":" << (i < values.size()? values[i] : (double)(i + 1)) << "},\"geometry\":{\"type\":\"Polygon\",\"coordinates\":[[";
        for(size_t k = 0; k < polys[i].size(); k++) f << (k? "," : "") << "[" << polys[i][k].first << "," << polys[i][k].second << "]";
        f << ",[" << polys[i][0].first << "," << polys[i][0].second << "]]]}}";
    }
    f << "]}";
    return file;
}

// a GeoJSON file with points and an attribute value
inline std::string FHTestPoints(const std::string & file, const std::vector<std::pair<double,double>> & pts, const std::vector<double> & values, const std::string & attr = "value")
{
    std::ofstream f(file);
    f.precision(12);
    f << "{\"type\":\"FeatureCollection\",\"crs\":{\"type\":\"name\",\"properties\":{\"name\":\"EPSG:28992\"}},\"features\":[";
    for(size_t i = 0; i < pts.size(); i++)
    {
        if(i) f << ",";
        f << "{\"type\":\"Feature\",\"properties\":{\"" << attr << "\":" << values[i] << "},\"geometry\":{\"type\":\"Point\",\"coordinates\":[" << pts[i].first << "," << pts[i].second << "]}}";
    }
    f << "]}";
    return file;
}

// a rectangle (river band) as a polygon ring: x from x0 to x1, y centered on yc, width w
inline std::vector<std::pair<double,double>> FHTestBand(double x0, double x1, double yc, double w)
{
    return {{x0,yc - 0.5 * w},{x1,yc - 0.5 * w},{x1,yc + 0.5 * w},{x0,yc + 0.5 * w}};
}

// statistics of the cells that have a value
struct FHTestStats { size_t n = 0; double mn = 1e300, mx = -1e300, sum = 0.0; double mean() const { return n? sum/(double)(n) : 0.0; } };
inline FHTestStats FHTestStatsOf(const GeoMapf * m)
{
    FHTestStats s;
    if(m == nullptr) return s;
    for(int r = 0; r < m->nrRows(); r++)
        for(int c = 0; c < m->nrCols(); c++)
        {
            float v = m->data[r][c];
            if(pcr::isMV(v) || !std::isfinite(v)) continue;
            s.n++; s.mn = std::min(s.mn,(double)(v)); s.mx = std::max(s.mx,(double)(v)); s.sum += v;
        }
    return s;
}

// a coast: the sea (below 0 m) on the left, the land rising to the right (2 cm per m), a low dip behind the dunes
inline GeoMapf * FHTestCoast(int rows = 40, int cols = 80, double dx = 10.0)
{
    GeoMapf * m = new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),"");
    for(int r = 0; r < rows; r++)
        for(int c = 0; c < cols; c++)
        {
            double x = c * dx;
            double z = -3.0 + 0.02 * x;
            if(c > cols/3 && c < cols/2) z -= 1.0;
            m->data[r][c] = (float)(z);
        }
    return m;
}

// writes a map as a GeoTIFF in the folder of a test, returns the path
inline std::string FHTestWrite(GeoMapf * m, const std::string & dir, const std::string & name)
{
    std::string path = dir + "/" + name;
    writeRaster(*m,path);
    return path;
}

// the statistics of a raster file (n = 0 when it does not exist)
inline FHTestStats FHTestStatsOfFile(const std::string & path)
{
    if(!std::filesystem::exists(path)) return FHTestStats();
    std::unique_ptr<GeoMapf> m(readRaster(path));
    return FHTestStatsOf(m.get());
}

// runs the main function of a command line program with the arguments (the first is the program name)
template<typename F>
inline int FHTestRunCLI(F func, const std::vector<std::string> & args)
{
    std::vector<const char *> argv;
    for(const std::string & a : args) argv.push_back(a.c_str());
    // the error of an earlier run would end this one
    FFLastError() = "";
    return func((int)(argv.size()),argv.data());
}

// --- runs of the programs as on the command line, with downloads -------------------------------------------------------

// the key of the account for the tests that run the programs with downloads (the data servers): the environment variable
// FF_CLI_KEY (or FF_TEST_API_KEY), else FF_TEST_API_KEY of CMake; empty: those tests are skipped
inline std::string FHTestCliKey()
{
    for(const char * n : {"FF_CLI_KEY","FF_TEST_API_KEY"})
    {
        const char * v = std::getenv(n);
        if(v != nullptr && *v != 0) return v;
    }
#ifdef FF_TEST_API_KEY
    std::string k = FF_TEST_API_KEY;
    if(k != "\"\"") return k;
#endif
    return "";
}
#define FH_TEST_NEEDS_CLI_KEY(key) \
    std::string key = FHTestCliKey(); \
    if(key.empty()) GTEST_SKIP() << "FF_CLI_KEY is not set: the runs with downloads are skipped"

// the area of the runs with downloads: west north east south of a part of Enschede (NL), about 3.5 by 3.5 km
inline std::vector<std::string> FHTestOnlineArea()
{
    return {"5.973223291089118","52.207241065763405","6.024511481964817","52.17580017463872"};
}

// an output of a run: a raster with cells larger than zero (and not of hundreds of kilometres) and values
inline ::testing::AssertionResult FHTestOutputOk(const std::string & file)
{
    if(!std::filesystem::exists(file)) return ::testing::AssertionFailure() << "no file " << file;
    GDALDataset * ds = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
    if(ds == nullptr) return ::testing::AssertionFailure() << "GDAL can not open " << file;
    double gt[6] = {0,0,0,0,0,0};
    bool geo = ds->GetGeoTransform(gt) == CE_None;
    int w = ds->GetRasterXSize(), h = ds->GetRasterYSize();
    std::vector<float> v((size_t)(w) * h);
    bool read = ds->GetRasterBand(1)->RasterIO(GF_Read,0,0,w,h,v.data(),w,h,GDT_Float32,0,0) == CE_None;
    int has_nd = 0;
    double nd = ds->GetRasterBand(1)->GetNoDataValue(&has_nd);
    GDALClose(ds);
    if(!geo) return ::testing::AssertionFailure() << file << " has no georeference";
    double cx = std::fabs(gt[1]), cy = std::fabs(gt[5]);
    if(!(cx > 0.0) || !(cy > 0.0)) return ::testing::AssertionFailure() << file << ": cells of size zero";
    bool degrees = cx < 0.1;
    if(!degrees && (cx > 100000.0 || cx < 0.1)) return ::testing::AssertionFailure() << file << ": cells of " << cx;
    if(w < 2 || h < 2 || !read) return ::testing::AssertionFailure() << file << ": " << w << " by " << h << " cells";
    size_t n = 0;
    for(float x : v) if(std::isfinite(x) && !(has_nd && x == (float)(nd))) n++;
    if(n == 0) return ::testing::AssertionFailure() << file << ": no values";
    return ::testing::AssertionSuccess() << file << ": " << w << " by " << h << " cells of " << cx << ", " << n << " values";
}

// --- the models inside one program ------------------------------------------------------------------------------------
// FastHazard runs the models in its own memory too, several at once (common/ffrun.h, CommandLineSettings::in_app): a run
// has its own output, folder and stop, and nothing of it is shared with another run.

// one run of a command line program as FastHazard runs it inside: its exit code and the lines of its output
struct FHTestInAppRun
{
    int code = -1;
    std::vector<std::string> lines;
};
template<typename F>
inline FHTestInAppRun FHTestRunInApp(F func, const std::vector<std::string> & args, const std::string & dir)
{
    FHTestInAppRun r;
    std::mutex m;
    FFRunContext run;
    run.folder = dir;
    run.print = [&](const std::string & line) { std::lock_guard<std::mutex> lock(m); r.lines.push_back(line); };
    FFRunScope scope(run);
    r.code = FHTestRunCLI(func,args);
    return r;
}

// the values of two rasters are the same (the not-a-number cells too)
inline bool FHTestSameRaster(const std::string & a, const std::string & b)
{
    std::unique_ptr<GeoMapf> ma(readRaster(a)), mb(readRaster(b));
    if(!ma || !mb || ma->nrRows() != mb->nrRows() || ma->nrCols() != mb->nrCols()) return false;
    for(int r = 0; r < ma->nrRows(); r++)
    {
        for(int c = 0; c < ma->nrCols(); c++)
        {
            float x = ma->data[r][c], y = mb->data[r][c];
            bool nx = std::isnan(x) || pcr::isMV(x), ny = std::isnan(y) || pcr::isMV(y);
            if(nx != ny || (!nx && x != y)) return false;
        }
    }
    return true;
}

// the features of two vector files are the same: their count, geometry (as text) and attributes, layer by layer
inline bool FHTestSameVector(const std::string & a, const std::string & b)
{
    auto describe = [](const std::string & f) -> std::string
    {
        GDALDataset * ds = (GDALDataset *)(GDALOpenEx(f.c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr));
        if(ds == nullptr) return "";
        std::string d;
        for(int l = 0; l < ds->GetLayerCount(); l++)
        {
            OGRLayer * layer = ds->GetLayer(l);
            layer->ResetReading();
            d += std::string(layer->GetName()) + ":";
            while(OGRFeature * ft = layer->GetNextFeature())
            {
                for(int i = 0; i < ft->GetFieldCount(); i++) d += std::string(ft->GetFieldAsString(i)) + "|";
                if(OGRGeometry * g = ft->GetGeometryRef())
                {
                    char * wkt = nullptr;
                    g->exportToWkt(&wkt);
                    if(wkt != nullptr) { d += wkt; CPLFree(wkt); }
                }
                d += "\n";
                OGRFeature::DestroyFeature(ft);
            }
        }
        GDALClose(ds);
        return d;
    };
    std::string da = describe(a);
    return !da.empty() && da == describe(b);
}

// two runs of a program at the same time, inside this process, give the same outputs (maps, vectors) as a run alone, each in its own folder,
// and print nothing outside their logs. prepare(dir) makes the inputs of a run in its folder and gives its arguments
// (after the name of the program)
template<typename F>
inline ::testing::AssertionResult FHTestInAppParallel(F func, const std::string & name,
                                                      const std::function<std::vector<std::string>(const std::string &)> & prepare)
{
    const std::string alone = FHTestDir(name + "_inapp_alone"), a = FHTestDir(name + "_inapp_a"), b = FHTestDir(name + "_inapp_b");
    auto args = [&](const std::string & dir)
    {
        std::vector<std::string> r = {name};
        for(const std::string & x : prepare(dir)) r.push_back(x);
        return r;
    };
    const std::vector<std::string> args_alone = args(alone), args_a = args(a), args_b = args(b);
    std::set<std::string> inputs;
    for(const auto & e : std::filesystem::directory_iterator(alone)) inputs.insert(e.path().filename().string());

    // (what reaches the standard output while the runs go: nothing may)
    std::ostringstream leaked;
    std::streambuf * out = std::cout.rdbuf(leaked.rdbuf());
    FHTestInAppRun ra = FHTestRunInApp(func,args_alone,alone);
    FHTestInAppRun r1, r2;
    std::thread t1([&]() { r1 = FHTestRunInApp(func,args_a,a); });
    std::thread t2([&]() { r2 = FHTestRunInApp(func,args_b,b); });
    t1.join();
    t2.join();
    std::cout.rdbuf(out);

    if(ra.code != 0 || r1.code != 0 || r2.code != 0)
    {
        return ::testing::AssertionFailure() << name << ": exit codes " << ra.code << ", " << r1.code << ", " << r2.code
                                             << (ra.lines.empty()? std::string() : "; last line alone: " + ra.lines.back());
    }
    if(ra.lines.empty() || r1.lines.empty() || r2.lines.empty())
    {
        return ::testing::AssertionFailure() << name << ": a run printed nothing to its log";
    }
    if(!leaked.str().empty())
    {
        return ::testing::AssertionFailure() << name << ": printed outside the log of its run: " << leaked.str().substr(0,300);
    }
    size_t compared = 0;
    for(const auto & e : std::filesystem::directory_iterator(alone))
    {
        std::string f = e.path().filename().string();
        const std::string ext = e.path().extension().string();
        const bool raster = ext == ".tif" || ext == ".tiff", vector = ext == ".gpkg" || ext == ".geojson" || ext == ".shp";
        if(inputs.count(f) > 0 || !(raster || vector)) continue;
        for(const std::string & other : {a,b})
        {
            std::string o = other + "/" + f;
            if(!std::filesystem::exists(o)) return ::testing::AssertionFailure() << name << ": " << o << " is missing";
            if(raster? !FHTestSameRaster(e.path().string(),o) : !FHTestSameVector(e.path().string(),o))
            {
                return ::testing::AssertionFailure() << name << ": " << o << " differs from the run alone";
            }
        }
        compared++;
    }
    if(compared == 0) return ::testing::AssertionFailure() << name << ": no outputs to compare";
    return ::testing::AssertionSuccess() << name << ": " << compared << " outputs the same in both runs";
}

#endif // FH_TEST_HELPERS_H
