#ifndef FHSURFACETOOLS_H
#define FHSURFACETOOLS_H

/*
 * Surfaces from points, and polygons around them:
 *  - ThiessenPolygons:      the Voronoi cells of points (the area closest to every point), with their attributes
 *  - Delaunay:              the Delaunay triangles of points (the neighbours of the Voronoi cells)
 *  - InterpolateTIN:        linear interpolation over the triangles
 *  - InterpolateSpline:     the regularized spline with tension (Mitasova and Mitas 1993; as v.surf.rst) over
 *                           overlapping segments, with leave-one-out cross validation
 *  - InterpolateBSpline:    a bicubic B-spline with Tikhonov smoothing (as v.surf.bspline), solved with conjugate
 *                           gradients, for many points (LiDAR, bathymetry)
 *  - ThiessenRainfall:      the rain of gauges over areas (catchments) with the Thiessen weights
 */

#include "fhgisutil.h"

namespace fhsurf
{

using fhgis::XY;
using fhgis::Path;

// the points of a layer with a value (attribute; empty: 1); points without a value are left out
struct Pt { double x, y, z; int f; };
inline std::vector<Pt> PointsOf(ShapeFile * s, const std::string & attribute, bool need_value = true)
{
    std::vector<Pt> p;
    std::vector<int> fid;
    std::vector<XY> xy = fhgis::FeaturePoints(s,&fid);
    ShapeLayer * l = s->GetLayerCount() > 0? s->GetLayer(0) : nullptr;
    for(size_t k = 0; k < xy.size(); k++)
    {
        if(!std::isfinite(xy[k].first)) continue;
        double z = 1.0;
        if(!attribute.empty() && l) z = fhgis::Attribute(l,attribute,fid[k],std::nan(""));
        if(need_value && !std::isfinite(z)) continue;
        p.push_back({xy[k].first,xy[k].second,z,fid[k]});
    }
    return p;
}

// clips a convex polygon by the half plane closer to a than to b
inline Path HalfPlane(const Path & poly, const XY & a, const XY & b, bool & cut)
{
    double mx = 0.5 * (a.first + b.first), my = 0.5 * (a.second + b.second);
    double nx = b.first - a.first, ny = b.second - a.second;
    auto side = [&](const XY & p) { return (p.first - mx) * nx + (p.second - my) * ny; };
    Path out;
    cut = false;
    for(size_t i = 0; i < poly.size(); i++)
    {
        const XY & p = poly[i];
        const XY & q = poly[(i + 1) % poly.size()];
        double sp = side(p), sq = side(q);
        if(sp <= 0) out.push_back(p);
        if((sp < 0 && sq > 0) || (sp > 0 && sq < 0))
        {
            double t = sp / (sp - sq);
            out.push_back({p.first + t * (q.first - p.first),p.second + t * (q.second - p.second)});
        }
        if(sp > 0) cut = true;
    }
    return out;
}

// the Voronoi cells of points inside a box, and the Delaunay neighbours (the points whose bisector makes an edge)
inline void Voronoi(const std::vector<XY> & pts, double x0, double y0, double x1, double y1, std::vector<Path> & cells, std::vector<std::vector<int>> & nb)
{
    size_t n = pts.size();
    cells.assign(n,Path());
    nb.assign(n,std::vector<int>());
    //(a grid of the points to visit the nearest first)
    double cs = std::max((x1 - x0),(y1 - y0)) / std::max(1.0,std::sqrt((double)(n)));
    int gx = std::max(1,(int)((x1 - x0) / cs) + 1), gy = std::max(1,(int)((y1 - y0) / cs) + 1);
    std::vector<std::vector<int>> grid((size_t)(gx) * gy);
    auto cell = [&](double x, double y, int & a, int & b) { a = std::clamp((int)((x - x0) / cs),0,gx - 1); b = std::clamp((int)((y - y0) / cs),0,gy - 1); };
    for(size_t i = 0; i < n; i++) { int a, b; cell(pts[i].first,pts[i].second,a,b); grid[(size_t)(b) * gx + a].push_back((int)(i)); }
    fhgis::ParallelRows((int)(n),[&](int i)
    {
        Path poly = {{x0,y0},{x1,y0},{x1,y1},{x0,y1}};
        std::vector<int> used;
        int a, b;
        cell(pts[(size_t)(i)].first,pts[(size_t)(i)].second,a,b);
        for(int ring = 0; ring <= std::max(gx,gy); ring++)
        {
            //(the cells of the grid at this ring; stop when they are farther than twice the farthest corner)
            double far2 = 0;
            for(auto & v : poly) far2 = std::max(far2,std::hypot(v.first - pts[(size_t)(i)].first,v.second - pts[(size_t)(i)].second));
            if(ring > 1 && (ring - 1) * cs > 2 * far2) break;
            std::vector<std::pair<double,int>> cand;
            for(int u = a - ring; u <= a + ring; u++) for(int v = b - ring; v <= b + ring; v++)
            {
                if(std::max(std::abs(u - a),std::abs(v - b)) != ring || u < 0 || v < 0 || u >= gx || v >= gy) continue;
                for(int j : grid[(size_t)(v) * gx + u]) if(j != i) cand.push_back({std::hypot(pts[(size_t)(j)].first - pts[(size_t)(i)].first,pts[(size_t)(j)].second - pts[(size_t)(i)].second),j});
            }
            std::sort(cand.begin(),cand.end());
            for(auto & c : cand)
            {
                if(c.first < 1e-12) continue;   //(duplicates)
                bool cut = false;
                Path p2 = HalfPlane(poly,pts[(size_t)(i)],pts[(size_t)(c.second)],cut);
                if(cut) { poly = p2; used.push_back(c.second); }
            }
        }
        //(the neighbours: points of which the bisector is an edge of the final cell)
        std::vector<int> nbi;
        for(int j : used)
        {
            const XY & p = pts[(size_t)(i)], & q = pts[(size_t)(j)];
            double mx = 0.5 * (p.first + q.first), my = 0.5 * (p.second + q.second), nx = q.first - p.first, ny = q.second - p.second;
            double len = std::hypot(nx,ny);
            int on = 0;
            for(auto & v : poly) if(std::fabs((v.first - mx) * nx + (v.second - my) * ny) / len < 1e-7 * std::max(1.0,len) + 1e-9) on++;
            if(on >= 2) nbi.push_back(j);
        }
        cells[(size_t)(i)] = poly;
        nb[(size_t)(i)] = nbi;
    });
}

struct Tri { int a, b, c; };

// the Delaunay triangles from the Voronoi neighbours
inline std::vector<Tri> Delaunay(const std::vector<XY> & pts, std::vector<Path> * cells_out = nullptr)
{
    std::vector<Tri> t;
    if(pts.size() < 3) return t;
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for(auto & p : pts) { x0 = std::min(x0,p.first); y0 = std::min(y0,p.second); x1 = std::max(x1,p.first); y1 = std::max(y1,p.second); }
    double pad = 1000.0 * std::max(x1 - x0,y1 - y0) + 1.0;
    std::vector<Path> cells;
    std::vector<std::vector<int>> nb;
    Voronoi(pts,x0 - pad,y0 - pad,x1 + pad,y1 + pad,cells,nb);
    std::vector<std::set<int>> ns(pts.size());
    for(size_t i = 0; i < pts.size(); i++) for(int j : nb[i]) { ns[i].insert(j); ns[(size_t)(j)].insert((int)(i)); }
    for(size_t i = 0; i < pts.size(); i++)
    {
        std::vector<std::pair<double,int>> a;
        for(int j : ns[i]) a.push_back({std::atan2(pts[(size_t)(j)].second - pts[i].second,pts[(size_t)(j)].first - pts[i].first),j});
        std::sort(a.begin(),a.end());
        for(size_t k = 0; k < a.size() && a.size() >= 2; k++)
        {
            int j = a[k].second, m = a[(k + 1) % a.size()].second;
            double da = a[(k + 1) % a.size()].first - a[k].first;
            if(da < 0) da += 2 * 3.14159265358979;
            if(da >= 3.14159265358979) continue;
            if(!(j > (int)(i) && m > (int)(i))) continue;
            if(ns[(size_t)(j)].count(m) == 0) continue;
            t.push_back({(int)(i),j,m});
        }
    }
    if(cells_out) *cells_out = cells;
    return t;
}

// linear interpolation over triangles into a map (cells outside the triangles: missing values)
inline GeoMapf * TinToMap(const std::vector<Pt> & p, const std::vector<Tri> & t, const GeoMapf * like)
{
    GeoMapf * m = fhgis::NewMV(like);
    for(const Tri & tr : t)
    {
        const Pt & A = p[(size_t)(tr.a)], & B = p[(size_t)(tr.b)], & C = p[(size_t)(tr.c)];
        double det = (B.y - C.y) * (A.x - C.x) + (C.x - B.x) * (A.y - C.y);
        if(std::fabs(det) < 1e-300) continue;
        double xmin = std::min({A.x,B.x,C.x}), xmax = std::max({A.x,B.x,C.x}), ymin = std::min({A.y,B.y,C.y}), ymax = std::max({A.y,B.y,C.y});
        int c0 = (int)(std::floor((xmin - like->west()) / like->cellSizeX())), c1 = (int)(std::floor((xmax - like->west()) / like->cellSizeX()));
        int r0 = (int)(std::floor((ymax - like->north()) / like->cellSizeY())), r1 = (int)(std::floor((ymin - like->north()) / like->cellSizeY()));
        if(r0 > r1) std::swap(r0,r1);
        if(c0 > c1) std::swap(c0,c1);
        for(int r = std::max(0,r0); r <= std::min(like->nrRows() - 1,r1); r++) for(int c = std::max(0,c0); c <= std::min(like->nrCols() - 1,c1); c++)
        {
            XY q = fhgis::CenterOf(like,r,c);
            double l1 = ((B.y - C.y) * (q.first - C.x) + (C.x - B.x) * (q.second - C.y)) / det;
            double l2 = ((C.y - A.y) * (q.first - C.x) + (A.x - C.x) * (q.second - C.y)) / det;
            double l3 = 1 - l1 - l2;
            if(l1 < -1e-9 || l2 < -1e-9 || l3 < -1e-9) continue;
            m->data[r][c] = (float)(l1 * A.z + l2 * B.z + l3 * C.z);
        }
    }
    return m;
}

// --- the regularized spline with tension -------------------------------------------------------------------------------

// the exponential integral E1(x), x > 0
inline double E1(double x)
{
    if(x <= 0) return std::numeric_limits<double>::infinity();
    if(x <= 1.0)
    {
        double s = 0, term = 1;
        for(int k = 1; k < 60; k++)
        {
            term *= -x / k;
            s += -term / k;
            if(std::fabs(term / k) < 1e-17) break;
        }
        return -0.5772156649015329 - std::log(x) + s;
    }
    //(the continued fraction, Lentz)
    double b = x + 1.0, c = 1e300, d = 1.0 / b, h = d;
    for(int i = 1; i < 200; i++)
    {
        double a = -(double)(i) * i;
        b += 2.0;
        d = 1.0 / (a * d + b);
        c = b + a / c;
        double del = c * d;
        h *= del;
        if(std::fabs(del - 1.0) < 1e-15) break;
    }
    return h * std::exp(-x);
}

// the radial basis of the spline with tension (r normalized)
inline double RstBasis(double r, double tension)
{
    if(r <= 0) return 0.0;
    double rho = 0.5 * tension * r;
    double x = rho * rho;
    if(x < 1e-8) return -x;   //(E1 + ln + gamma -> x for small x)
    return -(E1(x) + std::log(x) + 0.5772156649015329);
}

// solves a x = b (Gauss with pivots), a is n x n (row major); false: singular
inline bool SolveDense(std::vector<double> a, std::vector<double> b, std::vector<double> & x)
{
    size_t n = b.size();
    for(size_t k = 0; k < n; k++)
    {
        size_t p = k;
        for(size_t i = k + 1; i < n; i++) if(std::fabs(a[i * n + k]) > std::fabs(a[p * n + k])) p = i;
        if(std::fabs(a[p * n + k]) < 1e-14) return false;
        if(p != k) { for(size_t j = 0; j < n; j++) std::swap(a[k * n + j],a[p * n + j]); std::swap(b[k],b[p]); }
        for(size_t i = k + 1; i < n; i++)
        {
            double f = a[i * n + k] / a[k * n + k];
            if(f == 0) continue;
            for(size_t j = k; j < n; j++) a[i * n + j] -= f * a[k * n + j];
            b[i] -= f * b[k];
        }
    }
    x.assign(n,0.0);
    for(size_t i = n; i-- > 0;)
    {
        double s = b[i];
        for(size_t j = i + 1; j < n; j++) s -= a[i * n + j] * x[j];
        x[i] = s / a[i * n + i];
    }
    return true;
}

struct Rst
{
    double tension = 40, smooth = 0.1, norm = 1;
    std::vector<Pt> pts;
    std::vector<double> lam;
    double a0 = 0;
    double cx = 0, cy = 0;
    bool Fit()
    {
        size_t n = pts.size();
        if(n == 0) return false;
        std::vector<double> A((n + 1) * (n + 1),0.0), b(n + 1,0.0);
        for(size_t i = 0; i < n; i++)
        {
            for(size_t j = 0; j < n; j++) A[i * (n + 1) + j] = RstBasis(std::hypot(pts[i].x - pts[j].x,pts[i].y - pts[j].y) / norm,tension);
            A[i * (n + 1) + i] += smooth;
            A[i * (n + 1) + n] = 1.0;
            A[n * (n + 1) + i] = 1.0;
            b[i] = pts[i].z;
        }
        std::vector<double> x;
        if(!SolveDense(A,b,x)) return false;
        lam.assign(x.begin(),x.begin() + (long)(n));
        a0 = x[n];
        return true;
    }
    double At(double x, double y) const
    {
        double v = a0;
        for(size_t i = 0; i < pts.size(); i++) v += lam[i] * RstBasis(std::hypot(x - pts[i].x,y - pts[i].y) / norm,tension);
        return v;
    }
};

// the points near a box (at least npmin, at most npmax, the nearest to the middle)
inline std::vector<Pt> Near(const std::vector<Pt> & p, double x, double y, double half, size_t npmin, size_t npmax, int skip = -1)
{
    std::vector<std::pair<double,size_t>> d;
    d.reserve(p.size());
    for(size_t i = 0; i < p.size(); i++) if((int)(i) != skip) d.push_back({std::max(std::fabs(p[i].x - x),std::fabs(p[i].y - y)),i});
    size_t k = std::min(d.size(),std::max(npmin,(size_t)(std::count_if(d.begin(),d.end(),[&](const std::pair<double,size_t> & e){ return e.first <= half; }))));
    k = std::min(k,npmax);
    std::nth_element(d.begin(),d.begin() + (long)(std::min(k,d.size()) == 0? 0 : k - 1),d.end());
    std::vector<Pt> out;
    for(size_t i = 0; i < k; i++) out.push_back(p[d[i].second]);
    return out;
}

// the spline over segments of seg x seg cells; norm: the distance that the tension refers to
inline GeoMapf * SplineToMap(const std::vector<Pt> & p, const GeoMapf * like, double tension, double smooth, int seg, size_t npmin, size_t npmax, double & norm)
{
    double area = std::fabs(like->nrRows() * like->cellSizeY() * like->nrCols() * like->cellSizeX());
    norm = std::sqrt(area * npmin / std::max<size_t>(1,p.size()));
    GeoMapf * m = fhgis::NewMV(like);
    int R = like->nrRows(), C = like->nrCols();
    int sr = (R + seg - 1) / seg, sc = (C + seg - 1) / seg;
    double cs = std::fabs(like->cellSizeX());
    fhgis::ParallelRows(sr * sc,[&](int k)
    {
        int br = k / sc, bc = k % sc;
        int r0 = br * seg, c0 = bc * seg, r1 = std::min(R,r0 + seg), c1 = std::min(C,c0 + seg);
        XY mid = fhgis::CenterOf(like,(r0 + r1) / 2,(c0 + c1) / 2);
        Rst s;
        s.tension = tension; s.smooth = smooth; s.norm = norm;
        s.pts = Near(p,mid.first,mid.second,seg * cs,npmin,npmax);
        if(!s.Fit()) return;
        for(int r = r0; r < r1; r++) for(int c = c0; c < c1; c++) { XY q = fhgis::CenterOf(like,r,c); m->data[r][c] = (float)(s.At(q.first,q.second)); }
    });
    return m;
}

// leave-one-out cross validation of the spline at up to n points: the root mean square error
inline double SplineCrossValidation(const std::vector<Pt> & p, double tension, double smooth, double norm, size_t npmin, size_t npmax, size_t n)
{
    std::vector<size_t> idx(p.size());
    std::iota(idx.begin(),idx.end(),0);
    std::mt19937 rng(7);
    std::shuffle(idx.begin(),idx.end(),rng);
    idx.resize(std::min(n,idx.size()));
    std::vector<double> e(idx.size(),std::nan(""));
    fhgis::ParallelRows((int)(idx.size()),[&](int k)
    {
        size_t i = idx[(size_t)(k)];
        Rst s;
        s.tension = tension; s.smooth = smooth; s.norm = norm;
        s.pts = Near(p,p[i].x,p[i].y,0.0,npmin,npmax,(int)(i));
        if(s.Fit()) e[(size_t)(k)] = s.At(p[i].x,p[i].y) - p[i].z;
    });
    double ss = 0;
    size_t cnt = 0;
    for(double v : e) if(std::isfinite(v)) { ss += v * v; cnt++; }
    return cnt? std::sqrt(ss / cnt) : std::nan("");
}

// --- bicubic B-spline with smoothing -----------------------------------------------------------------------------------

inline void CubicB(double t, double w[4])
{
    double t2 = t * t, t3 = t2 * t;
    w[0] = (1 - t) * (1 - t) * (1 - t) / 6.0;
    w[1] = (3 * t3 - 6 * t2 + 4) / 6.0;
    w[2] = (-3 * t3 + 3 * t2 + 3 * t + 1) / 6.0;
    w[3] = t3 / 6.0;
}

// a bicubic B-spline with knots every step (m) over the map, least squares with lambda times the squared first
// differences of the coefficients; conjugate gradients
inline GeoMapf * BSplineToMap(const std::vector<Pt> & p, const GeoMapf * like, double step, double lambda, int iterations, double & rmse)
{
    double x0 = like->west(), y1 = like->north();
    double W = like->nrCols() * std::fabs(like->cellSizeX()), H = like->nrRows() * std::fabs(like->cellSizeY());
    int nx = (int)(std::ceil(W / step)) + 3, ny = (int)(std::ceil(H / step)) + 3;
    size_t K = (size_t)(nx) * ny;
    double mean = 0;
    for(auto & q : p) mean += q.z;
    mean /= std::max<size_t>(1,p.size());
    //(the 16 coefficients and weights of every point)
    struct Obs { int k0; double w[16]; double z; };
    std::vector<Obs> obs;
    auto basis = [&](double x, double y, int & i0, int & j0, double w[16])
    {
        double u = (x - x0) / step, v = (y1 - y) / step;
        int iu = (int)(std::floor(u)), iv = (int)(std::floor(v));
        double a[4], b[4];
        CubicB(u - iu,a);
        CubicB(v - iv,b);
        i0 = iu; j0 = iv;
        for(int r = 0; r < 4; r++) for(int c = 0; c < 4; c++) w[r * 4 + c] = b[r] * a[c];
    };
    for(auto & q : p)
    {
        Obs o;
        int i0, j0;
        basis(q.x,q.y,i0,j0,o.w);
        if(i0 < 0 || j0 < 0 || i0 + 3 >= nx || j0 + 3 >= ny) continue;
        o.k0 = j0 * nx + i0;
        o.z = q.z - mean;
        obs.push_back(o);
    }
    auto apply = [&](const std::vector<double> & c, std::vector<double> & out)
    {
        out.assign(K,0.0);
        for(auto & o : obs)
        {
            double v = 0;
            for(int r = 0; r < 4; r++) for(int k = 0; k < 4; k++) v += o.w[r * 4 + k] * c[(size_t)(o.k0 + r * nx + k)];
            for(int r = 0; r < 4; r++) for(int k = 0; k < 4; k++) out[(size_t)(o.k0 + r * nx + k)] += o.w[r * 4 + k] * v;
        }
        for(int j = 0; j < ny; j++) for(int i = 0; i < nx; i++)
        {
            size_t k = (size_t)(j) * nx + i;
            double s = 0;
            if(i + 1 < nx) s += c[k] - c[k + 1];
            if(i > 0) s += c[k] - c[k - 1];
            if(j + 1 < ny) s += c[k] - c[k + (size_t)(nx)];
            if(j > 0) s += c[k] - c[k - (size_t)(nx)];
            out[k] += lambda * s + 1e-10 * c[k];
        }
    };
    std::vector<double> b(K,0.0), x(K,0.0), r, d, q;
    for(auto & o : obs) for(int rr = 0; rr < 4; rr++) for(int k = 0; k < 4; k++) b[(size_t)(o.k0 + rr * nx + k)] += o.w[rr * 4 + k] * o.z;
    r = b;
    d = r;
    double rr0 = 0;
    for(double v : r) rr0 += v * v;
    double rr = rr0;
    for(int it = 0; it < iterations && rr > 1e-20 * std::max(1.0,rr0); it++)
    {
        apply(d,q);
        double dq = 0;
        for(size_t k = 0; k < K; k++) dq += d[k] * q[k];
        if(dq <= 0) break;
        double a = rr / dq;
        for(size_t k = 0; k < K; k++) { x[k] += a * d[k]; r[k] -= a * q[k]; }
        double rn = 0;
        for(double v : r) rn += v * v;
        double bt = rn / rr;
        rr = rn;
        for(size_t k = 0; k < K; k++) d[k] = r[k] + bt * d[k];
    }
    double ss = 0;
    for(auto & o : obs)
    {
        double v = 0;
        for(int r2 = 0; r2 < 4; r2++) for(int k = 0; k < 4; k++) v += o.w[r2 * 4 + k] * x[(size_t)(o.k0 + r2 * nx + k)];
        ss += (v - o.z) * (v - o.z);
    }
    rmse = obs.empty()? std::nan("") : std::sqrt(ss / obs.size());
    GeoMapf * m = fhgis::NewMV(like);
    fhgis::ParallelRows(like->nrRows(),[&](int r2)
    {
        for(int c = 0; c < like->nrCols(); c++)
        {
            XY q2 = fhgis::CenterOf(like,r2,c);
            int i0, j0;
            double w[16];
            basis(q2.first,q2.second,i0,j0,w);
            if(i0 < 0 || j0 < 0 || i0 + 3 >= nx || j0 + 3 >= ny) continue;
            double v = mean;
            for(int a = 0; a < 4; a++) for(int k = 0; k < 4; k++) v += w[a * 4 + k] * x[(size_t)((j0 + a) * nx + i0 + k)];
            m->data[r2][c] = (float)(v);
        }
    });
    return m;
}

} // namespace fhsurf

// (defined in fhsurfacetools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterSurfaceTools();

#endif // FHSURFACETOOLS_H
