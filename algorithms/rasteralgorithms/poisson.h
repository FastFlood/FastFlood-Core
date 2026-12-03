#ifndef POISSON_H
#define POISSON_H

/*
 * The Poisson equation on a grid: laplacian(u) = f (f in units of u per m2) on the cells of a domain, with the cells of
 * known value fixed (Dirichlet) and no flow across the edge of the domain and the missing cells (Neumann). The five
 * point laplacian with the cell sizes dx and dy; conjugate gradients with a Jacobi preconditioner, started from the
 * solution of the grid of twice the cell size (coarse to fine), so the large scales converge in few iterations.
 * With f = 0 the solution is the smoothest (harmonic) surface through the fixed cells: a fill of gaps, a potential.
 */

#include <vector>
#include <cmath>
#include <algorithm>
#include <functional>

struct PoissonProblem
{
    int rows = 0, cols = 0;
    double dx = 1.0, dy = 1.0;
    std::vector<char> domain;            // 1: a cell of the domain
    std::vector<char> fixed;             // 1: the value is known
    std::vector<double> value;           // the known values (fixed cells), the first guess elsewhere
    std::vector<double> f;               // the right hand side (units of u per m2)
};

struct PoissonResult
{
    std::vector<double> u;
    int iterations = 0;
    double residual = 0.0;               // relative residual at the end
};

namespace poisson_detail
{

// y = A x, A the negative laplacian of the free cells (the fixed cells are 0 in x and add nothing)
inline void Apply(const PoissonProblem & p, const std::vector<double> & x, std::vector<double> & y)
{
    const double ax = 1.0 / (p.dx * p.dx), ay = 1.0 / (p.dy * p.dy);
    const int R = p.rows, C = p.cols;
    #pragma omp parallel for
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++)
        {
            size_t i = (size_t)(r) * C + c;
            if(!p.domain[i] || p.fixed[i])
            {
                y[i] = 0.0;
                continue;
            }
            double s = 0.0;
            auto nb = [&](int rr, int cc, double a)
            {
                if(rr < 0 || cc < 0 || rr >= R || cc >= C) return;
                size_t j = (size_t)(rr) * C + cc;
                if(!p.domain[j]) return;
                s += a * (x[i] - (p.fixed[j]? 0.0 : x[j]));
            };
            nb(r,c - 1,ax); nb(r,c + 1,ax); nb(r - 1,c,ay); nb(r + 1,c,ay);
            y[i] = s;
        }
    }
}

// the diagonal of A (0 for the fixed and outside cells)
inline std::vector<double> Diagonal(const PoissonProblem & p)
{
    const double ax = 1.0 / (p.dx * p.dx), ay = 1.0 / (p.dy * p.dy);
    const int R = p.rows, C = p.cols;
    std::vector<double> d((size_t)(R) * C,0.0);
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        size_t i = (size_t)(r) * C + c;
        if(!p.domain[i] || p.fixed[i]) continue;
        auto in = [&](int rr, int cc) { return rr >= 0 && cc >= 0 && rr < R && cc < C && p.domain[(size_t)(rr) * C + cc]; };
        d[i] = (in(r,c - 1)? ax : 0.0) + (in(r,c + 1)? ax : 0.0) + (in(r - 1,c)? ay : 0.0) + (in(r + 1,c)? ay : 0.0);
    }
    return d;
}

inline double Dot(const std::vector<double> & a, const std::vector<double> & b)
{
    double s = 0.0;
    const long long n = (long long)(a.size());
    #pragma omp parallel for reduction(+:s)
    for(long long i = 0; i < n; i++) s += a[(size_t)(i)] * b[(size_t)(i)];
    return s;
}

