#ifndef FF_BATHYMETRY_H
#define FF_BATHYMETRY_H

/*
 * Bathymetry estimate of rivers (and other permanent water) wider than a few cells, for elevation models that show the
 * water surface instead of the bed (lidar, Copernicus, ...). Used by FastFlood, the dynamic model (FullFlood) and
 * fastdem; on by default (-nobathest: off, -mult_bath: a multiplier of the depth).
 *
 *  1. The permanent water: the water areas of OpenStreetMap (osm_20240318.pmtiles, layer water) for areas up to a few
 *     tens of kilometers, else the SWOT/SWORD reaches with their width.
 *  2. An exact Euclidean distance transform gives every water cell its distance to the bank (meters).
 *  3. The centre lines are the ridges of that distance (local maxima); every water cell takes the half width R of its
 *     nearest centre line cell (a nearest site transform), and its place across the river: s = 1 - distance / R
 *     (0 in the middle, 1 at the bank). Water narrower than a few cells is left alone: there the 1D channels of FastFlood
 *     (width and depth from the upstream area) carry the flow.
 *  4. The water surface: the elevation of the water smoothed within the water, taken from the centre line.
 *  5. The depth in the middle: hydraulic geometry from the local width (Moody and Troutman: W = 7.2 Q^0.5,
 *     D = 0.27 Q^0.39, so D = 0.27 (W / 7.2)^0.78), times the factor of the nearest SWOT/SWORD reach
 *     (swot_bathy_v1.pmtiles: the depth from the SWOT width-height fits relative to hydraulic geometry, smoothed over
 *     the river network) within a search distance, at most 60 m, times -mult_bath. The depth and the shape are smoothed
 *     along the centre lines (normalized box filters over a few river widths), so they vary smoothly, without jumps
 *     between reaches.
 *  6. The cross section: depth = D (1 - s^r), r = 2 a parabola (or the shape exponent of SWOT: a flatter bottom), the bed
 *     the water surface minus the depth, never above the elevation model. D here is the bankfull depth minus the bank
 *     height above the mapped water surface, and at most half the bankfull depth (below_surface_frac: the normal flow
 *     depth below the mapped water surface).
 *
 * Large grids (more than max_cells, default 8 million): the estimate is made on a grid 2 or 3 times coarser (the mean
 * elevation of the blocks) and its depth interpolated back to the full grid (bicubic, Catmull-Rom, limited to the
 * depths of the nearest coarse cells so it does not dig in next to steep banks). The depth varies smoothly within the
 * water and is 0 at the banks, so this loses little; water narrower than a few coarse cells is still left to the 1D
 * channels. The bed itself is the bed of the coarse estimate (its smoothed water surface minus its depth), interpolated
 * between the coarse cells that were lowered, never above the elevation model: steps in the water surface of the
 * elevation model (tiles, sources) and the elevation of the land along the water (a cliff in a block of the coarse
 * grid) do not end up in the bed. full_resolution (-bath_full) estimates on the full grid.
 *
 * Full grid: the depth in the middle and the water surface are smoothed once more within the connected water only
 * (normalized box filters, land has no weight), so the bed has no steps where the nearest centre line or the bank
 * height change.
 */

#include <vector>
#include <string>
#include <cmath>
#include <limits>
#include <algorithm>
#include <functional>
#include <unordered_map>
#include "../../geospatial/map/map.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../algorithms/rasteralgorithms/rasterize.h"
#include "../../algorithms/rasteralgorithms/griddistance.h"
#include "datasource.h"
#include "../../io/iogdalshape.h"

struct FFBathyOptions
{
    double mult = 1.0;              // multiplier of the depth (-mult_bath)
    double below_surface_frac = 1.0;// (-bath_surf, default 1.0; was 0.5 to make up for the former too steep slope floor) the cut below the water surface of the elevation model is at most this part of the
                                    // bankfull depth: the elevation model shows the water at a normal flow, which has
                                    // about half the bankfull depth (at-a-station hydraulic geometry, d ~ Q^0.4 at about
                                    // a fifth of the bankfull discharge); the rest of the bankfull channel is the part
                                    // between the water surface and the banks, already in the elevation model
    double min_width_cells = 3.0;   // narrower water is left to the 1D channels
    double max_depth = 60.0;        // meters
    double max_width_hg = 600.0;    // the widest water for the hydraulic geometry depth (m)
    double search_m = 1500.0;       // distance to the nearest SWOT reach that is used
    bool use_swot = true;
    std::string token;
    std::string swot_url = "https://pmtiles.fastflood.workers.dev/swot_bathy_v1.pmtiles/{z}/{x}/{y}.mvt";
    bool use_osm_water = true;      // also the water areas of OpenStreetMap (one zoom level of the tiles)
    double osm_max_extent_m = 30000.0;  // up to this extent the most detailed tiles (zoom 15); larger areas one zoom
                                        // level lower for each doubling (about the same number of tiles, the small
                                        // water areas left out), at least zoom osm_min_zoom
    int osm_min_zoom = 9;
    std::string osm_url = "https://pmtiles.fastflood.workers.dev/osm_20240318.pmtiles/{z}/{x}/{y}.mvt";
    std::function<void(const std::string &)> log;
    size_t max_cells = 8000000;     // larger grids: the estimate on a coarser grid, interpolated back
    int max_factor = 3;             // at most this many times coarser
    bool full_resolution = false;   // always the full grid (-bath_full)
    bool smooth_bed = true;         // large grids (the estimate interpolated back): the bed of the coarse estimate is
                                    // interpolated, not the fine elevation minus the depth (steps in the water surface
                                    // of the elevation model would end up in the bed)
    //guide lines for the centre of the rivers (see "the centre lines" in FFEstimateBathymetry): the OpenStreetMap
    //waterways (river, canal; the lines burned into the routing) and the global rivers with their drainage area
    //(UPLAND_SKM), not owned
    ShapeFile * guide_osm = nullptr;
    ShapeFile * guide_rivers = nullptr;
    std::string reach_out;          //(-reachout) the river lines with the properties used for the bed (geojson/shapefile)
    GeoMapf * user_edits = nullptr;  //cells changed by the user (> 0.5: elevation shapes, building heights), never lowered;
                                    //looked up by coordinates, so it serves any grid (refinement, coarse estimate); not owned
    double slope_min_da = 1000.0;   //(-slopemin_da, for -reachout: the minimum slope of the large rivers, c A^-e)
    double slope_min_c = 0.0035, slope_min_e = 0.35;
};

