#ifndef FHSTREAM_H
#define FHSTREAM_H

/*
 * Streaming of rasters of any size in blocks (the rasters are never in memory as a whole):
 *  - inputs: files with bands, "dem.tif", "s2.tif:8", "s2.tif:4,8" or "s2.tif:*" (all bands), separated by ;. Files on
 *    another grid than the first are warped to it (a virtual raster, resampling=bilinear).
 *  - the blocks are read with an overlap around them (overlap=64 cells, or overlap=10% of the block), so neighbourhood
 *    operations see the cells they need. blend=none (the default) keeps only the cells of the block itself: exact for
 *    operations that look no farther than the overlap. blend=linear or blend=smooth weighs every result from 0 at the
 *    edge of its overlap to 1 inside, as the tiled runs do, so results of operations that look farther (models,
 *    approximations of global operations) join without seams.
 *  - a row of blocks is read in parallel (every thread has its own file handles), computed (in parallel by the caller),
 *    added to a strip of rows and written as soon as the next row of blocks can no longer change it: the memory is a
 *    strip of about (block + 2 overlap) rows.
 *  - outputs: one multi-band file (one band per result), or one file per result (out=a.tif;b.tif); GeoTIFF, then a
 *    cloud optimized GeoTIFF (cog=true, compress=DEFLATE).
 */

#include <string>
#include <vector>
#include <map>
#include <set>
#include <thread>
#include <atomic>
#include <mutex>
#include <cmath>
#include <cfloat>
#include <functional>
#include <algorithm>
#include <filesystem>
#include <regex>
#include <gdal_priv.h>
#include <gdal_utils.h>
#include <cpl_string.h>
#include "../geospatial/map/map.h"

namespace fhstream
{

// --- options ---------------------------------------------------------------------------------------------------------

struct Options
{
    int block = 1024;                     // cells of a block (square)
    std::string overlap = "0";            // cells, n%, or auto (set by the caller)
    std::string blend = "none";           // none, linear, smooth
    int threads = 0;                      // 0: all cores
    bool cog = true;
    std::string compress = "DEFLATE";
    std::string resampling = "bilinear";  // to warp inputs on another grid
    std::vector<std::string> outputs;     // one file per result (out=a.tif;b.tif); empty: one multi-band file
};

inline std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }
inline std::string Trim(const std::string & x)
{
    size_t a = x.find_first_not_of(" \t\r\n");
    size_t b = x.find_last_not_of(" \t\r\n");
    return a == std::string::npos? std::string() : x.substr(a,b - a + 1);
}
inline std::vector<std::string> Split(const std::string & s, char sep)
{
    std::vector<std::string> v;
    std::string cur;
    for(char c : s)
    {
        if(c == sep) { if(!Trim(cur).empty()) v.push_back(Trim(cur)); cur.clear(); }
        else cur += c;
    }
    if(!Trim(cur).empty()) v.push_back(Trim(cur));
    return v;
}

// the options from name=value pairs
inline bool ParseOptions(const std::map<std::string,std::string> & o, Options & s, std::string & err)
{
    auto get = [&](const char * k) -> std::string { auto it = o.find(k); return it == o.end()? std::string() : Trim(it->second); };
    if(!get("block").empty()) s.block = std::max(16,std::atoi(get("block").c_str()));
    if(!get("overlap").empty()) s.overlap = Lower(get("overlap"));
    if(!get("blend").empty())
    {
        s.blend = Lower(get("blend"));
        if(s.blend != "none" && s.blend != "linear" && s.blend != "smooth") { err = "blend is none, linear or smooth"; return false; }
    }
    if(!get("threads").empty() && get("threads") != "auto") s.threads = std::max(0,std::atoi(get("threads").c_str()));
    if(!get("cog").empty()) s.cog = !(Lower(get("cog")) == "false" || get("cog") == "0" || Lower(get("cog")) == "no");
    if(!get("compress").empty()) s.compress = get("compress");
    if(!get("resampling").empty()) s.resampling = get("resampling");
    if(!get("out").empty()) s.outputs = Split(get("out"),';');
    if(!get("outputs").empty()) s.outputs = Split(get("outputs"),';');
    return true;
}

