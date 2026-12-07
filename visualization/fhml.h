#ifndef FHML_H
#define FHML_H

/*
 * Machine learning on maps, inside the program (no other libraries):
 *  - models: glm (linear, logistic or Poisson regression with a ridge penalty), forest (random forest, for classes or
 *    values), boost (gradient boosted trees), mlp (a neural network of dense layers)
 *  - training data: a stack of maps (the predictors) and labels from a map, or from points or polygons (an attribute,
 *    or presence points with random absences); the samples are spread over the area
 *  - validation: cross validation by spatial blocks (cells near each other are in the same fold, so the scores are
 *    not too optimistic), with RMSE and R2 (values), accuracy and AUC (yes/no), accuracy (classes); the importance of
 *    every predictor (the loss of the score when it is shuffled)
 *  - prediction: maps of probabilities, classes or values, for maps in memory or for rasters of any size (block by
 *    block, into a GeoTIFF/COG)
 *  - models are kept by name and saved to and read from JSON files
 */

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <random>
#include <cmath>
#include <thread>
#include <atomic>
#include <mutex>
#include <numeric>
#include <sstream>
#include <fstream>
#include <algorithm>
#include <functional>
#include <limits>
#include <nlohmann/json.hpp>
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/rasterize.h"

namespace fhml
{

using json = nlohmann::json;

enum class Task { Regression, Binary, Classes, Count };

inline std::string TaskName(Task t)
{
    switch(t)
    {
        case Task::Regression: return "regression";
        case Task::Binary: return "binary";
        case Task::Classes: return "classes";
        case Task::Count: return "count";
    }
    return "regression";
}
inline Task TaskFrom(const std::string & s)
{
    if(s == "binary") return Task::Binary;
    if(s == "classes") return Task::Classes;
    if(s == "count") return Task::Count;
    return Task::Regression;
}

struct Data
{
    std::vector<std::vector<float>> x;    // samples x features
    std::vector<float> y;                 // label (class index for classes)
    std::vector<int> block;               // spatial block of the sample (for cross validation)
    size_t Features() const { return x.empty()? 0 : x[0].size(); }
};

// --- the models ----------------------------------------------------------------------------------------------------

class Model
{
public:
    Task task = Task::Regression;
    int nclasses = 0;                     // classes: the number of classes
    std::vector<double> classes;          // classes: the label of every class index
    std::vector<std::string> features;
    virtual ~Model() {}
    virtual std::string Kind() const = 0;
    virtual void Fit(const Data & d, const std::map<std::string,std::string> & o) = 0;
    // binary: the probability of 1; classes: the probabilities of the classes; regression and count: the value
    virtual void Predict(const float * x, double * out) const = 0;
    virtual json ToJson() const = 0;
    virtual void FromJson(const json & j) = 0;
    int Outputs() const { return task == Task::Classes? nclasses : 1; }
};

inline double OptNum(const std::map<std::string,std::string> & o, const std::string & k, double def)
{
    auto it = o.find(k);
    if(it == o.end() || it->second.empty()) return def;
    return std::atof(it->second.c_str());
}

// standardization of the features (glm, mlp)
struct Scaler
{
    std::vector<double> mean, sd;
    void Fit(const Data & d)
    {
        size_t f = d.Features();
        mean.assign(f,0.0); sd.assign(f,0.0);
        for(const auto & r : d.x) for(size_t k = 0; k < f; k++) mean[k] += r[k];
        for(size_t k = 0; k < f; k++) mean[k] /= std::max<size_t>(1,d.x.size());
        for(const auto & r : d.x) for(size_t k = 0; k < f; k++) sd[k] += (r[k] - mean[k]) * (r[k] - mean[k]);
        for(size_t k = 0; k < f; k++) { sd[k] = std::sqrt(sd[k] / std::max<size_t>(1,d.x.size())); if(sd[k] < 1e-12) sd[k] = 1.0; }
    }
    double At(const float * x, size_t k) const { return (x[k] - mean[k]) / sd[k]; }
    json ToJson() const { return {{"mean",mean},{"sd",sd}}; }
    void FromJson(const json & j) { mean = j.at("mean").get<std::vector<double>>(); sd = j.at("sd").get<std::vector<double>>(); }
};

inline double Sigmoid(double z) { return z >= 0? 1.0 / (1.0 + std::exp(-z)) : std::exp(z) / (1.0 + std::exp(z)); }

// solves A x = b (symmetric positive definite, Cholesky); false when singular
inline bool Solve(std::vector<std::vector<double>> A, std::vector<double> b, std::vector<double> & x)
{
    size_t n = b.size();
    for(size_t i = 0; i < n; i++)
    {
        for(size_t j = 0; j <= i; j++)
        {
            double s = A[i][j];
            for(size_t k = 0; k < j; k++) s -= A[i][k] * A[j][k];
            if(i == j) { if(s <= 1e-14) return false; A[i][i] = std::sqrt(s); }
            else A[i][j] = s / A[j][j];
        }
    }
    std::vector<double> z(n);
    for(size_t i = 0; i < n; i++) { double s = b[i]; for(size_t k = 0; k < i; k++) s -= A[i][k] * z[k]; z[i] = s / A[i][i]; }
    x.assign(n,0.0);
    for(size_t i = n; i-- > 0;) { double s = z[i]; for(size_t k = i + 1; k < n; k++) s -= A[k][i] * x[k]; x[i] = s / A[i][i]; }
    return true;
}

// generalized linear model: identity (regression), logit (binary) or log (count) link, ridge penalty, IRLS
class Glm : public Model
{
public:
    Scaler sc;
    std::vector<double> w;    // intercept, then the features
    std::string Kind() const override { return "glm"; }
    void Fit(const Data & d, const std::map<std::string,std::string> & o) override
    {
        if(task == Task::Classes) throw std::runtime_error("glm is for values, yes/no and counts (use forest, boost or mlp for classes)");
        sc.Fit(d);
        size_t f = d.Features(), n = d.x.size(), p = f + 1;
        double lambda = OptNum(o,"lambda",1e-3);
        w.assign(p,0.0);
        if(task == Task::Binary)
        {
            double m = 0; for(float v : d.y) m += v; m /= n;
            m = std::clamp(m,1e-4,1 - 1e-4);
            w[0] = std::log(m / (1 - m));
        }else if(task == Task::Count)
        {
            double m = 0; for(float v : d.y) m += v; m /= n;
            w[0] = std::log(std::max(m,1e-6));
        }
        int iters = task == Task::Regression? 1 : (int)(OptNum(o,"iterations",30));
        std::vector<double> xi(p);
        for(int it = 0; it < iters; it++)
        {
            std::vector<std::vector<double>> A(p,std::vector<double>(p,0.0));
            std::vector<double> b(p,0.0);
            for(size_t i = 0; i < n; i++)
            {
                xi[0] = 1.0;
                for(size_t k = 0; k < f; k++) xi[k + 1] = sc.At(d.x[i].data(),k);
                double eta = 0; for(size_t k = 0; k < p; k++) eta += w[k] * xi[k];
                double wt = 1.0, z = d.y[i];
                if(task == Task::Binary)
                {
                    double mu = Sigmoid(eta);
                    wt = std::max(mu * (1 - mu),1e-6);
                    z = eta + (d.y[i] - mu) / wt;
                }else if(task == Task::Count)
                {
                    double mu = std::exp(std::min(eta,30.0));
                    wt = std::max(mu,1e-6);
                    z = eta + (d.y[i] - mu) / mu;
                }
                for(size_t a = 0; a < p; a++)
                {
                    b[a] += wt * xi[a] * z;
                    for(size_t c = 0; c <= a; c++) A[a][c] += wt * xi[a] * xi[c];
                }
            }
            for(size_t a = 0; a < p; a++) { for(size_t c = 0; c < a; c++) A[c][a] = A[a][c]; if(a > 0) A[a][a] += lambda * n; }
            std::vector<double> nw;
            if(!Solve(A,b,nw)) { for(size_t a = 0; a < p; a++) A[a][a] += 1e-6 * n; if(!Solve(A,b,nw)) break; }
            double change = 0; for(size_t k = 0; k < p; k++) change = std::max(change,std::fabs(nw[k] - w[k]));
            w = nw;
            if(change < 1e-8) break;
        }
    }
    void Predict(const float * x, double * out) const override
    {
        double eta = w[0];
        for(size_t k = 0; k + 1 < w.size(); k++) eta += w[k + 1] * sc.At(x,k);
        out[0] = task == Task::Binary? Sigmoid(eta) : (task == Task::Count? std::exp(std::min(eta,50.0)) : eta);
    }
    json ToJson() const override { return {{"w",w},{"scaler",sc.ToJson()}}; }
    void FromJson(const json & j) override { w = j.at("w").get<std::vector<double>>(); sc.FromJson(j.at("scaler")); }
    // the coefficients in the units of the features
    std::string Coefficients() const
    {
        std::ostringstream o;
        o << "coefficients (standardized):";
        for(size_t k = 0; k + 1 < w.size(); k++) o << " " << (k < features.size()? features[k] : "x" + std::to_string(k + 1)) << "=" << w[k + 1];
        o << " intercept=" << w[0];
        return o.str();
    }
};

// --- trees (forest and boosting): splits on histograms of the features -----------------------------------------------

struct Bins
{
    std::vector<std::vector<float>> edges;   // per feature: the upper edges of the bins
    void Fit(const Data & d, int nb)
    {
        size_t f = d.Features();
        edges.assign(f,{});
        for(size_t k = 0; k < f; k++)
        {
            std::vector<float> v;
            v.reserve(d.x.size());
            for(const auto & r : d.x) v.push_back(r[k]);
            std::sort(v.begin(),v.end());
            v.erase(std::unique(v.begin(),v.end()),v.end());
            if((int)(v.size()) <= nb)
            {
                for(size_t i = 0; i + 1 < v.size(); i++) edges[k].push_back(0.5f * (v[i] + v[i + 1]));
            }else
            {
                for(int b = 1; b < nb; b++) edges[k].push_back(v[(size_t)((double)(b) / nb * (v.size() - 1))]);
                edges[k].erase(std::unique(edges[k].begin(),edges[k].end()),edges[k].end());
            }
        }
    }
    int Bin(size_t k, float v) const { return (int)(std::upper_bound(edges[k].begin(),edges[k].end(),v) - edges[k].begin()); }
};

struct TreeNode
{
    int feature = -1;          // -1: a leaf
    float threshold = 0;       // left: x <= threshold
    int left = -1, right = -1;
    std::vector<float> value;  // a leaf: the value, or the probabilities of the classes
};

struct Tree
{
    std::vector<TreeNode> nodes;
    const std::vector<float> & Leaf(const float * x) const
    {
        int i = 0;
        while(nodes[(size_t)(i)].feature >= 0) i = x[nodes[(size_t)(i)].feature] <= nodes[(size_t)(i)].threshold? nodes[(size_t)(i)].left : nodes[(size_t)(i)].right;
        return nodes[(size_t)(i)].value;
    }
    json ToJson() const
    {
        json a = json::array();
        for(const TreeNode & n : nodes) a.push_back({n.feature,n.threshold,n.left,n.right,n.value});
        return a;
    }
    void FromJson(const json & j)
    {
        nodes.clear();
        for(const auto & e : j)
        {
            TreeNode n;
            n.feature = e[0]; n.threshold = e[1]; n.left = e[2]; n.right = e[3]; n.value = e[4].get<std::vector<float>>();
            nodes.push_back(n);
        }
    }
};

// the parameters of growing a tree
struct Grow
{
    int max_depth = 12;
    int min_leaf = 5;
    int mtry = 0;              // features tried at a split (0: all)
    double lambda = 1.0;       // boosting: the penalty of the leaf values
};

// a tree for impurity (forest): classes (Gini) or values (variance)
inline void GrowImpurity(Tree & t, const Data & d, const std::vector<std::vector<uint8_t>> & bx, const Bins & bins, std::vector<int> idx, int nclasses, const Grow & g, std::mt19937 & rng)
{
    size_t f = d.Features();
    struct Item { std::vector<int> idx; int node; int depth; };
    std::vector<Item> stack;
    t.nodes.push_back(TreeNode());
    stack.push_back({std::move(idx),0,0});
    std::vector<int> feats(f);
    std::iota(feats.begin(),feats.end(),0);
    while(!stack.empty())
    {
        Item it = std::move(stack.back());
        stack.pop_back();
        //the value of the node
        std::vector<float> val;
        if(nclasses > 0)
        {
            val.assign((size_t)(nclasses),0.0f);
            for(int i : it.idx) val[(size_t)(d.y[(size_t)(i)])] += 1.0f;
            for(float & v : val) v /= std::max<size_t>(1,it.idx.size());
        }else
        {
            double s = 0; for(int i : it.idx) s += d.y[(size_t)(i)];
            val.push_back((float)(s / std::max<size_t>(1,it.idx.size())));
        }
        t.nodes[(size_t)(it.node)].value = val;
        if(it.depth >= g.max_depth || (int)(it.idx.size()) < 2 * g.min_leaf) continue;
        //the best split over mtry features
        std::shuffle(feats.begin(),feats.end(),rng);
        int ntry = g.mtry > 0? std::min((int)(f),g.mtry) : (int)(f);
        double best_gain = 1e-12;
        int best_f = -1, best_b = -1;
        size_t n = it.idx.size();
        for(int q = 0; q < ntry; q++)
        {
            int k = feats[(size_t)(q)];
            int nb = (int)(bins.edges[(size_t)(k)].size()) + 1;
            if(nb < 2) continue;
            if(nclasses > 0)
            {
                std::vector<double> h((size_t)(nb) * (size_t)(nclasses),0.0), tot((size_t)(nclasses),0.0);
                for(int i : it.idx) { int c = (int)(d.y[(size_t)(i)]); h[(size_t)(bx[(size_t)(i)][(size_t)(k)]) * (size_t)(nclasses) + (size_t)(c)] += 1; tot[(size_t)(c)] += 1; }
                double gini_p = 1.0; for(double c : tot) gini_p -= (c / n) * (c / n);
                std::vector<double> left((size_t)(nclasses),0.0);
                double nl = 0;
                for(int b = 0; b + 1 < nb; b++)
                {
                    for(int c = 0; c < nclasses; c++) { left[(size_t)(c)] += h[(size_t)(b) * (size_t)(nclasses) + (size_t)(c)]; nl += h[(size_t)(b) * (size_t)(nclasses) + (size_t)(c)]; }
                    double nr = n - nl;
                    if(nl < g.min_leaf || nr < g.min_leaf) continue;
                    double gl = 1.0, gr = 1.0;
                    for(int c = 0; c < nclasses; c++) { double a = left[(size_t)(c)] / nl, r = (tot[(size_t)(c)] - left[(size_t)(c)]) / nr; gl -= a * a; gr -= r * r; }
                    double gain = gini_p - (nl / n) * gl - (nr / n) * gr;
                    if(gain > best_gain) { best_gain = gain; best_f = k; best_b = b; }
                }
            }else
            {
                std::vector<double> hs((size_t)(nb),0.0), hn((size_t)(nb),0.0);
                double ts = 0, tss = 0;
                for(int i : it.idx) { double y = d.y[(size_t)(i)]; hs[bx[(size_t)(i)][(size_t)(k)]] += y; hn[bx[(size_t)(i)][(size_t)(k)]] += 1; ts += y; tss += y * y; }
                double base = tss - ts * ts / n;
                double ls = 0, ln = 0;
                for(int b = 0; b + 1 < nb; b++)
                {
                    ls += hs[(size_t)(b)]; ln += hn[(size_t)(b)];
                    double rn = n - ln;
                    if(ln < g.min_leaf || rn < g.min_leaf) continue;
                    double rs = ts - ls;
                    double gain = (base - (tss - ls * ls / ln - rs * rs / rn)) / n;
                    //(the sum of squares left and right: tss - ls^2/ln - rs^2/rn)
                    if(gain > best_gain) { best_gain = gain; best_f = k; best_b = b; }
                }
            }
        }
        if(best_f < 0) continue;
        std::vector<int> l, r;
        for(int i : it.idx) (bx[(size_t)(i)][(size_t)(best_f)] <= best_b? l : r).push_back(i);
        TreeNode & nd = t.nodes[(size_t)(it.node)];
        nd.feature = best_f;
        nd.threshold = bins.edges[(size_t)(best_f)][(size_t)(best_b)];
        int li = (int)(t.nodes.size());
        t.nodes.push_back(TreeNode());
        int ri = (int)(t.nodes.size());
        t.nodes.push_back(TreeNode());
        t.nodes[(size_t)(it.node)].left = li;
        t.nodes[(size_t)(it.node)].right = ri;
        stack.push_back({std::move(l),li,it.depth + 1});
        stack.push_back({std::move(r),ri,it.depth + 1});
    }
}

// a tree on gradients and hessians (boosting): leaf value -G / (H + lambda)
inline void GrowGradient(Tree & t, const std::vector<std::vector<uint8_t>> & bx, const Bins & bins, const std::vector<int> & idx0, const std::vector<double> & gr, const std::vector<double> & he, const Grow & g, std::mt19937 & rng)
{
    size_t f = bins.edges.size();
    struct Item { std::vector<int> idx; int node; int depth; };
    std::vector<Item> stack;
    t.nodes.push_back(TreeNode());
    stack.push_back({idx0,0,0});
    std::vector<int> feats(f);
    std::iota(feats.begin(),feats.end(),0);
    while(!stack.empty())
    {
        Item it = std::move(stack.back());
        stack.pop_back();
        double G = 0, H = 0;
        for(int i : it.idx) { G += gr[(size_t)(i)]; H += he[(size_t)(i)]; }
        t.nodes[(size_t)(it.node)].value = {(float)(-G / (H + g.lambda))};
        if(it.depth >= g.max_depth || (int)(it.idx.size()) < 2 * g.min_leaf) continue;
        std::shuffle(feats.begin(),feats.end(),rng);
        int ntry = g.mtry > 0? std::min((int)(f),g.mtry) : (int)(f);
        double parent = G * G / (H + g.lambda);
        double best_gain = 1e-9;
        int best_f = -1, best_b = -1;
        for(int q = 0; q < ntry; q++)
        {
            int k = feats[(size_t)(q)];
            int nb = (int)(bins.edges[(size_t)(k)].size()) + 1;
            if(nb < 2) continue;
            std::vector<double> hg((size_t)(nb),0.0), hh((size_t)(nb),0.0), hn((size_t)(nb),0.0);
            for(int i : it.idx) { int b = bx[(size_t)(i)][(size_t)(k)]; hg[(size_t)(b)] += gr[(size_t)(i)]; hh[(size_t)(b)] += he[(size_t)(i)]; hn[(size_t)(b)] += 1; }
            double gl = 0, hl = 0, nl = 0;
            for(int b = 0; b + 1 < nb; b++)
            {
                gl += hg[(size_t)(b)]; hl += hh[(size_t)(b)]; nl += hn[(size_t)(b)];
                double nr = it.idx.size() - nl;
                if(nl < g.min_leaf || nr < g.min_leaf) continue;
                double gain = gl * gl / (hl + g.lambda) + (G - gl) * (G - gl) / (H - hl + g.lambda) - parent;
                if(gain > best_gain) { best_gain = gain; best_f = k; best_b = b; }
            }
        }
        if(best_f < 0) continue;
        std::vector<int> l, r;
        for(int i : it.idx) (bx[(size_t)(i)][(size_t)(best_f)] <= best_b? l : r).push_back(i);
        t.nodes[(size_t)(it.node)].feature = best_f;
        t.nodes[(size_t)(it.node)].threshold = bins.edges[(size_t)(best_f)][(size_t)(best_b)];
        int li = (int)(t.nodes.size());
        t.nodes.push_back(TreeNode());
        int ri = (int)(t.nodes.size());
        t.nodes.push_back(TreeNode());
        t.nodes[(size_t)(it.node)].left = li;
        t.nodes[(size_t)(it.node)].right = ri;
        stack.push_back({std::move(l),li,it.depth + 1});
        stack.push_back({std::move(r),ri,it.depth + 1});
    }
}

inline std::vector<std::vector<uint8_t>> Binned(const Data & d, const Bins & b)
{
    std::vector<std::vector<uint8_t>> bx(d.x.size(),std::vector<uint8_t>(d.Features()));
    for(size_t i = 0; i < d.x.size(); i++) for(size_t k = 0; k < d.Features(); k++) bx[i][k] = (uint8_t)(b.Bin(k,d.x[i][k]));
    return bx;
}

class Forest : public Model
{
public:
    std::vector<Tree> trees;
    std::string Kind() const override { return "forest"; }
    void Fit(const Data & d, const std::map<std::string,std::string> & o) override
    {
        int ntrees = (int)(OptNum(o,"trees",200));
        Grow g;
        g.max_depth = (int)(OptNum(o,"depth",20));
        g.min_leaf = (int)(OptNum(o,"min_leaf",task == Task::Regression? 5 : 1));
        size_t f = d.Features();
        g.mtry = (int)(OptNum(o,"mtry",task == Task::Regression? std::max(1.0,f / 3.0) : std::max(1.0,std::sqrt((double)(f)))));
        Bins bins;
        bins.Fit(d,255);
        auto bx = Binned(d,bins);
        int nc = task == Task::Regression || task == Task::Count? 0 : (task == Task::Binary? 2 : nclasses);
        trees.assign((size_t)(ntrees),Tree());
        std::atomic<int> next{0};
        unsigned seed = (unsigned)(OptNum(o,"seed",1));
        auto work = [&]()
        {
            while(true)
            {
                int t = next.fetch_add(1);
                if(t >= ntrees) break;
                std::mt19937 rng(seed * 7919u + (unsigned)(t));
                std::uniform_int_distribution<int> U(0,(int)(d.x.size()) - 1);
                std::vector<int> idx(d.x.size());
                for(int & i : idx) i = U(rng);
                GrowImpurity(trees[(size_t)(t)],d,bx,bins,idx,nc,g,rng);
            }
        };
        std::vector<std::thread> th;
        for(unsigned k = 0; k < std::max(1u,std::thread::hardware_concurrency()); k++) th.emplace_back(work);
        for(auto & x : th) x.join();
    }
    void Predict(const float * x, double * out) const override
    {
        int no = task == Task::Classes? nclasses : (task == Task::Binary? 2 : 1);
        std::vector<double> s((size_t)(no),0.0);
        for(const Tree & t : trees) { const auto & v = t.Leaf(x); for(int k = 0; k < no && k < (int)(v.size()); k++) s[(size_t)(k)] += v[(size_t)(k)]; }
        for(double & v : s) v /= std::max<size_t>(1,trees.size());
        if(task == Task::Binary) out[0] = s[1];
        else for(int k = 0; k < (task == Task::Classes? nclasses : 1); k++) out[k] = s[(size_t)(k)];
    }
    json ToJson() const override { json a = json::array(); for(const Tree & t : trees) a.push_back(t.ToJson()); return {{"trees",a}}; }
    void FromJson(const json & j) override { trees.clear(); for(const auto & t : j.at("trees")) { Tree x; x.FromJson(t); trees.push_back(x); } }
};

class Boost : public Model
{
public:
    std::vector<std::vector<Tree>> trees;   // per round: a tree per output
    std::vector<double> base;
    double rate = 0.1;
    std::string Kind() const override { return "boost"; }
    void Fit(const Data & d, const std::map<std::string,std::string> & o) override
    {
        int rounds = (int)(OptNum(o,"trees",300));
        rate = OptNum(o,"rate",0.1);
        Grow g;
        g.max_depth = (int)(OptNum(o,"depth",4));
        g.min_leaf = (int)(OptNum(o,"min_leaf",10));
        g.lambda = OptNum(o,"lambda",1.0);
        double sub = OptNum(o,"subsample",0.8);
        Bins bins;
        bins.Fit(d,255);
        auto bx = Binned(d,bins);
        size_t n = d.x.size();
        int K = task == Task::Classes? nclasses : 1;
        base.assign((size_t)(K),0.0);
        double m = 0; for(float v : d.y) m += v; m /= n;
        if(task == Task::Binary) base[0] = std::log(std::clamp(m,1e-4,1 - 1e-4) / (1 - std::clamp(m,1e-4,1 - 1e-4)));
        else if(task == Task::Count) base[0] = std::log(std::max(m,1e-6));
        else if(task == Task::Regression) base[0] = m;
        std::vector<std::vector<double>> F(n,base);
        std::mt19937 rng((unsigned)(OptNum(o,"seed",1)));
        std::vector<double> gr(n), he(n);
        for(int r = 0; r < rounds; r++)
        {
            std::vector<int> idx;
            std::uniform_real_distribution<double> U(0,1);
            for(size_t i = 0; i < n; i++) if(U(rng) < sub) idx.push_back((int)(i));
            std::vector<Tree> round((size_t)(K));
            std::vector<std::vector<double>> P;
            if(task == Task::Classes)
            {
                P.assign(n,std::vector<double>((size_t)(K)));
                for(size_t i = 0; i < n; i++)
                {
                    double mx = *std::max_element(F[i].begin(),F[i].end()), s = 0;
                    for(int k = 0; k < K; k++) { P[i][(size_t)(k)] = std::exp(F[i][(size_t)(k)] - mx); s += P[i][(size_t)(k)]; }
                    for(double & p : P[i]) p /= s;
                }
            }
            for(int k = 0; k < K; k++)
            {
                for(size_t i = 0; i < n; i++)
                {
                    double f = F[i][(size_t)(k)], y = d.y[i];
                    if(task == Task::Binary) { double p = Sigmoid(f); gr[i] = p - y; he[i] = std::max(p * (1 - p),1e-6); }
                    else if(task == Task::Count) { double mu = std::exp(std::min(f,30.0)); gr[i] = mu - y; he[i] = std::max(mu,1e-6); }
                    else if(task == Task::Classes) { double p = P[i][(size_t)(k)]; gr[i] = p - ((int)(y) == k? 1.0 : 0.0); he[i] = std::max(p * (1 - p),1e-6); }
                    else { gr[i] = f - y; he[i] = 1.0; }
                }
                GrowGradient(round[(size_t)(k)],bx,bins,idx,gr,he,g,rng);
                for(size_t i = 0; i < n; i++) F[i][(size_t)(k)] += rate * round[(size_t)(k)].Leaf(d.x[i].data())[0];
            }
            trees.push_back(round);
        }
    }
    void Predict(const float * x, double * out) const override
    {
        int K = task == Task::Classes? nclasses : 1;
        std::vector<double> f = base;
        for(const auto & round : trees) for(int k = 0; k < K; k++) f[(size_t)(k)] += rate * round[(size_t)(k)].Leaf(x)[0];
        if(task == Task::Binary) out[0] = Sigmoid(f[0]);
        else if(task == Task::Count) out[0] = std::exp(std::min(f[0],50.0));
        else if(task == Task::Classes)
        {
            double mx = *std::max_element(f.begin(),f.end()), s = 0;
            for(int k = 0; k < K; k++) { out[k] = std::exp(f[(size_t)(k)] - mx); s += out[k]; }
            for(int k = 0; k < K; k++) out[k] /= s;
        }else out[0] = f[0];
    }
    json ToJson() const override
    {
        json a = json::array();
        for(const auto & round : trees) { json r = json::array(); for(const Tree & t : round) r.push_back(t.ToJson()); a.push_back(r); }
        return {{"rounds",a},{"base",base},{"rate",rate}};
    }
    void FromJson(const json & j) override
    {
        trees.clear();
        for(const auto & r : j.at("rounds")) { std::vector<Tree> round; for(const auto & t : r) { Tree x; x.FromJson(t); round.push_back(x); } trees.push_back(round); }
        base = j.at("base").get<std::vector<double>>();
        rate = j.at("rate");
    }
};

// a neural network of dense layers (ReLU), trained with Adam on mini batches
class Mlp : public Model
{
public:
    Scaler sc;
    std::vector<int> sizes;                               // inputs, hidden..., outputs
    std::vector<std::vector<double>> W, B;                // per layer: weights (out x in), biases
    double ymean = 0.0, ysd = 1.0;                        // regression: the scaling of the label
    std::string Kind() const override { return "mlp"; }
    void Forward(const std::vector<double> & in, std::vector<std::vector<double>> & act) const
    {
        act.assign(sizes.size(),{});
        act[0] = in;
        for(size_t l = 0; l + 1 < sizes.size(); l++)
        {
            int no = sizes[l + 1], ni = sizes[l];
            act[l + 1].assign((size_t)(no),0.0);
            for(int o = 0; o < no; o++)
            {
                double s = B[l][(size_t)(o)];
                for(int i = 0; i < ni; i++) s += W[l][(size_t)(o) * (size_t)(ni) + (size_t)(i)] * act[l][(size_t)(i)];
                act[l + 1][(size_t)(o)] = l + 2 < sizes.size()? std::max(0.0,s) : s;
            }
        }
    }
    void Fit(const Data & d, const std::map<std::string,std::string> & o) override
    {
        sc.Fit(d);
        size_t n = d.x.size(), f = d.Features();
        int K = task == Task::Classes? nclasses : 1;
        sizes = {(int)(f)};
        std::string hidden = o.count("hidden")? o.at("hidden") : "32,16";
        std::stringstream hs(hidden);
        std::string tok;
        while(std::getline(hs,tok,',')) if(std::atoi(tok.c_str()) > 0) sizes.push_back(std::atoi(tok.c_str()));
        sizes.push_back(K);
        if(task == Task::Regression || task == Task::Count)
        {
            ymean = 0; for(float v : d.y) ymean += v; ymean /= n;
            ysd = 0; for(float v : d.y) ysd += (v - ymean) * (v - ymean); ysd = std::sqrt(ysd / n); if(ysd < 1e-12) ysd = 1;
        }
        std::mt19937 rng((unsigned)(OptNum(o,"seed",1)));
        W.clear(); B.clear();
        for(size_t l = 0; l + 1 < sizes.size(); l++)
        {
            std::normal_distribution<double> N(0.0,std::sqrt(2.0 / sizes[l]));
            std::vector<double> w((size_t)(sizes[l]) * (size_t)(sizes[l + 1]));
            for(double & v : w) v = N(rng);
            W.push_back(w);
            B.push_back(std::vector<double>((size_t)(sizes[l + 1]),0.0));
        }
        int epochs = (int)(OptNum(o,"epochs",100));
        int batch = (int)(OptNum(o,"batch",64));
        double lr = OptNum(o,"rate",0.003), l2 = OptNum(o,"lambda",1e-4);
        std::vector<std::vector<double>> mW, vW, mB, vB;
        for(size_t l = 0; l < W.size(); l++) { mW.push_back(std::vector<double>(W[l].size(),0)); vW.push_back(mW.back()); mB.push_back(std::vector<double>(B[l].size(),0)); vB.push_back(mB.back()); }
        std::vector<int> order(n);
        std::iota(order.begin(),order.end(),0);
        long step = 0;
        std::vector<double> in(f);
        std::vector<std::vector<double>> act;
        for(int e = 0; e < epochs; e++)
        {
            std::shuffle(order.begin(),order.end(),rng);
            for(size_t b0 = 0; b0 < n; b0 += (size_t)(batch))
            {
                std::vector<std::vector<double>> gW, gB;
                for(size_t l = 0; l < W.size(); l++) { gW.push_back(std::vector<double>(W[l].size(),0)); gB.push_back(std::vector<double>(B[l].size(),0)); }
                size_t b1 = std::min(n,b0 + (size_t)(batch));
                for(size_t q = b0; q < b1; q++)
                {
                    size_t i = (size_t)(order[q]);
                    for(size_t k = 0; k < f; k++) in[k] = sc.At(d.x[i].data(),k);
                    Forward(in,act);
                    //the error at the outputs
                    std::vector<double> delta((size_t)(K));
                    const std::vector<double> & z = act.back();
                    if(task == Task::Binary) delta[0] = Sigmoid(z[0]) - d.y[i];
                    else if(task == Task::Classes)
                    {
                        double mx = *std::max_element(z.begin(),z.end()), s = 0;
                        for(int k = 0; k < K; k++) { delta[(size_t)(k)] = std::exp(z[(size_t)(k)] - mx); s += delta[(size_t)(k)]; }
                        for(int k = 0; k < K; k++) delta[(size_t)(k)] = delta[(size_t)(k)] / s - ((int)(d.y[i]) == k? 1.0 : 0.0);
                    }else delta[0] = z[0] - (d.y[i] - ymean) / ysd;
                    for(size_t l = W.size(); l-- > 0;)
                    {
                        int ni = sizes[l], no = sizes[l + 1];
                        std::vector<double> prev((size_t)(ni),0.0);
                        for(int o2 = 0; o2 < no; o2++)
                        {
                            gB[l][(size_t)(o2)] += delta[(size_t)(o2)];
                            for(int i2 = 0; i2 < ni; i2++)
                            {
                                gW[l][(size_t)(o2) * (size_t)(ni) + (size_t)(i2)] += delta[(size_t)(o2)] * act[l][(size_t)(i2)];
                                prev[(size_t)(i2)] += delta[(size_t)(o2)] * W[l][(size_t)(o2) * (size_t)(ni) + (size_t)(i2)];
                            }
                        }
                        if(l > 0) for(int i2 = 0; i2 < ni; i2++) if(act[l][(size_t)(i2)] <= 0) prev[(size_t)(i2)] = 0;
                        delta = prev;
                    }
                }
                step++;
                double bsz = (double)(b1 - b0);
                double c1 = 1 - std::pow(0.9,step), c2 = 1 - std::pow(0.999,step);
                for(size_t l = 0; l < W.size(); l++)
                {
                    for(size_t k = 0; k < W[l].size(); k++)
                    {
                        double gg = gW[l][k] / bsz + l2 * W[l][k];
                        mW[l][k] = 0.9 * mW[l][k] + 0.1 * gg; vW[l][k] = 0.999 * vW[l][k] + 0.001 * gg * gg;
                        W[l][k] -= lr * (mW[l][k] / c1) / (std::sqrt(vW[l][k] / c2) + 1e-8);
                    }
                    for(size_t k = 0; k < B[l].size(); k++)
                    {
                        double gg = gB[l][k] / bsz;
                        mB[l][k] = 0.9 * mB[l][k] + 0.1 * gg; vB[l][k] = 0.999 * vB[l][k] + 0.001 * gg * gg;
                        B[l][k] -= lr * (mB[l][k] / c1) / (std::sqrt(vB[l][k] / c2) + 1e-8);
                    }
                }
            }
        }
    }
    void Predict(const float * x, double * out) const override
    {
        std::vector<double> in(sc.mean.size());
        for(size_t k = 0; k < in.size(); k++) in[k] = sc.At(x,k);
        std::vector<std::vector<double>> act;
        Forward(in,act);
        const std::vector<double> & z = act.back();
        int K = task == Task::Classes? nclasses : 1;
        if(task == Task::Binary) out[0] = Sigmoid(z[0]);
        else if(task == Task::Classes)
        {
            double mx = *std::max_element(z.begin(),z.end()), s = 0;
            for(int k = 0; k < K; k++) { out[k] = std::exp(z[(size_t)(k)] - mx); s += out[k]; }
            for(int k = 0; k < K; k++) out[k] /= s;
        }else out[0] = std::max(task == Task::Count? 0.0 : -1e300,z[0] * ysd + ymean);
    }
    json ToJson() const override { return {{"sizes",sizes},{"W",W},{"B",B},{"scaler",sc.ToJson()},{"ymean",ymean},{"ysd",ysd}}; }
    void FromJson(const json & j) override
    {
        sizes = j.at("sizes").get<std::vector<int>>();
        W = j.at("W").get<std::vector<std::vector<double>>>();
        B = j.at("B").get<std::vector<std::vector<double>>>();
        sc.FromJson(j.at("scaler"));
        ymean = j.at("ymean"); ysd = j.at("ysd");
    }
};

inline std::unique_ptr<Model> Make(const std::string & kind)
{
    if(kind == "glm" || kind == "linear" || kind == "logistic") return std::make_unique<Glm>();
    if(kind == "forest" || kind == "rf" || kind == "randomforest") return std::make_unique<Forest>();
    if(kind == "boost" || kind == "gbt" || kind == "xgboost") return std::make_unique<Boost>();
    if(kind == "mlp" || kind == "nn" || kind == "neural") return std::make_unique<Mlp>();
    return nullptr;
}

// --- scores ------------------------------------------------------------------------------------------------------------

inline double Auc(const std::vector<double> & p, const std::vector<float> & y)
{
    std::vector<size_t> o(p.size());
    std::iota(o.begin(),o.end(),0);
    std::sort(o.begin(),o.end(),[&p](size_t a, size_t b){ return p[a] < p[b]; });
    double rank = 0, npos = 0, nneg = 0;
    size_t i = 0;
    while(i < o.size())
    {
        size_t j = i;
        while(j + 1 < o.size() && p[o[j + 1]] == p[o[i]]) j++;
        double r = 0.5 * (i + j) + 1;
        for(size_t k = i; k <= j; k++) if(y[o[k]] > 0.5) rank += r;
        i = j + 1;
    }
    for(float v : y) (v > 0.5? npos : nneg) += 1;
    if(npos == 0 || nneg == 0) return std::numeric_limits<double>::quiet_NaN();
    return (rank - npos * (npos + 1) / 2) / (npos * nneg);
}

// the score of predictions: higher is better (R2, AUC, accuracy)
struct Score
{
    double main = 0;       // R2 (values), AUC (yes/no), accuracy (classes)
    double rmse = 0, acc = 0;
    std::string Text(Task t) const
    {
        char b[160];
        if(t == Task::Regression || t == Task::Count) std::snprintf(b,sizeof(b),"R2 %.3f, RMSE %.4g",main,rmse);
        else if(t == Task::Binary) std::snprintf(b,sizeof(b),"AUC %.3f, accuracy %.3f",main,acc);
        else std::snprintf(b,sizeof(b),"accuracy %.3f",main);
        return b;
    }
};

inline Score ScoreOf(const Model & m, const Data & d, const std::vector<int> & idx, int shuffled = -1, unsigned seed = 1)
{
    Score s;
    int K = m.Outputs();
    std::vector<double> out((size_t)(K));
    std::vector<double> p;
    std::vector<float> y;
    std::vector<float> col;
    if(shuffled >= 0)
    {
        for(int i : idx) col.push_back(d.x[(size_t)(i)][(size_t)(shuffled)]);
        std::mt19937 rng(seed);
        std::shuffle(col.begin(),col.end(),rng);
    }
    double se = 0, sy = 0, syy = 0, correct = 0;
    for(size_t q = 0; q < idx.size(); q++)
    {
        std::vector<float> x = d.x[(size_t)(idx[q])];
        if(shuffled >= 0) x[(size_t)(shuffled)] = col[q];
        m.Predict(x.data(),out.data());
        float yt = d.y[(size_t)(idx[q])];
        y.push_back(yt);
        if(m.task == Task::Classes)
        {
            int c = (int)(std::max_element(out.begin(),out.end()) - out.begin());
            correct += c == (int)(yt)? 1 : 0;
        }else
        {
            p.push_back(out[0]);
            se += (out[0] - yt) * (out[0] - yt);
            sy += yt; syy += yt * yt;
            if(m.task == Task::Binary) correct += (out[0] > 0.5) == (yt > 0.5)? 1 : 0;
        }
    }
    double n = std::max<size_t>(1,idx.size());
    s.acc = correct / n;
    s.rmse = std::sqrt(se / n);
    if(m.task == Task::Classes) s.main = s.acc;
    else if(m.task == Task::Binary) s.main = Auc(p,y);
    else { double var = syy / n - (sy / n) * (sy / n); s.main = var > 0? 1.0 - (se / n) / var : 0.0; }
    return s;
}

// --- the models of the session, by name ------------------------------------------------------------------------------

struct Entry
{
    std::shared_ptr<Model> model;
    std::string report;
    std::vector<std::pair<std::string,double>> importance;
};

inline std::map<std::string,Entry> & Models()
{
    static std::map<std::string,Entry> m;
    return m;
}
inline std::mutex & ModelsMutex()
{
    static std::mutex m;
    return m;
}

inline json Save(const Entry & e)
{
    json j = e.model->ToJson();
    return {{"format","fasthazard-ml-1"},{"kind",e.model->Kind()},{"task",TaskName(e.model->task)},{"nclasses",e.model->nclasses},
            {"classes",e.model->classes},{"features",e.model->features},{"report",e.report},{"model",j}};
}
inline bool Load(const json & j, Entry & e, std::string & err)
{
    try
    {
        e.model = std::shared_ptr<Model>(Make(j.at("kind").get<std::string>()).release());
        if(!e.model) { err = "Unknown model kind"; return false; }
        e.model->task = TaskFrom(j.at("task"));
        e.model->nclasses = j.at("nclasses");
        e.model->classes = j.at("classes").get<std::vector<double>>();
        e.model->features = j.at("features").get<std::vector<std::string>>();
        e.report = j.value("report","");
        e.model->FromJson(j.at("model"));
        return true;
    }catch(const std::exception & ex)
    {
        err = std::string("Not a model file: ") + ex.what();
        return false;
    }
}

// --- training -----------------------------------------------------------------------------------------------------------

struct TrainResult
{
    std::string report;
    std::vector<std::pair<std::string,double>> importance;
};

// trains a model with spatial block cross validation and a final fit on all samples
inline bool Train(const std::string & name, const std::string & kind, Data d, Task task, const std::vector<std::string> & features,
                  const std::map<std::string,std::string> & o, TrainResult & tr, std::string & err, const std::function<void(double,const std::string &)> & progress)
{
    tr = TrainResult();
    if(d.x.size() < 10) { err = "Too few samples (" + std::to_string(d.x.size()) + ")"; return false; }
    std::vector<double> classes;
    int nclasses = 0;
    if(task == Task::Classes || task == Task::Binary)
    {
        std::vector<double> u(d.y.begin(),d.y.end());
        std::sort(u.begin(),u.end());
        u.erase(std::unique(u.begin(),u.end()),u.end());
        if(task == Task::Binary && (u.size() > 2 || (u.size() == 2 && (u[0] != 0 || u[1] != 1)))) { err = "Yes/no labels must be 0 and 1"; return false; }
        if(task == Task::Classes)
        {
            classes = u;
            nclasses = (int)(u.size());
            for(float & v : d.y) v = (float)(std::lower_bound(u.begin(),u.end(),(double)(v)) - u.begin());
        }
    }
    auto fresh = [&]()
    {
        std::unique_ptr<Model> m = Make(kind);
        if(!m) return m;
        m->task = task;
        m->nclasses = nclasses;
        m->classes = classes;
        m->features = features;
        return m;
    };
    if(!fresh()) { err = "Unknown model " + kind + " (glm, forest, boost, mlp)"; return false; }
    int folds = (int)(OptNum(o,"folds",5));
    std::ostringstream rep;
    rep << kind << " (" << TaskName(task) << "), " << d.x.size() << " samples, " << features.size() << " predictors\n";
    std::vector<double> imp(features.size(),0.0);
    //cross validation by spatial blocks
    if(folds >= 2)
    {
        std::map<int,int> fold_of;
        std::mt19937 rng((unsigned)(OptNum(o,"seed",1)));
        std::vector<int> blocks;
        for(int b : d.block) if(!fold_of.count(b)) { fold_of[b] = 0; blocks.push_back(b); }
        std::shuffle(blocks.begin(),blocks.end(),rng);
        for(size_t i = 0; i < blocks.size(); i++) fold_of[blocks[i]] = (int)(i % (size_t)(folds));
        double sum = 0;
        int counted = 0;
        for(int f = 0; f < folds; f++)
        {
            Data tr_d, te_d;
            std::vector<int> te_idx;
            for(size_t i = 0; i < d.x.size(); i++)
            {
                if(fold_of[d.block[i]] == f) te_idx.push_back((int)(i));
                else { tr_d.x.push_back(d.x[i]); tr_d.y.push_back(d.y[i]); tr_d.block.push_back(d.block[i]); }
            }
            if(te_idx.empty() || tr_d.x.size() < 10) continue;
            std::unique_ptr<Model> m = fresh();
            try { m->Fit(tr_d,o); } catch(const std::exception & e) { err = e.what(); return false; }
            Score s = ScoreOf(*m,d,te_idx);
            rep << "  fold " << f + 1 << ": " << s.Text(task) << "\n";
            if(std::isfinite(s.main)) { sum += s.main; counted++; }
            //(the importance: the loss of the score with a predictor shuffled)
            for(size_t k = 0; k < features.size(); k++)
            {
                Score sk = ScoreOf(*m,d,te_idx,(int)(k),(unsigned)(f * 31 + (int)(k)));
                if(std::isfinite(sk.main) && std::isfinite(s.main)) imp[k] += (s.main - sk.main) / folds;
            }
            if(progress) progress(0.1 + 0.7 * (f + 1) / folds,"Cross validation " + std::to_string(f + 1) + " of " + std::to_string(folds));
        }
        if(counted > 0) rep << "cross validated (spatial blocks): " << (task == Task::Regression || task == Task::Count? "R2 " : (task == Task::Binary? "AUC " : "accuracy ")) << sum / counted << "\n";
    }
    if(progress) progress(0.85,"Training on all samples");
    std::shared_ptr<Model> m(fresh().release());
    try { m->Fit(d,o); } catch(const std::exception & e) { err = e.what(); return false; }
    std::vector<int> all(d.x.size());
    std::iota(all.begin(),all.end(),0);
    rep << "on the training samples: " << ScoreOf(*m,d,all).Text(task) << "\n";
    if(Glm * g = dynamic_cast<Glm *>(m.get())) rep << g->Coefficients() << "\n";
    if(folds >= 2)
    {
        std::vector<size_t> ord(features.size());
        std::iota(ord.begin(),ord.end(),0);
        std::sort(ord.begin(),ord.end(),[&imp](size_t a, size_t b){ return imp[a] > imp[b]; });
        rep << "importance (loss of the score when shuffled):";
        for(size_t k : ord) { rep << " " << features[k] << " " << std::round(imp[k] * 1000) / 1000; tr.importance.push_back({features[k],imp[k]}); }
        rep << "\n";
    }
    tr.report = rep.str();
    Entry e;
    e.model = m;
    e.report = tr.report;
    e.importance = tr.importance;
    std::lock_guard<std::mutex> lock(ModelsMutex());
    Models()[name] = e;
    return true;
}

// samples from maps: labels from a map (missing: not a sample); at most max samples, spread at random
inline Data SampleMaps(const std::vector<const GeoMapf *> & pred, const GeoMapf * labels, size_t max, int block_cells, unsigned seed)
{
    Data d;
    std::vector<std::pair<int,int>> cells;
    for(int r = 0; r < labels->nrRows(); r++) for(int c = 0; c < labels->nrCols(); c++)
    {
        if(pcr::isMV(labels->data[r][c])) continue;
        bool ok = true;
        for(const GeoMapf * p : pred) if(pcr::isMV(p->data[r][c])) { ok = false; break; }
        if(ok) cells.push_back({r,c});
    }
    std::mt19937 rng(seed);
    std::shuffle(cells.begin(),cells.end(),rng);
    if(cells.size() > max) cells.resize(max);
    int bpr = (labels->nrCols() + block_cells - 1) / block_cells;
    for(auto & rc : cells)
    {
        std::vector<float> x;
        for(const GeoMapf * p : pred) x.push_back(p->data[rc.first][rc.second]);
        d.x.push_back(x);
        d.y.push_back(labels->data[rc.first][rc.second]);
        d.block.push_back((rc.first / block_cells) * bpr + rc.second / block_cells);
    }
    return d;
}

// the task that fits labels: 0/1 yes/no, few whole numbers classes, else values
inline Task GuessTask(const std::vector<float> & y)
{
    std::vector<float> u(y.begin(),y.end());
    std::sort(u.begin(),u.end());
    u.erase(std::unique(u.begin(),u.end()),u.end());
    bool whole = std::all_of(u.begin(),u.end(),[](float v){ return std::floor(v) == v; });
    if(u.size() <= 2 && whole && u.front() >= 0 && u.back() <= 1) return Task::Binary;
    if(whole && u.size() <= 30) return Task::Classes;
    return Task::Regression;
}

// predictions for maps: probability (binary), the class or the probability of one class (classes), the value
inline GeoMapf * PredictMaps(const Model & m, const std::vector<const GeoMapf *> & pred, const std::string & output, int cls)
{
    GeoMapf * out = pred[0]->GetCopy();
    int K = m.Outputs();
    std::atomic<int> next{0};
    auto work = [&]()
    {
        std::vector<float> x(pred.size());
        std::vector<double> o((size_t)(K));
        while(true)
        {
            int r = next.fetch_add(1);
            if(r >= out->nrRows()) break;
            for(int c = 0; c < out->nrCols(); c++)
            {
                bool ok = true;
                for(size_t k = 0; k < pred.size(); k++) { float v = pred[k]->data[r][c]; if(pcr::isMV(v)) { ok = false; break; } x[k] = v; }
                if(!ok) { pcr::setMV(out->data[r][c]); continue; }
                m.Predict(x.data(),o.data());
                double v = o[0];
                if(m.task == Task::Classes)
                {
                    if(output == "probability") v = o[(size_t)(std::clamp(cls,0,K - 1))];
                    else v = m.classes[(size_t)(std::max_element(o.begin(),o.end()) - o.begin())];
                }else if(m.task == Task::Binary && output == "class") v = v > 0.5? 1.0 : 0.0;
                out->data[r][c] = (float)(v);
            }
        }
    };
    std::vector<std::thread> th;
    for(unsigned k = 0; k < std::max(1u,std::thread::hardware_concurrency()); k++) th.emplace_back(work);
    for(auto & t : th) t.join();
    return out;
}

} // namespace fhml

#endif // FHML_H
