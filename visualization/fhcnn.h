#ifndef FHCNN_H
#define FHCNN_H

/*
 * Classes of images with a convolutional neural network (MiniDNN, external/minidnn, header only, MPL 2.0, on Eigen):
 * every cell is classified from the patch of bands around it (patch x patch cells), so texture and shape count, not
 * only the values of the cell: land cover from aerial images, buildings, landslide scars, flooded areas.
 * The network: a convolution (3 x 3, filters), max pooling (2 x 2), a hidden layer and one output per class
 * (softmax), trained with Adam on the cells of a training map (class codes > 0); a part of them is kept apart to test
 * the network (accuracy and kappa in the result).
 */

#include <vector>
#include <string>
#include <map>
#include <cmath>
#include <random>
#include <algorithm>
#include <numeric>
#include <Eigen/Core>
#include "../external/minidnn/MiniDNN.h"
#include "fhgisutil.h"

namespace fhcnn
{

struct Options
{
    int patch = 9;            // cells (odd)
    int filters = 8;
    int hidden = 32;
    int epochs = 20;
    int batch = 32;
    int per_class = 2000;     // at most this many training cells per class
    double rate = 0.002;
    double test = 0.2;
    int seed = 1;
};

struct Result
{
    std::vector<int> codes;               // the class codes (index: output of the network)
    double accuracy = 0, kappa = 0;
    size_t train = 0, tested = 0;
};

// the bands of the patches of cells (each column a patch, channels after each other, each a column-major patch)
class Patches
{
public:
    std::vector<const GeoMapf *> bands;
    std::vector<double> mean, sd;
    int R = 0, C = 0, P = 9, h = 4;
    void Init(const std::vector<const GeoMapf *> & b, int patch)
    {
        bands = b;
        R = b[0]->nrRows();
        C = b[0]->nrCols();
        P = patch;
        h = patch / 2;
        mean.assign(b.size(),0.0);
        sd.assign(b.size(),1.0);
        for(size_t k = 0; k < b.size(); k++)
        {
            double s = 0, q = 0;
            size_t n = 0;
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) { float v = b[k]->data[r][c]; if(fhgis::IsMV(v) || !std::isfinite(v)) continue; s += v; q += (double)(v) * v; n++; }
            if(n == 0) continue;
            mean[k] = s / n;
            sd[k] = std::sqrt(std::max(1e-12,q / n - mean[k] * mean[k]));
        }
    }
    int Size() const { return P * P * (int)(bands.size()); }
    bool Valid(int r, int c) const
    {
        for(const GeoMapf * b : bands) { float v = b->data[r][c]; if(fhgis::IsMV(v) || !std::isfinite(v)) return false; }
        return true;
    }
    // the patch around a cell into a column (cells outside the map or missing: the mean, 0 after scaling)
    template<class V> void Fill(int r, int c, V && col) const
    {
        int i = 0;
        for(size_t k = 0; k < bands.size(); k++)
        {
            for(int x = 0; x < P; x++) for(int y = 0; y < P; y++)
            {
                int rr = r - h + y, cc = c - h + x;
                double v = 0.0;
                if(rr >= 0 && cc >= 0 && rr < R && cc < C)
                {
                    float f = bands[k]->data[rr][cc];
                    if(!fhgis::IsMV(f) && std::isfinite(f)) v = (f - mean[k]) / sd[k];
                }
                col(i++) = v;
            }
        }
    }
};