// the overlap in cells: a number of cells, or a percentage of the block
inline bool OverlapCells(const std::string & text, int block, int & cells, std::string & err)
{
    std::string t = Trim(text);
    if(t.empty()) { cells = 0; return true; }
    bool pct = !t.empty() && t.back() == '%';
    if(pct) t.pop_back();
    char * end = nullptr;
    double v = std::strtod(t.c_str(),&end);
    if(end == t.c_str() || v < 0) { err = "overlap is a number of cells or a percentage of the block (overlap=64 or overlap=10%)"; return false; }
    cells = pct? (int)(std::ceil(v / 100.0 * block)) : (int)(std::ceil(v));
    return true;
}

// --- inputs ----------------------------------------------------------------------------------------------------------

struct Band
{
    std::string file;      // the file as given
    std::string path;      // the file that is read (a virtual raster when it was warped)
    int band = 1;
    std::string name;      // file:band
};

// file:3 / file:3,5 / file:* (a colon after the drive letter of a Windows path is part of the path)
inline void SplitBands(const std::string & spec, std::string & file, std::string & bands)
{
    file = Trim(spec);
    bands.clear();
    size_t colon = file.rfind(':');
    if(colon == std::string::npos || colon <= 1 || colon + 1 >= file.size()) return;
    std::string b = file.substr(colon + 1);
    bool ok = !b.empty();
    for(char c : b) if(!(std::isdigit((unsigned char)(c)) || c == ',' || c == '*' || c == ' ')) ok = false;
    if(!ok) return;
    bands = b;
    file = file.substr(0,colon);
}

