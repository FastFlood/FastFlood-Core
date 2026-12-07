#ifndef FHFIELD3D_H
#define FHFIELD3D_H

/*
 * Three-dimensional fields: values on levels above the ground or at heights, such as the wind of FastWind (a map of the
 * velocity for every layer above the terrain), temperature or concentration profiles. A field is a stack of maps with
 * the height of every map, and optionally the ground (elevation) when the heights are above the ground
 * (terrain following).
 *  - FHField3D: the values on a regular grid (columns, rows, levels), the levels, the ground, the extent in meters
 *  - FHField3DFromMaps: a field from maps of the data catalog; maps of another resolution (the coarser upper layers of
 *    FastWind) are sampled at the cells of the first map, large grids are made coarser to stay quick to draw
 * The view of the fields (slices, vertical transects, volume rendering) is in ui/fhfield3dview.cpp.
 */

#include <vector>
#include <string>
#include <cmath>
#include <limits>
#include <algorithm>
#include "../geospatial/map/map.h"
#include "../scripting/extensions/scriptfield3d.h"

struct FHField3D
{
    std::string name;
    int nx = 0, ny = 0, nz = 0;
    std::vector<float> levels;              // the height of every level (m), ascending
    bool terrain_following = true;          // levels above the ground, else heights above sea level
    std::vector<float> values;              // [level][row][column], NaN where there is no value
    std::vector<float> ground;              // [row][column] elevation (m), empty: flat
    double width_m = 1.0, height_m = 1.0;   // the extent in meters
    float vmin = 0.0f, vmax = 1.0f;         // the range of the values
    // the grid in the coordinates of the maps (FHField3DFromMaps), to sample more maps on it
    double x0 = 0.0, y0 = 0.0, dx = 1.0, dy = -1.0;
    // optional: a vector at every cell (u east, v north, w up; m/s), for arrows and streamlines (empty: none)
    std::vector<float> u, v, w;

    inline float At(int k, int r, int c) const { return values[((size_t)(k) * ny + r) * nx + c]; }
    inline bool HasVectors() const { return !u.empty() && u.size() == values.size() && v.size() == values.size(); }
    // the size of a cell in meters
    inline double CellWidth() const { return width_m / std::max(1,nx); }
    inline double CellHeight() const { return height_m / std::max(1,ny); }
};

// the value of a map at a place (the coordinates of the map), NaN outside or missing
inline float FHMapValueAt(const GeoMapf * m, double x, double y)
{
    if(m == nullptr) return std::numeric_limits<float>::quiet_NaN();
    int c = (int)(std::floor((x - m->west()) / m->cellSizeX()));
    int r = (int)(std::floor((y - m->north()) / m->cellSizeY()));
    if(r < 0 || c < 0 || r >= m->nrRows() || c >= m->nrCols()) return std::numeric_limits<float>::quiet_NaN();
    float v = m->data[r][c];
    return (pcr::isMV(v) || !std::isfinite(v))? std::numeric_limits<float>::quiet_NaN() : v;
}