namespace ffbathy
{

// the cell size in meters (x and y; grids in longitude and latitude with a local scale)
inline void CellMeters(GeoMapf * m, double & dx, double & dy)
{
    dx = std::fabs(m->cellSizeX());
    dy = std::fabs(m->cellSizeY());
    GeoProjection p = GeoProjection::FromString(m->projectionstring());
    if(p.IsValid() && !p.IsProjected())
    {
        double lat = m->north() + 0.5 * m->cellSizeY() * m->nrRows();
        dy *= 110540.0;
        dx *= 111320.0 * std::cos(lat * 3.14159265358979323846/180.0);
    }
}

// a normalized box filter (three passes, about a Gaussian) of values with weights, radius in cells
// (fill: also the cells without a weight of their own get the smoothed value; where there is none nearby from ever larger
// windows, so the values vary smoothly over the whole grid; NaN only without any weight)
inline void SmoothWeighted(std::vector<float> & val, const std::vector<float> & wgt, int rows, int cols, int rad, bool fill = false)
{
    if(rad < 1) return;
    std::vector<double> a((size_t)(rows) * cols), w((size_t)(rows) * cols);
    for(size_t i = 0; i < a.size(); i++) { w[i] = wgt[i]; a[i] = wgt[i] > 0.0f? val[i] * wgt[i] : 0.0; }
    //(a box sum along the rows, and along the columns in blocks of columns so the memory is read in order; both in
    //parallel: on grids of tens of millions of cells a column at a time was mostly waiting for memory)
    auto pass = [&](std::vector<double> & x, bool along_rows)
    {
        if(along_rows)
        {
            #pragma omp parallel
            {
                std::vector<double> b((size_t)(cols) + 1);
                #pragma omp for schedule(static)
                for(int j = 0; j < rows; j++)
                {
                    double * row = &x[(size_t)(j) * cols];
                    b[0] = 0.0;
                    for(int i = 0; i < cols; i++) b[(size_t)(i) + 1] = b[(size_t)(i)] + row[i];
                    for(int i = 0; i < cols; i++)
                    {
                        int i0 = std::max(0,i - rad), i1 = std::min(cols - 1,i + rad);
                        row[i] = b[(size_t)(i1) + 1] - b[(size_t)(i0)];
                    }
                }
            }
        }else
        {
            const int B = 64;
            #pragma omp parallel
            {
                std::vector<double> b((size_t)(rows + 1) * B);
                #pragma omp for schedule(static)
                for(int c0 = 0; c0 < cols; c0 += B)
                {
                    int nb = std::min(B,cols - c0);
                    for(int k = 0; k < nb; k++) b[(size_t)(k)] = 0.0;
                    for(int r = 0; r < rows; r++)
                    {
                        const double * src = &x[(size_t)(r) * cols + c0];
                        double * prev = &b[(size_t)(r) * B], * cur = &b[(size_t)(r + 1) * B];
                        for(int k = 0; k < nb; k++) cur[k] = prev[k] + src[k];
                    }
                    for(int r = 0; r < rows; r++)
                    {
                        int i0 = std::max(0,r - rad), i1 = std::min(rows - 1,r + rad);
                        const double * hi = &b[(size_t)(i1 + 1) * B], * lo = &b[(size_t)(i0) * B];
                        double * dst = &x[(size_t)(r) * cols + c0];
                        for(int k = 0; k < nb; k++) dst[k] = hi[k] - lo[k];
                    }
                }
            }
        }
    };
    auto box3 = [&](std::vector<double> & x)
    {
        for(int it = 0; it < 3; it++) { pass(x,true); pass(x,false); }
    };
    box3(a);
    box3(w);
    std::vector<char> cov;
    if(fill)
    {
        //(cascaded: where no weight is within reach, ever larger windows (3 times larger each step, with 5 % of the
        //share of the step before) are added, so every cell gets a value, and one that varies smoothly from the cells
        //near weights to those far from them, instead of a hole, or a patch of the value of the nearest cell with a
        //jump at its edge)
        const size_t N = a.size();
        cov.assign(N,0);
        size_t nun = 0;
        for(size_t i = 0; i < N; i++) { cov[i] = w[i] > 1e-12; nun += !cov[i]; }
        if(nun > 0)
        {
            double K = std::pow(2.0 * rad + 1.0,6.0);
            for(size_t i = 0; i < N; i++) { a[i] /= K; w[i] /= K; }
            const int rmax = std::max(rows,cols);
            double f = 1.0;
            std::vector<double> a2(N), w2(N);
            while(nun > 0 && rad < rmax)
            {
                rad = std::min(rmax,3 * rad);
                f *= 0.05;
                for(size_t i = 0; i < N; i++) { w2[i] = wgt[i]; a2[i] = wgt[i] > 0.0f? val[i] * wgt[i] : 0.0; }
                box3(a2);
                box3(w2);
                double Kr = std::pow(2.0 * rad + 1.0,6.0);
                nun = 0;
                for(size_t i = 0; i < N; i++)
                {
                    if(w2[i] > 1e-12)
                    {
                        a[i] += f * a2[i]/Kr;
                        w[i] += f * w2[i]/Kr;
                        cov[i] = 1;
                    }
                    nun += !cov[i];
                }
            }
        }
    }
    for(size_t i = 0; i < a.size(); i++)
    {
        bool ok = fill? (cov[i] && w[i] > 0.0) : w[i] > 1e-12;
        if((wgt[i] > 0.0f || fill) && ok) val[i] = (float)(a[i]/w[i]);
        else if(fill && !(wgt[i] > 0.0f)) val[i] = std::numeric_limits<float>::quiet_NaN();
    }
}

// the cells (centres) inside the polygons of all layers of a vector (lines and points are left out: water as a line has
// no width); rings even-odd, so islands stay dry; the number of polygons
inline size_t PolygonMask(GeoMapf * m, ShapeFile * sf, std::vector<char> & mask)
{
    int rows = m->nrRows(), cols = m->nrCols();
    mask.assign((size_t)(rows) * cols,0);
    std::shared_ptr<GeoCoordTransformer> tr;
    GeoProjection from = sf->GetProjection(), to = GeoProjection::FromString(m->projectionstring());
    if(!from.IsValid() || from.IsGeneric()) from = GeoProjection::GetFromEPSG(4326);
    if(to.IsValid() && !from.IsEqualTo(to)) tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
    size_t npoly = 0;
    std::vector<std::vector<LSMVector2>> rings;
    std::vector<double> xs;
    auto ring = [&](Ring * rg)
    {
        if(rg == nullptr || rg->GetVertexCount() < 3) return;
        std::vector<LSMVector2> v;
        v.reserve((size_t)(rg->GetVertexCount()));
        for(int i = 0; i < rg->GetVertexCount(); i++)
        {
            LSMVector2 p = rg->GetVertex(i);
            if(tr) p = tr->Transform(p);
            //(in cell units: column and row)
            v.push_back(LSMVector2((p.x - m->west())/m->cellSizeX(),(p.y - m->north())/m->cellSizeY()));
        }
        rings.push_back(v);
    };
    auto fill = [&]()
    {
        //even-odd over the rings of one polygon, at the cell centres
        double r0 = 1e30, r1 = -1e30;
        for(auto & v : rings) for(auto & p : v) { r0 = std::min(r0,(double)(p.y)); r1 = std::max(r1,(double)(p.y)); }
        int ra = std::max(0,(int)(std::floor(r0))), rb = std::min(rows - 1,(int)(std::ceil(r1)));
        for(int r = ra; r <= rb; r++)
        {
            double y = r + 0.5;
            xs.clear();
            for(auto & v : rings)
            {
                size_t n = v.size();
                for(size_t i = 0; i < n; i++)
                {
                    const LSMVector2 & a = v[i];
                    const LSMVector2 & b = v[(i + 1) % n];
                    if((a.y <= y && b.y > y) || (b.y <= y && a.y > y))
                    {
                        xs.push_back(a.x + (y - a.y)/(b.y - a.y) * (b.x - a.x));
                    }
                }
            }
            std::sort(xs.begin(),xs.end());
            for(size_t k = 0; k + 1 < xs.size(); k += 2)
            {
                int ca = std::max(0,(int)(std::ceil(xs[k] - 0.5))), cb = std::min(cols - 1,(int)(std::floor(xs[k + 1] - 0.5)));
                for(int c = ca; c <= cb; c++) mask[(size_t)(r) * cols + c] = 1;
            }
        }
        rings.clear();
    };
    auto polygon = [&](LSMPolygon * pl)
    {
        if(pl == nullptr) return;
        ring(pl->GetExtRing());
        for(int j = 0; j < pl->GetIntRingCount(); j++) ring(pl->GetIntRing(j));
        if(!rings.empty()) { fill(); npoly++; }
        rings.clear();
    };
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * l = sf->GetLayer(li);
        if(l == nullptr) continue;
        for(int fi = 0; fi < l->GetFeatureCount(); fi++)
        {
            Feature * f = l->GetFeature(fi);
            if(f == nullptr) continue;
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * sh = f->GetShape(si);
                if(sh == nullptr) continue;
                if(sh->GetType() == FH_SHAPE_POLYGON) polygon(static_cast<LSMPolygon *>(sh));
                else if(sh->GetType() == FH_SHAPE_MULTIPOLYGON)
                {
                    LSMMultiPolygon * mp = static_cast<LSMMultiPolygon *>(sh);
                    for(int j = 0; j < mp->GetPolygonCount(); j++) polygon(mp->GetPolygon(j));
                }
            }
        }
    }
    return npoly;
}

inline double HydraulicGeometryDepth(double W)
{
    return 0.27 * std::pow(std::max(0.0,W)/7.2,0.78);
}

} // namespace ffbathy