// opens the inputs: the first file sets the grid; files on another grid are warped to it (a virtual raster that is
// removed afterwards); the bands are listed in the order given
inline bool OpenInputs(const std::vector<std::string> & specs, const std::string & output, const std::string & resampling, std::vector<Band> & bands,
                       int & W, int & H, double gt[6], std::string & wkt, std::vector<std::string> & temps, std::string & err)
{
    std::map<std::string,std::string> opened;   //file -> path to read
    W = H = 0;
    for(size_t i = 0; i < specs.size(); i++)
    {
        std::string file, bl;
        SplitBands(specs[i],file,bl);
        if(file.empty()) continue;
        std::string path;
        auto known = opened.find(file);
        GDALDataset * ds = nullptr;
        if(known != opened.end()) { path = known->second; ds = (GDALDataset *)(GDALOpen(path.c_str(),GA_ReadOnly)); }
        else
        {
            ds = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
            if(ds == nullptr) { err = "Could not open " + file; return false; }
            path = file;
            if(W == 0)
            {
                W = ds->GetRasterXSize(); H = ds->GetRasterYSize();
                if(ds->GetGeoTransform(gt) != CE_None) { gt[0] = 0; gt[1] = 1; gt[2] = 0; gt[3] = 0; gt[4] = 0; gt[5] = -1; }
                wkt = ds->GetProjectionRef()? ds->GetProjectionRef() : "";
            }else
            {
                double g1[6];
                bool same = ds->GetRasterXSize() == W && ds->GetRasterYSize() == H && ds->GetGeoTransform(g1) == CE_None;
                for(int k = 0; k < 6 && same; k++) same = std::fabs(gt[k] - g1[k]) < 1e-9 * std::max(1.0,std::fabs(gt[k]));
                if(!same)
                {
                    // to the grid of the first input; all bands
                    std::string vrt = output + ".input" + std::to_string(i) + ".vrt";
                    char ** argv = nullptr;
                    argv = CSLAddString(argv,"-of"); argv = CSLAddString(argv,"VRT");
                    argv = CSLAddString(argv,"-overwrite");
                    argv = CSLAddString(argv,"-r"); argv = CSLAddString(argv,resampling.c_str());
                    argv = CSLAddString(argv,"-te");
                    for(double v : {gt[0],gt[3] + gt[5] * H,gt[0] + gt[1] * W,gt[3]}) argv = CSLAddString(argv,std::to_string(v).c_str());
                    argv = CSLAddString(argv,"-ts");
                    argv = CSLAddString(argv,std::to_string(W).c_str());
                    argv = CSLAddString(argv,std::to_string(H).c_str());
                    if(!wkt.empty()) { argv = CSLAddString(argv,"-t_srs"); argv = CSLAddString(argv,wkt.c_str()); }
                    GDALWarpAppOptions * wo = GDALWarpAppOptionsNew(argv,nullptr);
                    CSLDestroy(argv);
                    GDALDatasetH src = (GDALDatasetH)(ds);
                    int usage = 0;
                    GDALDatasetH w = GDALWarp(vrt.c_str(),nullptr,1,&src,wo,&usage);
                    GDALWarpAppOptionsFree(wo);
                    // the warped VRT first: it reads from its input until it is closed
                    if(w != nullptr) GDALClose(w);
                    GDALClose(ds);
                    ds = nullptr;
                    if(w == nullptr) { err = "Could not bring " + file + " to the grid of the first input"; return false; }
                    temps.push_back(vrt);
                    path = vrt;
                    ds = (GDALDataset *)(GDALOpen(path.c_str(),GA_ReadOnly));
                }
            }
            opened[file] = path;
        }
        if(ds == nullptr) { err = "Could not open " + file; return false; }
        int nb = ds->GetRasterCount();
        GDALClose(ds);
        std::vector<int> list;
        if(bl.empty()) list.push_back(1);
        else if(Trim(bl) == "*") for(int b = 1; b <= nb; b++) list.push_back(b);
        else for(const std::string & x : Split(bl,',')) list.push_back(std::atoi(x.c_str()));
        for(int b : list)
        {
            if(b < 1 || b > nb) { err = file + " has bands 1 to " + std::to_string(nb) + ", not " + std::to_string(b); return false; }
            Band bd;
            bd.file = file; bd.path = path; bd.band = b;
            bd.name = std::filesystem::path(file).filename().string() + ":" + std::to_string(b);
            bands.push_back(bd);
        }
    }
    if(bands.empty() || W <= 0 || H <= 0) { if(err.empty()) err = "No inputs"; return false; }
    return true;
}

// the cell size of the first input (for overlaps in meters); 0 when it can not be read
inline double FirstCellSize(const std::vector<std::string> & inputs)
{
    if(inputs.empty()) return 0.0;
    std::string file, bl;
    SplitBands(inputs[0],file,bl);
    GDALDataset * ds = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
    if(ds == nullptr) return 0.0;
    double g[6];
    double cs = ds->GetGeoTransform(g) == CE_None? std::fabs(g[1]) : 0.0;
    GDALClose(ds);
    return cs;
}

// --- blocks ----------------------------------------------------------------------------------------------------------

struct Window
{
    int x0 = 0, y0 = 0, w = 0, h = 0;      // the block itself
    int ex0 = 0, ey0 = 0, ew = 0, eh = 0;  // with the overlap (within the raster)
};

// a block for the computation: the inputs (with the overlap) and the results (of the same size)
struct Block
{
    Window win;
    int index = 0;
    std::vector<GeoMapf *> in;
    std::vector<GeoMapf *> out;
};

// computes the results of a row of blocks (in parallel when it can); false with err stops the run
using RowFunction = std::function<bool(std::vector<Block> & blocks, std::string & err)>;