// a field from maps (one for every level, from the lowest) with their heights; ground: the elevation for levels above
// the ground (nullptr: flat, the heights are then above sea level unless terrain_following); max_cells: the longest side
// of the grid
inline bool FHField3DFromMaps(const std::vector<const GeoMapf *> & maps, const std::vector<double> & heights, const GeoMapf * ground, bool terrain_following,
                              FHField3D & f, std::string & err, int max_cells = 384)
{
    if(maps.empty() || maps.size() != heights.size())
    {
        err = "Give one height for every map";
        return false;
    }
    for(size_t i = 1; i < heights.size(); i++)
    {
        if(!(heights[i] > heights[i - 1]))
        {
            err = "The heights must go up";
            return false;
        }
    }
    if(maps.size() > 64)
    {
        err = "At most 64 levels";
        return false;
    }
    //the grid: of the first (finest) map, coarser when it is large
    const GeoMapf * ref = maps[0];
    for(const GeoMapf * m : maps)
    {
        if(m != nullptr && std::fabs(m->cellSizeX()) < std::fabs(ref->cellSizeX())) ref = m;
    }
    int rows = ref->nrRows(), cols = ref->nrCols();
    int step = std::max(1,(std::max(rows,cols) + max_cells - 1) / max_cells);
    f.nx = std::max(1,cols / step);
    f.ny = std::max(1,rows / step);
    f.nz = (int)(maps.size());
    f.levels.assign(heights.begin(),heights.end());
    f.terrain_following = terrain_following;
    double dx = ref->cellSizeX() * step, dy = ref->cellSizeY() * step;
    double x0 = ref->west(), y0 = ref->north();
    //(meters: geographic coordinates are converted at the latitude of the middle)
    double mx = 1.0, my = 1.0;
    if(std::fabs(ref->cellSizeX()) < 0.05 && std::fabs(x0) <= 360.0 && std::fabs(y0) <= 90.0)
    {
        double lat = y0 + dy * f.ny * 0.5;
        mx = 111320.0 * std::cos(lat * M_PI / 180.0);
        my = 110540.0;
    }
    f.width_m = std::fabs(dx * f.nx * mx);
    f.height_m = std::fabs(dy * f.ny * my);
    f.x0 = x0; f.y0 = y0; f.dx = dx; f.dy = dy;
    f.u.clear(); f.v.clear(); f.w.clear();
    f.values.assign((size_t)(f.nx) * f.ny * f.nz,std::numeric_limits<float>::quiet_NaN());
    float lo = std::numeric_limits<float>::max(), hi = -std::numeric_limits<float>::max();
    for(int k = 0; k < f.nz; k++)
    {
        for(int r = 0; r < f.ny; r++)
        {
            for(int c = 0; c < f.nx; c++)
            {
                double x = x0 + (c + 0.5) * dx, y = y0 + (r + 0.5) * dy;
                float v = FHMapValueAt(maps[(size_t)(k)],x,y);
                f.values[((size_t)(k) * f.ny + r) * f.nx + c] = v;
                if(std::isfinite(v))
                {
                    lo = std::min(lo,v);
                    hi = std::max(hi,v);
                }
            }
        }
    }
    if(!(hi >= lo))
    {
        err = "The maps have no values";
        return false;
    }
    f.vmin = lo;
    f.vmax = hi > lo? hi : lo + 1.0f;
    f.ground.clear();
    if(ground != nullptr)
    {
        f.ground.assign((size_t)(f.nx) * f.ny,0.0f);
        float gmin = std::numeric_limits<float>::max();
        for(int r = 0; r < f.ny; r++)
        {
            for(int c = 0; c < f.nx; c++)
            {
                float v = FHMapValueAt(ground,x0 + (c + 0.5) * dx,y0 + (r + 0.5) * dy);
                f.ground[(size_t)(r) * f.nx + c] = v;
                if(std::isfinite(v)) gmin = std::min(gmin,v);
            }
        }
        for(float & g : f.ground)
        {
            if(!std::isfinite(g)) g = gmin < std::numeric_limits<float>::max()? gmin : 0.0f;
        }
    }
    return true;
}

// the vectors of a field (FHField3DFromMaps first): maps of u (east), v (north) and optionally w (up) for every level,
// sampled on the grid of the field (the coarser upper layers of FastWind too)
inline bool FHField3DAddVectors(FHField3D & f, const std::vector<const GeoMapf *> & um, const std::vector<const GeoMapf *> & vm,
                                const std::vector<const GeoMapf *> & wm, std::string & err)
{
    if((int)(um.size()) != f.nz || (int)(vm.size()) != f.nz || (!wm.empty() && (int)(wm.size()) != f.nz))
    {
        err = "Give the u and v maps (and w) for every level of the field";
        return false;
    }
    size_t n = (size_t)(f.nx) * f.ny * f.nz;
    f.u.assign(n,0.0f);
    f.v.assign(n,0.0f);
    f.w.assign(wm.empty()? 0 : n,0.0f);
    for(int k = 0; k < f.nz; k++)
    {
        for(int r = 0; r < f.ny; r++)
        {
            for(int c = 0; c < f.nx; c++)
            {
                double x = f.x0 + (c + 0.5) * f.dx, y = f.y0 + (r + 0.5) * f.dy;
                size_t i = ((size_t)(k) * f.ny + r) * f.nx + c;
                float a = FHMapValueAt(um[(size_t)(k)],x,y), b = FHMapValueAt(vm[(size_t)(k)],x,y);
                f.u[i] = std::isfinite(a)? a : 0.0f;
                f.v[i] = std::isfinite(b)? b : 0.0f;
                if(!wm.empty())
                {
                    float d = FHMapValueAt(wm[(size_t)(k)],x,y);
                    f.w[i] = std::isfinite(d)? d : 0.0f;
                }
            }
        }
    }
    return true;
}