// conjugate gradients on the free cells, u holds the first guess and the fixed values
inline void Solve(const PoissonProblem & p, std::vector<double> & u, double tol, int max_iter, int & iters, double & rel, const std::function<bool(int)> & tick)
{
    const size_t N = (size_t)(p.rows) * p.cols;
    const double ax = 1.0 / (p.dx * p.dx), ay = 1.0 / (p.dy * p.dy);
    //b = -f + the fixed neighbours
    std::vector<double> b(N,0.0);
    bool has_fixed = false;
    for(size_t i = 0; i < N; i++) if(p.domain[i] && p.fixed[i]) { has_fixed = true; break; }
    for(int r = 0; r < p.rows; r++) for(int c = 0; c < p.cols; c++)
    {
        size_t i = (size_t)(r) * p.cols + c;
        if(!p.domain[i] || p.fixed[i]) continue;
        double s = -p.f[i];
        auto nb = [&](int rr, int cc, double a)
        {
            if(rr < 0 || cc < 0 || rr >= p.rows || cc >= p.cols) return;
            size_t j = (size_t)(rr) * p.cols + cc;
            if(p.domain[j] && p.fixed[j]) s += a * u[j];
        };
        nb(r,c - 1,ax); nb(r,c + 1,ax); nb(r - 1,c,ay); nb(r + 1,c,ay);
        b[i] = s;
    }
    //(without fixed cells only the differences are known: the mean of f is taken out so a solution exists)
    if(!has_fixed)
    {
        double m = 0.0; size_t n = 0;
        for(size_t i = 0; i < N; i++) if(p.domain[i]) { m += b[i]; n++; }
        if(n > 0) { m /= (double)(n); for(size_t i = 0; i < N; i++) if(p.domain[i]) b[i] -= m; }
    }
    std::vector<double> x(N,0.0), d = Diagonal(p);
    for(size_t i = 0; i < N; i++) if(p.domain[i] && !p.fixed[i]) x[i] = u[i];
    std::vector<double> r(N), z(N), q(N), Ax(N);
    Apply(p,x,Ax);
    for(size_t i = 0; i < N; i++) r[i] = (p.domain[i] && !p.fixed[i])? b[i] - Ax[i] : 0.0;
    double bn = std::sqrt(Dot(b,b));
    if(bn <= 0.0) bn = 1.0;
    for(size_t i = 0; i < N; i++) z[i] = d[i] > 0.0? r[i] / d[i] : 0.0;
    std::vector<double> s = z;
    double rz = Dot(r,z);
    iters = 0;
    rel = std::sqrt(Dot(r,r)) / bn;
    while(iters < max_iter && rel > tol)
    {
        Apply(p,s,q);
        double sq = Dot(s,q);
        if(sq <= 0.0) break;
        double a = rz / sq;
        #pragma omp parallel for
        for(long long i = 0; i < (long long)(N); i++) { x[(size_t)(i)] += a * s[(size_t)(i)]; r[(size_t)(i)] -= a * q[(size_t)(i)]; }
        for(size_t i = 0; i < N; i++) z[i] = d[i] > 0.0? r[i] / d[i] : 0.0;
        double rz2 = Dot(r,z);
        double beta = rz2 / std::max(1e-300,rz);
        rz = rz2;
        #pragma omp parallel for
        for(long long i = 0; i < (long long)(N); i++) s[(size_t)(i)] = z[(size_t)(i)] + beta * s[(size_t)(i)];
        iters++;
        rel = std::sqrt(Dot(r,r)) / bn;
        if(tick && (iters % 50) == 0 && !tick(iters)) break;
    }
    for(size_t i = 0; i < N; i++) if(p.domain[i] && !p.fixed[i]) u[i] = x[i];
}

// the problem on the grid of twice the cell size
inline PoissonProblem Coarsen(const PoissonProblem & p)
{
    PoissonProblem q;
    q.rows = (p.rows + 1) / 2; q.cols = (p.cols + 1) / 2;
    q.dx = 2.0 * p.dx; q.dy = 2.0 * p.dy;
    size_t N = (size_t)(q.rows) * q.cols;
    q.domain.assign(N,0); q.fixed.assign(N,0); q.value.assign(N,0.0); q.f.assign(N,0.0);
    for(int r = 0; r < q.rows; r++) for(int c = 0; c < q.cols; c++)
    {
        size_t i = (size_t)(r) * q.cols + c;
        double fs = 0.0, vs = 0.0, gs = 0.0; int nd = 0, nf = 0;
        for(int a = 0; a < 2; a++) for(int b = 0; b < 2; b++)
        {
            int rr = 2 * r + a, cc = 2 * c + b;
            if(rr >= p.rows || cc >= p.cols) continue;
            size_t j = (size_t)(rr) * p.cols + cc;
            if(!p.domain[j]) continue;
            nd++; fs += p.f[j]; gs += p.value[j];
            if(p.fixed[j]) { nf++; vs += p.value[j]; }
        }
        if(nd == 0) continue;
        q.domain[i] = 1;
        q.f[i] = fs / nd;
        if(nf > 0) { q.fixed[i] = 1; q.value[i] = vs / nf; }
        else q.value[i] = gs / nd;
    }
    return q;
}

// coarse to fine: the coarse solution is the first guess of the free cells
inline void Nested(const PoissonProblem & p, std::vector<double> & u, double tol, int max_iter, int & iters, double & rel, const std::function<bool(int)> & tick, int depth)
{
    u = p.value;
    if(depth < 12 && p.rows > 48 && p.cols > 48)
    {
        PoissonProblem q = Coarsen(p);
        std::vector<double> uc;
        int it = 0; double rl = 0.0;
        Nested(q,uc,tol,max_iter,it,rl,nullptr,depth + 1);
        for(int r = 0; r < p.rows; r++) for(int c = 0; c < p.cols; c++)
        {
            size_t i = (size_t)(r) * p.cols + c;
            if(p.domain[i] && !p.fixed[i]) u[i] = uc[(size_t)(r / 2) * q.cols + c / 2];
        }
    }
    Solve(p,u,tol,max_iter,iters,rel,tick);
}

}

// solves the problem (tick: the iterations done, false stops)
inline PoissonResult PoissonSolve(const PoissonProblem & p, double tol = 1e-6, int max_iter = 5000, const std::function<bool(int)> & tick = nullptr)
{
    PoissonResult res;
    poisson_detail::Nested(p,res.u,tol,max_iter,res.iterations,res.residual,tick,0);
    return res;
}

#endif
