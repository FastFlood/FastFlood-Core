#ifndef FWRANSMAPS_H
#define FWRANSMAPS_H

/**
 * The RANS wind solver (fwrans.h) on maps: the grid from an elevation model (optionally coarser), buildings and a
 * roughness map, a margin of flattened terrain around the map for the boundaries, the lowest layer from the column
 * width, and the results as maps on the grid of the elevation model. Used by the tool SimulateWindRANS and by
 * fastwind -dynamic.
 */

#include "fwrans.h"
#include "fwrans_gpu.h"
#include "map/map.h"
#include <memory>
#include <string>
#include <functional>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fwrans
{

class RansOnMaps
{
    // one grid to the steady state, on the GPU when there is one (and given), else the CPU
    bool SolveOn(RansSolver & g, const std::function<bool(double)> & progress, const std::function<void(const std::string &)> & log)
    {
        if(gpu && gpu_note.empty())
        {
            bool conv = false;
            std::string err;
            RansGpu rg;
            bool ok = gpu([&](fhcompute::Device & d, std::string & e) { return rg.Solve(g,d,progress,e,&conv); },err);
            if(ok) { device = "GPU"; return conv; }
            if(gpu_required) { error = "The GPU could not solve the wind: " + err; return false; }
            gpu_note = "the GPU could not: " + err;
            if(log) log("The wind is solved on the CPU: " + gpu_note);
        }
        return g.Solve(progress);
    }
public:
    RansSolver s;
    const GeoMapf * dem = nullptr;
    int coarse = 1, nx = 0, ny = 0, NX = 0, NY = 0;
    static constexpr int B = 6;       // the margin, columns
    bool converged = false;
    bool sequence = true;             // coarse to fine
    // the GPU: a function that runs the solve on a device (gpu(f, err), as FHWithGpu); empty: the CPU. gpu_required:
    // an error when the GPU cannot, else the CPU then (gpu_note says why)
    std::function<bool(const std::function<bool(fhcompute::Device &, std::string &)> &, std::string &)> gpu;
    bool gpu_required = false;
    std::string device = "CPU";
    std::string gpu_note;
    std::string error;

    static bool Bad(float v) { return pcr::isMV(v) || !std::isfinite(v); }

    // sets up and solves; false with error when the inputs do not fit or nothing is there
    bool Run(const GeoMapf * dem_in, const GeoMapf * buildings, const GeoMapf * z0map, RansParams P, int coarsen,
             const std::function<bool(double)> & progress = nullptr, const std::function<void(const std::string &)> & log = nullptr)
    {
        dem = dem_in;
        if(dem == nullptr) { error = "No elevation model"; return false; }
        int R = dem->nrRows(), Cn = dem->nrCols();
        for(const GeoMapf * m : {buildings,z0map}) if(m && (m->nrRows() != R || m->nrCols() != Cn)) { error = "The buildings and roughness must be on the grid of the elevation model"; return false; }
        coarse = std::max(1,coarsen);
        double dx = std::fabs(dem->cellSizeX()), dy = std::fabs(dem->cellSizeY());
        if(dx < 0.01) { GeoMapf * d = const_cast<GeoMapf *>(dem); dx = d->CellSizeXApproximateMeters(); dy = d->CellSizeYApproximateMeters(); }
        nx = (Cn + coarse - 1) / coarse; ny = (R + coarse - 1) / coarse;
        double zlow = 1e30;
        for(int r = 0; r < R; r++) for(int c = 0; c < Cn; c++) if(!Bad(dem->data[r][c])) zlow = std::min(zlow,(double)(dem->data[r][c]));
        if(zlow > 1e29) { error = "The elevation model has no data"; return false; }
        auto block = [&](const GeoMapf * m, double fill, bool maxv) -> std::vector<double>
        {
            std::vector<double> out((size_t)(nx) * ny,fill);
            for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
            {
                double sum = 0, mx = -1e30; int n = 0;
                for(int r = j * coarse; r < std::min(R,(j + 1) * coarse); r++) for(int c = i * coarse; c < std::min(Cn,(i + 1) * coarse); c++)
                {
                    float x = m->data[r][c];
                    if(Bad(x)) continue;
                    sum += x; mx = std::max(mx,(double)(x)); n++;
                }
                if(n > 0) out[(size_t)(j) * nx + i] = maxv? mx : sum / n;
            }
            return out;
        };
        std::vector<double> t0 = block(dem,zlow,false);
        std::vector<double> b0 = buildings? block(buildings,0.0,true) : std::vector<double>((size_t)(nx) * ny,0.0);
        std::vector<double> z00 = z0map? block(z0map,P.z0,false) : std::vector<double>((size_t)(nx) * ny,P.z0);
        for(double & z : z00) z = std::max(z,1e-4);
        //(the margin: the terrain flattens to the mean height of the edge of the map)
        double edge = 0; int ne = 0;
        for(int i = 0; i < nx; i++) { edge += t0[(size_t)(i)] + t0[(size_t)(ny - 1) * nx + i]; ne += 2; }
        for(int j = 0; j < ny; j++) { edge += t0[(size_t)(j) * nx] + t0[(size_t)(j) * nx + nx - 1]; ne += 2; }
        edge /= std::max(1,ne);
        NX = nx + 2 * B; NY = ny + 2 * B;
        std::vector<double> terrain((size_t)(NX) * NY), build((size_t)(NX) * NY,0.0), z0((size_t)(NX) * NY);
        for(int j = 0; j < NY; j++) for(int i = 0; i < NX; i++)
        {
            int ii = std::clamp(i - B,0,nx - 1), jj = std::clamp(j - B,0,ny - 1);
            int d = std::max({B - i,i - (nx + B - 1),B - j,j - (ny + B - 1),0});
            double t = std::min(1.0,(double)(d) / B);
            t = t * t * (3.0 - 2.0 * t);
            size_t c = (size_t)(j) * NX + i, c0 = (size_t)(jj) * nx + ii;
            terrain[c] = t0[c0] * (1.0 - t) + edge * t;
            z0[c] = z00[c0];
            if(d == 0) build[c] = b0[c0];
        }
        //(the lowest layer: given, or a tenth of the column, 1 to 10 m: much thinner layers slow the iteration down)
        if(P.dz0 <= 0.0) P.dz0 = std::clamp(0.1 * dx * coarse,1.0,10.0);
        s.Setup(NX,NY,dx * coarse,dy * coarse,terrain,build,z0,P,dem->cellSizeY() < 0.0);
        if(log) log("Wind grid of " + std::to_string(nx) + " x " + std::to_string(ny) + " columns of " + std::to_string((int)(dx * coarse)) + " m (and a margin of " +
                    std::to_string(B) + "), " + std::to_string(s.nz) + " layers, " + std::to_string((size_t)(NX) * NY * s.nz) + " cells");
        //coarse to fine: a grid of half the columns first (its solution starts this one), when this one is large enough
        //for it to pay; buildings need the fine grid to stand in, so not with them
        bool has_buildings = false;
        for(double b : build) if(b > 0.0) { has_buildings = true; break; }
        if(sequence && !has_buildings && NX >= 40 && NY >= 40)
        {
            int cx = (NX + 1) / 2, cy = (NY + 1) / 2;
            std::vector<double> ct((size_t)(cx) * cy), cz((size_t)(cx) * cy);
            for(int j = 0; j < cy; j++) for(int i = 0; i < cx; i++)
            {
                double sum = 0, zs = 0; int n = 0;
                for(int b = 0; b < 2; b++) for(int a = 0; a < 2; a++)
                {
                    int ii = std::min(2 * i + a,NX - 1), jj = std::min(2 * j + b,NY - 1);
                    sum += terrain[(size_t)(jj) * NX + ii]; zs += z0[(size_t)(jj) * NX + ii]; n++;
                }
                ct[(size_t)(j) * cx + i] = sum / n; cz[(size_t)(j) * cx + i] = zs / n;
            }
            RansParams Pc = P;
            Pc.max_iterations = std::max(200,P.max_iterations / 2);
            RansSolver c;
            c.Setup(cx,cy,2.0 * dx * coarse,2.0 * dy * coarse,ct,{},cz,Pc,dem->cellSizeY() < 0.0);
            SolveOn(c,progress? [&](double f) { return progress(0.3 * f); } : std::function<bool(double)>(),log);
            if(!error.empty()) return false;
            s.StartFrom(c,0.0,0.0);
            if(log) log("Started from a grid twice as coarse (" + std::to_string(c.iterations) + " iterations there)");
        }
        converged = SolveOn(s,progress,log);
        if(!error.empty()) return false;
        if(log) log("Solved on the " + device + (gpu_note.empty()? std::string() : " (" + gpu_note + ")"));
        return true;
    }

    // a map of values of the solver's columns on the grid of the elevation model (no data where it has none)
    std::unique_ptr<GeoMapf> Map(const std::vector<double> & v) const
    {
        std::unique_ptr<GeoMapf> m(dem->GetCopy0());
        for(int r = 0; r < dem->nrRows(); r++) for(int c = 0; c < dem->nrCols(); c++)
        {
            if(Bad(dem->data[r][c])) { pcr::setMV(m->data[r][c]); continue; }
            m->data[r][c] = (float)(v[(size_t)(r / coarse + B) * NX + c / coarse + B]);
        }
        return m;
    }

    // the wind at a height above the ground: east, north, up, speed, direction (where it comes from, degrees), gust
    // (the mean plus three standard deviations of the turbulence), turbulence intensity
    struct Level { std::unique_ptr<GeoMapf> east, north, up, speed, direction, gust, turbulence; };
    Level At(double height) const
    {
        std::vector<double> ux, uy, uz, kk;
        s.At(height,ux,uy,uz,&kk);
        size_t n = ux.size();
        std::vector<double> vn(n), sp(n), dir(n), gust(n), ti(n);
        for(size_t c = 0; c < n; c++)
        {
            //(the solver's second component runs along the rows: south when the rows go south)
            vn[c] = s.rows_south? -uy[c] : uy[c];
            sp[c] = std::hypot(ux[c],vn[c]);
            double d = std::atan2(-ux[c],-vn[c]) * 180.0 / M_PI;
            dir[c] = d < 0? d + 360.0 : d;
            double sig = std::sqrt(2.0 * std::max(0.0,kk[c]) / 3.0);
            ti[c] = sp[c] > 0.1? sig / sp[c] : 0.0;
            gust[c] = sp[c] + 3.0 * sig;
        }
        Level L;
        L.east = Map(ux); L.north = Map(vn); L.up = Map(uz); L.speed = Map(sp); L.direction = Map(dir); L.gust = Map(gust); L.turbulence = Map(ti);
        return L;
    }
};

}

#endif // FWRANSMAPS_H
