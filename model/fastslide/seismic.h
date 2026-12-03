#ifndef FASTSLIDE_SEISMIC_H
#define FASTSLIDE_SEISMIC_H

/*
 * The shaking of an earthquake at the surface and the slopes it moves:
 *  - SoilTransfer: the amplification of a damped soil layer on an elastic bedrock for vertically travelling shear
 *    waves (Kramer 1996, eq. 7.39), with its fundamental frequency vs / (4 H)
 *  - the Newmark sliding block of the infinite slope: the critical acceleration (FS - 1) sin(slope) (Newmark 1965), the
 *    displacement of the regression of Jibson (2007) and the probability of failure of Jibson et al. (2000)
 */

#include <cmath>
#include <complex>
#include <algorithm>

// the ratio of the motion at the surface to the motion at a rock outcrop, at frequency f (Hz), of a soil layer of depth h
// (m) with shear wave velocity vs (m/s), density rho_s (kg/m3) and damping xi (0.05: 5 %) on bedrock (vr, rho_r)
inline double SoilTransfer(double f, double h, double vs, double rho_s, double xi, double vr, double rho_r)
{
    if(h <= 0.0 || vs <= 0.0 || vr <= 0.0 || rho_r <= 0.0)
    {
        return 1.0;
    }
    const double pi = 3.14159265358979;
    std::complex<double> vsc = vs * std::complex<double>(1.0,xi);
    std::complex<double> k = 2.0 * pi * f / vsc;
    std::complex<double> a = rho_s * vsc / (rho_r * vr);
    std::complex<double> d = std::cos(k * h) + std::complex<double>(0.0,1.0) * a * std::sin(k * h);
    double m = std::abs(d);
    return m > 1e-9? 1.0 / m : 1.0 / 1e-9;
}

// the fundamental frequency (Hz) of a soil layer
inline double SoilFundamentalFrequency(double h, double vs)
{
    return h > 0.0? vs / (4.0 * h) : 0.0;
}

// the mean of the amplification over the frequencies fmin to fmax (Hz; evenly on a log scale), the amplification of the
// peak ground acceleration for an input with a flat spectrum in that band
inline double SoilBandAmplification(double h, double vs, double rho_s, double xi, double vr, double rho_r, double fmin, double fmax, int n = 48)
{
    fmin = std::max(0.01,fmin);
    fmax = std::max(fmin * 1.0001,fmax);
    double s = 0.0, l0 = std::log(fmin), l1 = std::log(fmax);
    for(int i = 0; i < n; i++)
    {
        double f = std::exp(l0 + (l1 - l0) * (i + 0.5) / n);
        s += SoilTransfer(f,h,vs,rho_s,xi,vr,rho_r);
    }
    return s / n;
}

// the critical acceleration (g) of the infinite slope with factor of safety fs and slope angle (radians): the
// acceleration at which the block starts to slide (0: it slides without shaking)
inline double NewmarkCriticalAcceleration(double fs, double slope_rad)
{
    return fs > 1.0? (fs - 1.0) * std::sin(slope_rad) : 0.0;
}

// the Newmark displacement (cm) for the critical acceleration ac and the peak ground acceleration amax (both g), the
// regression of Jibson (2007): log Dn = 0.215 + log[(1 - ac/amax)^2.341 (ac/amax)^-1.438] (standard deviation 0.51 in
// log), the ratio kept between 0.01 and 1 (fitted on 0.05 to 0.9)
inline double NewmarkDisplacement(double ac, double amax)
{
    if(amax <= 0.0)
    {
        return 0.0;
    }
    double k = std::max(0.01,ac / amax);
    if(k >= 1.0)
    {
        return 0.0;
    }
    return std::pow(10.0,0.215) * std::pow(1.0 - k,2.341) * std::pow(k,-1.438);
}

// the probability of failure for a Newmark displacement (cm), Jibson et al. (2000)
inline double NewmarkProbability(double dn_cm)
{
    return dn_cm > 0.0? 0.335 * (1.0 - std::exp(-0.048 * std::pow(dn_cm,1.565))) : 0.0;
}

#endif