// the weight of a cell in its block: blend none: 1 in the block itself, 0 in the overlap; linear and smooth: from 0 at
// the outer edge of the overlap (not at the edge of the raster) to 1 at the overlap inside the block
inline float AxisWeight(int pos, int e0, int e1, int raster_end, int overlap, int blend)
{
    double d0 = e0 > 0? (double)(pos - e0) : 1e9;
    double d1 = e1 < raster_end? (double)(e1 - 1 - pos) : 1e9;
    double t = std::min(1.0,(std::min(d0,d1) + 0.5) / std::max(1.0,2.0 * overlap));
    if(blend == 2) t = t * t * (3.0 - 2.0 * t);
    return (float)(std::max(t,1e-6));
}

inline GeoMapf * NewBlockMap(int w, int h, int x0, int y0, const double gt[6], const std::string & wkt)
{
    MaskedRaster<float> raster((size_t)(h),(size_t)(w),gt[3] + y0 * gt[5],gt[0] + x0 * gt[1],gt[1],gt[5]);
    GeoMapf tm(std::move(raster),wkt,"",false);
    return new GeoMapf(std::move(tm));
}

// the size of the strip of rows in memory (bytes), to report before a run
inline double StripBytes(int W, int block, int overlap, size_t outputs)
{
    return (double)(W) * (block + 2.0 * overlap) * (double)(outputs) * 8.0;
}

// --- the run ---------------------------------------------------------------------------------------------------------

struct Result
{
    std::vector<std::string> files;   // the files written
    int blocks = 0;
    int overlap = 0;
};

