#ifndef FHASSIM_H
#define FHASSIM_H

/*
 * Data assimilation: model states and parameters corrected with observations (Eigen):
 *  - EnKF: the ensemble Kalman filter analysis (perturbed observations, Burgers et al. 1998), with the predicted
 *    observations of the members (any model), or for maps observed at points with localization (Gaspari and Cohn)
 *  - ES-MDA: parameters of a model from observations (the ensemble smoother with multiple data assimilation, Emerick
 *    and Reynolds 2013): the model is run for an ensemble of parameters a few times, each time with inflated errors
 *  - Kalman smoothing of a series (a local level model with the Rauch-Tung-Striebel smoother; gaps filled)
 *  - particle filters: weights of members from their predicted observations, and systematic resampling
 */

#include <vector>
#include <string>
#include <cmath>
#include <random>
#include <numeric>
#include <algorithm>
#include <functional>
#include <Eigen/Dense>

namespace fhassim
{

using Mat = Eigen::MatrixXd;
using Vec = Eigen::VectorXd;

// the analysis of an ensemble: X (state x members), HX (observations x members) the predicted observations of the
// members, y the observations with error standard deviations sd; rho (state x observations, optional) localizes
// the gain. Returns the updated ensemble.
inline Mat EnKF(const Mat & X, const Mat & HX, const Vec & y, const Vec & sd, std::mt19937 & rng, const Mat * rho = nullptr, double inflation = 1.0)
{
    int N = (int)(X.cols()), m = (int)(y.size());
    Vec xm = X.rowwise().mean(), hm = HX.rowwise().mean();
    Mat A = X.colwise() - xm, HA = HX.colwise() - hm;
    if(inflation != 1.0) A *= std::sqrt(inflation);
    Mat Pxy = A * HA.transpose() / (N - 1.0);
    Mat Pyy = HA * HA.transpose() / (N - 1.0);
    for(int i = 0; i < m; i++) Pyy(i,i) += sd(i) * sd(i);
    Mat K = Pxy * Pyy.ldlt().solve(Mat::Identity(m,m));
    if(rho) K = K.cwiseProduct(*rho);
    std::normal_distribution<double> nd(0.0,1.0);
    Mat Xa = (A.colwise() + xm);
    for(int j = 0; j < N; j++)
    {
        Vec yp(m);
        for(int i = 0; i < m; i++) yp(i) = y(i) + sd(i) * nd(rng);
        Xa.col(j) += K * (yp - HX.col(j));
    }
    return Xa;
}

// the Gaspari-Cohn correlation of a distance d with a half width c (0 beyond 2c)
inline double GaspariCohn(double d, double c)
{
    if(c <= 0) return 1.0;
    double r = std::fabs(d) / c;
    if(r >= 2) return 0.0;
    if(r <= 1) return (((-0.25 * r + 0.5) * r + 0.625) * r - 5.0 / 3.0) * r * r + 1;
    return ((((r / 12.0 - 0.5) * r + 0.625) * r + 5.0 / 3.0) * r - 5.0) * r + 4.0 - 2.0 / (3.0 * r);
}

// ES-MDA: parameters (prior mean and sd, normal) fitted to observations; model: parameters -> predicted observations
// (empty: the member failed, it is left out). Returns the posterior ensemble (parameters x members).
inline bool EsMda(const std::function<std::vector<double>(const std::vector<double> &)> & model, const std::vector<double> & mean, const std::vector<double> & sd,
                  const std::vector<double> & obs, const std::vector<double> & osd, int members, int iterations, unsigned seed, Mat & ens, std::string & err,
                  const std::function<bool(double)> & progress = nullptr)
{
    int np = (int)(mean.size()), m = (int)(obs.size());
    if(np == 0 || (int)(sd.size()) != np || m == 0 || (int)(osd.size()) != m) { err = "The sizes of the parameters or observations do not match"; return false; }
    members = std::max(4,members);
    iterations = std::max(1,iterations);
    std::mt19937 rng(seed);
    std::normal_distribution<double> nd(0.0,1.0);
    ens.resize(np,members);
    for(int j = 0; j < members; j++) for(int i = 0; i < np; i++) ens(i,j) = mean[(size_t)(i)] + sd[(size_t)(i)] * nd(rng);
    Vec y = Eigen::Map<const Vec>(obs.data(),m), s = Eigen::Map<const Vec>(osd.data(),m);
    for(int it = 0; it < iterations; it++)
    {
        Mat HX(m,members);
        std::vector<int> ok;
        for(int j = 0; j < members; j++)
        {
            std::vector<double> p(ens.col(j).data(),ens.col(j).data() + np);
            std::vector<double> h = model(p);
            if((int)(h.size()) != m) continue;
            bool fin = true;
            for(double v : h) fin = fin && std::isfinite(v);
            if(!fin) continue;
            HX.col((Eigen::Index)(ok.size())) = Eigen::Map<const Vec>(h.data(),m);
            ok.push_back(j);
            if(progress && !progress((it + (j + 1.0) / members) / iterations)) { err = "Cancelled"; return false; }
        }
        if(ok.size() < 4) { err = "Fewer than 4 runs of the model succeeded"; return false; }
        Mat X(np,(Eigen::Index)(ok.size()));
        for(size_t k = 0; k < ok.size(); k++) X.col((Eigen::Index)(k)) = ens.col(ok[k]);
        Mat H = HX.leftCols((Eigen::Index)(ok.size()));
        //(the errors inflated by the number of iterations: the sum of 1/alpha is 1)
        Mat Xa = EnKF(X,H,y,s * std::sqrt((double)(iterations)),rng);
        //(members that failed are drawn again around the new mean)
        Vec mu = Xa.rowwise().mean();
        Vec sdv = ((Xa.colwise() - mu).array().square().rowwise().sum() / std::max<double>(1.0,Xa.cols() - 1.0)).sqrt();
        for(int j = 0, k = 0; j < members; j++)
        {
            if(k < (int)(ok.size()) && ok[(size_t)(k)] == j) { ens.col(j) = Xa.col(k); k++; }
            else for(int i = 0; i < np; i++) ens(i,j) = mu(i) + sdv(i) * nd(rng);
        }
    }
    return true;
}

// a local level model x_t = x_t-1 + w (variance q), y_t = x_t + v (variance r), filtered and smoothed (RTS); NaN in y:
// no observation (the gap is filled by the smoother). Returns the smoothed levels and their variances.
inline void KalmanSmooth(const std::vector<double> & y, double q, double r, std::vector<double> & xs, std::vector<double> & ps)
{
    size_t n = y.size();
    std::vector<double> xf(n), pf(n), xp(n), pp(n);
    double x = 0, p = 1e12;
    for(size_t t = 0; t < n; t++) if(std::isfinite(y[t])) { x = y[t]; break; }
    for(size_t t = 0; t < n; t++)
    {
        xp[t] = x;
        pp[t] = p + q;
        if(std::isfinite(y[t]))
        {
            double k = pp[t] / (pp[t] + r);
            x = xp[t] + k * (y[t] - xp[t]);
            p = (1 - k) * pp[t];
        }else
        {
            x = xp[t];
            p = pp[t];
        }
        xf[t] = x;
        pf[t] = p;
    }
    xs = xf;
    ps = pf;
    for(size_t t = n; t-- > 1;)
    {
        double c = pf[t - 1] / pp[t];
        xs[t - 1] = xf[t - 1] + c * (xs[t] - xp[t]);
        ps[t - 1] = pf[t - 1] + c * c * (ps[t] - pp[t]);
    }
}

// the weights of particles from their predicted observations (members x observations, row by row), Gaussian errors
inline std::vector<double> ParticleWeights(const std::vector<double> & pred, int members, const std::vector<double> & obs, const std::vector<double> & sd)
{
    size_t m = obs.size();
    std::vector<double> lw((size_t)(members),0.0);
    for(int j = 0; j < members; j++)
    {
        double s = 0;
        for(size_t i = 0; i < m; i++)
        {
            double v = pred[(size_t)(j) * m + i];
            if(!std::isfinite(v)) { s = -INFINITY; break; }
            double z = (v - obs[i]) / sd[i];
            s += -0.5 * z * z;
        }
        lw[(size_t)(j)] = s;
    }
    double mx = *std::max_element(lw.begin(),lw.end());
    std::vector<double> w((size_t)(members));
    double sum = 0;
    for(int j = 0; j < members; j++) { w[(size_t)(j)] = std::isfinite(mx)? std::exp(lw[(size_t)(j)] - mx) : 1.0; sum += w[(size_t)(j)]; }
    for(double & v : w) v /= sum;
    return w;
}

// systematic resampling: the members to keep (with repeats) for weights
inline std::vector<int> Resample(const std::vector<double> & w, unsigned seed)
{
    size_t n = w.size();
    std::vector<int> idx(n);
    std::mt19937 rng(seed);
    double u = std::uniform_real_distribution<double>(0.0,1.0 / n)(rng), c = w.empty()? 0 : w[0];
    size_t i = 0;
    for(size_t j = 0; j < n; j++)
    {
        double t = u + (double)(j) / n;
        while(t > c && i + 1 < n) { i++; c += w[i]; }
        idx[j] = (int)(i);
    }
    return idx;
}

// the effective number of particles of weights
inline double EffectiveSize(const std::vector<double> & w) { double s = 0; for(double v : w) s += v * v; return s > 0? 1 / s : 0; }

} // namespace fhassim

#endif // FHASSIM_H
