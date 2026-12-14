#ifndef TSOKADA_H
#define TSOKADA_H

/*
 * The displacement of the ground surface by slip on a rectangular fault in an elastic half-space (Okada, 1985, Bull.
 * Seism. Soc. Am. 75(4), 1135-1154: the closed form for a finite rectangular source, eqs. 25-30).
 *
 * Coordinates of Okada: x along the strike, y perpendicular to it (the fault dips towards -y), z up. The fault is the
 * rectangle 0 <= x <= L along the strike and 0 <= eta <= W up the dip from its deepest edge, which lies at depth d (> 0)
 * under the line y = 0. Slip: U1 strike-slip (left-lateral positive), U2 dip-slip (thrust positive), U3 tensile
 * (opening). The result is (ux, uy, uz) at the point (x, y, 0) of the surface, in the units of the slip.
 *
 * Checked against the values of Okada (1985, table 2, case 2): x = 2, y = 3, d = 4, dip 70 degrees, L = 3, W = 2,
 * lambda = mu (test/test_tsunami.cc).
 */

#include <cmath>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace ts
{

struct OkadaDisp { double ux = 0, uy = 0, uz = 0; };

namespace okada_detail
{
// the terms of one corner (xi, eta) of the fault (Chinnery's notation), for unit slip of each kind
struct Corner { double ss[3], ds[3], ts[3]; };

inline Corner Terms(double xi, double eta, double q, double sd, double cd, double alpha_mu)
{
    // alpha_mu = mu / (lambda + mu)
    Corner c{};
    const double R = std::sqrt(xi * xi + eta * eta + q * q);
    const double yt = eta * cd + q * sd;     // y tilde
    const double dt = eta * sd - q * cd;     // d tilde
    const double X = std::sqrt(xi * xi + q * q);
    // the singular cases of Okada: R + eta = 0 when the point is on the extension of the fault edge
    double Re = R + eta;
    double lnRe = Re > 1e-12? std::log(Re) : -std::log(std::max(1e-300,R - eta));
    double invRe = Re > 1e-12? 1.0 / Re : 0.0;
    double Rx = R + xi;
    double invRx = Rx > 1e-12? 1.0 / Rx : 0.0;
    double th = std::fabs(q) < 1e-12? 0.0 : std::atan(xi * eta / (q * R));
    double I1, I2, I3, I4, I5;
    if(std::fabs(cd) > 1e-6)
    {
        double Rd = R + dt;
        I5 = std::fabs(xi) < 1e-12? 0.0 : alpha_mu * 2.0 / cd * std::atan((eta * (X + q * cd) + X * (R + X) * sd) / (xi * (R + X) * cd));
        I4 = alpha_mu / cd * (std::log(Rd) - sd * lnRe);
        I3 = alpha_mu * (1.0 / cd * yt / Rd - lnRe) + sd / cd * I4;
        I2 = alpha_mu * (-lnRe) - I3;
        I1 = alpha_mu * (-1.0 / cd * xi / Rd) - sd / cd * I5;
    }else
    {
        double Rd = R + dt;
        I1 = -alpha_mu / 2.0 * xi * q / (Rd * Rd);
        I3 = alpha_mu / 2.0 * (eta / Rd + yt * q / (Rd * Rd) - lnRe);
        I2 = alpha_mu * (-lnRe) - I3;
        I4 = -alpha_mu * q / Rd;
        I5 = -alpha_mu * xi * sd / Rd;
    }
    const double k = 1.0 / (2.0 * M_PI);
    //strike-slip
    c.ss[0] = -k * (xi * q * invRe / R + th + I1 * sd);
    c.ss[1] = -k * (yt * q * invRe / R + q * cd * invRe + I2 * sd);
    c.ss[2] = -k * (dt * q * invRe / R + q * sd * invRe + I4 * sd);
    //dip-slip
    c.ds[0] = -k * (q / R - I3 * sd * cd);
    c.ds[1] = -k * (yt * q * invRx / R + cd * th - I1 * sd * cd);
    c.ds[2] = -k * (dt * q * invRx / R + sd * th - I5 * sd * cd);
    //tensile
    c.ts[0] = k * (q * q * invRe / R - I3 * sd * sd);
    c.ts[1] = k * (-dt * q * invRx / R - sd * (xi * q * invRe / R - th) - I1 * sd * sd);
    c.ts[2] = k * (yt * q * invRx / R + cd * (xi * q * invRe / R - th) - I5 * sd * sd);
    return c;
}
}

// the surface displacement at (x, y) of slip (U1 strike, U2 dip, U3 tensile) on the fault of length L, width W, dip
// (degrees), with its deepest edge at depth d; nu: Poisson's ratio (0.25: lambda = mu)
inline OkadaDisp Okada85(double x, double y, double d, double dip_deg, double L, double W, double U1, double U2, double U3 = 0.0, double nu = 0.25)
{
    const double dip = dip_deg * M_PI / 180.0;
    const double sd = std::sin(dip), cd = std::cos(dip);
    // lambda / mu = 2 nu / (1 - 2 nu); mu / (lambda + mu) = 1 - 2 nu
    const double alpha_mu = 1.0 - 2.0 * nu;
    const double p = y * cd + d * sd;
    const double q = y * sd - d * cd;
    OkadaDisp out;
    //f(xi, eta)|| = f(x, p) - f(x, p - W) - f(x - L, p) + f(x - L, p - W)
    const double xs[2] = {x,x - L}, es[2] = {p,p - W};
    for(int i = 0; i < 2; i++) for(int j = 0; j < 2; j++)
    {
        double sign = ((i + j) % 2 == 0)? 1.0 : -1.0;
        okada_detail::Corner c = okada_detail::Terms(xs[i],es[j],q,sd,cd,alpha_mu);
        out.ux += sign * (U1 * c.ss[0] + U2 * c.ds[0] + U3 * c.ts[0]);
        out.uy += sign * (U1 * c.ss[1] + U2 * c.ds[1] + U3 * c.ts[1]);
        out.uz += sign * (U1 * c.ss[2] + U2 * c.ds[2] + U3 * c.ts[2]);
    }
    return out;
}

}

#endif