// streams the inputs through f into the outputs (names: one per result; the names of the bands or files)
// progress: fraction done, false cancels
inline bool Run(const std::vector<std::string> & inputs, const std::string & output, const std::vector<std::string> & names, Options o,
                const RowFunction & f, Result & res, std::string & err, const std::function<bool(double)> & progress = nullptr,
                const std::function<void(const std::vector<Band> &)> & on_open = nullptr)
{
    int W = 0, H = 0;
    double gt[6] = {0,1,0,0,0,-1};
    std::string wkt;
    std::vector<Band> bands;
    std::vector<std::string> temps;
    auto cleanup = [&]()
    {
        std::error_code ec;
        for(const std::string & t : temps) std::filesystem::remove(t,ec);
    };
    if(!OpenInputs(inputs,output,o.resampling,bands,W,H,gt,wkt,temps,err)) { cleanup(); return false; }
    if(on_open) on_open(bands);
    int overlap = 0;
    if(!OverlapCells(o.overlap,o.block,overlap,err)) { cleanup(); return false; }
    res.overlap = overlap;
    int blend = o.blend == "smooth"? 2 : (o.blend == "linear"? 1 : 0);
    if(overlap == 0) blend = 0;
    std::vector<std::vector<float>> sum, wsum;
    // the number of results: from the names, else from the first block that is computed
    size_t nout = names.size();
    std::vector<std::string> rnames = names;
    int threads = o.threads > 0? o.threads : std::max(1,(int)(std::thread::hardware_concurrency()));
    //the outputs: written as tiled GeoTIFF (BigTIFF), then translated into COG
    std::vector<std::string> finals;
    std::vector<std::string> targets;
    std::vector<GDALDataset *> outs;
    const float nodata = -FLT_MAX;
    auto openOutputs = [&](size_t n) -> bool
    {
        if(n == 0) { err = "The function gave no results"; return false; }
        nout = n;
        for(size_t k = rnames.size(); k < nout; k++) rnames.push_back("band" + std::to_string(k + 1));
        if(!o.outputs.empty() && o.outputs.size() != nout) { err = "out= gives " + std::to_string(o.outputs.size()) + " files for " + std::to_string(nout) + " results"; return false; }
        finals = o.outputs.empty()? std::vector<std::string>{output} : o.outputs;
        for(const std::string & fpath : finals)
        {
            std::error_code ec;
            if(!std::filesystem::path(fpath).parent_path().empty()) std::filesystem::create_directories(std::filesystem::path(fpath).parent_path(),ec);
            std::string target = o.cog? fpath + ".blocks.tif" : fpath;
            char ** co = nullptr;
            co = CSLSetNameValue(co,"TILED","YES");
            co = CSLSetNameValue(co,"BIGTIFF","YES");
            co = CSLSetNameValue(co,"COMPRESS",o.cog? "NONE" : o.compress.c_str());
            if(o.outputs.empty() && nout > 1) co = CSLSetNameValue(co,"INTERLEAVE","BAND");
            int nb = o.outputs.empty()? (int)(nout) : 1;
            GDALDataset * ds = GetGDALDriverManager()->GetDriverByName("GTiff")->Create(target.c_str(),W,H,nb,GDT_Float32,co);
            CSLDestroy(co);
            if(ds == nullptr) { err = "Could not write " + target; return false; }
            ds->SetGeoTransform(gt);
            if(!wkt.empty()) ds->SetProjection(wkt.c_str());
            for(int b = 1; b <= nb; b++)
            {
                ds->GetRasterBand(b)->SetNoDataValue(nodata);
                size_t k = o.outputs.empty()? (size_t)(b - 1) : outs.size();
                if(k < rnames.size()) ds->GetRasterBand(b)->SetDescription(rnames[k].c_str());
            }
            outs.push_back(ds);
            targets.push_back(target);
        }
        sum.assign(nout,{});
        wsum.assign(nout,{});
        return true;
    };
    auto bandOf = [&](size_t k) -> GDALRasterBand * { return o.outputs.empty()? outs[0]->GetRasterBand((int)(k) + 1) : outs[k]->GetRasterBand(1); };
    //the blocks
    std::vector<std::vector<Window>> rows;
    for(int y = 0; y < H; y += o.block)
    {
        std::vector<Window> row;
        for(int x = 0; x < W; x += o.block)
        {
            Window w;
            w.x0 = x; w.y0 = y; w.w = std::min(o.block,W - x); w.h = std::min(o.block,H - y);
            w.ex0 = std::max(0,x - overlap); w.ey0 = std::max(0,y - overlap);
            w.ew = std::min(W,x + w.w + overlap) - w.ex0; w.eh = std::min(H,y + w.h + overlap) - w.ey0;
            row.push_back(w);
        }
        rows.push_back(row);
    }
    int total = 0;
    for(auto & r : rows) total += (int)(r.size());
    res.blocks = total;
    //readers: every thread opens the files itself (a GDAL dataset is not for several threads at once)
    std::set<std::string> paths;
    for(const Band & b : bands) paths.insert(b.path);
    std::mutex open_mutex;
    auto readBlock = [&](std::map<std::string,GDALDataset *> & handles, const Window & w, std::vector<GeoMapf *> & maps, std::string & e) -> bool
    {
        std::vector<float> buf((size_t)(w.ew) * (size_t)(w.eh));
        for(const Band & b : bands)
        {
            GDALDataset *& ds = handles[b.path];
            if(ds == nullptr)
            {
                std::lock_guard<std::mutex> lock(open_mutex);
                ds = (GDALDataset *)(GDALOpen(b.path.c_str(),GA_ReadOnly));
            }
            if(ds == nullptr) { e = "Could not open " + b.file; return false; }
            GDALRasterBand * rb = ds->GetRasterBand(b.band);
            if(rb->RasterIO(GF_Read,w.ex0,w.ey0,w.ew,w.eh,buf.data(),w.ew,w.eh,GDT_Float32,0,0) != CE_None) { e = "Could not read " + b.name; return false; }
            int has = 0;
            double nd = rb->GetNoDataValue(&has);
            GeoMapf * m = NewBlockMap(w.ew,w.eh,w.ex0,w.ey0,gt,wkt);
            for(int r = 0; r < w.eh; r++) for(int c = 0; c < w.ew; c++)
            {
                float v = buf[(size_t)(r) * (size_t)(w.ew) + (size_t)(c)];
                if(!std::isfinite(v) || (has && v == (float)(nd))) pcr::setMV(m->data[r][c]); else m->data[r][c] = v;
            }
            maps.push_back(m);
        }
        return true;
    };
    std::vector<std::map<std::string,GDALDataset *>> handles((size_t)(threads));
    //the strip: weighted sums and weights of rows [s0, s0 + srows)
    int s0 = 0, srows = 0;
    auto grow = [&](int upto)
    {
        int need = upto - s0;
        if(need <= srows) return;
        for(size_t k = 0; k < nout; k++) { sum[k].resize((size_t)(need) * W,0.0f); wsum[k].resize((size_t)(need) * W,0.0f); }
        srows = need;
    };
    auto flush = [&](int upto) -> bool
    {
        int n = std::min(upto,s0 + srows) - s0;
        if(n <= 0) return true;
        std::vector<float> line((size_t)(W));
        for(size_t k = 0; k < nout; k++)
        {
            for(int r = 0; r < n; r++)
            {
                for(int c = 0; c < W; c++)
                {
                    size_t i = (size_t)(r) * W + c;
                    line[(size_t)(c)] = wsum[k][i] > 0.0f? sum[k][i] / wsum[k][i] : nodata;
                }
                if(bandOf(k)->RasterIO(GF_Write,0,s0 + r,W,1,line.data(),W,1,GDT_Float32,0,0) != CE_None) { err = "Could not write row " + std::to_string(s0 + r); return false; }
            }
            sum[k].erase(sum[k].begin(),sum[k].begin() + (long)((size_t)(n) * W));
            wsum[k].erase(wsum[k].begin(),wsum[k].begin() + (long)((size_t)(n) * W));
        }
        s0 += n;
        srows -= n;
        return true;
    };
    bool ok = true;
    int done = 0;
    for(size_t ri = 0; ri < rows.size() && ok; ri++)
    {
        std::vector<Block> blocks(rows[ri].size());
        //reading, in parallel
        {
            std::atomic<int> next{0};
            std::atomic<bool> bad{false};
            std::mutex em;
            std::vector<std::thread> th;
            int nt = std::max(1,std::min(threads,(int)(blocks.size())));
            for(int t = 0; t < nt; t++) th.emplace_back([&,t]()
            {
                while(!bad)
                {
                    int i = next.fetch_add(1);
                    if(i >= (int)(blocks.size())) break;
                    blocks[(size_t)(i)].win = rows[ri][(size_t)(i)];
                    blocks[(size_t)(i)].index = done + i;
                    std::string e;
                    if(!readBlock(handles[(size_t)(t)],blocks[(size_t)(i)].win,blocks[(size_t)(i)].in,e)) { std::lock_guard<std::mutex> lock(em); if(err.empty()) err = e; bad = true; }
                }
            });
            for(std::thread & t : th) t.join();
            if(bad) ok = false;
        }
        //computing
        if(ok)
        {
            std::string e;
            if(!f(blocks,e)) { ok = false; err = e.empty()? std::string("A block could not be computed") : e; }
        }
        //adding to the strip
        if(ok && outs.empty()) ok = openOutputs(nout > 0? nout : blocks[0].out.size());
        if(ok)
        {
            const Window & w0 = rows[ri][0];
            grow(w0.ey0 + w0.eh);
            for(Block & b : blocks)
            {
                const Window & w = b.win;
                if(b.out.size() != nout) { ok = false; err = "A block gave " + std::to_string(b.out.size()) + " results instead of " + std::to_string(nout); break; }
                for(size_t k = 0; k < nout && ok; k++)
                {
                    GeoMapf * m = b.out[k];
                    if(m == nullptr || m->nrCols() != w.ew || m->nrRows() != w.eh) { ok = false; err = "The results must have the size of the block they were given (" + std::to_string(w.ew) + " x " + std::to_string(w.eh) + ")"; break; }
                    int r0 = blend == 0? w.y0 : w.ey0, r1 = blend == 0? w.y0 + w.h : w.ey0 + w.eh;
                    int c0 = blend == 0? w.x0 : w.ex0, c1 = blend == 0? w.x0 + w.w : w.ex0 + w.ew;
                    for(int r = r0; r < r1; r++)
                    {
                        float wy = blend == 0? 1.0f : AxisWeight(r,w.ey0,w.ey0 + w.eh,H,overlap,blend);
                        float * sp = sum[k].data() + (size_t)(r - s0) * W;
                        float * wp = wsum[k].data() + (size_t)(r - s0) * W;
                        for(int c = c0; c < c1; c++)
                        {
                            float v = m->data[r - w.ey0][c - w.ex0];
                            if(pcr::isMV(v) || !std::isfinite(v)) continue;
                            float wt = blend == 0? 1.0f : wy * AxisWeight(c,w.ex0,w.ex0 + w.ew,W,overlap,blend);
                            sp[c] += wt * v;
                            wp[c] += wt;
                        }
                    }
                }
            }
        }
        for(Block & b : blocks) { for(GeoMapf * m : b.in) delete m; for(GeoMapf * m : b.out) delete m; b.in.clear(); b.out.clear(); }
        //the rows that the next row of blocks no longer reaches
        if(ok)
        {
            int upto = ri + 1 < rows.size()? (blend == 0? rows[ri + 1][0].y0 : rows[ri + 1][0].ey0) : H;
            ok = flush(upto);
        }
        done += (int)(blocks.size());
        if(ok && progress && !progress((double)(done) / std::max(1,total))) { ok = false; err = "Cancelled"; }
    }
    for(auto & hm : handles) for(auto & kv : hm) if(kv.second) GDALClose(kv.second);
    for(GDALDataset * d : outs)
    {
        if(ok) for(int b = 1; b <= d->GetRasterCount(); b++) d->GetRasterBand(b)->ComputeStatistics(FALSE,nullptr,nullptr,nullptr,nullptr,nullptr,nullptr);
        GDALClose(d);
    }
    if(ok && o.cog)
    {
        for(size_t i = 0; i < finals.size() && ok; i++)
        {
            char ** argv = nullptr;
            argv = CSLAddString(argv,"-of"); argv = CSLAddString(argv,"COG");
            argv = CSLAddString(argv,"-co"); argv = CSLAddString(argv,("COMPRESS=" + o.compress).c_str());
            argv = CSLAddString(argv,"-co"); argv = CSLAddString(argv,"BIGTIFF=IF_SAFER");
            argv = CSLAddString(argv,"-co"); argv = CSLAddString(argv,"NUM_THREADS=ALL_CPUS");
            if(o.compress != "NONE") { argv = CSLAddString(argv,"-co"); argv = CSLAddString(argv,"PREDICTOR=YES"); }
            GDALTranslateOptions * to = GDALTranslateOptionsNew(argv,nullptr);
            CSLDestroy(argv);
            GDALDatasetH src = GDALOpen(targets[i].c_str(),GA_ReadOnly);
            int usage = 0;
            GDALDatasetH r = src? GDALTranslate(finals[i].c_str(),src,to,&usage) : nullptr;
            GDALTranslateOptionsFree(to);
            if(src) GDALClose(src);
            if(r == nullptr) { ok = false; err = std::string("writing the COG failed: ") + CPLGetLastErrorMsg(); }
            else GDALClose(r);
            temps.push_back(targets[i]);
        }
    }
    cleanup();
    if(ok) res.files = finals;
    return ok;
}

