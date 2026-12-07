#ifndef FHSTREAMLINES_H
#define FHSTREAMLINES_H

/*
 * Streamlines: lines that follow a vector field, as the paths of particles that move with it (the wind, the flow of
 * water, any field of two or three components).
 *  - FHStreamlines2D: on two maps (the x and y components, east and north) of the same grid, in the coordinates of the
 *    maps; used by the tool Streamlines (a line layer) and by scripts
 *  - FHStreamlines3D: in a 3D field (FHField3D with u, v and w), in the indices of the field (column, row, level); used by
 *    the 3D view of fields (the wind of FastWind)
 * The lines start on a regular grid of seeds (every spacing cells) and are traced both ways with steps of a part of a
 * cell (Runge-Kutta 2, along the direction of the field), until the field is too weak, leaves the grid, or the line
 * comes closer than half the spacing to another line (an even density, as Jobard and Lefer). Every point has the speed of
 * the field there.
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>
#include <array>
#include "../geospatial/map/map.h"
#include "fhfield3d.h"

struct FHStreamOptions
{
    double spacing = 8.0;        // the distance between the lines (cells); the seeds are this far apart
    double step = 0.4;           // the step along a line (cells)
    int max_steps = 4000;        // the most steps one way
    double min_speed = 1e-4;     // the line stops where the field is weaker
    double min_length = 3.0;     // shorter lines are left out (cells)
    int max_lines = 20000;
};

struct FHStreamline
{
    std::vector<float> x, y, z;  // 2D: the coordinates of the maps (z 0); 3D: column, row and level (fractional)
    std::vector<float> speed;    // the speed of the field at every point
};

namespace fhstream
{
    // an occupancy grid: cells of half the spacing, the line that is in each (-1: none)
    struct Occupancy
    {
        int nx = 0, ny = 0, nz = 1;
        double cs = 1.0;
        std::vector<int> owner;
        void Init(double w, double h, double d, double cell)
        {
            cs = std::max(0.5,cell);
            nx = std::max(1,(int)(std::ceil(w / cs)));
            ny = std::max(1,(int)(std::ceil(h / cs)));
            nz = std::max(1,(int)(std::ceil(d / cs)));
            owner.assign((size_t)(nx) * ny * nz,-1);
        }
        int Index(double x, double y, double z) const
        {
            int i = (int)(x / cs), j = (int)(y / cs), k = (int)(z / cs);
            if(i < 0 || j < 0 || k < 0 || i >= nx || j >= ny || k >= nz) return -1;
            return (k * ny + j) * nx + i;
        }
        // free for a line: no other line in the cell
        bool Free(double x, double y, double z, int line) const
        {
            int i = Index(x,y,z);
            return i >= 0 && (owner[(size_t)(i)] < 0 || owner[(size_t)(i)] == line);
        }
        void Mark(double x, double y, double z, int line)
        {
            int i = Index(x,y,z);
            if(i >= 0 && owner[(size_t)(i)] < 0) owner[(size_t)(i)] = line;
        }
    };

    // traces one line from (x, y, z) both ways; dir(x, y, z, d[3], speed) gives the direction (unit length, in the units of
    // the positions) and the speed, false outside or where there is no field
    inline FHStreamline Trace(double sx, double sy, double sz, int id, const FHStreamOptions & o, Occupancy & occ,
                              const std::function<bool(double,double,double,double *,double &)> & dir)
    {
        FHStreamline line;
        std::vector<double> bx, by, bz, bs;   // backwards, reversed later
        for(int way = 0; way < 2; way++)
        {
            double x = sx, y = sy, z = sz;
            double sign = way == 0? 1.0 : -1.0;
            std::vector<double> px, py, pz, ps;
            //(the cells this way of the line passed, marked when the line is kept)
            for(int s = 0; s < o.max_steps; s++)
            {
                double d1[3], sp1 = 0.0;
                if(!dir(x,y,z,d1,sp1) || sp1 < o.min_speed) break;
                if(s > 0 || way == 0)
                {
                    px.push_back(x); py.push_back(y); pz.push_back(z); ps.push_back(sp1);
                }
                //(Runge-Kutta 2: the direction half a step ahead)
                double hx = x + sign * d1[0] * o.step * 0.5, hy = y + sign * d1[1] * o.step * 0.5, hz = z + sign * d1[2] * o.step * 0.5;
                double d2[3], sp2 = 0.0;
                if(!dir(hx,hy,hz,d2,sp2) || sp2 < o.min_speed) break;
                double nx = x + sign * d2[0] * o.step, ny = y + sign * d2[1] * o.step, nz = z + sign * d2[2] * o.step;
                //(closer than half the spacing to another line, or back on itself after a while: stop)
                if(!occ.Free(nx,ny,nz,id)) break;
                x = nx; y = ny; z = nz;
            }
            if(way == 0)
            {
                line.x.assign(px.begin(),px.end()); line.y.assign(py.begin(),py.end()); line.z.assign(pz.begin(),pz.end()); line.speed.assign(ps.begin(),ps.end());
            }else
            {
                bx = px; by = py; bz = pz; bs = ps;
            }
        }
        //(the backward part first, reversed, then the forward part)
        std::reverse(bx.begin(),bx.end()); std::reverse(by.begin(),by.end()); std::reverse(bz.begin(),bz.end()); std::reverse(bs.begin(),bs.end());
        line.x.insert(line.x.begin(),bx.begin(),bx.end());
        line.y.insert(line.y.begin(),by.begin(),by.end());
        line.z.insert(line.z.begin(),bz.begin(),bz.end());
        line.speed.insert(line.speed.begin(),bs.begin(),bs.end());
        return line;
    }

    inline double LineLength(const FHStreamline & l)
    {
        double len = 0.0;
        for(size_t i = 1; i < l.x.size(); i++) len += std::sqrt((double)(l.x[i] - l.x[i - 1]) * (l.x[i] - l.x[i - 1]) + (double)(l.y[i] - l.y[i - 1]) * (l.y[i] - l.y[i - 1]) + (double)(l.z[i] - l.z[i - 1]) * (l.z[i] - l.z[i - 1]));
        return len;
    }
}

// streamlines of the field of two maps (x: towards the east, y: towards the north) on the same grid; the lines in the
// coordinates of the maps
inline std::vector<FHStreamline> FHStreamlines2D(const GeoMapf * vx, const GeoMapf * vy, const FHStreamOptions & o)
{
    std::vector<FHStreamline> out;
    if(vx == nullptr || vy == nullptr || vx->nrRows() != vy->nrRows() || vx->nrCols() != vy->nrCols()) return out;
    const int R = vx->nrRows(), C = vx->nrCols();
    double csx = vx->cellSizeX(), csy = vx->cellSizeY();
    //(meters of a cell: geographic coordinates at the latitude of the middle)
    double mx = 1.0, my = 1.0;
    if(std::fabs(csx) < 0.05 && std::fabs(vx->west()) <= 360.0 && std::fabs(vx->north()) <= 90.0)
    {
        double lat = vx->north() + csy * R * 0.5;
        mx = 111320.0 * std::cos(lat * M_PI / 180.0);
        my = 110540.0;
    }
    const double cw = std::fabs(csx) * mx, ch = std::fabs(csy) * my;
    const double rsign = csy < 0.0? -1.0 : 1.0;   //(north up: the rows go south)
    auto val = [](const GeoMapf * m, int r, int c) -> double
    {
        float v = m->data[r][c];
        return (pcr::isMV(v) || !std::isfinite(v))? std::nan("") : (double)(v);
    };
    //(the field in cells: x the column, y the row, as positions from the corner; bilinear between the centres)
    auto dir = [&](double x, double y, double, double * d, double & speed) -> bool
    {
        if(x < 0.0 || y < 0.0 || x >= C || y >= R) return false;
        double fx = x - 0.5, fy = y - 0.5;
        int c0 = std::clamp((int)(std::floor(fx)),0,C - 1), r0 = std::clamp((int)(std::floor(fy)),0,R - 1);
        int c1 = std::min(C - 1,c0 + 1), r1 = std::min(R - 1,r0 + 1);
        double tx = std::clamp(fx - c0,0.0,1.0), ty = std::clamp(fy - r0,0.0,1.0);
        double ux = 0.0, uy = 0.0, wsum = 0.0;
        const int rr[4] = {r0,r0,r1,r1}, cc[4] = {c0,c1,c0,c1};
        const double ww[4] = {(1 - tx) * (1 - ty),tx * (1 - ty),(1 - tx) * ty,tx * ty};
        for(int i = 0; i < 4; i++)
        {
            double a = val(vx,rr[i],cc[i]), b = val(vy,rr[i],cc[i]);
            if(std::isnan(a) || std::isnan(b)) continue;
            ux += ww[i] * a; uy += ww[i] * b; wsum += ww[i];
        }
        if(wsum < 0.25) return false;
        ux /= wsum; uy /= wsum;
        speed = std::sqrt(ux * ux + uy * uy);
        //(cells per second, the direction of unit length)
        double dc = ux / cw, dr = rsign * uy / ch;
        double l = std::sqrt(dc * dc + dr * dr);
        if(!(l > 0.0)) return false;
        d[0] = dc / l; d[1] = dr / l; d[2] = 0.0;
        return true;
    };
    fhstream::Occupancy occ;
    occ.Init(C,R,1.0,o.spacing * 0.5);
    //(seeds where the field is strongest first: the main paths are drawn whole)
    std::vector<std::pair<double,std::pair<double,double>>> seeds;
    double sp = std::max(1.0,o.spacing);
    for(double y = sp * 0.5; y < R; y += sp)
    {
        for(double x = sp * 0.5; x < C; x += sp)
        {
            double d[3], s = 0.0;
            if(dir(x,y,0.0,d,s) && s >= o.min_speed) seeds.push_back({s,{x,y}});
        }
    }
    std::sort(seeds.begin(),seeds.end(),[](const auto & a, const auto & b){ return a.first > b.first; });
    int id = 0;
    for(const auto & sd : seeds)
    {
        if((int)(out.size()) >= o.max_lines) break;
        double x = sd.second.first, y = sd.second.second;
        if(!occ.Free(x,y,0.0,-2)) continue;
        FHStreamline l = fhstream::Trace(x,y,0.0,id,o,occ,dir);
        if(l.x.size() < 2 || fhstream::LineLength(l) < o.min_length) continue;
        for(size_t i = 0; i < l.x.size(); i++) occ.Mark(l.x[i],l.y[i],0.0,id);
        //(to the coordinates of the maps)
        for(size_t i = 0; i < l.x.size(); i++)
        {
            double cx = l.x[i], ry = l.y[i];
            l.x[i] = (float)(vx->west() + cx * csx);
            l.y[i] = (float)(vx->north() + ry * csy);
        }
        out.push_back(std::move(l));
        id++;
    }
    return out;
}

// streamlines in a 3D field with vectors (FHField3D::HasVectors); the lines in the indices of the field (x the column,
// y the row, z the level, fractional). seed_levels: the levels (indices) to start lines at (empty: every level)
inline std::vector<FHStreamline> FHStreamlines3D(const FHField3D & f, const FHStreamOptions & o, const std::vector<float> & seed_levels = {})
{
    std::vector<FHStreamline> out;
    if(!f.HasVectors() || f.nz < 1) return out;
    const int NX = f.nx, NY = f.ny, NZ = f.nz;
    const double cw = f.CellWidth(), ch = f.CellHeight();
    const double rsign = f.dy < 0.0? -1.0 : 1.0;
    const bool has_w = f.w.size() == f.u.size();
    auto at = [&](const std::vector<float> & a, int k, int r, int c) { return a[((size_t)(k) * NY + r) * NX + c]; };
    //(the height between the levels around a fractional level)
    auto dzdk = [&](double k) -> double
    {
        if(NZ < 2) return 1.0;
        int k0 = std::clamp((int)(std::floor(k)),0,NZ - 2);
        return std::max(0.01,(double)(f.levels[(size_t)(k0 + 1)] - f.levels[(size_t)(k0)]));
    };
    auto dir = [&](double x, double y, double z, double * d, double & speed) -> bool
    {
        if(x < 0.0 || y < 0.0 || x >= NX || y >= NY || z < 0.0 || z > NZ - 1) return false;
        double fx = x - 0.5, fy = y - 0.5;
        int c0 = std::clamp((int)(std::floor(fx)),0,NX - 1), r0 = std::clamp((int)(std::floor(fy)),0,NY - 1), k0 = std::clamp((int)(std::floor(z)),0,NZ - 1);
        int c1 = std::min(NX - 1,c0 + 1), r1 = std::min(NY - 1,r0 + 1), k1 = std::min(NZ - 1,k0 + 1);
        double tx = std::clamp(fx - c0,0.0,1.0), ty = std::clamp(fy - r0,0.0,1.0), tz = std::clamp(z - k0,0.0,1.0);
        double uu = 0.0, vv = 0.0, ww = 0.0, wsum = 0.0;
        for(int dk = 0; dk < 2; dk++) for(int dr = 0; dr < 2; dr++) for(int dc = 0; dc < 2; dc++)
        {
            int k = dk? k1 : k0, r = dr? r1 : r0, c = dc? c1 : c0;
            double wt = (dc? tx : 1 - tx) * (dr? ty : 1 - ty) * (dk? tz : 1 - tz);
            if(wt <= 0.0) continue;
            //(no value: inside a building or below the ground)
            float sv = f.values[((size_t)(k) * NY + r) * NX + c];
            if(!std::isfinite(sv)) continue;
            uu += wt * at(f.u,k,r,c); vv += wt * at(f.v,k,r,c); if(has_w) ww += wt * at(f.w,k,r,c);
            wsum += wt;
        }
        if(wsum < 0.25) return false;
        uu /= wsum; vv /= wsum; ww /= wsum;
        speed = std::sqrt(uu * uu + vv * vv + ww * ww);
        //(in cells and levels per second; the step is along this direction, scaled so that a step is about o.step cells)
        double dc = uu / cw, dr = rsign * vv / ch, dl = ww / dzdk(z);
        //(the length of the direction in cells: a level counts as the height of a level over the width of a cell)
        double l = std::sqrt(dc * dc + dr * dr + dl * dl * (dzdk(z) / cw) * (dzdk(z) / cw));
        if(!(l > 0.0)) return false;
        d[0] = dc / l; d[1] = dr / l; d[2] = dl / l;
        return true;
    };
    fhstream::Occupancy occ;
    //(the levels count as cells in the occupancy: one level apart is far enough)
    {
        double ocs = std::max(0.5,o.spacing * 0.5);
        occ.Init(NX,NY,NZ * ocs,ocs);
    }
    std::vector<float> levels = seed_levels;
    if(levels.empty()) for(int k = 0; k < NZ; k++) levels.push_back((float)(k));
    std::vector<std::pair<double,std::array<double,3>>> seeds;
    double sp = std::max(1.0,o.spacing);
    for(float kz : levels)
    {
        for(double y = sp * 0.5; y < NY; y += sp)
        {
            for(double x = sp * 0.5; x < NX; x += sp)
            {
                double d[3], s = 0.0;
                if(dir(x,y,kz,d,s) && s >= o.min_speed) seeds.push_back({s,{x,y,(double)(kz)}});
            }
        }
    }
    std::sort(seeds.begin(),seeds.end(),[](const auto & a, const auto & b){ return a.first > b.first; });
    //(levels in the occupancy: the level index scaled so one level is one occupancy cell)
    auto occz = [&](double z){ return z * occ.cs; };
    auto dir_occ = [&](double x, double y, double z, double * d, double & speed) -> bool { return dir(x,y,z,d,speed); };
    int id = 0;
    for(const auto & sd : seeds)
    {
        if((int)(out.size()) >= o.max_lines) break;
        double x = sd.second[0], y = sd.second[1], z = sd.second[2];
        if(!occ.Free(x,y,occz(z),-2)) continue;
        //(the occupancy test in the trace uses the scaled level)
        fhstream::Occupancy & oc = occ;
        FHStreamline l;
        {
            auto dir_scaled = [&](double xx, double yy, double zz, double * d, double & speed) -> bool
            {
                if(!dir_occ(xx,yy,zz / oc.cs,d,speed)) return false;
                d[2] *= oc.cs;
                return true;
            };
            l = fhstream::Trace(x,y,occz(z),id,o,oc,dir_scaled);
            for(float & zz : l.z) zz = (float)(zz / oc.cs);
        }
        if(l.x.size() < 2 || fhstream::LineLength(l) < o.min_length) continue;
        for(size_t i = 0; i < l.x.size(); i++) occ.Mark(l.x[i],l.y[i],occz(l.z[i]),id);
        out.push_back(std::move(l));
        id++;
    }
    return out;
}

#endif
