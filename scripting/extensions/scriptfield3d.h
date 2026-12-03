#ifndef SCRIPTFIELD3D_H
#define SCRIPTFIELD3D_H

/*
 * Three-dimensional fields in scripts: the type Field3D, values on a grid of columns, rows and levels
 *  - the grid: the columns and rows of a map (its extent, cell size and coordinate system) and the heights of the levels
 *    (meters, ascending); the heights are above the ground (terrain following, as the layers of FastWind) when the field
 *    has a ground, else above sea level
 *  - import: NetCDF, HDF5 and Zarr (the multidimensional API of GDAL: a variable with x, y, a vertical dimension and
 *    optionally time) and rasters with bands (GeoTIFF and Cloud Optimized GeoTIFF, a band per level); export to
 *    GeoTIFF/COG (a band per level, the heights in the band descriptions) and NetCDF
 *  - helpers: voxelizing an elevation or surface, setting a 3D box to a value, trilinear sampling, inverse distance
 *    interpolation of points in 3D, regridding to other levels or another grid, smoothing, vertical statistics (maximum,
 *    mean, integral, height of the maximum), slices at any height and vertical transects, arithmetic and masks
 *  - the 3D view of the application shows them (Field3DShow, visualization/ui/fhfield3dview.cpp)
 */

#include <string>
#include <vector>
#include <atomic>
#include <cmath>
#include <limits>

class asIScriptEngine;

class FHScriptField3D
{
public:
    std::string name = "field";
    int nx = 0, ny = 0, nz = 0;
    double west = 0.0, north = 0.0, dx = 1.0, dy = -1.0;     // the grid, as a map: dy negative for rows from the north
    std::string crs;                                          // WKT of the coordinate system
    std::vector<double> levels;                               // heights (m), ascending
    bool terrain_following = false;                           // heights above the ground
    std::vector<float> ground;                                // [row][column], empty: none
    std::vector<float> values;                                // [level][row][column], NaN: no value

    inline size_t Index(int c, int r, int k) const { return ((size_t)(k) * ny + r) * nx + c; }
    inline float At(int c, int r, int k) const { return values[Index(c,r,k)]; }
    inline void Allocate(float v)
    {
        values.assign((size_t)(nx) * ny * nz,v);
    }
    // the fractional level index of a height (-1 below, nz above)
    double LevelIndex(double h) const;
    // the value at a place (x, y in the coordinates of the grid, z the height as the levels), trilinear; NaN outside
    double Sample(double x, double y, double z) const;
    // a copy of the grid with a value
    FHScriptField3D * EmptyLike(float v) const;

    void AddRef() { m_Refs++; }
    void Release() { if(--m_Refs == 0) delete this; }

private:
    std::atomic<int> m_Refs{1};
};

// registers the type and its functions (after Map and array)
void RegisterScriptField3D(asIScriptEngine * engine);

#endif // SCRIPTFIELD3D_H