// computes the blocks of a row with a C++ function on threads (one block per call)
inline RowFunction ParallelBlocks(const std::function<bool(Block &, std::string &)> & f, int threads)
{
    return [f, threads](std::vector<Block> & blocks, std::string & err) -> bool
    {
        std::atomic<int> next{0};
        std::atomic<bool> bad{false};
        std::mutex em;
        std::vector<std::thread> th;
        int nt = std::max(1,std::min(threads > 0? threads : (int)(std::thread::hardware_concurrency()),(int)(blocks.size())));
        for(int t = 0; t < nt; t++) th.emplace_back([&]()
        {
            while(!bad)
            {
                int i = next.fetch_add(1);
                if(i >= (int)(blocks.size())) break;
                std::string e;
                bool ok = false;
                try { ok = f(blocks[(size_t)(i)],e); } catch(const std::exception & x) { e = x.what(); ok = false; } catch(...) { ok = false; }
                if(!ok) { std::lock_guard<std::mutex> lock(em); if(err.empty()) err = e.empty()? std::string("A block could not be computed") : e; bad = true; }
            }
        });
        for(std::thread & t : th) t.join();
        return !bad;
    };
}

// --- how far tools look: the overlap they need, and the tools that depend on the whole map ----------------------------

// the number of cells a result of a tool depends on around a cell (overlap=auto); -1: unknown; cell: the cell size (m)
inline int ToolHalo(const std::string & id, const std::function<double(const char *, double)> & num, double cell)
{
    auto cells = [&](double meters) { return (int)(std::ceil(meters / std::max(1e-9,cell))); };
    static const std::set<std::string> one = {"Slope","TerrainSlope","TerrainAspect","TerrainCurvature","TerrainHillshade","TerrainRuggedness",
                                              "TerrainRoughness","EdgeDetection","Laplacian","Aspect","Hillshade"};
    if(one.count(id)) return 2;
    if(id == "BoxFilter" || id == "MedianFilter") return (int)(num("radius",1)) + 1;
    if(id == "GaussianBlur") return (int)(std::ceil(3.0 * num("sigma",2.0))) + 1;
    if(id == "BilateralFilter") { double r = num("radius",0); return (int)(r > 0? r : std::ceil(2.0 * num("sigma_space",3.0))) + 1; }
    if(id == "GuidedFilter") return 2 * (int)(num("radius",4)) + 1;
    if(id == "AnisotropicDiffusion") return (int)(num("iterations",20)) + 1;
    if(id == "DenoiseNLMeans") return (int)(num("template",3) + num("search",10)) + 1;
    if(id == "Dilate" || id == "Erode") return (int)(num("radius",1) * std::max(1.0,num("iterations",1))) + 1;
    if(id == "Morphology") return 2 * (int)(num("radius",1) * std::max(1.0,num("iterations",1))) + 1;
    if(id == "AddNoise") return 0;
    if(id.rfind("Window",0) == 0) return cells(num("window",num("size",0))) + 1;
    return -1;
}