// trains the network on the training cells and classifies every cell with values in all bands
inline bool Classify(const std::vector<const GeoMapf *> & bands, const GeoMapf * training, const Options & o, std::vector<int> & cls, std::vector<float> & prob, Result & res, std::string & err)
{
    using namespace MiniDNN;
    if(bands.empty()) { err = "Give the bands"; return false; }
    int P = std::max(5,o.patch | 1);
    Patches pt;
    pt.Init(bands,P);
    int R = pt.R, C = pt.C;
    //the training cells per class
    std::map<int,std::vector<int>> per;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float v = training->data[r][c];
        if(fhgis::IsMV(v) || v <= 0 || !pt.Valid(r,c)) continue;
        per[(int)(std::lround(v))].push_back(r * C + c);
    }
    if(per.size() < 2) { err = "The training map needs at least 2 classes (codes > 0)"; return false; }
    std::mt19937 rng((unsigned)(o.seed));
    std::vector<std::pair<int,int>> train, test;          // cell, class index
    res.codes.clear();
    for(auto & kv : per)
    {
        int ci = (int)(res.codes.size());
        res.codes.push_back(kv.first);
        std::shuffle(kv.second.begin(),kv.second.end(),rng);
        if((int)(kv.second.size()) > o.per_class) kv.second.resize((size_t)(o.per_class));
        size_t nt = (size_t)(std::floor(kv.second.size() * std::max(0.0,std::min(0.9,o.test))));
        for(size_t i = 0; i < kv.second.size(); i++) (i < nt? test : train).push_back({kv.second[i],ci});
    }
    int K = (int)(res.codes.size());
    if(train.size() < (size_t)(2 * K)) { err = "Too few training cells"; return false; }
    //the network
    int F = std::max(1,o.filters), cw = P - 2, pw = std::max(1,cw / 2);
    Network net;
    net.add_layer(new Convolutional<ReLU>(P,P,(int)(bands.size()),F,3,3));
    net.add_layer(new MaxPooling<ReLU>(cw,cw,F,2,2));
    net.add_layer(new FullyConnected<ReLU>(pw * pw * F,std::max(4,o.hidden)));
    net.add_layer(new FullyConnected<Softmax>(std::max(4,o.hidden),K));
    net.set_output(new MultiClassEntropy());
    net.init(0,0.05,o.seed);
    Eigen::MatrixXd X(pt.Size(),(Eigen::Index)(train.size())), Y = Eigen::MatrixXd::Zero(K,(Eigen::Index)(train.size()));
    for(size_t i = 0; i < train.size(); i++)
    {
        pt.Fill(train[i].first / C,train[i].first % C,X.col((Eigen::Index)(i)));
        Y(train[i].second,(Eigen::Index)(i)) = 1.0;
    }
    Adam opt;
    opt.m_lrate = o.rate;
    //(an epoch at a time, for progress and cancelling)
    for(int e = 0; e < std::max(1,o.epochs); e++)
    {
        net.fit(opt,X,Y,std::max(1,o.batch),1,e == 0? o.seed : -1);
        if(!fhgis::Tick(0.6 * (e + 1) / std::max(1,o.epochs))) { err = "Cancelled"; return false; }
    }
    res.train = train.size();
    //the test cells
    if(!test.empty())
    {
        Eigen::MatrixXd T(pt.Size(),(Eigen::Index)(test.size()));
        for(size_t i = 0; i < test.size(); i++) pt.Fill(test[i].first / C,test[i].first % C,T.col((Eigen::Index)(i)));
        Eigen::MatrixXd pr = net.predict(T);
        std::vector<std::vector<double>> cm((size_t)(K),std::vector<double>((size_t)(K),0.0));
        for(size_t i = 0; i < test.size(); i++)
        {
            Eigen::Index best = 0;
            pr.col((Eigen::Index)(i)).maxCoeff(&best);
            cm[(size_t)(test[i].second)][(size_t)(best)] += 1;
        }
        double n = (double)(test.size()), agree = 0, chance = 0;
        for(int a = 0; a < K; a++)
        {
            agree += cm[(size_t)(a)][(size_t)(a)];
            double ra = 0, ca = 0;
            for(int b = 0; b < K; b++) { ra += cm[(size_t)(a)][(size_t)(b)]; ca += cm[(size_t)(b)][(size_t)(a)]; }
            chance += ra * ca;
        }
        res.accuracy = agree / n;
        double pe = chance / (n * n);
        res.kappa = pe < 1? (res.accuracy - pe) / (1 - pe) : 1.0;
        res.tested = test.size();
    }
    //every cell, in blocks
    cls.assign((size_t)(R) * C,0);
    prob.assign((size_t)(R) * C,NAN);
    std::vector<int> cells;
    const size_t block = 4096;
    for(int r = 0; r < R; r++)
    {
        for(int c = 0; c < C; c++) if(pt.Valid(r,c)) cells.push_back(r * C + c);
        if(cells.size() < block && r + 1 < R) continue;
        if(cells.empty()) continue;
        Eigen::MatrixXd B(pt.Size(),(Eigen::Index)(cells.size()));
        for(size_t i = 0; i < cells.size(); i++) pt.Fill(cells[i] / C,cells[i] % C,B.col((Eigen::Index)(i)));
        Eigen::MatrixXd pr = net.predict(B);
        for(size_t i = 0; i < cells.size(); i++)
        {
            Eigen::Index best = 0;
            double p = pr.col((Eigen::Index)(i)).maxCoeff(&best);
            cls[(size_t)(cells[i])] = res.codes[(size_t)(best)];
            prob[(size_t)(cells[i])] = (float)(p);
        }
        cells.clear();
        if(!fhgis::Tick(0.6 + 0.4 * (r + 1) / R)) { err = "Cancelled"; return false; }
    }
    return true;
}

} // namespace fhcnn

// (defined in fhcnn.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterCnnTools();

#endif // FHCNN_H