// the bathymetry estimate burned into dem (and other elevation models on the same grid); the depth that was cut out
// (m, 0 elsewhere) is returned, nullptr when nothing was done (no water wider than the minimum, or no water data)
//
// section_area (optional): the area of the estimated cross section (m2) of the river a water cell belongs to, for the
// 1D channels on the same grid (they then carry only what the river needs beyond it: no double counting); 0 elsewhere
inline GeoMapf * FFEstimateBathymetry(GeoMapf * dem, const FFBathyOptions & o, std::vector<GeoMapf *> also = {}, ShapeFile * water_in = nullptr, GeoMapf ** section_area = nullptr)
{
    if(section_area != nullptr) *section_area = nullptr;
    using namespace ffbathy;
    auto log = [&o](const std::string & s){ if(o.log) o.log(s); else FF_INFO(s); };
    //(a cell the user changed: its elevation is the user's, the estimated bed is not cut into it)
    auto user_edited = [&o,dem](int r, int c) -> bool
    {
        GeoMapf * m = o.user_edits;
        if(m == nullptr) return false;
        const double x = dem->west() + (c + 0.5) * dem->cellSizeX(), y = dem->north() + (r + 0.5) * dem->cellSizeY();
        const double fc = std::floor((x - m->west())/m->cellSizeX()), fr = std::floor((y - m->north())/m->cellSizeY());
        if(!(fr >= 0.0 && fc >= 0.0 && fr < m->nrRows() && fc < m->nrCols())) return false;
        const float v = m->data[(int)fr][(int)fc];
        return !pcr::isMV(v) && v > 0.5f;
    };
    if(dem == nullptr || dem->nrRows() < 3 || dem->nrCols() < 3) return nullptr;
    int rows = dem->nrRows(), cols = dem->nrCols();
    size_t N = (size_t)(rows) * cols;
    double dx, dy;
    CellMeters(dem,dx,dy);
    double cell = std::sqrt(dx * dy);

    //a large grid: the estimate on a coarser grid (block means), its depth interpolated back (see the top)
    if(!o.full_resolution && N > o.max_cells && o.max_factor >= 2)
    {
        int k = std::clamp((int)(std::ceil(std::sqrt((double)(N)/(double)(o.max_cells)))),2,o.max_factor);
        GeoMapf * coarse = dem->GetCopy0Cascade(k);
        int rc = coarse->nrRows(), ccn = coarse->nrCols();
        #pragma omp parallel for schedule(static)
        for(int r = 0; r < rc; r++)
        {
            for(int c = 0; c < ccn; c++)
            {
                double s = 0.0;
                int n = 0;
                for(int a = r * k; a < std::min(rows,(r + 1) * k); a++)
                    for(int b = c * k; b < std::min(cols,(c + 1) * k); b++)
                    {
                        float z = dem->data[a][b];
                        if(!pcr::isMV(z) && std::isfinite(z)) { s += z; n++; }
                    }
                if(n > 0) coarse->data[r][c] = (float)(s/n); else pcr::setMV(coarse->data[r][c]);
            }
        }
        FFBathyOptions oc = o;
        oc.full_resolution = true;
        //(the narrowest water in fine cells stays about the same width in meters, but at least 1.5 coarse cells)
        oc.min_width_cells = std::max(1.5,o.min_width_cells/(double)(k));
        log("Bathymetry: estimated on a " + std::to_string(k) + " times coarser grid (" + std::to_string(ccn) + " x " + std::to_string(rc) +
            " cells of " + std::to_string((int)(std::lround(cell * k))) + " m) and interpolated to the full grid (-bath_full: on the full grid)");
        GeoMapf * area_c = nullptr;
        GeoMapf * coarse_z = coarse->GetCopy();
        GeoMapf * cut_c = FFEstimateBathymetry(coarse,oc,{},water_in,section_area != nullptr? &area_c : nullptr);
        delete coarse;
        if(cut_c == nullptr)
        {
            delete coarse_z;
            if(area_c != nullptr) delete area_c;
            return nullptr;
        }
        auto cd = [&](int r, int c) -> double
        {
            r = std::clamp(r,0,rc - 1); c = std::clamp(c,0,ccn - 1);
            float v = cut_c->data[r][c];
            return (pcr::isMV(v) || !std::isfinite(v))? 0.0 : std::max(0.0,(double)(v));
        };
        auto catmull = [](double p0, double p1, double p2, double p3, double t)
        {
            return p1 + 0.5 * t * (p2 - p0 + t * (2.0 * p0 - 5.0 * p1 + 4.0 * p2 - p3 + t * (3.0 * (p1 - p2) + p3 - p0)));
        };
        GeoMapf * cut = dem->GetCopy0();
        GeoMapf * area = section_area != nullptr? dem->GetCopy0() : nullptr;
        size_t ncut = 0;
        double vol = 0.0;
        #pragma omp parallel for schedule(static) reduction(+:ncut,vol)
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                cut->data[r][c] = 0.0f;
                if(area != nullptr) area->data[r][c] = 0.0f;
                //(the place on the coarse grid, measured from the centre of its first cell)
                double fr = (r + 0.5)/k - 0.5, fc = (c + 0.5)/k - 0.5;
                int r0 = (int)(std::floor(fr)), c0 = (int)(std::floor(fc));
                double tr = fr - r0, tc = fc - c0;
                double near4[4] = {cd(r0,c0),cd(r0,c0 + 1),cd(r0 + 1,c0),cd(r0 + 1,c0 + 1)};
                double lo = std::min({near4[0],near4[1],near4[2],near4[3]}), hi = std::max({near4[0],near4[1],near4[2],near4[3]});
                if(!(hi > 0.01)) continue;
                //(the bank between the coarse cells: the water where the interpolated share of wet coarse cells is at least
                //a half, not every fine cell next to a wet coarse cell, which would widen the water by up to a coarse cell)
                double wf = (1 - tr) * ((1 - tc) * (near4[0] > 0.01) + tc * (near4[1] > 0.01)) + tr * ((1 - tc) * (near4[2] > 0.01) + tc * (near4[3] > 0.01));
                if(wf < 0.5) continue;
                double rowv[4];
                for(int i = 0; i < 4; i++)
                {
                    rowv[i] = catmull(cd(r0 - 1 + i,c0 - 1),cd(r0 - 1 + i,c0),cd(r0 - 1 + i,c0 + 1),cd(r0 - 1 + i,c0 + 2),tc);
                }
                //(no overshoot: between the depths of the four nearest coarse cells)
                double d = std::clamp(catmull(rowv[0],rowv[1],rowv[2],rowv[3],tr),lo,hi);
                if(area != nullptr && area_c != nullptr)
                {
                    int rn = std::clamp((int)(std::lround(fr)),0,rc - 1), cn = std::clamp((int)(std::lround(fc)),0,ccn - 1);
                    float av = area_c->data[rn][cn];
                    if(!pcr::isMV(av) && std::isfinite(av)) area->data[r][c] = av;
                }
                if(!(d > 0.01)) continue;
                float z = dem->data[r][c];
                if(pcr::isMV(z) || !std::isfinite(z) || user_edited(r,c)) continue;
                cut->data[r][c] = (float)(d);
            }
        }
        //the bed itself from the coarse estimate (its elevation minus its cut, where it cut), interpolated (bilinear,
        //only between coarse cells that cut): the coarse bed is the smoothed water surface minus the depth, so steps in
        //the water surface of the elevation model (tiles, sources, flattened water) do not end up in the bed, as they
        //would with the fine elevation minus the interpolated depth. Never above the elevation model.
        auto bedc = [&](int r, int c, double & bed) -> bool
        {
            double fr = (r + 0.5)/k - 0.5, fc = (c + 0.5)/k - 0.5;
            int r0 = (int)(std::floor(fr)), c0 = (int)(std::floor(fc));
            double tr = fr - r0, tc = fc - c0, sw = 0.0, sv = 0.0;
            for(int a = 0; a < 2; a++)
                for(int b = 0; b < 2; b++)
                {
                    int rr = std::clamp(r0 + a,0,rc - 1), cc = std::clamp(c0 + b,0,ccn - 1);
                    float cv = cut_c->data[rr][cc], zv = coarse_z->data[rr][cc];
                    if(pcr::isMV(cv) || !(cv > 0.01f) || pcr::isMV(zv) || !std::isfinite(zv)) continue;
                    double w = (a? tr : 1.0 - tr) * (b? tc : 1.0 - tc) + 1e-9;
                    sw += w; sv += w * ((double)(zv) - cv);
                }
            if(!(sw > 0.0)) return false;
            bed = sv/sw;
            return true;
        };
        #pragma omp parallel for schedule(static) reduction(+:ncut,vol)
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                float d = cut->data[r][c];
                if(!(d > 0.01f)) continue;
                double z = dem->data[r][c];
                double bed = z - d, bi = 0.0;
                //(not on land inside the water, such as a bridge, well above the water surface: there the depth below
                //its own elevation, as before)
                if(o.smooth_bed && bedc(r,c,bi) && z <= bi + d + 2.0) bed = std::min(z,bi);
                if(!(z - bed > 0.01))
                {
                    cut->data[r][c] = 0.0f;
                    continue;
                }
                cut->data[r][c] = (float)(z - bed);
                dem->data[r][c] = (float)(bed);
                for(GeoMapf * m : also)
                {
                    if(m != nullptr && m->nrRows() == rows && m->nrCols() == cols && !pcr::isMV(m->data[r][c]))
                    {
                        m->data[r][c] = std::min(m->data[r][c],(float)(bed));
                    }
                }
                ncut++;
                vol += (z - bed) * dx * dy;
            }
        }
        delete coarse_z;
        delete cut_c;
        if(area_c != nullptr) delete area_c;
        log("Bathymetry: " + std::to_string(ncut) + " cells of the full grid lowered (" + std::to_string((long long)(vol)) + " m3)");
        if(ncut == 0)
        {
            delete cut;
            if(area != nullptr) delete area;
            return nullptr;
        }
        if(section_area != nullptr) *section_area = area;
        return cut;
    }

    //the SWOT/SWORD reaches (swot_bathy_v1.pmtiles): the depth factor and shape of the cross sections, and the width
    //of the rivers where there are no water areas (large areas)
    std::vector<char> lsite;
    std::vector<float> lf, lr, lw, dl;
    std::vector<int> nl;
    bool have_swot = false;
    //(each reach piece of the tiles: its line, cells and values; for the reach level decisions and -reachout)
    struct SwotReach
    {
        std::vector<std::vector<LSMVector2>> lines;
        std::vector<size_t> cells;
        float w = 0.0f, f = 1.0f, r = 2.0f;
        bool dup = false, mapped = false;
        size_t nband = 0;
    };
    std::vector<SwotReach> swr;
    std::vector<int> lreach;
    if(o.use_swot)
    {
        ShapeFile * sw = nullptr;
        try
        {
            sw = FFFetchPMTiles(dem,o.swot_url,{4,5,6,7,8,9,10},o.token,1.5,1.0);
        }catch(...)
        {
            sw = nullptr;
        }
        if(sw != nullptr && sw->GetFeatureCount() > 0)
        {
            lsite.assign(N,0);
            lf.assign(N,1.0f);
            lr.assign(N,2.0f);
            lw.assign(N,0.0f);
            lreach.assign(N,-1);
        //the reach lines on the grid (a site every half cell), with the factor and shape of their reach
        std::shared_ptr<GeoCoordTransformer> tr;
        GeoProjection from = sw->GetProjection(), to = GeoProjection::FromString(dem->projectionstring());
        if(!from.IsValid()) from = GeoProjection::GetFromEPSG(4326);
        if(to.IsValid() && !from.IsEqualTo(to)) tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
        for(int li = 0; li < sw->GetLayerCount(); li++)
        {
            ShapeLayer * l = sw->GetLayer(li);
            if(l == nullptr) continue;
            int i_f0 = l->GetAttributeIndex("f0"), i_f1 = l->GetAttributeIndex("f1"), i_r0 = l->GetAttributeIndex("r0"), i_r1 = l->GetAttributeIndex("r1"), i_lk = l->GetAttributeIndex("lk"), i_w = l->GetAttributeIndex("w"), i_wm = l->GetAttributeIndex("wmax");
            if(i_f0 < 0 || i_f1 < 0) continue;
            for(int fi = 0; fi < l->GetFeatureCount(); fi++)
            {
                Feature * f = l->GetFeature(fi);
                if(f == nullptr) continue;
                auto num = [&](int a, double def){ if(a < 0) return def; char * e = nullptr; std::string s = l->GetAttributeValue(a,f); double v = std::strtod(s.c_str(),&e); return (e != s.c_str() && std::isfinite(v))? v : def; };
                if(num(i_lk,0.0) == 1.0) continue;   //(lakes: no river cross section)
                //(the reach pieces of the tiles have lost their ends: the mean of the two ends, smoothed later)
                //(robust: values that are missing or far off fall back to hydraulic geometry and a parabola,
                //the others are limited to a realistic range)
                auto good = [](double v, double lo, double hi){ return std::isfinite(v) && v >= lo && v <= hi; };
                double f0 = num(i_f0,1.0), f1 = num(i_f1,1.0), r0 = num(i_r0,2.0), r1 = num(i_r1,2.0);
                if(!good(f0,0.05,20.0)) f0 = good(f1,0.05,20.0)? f1 : 1.0;
                if(!good(f1,0.05,20.0)) f1 = f0;
                if(!good(r0,1.0,20.0)) r0 = good(r1,1.0,20.0)? r1 : 2.0;
                if(!good(r1,1.0,20.0)) r1 = r0;
                float fv = (float)(std::clamp(0.5 * (f0 + f1),0.33,3.0));
                float rv = (float)(std::clamp(0.5 * (r0 + r1),1.5,6.0));
                //(the width of the reach, for the water when there are no water areas: missing or far off widths
                //are left out)
                double wv = num(i_w,-1.0);
                if(!good(wv,10.0,20000.0)) wv = num(i_wm,-1.0);
                if(!good(wv,10.0,20000.0)) wv = 0.0;
                const int rid = (int)(swr.size());
                swr.emplace_back();
                swr.back().w = (float)(wv);
                swr.back().f = fv;
                swr.back().r = rv;
                for(int si = 0; si < f->GetShapeCount(); si++)
                {
                    LSMShape * s = f->GetShape(si);
                    if(s == nullptr) continue;
                    int nv = s->GetVertexCount();
                    swr[(size_t)(rid)].lines.emplace_back();
                    for(int k = 0; k + 1 < nv; k++)
                    {
                        LSMVector2 a = s->GetVertex(k), b = s->GetVertex(k + 1);
                        if(tr) { a = tr->Transform(a); b = tr->Transform(b); }
                        if(k == 0) swr[(size_t)(rid)].lines.back().push_back(a);
                        swr[(size_t)(rid)].lines.back().push_back(b);
                        double len = std::hypot((b.x - a.x)/dem->cellSizeX(),(b.y - a.y)/dem->cellSizeY());
                        int steps = std::max(1,(int)(std::ceil(len * 2.0)));
                        for(int t = 0; t <= steps; t++)
                        {
                            double x = a.x + (b.x - a.x) * t/steps, y = a.y + (b.y - a.y) * t/steps;
                            int c = (int)(std::floor((x - dem->west())/dem->cellSizeX())), r = (int)(std::floor((y - dem->north())/dem->cellSizeY()));
                            if(r < 0 || c < 0 || r >= rows || c >= cols) continue;
                            size_t i = (size_t)(r) * cols + c;
                            lsite[i] = 1;
                            lf[i] = fv;
                            lr[i] = rv;
                            lw[i] = (float)(wv);
                            if(lreach[i] != rid) swr[(size_t)(rid)].cells.push_back(i);
                            lreach[i] = rid;
                        }
                    }
                }
            }
        }
            size_t nsite = 0;
            for(char v : lsite) nsite += v;
            if(nsite > 0)
            {
                griddist::NearestSite(lsite,rows,cols,dx,dy,nl,dl);
                have_swot = true;
            }
        }
        if(sw) { sw->Destroy(); delete sw; }
        if(!have_swot) log("Bathymetry: no SWOT reaches here (or they could not be downloaded), hydraulic geometry only");
    }

    //the centre lines: the OpenStreetMap rivers and canals (the lines also burned into the routing, so the bed and the
    //routing follow the same line). The lines are cut into pieces of about 1.5 km and every decision is made for a whole
    //piece, not per cell (per cell the nearest SWOT point, and so the width, flips along a river and with the grid):
    // - the drainage area of a piece: the median of the nearest global river (within 1 km, UPLAND_SKM) along it, the
    //   expected width from it (bankfull discharge about 0.5 A^0.75, width 7.2 Q^0.5)
    // - the SWOT reaches along it (within search_m): the median width, depth factor and shape; used when that width is
    //   within a factor 2.5 of the expected width (the same river), or, without a drainage area, when they lie within
    //   300 m; else the expected width
    // - smoothed: the length weighted median over the pieces of the same river (similar drainage area or width) within
    //   5 widths (1.5 - 5 km); where most of them have a SWOT reach, the SWOT values of those
    //SWOT reaches without an OpenStreetMap river keep their own line; a SWOT reach that runs mostly along an
    //OpenStreetMap river is that river (no second band next to it).
    struct GPiece
    {
        std::vector<LSMVector2> pts;    //(the line, in the coordinates of the elevation model)
        std::vector<size_t> cells;
        std::string type, name;
        double len = 0.0, cx = 0.0, cy = 0.0;   //(meters; the centre in meters from the north west corner)
        double da = -1.0, wexp = 0.0, ws = -1.0, sdist = -1.0;
        double f = 1.0, r = 2.0, w_raw = 0.0, w = 0.0;
        int nsw = 0, matched = 0;       //(0: none, 1: a SWOT reach of the same size, 2: from the pieces around it)
        int m0 = 0;                     //(before smoothing: the smoothing reads only these, independent of the order)
        double f0 = 1.0, r0 = 2.0;
        bool mapped = false;
        size_t nband = 0;
    };
    std::vector<GPiece> gp;
    std::vector<char> gsite;
    std::vector<int> ng, gpid;
    std::vector<float> dg, gw, gf, gr;
    std::vector<char> gm;
    bool have_guide = false;
    size_t n_gmatch = 0, n_gnb = 0;
    auto wmedian = [](std::vector<std::pair<double,double>> & v) -> double
    {
        //(value, weight)
        if(v.empty()) return 0.0;
        std::sort(v.begin(),v.end());
        double tot = 0.0;
        for(auto & e : v) tot += std::max(1e-9,e.second);
        double acc = 0.0;
        for(auto & e : v)
        {
            acc += std::max(1e-9,e.second);
            if(acc >= 0.5 * tot) return e.first;
        }
        return v.back().first;
    };
    auto median = [](std::vector<double> & v) -> double
    {
        if(v.empty()) return -1.0;
        size_t m = v.size()/2;
        std::nth_element(v.begin(),v.begin() + (long)(m),v.end());
        return v[m];
    };
    auto transformer = [&](ShapeFile * sf) -> std::shared_ptr<GeoCoordTransformer>
    {
        std::shared_ptr<GeoCoordTransformer> t;
        GeoProjection from = sf->GetProjection(), to = GeoProjection::FromString(dem->projectionstring());
        if(from.IsValid() && to.IsValid() && !from.IsEqualTo(to)) t = GeoCoordTransformer::GetCoordTransformerSP(from,to);
        return t;
    };
    const double csx = dem->cellSizeX(), csy = dem->cellSizeY();
    auto cell_of = [&](const LSMVector2 & q, size_t & i) -> bool
    {
        double fc = std::floor((q.x - dem->west())/csx), fr = std::floor((q.y - dem->north())/csy);
        if(!std::isfinite(fc) || !std::isfinite(fr) || fr < 0.0 || fc < 0.0 || fr >= rows || fc >= cols) return false;
        i = (size_t)(fr) * cols + (size_t)(fc);
        return true;
    };
    if(o.guide_osm != nullptr)
    {
        const double piece_m = 1500.0;
        gsite.assign(N,0);
        gpid.assign(N,-1);
        std::shared_ptr<GeoCoordTransformer> trl = transformer(o.guide_osm);
        for(int li = 0; li < o.guide_osm->GetLayerCount(); li++)
        {
            ShapeLayer * l = o.guide_osm->GetLayer(li);
            if(l == nullptr) continue;
            int ia = l->GetAttributeIndex("waterway");
            if(ia < 0) ia = l->GetAttributeIndex("kind");
            if(ia < 0) ia = l->GetAttributeIndex("class");
            int in = l->GetAttributeIndex("name");
            for(int fi = 0; fi < l->GetFeatureCount(); fi++)
            {
                Feature * f = l->GetFeature(fi);
                if(f == nullptr) continue;
                std::string type = ia < 0? std::string("") : l->GetAttributeValue(ia,f);
                if(ia >= 0 && !(type == "river" || type == "canal" || type == "tidal_channel")) continue;
                std::string name = in < 0? std::string("") : l->GetAttributeValue(in,f);
                for(int si = 0; si < f->GetShapeCount(); si++)
                {
                    LSMShape * sh = f->GetShape(si);
                    if(sh == nullptr) continue;
                    int nv = sh->GetVertexCount();
                    if(nv < 2) continue;
                    GPiece cur;
                    cur.type = type;
                    cur.name = name;
                    auto flush = [&]()
                    {
                        if(cur.pts.size() >= 2 && !cur.cells.empty())
                        {
                            int pid = (int)(gp.size());
                            for(size_t c : cur.cells) { gpid[c] = pid; gsite[c] = 1; }
                            gp.push_back(cur);
                        }
                        LSMVector2 last = cur.pts.empty()? LSMVector2(0.0,0.0) : cur.pts.back();
                        bool had = !cur.pts.empty();
                        cur = GPiece();
                        cur.type = type;
                        cur.name = name;
                        if(had) cur.pts.push_back(last);
                    };
                    auto add_pt = [&](const LSMVector2 & q)
                    {
                        size_t i = 0;
                        if(cur.pts.empty())
                        {
                            if(cell_of(q,i)) cur.cells.push_back(i);
                            cur.pts.push_back(q);
                            return;
                        }
                        LSMVector2 a = cur.pts.back();
                        double gx = (q.x - a.x)/csx, gy = (q.y - a.y)/csy;
                        double lg = std::hypot(gx,gy);
                        if(!std::isfinite(lg)) return;
                        cur.len += std::hypot(gx * dx,gy * dy);
                        int steps = std::max(1,(int)(std::ceil(std::min(1.0e6,lg) * 2.0)));
                        for(int t = 1; t <= steps; t++)
                        {
                            LSMVector2 m(a.x + (q.x - a.x) * t/steps,a.y + (q.y - a.y) * t/steps);
                            if(cell_of(m,i) && (cur.cells.empty() || cur.cells.back() != i)) cur.cells.push_back(i);
                        }
                        cur.pts.push_back(q);
                    };
                    LSMVector2 prev = sh->GetVertex(0);
                    if(trl) prev = trl->Transform(prev);
                    add_pt(prev);
                    for(int k = 1; k < nv; k++)
                    {
                        LSMVector2 q = sh->GetVertex(k);
                        if(trl) q = trl->Transform(q);
                        double lm = std::hypot((q.x - prev.x)/csx * dx,(q.y - prev.y)/csy * dy);
                        if(!std::isfinite(lm)) { prev = q; continue; }
                        //(long segments in steps of a quarter piece, so the pieces are cut close to their length)
                        int nsub = std::clamp((int)(std::ceil(lm/(0.25 * piece_m))),1,10000);
                        for(int t = 1; t <= nsub; t++)
                        {
                            add_pt(LSMVector2(prev.x + (q.x - prev.x) * t/nsub,prev.y + (q.y - prev.y) * t/nsub));
                            if(cur.len >= piece_m) flush();
                        }
                        prev = q;
                    }
                    //(a short remainder joins the previous piece of this line)
                    if(cur.pts.size() >= 2 && !cur.cells.empty())
                    {
                        if(cur.len < 0.33 * piece_m && !gp.empty() && gp.back().name == name && gp.back().type == type &&
                           gp.back().pts.size() >= 1 && cur.pts.size() >= 1 &&
                           gp.back().pts.back().x == cur.pts.front().x && gp.back().pts.back().y == cur.pts.front().y)
                        {
                            GPiece & pb = gp.back();
                            int pid = (int)(gp.size()) - 1;
                            for(size_t k = 1; k < cur.pts.size(); k++) pb.pts.push_back(cur.pts[k]);
                            for(size_t c : cur.cells) { pb.cells.push_back(c); gpid[c] = pid; gsite[c] = 1; }
                            pb.len += cur.len;
                        }else
                        {
                            flush();
                        }
                    }
                }
            }
        }
        if(!gp.empty())
        {
            //(the drainage area of the global rivers, km2)
            std::vector<char> rsite(N,0);
            std::vector<float> rda(N,-1.0f);
            bool have_da = false;
            if(o.guide_rivers != nullptr)
            {
                std::shared_ptr<GeoCoordTransformer> trr = transformer(o.guide_rivers);
                for(int li = 0; li < o.guide_rivers->GetLayerCount(); li++)
                {
                    ShapeLayer * l = o.guide_rivers->GetLayer(li);
                    if(l == nullptr) continue;
                    int ia = l->GetAttributeIndex("UPLAND_SKM");
                    if(ia < 0) continue;
                    for(int fi = 0; fi < l->GetFeatureCount(); fi++)
                    {
                        Feature * f = l->GetFeature(fi);
                        if(f == nullptr) continue;
                        char * e = nullptr;
                        std::string sv = l->GetAttributeValue(ia,f);
                        double v = std::strtod(sv.c_str(),&e);
                        if(e == sv.c_str() || !std::isfinite(v) || !(v > 0.0)) continue;
                        for(int si = 0; si < f->GetShapeCount(); si++)
                        {
                            LSMShape * sh = f->GetShape(si);
                            if(sh == nullptr) continue;
                            int nv = sh->GetVertexCount();
                            for(int k = 0; k + 1 < nv; k++)
                            {
                                LSMVector2 a = sh->GetVertex(k), b = sh->GetVertex(k + 1);
                                if(trr) { a = trr->Transform(a); b = trr->Transform(b); }
                                double lg = std::hypot((b.x - a.x)/csx,(b.y - a.y)/csy);
                                if(!std::isfinite(lg)) continue;
                                int steps = std::max(1,(int)(std::ceil(std::min(1.0e6,lg) * 2.0)));
                                for(int t = 0; t <= steps; t++)
                                {
                                    size_t i = 0;
                                    if(!cell_of(LSMVector2(a.x + (b.x - a.x) * t/steps,a.y + (b.y - a.y) * t/steps),i)) continue;
                                    rsite[i] = 1;
                                    rda[i] = std::max(rda[i],(float)(v));
                                    have_da = true;
                                }
                            }
                        }
                    }
                }
            }
            std::vector<int> nr;
            std::vector<float> drr;
            if(have_da) griddist::NearestSite(rsite,rows,cols,dx,dy,nr,drr);
            //(each piece: drainage area, expected width, the SWOT reaches along it)
            for(GPiece & p : gp)
            {
                double sx = 0.0, sy = 0.0;
                std::vector<double> das, wss, fss, rss, dss;
                for(size_t c : p.cells)
                {
                    sx += (double)(c % (size_t)(cols)) * dx;
                    sy += (double)(c / (size_t)(cols)) * dy;
                    if(have_da && nr[c] >= 0 && drr[c] <= 1000.0) das.push_back(rda[(size_t)(nr[c])]);
                    if(have_swot && nl[c] >= 0 && dl[c] <= o.search_m)
                    {
                        size_t q = (size_t)(nl[c]);
                        dss.push_back(dl[c]);
                        if(lw[q] > 0.0f) wss.push_back(lw[q]);
                        fss.push_back(lf[q]);
                        rss.push_back(lr[q]);
                    }
                }
                p.cx = sx/(double)(p.cells.size());
                p.cy = sy/(double)(p.cells.size());
                p.da = median(das);
                if(p.da > 0.0) p.wexp = std::min(5000.0,7.2 * std::sqrt(0.5 * std::pow(p.da,0.75)));
                p.nsw = (int)(dss.size());
                p.sdist = median(dss);
                p.ws = median(wss);
                bool matched = false;
                if(p.ws > 0.0)
                {
                    if(p.wexp > 0.0) matched = p.ws >= p.wexp/2.5 && p.ws <= p.wexp * 2.5;
                    else matched = p.sdist <= 300.0;
                }
                if(matched)
                {
                    p.matched = 1;
                    p.w_raw = p.ws;
                    p.f = median(fss);
                    p.r = median(rss);
                }else
                {
                    p.w_raw = p.wexp;
                }
                if(!std::isfinite(p.w_raw) || p.w_raw < 0.0) p.w_raw = 0.0;
                p.w_raw = std::min(p.w_raw,5000.0);
                if(!std::isfinite(p.f) || p.f <= 0.0) p.f = 1.0;
                if(!std::isfinite(p.r) || p.r <= 0.0) p.r = 2.0;
            }
            for(GPiece & p : gp) { p.m0 = p.matched; p.f0 = p.f; p.r0 = p.r; }
            //(smoothed over the pieces of the same river nearby: buckets of 5 km)
            const double bk = 5000.0;
            auto key = [&](long long a, long long b){ return a * 1000003LL + b; };
            std::unordered_map<long long,std::vector<int>> buckets;
            for(int k = 0; k < (int)(gp.size()); k++) buckets[key((long long)(std::floor(gp[(size_t)k].cx/bk)),(long long)(std::floor(gp[(size_t)k].cy/bk)))].push_back(k);
            auto same = [](const GPiece & a, const GPiece & b) -> bool
            {
                if(a.da > 0.0 && b.da > 0.0) return std::max(a.da,b.da) <= 2.0 * std::min(a.da,b.da);
                if(a.w_raw > 0.0 && b.w_raw > 0.0) return std::max(a.w_raw,b.w_raw) <= 2.5 * std::min(a.w_raw,b.w_raw);
                return false;
            };
            for(size_t k = 0; k < gp.size(); k++)
            {
                GPiece & p = gp[k];
                if(!(p.w_raw > 0.0)) { p.w = 0.0; continue; }
                double R = std::clamp(5.0 * p.w_raw,1500.0,5000.0);
                long long bx = (long long)(std::floor(p.cx/bk)), by = (long long)(std::floor(p.cy/bk));
                std::vector<std::pair<double,double>> wa, wm, fm, rm;
                double lm = 0.0, lt = 0.0;
                for(long long ox = -1; ox <= 1; ox++)
                {
                    for(long long oy = -1; oy <= 1; oy++)
                    {
                        auto it = buckets.find(key(bx + ox,by + oy));
                        if(it == buckets.end()) continue;
                        for(int qk : it->second)
                        {
                            const GPiece & q = gp[(size_t)(qk)];
                            if(!(q.w_raw > 0.0)) continue;
                            if((size_t)(qk) != k && (std::hypot(q.cx - p.cx,q.cy - p.cy) > R || !same(p,q))) continue;
                            double wt = std::max(1.0,q.len);
                            wa.push_back({q.w_raw,wt});
                            lt += wt;
                            if(q.m0 == 1)
                            {
                                lm += wt;
                                wm.push_back({q.w_raw,wt});
                                fm.push_back({q.f0,wt});
                                rm.push_back({q.r0,wt});
                            }
                        }
                    }
                }
                if(lt > 0.0 && lm >= 0.5 * lt)
                {
                    p.w = wmedian(wm);
                    p.f = wmedian(fm);
                    p.r = wmedian(rm);
                    if(p.matched == 0) { p.matched = 2; n_gnb++; }
                }else
                {
                    p.w = wmedian(wa);
                    if(p.matched == 1) { p.f = 1.0; p.r = 2.0; p.matched = 0; }
                }
                if(!std::isfinite(p.w) || p.w < 0.0) p.w = 0.0;
                p.w = std::min(p.w,5000.0);
            }
            gw.assign(N,0.0f); gf.assign(N,1.0f); gr.assign(N,2.0f); gm.assign(N,0);
            for(GPiece & p : gp)
            {
                if(p.matched == 1) n_gmatch++;
                for(size_t c : p.cells)
                {
                    gw[c] = (float)(p.w);
                    gf[c] = (float)(p.f);
                    gr[c] = (float)(p.r);
                    gm[c] = p.matched > 0? 1 : 0;
                }
            }
            griddist::NearestSite(gsite,rows,cols,dx,dy,ng,dg);
            have_guide = true;
        }
    }

    //1. the permanent water: the bands of the river widths around the centre lines (the OpenStreetMap rivers with their
    //matched width, elsewhere the SWOT reaches), plus the water areas of OpenStreetMap (natural=water, riverbanks; one
    //zoom level of the tiles, lower for larger areas) or given ones
    std::vector<char> poly(N,0);
    size_t npoly = 0, nfeat = 0;
    std::string sources;
    auto add_water = [&](ShapeFile * w, const std::string & what)
    {
        if(w == nullptr) return;
        nfeat += (size_t)(std::max(0,w->GetFeatureCount()));
        std::vector<char> m;
        size_t n = PolygonMask(dem,w,m);
        if(n > 0)
        {
            for(size_t i = 0; i < N; i++) poly[i] = poly[i] || m[i];
            npoly += n;
            sources += (sources.empty()? "" : ", ") + what + " (" + std::to_string(n) + " polygons)";
        }
    };
    if(water_in != nullptr)
    {
        add_water(water_in,"given water areas");
    }
    if(o.use_osm_water)
    {
        //(the zoom level from the extent: zoom 15 up to osm_max_extent_m, one lower per doubling)
        double ext = std::max(rows * dy,cols * dx);
        int zoom = 15;
        if(std::isfinite(ext) && ext > o.osm_max_extent_m && o.osm_max_extent_m > 0.0)
        {
            zoom = 15 - (int)(std::ceil(std::log2(ext/o.osm_max_extent_m) - 1e-9));
        }
        //(and no finer than the cells need: coordinates finer than a cell, one level finer for safety, see
        //FFVectorZoomForCell)
        {
            std::vector<int> avail;
            for(int z = std::clamp(o.osm_min_zoom,0,15); z <= 15; z++) avail.push_back(z);
            zoom = std::min(zoom,FFVectorZoomForCell(cell,avail));
        }
        zoom = std::clamp(zoom,std::clamp(o.osm_min_zoom,0,15),15);
        if(zoom < 15) log("Bathymetry: OpenStreetMap water areas from zoom level " + std::to_string(zoom) + " (cells of " + std::to_string((int)(std::lround(cell))) + " m, an area of " + std::to_string((int)(std::lround(ext/1000.0))) + " km; small water areas are not in these tiles)");
        ShapeFile * osm = nullptr;
        try
        {
            osm = FFFetchPMTiles(dem,o.osm_url,{zoom},o.token,1.0,1.0);
        }catch(...)
        {
            osm = nullptr;
        }
        if(osm != nullptr)
        {
            ShapeFile * wl = GetVectorLayerByName(osm,"water");
            add_water(wl,"OpenStreetMap water");
            if(wl) { wl->Destroy(); delete wl; }
            osm->Destroy();
            delete osm;
        }
    }
    if(have_swot || have_guide)
    {
        //bands of the river width around the centre lines, always, with the water areas added to them (the areas add
        //side arms, lakes and estuaries; where an area covers only part of a river the band keeps the bed continuous):
        //the OpenStreetMap river pieces with their width, and the SWOT reaches with their width that do not run along an
        //OpenStreetMap river. (mapped_area in -reachout: most of the line within half its width and two cells of an area)
        std::vector<int> np_;
        std::vector<float> dpoly;
        bool have_poly = npoly > 0;
        if(have_poly) griddist::NearestSite(poly,rows,cols,dx,dy,np_,dpoly);
        const double cellm = std::max(dx,dy);
        auto mostly_mapped = [&](const std::vector<size_t> & cells, double w) -> bool
        {
            if(!have_poly || cells.empty()) return false;
            size_t n = 0;
            for(size_t c : cells) if(np_[c] >= 0 && dpoly[c] <= 0.5 * w + 2.0 * cellm) n++;
            return 2 * n >= cells.size();
        };
        for(GPiece & p : gp) p.mapped = p.w > 0.0 && mostly_mapped(p.cells,p.w);
        size_t ndup = 0;
        for(SwotReach & sr : swr)
        {
            if(!(sr.w > 0.0f) || sr.cells.empty()) continue;
            sr.mapped = mostly_mapped(sr.cells,sr.w);
            if(have_guide)
            {
                size_t n = 0;
                for(size_t c : sr.cells) if(ng[c] >= 0 && dg[c] <= sr.w + 500.0f) n++;
                sr.dup = 2 * n >= sr.cells.size();
                ndup += sr.dup? 1 : 0;
            }
        }
        size_t nadd = 0, nadd_g = 0;
        for(size_t i = 0; i < N; i++)
        {
            if(poly[i]) continue;
            if(have_guide && ng[i] >= 0)
            {
                size_t g = (size_t)(ng[i]);
                float w = gw[g];
                if(w > 0.0f && dg[i] <= 0.5f * w)
                {
                    int pid = gpid[g];
                    poly[i] = 1;
                    nadd_g++;
                    if(pid >= 0) gp[(size_t)(pid)].nband++;
                    continue;
                }
            }
            if(have_swot && nl[i] >= 0)
            {
                size_t si = (size_t)(nl[i]);
                float w = lw[si];
                if(!(w > 0.0f) || dl[i] > 0.5f * w) continue;
                int rid = lreach.empty()? -1 : lreach[si];
                if(rid >= 0 && swr[(size_t)(rid)].dup) continue;
                //(and not right next to an OpenStreetMap river)
                if(have_guide && ng[si] >= 0 && dg[si] <= std::max(300.0f,w)) continue;
                poly[i] = 1;
                nadd++;
                if(rid >= 0) swr[(size_t)(rid)].nband++;
            }
        }
        if(have_guide)
        {
            log("Bathymetry: " + std::to_string(gp.size()) + " OpenStreetMap river pieces (about 1.5 km): " + std::to_string(n_gmatch) +
                " with a SWOT reach of the same size, " + std::to_string(n_gnb) + " with the SWOT values of the pieces around them, the rest hydraulic geometry from the drainage area; " +
                std::to_string(ndup) + " SWOT reach pieces along them not used as separate rivers");
        }
        if(nadd_g > 0) sources += (sources.empty()? "" : ", ") + std::string("river widths around the OpenStreetMap rivers (") + std::to_string(nadd_g) + " cells)";
        if(nadd > 0) sources += (sources.empty()? "" : ", ") + std::string("SWOT reach widths (") + std::to_string(nadd) + " cells)";
        npoly += (nadd + nadd_g) > 0? 1 : 0;
    }
    //-reachout: the river lines with the properties used for the bed (and the OpenStreetMap lines burned into the routing)
    if(!o.reach_out.empty())
    {
        try
        {
            ShapeFile * sfo = new ShapeFile();
            sfo->SetProjection(GeoProjection::FromString(dem->projectionstring()));
            ShapeLayer * l = new ShapeLayer();
            l->SetType(FH_SHAPE_LINE);
            l->SetName("reaches");
            int a_src = l->AddAttribute("source",ATTRIBUTE_TYPE_STRING);
            int a_type = l->AddAttribute("type",ATTRIBUTE_TYPE_STRING);
            int a_name = l->AddAttribute("name",ATTRIBUTE_TYPE_STRING);
            int a_len = l->AddAttribute("length_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_da = l->AddAttribute("area_km2",ATTRIBUTE_TYPE_FLOAT64);
            int a_we = l->AddAttribute("width_exp_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_ws = l->AddAttribute("swot_width_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_sn = l->AddAttribute("swot_cells",ATTRIBUTE_TYPE_FLOAT64);
            int a_sd = l->AddAttribute("swot_dist_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_m = l->AddAttribute("match",ATTRIBUTE_TYPE_FLOAT64);
            int a_wr = l->AddAttribute("width_piece_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_w = l->AddAttribute("width_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_f = l->AddAttribute("depth_fac",ATTRIBUTE_TYPE_FLOAT64);
            int a_r = l->AddAttribute("shape",ATTRIBUTE_TYPE_FLOAT64);
            int a_d = l->AddAttribute("depth_bf_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_b = l->AddAttribute("burn_m",ATTRIBUTE_TYPE_FLOAT64);
            int a_ma = l->AddAttribute("mapped_area",ATTRIBUTE_TYPE_FLOAT64);
            int a_dup = l->AddAttribute("dup_of_osm",ATTRIBUTE_TYPE_FLOAT64);
            int a_nb = l->AddAttribute("band_cells",ATTRIBUTE_TYPE_FLOAT64);
            int a_sm = l->AddAttribute("slope_min",ATTRIBUTE_TYPE_FLOAT64);
            auto depth_of = [&](double W, double f) -> double
            {
                if(!(W > 0.0)) return 0.0;
                double D = HydraulicGeometryDepth(std::min(W,o.max_width_hg)) * f * o.mult;
                if(!std::isfinite(D)) D = 0.0;
                D = std::min(D,0.2 * W * std::max(1.0,o.mult));
                return std::clamp(D,std::min(0.3,0.05 * W) * std::min(1.0,o.mult),o.max_depth);
            };
            auto add_line = [&](const std::vector<LSMVector2> & pts) -> int
            {
                if(pts.size() < 2) return -1;
                Feature * f = new Feature();
                LSMLine * ln = new LSMLine();
                for(const LSMVector2 & q : pts) ln->AddVertex(q.x,q.y);
                f->AddShape(ln);
                return l->AddFeature(f);
            };
            for(const GPiece & p : gp)
            {
                int id = add_line(p.pts);
                if(id < 0) continue;
                double burn = (p.type == "river" || p.type == "canal")? 1.0 : (p.type == "tidal_channel"? 0.5 : 0.5);
                l->SetFeatureAttribute(id,a_src,std::string("osm"));
                l->SetFeatureAttribute(id,a_type,p.type);
                l->SetFeatureAttribute(id,a_name,p.name);
                l->SetFeatureAttribute(id,a_len,p.len);
                l->SetFeatureAttribute(id,a_da,p.da);
                l->SetFeatureAttribute(id,a_we,p.wexp);
                l->SetFeatureAttribute(id,a_ws,p.ws);
                l->SetFeatureAttribute(id,a_sn,(double)(p.nsw));
                l->SetFeatureAttribute(id,a_sd,p.sdist);
                l->SetFeatureAttribute(id,a_m,(double)(p.matched));
                l->SetFeatureAttribute(id,a_wr,p.w_raw);
                l->SetFeatureAttribute(id,a_w,p.w);
                l->SetFeatureAttribute(id,a_f,p.f);
                l->SetFeatureAttribute(id,a_r,p.r);
                l->SetFeatureAttribute(id,a_d,depth_of(p.w,p.f));
                l->SetFeatureAttribute(id,a_b,burn);
                l->SetFeatureAttribute(id,a_ma,p.mapped? 1.0 : 0.0);
                l->SetFeatureAttribute(id,a_dup,0.0);
                l->SetFeatureAttribute(id,a_nb,(double)(p.nband));
                //(the minimum slope the model gives this river, -slopemin_da: 0 below that drainage area)
                double smin = (o.slope_min_da > 0.0 && p.da >= o.slope_min_da)? o.slope_min_c * std::pow(p.da,-o.slope_min_e) : 0.0;
                l->SetFeatureAttribute(id,a_sm,smin);
            }
            for(const SwotReach & sr : swr)
            {
                for(const std::vector<LSMVector2> & pts : sr.lines)
                {
                    int id = add_line(pts);
                    if(id < 0) continue;
                    l->SetFeatureAttribute(id,a_src,std::string("swot"));
                    l->SetFeatureAttribute(id,a_type,std::string(""));
                    l->SetFeatureAttribute(id,a_name,std::string(""));
                    l->SetFeatureAttribute(id,a_len,-1.0);
                    l->SetFeatureAttribute(id,a_da,-1.0);
                    l->SetFeatureAttribute(id,a_we,-1.0);
                    l->SetFeatureAttribute(id,a_ws,(double)(sr.w));
                    l->SetFeatureAttribute(id,a_sn,(double)(sr.cells.size()));
                    l->SetFeatureAttribute(id,a_sd,0.0);
                    l->SetFeatureAttribute(id,a_m,1.0);
                    l->SetFeatureAttribute(id,a_wr,(double)(sr.w));
                    l->SetFeatureAttribute(id,a_w,sr.dup? 0.0 : (double)(sr.w));
                    l->SetFeatureAttribute(id,a_f,(double)(sr.f));
                    l->SetFeatureAttribute(id,a_r,(double)(sr.r));
                    l->SetFeatureAttribute(id,a_d,depth_of(sr.w,sr.f));
                    l->SetFeatureAttribute(id,a_b,0.0);
                    l->SetFeatureAttribute(id,a_ma,sr.mapped? 1.0 : 0.0);
                    l->SetFeatureAttribute(id,a_dup,sr.dup? 1.0 : 0.0);
                    l->SetFeatureAttribute(id,a_nb,(double)(sr.nband));
                    l->SetFeatureAttribute(id,a_sm,0.0);
                }
            }
            sfo->AddLayer(l);
            SaveVector(sfo,o.reach_out);
            sfo->Destroy();
            delete sfo;
            log("Bathymetry: river pieces and SWOT reaches written to " + o.reach_out);
        }catch(...)
        {
            log("Bathymetry: could not write " + o.reach_out);
        }
    }
    if(npoly == 0)
    {
        log(nfeat == 0? std::string("Bathymetry: no water areas or SWOT rivers in the area (or they could not be downloaded), nothing estimated") :
                        std::string("Bathymetry: the water data has no areas here, nothing estimated"));
        return nullptr;
    }
    log("Bathymetry: permanent water from " + sources);
    std::vector<char> wet(N,0), bank(N,0);
    size_t nwet = 0;
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            //(missing elevation inside the water, as in lidar without water returns, still counts for the width)
            bool w = poly[i] != 0;
            wet[i] = w;
            bank[i] = !w;
            nwet += w;
        }
    }
    if(nwet == 0)
    {
        log("Bathymetry: no water in the area, nothing estimated");
        return nullptr;
    }

    //2. the distance to the bank
    std::vector<int> nb;
    std::vector<float> dbank;
    griddist::NearestSite(bank,rows,cols,dx,dy,nb,dbank);
    //(the bank is the edge between a water cell and a dry cell, half a cell before the centre of the dry cell: without
    //this the width, and so the depth, would grow with the cell size)
    for(size_t i = 0; i < N; i++) if(wet[i] && std::isfinite(dbank[i])) dbank[i] = std::max(0.25f * (float)(cell),dbank[i] - 0.5f * (float)(cell));

    //3. the centre lines (ridges of the distance) and the half width at the nearest centre line cell
    double min_half = 0.5 * o.min_width_cells * cell;
    std::vector<char> ridge(N,0);
    size_t nridge = 0;
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            if(!wet[i] || dbank[i] < min_half) continue;
            bool top = true;
            for(int a = -1; a <= 1 && top; a++)
                for(int b = -1; b <= 1; b++)
                {
                    int rr = r + a, cc = c + b;
                    if(rr < 0 || cc < 0 || rr >= rows || cc >= cols || (a == 0 && b == 0)) continue;
                    if(dbank[(size_t)(rr) * cols + cc] > dbank[i] + 1e-3f) { top = false; break; }
                }
            if(top) { ridge[i] = 1; nridge++; }
        }
    }
    if(nridge == 0)
    {
        log("Bathymetry: the water is narrower than " + std::to_string(o.min_width_cells) + " cells everywhere, left to the 1D channels");
        return nullptr;
    }
    std::vector<int> nr;
    std::vector<float> dridge;
    griddist::NearestSite(ridge,rows,cols,dx,dy,nr,dridge);

    //4. the water surface: the water elevation smoothed within the water (over about a river width), at the centre lines
    std::vector<float> zs(N,0.0f), zw(N,0.0f);
    for(size_t i = 0; i < N; i++)
    {
        if(!wet[i] || pcr::isMV(dem->data[0][i]) || !std::isfinite(dem->data[0][i])) continue;
        zs[i] = dem->data[0][i];
        zw[i] = 1.0f;
    }
    {
        //(the typical half width sets the smoothing)
        std::vector<float> rv;
        for(size_t i = 0; i < N; i++) if(ridge[i]) rv.push_back(dbank[i]);
        std::nth_element(rv.begin(),rv.begin() + (long)(rv.size()/2),rv.end());
        double Rtyp = rv[rv.size()/2];
        int rad = std::max(1,(int)(std::lround(2.0 * Rtyp/cell)));
        SmoothWeighted(zs,zw,rows,cols,rad,true);
        //(a second pass without the cells well above the first water surface: land inside the water areas, where the
        //elevation is older than the water areas, would raise the water surface)
        std::vector<float> zs2(N,0.0f), zw2(N,0.0f);
        for(size_t i = 0; i < N; i++)
        {
            if(!(zw[i] > 0.0f) || !std::isfinite(zs[i])) continue;
            float z = dem->data[0][i];
            if(z <= zs[i] + 0.5f) { zs2[i] = z; zw2[i] = 1.0f; }
        }
        SmoothWeighted(zs2,zw2,rows,cols,rad,true);
        for(size_t i = 0; i < N; i++) if(std::isfinite(zs2[i])) zs[i] = zs2[i];
    }

    //5. the depth in the middle: hydraulic geometry from the local width, the factor of the nearest SWOT reach
    std::vector<float> fac(N,1.0f), shape(N,2.0f), fw(N,0.0f);
    size_t nswot = 0;
    if(have_swot)
    {
        for(size_t i = 0; i < N; i++)
        {
            if(!ridge[i] || nl[i] < 0) continue;
            double reach = std::max(o.search_m,2.0 * dbank[i]);
            //(near an OpenStreetMap river: the attributes matched to it (the same river), or none)
            if(have_guide && ng[i] >= 0 && dg[i] <= std::max(300.0,2.0 * dbank[i]))
            {
                size_t g = (size_t)(ng[i]);
                if(gm[g])
                {
                    fac[i] = gf[g];
                    shape[i] = gr[g];
                    nswot++;
                }
                continue;
            }
            if(dl[i] > reach) continue;
            //(weighed less with distance, fully within a river width)
            float w = (float)(std::clamp(1.0 - (dl[i] - dbank[i])/std::max(1.0,reach - dbank[i]),0.0,1.0));
            fac[i] = 1.0f + w * (lf[(size_t)(nl[i])] - 1.0f);
            shape[i] = 2.0f + w * (lr[(size_t)(nl[i])] - 2.0f);
            nswot++;
        }
    }
    //(smoothed along the centre lines over a few river widths: no jumps between reaches)
    std::vector<float> depth_c(N,0.0f);
    {
        std::vector<float> rv;
        for(size_t i = 0; i < N; i++) if(ridge[i]) { fw[i] = 1.0f; rv.push_back(dbank[i]); }
        std::nth_element(rv.begin(),rv.begin() + (long)(rv.size()/2),rv.end());
        int rad = std::clamp((int)(std::lround(5.0 * rv[rv.size()/2]/cell)),2,400);
        std::vector<float> lnf(N,0.0f);
        for(size_t i = 0; i < N; i++) lnf[i] = std::log(std::clamp(std::isfinite(fac[i])? fac[i] : 1.0f,0.33f,3.0f));
        SmoothWeighted(lnf,fw,rows,cols,rad);
        SmoothWeighted(shape,fw,rows,cols,rad);
        //the half width is smoothed too (a ragged bank gives a ragged centre line)
        std::vector<float> R(N,0.0f);
        for(size_t i = 0; i < N; i++) R[i] = dbank[i];
        SmoothWeighted(R,fw,rows,cols,std::max(1,rad/3));
        for(size_t i = 0; i < N; i++)
        {
            if(!ridge[i]) continue;
            double W = 2.0 * std::max((double)(R[i]),(double)(dbank[i]) * 0.5);
            //(very wide water, lakes and estuaries, gets the depth of a wide river, not of an ever wider one)
            double D = HydraulicGeometryDepth(std::min(W,o.max_width_hg)) * std::exp(lnf[i]) * o.mult;
            //(a realistic range: no deeper than a fifth of the width or the maximum, not below a few decimeters)
            if(!std::isfinite(D)) D = HydraulicGeometryDepth(std::min(W,o.max_width_hg)) * o.mult;
            D = std::min(D,0.2 * W * std::max(1.0,o.mult));
            depth_c[i] = (float)(std::clamp(D,std::min(0.3,0.05 * W) * std::min(1.0,o.mult),o.max_depth));
            fac[i] = R[i];   //(the smoothed half width, reused below)
        }
    }

    //6. the cross sections: the depth in the middle, the half width and the shape spread smoothly over the water from
    //the centre lines (normalized filters over about a river width), so there are no seams between the parts of the
    //water that are nearest to different centre line cells; the water surface is the one smoothed within the water (4.)
    std::vector<float> Df(N,0.0f), Rf(N,0.0f), Sf(N,2.0f), Zb;
    double Rmed = min_half;
    {
        std::vector<float> rv;
        for(size_t i = 0; i < N; i++)
        {
            if(!ridge[i]) continue;
            Df[i] = depth_c[i];
            Rf[i] = std::max(fac[i],dbank[i]);
            Sf[i] = shape[i];
            rv.push_back(Rf[i]);
        }
        std::nth_element(rv.begin(),rv.begin() + (long)(rv.size()/2),rv.end());
        Rmed = rv[rv.size()/2];
        int rad = std::clamp((int)(std::lround(Rmed/cell)),1,400);
        SmoothWeighted(Df,fw,rows,cols,rad,true);
        SmoothWeighted(Rf,fw,rows,cols,rad,true);
        SmoothWeighted(Sf,fw,rows,cols,rad,true);
        //the bank elevation: the dry cells along the water, spread over the water (as the water surface); the depth
        //of hydraulic geometry is the bankfull depth, part of it is above the water surface of the elevation model
        //(the banks), only the rest is cut below it
        std::vector<float> zbw(N,0.0f);
        Zb.assign(N,0.0f);
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                size_t i = (size_t)(r) * cols + c;
                float z = dem->data[r][c];
                if(wet[i] || pcr::isMV(z) || !std::isfinite(z)) continue;
                bool edge = false;
                for(int a = -1; a <= 1 && !edge; a++)
                    for(int b = -1; b <= 1; b++)
                    {
                        int rr = r + a, cc = c + b;
                        if(rr >= 0 && cc >= 0 && rr < rows && cc < cols && wet[(size_t)(rr) * cols + cc]) { edge = true; break; }
                    }
                if(edge) { Zb[i] = z; zbw[i] = 1.0f; }
            }
        }
        SmoothWeighted(Zb,zbw,rows,cols,std::max(2,2 * rad),true);
    }
    //(only water connected to a centre line: separate narrow water, such as ponds and ditches, is left alone)
    std::vector<char> conn(N,0);
    {
        std::vector<size_t> st;
        for(size_t i = 0; i < N; i++) if(ridge[i]) { conn[i] = 1; st.push_back(i); }
        while(!st.empty())
        {
            size_t i = st.back();
            st.pop_back();
            int r = (int)(i/cols), c = (int)(i % cols);
            for(int a = -1; a <= 1; a++)
                for(int b = -1; b <= 1; b++)
                {
                    int rr = r + a, cc = c + b;
                    if(rr < 0 || cc < 0 || rr >= rows || cc >= cols) continue;
                    size_t j = (size_t)(rr) * cols + cc;
                    if(wet[j] && !conn[j]) { conn[j] = 1; st.push_back(j); }
                }
        }
    }
    //the depth in the middle (after the banks, below) and the water surface per cell, then smoothed once more within
    //the connected water only (a normalized box filter over about a half river width: the land, also a steep bank or
    //cliff along the water, has no weight), so the bed has no steps where the nearest centre line, the bank height or
    //the water surface change
    std::vector<float> Dv(N,0.0f), Zv(N,0.0f), Rv(N,0.0f), Ev(N,2.0f), Fv(N,0.0f), wv(N,0.0f);
    for(size_t i = 0; i < N; i++)
    {
        if(!wet[i] || !conn[i]) continue;
        double Dc = Df[i], R = Rf[i], rexp = Sf[i], zsurf = zs[i];
        if(!std::isfinite(Dc) || !std::isfinite(R) || !std::isfinite(rexp) || !std::isfinite(zsurf))
        {
            //(far from every centre line cell: the values of the nearest one)
            if(nr[i] < 0) continue;
            size_t k = (size_t)(nr[i]);
            Dc = depth_c[k];
            R = std::max(fac[k],dbank[k]);
            rexp = shape[k];
            zsurf = zs[k];
            if(!std::isfinite(zsurf)) continue;
        }
        //(the bankfull depth minus the height of the banks above the water surface; at least a fifth of it,
        //and at most below_surface_frac of the bankfull depth: the normal flow depth below the mapped water surface)
        double Dfull = Dc, free = 0.0;
        if(i < Zb.size() && std::isfinite(Zb[i]))
        {
            free = std::clamp((double)(Zb[i]) - zsurf,0.0,0.8 * Dc);
            Dc -= free;
        }
        Dc = std::min(Dc,std::clamp(o.below_surface_frac,0.05,1.0) * Dfull);
        if(!std::isfinite(Dc) || !std::isfinite(R) || !std::isfinite(rexp)) continue;
        Dv[i] = (float)(Dc); Zv[i] = (float)(zsurf); Rv[i] = (float)(R); Ev[i] = (float)(rexp); Fv[i] = (float)(free);
        wv[i] = 1.0f;
    }
    {
        int rad = std::clamp((int)(std::lround(0.5 * Rmed/cell)),1,400);
        SmoothWeighted(Dv,wv,rows,cols,rad);
        SmoothWeighted(Zv,wv,rows,cols,rad);
    }
    GeoMapf * cut = dem->GetCopy0();
    GeoMapf * area = section_area != nullptr? dem->GetCopy0() : nullptr;
    size_t ncut = 0;
    double vol = 0.0;
    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            size_t i = (size_t)(r) * cols + c;
            if(!(wv[i] > 0.0f)) continue;
            double Dc = Dv[i], zsurf = Zv[i], free = Fv[i];
            double R = std::max((double)(Rv[i]),min_half);
            double s = std::clamp(1.0 - dbank[i]/R,0.0,1.0);
            double rexp = std::clamp((double)(Ev[i]),1.5,6.0);
            double d = Dc * (1.0 - std::pow(s,rexp));
            if(area != nullptr)
            {
                //(the integral of the cross section: full width times depth times r / (r + 1), plus the part between
                //the water surface and the banks, which the elevation model already carries in 2D; the 1D channel only
                //gets what is left of the empirical channel, so the bankfull channel is not counted twice)
                area->data[r][c] = (float)(2.0 * R * (Dc * rexp/(rexp + 1.0) + free));
            }
            if(!(d > 0.01)) continue;
            double bed = zsurf - d;
            float z = dem->data[r][c];
            if(pcr::isMV(z) || !std::isfinite(z) || !std::isfinite(bed) || user_edited(r,c)) continue;
            if(bed < z)
            {
                cut->data[r][c] = (float)(z - bed);
                dem->data[r][c] = (float)(bed);
                for(GeoMapf * m : also)
                {
                    if(m != nullptr && m->nrRows() == rows && m->nrCols() == cols && !pcr::isMV(m->data[r][c]))
                    {
                        m->data[r][c] = std::min(m->data[r][c],(float)(bed));
                    }
                }
                ncut++;
                vol += (z - bed) * dx * dy;
            }
        }
    }
    log("Bathymetry: " + std::to_string(ncut) + " cells of permanent water lowered (" + std::to_string((long long)(vol)) + " m3), " +
        std::to_string(nswot) + " centre line cells with a SWOT reach" + (o.mult != 1.0? ", depth x " + std::to_string(o.mult) : std::string()));
    if(ncut == 0)
    {
        delete cut;
        if(area != nullptr) delete area;
        return nullptr;
    }
    if(section_area != nullptr) *section_area = area;
    return cut;
}

#endif // FF_BATHYMETRY_H
