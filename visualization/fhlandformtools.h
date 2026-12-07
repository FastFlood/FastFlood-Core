#ifndef FHLANDFORMTOOLS_H
#define FHLANDFORMTOOLS_H

/*
 * Landforms and neighbourhoods:
 *  - Geomorphons:         the ten landforms of Jasiewicz and Stepinski (2013) from the lines of sight in 8 directions
 *  - TerrainParameters:   a quadratic surface fitted over a window of any size (Wood 1996): slope, aspect, profile
 *                         and plan curvature, minimum and maximum curvature, and the features (peak, ridge, pass,
 *                         channel, pit, planar) at that scale (as r.param.scale)
 *  - WindowStatistics:    statistics of a moving window (square or circle, weights) with the median, mode,
 *                         percentiles, diversity and interspersion (as r.neighbors)
 *  - Texture:             texture of the grey levels of a window (Haralick 1973; as r.texture)
 */

#include "fhgisutil.h"

namespace fhland
{

// --- geomorphons -------------------------------------------------------------------------------------------------------

enum { FLAT = 1, PEAK, RIDGE, SHOULDER, SPUR, SLOPE, HOLLOW, FOOTSLOPE, VALLEY, PIT };

inline const std::vector<std::pair<int,std::string>> & GeomorphonNames()
{
    static const std::vector<std::pair<int,std::string>> n = {{1,"Flat"},{2,"Peak"},{3,"Ridge"},{4,"Shoulder"},{5,"Spur"},{6,"Slope"},{7,"Hollow"},{8,"Footslope"},{9,"Valley"},{10,"Pit"}};
    return n;
}

// the landform of the number of directions lower (the terrain falls away) and higher (rises), Jasiewicz and
// Stepinski (2013), table 2
inline int GeomorphonOf(int lower, int higher)
{
    static const int t[9][9] = {
        //higher: 0        1          2          3          4          5          6          7       8
        {FLAT,     FLAT,     FLAT,     FOOTSLOPE,FOOTSLOPE,VALLEY,   VALLEY,   VALLEY,   PIT},     //lower 0
        {FLAT,     FLAT,     FOOTSLOPE,FOOTSLOPE,FOOTSLOPE,VALLEY,   VALLEY,   VALLEY,   0},       //1
        {FLAT,     SHOULDER, SLOPE,    SLOPE,    HOLLOW,   HOLLOW,   VALLEY,   0,        0},       //2
        {SHOULDER, SHOULDER, SLOPE,    SLOPE,    SLOPE,    HOLLOW,   0,        0,        0},       //3
        {SHOULDER, SHOULDER, SPUR,     SLOPE,    SLOPE,    0,        0,        0,        0},       //4
        {RIDGE,    RIDGE,    SPUR,     SPUR,     0,        0,        0,        0,        0},       //5
        {RIDGE,    RIDGE,    RIDGE,    0,        0,        0,        0,        0,        0},       //6
        {RIDGE,    RIDGE,    0,        0,        0,        0,        0,        0,        0},       //7
        {PEAK,     0,        0,        0,        0,        0,        0,        0,        0}};      //8
    lower = std::clamp(lower,0,8);
    higher = std::clamp(higher,0,8 - lower);
    return t[lower][higher];
}

// geomorphons: radius (m) of the search, flat (degrees): the angle below which the terrain counts as level, skip
// (cells): the nearest cells left out (noise); also the ternary pattern counts when wanted
inline GeoMapf * Geomorphons(const GeoMapf * dem, double radius, double flat_deg, int skip, GeoMapf * lower_out = nullptr, GeoMapf * higher_out = nullptr)
{
    double dx, dy;
    fhgis::CellMeters(dem,dx,dy);
    int R = dem->nrRows(), C = dem->nrCols();
    GeoMapf * out = fhgis::NewMV(dem);
    static const int DR[8] = {-1,-1,0,1,1,1,0,-1}, DC[8] = {0,1,1,1,0,-1,-1,-1};
    double tflat = std::tan(flat_deg * 3.14159265358979 / 180.0);
    fhgis::ParallelRows(R,[&](int r)
    {
        for(int c = 0; c < C; c++)
        {
            float z0 = dem->data[r][c];
            if(fhgis::IsMV(z0)) continue;
            int lower = 0, higher = 0;
            for(int k = 0; k < 8; k++)
            {
                double step = std::hypot(DR[k] * dy,DC[k] * dx);
                int n = std::max(1,(int)(radius / step));
                double up = -1e30, down = -1e30;
                bool any = false;
                for(int s = std::max(1,skip + 1); s <= n; s++)
                {
                    int rr = r + DR[k] * s, cc = c + DC[k] * s;
                    if(rr < 0 || cc < 0 || rr >= R || cc >= C) break;
                    float z = dem->data[rr][cc];
                    if(fhgis::IsMV(z)) continue;
                    double t = (z - z0) / (s * step);
                    up = std::max(up,t);       //(the zenith side: the highest line of sight)
                    down = std::max(down,-t);  //(the nadir side: the lowest)
                    any = true;
                }
                if(!any) continue;
                //(the zenith and nadir angles: 90 - the angle up, 90 - the angle down)
                double phi = 90.0 - std::atan(up) * 180.0 / 3.14159265358979;
                double psi = 90.0 - std::atan(down) * 180.0 / 3.14159265358979;
                double t = std::atan(tflat) * 180.0 / 3.14159265358979;
                if(psi - phi > t) higher++;
                else if(phi - psi > t) lower++;
            }
            out->data[r][c] = (float)(GeomorphonOf(lower,higher));
            if(lower_out) lower_out->data[r][c] = (float)(lower);
            if(higher_out) higher_out->data[r][c] = (float)(higher);
        }
    });
    return out;
}

// --- quadratic surface (r.param.scale) ---------------------------------------------------------------------------------

enum { PLANAR = 1, F_PIT, CHANNEL, PASS, F_RIDGE, F_PEAK };

inline const std::vector<std::pair<int,std::string>> & FeatureNames()
{
    static const std::vector<std::pair<int,std::string>> n = {{1,"Planar"},{2,"Pit"},{3,"Channel"},{4,"Pass"},{5,"Ridge"},{6,"Peak"}};
    return n;
}

struct Quadric { std::vector<GeoMapf *> maps; std::vector<std::string> names; };

// solves the 6 x 6 system a x = b (Gauss with pivots); false: singular
inline bool Solve6(double a[6][6], double b[6], double x[6])
{
    double m[6][7];
    for(int i = 0; i < 6; i++) { for(int j = 0; j < 6; j++) m[i][j] = a[i][j]; m[i][6] = b[i]; }
    for(int k = 0; k < 6; k++)
    {
        int p = k;
        for(int i = k + 1; i < 6; i++) if(std::fabs(m[i][k]) > std::fabs(m[p][k])) p = i;
        if(std::fabs(m[p][k]) < 1e-300) return false;
        for(int j = 0; j < 7; j++) std::swap(m[k][j],m[p][j]);
        for(int i = 0; i < 6; i++)
        {
            if(i == k) continue;
            double f = m[i][k] / m[k][k];
            for(int j = k; j < 7; j++) m[i][j] -= f * m[k][j];
        }
    }
    for(int i = 0; i < 6; i++) x[i] = m[i][6] / m[i][i];
    return true;
}

// z = a x² + b y² + c x y + d x + e y + f over a window of size cells (odd), weights 1 / distance^exponent (0: equal);
// parameters: slope, aspect, profile, plan, longitudinal, cross, minimum, maximum (curvatures, 1/m, convex
// positive), features (with slope_tol degrees and curv_tol 1/m)
inline Quadric FitQuadric(const GeoMapf * dem, int size, double exponent, const std::vector<std::string> & params, double slope_tol, double curv_tol)
{
    Quadric q;
    int R = dem->nrRows(), C = dem->nrCols();
    double dx, dy;
    fhgis::CellMeters(dem,dx,dy);
    int h = std::max(1,size / 2);
    for(const std::string & p : params) { q.maps.push_back(fhgis::NewMV(dem)); q.names.push_back(p); }
    double ts = std::tan(slope_tol * 3.14159265358979 / 180.0);
    fhgis::ParallelRows(R,[&](int r)
    {
        for(int c = 0; c < C; c++)
        {
            float z0 = dem->data[r][c];
            if(fhgis::IsMV(z0)) continue;
            double A[6][6] = {}, B[6] = {};
            int n = 0;
            for(int i = -h; i <= h; i++) for(int j = -h; j <= h; j++)
            {
                int rr = r + i, cc = c + j;
                if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
                float z = dem->data[rr][cc];
                if(fhgis::IsMV(z)) continue;
                double x = j * dx, y = -i * dy;
                double d = std::hypot(x,y);
                double w = exponent > 0 && d > 0? std::pow(d / std::min(dx,dy),-exponent) : 1.0;
                double v[6] = {x * x,y * y,x * y,x,y,1.0};
                for(int a = 0; a < 6; a++) { for(int b = 0; b < 6; b++) A[a][b] += w * v[a] * v[b]; B[a] += w * v[a] * (z - z0); }
                n++;
            }
            double k[6];
            if(n < 6 || !Solve6(A,B,k)) continue;
            double zxx = 2 * k[0], zyy = 2 * k[1], zxy = k[2], p = k[3], qq = k[4];
            double g2 = p * p + qq * qq;
            double slope = std::atan(std::sqrt(g2));
            double aspect = std::atan2(-p,-qq) * 180.0 / 3.14159265358979;
            if(aspect < 0) aspect += 360.0;
            double prof = 0, plan = 0, lon = 0, cros = 0;
            if(g2 > 1e-12)
            {
                prof = -(zxx * p * p + 2 * zxy * p * qq + zyy * qq * qq) / (g2 * std::pow(1 + g2,1.5));
                plan = -(zxx * qq * qq - 2 * zxy * p * qq + zyy * p * p) / std::pow(g2,1.5);
                lon = -(zxx * p * p + 2 * zxy * p * qq + zyy * qq * qq) / g2;
                cros = -(zxx * qq * qq - 2 * zxy * p * qq + zyy * p * p) / g2;
            }
            //(the curvatures in the main directions: the eigenvalues of the second derivatives, convex positive)
            double tr = zxx + zyy, det = zxx * zyy - zxy * zxy;
            double disc = std::sqrt(std::max(0.0,0.25 * tr * tr - det));
            double e1 = 0.5 * tr + disc, e2 = 0.5 * tr - disc;   //(e1 >= e2; concave up positive)
            double kmax = -e2, kmin = -e1;
            int feature = PLANAR;
            if(std::sqrt(g2) > ts)
            {
                if(cros > curv_tol) feature = F_RIDGE;
                else if(cros < -curv_tol) feature = CHANNEL;
            }
            else
            {
                if(kmax > curv_tol && kmin > curv_tol) feature = F_PEAK;
                else if(kmax < -curv_tol && kmin < -curv_tol) feature = F_PIT;
                else if(kmax > curv_tol && kmin < -curv_tol) feature = PASS;
                else if(kmax > curv_tol) feature = F_RIDGE;
                else if(kmin < -curv_tol) feature = CHANNEL;
            }
            for(size_t m = 0; m < q.names.size(); m++)
            {
                const std::string & nm = q.names[m];
                double v = std::nan("");
                if(nm == "elevation") v = z0 + k[5];
                else if(nm == "slope") v = slope * 180.0 / 3.14159265358979;
                else if(nm == "aspect") v = aspect;
                else if(nm == "profile") v = prof;
                else if(nm == "plan") v = plan;
                else if(nm == "longitudinal") v = lon;
                else if(nm == "cross") v = cros;
                else if(nm == "minimum") v = kmin;
                else if(nm == "maximum") v = kmax;
                else if(nm == "features") v = feature;
                q.maps[m]->data[r][c] = (float)(v);
            }
        }
    });
    return q;
}

// --- window statistics (r.neighbors) -----------------------------------------------------------------------------------

// method: average, median, mode, minimum, maximum, range, stddev, variance, sum, count, diversity (number of
// different values), interspersion (percent of the cells that differ from the middle), percentile
// shape: square or circle; weights: none or gaussian (sigma in cells)
inline GeoMapf * WindowStatistics(const GeoMapf * m, const std::string & method, int size, const std::string & shape, const std::string & weights, double sigma, double percentile)
{
    int R = m->nrRows(), C = m->nrCols();
    int h = std::max(0,size / 2);
    GeoMapf * out = fhgis::NewMV(m);
    std::vector<std::pair<int,int>> offs;
    std::vector<double> wts;
    for(int i = -h; i <= h; i++) for(int j = -h; j <= h; j++)
    {
        if(shape == "circle" && i * i + j * j > (h + 0.5) * (h + 0.5)) continue;
        offs.push_back({i,j});
        wts.push_back(weights == "gaussian"? std::exp(-(i * i + j * j) / (2.0 * std::max(1e-6,sigma) * std::max(1e-6,sigma))) : 1.0);
    }
    fhgis::ParallelRows(R,[&](int r)
    {
        std::vector<std::pair<double,double>> v;
        for(int c = 0; c < C; c++)
        {
            v.clear();
            for(size_t k = 0; k < offs.size(); k++)
            {
                int rr = r + offs[k].first, cc = c + offs[k].second;
                if(rr < 0 || cc < 0 || rr >= R || cc >= C) continue;
                float z = m->data[rr][cc];
                if(fhgis::IsMV(z)) continue;
                v.push_back({z,wts[k]});
            }
            if(v.empty()) continue;
            double res = std::nan("");
            double sw = 0, s = 0;
            for(auto & p : v) { sw += p.second; s += p.first * p.second; }
            auto quant = [&](double q)
            {
                std::sort(v.begin(),v.end());
                double target = q * sw, acc = 0;
                for(size_t k = 0; k < v.size(); k++)
                {
                    double next = acc + v[k].second;
                    if(next >= target)
                    {
                        //(between the middles of the weights of neighbouring values)
                        if(k + 1 < v.size() && weights != "gaussian" && v.size() > 1)
                        {
                            double pos = q * (v.size() - 1);
                            size_t lo = (size_t)(std::floor(pos));
                            double f = pos - lo;
                            return v[lo].first + f * (v[std::min(lo + 1,v.size() - 1)].first - v[lo].first);
                        }
                        return v[k].first;
                    }
                    acc = next;
                }
                return v.back().first;
            };
            if(method == "average") res = s / sw;
            else if(method == "sum") res = s;
            else if(method == "count") res = (double)(v.size());
            else if(method == "minimum" || method == "maximum" || method == "range")
            {
                double mn = 1e300, mx = -1e300;
                for(auto & p : v) { mn = std::min(mn,p.first); mx = std::max(mx,p.first); }
                res = method == "minimum"? mn : (method == "maximum"? mx : mx - mn);
            }
            else if(method == "variance" || method == "stddev")
            {
                double mean = s / sw, ss = 0;
                for(auto & p : v) ss += p.second * (p.first - mean) * (p.first - mean);
                res = ss / sw;
                if(method == "stddev") res = std::sqrt(res);
            }
            else if(method == "median") res = quant(0.5);
            else if(method == "quart1") res = quant(0.25);
            else if(method == "quart3") res = quant(0.75);
            else if(method == "perc90") res = quant(0.9);
            else if(method == "percentile") res = quant(std::clamp(percentile / 100.0,0.0,1.0));
            else if(method == "mode" || method == "diversity")
            {
                std::map<double,double> cnt;
                for(auto & p : v) cnt[p.first] += p.second;
                if(method == "diversity") res = (double)(cnt.size());
                else
                {
                    double best = -1;
                    for(auto & kv : cnt) if(kv.second > best) { best = kv.second; res = kv.first; }
                }
            }
            else if(method == "interspersion")
            {
                float z0 = m->data[r][c];
                if(fhgis::IsMV(z0)) continue;
                int diff = 0;
                for(auto & p : v) if(p.first != z0) diff++;
                res = 100.0 * diff / std::max<size_t>(1,v.size() - 1);
            }
            out->data[r][c] = (float)(res);
        }
    });
    return out;
}

// --- texture (Haralick) ------------------------------------------------------------------------------------------------

// measure: asm (angular second moment), contrast, correlation, variance, homogeneity (inverse difference moment),
// entropy, dissimilarity, mean, sum_average, difference_variance; grey levels quantized over the range of the map;
// direction: all (the average of 0, 45, 90, 135 degrees) or one of them
inline GeoMapf * Texture(const GeoMapf * m, const std::string & measure, int size, int distance, int levels, const std::string & direction)
{
    int R = m->nrRows(), C = m->nrCols();
    levels = std::clamp(levels,2,256);
    double mn = 1e300, mx = -1e300;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = m->data[r][c]; if(!fhgis::IsMV(v)) { mn = std::min(mn,(double)(v)); mx = std::max(mx,(double)(v)); } }
    GeoMapf * out = fhgis::NewMV(m);
    if(mx < mn) return out;
    std::vector<int> q((size_t)(R) * C,-1);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float v = m->data[r][c];
        if(fhgis::IsMV(v)) continue;
        q[(size_t)(r) * C + c] = mx > mn? std::min(levels - 1,(int)((v - mn) / (mx - mn) * levels)) : 0;
    }
    std::vector<std::pair<int,int>> dirs;
    if(direction == "0" || direction == "all") dirs.push_back({0,distance});
    if(direction == "45" || direction == "all") dirs.push_back({-distance,distance});
    if(direction == "90" || direction == "all") dirs.push_back({-distance,0});
    if(direction == "135" || direction == "all") dirs.push_back({-distance,-distance});
    int h = std::max(1,size / 2);
    fhgis::ParallelRows(R,[&](int r)
    {
        std::vector<double> P((size_t)(levels) * levels);
        for(int c = 0; c < C; c++)
        {
            if(q[(size_t)(r) * C + c] < 0) continue;
            double total = 0;
            int nd = 0;
            for(auto & d : dirs)
            {
                std::fill(P.begin(),P.end(),0.0);
                double n = 0;
                for(int i = -h; i <= h; i++) for(int j = -h; j <= h; j++)
                {
                    int r1 = r + i, c1 = c + j, r2 = r1 + d.first, c2 = c1 + d.second;
                    if(r1 < 0 || c1 < 0 || r1 >= R || c1 >= C || r2 < 0 || c2 < 0 || r2 >= R || c2 >= C) continue;
                    if(std::abs(r2 - r) > h || std::abs(c2 - c) > h) continue;
                    int a = q[(size_t)(r1) * C + c1], b = q[(size_t)(r2) * C + c2];
                    if(a < 0 || b < 0) continue;
                    //(symmetric)
                    P[(size_t)(a) * levels + b] += 1; P[(size_t)(b) * levels + a] += 1; n += 2;
                }
                if(n <= 0) continue;
                for(double & p : P) p /= n;
                double mu = 0, var = 0;
                for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) mu += a * P[(size_t)(a) * levels + b];
                for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) var += (a - mu) * (a - mu) * P[(size_t)(a) * levels + b];
                double v = 0;
                if(measure == "asm") { for(double p : P) v += p * p; }
                else if(measure == "contrast") { for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) v += (a - b) * (a - b) * P[(size_t)(a) * levels + b]; }
                else if(measure == "dissimilarity") { for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) v += std::abs(a - b) * P[(size_t)(a) * levels + b]; }
                else if(measure == "homogeneity") { for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) v += P[(size_t)(a) * levels + b] / (1.0 + (a - b) * (a - b)); }
                else if(measure == "entropy") { for(double p : P) if(p > 0) v -= p * std::log(p); }
                else if(measure == "variance") v = var;
                else if(measure == "mean") v = mu;
                else if(measure == "correlation")
                {
                    if(var <= 1e-12) v = 1.0;
                    else { for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) v += (a - mu) * (b - mu) * P[(size_t)(a) * levels + b]; v /= var; }
                }
                else if(measure == "sum_average") { for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) v += (a + b) * P[(size_t)(a) * levels + b]; }
                else if(measure == "difference_variance")
                {
                    std::vector<double> pd((size_t)(levels),0.0);
                    for(int a = 0; a < levels; a++) for(int b = 0; b < levels; b++) pd[(size_t)(std::abs(a - b))] += P[(size_t)(a) * levels + b];
                    double md = 0;
                    for(int k = 0; k < levels; k++) md += k * pd[(size_t)(k)];
                    for(int k = 0; k < levels; k++) v += (k - md) * (k - md) * pd[(size_t)(k)];
                }
                total += v;
                nd++;
            }
            if(nd > 0) out->data[r][c] = (float)(total / nd);
        }
    });
    return out;
}

} // namespace fhland

// (defined in fhlandformtools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterLandformTools();

#endif // FHLANDFORMTOOLS_H