// tools whose result at a cell depends on cells far away (flow over the whole map, regions, distances, sweeps)
inline bool ToolIsGlobal(const std::string & id, const std::string & category)
{
    static const std::set<std::string> ids = {"SlopeUnits","WatershedSegmentation","GraphSegmentation","SuperpixelsSLIC","FloodFill","Inpaint",
                                              "Proximity","Viewshed","Sieve","Spread","Catchment","Ldd","Accuflux","FlowAccumulation","Watershed",
                                              "StreamExtract","StreamOrders","HeightAboveStream","HydroFill","MonotonicDEM","Lake","Polygonize",
                                              "ShapeFromShading","SpectralAngleMapper","KMeansClusters","Segmentation","PrincipalComponents"};
    if(ids.count(id)) return true;
    std::string c = Lower(category);
    return c.rfind("hydrology",0) == 0 || c.find("flow") != std::string::npos || c.find("stream") != std::string::npos || c.rfind("simulation",0) == 0;
}

// the largest neighbour offset of a kernel expression (name[dx,dy]), for overlap=auto
inline int KernelHalo(const std::string & code)
{
    int h = 0;
    std::regex re("\\[\\s*(-?\\d+)\\s*,\\s*(-?\\d+)\\s*\\]");
    for(std::sregex_iterator it(code.begin(),code.end(),re), end; it != end; ++it)
    {
        h = std::max(h,std::abs(std::atoi((*it)[1].str().c_str())));
        h = std::max(h,std::abs(std::atoi((*it)[2].str().c_str())));
    }
    return h;
}

} // namespace fhstream

#endif // FHSTREAM_H