// a field of vectors: u (east), v (north) and optionally w (up) maps for every level; the values are the maps of
// scalars when given (for example the wind speed of FastWind), else the speed of the vectors
inline bool FHField3DFromVectorMaps(const std::vector<const GeoMapf *> & um, const std::vector<const GeoMapf *> & vm, const std::vector<const GeoMapf *> & wm,
                                    const std::vector<const GeoMapf *> & scalars, const std::vector<double> & heights, const GeoMapf * ground,
                                    bool terrain_following, FHField3D & f, std::string & err, int max_cells = 384)
{
    if(um.empty() || um.size() != vm.size() || (!wm.empty() && wm.size() != um.size()) || (!scalars.empty() && scalars.size() != um.size()))
    {
        err = "Give u and v maps (and w, and values) for every level";
        return false;
    }
    if(!FHField3DFromMaps(scalars.empty()? um : scalars,heights,ground,terrain_following,f,err,max_cells)) return false;
    if(!FHField3DAddVectors(f,um,vm,wm,err)) return false;
    if(scalars.empty())
    {
        //(the speed, missing where u was)
        float lo = std::numeric_limits<float>::max(), hi = -lo;
        for(size_t i = 0; i < f.values.size(); i++)
        {
            if(!std::isfinite(f.values[i])) continue;
            float wv = f.w.empty()? 0.0f : f.w[i];
            f.values[i] = std::sqrt(f.u[i] * f.u[i] + f.v[i] * f.v[i] + wv * wv);
            lo = std::min(lo,f.values[i]);
            hi = std::max(hi,f.values[i]);
        }
        if(hi >= lo) { f.vmin = lo; f.vmax = hi > lo? hi : lo + 1.0f; }
    }
    return true;
}

// the view of a field of a script (Field3D); large grids are made coarser (max_cells on the longest side)
inline bool FHField3DFromScript(const FHScriptField3D & s, FHField3D & f, std::string & err, int max_cells = 384)
{
    if(s.nx < 1 || s.ny < 1 || s.nz < 1 || s.levels.size() != (size_t)(s.nz))
    {
        err = "The field is empty";
        return false;
    }
    if(s.nz > 64)
    {
        err = "At most 64 levels can be shown (Field3DRegrid makes fewer)";
        return false;
    }
    int step = std::max(1,(std::max(s.nx,s.ny) + max_cells - 1) / max_cells);
    f.name = s.name;
    f.nx = std::max(1,s.nx / step);
    f.ny = std::max(1,s.ny / step);
    f.nz = s.nz;
    f.levels.assign(s.levels.begin(),s.levels.end());
    f.terrain_following = s.terrain_following && !s.ground.empty();
    double mx = 1.0, my = 1.0;
    if(std::fabs(s.dx) < 0.05 && std::fabs(s.west) <= 360.0 && std::fabs(s.north) <= 90.0)
    {
        double lat = s.north + s.dy * s.ny * 0.5;
        mx = 111320.0 * std::cos(lat * M_PI / 180.0);
        my = 110540.0;
    }
    f.width_m = std::fabs(s.dx * step * f.nx * mx);
    f.height_m = std::fabs(s.dy * step * f.ny * my);
    f.values.assign((size_t)(f.nx) * f.ny * f.nz,std::numeric_limits<float>::quiet_NaN());
    float lo = std::numeric_limits<float>::max(), hi = -std::numeric_limits<float>::max();
    for(int k = 0; k < f.nz; k++)
        for(int r = 0; r < f.ny; r++)
            for(int c = 0; c < f.nx; c++)
            {
                float v = s.At(std::min(s.nx - 1,c * step + step / 2),std::min(s.ny - 1,r * step + step / 2),k);
                f.values[((size_t)(k) * f.ny + r) * f.nx + c] = v;
                if(std::isfinite(v)) { lo = std::min(lo,v); hi = std::max(hi,v); }
            }
    if(!(hi >= lo))
    {
        err = "The field has no values";
        return false;
    }
    f.vmin = lo;
    f.vmax = hi > lo? hi : lo + 1.0f;
    f.ground.clear();
    if(s.ground.size() == (size_t)(s.nx) * s.ny)
    {
        f.ground.resize((size_t)(f.nx) * f.ny);
        float gmin = std::numeric_limits<float>::max();
        for(int r = 0; r < f.ny; r++)
            for(int c = 0; c < f.nx; c++)
            {
                float g = s.ground[(size_t)(std::min(s.ny - 1,r * step + step / 2)) * s.nx + std::min(s.nx - 1,c * step + step / 2)];
                f.ground[(size_t)(r) * f.nx + c] = g;
                if(std::isfinite(g)) gmin = std::min(gmin,g);
            }
        for(float & g : f.ground) if(!std::isfinite(g)) g = gmin < std::numeric_limits<float>::max()? gmin : 0.0f;
    }
    return true;
}

#endif // FHFIELD3D_H
