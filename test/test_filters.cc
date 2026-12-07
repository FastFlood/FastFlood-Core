// unit tests of the image processing of maps (fhimagefilters.h): smoothing (box, Gaussian, median, bilateral, guided,
// anisotropic diffusion, non-local means), morphology, edges (Sobel, Canny), detection as shapes (edge lines,
// straight lines, circles, boxes), filling gaps (sweeps, harmonic, biharmonic, Telea, GDAL, FastFlood), shape from
// shading, segmentation (SLIC, watershed, graph based, flood fill), the spectral angle mapper and the script
// functions for bands of files; all on synthetic images with known answers
#include <gtest/gtest.h>
#include <map>
#include <any>
#include <random>
#include <fstream>
#include <chrono>
#include <iostream>
#include "test_helpers.h"
#include "io/iogdalshape.h"
#include "visualization/fhgisanalysis.h"
#include "visualization/fhgistools.h"
#include "visualization/layers/geo/fhvectorstyle.h"
#include "visualization/layers/geo/fhsvgicons.h"
#include "visualization/layers/geo/fhvectorfigure.h"
#include <filesystem>

namespace
{

using MapPtr = std::unique_ptr<GeoMapf>;
using fhfilt::Grid;

MapPtr Make(int rows, int cols, const std::function<float(int,int)> & f, double dx = 10.0)
{
    MapPtr m(new GeoMapf(MaskedRaster<float>(rows,cols,450000.0,150000.0,dx,-dx),FHTestWKT(),""));
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) m->data[r][c] = f(r,c);
    return m;
}
Grid G(int rows, int cols, const std::function<float(int,int)> & f)
{
    Grid g(cols,rows);
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++) g.At(r,c) = f(r,c);
    return g;
}
double Rmse(const Grid & a, const Grid & b, int border = 0)
{
    double s = 0; size_t n = 0;
    for(int r = border; r < a.h - border; r++) for(int c = border; c < a.w - border; c++)
    {
        double d = a.At(r,c) - b.At(r,c);
        if(std::isnan(d)) continue;
        s += d * d; n++;
    }
    return n? std::sqrt(s / n) : NAN;
}
Grid Noisy(const Grid & g, double sd, unsigned seed = 3) { return fhfilt::AddNoise(g,"gaussian",sd,seed); }

struct TRes
{
    std::unique_ptr<ToolContext> ctx;
    bool ok = false;
    GeoMapf * Map(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<GeoMapf>() : nullptr; }
    ShapeFile * Shapes(size_t i = 0) const { auto o = ctx->Outputs(); return i < o.size()? o[i]->As<ShapeFile>() : nullptr; }
};
void Register()
{
    static bool done = false;
    if(done) return;
    done = true;
    FHTestInit();
    RegisterDefaultDataTypes();
    FHRegisterGisTools();
}
TRes Tool(const std::string & id, std::map<std::string,std::any> args, bool expect_ok = true)
{
    Register();
    TRes r;
    r.ctx = std::make_unique<ToolContext>();
    r.ctx->add_to_catalog = false;
    const ToolInfo * t = GetToolRegistry().Find(id);
    EXPECT_TRUE(t != nullptr) << "no tool " << id;
    if(t == nullptr) return r;
    for(auto & kv : args) r.ctx->args.Set(kv.first,kv.second);
    t->ApplyDefaults(r.ctx->args);
    r.ok = t->Run(*r.ctx);
    if(expect_ok) EXPECT_TRUE(r.ok) << id << ": " << r.ctx->error;
    return r;
}
int Features(ShapeFile * s) { int n = 0; for(int i = 0; s && i < s->GetLayerCount(); i++) n += s->GetLayer(i)->GetFeatureCount(); return n; }
double Attr(ShapeFile * s, const std::string & a, int f)
{
    ShapeLayer * l = s->GetLayer(0);
    return std::atof(l->GetAttributeValue(l->GetAttributeIndex(a),f).c_str());
}

} // namespace

// --- smoothing -------------------------------------------------------------------------------------------------------

TEST(ImageFilters, BoxAndGaussianKeepConstantsAndSkipMissing)
{
    Grid g = G(40,50,[](int r, int c){ return (r == 10 && c == 10)? NAN : 7.0f; });
    Grid b = fhfilt::BoxMean(g,3,3), s = fhfilt::Gaussian(g,2.0,2.0);
    for(size_t i = 0; i < g.N(); i++) { EXPECT_NEAR(b.v[i],7.0f,1e-4); EXPECT_NEAR(s.v[i],7.0f,1e-4); }
    //(a box of radius 1 over a ramp: the mean of the neighbours is the cell itself)
    Grid ramp = G(30,30,[](int r, int c){ return (float)(2 * c + 3 * r); });
    Grid rb = fhfilt::BoxMean(ramp,1,1);
    EXPECT_NEAR(rb.At(15,15),ramp.At(15,15),1e-3);
    //(an impulse spreads symmetrically and keeps its sum)
    Grid imp = G(41,41,[](int r, int c){ return (r == 20 && c == 20)? 1.0f : 0.0f; });
    Grid gi = fhfilt::Gaussian(imp,3.0,3.0);
    double sum = 0;
    for(float x : gi.v) sum += x;
    EXPECT_NEAR(sum,1.0,1e-3);
    EXPECT_NEAR(gi.At(20,15),gi.At(15,20),1e-6);
    EXPECT_GT(gi.At(20,20),gi.At(20,22));
}

TEST(ImageFilters, MedianRemovesSaltAndPepper)
{
    Grid clean = G(60,60,[](int r, int c){ return (float)(r + c); });
    Grid salt = fhfilt::AddNoise(clean,"salt_pepper",0.05,7);
    Grid m = fhfilt::Median(salt,1);
    EXPECT_GT(Rmse(salt,clean,1),5.0 * Rmse(m,clean,1));
    EXPECT_LT(Rmse(m,clean,2),1.0);
}

TEST(ImageFilters, EdgePreservingFiltersKeepAStep)
{
    //a step of 10 with noise of 1: the edge preserving filters remove noise and keep the step, a Gaussian blurs it
    Grid clean = G(60,60,[](int, int c){ return c < 30? 0.0f : 10.0f; });
    Grid n = Noisy(clean,1.0);
    double sigma = fhfilt::NoiseSigma(n);
    EXPECT_NEAR(sigma,1.0,0.25);
    Grid gb = fhfilt::Gaussian(n,3.0,3.0);
    Grid bl = fhfilt::Bilateral(n,3.0,3.0 * sigma);
    Grid gd = fhfilt::Guided(n,n,4,9.0 * sigma * sigma);
    Grid ad = fhfilt::AnisotropicDiffusion(n,30,0,0.2,true);
    auto step = [](const Grid & g) { return g.At(30,32) - g.At(30,27); };
    EXPECT_LT(step(gb),9.0);
    EXPECT_GT(step(bl),9.0);
    EXPECT_GT(step(ad),8.5);
    for(const Grid * g : {&bl,&gd,&ad}) EXPECT_LT(Rmse(*g,clean,5),0.6) << "noise left";
    EXPECT_LT(Rmse(gd,clean,5),Rmse(n,clean,5));
}

TEST(ImageFilters, NonLocalMeansDenoisesOneAndSeveralBands)
{
    //(squares of 16 cells: patches of 5 x 5 cells that are alike are within the search window)
    Grid clean = G(64,64,[](int r, int c){ return (float)(((r / 16 + c / 16) % 2) * 20.0 + 0.2 * r); });
    Grid n = Noisy(clean,3.0,11);
    std::vector<Grid> one = fhfilt::NonLocalMeans({&n},0,2,7);
    ASSERT_EQ(one.size(),1u);
    EXPECT_LT(Rmse(one[0],clean,4),0.5 * Rmse(n,clean,4));
    //(three bands with the same pattern: the patches over all bands)
    Grid n2 = Noisy(clean,3.0,12), n3 = Noisy(clean,3.0,13);
    std::vector<Grid> three = fhfilt::NonLocalMeans({&n,&n2,&n3},0,2,7);
    ASSERT_EQ(three.size(),3u);
    EXPECT_LT(Rmse(three[1],clean,4),0.5 * Rmse(n2,clean,4));
    MapPtr m = Make(40,40,[&](int r, int c){ return n.At(r,c); });
    TRes t = Tool("DenoiseNLMeans",{{"map",m.get()},{"search",5}});
    EXPECT_TRUE(t.Map() != nullptr);
}

// --- morphology ------------------------------------------------------------------------------------------------------

TEST(ImageFilters, MorphologyGrowsShrinksOpensAndCloses)
{
    //a square of 5 x 5 cells and a single speck
    Grid g = G(40,40,[](int r, int c){ return (r >= 10 && r < 15 && c >= 10 && c < 15) || (r == 30 && c == 30)? 1.0f : 0.0f; });
    Grid d = fhfilt::Morph(g,2,true,false);
    int nd = 0;
    for(float x : d.v) nd += x > 0.5f;
    EXPECT_EQ(nd,9 * 9 + 5 * 5);
    Grid e = fhfilt::Morph(g,1,false,false);
    int ne = 0;
    for(float x : e.v) ne += x > 0.5f;
    EXPECT_EQ(ne,3 * 3);
    Grid o = fhfilt::Morphology(g,"open",1,false,1);
    EXPECT_EQ(o.At(30,30),0.0f);
    EXPECT_EQ(o.At(12,12),1.0f);
    //(a hole of one cell closes)
    Grid h = G(20,20,[](int r, int c){ return (r == 10 && c == 10)? 0.0f : 1.0f; });
    EXPECT_EQ(fhfilt::Morphology(h,"close",1,true,1).At(10,10),1.0f);
    //(the disk of radius 3 is round: its corner cells are not reached)
    Grid pt = G(21,21,[](int r, int c){ return (r == 10 && c == 10)? 1.0f : 0.0f; });
    Grid dd = fhfilt::Morph(pt,3,true,true);
    EXPECT_EQ(dd.At(10,13),1.0f);
    EXPECT_EQ(dd.At(7,7),0.0f);
    //(the running maximum of van Herk / Gil-Werman against a plain one)
    std::vector<float> in(37), out(37);
    std::mt19937 rng(5);
    for(float & x : in) x = (float)(rng() % 100);
    fhfilt::RunMax(in.data(),out.data(),37,4,true);
    for(int i = 0; i < 37; i++) { float m = -1; for(int k = std::max(0,i - 4); k <= std::min(36,i + 4); k++) m = std::max(m,in[k]); EXPECT_EQ(out[i],m); }
}

// --- edges and detection ---------------------------------------------------------------------------------------------

TEST(ImageFilters, SobelAndCannyFindAStep)
{
    Grid g = G(40,40,[](int, int c){ return c < 20? 0.0f : 10.0f; });
    Grid gx, gy;
    fhfilt::Gradient(g,"sobel",10.0,10.0,gx,gy);
    EXPECT_NEAR(gx.At(20,19),0.5,1e-4);     //(10 over 2 cells of 10 m, as Sobel / 8)
    EXPECT_NEAR(gy.At(20,19),0.0,1e-6);
    Grid e = fhfilt::Canny(g,1.0,0.5,0,0,10.0,10.0);
    int n = 0;
    for(int r = 2; r < 38; r++) for(int c = 0; c < 40; c++) if(e.At(r,c) > 0.5f) { n++; EXPECT_TRUE(c == 19 || c == 20) << c; }
    EXPECT_GE(n,30);
    MapPtr m = Make(40,40,[](int, int c){ return c < 20? 0.0f : 10.0f; });
    TRes t = Tool("EdgeDetection",{{"map",m.get()},{"method",std::string("sobel")}});
    ASSERT_TRUE(t.Map(2) != nullptr);
    EXPECT_NEAR(t.Map(2)->data[20][19],90.0,1.0);   //(the values rise to the east)
}

TEST(ImageFilters, DetectionOfEdgesLinesCirclesAndBoxes)
{
    //a square ring: 4 edges; a diagonal line; a circle of radius 12; two rectangles
    MapPtr sq = Make(60,60,[](int r, int c){ return (r >= 15 && r < 45 && c >= 15 && c < 45)? 10.0f : 0.0f; });
    TRes ed = Tool("DetectEdges",{{"map",sq.get()}});
    ASSERT_TRUE(ed.Shapes() != nullptr);
    EXPECT_GE(Features(ed.Shapes()),1);
    double total = 0;
    for(int f = 0; f < Features(ed.Shapes()); f++) total += Attr(ed.Shapes(),"length_m",f);
    EXPECT_NEAR(total,4 * 300.0,250.0);

    MapPtr ln = Make(80,80,[](int r, int c){ return (c == r && r > 10 && r < 70) || (r == 20 && c > 5 && c < 75)? 1.0f : 0.0f; });
    TRes hl = Tool("DetectLines",{{"map",ln.get()}});
    ASSERT_TRUE(hl.Shapes() != nullptr);
    ASSERT_GE(Features(hl.Shapes()),2);
    std::vector<double> ang;
    for(int f = 0; f < Features(hl.Shapes()); f++) if(Attr(hl.Shapes(),"length_m",f) > 400) ang.push_back(Attr(hl.Shapes(),"angle",f));
    ASSERT_GE(ang.size(),2u);
    std::sort(ang.begin(),ang.end());
    //(the row is east-west: 90 degrees; the diagonal goes south-east: 135)
    EXPECT_NEAR(ang[0],90.0,2.0);
    EXPECT_NEAR(ang[1],135.0,2.0);

    MapPtr ci = Make(80,80,[](int r, int c){ return std::hypot(r - 40.0,c - 38.0) < 12.0? 5.0f : 0.0f; });
    TRes hc = Tool("DetectCircles",{{"map",ci.get()}});
    ASSERT_TRUE(hc.Shapes() != nullptr);
    ASSERT_GE(Features(hc.Shapes()),1);
    EXPECT_NEAR(Attr(hc.Shapes(),"radius_m",0),120.0,15.0);
    EXPECT_NEAR(Attr(hc.Shapes(),"x",0),150000.0 + 38.5 * 10.0,15.0);
    EXPECT_NEAR(Attr(hc.Shapes(),"y",0),450000.0 - 40.5 * 10.0,15.0);

    MapPtr bx = Make(60,80,[](int r, int c){ return (r >= 10 && r < 20 && c >= 10 && c < 40) || (r >= 35 && r < 50 && c >= 50 && c < 70)? 1.0f : 0.0f; });
    TRes hb = Tool("DetectBoxes",{{"map",bx.get()}});
    ASSERT_TRUE(hb.Shapes() != nullptr);
    ASSERT_EQ(Features(hb.Shapes()),2);
    std::vector<std::pair<double,double>> lw;
    for(int f = 0; f < 2; f++) lw.push_back({Attr(hb.Shapes(),"length_m",f),Attr(hb.Shapes(),"width_m",f)});
    std::sort(lw.begin(),lw.end());
    EXPECT_NEAR(lw[0].first,200.0,1.0); EXPECT_NEAR(lw[0].second,150.0,1.0);
    EXPECT_NEAR(lw[1].first,300.0,1.0); EXPECT_NEAR(lw[1].second,100.0,1.0);
    EXPECT_NEAR(Attr(hb.Shapes(),"fill",0),1.0,1e-6);
    //(a disk is not a box)
    TRes hd = Tool("DetectBoxes",{{"map",ci.get()},{"sensitivity",0.0}});
    EXPECT_EQ(Features(hd.Shapes()),0);
}

// --- filling gaps ----------------------------------------------------------------------------------------------------

TEST(ImageFilters, InpaintingFillsAPlaneAndAHill)
{
    //a plane with a hole: harmonic and biharmonic give the plane, sweep and telea nearly
    auto plane = [](int r, int c){ return (float)(100.0 + 0.5 * c - 0.3 * r); };
    MapPtr m = Make(60,60,[&](int r, int c){ return std::hypot(r - 30.0,c - 30.0) < 10? NAN : plane(r,c); });
    for(int r = 0; r < 60; r++) for(int c = 0; c < 60; c++) if(std::isnan(m->data[r][c])) pcr::setMV(m->data[r][c]);
    for(std::string me : {"sweep","harmonic","biharmonic","telea","gdal","fastflood"})
    {
        TRes t = Tool("Inpaint",{{"map",m.get()},{"method",me},{"iterations",200}});
        ASSERT_TRUE(t.Map() != nullptr) << me;
        double err = 0;
        int missing = 0;
        for(int r = 0; r < 60; r++) for(int c = 0; c < 60; c++)
        {
            float v = t.Map()->data[r][c];
            if(pcr::isMV(v)) { missing++; continue; }
            err = std::max(err,(double)(std::fabs(v - plane(r,c))));
        }
        EXPECT_EQ(missing,0) << me;
        double tol = (me == "harmonic" || me == "biharmonic")? 0.05 : (me == "fastflood"? 3.0 : 1.5);
        EXPECT_LT(err,tol) << me;
    }
    //a mask: the cells of a value other than 0 are filled, the rest stays as it is
    MapPtr full = Make(40,40,[&](int r, int c){ return plane(r,c) + ((r > 15 && r < 25 && c > 15 && c < 25)? 20.0f : 0.0f); });
    MapPtr mask = Make(40,40,[](int r, int c){ return (r > 15 && r < 25 && c > 15 && c < 25)? 1.0f : 0.0f; });
    TRes t = Tool("Inpaint",{{"map",full.get()},{"mask",mask.get()},{"method",std::string("biharmonic")}});
    EXPECT_NEAR(t.Map()->data[20][20],plane(20,20),0.05);
    EXPECT_EQ(t.Map()->data[5][5],full->data[5][5]);
    //max_distance: farther from a value stays missing
    TRes lim = Tool("Inpaint",{{"map",m.get()},{"method",std::string("sweep")},{"max_distance",3.0}});
    EXPECT_TRUE(pcr::isMV(lim.Map()->data[30][30]));
    EXPECT_FALSE(pcr::isMV(lim.Map()->data[30][21]));
}

TEST(ImageFilters, FastFloodFillStillFills)
{
    //(MapDataFill of FastFlood after the change of its smoothing: a hole in a plane is filled close to the plane)
    MapPtr m = Make(50,50,[](int r, int c){ return (float)(10.0 + 0.2 * c + 0.1 * r); });
    for(int r = 20; r < 30; r++) for(int c = 20; c < 30; c++) pcr::setMV(m->data[r][c]);
    MapDataFill(m.get(),10,10,false,false);
    for(int r = 20; r < 30; r++) for(int c = 20; c < 30; c++) { ASSERT_FALSE(pcr::isMV(m->data[r][c])); EXPECT_NEAR(m->data[r][c],10.0 + 0.2 * c + 0.1 * r,1.5); }
}

// --- shape from shading ----------------------------------------------------------------------------------------------

TEST(ImageFilters, ShapeFromShadingRecoversAHill)
{
    //a hill of 40 m (10 m cells), its hillshade from the north west; the elevation from the shading correlates with it
    int n = 96;
    auto z = [&](int r, int c){ return 40.0 * std::exp(-((r - 48.0) * (r - 48.0) + (c - 44.0) * (c - 44.0)) / (2 * 14.0 * 14.0)); };
    Grid img(n,n);
    double az = 315 * fhfilt::PI / 180, alt = 45 * fhfilt::PI / 180;
    double a = std::sin(az) * std::cos(alt), b = std::cos(az) * std::cos(alt), c0 = std::sin(alt);
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
    {
        double p = (z(r,c+1) - z(r,c-1)) / 20.0, q = -(z(r+1,c) - z(r-1,c)) / 20.0, rp, rq;
        img.At(r,c) = (float)(std::max(0.0,fhfilt::Reflectance(p,q,a,b,c0,rp,rq)));
    }
    Grid e = fhfilt::ShapeFromShading(img,315,45,10.0,10.0,300,1.0);
    double sx = 0, sy = 0, sxx = 0, syy = 0, sxy = 0, N = 0;
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) { double x = z(r,c), y = e.At(r,c); sx += x; sy += y; sxx += x * x; syy += y * y; sxy += x * y; N++; }
    double corr = (sxy - sx * sy / N) / std::sqrt((sxx - sx * sx / N) * (syy - sy * sy / N));
    EXPECT_GT(corr,0.9);
    //(the height of the hill above its foot, about right)
    EXPECT_NEAR(e.At(48,44) - e.At(5,5),40.0,15.0);
}

// --- segmentation ----------------------------------------------------------------------------------------------------

TEST(ImageFilters, SegmentationFindsTheRegions)
{
    //four quadrants of different values with noise
    Grid g = Noisy(G(60,60,[](int r, int c){ return (float)((r < 30? 0 : 10) + (c < 30? 0 : 20)); }),0.5,21);
    auto distinct = [](const std::vector<int> & l, int w, std::vector<std::pair<int,int>> cells) {
        std::set<int> s;
        for(auto & p : cells) s.insert(l[(size_t)(p.first) * w + p.second]);
        return s.size();
    };
    std::vector<std::pair<int,int>> centres = {{15,15},{15,45},{45,15},{45,45}};
    auto gs = fhfilt::GraphSegments({&g},3.0,50);
    EXPECT_EQ(distinct(gs,60,centres),4u);
    EXPECT_EQ(gs[(size_t)(5) * 60 + 5],gs[(size_t)(25) * 60 + 25]);
    auto sl = fhfilt::SLIC({&g},16,5.0,10);
    EXPECT_GE(*std::max_element(sl.begin(),sl.end()),8);
    //(no superpixel crosses the quadrant boundaries)
    std::map<int,std::set<int>> quad;
    for(int r = 0; r < 60; r++) for(int c = 0; c < 60; c++) if(std::abs(r - 30) > 2 && std::abs(c - 30) > 2) quad[sl[(size_t)(r) * 60 + c]].insert((r < 30) * 2 + (c < 30));
    for(auto & kv : quad) EXPECT_EQ(kv.second.size(),1u) << "superpixel " << kv.first;
    auto ff = fhfilt::FloodFill({&g},{{10,10},{50,50}},3.0,false,true);
    EXPECT_EQ(ff[(size_t)(25) * 60 + 25],1);
    EXPECT_EQ(ff[(size_t)(35) * 60 + 35],2);
    EXPECT_EQ(ff[(size_t)(10) * 60 + 50],0);
    //watershed of two bowls: two basins split between them
    Grid bowls = G(40,80,[](int r, int c){ return (float)(std::min(std::hypot(r - 20.0,c - 20.0),std::hypot(r - 20.0,c - 60.0))); });
    auto ws = fhfilt::Watershed(bowls,{},1.0,false);
    EXPECT_NE(ws[(size_t)(20) * 80 + 20],ws[(size_t)(20) * 80 + 60]);
    EXPECT_EQ(ws[(size_t)(20) * 80 + 30],ws[(size_t)(20) * 80 + 20]);
    EXPECT_EQ(ws[(size_t)(20) * 80 + 50],ws[(size_t)(20) * 80 + 60]);
}

TEST(ImageFilters, SpectralAngleMapperIgnoresBrightness)
{
    //two materials with spectra (1,2,3) and (3,2,1), each in bright and dark cells
    Grid b1(20,20), b2(20,20), b3(20,20);
    for(int r = 0; r < 20; r++) for(int c = 0; c < 20; c++)
    {
        double k = (r % 2)? 1.0 : 0.3;
        bool a = c < 10;
        b1.At(r,c) = (float)(k * (a? 1 : 3)); b2.At(r,c) = (float)(k * 2); b3.At(r,c) = (float)(k * (a? 3 : 1));
    }
    std::vector<int> cls;
    Grid ang;
    fhfilt::SpectralAngle({&b1,&b2,&b3},{{1,2,3},{3,2,1}},5.0,cls,ang);
    EXPECT_EQ(cls[0],1); EXPECT_EQ(cls[20 + 1],1); EXPECT_EQ(cls[15],2); EXPECT_EQ(cls[20 + 15],2);
    EXPECT_NEAR(ang.v[0],0.0,1e-3);
    //(a spectrum far from both: no class)
    Grid c1 = b1, c2 = b2, c3 = b3;
    c1.At(0,0) = 0; c2.At(0,0) = 1; c3.At(0,0) = 0;
    fhfilt::SpectralAngle({&c1,&c2,&c3},{{1,2,3},{3,2,1}},5.0,cls,ang);
    EXPECT_EQ(cls[0],0);
}

TEST(ImageFilters, ScriptBandsOfFiles)
{
    //a file of three bands: one band read (1 is the first), one band written, the count
    std::string dir = FHTestDir("filters_bands");
    std::vector<GeoMapf *> bands;
    for(int b = 0; b < 3; b++) bands.push_back(Make(10,12,[b](int r, int c){ return (float)(100 * (b + 1) + r * 12 + c); }).release());
    std::string file = dir + "/three.tif";
    {
        GDALDriver * drv = GetGDALDriverManager()->GetDriverByName("GTiff");
        ASSERT_TRUE(drv != nullptr);
        GDALDataset * d = drv->Create(file.c_str(),12,10,3,GDT_Float32,nullptr);
        ASSERT_TRUE(d != nullptr);
        for(int b = 0; b < 3; b++) for(int r = 0; r < 10; r++) ASSERT_EQ(d->GetRasterBand(b + 1)->RasterIO(GF_Write,0,r,12,1,&bands[b]->data[r][0],12,1,GDT_Float32,0,0),CE_None);
        GDALClose(d);
    }
    EXPECT_EQ(fhgisapi::MapBandCountS(file),3);
    std::unique_ptr<GeoMapf> b2(fhgisapi::LoadMapBandS(file,2));
    ASSERT_TRUE(b2 != nullptr);
    EXPECT_EQ(b2->data[1][2],200.0f + 14.0f);
    MapPtr nw = Make(10,12,[](int, int){ return -5.0f; });
    EXPECT_TRUE(fhgisapi::SaveMapBandS(nw.get(),file,3));
    std::unique_ptr<GeoMapf> b3(fhgisapi::LoadMapBandS(file,3));
    EXPECT_EQ(b3->data[4][4],-5.0f);
    std::unique_ptr<GeoMapf> b1(fhgisapi::LoadMapBandS(file,1));
    EXPECT_EQ(b1->data[4][4],100.0f + 52.0f);
    for(GeoMapf * m : bands) delete m;
}

// --- streaming in blocks (fhstream.h) ----------------------------------------------------------------------------------

namespace
{
// a file with bands from grids (with a geotransform)
void WriteBands(const std::string & file, const std::vector<Grid> & g)
{
    GDALDriver * drv = GetGDALDriverManager()->GetDriverByName("GTiff");
    GDALDataset * d = drv->Create(file.c_str(),g[0].w,g[0].h,(int)(g.size()),GDT_Float32,nullptr);
    double gt[6] = {150000.0,10.0,0.0,450000.0,0.0,-10.0};
    d->SetGeoTransform(gt);
    for(size_t b = 0; b < g.size(); b++)
    {
        if(d->GetRasterBand((int)(b) + 1)->RasterIO(GF_Write,0,0,g[b].w,g[b].h,(void *)(g[b].v.data()),g[b].w,g[b].h,GDT_Float32,0,0) != CE_None)
        {
            ADD_FAILURE() << "Could not write band " << b + 1 << " of " << file;
        }
    }
    GDALClose(d);
}
Grid ReadBand(const std::string & file, int band, std::string * description = nullptr)
{
    GDALDataset * d = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
    if(d == nullptr) return Grid();
    Grid g(d->GetRasterXSize(),d->GetRasterYSize());
    GDALRasterBand * b = d->GetRasterBand(band);
    if(b == nullptr || b->RasterIO(GF_Read,0,0,g.w,g.h,g.v.data(),g.w,g.h,GDT_Float32,0,0) != CE_None)
    {
        ADD_FAILURE() << "Could not read band " << band << " of " << file;
        GDALClose(d);
        return Grid();
    }
    if(description) *description = b->GetDescription();
    GDALClose(d);
    return g;
}
int BandCount(const std::string & file)
{
    GDALDataset * d = (GDALDataset *)(GDALOpen(file.c_str(),GA_ReadOnly));
    if(d == nullptr) return 0;
    int n = d->GetRasterCount();
    GDALClose(d);
    return n;
}
fhstream::Options StreamOpts(int block, const std::string & overlap, const std::string & blend)
{
    fhstream::Options o;
    o.block = block; o.overlap = overlap; o.blend = blend; o.cog = false; o.threads = 4;
    return o;
}
}

TEST(ImageFilters, StreamingGivesTheResultOfTheWholeMap)
{
    //a Gaussian in blocks of 64 with an overlap of 6 sigma: the same as on the whole map (blend none: exact)
    std::string dir = FHTestDir("stream_exact");
    Grid img = G(230,301,[](int r, int c){ return (float)(50.0 + 20.0 * std::sin(r * 0.07) * std::cos(c * 0.05) + ((r * 31 + c * 17) % 13)); });
    WriteBands(dir + "/in.tif",{img});
    Grid whole = fhfilt::Gaussian(img,2.0,2.0);
    auto gauss = fhstream::ParallelBlocks([](fhstream::Block & b, std::string &) -> bool
    {
        Grid g = fhfilt::FromMap(b.in[0]);
        b.out.push_back(fhfilt::ToMap(fhfilt::Gaussian(g,2.0,2.0),b.in[0]));
        return true;
    },4);
    fhstream::Result res;
    std::string err;
    ASSERT_TRUE(fhstream::Run({dir + "/in.tif"},dir + "/out.tif",{"gauss"},StreamOpts(64,"12","none"),gauss,res,err)) << err;
    EXPECT_EQ(res.blocks,4 * 5);
    std::string desc;
    Grid s = ReadBand(dir + "/out.tif",1,&desc);
    EXPECT_EQ(desc,"gauss");
    double mx = 0;
    for(size_t i = 0; i < s.N(); i++) mx = std::max(mx,(double)(std::fabs(s.v[i] - whole.v[i])));
    EXPECT_LT(mx,1e-3);
    //(the overlap as a percentage of the block: 13 % of 64 is 9 cells)
    ASSERT_TRUE(fhstream::Run({dir + "/in.tif"},dir + "/out2.tif",{},StreamOpts(64,"13%","none"),gauss,res,err)) << err;
    EXPECT_EQ(res.overlap,9);
    //without the overlap the edges of the blocks differ
    ASSERT_TRUE(fhstream::Run({dir + "/in.tif"},dir + "/out3.tif",{},StreamOpts(64,"0","none"),gauss,res,err)) << err;
    Grid s3 = ReadBand(dir + "/out3.tif",1);
    double mx3 = 0;
    for(size_t i = 0; i < s3.N(); i++) mx3 = std::max(mx3,(double)(std::fabs(s3.v[i] - whole.v[i])));
    EXPECT_GT(mx3,0.5);
}

TEST(ImageFilters, StreamingBlendsWithoutSeams)
{
    //every block gives its own number: blend none has steps of 1 at the edges of the blocks, blend smooth goes over
    //gradually (at most about 1.5 / (2 overlap) per cell) and keeps the numbers inside the blocks
    std::string dir = FHTestDir("stream_blend");
    WriteBands(dir + "/in.tif",{G(128,192,[](int, int){ return 0.0f; })});
    auto own = fhstream::ParallelBlocks([](fhstream::Block & b, std::string &) -> bool
    {
        GeoMapf * m = b.in[0]->GetCopy();
        for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) m->data[r][c] = (float)(b.index);
        b.out.push_back(m);
        return true;
    },4);
    fhstream::Result res;
    std::string err;
    for(std::string blend : {"none","linear","smooth"})
    {
        ASSERT_TRUE(fhstream::Run({dir + "/in.tif"},dir + "/" + blend + ".tif",{},StreamOpts(64,"16",blend),own,res,err)) << err;
        Grid g = ReadBand(dir + "/" + blend + ".tif",1);
        double step = 0;
        for(int r = 0; r < g.h; r++) for(int c = 1; c < g.w; c++) step = std::max(step,(double)(std::fabs(g.At(r,c) - g.At(r,c - 1))));
        for(int r = 1; r < g.h; r++) for(int c = 0; c < g.w; c++) step = std::max(step,(double)(std::fabs(g.At(r,c) - g.At(r - 1,c))));
        if(blend == "none") EXPECT_NEAR(step,3.0,1e-6) << blend;   //(block 0 to block 3 below it)
        else EXPECT_LT(step,0.25) << blend;
        //(the middle of a block keeps its value; no gaps)
        EXPECT_NEAR(g.At(32,32),0.0,1e-6) << blend;
        EXPECT_NEAR(g.At(96,160),5.0,1e-6) << blend;
        for(float v : g.v) ASSERT_GT(v,-1.0f) << blend;
    }
}

TEST(ImageFilters, StreamingBandsInAndOut)
{
    std::string dir = FHTestDir("stream_bands");
    Grid b1 = G(70,90,[](int r, int c){ return (float)(r + c); }), b2 = G(70,90,[](int r, int){ return (float)(2 * r); }), b3 = G(70,90,[](int, int c){ return (float)(3 * c); });
    WriteBands(dir + "/s.tif",{b1,b2,b3});
    //bands 3 and 2 of the file, two results: one file with two bands, or two files
    std::vector<std::string> seen;
    auto two = fhstream::ParallelBlocks([](fhstream::Block & b, std::string &) -> bool
    {
        GeoMapf * d = b.in[0]->GetCopy(), * s = b.in[0]->GetCopy();
        for(int r = 0; r < d->nrRows(); r++) for(int c = 0; c < d->nrCols(); c++) { d->data[r][c] = b.in[0]->data[r][c] - b.in[1]->data[r][c]; s->data[r][c] = b.in[0]->data[r][c] + b.in[1]->data[r][c]; }
        b.out = {d,s};
        return true;
    },2);
    fhstream::Result res;
    std::string err;
    ASSERT_TRUE(fhstream::Run({dir + "/s.tif:3,2"},dir + "/ds.tif",{"difference","sum"},StreamOpts(32,"0","none"),two,res,err,nullptr,
                              [&](const std::vector<fhstream::Band> & b){ for(auto & x : b) seen.push_back(x.name); })) << err;
    EXPECT_EQ(seen,(std::vector<std::string>{"s.tif:3","s.tif:2"}));
    EXPECT_EQ(BandCount(dir + "/ds.tif"),2);
    std::string desc;
    Grid d = ReadBand(dir + "/ds.tif",1,&desc), s = ReadBand(dir + "/ds.tif",2);
    EXPECT_EQ(desc,"difference");
    EXPECT_NEAR(d.At(10,20),60.0 - 20.0,1e-6);
    EXPECT_NEAR(s.At(10,20),60.0 + 20.0,1e-6);
    fhstream::Options o = StreamOpts(32,"0","none");
    o.outputs = {dir + "/d.tif",dir + "/s2.tif"};
    ASSERT_TRUE(fhstream::Run({dir + "/s.tif:3",dir + "/s.tif:2"},dir + "/unused.tif",{},o,two,res,err)) << err;
    EXPECT_EQ(BandCount(dir + "/d.tif"),1);
    EXPECT_NEAR(ReadBand(dir + "/s2.tif",1).At(69,89),3 * 89.0 + 2 * 69.0,1e-6);
    //all bands, the first band by default; a band that does not exist
    seen.clear();
    auto first = fhstream::ParallelBlocks([](fhstream::Block & b, std::string &) -> bool { b.out.push_back(b.in.back()->GetCopy()); return true; },2);
    ASSERT_TRUE(fhstream::Run({dir + "/s.tif:*"},dir + "/last.tif",{},StreamOpts(32,"0","none"),first,res,err,nullptr,[&](const std::vector<fhstream::Band> & b){ seen.push_back(std::to_string(b.size())); })) << err;
    EXPECT_EQ(seen.back(),"3");
    EXPECT_NEAR(ReadBand(dir + "/last.tif",1).At(5,7),21.0,1e-6);
    EXPECT_FALSE(fhstream::Run({dir + "/s.tif:4"},dir + "/no.tif",{},StreamOpts(32,"0","none"),first,res,err));
    EXPECT_NE(err.find("bands 1 to 3"),std::string::npos);
    //(a COG at the end)
    fhstream::Options oc = StreamOpts(32,"0","none");
    oc.cog = true;
    ASSERT_TRUE(fhstream::Run({dir + "/s.tif:1"},dir + "/cog.tif",{},oc,first,res,err)) << err;
    EXPECT_NEAR(ReadBand(dir + "/cog.tif",1).At(3,4),7.0,1e-6);
    EXPECT_FALSE(std::filesystem::exists(dir + "/cog.tif.blocks.tif"));
}

TEST(ImageFilters, StreamingKnowsHowFarToolsLook)
{
    auto num = [](const char * k, double d){ std::string s(k); return s == "sigma"? 3.0 : (s == "radius"? 2.0 : d); };
    EXPECT_EQ(fhstream::ToolHalo("GaussianBlur",num,10.0),10);
    EXPECT_EQ(fhstream::ToolHalo("MedianFilter",num,10.0),3);
    EXPECT_EQ(fhstream::ToolHalo("SomethingElse",num,10.0),-1);
    EXPECT_TRUE(fhstream::ToolIsGlobal("SlopeUnits","Hydrology/Streams"));
    EXPECT_TRUE(fhstream::ToolIsGlobal("Accuflux","Hydrology"));
    EXPECT_FALSE(fhstream::ToolIsGlobal("GaussianBlur","Imagery/Filters"));
    EXPECT_EQ(fhstream::KernelHalo("out = (a[1,0] - a[-1,0]) / 2 + b[0,-3]"),3);
    EXPECT_EQ(fhstream::KernelHalo("out = a + b"),0);
}

// --- remote sensing (fhremotesensing.h) --------------------------------------------------------------------------------

TEST(RemoteSensing, IndicesOfSentinel2AndLandsat)
{
    //Sentinel-2 L2A digital numbers (reflectance = value / 10000 - 0.1): red 0.05, nir 0.40, green 0.08, swir1 0.20
    auto dn = [](double refl){ return (float)((refl + 0.1) / 0.0001); };
    std::vector<Grid> b;
    for(int k = 0; k < 12; k++) b.push_back(G(4,5,[](int, int){ return 1000.0f; }));
    b[3] = G(4,5,[&](int, int){ return dn(0.05); });
    b[7] = G(4,5,[&](int, int){ return dn(0.40); });
    b[2] = G(4,5,[&](int, int){ return dn(0.08); });
    b[10] = G(4,5,[&](int, int){ return dn(0.20); });
    b[3].At(0,0) = NAN;
    fhrs::Sensor s;
    std::string err;
    ASSERT_TRUE(fhrs::SensorOf("sentinel2",s,err));
    std::vector<Grid> out;
    ASSERT_TRUE(fhrs::ComputeIndices(fhfilt::Ptrs(b),s,{"ndvi","mndwi","ndmi"},out,err)) << err;
    EXPECT_NEAR(out[0].At(1,1),(0.40 - 0.05) / 0.45,1e-4);
    EXPECT_NEAR(out[1].At(1,1),(0.08 - 0.20) / 0.28,1e-4);
    EXPECT_NEAR(out[2].At(1,1),(0.40 - 0.20) / 0.60,1e-4);
    EXPECT_TRUE(std::isnan(out[0].At(0,0)));
    //(ratios do not depend on the scale; reflectances 0-1 are used as they are)
    std::vector<Grid> r = {G(2,2,[](int, int){ return 0.1f; }),G(2,2,[](int, int){ return 0.5f; })};
    ASSERT_TRUE(fhrs::SensorOf("custom",s,err));
    ASSERT_TRUE(fhrs::ApplyBandText("red=1, nir=2",s,err));
    ASSERT_TRUE(fhrs::ComputeIndices(fhfilt::Ptrs(r),s,{"ndvi","savi"},out,err)) << err;
    EXPECT_NEAR(out[0].At(0,0),0.4 / 0.6,1e-5);
    EXPECT_NEAR(out[1].At(0,0),1.5 * 0.4 / 1.1,1e-5);
    EXPECT_FALSE(fhrs::ComputeIndices(fhfilt::Ptrs(r),s,{"mndwi"},out,err));
    EXPECT_NE(err.find("green"),std::string::npos);
    EXPECT_FALSE(fhrs::SensorOf("modis9",s,err));
}

TEST(RemoteSensing, CloudMasks)
{
    Grid scl = G(1,12,[](int, int c){ return (float)(c); });
    Grid m = fhrs::CloudMaskOf(scl,"scl",false,true,true);
    std::vector<float> want = {NAN,1,0,1,0,0,0,0,1,1,1,0};
    for(int c = 0; c < 12; c++) { if(std::isnan(want[c])) EXPECT_TRUE(std::isnan(m.At(0,c))); else EXPECT_EQ(m.At(0,c),want[c]) << c; }
    EXPECT_EQ(fhrs::CloudMaskOf(scl,"scl",true,false,false).At(0,11),1.0f);
    EXPECT_EQ(fhrs::CloudMaskOf(scl,"scl",true,false,false).At(0,3),0.0f);
    //Landsat QA_PIXEL: clear (bit 6), cloud (bit 3), shadow (bit 4), fill (bit 0)
    Grid qa = G(1,4,[](int, int c){ return (float)(c == 0? (1 << 6) : (c == 1? (1 << 3) : (c == 2? (1 << 4) : 1))); });
    Grid q = fhrs::CloudMaskOf(qa,"qa",false,true,true);
    EXPECT_EQ(q.At(0,0),0.0f); EXPECT_EQ(q.At(0,1),1.0f); EXPECT_EQ(q.At(0,2),1.0f); EXPECT_TRUE(std::isnan(q.At(0,3)));
    //(the buffer grows the mask)
    Grid one = G(9,9,[](int r, int c){ return (r == 4 && c == 4)? 1.0f : 0.0f; });
    Grid g = fhrs::GrowMask(one,2);
    EXPECT_EQ(g.At(4,6),1.0f); EXPECT_EQ(g.At(4,7),0.0f);
}

TEST(RemoteSensing, ChangeAndFloodExtent)
{
    MapPtr before = Make(40,40,[](int r, int c){ return (float)(10.0 + 0.1 * ((r * 7 + c * 3) % 5)); });
    MapPtr after = Make(40,40,[&](int r, int c){ return before->data[r][c] + ((r > 10 && r < 20 && c > 10 && c < 20)? 5.0f : 0.0f) - ((r > 25 && c > 25)? 4.0f : 0.0f); });
    TRes t = Tool("ChangeDetection",{{"before",before.get()},{"after",after.get()}});
    EXPECT_NEAR(t.Map(0)->data[15][15],5.0,1e-5);
    EXPECT_EQ(t.Map(1)->data[15][15],2.0f);
    EXPECT_EQ(t.Map(1)->data[30][30],1.0f);
    EXPECT_EQ(t.Map(1)->data[5][5],0.0f);
    //flood: a water index (MNDWI) with the river before, the river and a flooded field after
    MapPtr w0 = Make(50,50,[](int r, int){ return (r >= 20 && r < 24)? 0.5f : -0.3f; });
    MapPtr w1 = Make(50,50,[](int r, int c){ return ((r >= 20 && r < 24) || (r >= 24 && r < 34 && c < 20))? 0.4f : -0.25f; });
    TRes f = Tool("FloodExtent",{{"before",w0.get()},{"after",w1.get()}});
    EXPECT_EQ(f.Map(0)->data[22][30],1.0f);   //permanent
    EXPECT_EQ(f.Map(0)->data[28][10],2.0f);   //flooded
    EXPECT_EQ(f.Map(0)->data[40][40],0.0f);
    EXPECT_NEAR(std::atof(f.ctx->result_text.c_str()),10 * 20 * 100.0 / 1e6,1e-6);
    //SAR in dB: water is dark
    MapPtr s0 = Make(50,50,[](int r, int){ return (r >= 20 && r < 24)? -22.0f : -9.0f; });
    MapPtr s1 = Make(50,50,[](int r, int c){ return ((r >= 20 && r < 24) || (r >= 24 && r < 34 && c < 20))? -21.0f : -8.5f; });
    TRes fs = Tool("FloodExtent",{{"before",s0.get()},{"after",s1.get()},{"kind",std::string("sar")}});
    EXPECT_EQ(fs.Map(0)->data[28][10],2.0f);
    EXPECT_EQ(fs.Map(0)->data[22][30],1.0f);
}

TEST(RemoteSensing, CoregistrationFindsTheShift)
{
    //a textured image and the same image moved 3.4 cells east and 2.25 cells north
    //(a texture as of a landscape: smoothed noise at two scales)
    Grid n0 = fhfilt::AddNoise(G(256,256,[](int, int){ return 0.0f; }),"gaussian",1.0,5);
    Grid a1 = fhfilt::Gaussian(n0,6.0,6.0), a2 = fhfilt::Gaussian(n0,1.5,1.5);
    Grid ref = G(256,256,[&](int r, int c){ return 5.0f * a1.At(r,c) + a2.At(r,c); });
    Grid mov = fhrs::Shifted(ref,3.4,-2.25);
    double dx = 0, dy = 0, peak = 0;
    ASSERT_TRUE(fhrs::Coregister(ref,mov,256,dx,dy,peak));
    EXPECT_NEAR(dx,-3.4,0.2);
    EXPECT_NEAR(dy,2.25,0.2);
    EXPECT_GT(peak,0.2);
    //(a large shift: found at the coarse level)
    Grid far2 = fhrs::Shifted(ref,-21.0,13.0);
    ASSERT_TRUE(fhrs::Coregister(ref,far2,256,dx,dy,peak));
    EXPECT_NEAR(dx,21.0,0.3);
    EXPECT_NEAR(dy,-13.0,0.3);
}

TEST(RemoteSensing, TimeSeries)
{
    double d = 0;
    ASSERT_TRUE(fhrs::DateOf("S2A_MSIL2A_20240315T103021_x.tif",d));
    EXPECT_NEAR(d,19797.0,1e-9);   //(2024-03-15)
    ASSERT_TRUE(fhrs::DateOf("ndvi_2024-03-15.tif",d)); EXPECT_NEAR(d,19797.0,1e-9);
    ASSERT_TRUE(fhrs::DateOf("LC08_2024075.tif",d)); EXPECT_NEAR(d,19797.0,1e-9);
    EXPECT_FALSE(fhrs::DateOf("dem.tif",d));
    EXPECT_EQ(fhrs::MonthOf(19797.0),3);
    //a value that rises 2 per year, with one cloudy date (masked) and a jump at the last date
    std::vector<Grid> g;
    std::vector<double> t;
    for(int k = 0; k < 8; k++)
    {
        double day = 19000.0 + k * 365.25 / 2;
        t.push_back(day);
        g.push_back(G(3,3,[&](int, int){ return (float)(2.0 * (day - 19000.0) / 365.25 + (k == 3? 50.0 : 0.0)); }));
    }
    std::vector<Grid> mk(8,G(3,3,[](int, int){ return 0.0f; }));
    mk[3] = G(3,3,[](int, int){ return 1.0f; });
    fhrs::SeriesSpec s;
    std::vector<Grid> out;
    std::string err;
    s.method = "trend";
    ASSERT_TRUE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),fhfilt::Ptrs(mk),t,s,out,err)) << err;
    EXPECT_NEAR(out[0].At(1,1),2.0,1e-4);
    EXPECT_LT(out[1].At(1,1),0.01);
    s.method = "median";
    ASSERT_TRUE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),fhfilt::Ptrs(mk),t,s,out,err));
    EXPECT_NEAR(out[0].At(0,0),4.0,1e-4);   //(of 0,1,2,4,5,6,7 years times 2 / 2... the median of 0,1,2,4,5,6,7)
    s.method = "count";
    ASSERT_TRUE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),fhfilt::Ptrs(mk),t,s,out,err));
    EXPECT_EQ(out[0].At(0,0),7.0f);
    s.method = "month_mean";
    ASSERT_TRUE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),{},t,s,out,err));
    EXPECT_EQ(out.size(),12u);
    s.method = "anomaly";
    g.back() = G(3,3,[](int, int){ return 100.0f; });
    ASSERT_TRUE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),fhfilt::Ptrs(mk),t,s,out,err));
    EXPECT_GT(out[0].At(0,0),5.0);
    s.method = "nonsense";
    EXPECT_FALSE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),{},t,s,out,err));
}

TEST(RemoteSensing, TimeSeriesOfFilesStreamed)
{
    //files with dates in their names; the median composite streamed in blocks equals the one in memory
    std::string dir = FHTestDir("series_files");
    std::string files;
    std::vector<Grid> g;
    std::vector<double> t;
    for(int k = 0; k < 5; k++)
    {
        Grid x = G(70,90,[k](int r, int c){ return (float)(r * 0.5 + c * 0.25 + 3.0 * ((k * 7 + r + c) % 4)); });
        std::string f = dir + "/ndvi_2023-0" + std::to_string(k + 2) + "-10.tif";
        WriteBands(f,{x});
        files += (files.empty()? "" : ";") + f;
        g.push_back(x);
        double d = 0; fhrs::DateOf(f,d); t.push_back(d);
    }
    TRes r = Tool("TimeSeries",{{"files",files},{"method",std::string("median")},{"output",dir + "/median.tif"},{"block",16.0}});
    ASSERT_TRUE(r.ok);
    Grid s = ReadBand(dir + "/median.tif",1);
    fhrs::SeriesSpec sp;
    std::vector<Grid> out;
    std::string err;
    ASSERT_TRUE(fhrs::SeriesOfCells(fhfilt::Ptrs(g),{},t,sp,out,err));
    double mx = 0;
    for(size_t i = 0; i < s.N(); i++) mx = std::max(mx,(double)(std::fabs(s.v[i] - out[0].v[i])));
    EXPECT_LT(mx,1e-5);
    //spectral indices of a file of bands, streamed
    WriteBands(dir + "/rgbn.tif",{G(40,50,[](int, int){ return 0.05f; }),G(40,50,[](int, int){ return 0.08f; }),G(40,50,[](int, int){ return 0.06f; }),G(40,50,[](int r, int){ return 0.3f + 0.001f * r; })});
    TRes si = Tool("SpectralIndices",{{"file",dir + "/rgbn.tif"},{"sensor",std::string("planetscope")},{"indices",std::string("ndvi,ndwi")},{"output",dir + "/idx.tif"},{"block",16.0}});
    ASSERT_TRUE(si.ok);
    EXPECT_EQ(BandCount(dir + "/idx.tif"),2);
    std::string desc;
    Grid nd = ReadBand(dir + "/idx.tif",1,&desc);
    EXPECT_EQ(desc,"ndvi");
    EXPECT_NEAR(nd.At(10,3),(0.31 - 0.06) / 0.37,1e-4);
}

// --- terrain for hazards (fhhazardterrain.h) -----------------------------------------------------------------------------

namespace
{
int CountPits(const std::vector<float> & z, int R, int C)
{
    int n = 0;
    for(int r = 1; r < R - 1; r++) for(int c = 1; c < C - 1; c++)
    {
        float v = z[(size_t)(r) * C + c];
        bool lower = false;
        for(int a = -1; a <= 1; a++) for(int b = -1; b <= 1; b++) if((a || b) && z[(size_t)(r + a) * C + c + b] < v) lower = true;
        if(!lower) n++;
    }
    return n;
}
}

TEST(HazardTerrain, BreachingCutsThroughADam)
{
    //a valley falling to the east with a road embankment (2 m high, 2 cells wide) across it: a depression behind it
    int R = 41, C = 60;
    MapPtr dem = Make(R,C,[](int r, int c){ return (float)(50.0 - 0.1 * c + 0.05 * std::fabs(r - 20.0) + ((c == 30 || c == 31)? 2.0 : 0.0)); });
    fhhazterrain::BreachResult br;
    std::vector<float> z = fhhazterrain::Breach(dem.get(),0,0.0,true,0.001,br);
    EXPECT_GT(br.pits,0);
    EXPECT_GE(br.breached,1);
    EXPECT_EQ(CountPits(z,R,C),0);
    //(the cut goes through the dam at the bottom of the valley; the terrain beside it stays)
    EXPECT_LT(z[(size_t)(20) * C + 30],dem->data[20][29]);
    EXPECT_EQ(z[(size_t)(5) * C + 30],dem->data[5][30]);
    //much less changed than by filling (the depression behind the dam)
    int changed = 0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(std::fabs(z[(size_t)(r) * C + c] - dem->data[r][c]) > 1e-4) changed++;
    EXPECT_LT(changed,20);
    TRes t = Tool("BreachDepressions",{{"dem",dem.get()}});
    EXPECT_NE(t.ctx->result_text.find("breached"),std::string::npos);
    //(max_depth 0.5: the dam is 2 m, so the depression is filled instead)
    std::vector<float> zf = fhhazterrain::Breach(dem.get(),0,0.5,true,0.001,br);
    EXPECT_GE(br.filled,1);
    EXPECT_EQ(CountPits(zf,R,C),0);
    EXPECT_GE(zf[(size_t)(20) * C + 30],dem->data[20][30] - 1e-4);   //(the dam stays)
    EXPECT_GT(zf[(size_t)(20) * C + 29],dem->data[20][29] + 0.1);    //(the depression behind it is filled)
}

TEST(HazardTerrain, CulvertsUnderARoad)
{
    //a stream down a valley (to the east) and a road across it on an embankment of 3 m
    int R = 41, C = 80;
    MapPtr dem = Make(R,C,[](int r, int c){ return (float)(60.0 - 0.1 * c + 0.3 * std::fabs(r - 20.0) + ((c >= 39 && c <= 41)? 3.0 : 0.0)); });
    ShapeLayer * l = nullptr;
    std::unique_ptr<ShapeFile> roads(fhgis::NewLayer(dem->projectionstring(),{"name"},l));
    fhgis::AddLine(l,{fhgis::CenterOf(dem.get(),0,40),fhgis::CenterOf(dem.get(),R - 1,40)});
    TRes t = Tool("BurnCulverts",{{"dem",dem.get()},{"roads",roads.get()},{"threshold",30000.0},{"width",30.0}});
    ASSERT_TRUE(t.ok);
    EXPECT_EQ(Features(t.Shapes(1)),1);
    GeoMapf * b = t.Map(0);
    //(under the road the bed is between the beds above and below it)
    EXPECT_LT(b->data[20][40],dem->data[20][38]);
    EXPECT_GT(b->data[20][40],dem->data[20][42] - 0.01);
    EXPECT_EQ(b->data[5][40],dem->data[5][40]);
}

TEST(HazardTerrain, LandslideSusceptibility)
{
    //hills; landslides on steep slopes (above 20 degrees) in most places, rarely elsewhere
    int R = 90, C = 90;
    //(hills in the west, a plain in the east)
    MapPtr dem = Make(R,C,[](int r, int c){ double f = std::max(0.0,std::min(1.0,(60.0 - c) / 30.0)); return (float)(300.0 + f * (60.0 * std::sin(r * 0.11) * std::cos(c * 0.09) + 20.0 * std::sin(c * 0.23)) - 0.02 * c); });
    std::vector<double> sl = fhstream::SlopeOf(dem.get());
    std::mt19937 rng(4);
    std::uniform_real_distribution<double> u(0,1);
    MapPtr inv = Make(R,C,[&](int r, int c){ double s = sl[(size_t)(r) * C + c] * 180.0 / 3.14159265; return (float)(((s > 20.0 && u(rng) < 0.6) || u(rng) < 0.003)? 1.0 : 0.0); });
    MapPtr lith = Make(R,C,[](int r, int){ return (float)(r < 45? 1.0 : 2.0); });
    Register();
    GetDataCatalog().Set<GeoMapf>(lith->GetCopy(),"lith_test","");
    TRes t = Tool("LandslideSusceptibility",{{"dem",dem.get()},{"inventory",inv.get()},{"units",std::string("cells")},{"factors",std::string("lith_test")},{"model",std::string("forest")}});
    ASSERT_TRUE(t.ok);
    double auc = 0;
    size_t p = t.ctx->result_text.find("AUC ");
    ASSERT_NE(p,std::string::npos);
    auc = std::atof(t.ctx->result_text.c_str() + p + 4);
    EXPECT_GT(auc,0.8) << t.ctx->result_text;
    //(the steep cells are in the high classes; the factor of safety is low where it is steep)
    double hi = 0, n = 0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) if(sl[(size_t)(r) * C + c] * 180.0 / 3.14159265 > 25.0) { n++; if(t.Map(1)->data[r][c] >= 4) hi++; }
    EXPECT_GT(hi / n,0.7);
    ASSERT_TRUE(t.Map(3) != nullptr);
    //slope units as mapping units
    TRes s = Tool("LandslideSusceptibility",{{"dem",dem.get()},{"inventory",inv.get()},{"unit_area",20000.0},{"min_share",0.05}});
    ASSERT_TRUE(s.ok) << s.ctx->error;
    GetDataCatalog().Remove("lith_test");
}

// --- tables (fhtables.h) -------------------------------------------------------------------------------------------------

TEST(Tables, CsvSqlStatisticsAndSpreadsheets)
{
    if(!fhtable::HasSql()) GTEST_SKIP() << "GDAL is built without SQLite: no SQL on tables";
    std::string dir = FHTestDir("tables");
    {
        std::ofstream f(dir + "/gauges.csv");
        f << "name;depth;land\n\"A, north\";1.5;urban\nB;3.0;rural\nC;0.5;urban\nD;;rural\nE;2.0;urban\n";
    }
    FHTable * t = fhtable::Load(dir + "/gauges.csv","");
    ASSERT_TRUE(t != nullptr);
    EXPECT_EQ(fhtable::Rows(t),5);
    EXPECT_EQ(fhtable::Cols(t),3);
    EXPECT_EQ(fhtable::GetRN(0,"name",t),"A, north");
    EXPECT_NEAR(fhtable::NumRN(1,"depth",t),3.0,1e-12);
    EXPECT_TRUE(std::isnan(fhtable::NumRN(3,"depth",t)));
    //(editing: a cell, a column, a row)
    fhtable::IndexRN(3,"depth",t) = "4.0";
    EXPECT_NEAR(fhtable::NumRC(3,1,t),4.0,1e-12);
    fhtable::AddColumnS("checked","no",t);
    int r = fhtable::AddRowEmpty(t);
    fhtable::SetRNs(r,"name","F",t); fhtable::SetRNd(r,"depth",0.25,t); fhtable::SetRNs(r,"land","rural",t);
    EXPECT_EQ(fhtable::Rows(t),6);
    //statistics
    EXPECT_NEAR(fhtable::StatS("depth","mean",t),(1.5 + 3 + 0.5 + 4 + 2 + 0.25) / 6,1e-9);
    EXPECT_NEAR(fhtable::StatS("depth","median",t),1.75,1e-9);
    EXPECT_NEAR(fhtable::StatS("depth","max",t),4.0,1e-12);
    EXPECT_NEAR(fhtable::StatS("depth","count",t),6.0,1e-12);
    FHTable * d = fhtable::DescribeS(t);
    ASSERT_EQ(fhtable::Rows(d),1);
    EXPECT_EQ(fhtable::GetRN(0,"column",d),"depth");
    d->Release();
    FHTable * g = fhtable::GroupByS("land","depth","sum",t);
    ASSERT_EQ(fhtable::Rows(g),2);
    EXPECT_EQ(fhtable::GetRC(0,0,g),"urban");
    EXPECT_NEAR(fhtable::NumRC(0,1,g),4.0,1e-9);
    g->Release();
    //SQL: filter, calculate, query
    FHTable * f = fhtable::FilterS("depth > 1 AND land = 'urban'",t);
    ASSERT_TRUE(f != nullptr);
    EXPECT_EQ(fhtable::Rows(f),2);
    f->Release();
    fhtable::CalculateS("volume","depth * 100",t);
    EXPECT_NEAR(fhtable::NumRN(1,"volume",t),300.0,1e-9);
    FHTable * q = fhtable::SqlS("SELECT land, count(*) AS n, avg(depth) AS mean FROM t GROUP BY land ORDER BY land",t);
    ASSERT_TRUE(q != nullptr);
    EXPECT_EQ(fhtable::GetRN(0,"land",q),"rural");
    EXPECT_NEAR(fhtable::NumRN(0,"n",q),3.0,1e-12);
    q->Release();
    FHTable * s = fhtable::SortS("depth",false,t);
    EXPECT_EQ(fhtable::GetRN(0,"name",s),"D");
    s->Release();
    //saving and reading: CSV, Excel, OpenDocument
    for(std::string ext : {".csv",".xlsx",".ods"})
    {
        ASSERT_TRUE(fhtable::Save(*t,dir + "/out" + ext,"")) << ext;
        FHTable * b = fhtable::Load(dir + "/out" + ext,"");
        ASSERT_TRUE(b != nullptr) << ext;
        EXPECT_EQ(fhtable::Rows(b),6) << ext;
        EXPECT_EQ(fhtable::GetRN(0,"name",b),"A, north") << ext;
        EXPECT_NEAR(fhtable::NumRN(1,"depth",b),3.0,1e-9) << ext;
        b->Release();
    }
    //join with another table
    FHTable * o = new FHTable();
    o->cols = {"land","factor"};
    o->rows = {{"urban","0.9"},{"rural","0.4"}};
    FHTable * j = fhtable::JoinS(*o,"land","land",t);
    EXPECT_NEAR(fhtable::NumRN(1,"factor",j),0.4,1e-12);
    j->Release(); o->Release();
    EXPECT_NE(fhtable::ToText(3,t).find("more rows"),std::string::npos);
    t->Release();
}

TEST(Tables, AttributesOfShapes)
{
    if(!fhtable::HasSql()) GTEST_SKIP() << "GDAL is built without SQLite: no SQL on tables";
    ShapeLayer * l = nullptr;
    std::unique_ptr<ShapeFile> s(fhgis::NewLayer(FHTestWKT(),{"traffic"},l));
    for(int i = 0; i < 4; i++) { int f = fhgis::AddPoint(l,150000.0 + i * 10,449000.0); l->SetFeatureAttribute(f,"traffic",(double)(i * 100)); }
    FHTable * t = fhtable::AttributesOf(s.get());
    EXPECT_EQ(fhtable::Rows(t),4);
    EXPECT_NEAR(fhtable::NumRN(3,"traffic",t),300.0,1e-9);
    fhtable::CalculateS("busy","CASE WHEN traffic >= 200 THEN 'yes' ELSE 'no' END",t);
    ASSERT_TRUE(fhtable::SetAttributesOf(s.get(),*t));
    EXPECT_EQ(l->GetAttributeValue(l->GetAttributeIndex("busy"),2),"yes");
    EXPECT_EQ(l->GetAttributeValue(l->GetAttributeIndex("busy"),0),"no");
    t->Release();
}

// --- styles of vector layers (fhvectorstyle.h, fhsvgicons.h) -------------------------------------------------------------

// --- points (nanoflann), image patches (MiniDNN), 3D models (tinygltf) ------------------------------------------------

TEST(PointTools, ClustersNeighboursAndOutliers)
{
    ShapeLayer * l = nullptr;
    std::unique_ptr<ShapeFile> pts(fhgis::NewLayer(FHTestWKT(),{"v"},l));
    //two clusters of 20 points (within 5 m), and 5 points far from everything
    for(int k = 0; k < 2; k++) for(int i = 0; i < 20; i++)
    {
        double a = i * 0.7, r = 1.0 + 0.2 * i;
        int f = fhgis::AddPoint(l,150000.0 + 100.0 + 200.0 * k + r * std::cos(a),450000.0 - 100.0 + r * std::sin(a));
        l->SetFeatureAttribute(f,"v",(k == 0 && i == 3)? 100.0 : 10.0 + 0.1 * (i % 3));
    }
    for(int i = 0; i < 5; i++) { int f = fhgis::AddPoint(l,150000.0 + 500.0 + 100.0 * i,450000.0 - 500.0); l->SetFeatureAttribute(f,"v",10.0); }
    TRes c = Tool("PointClusters",{{"points",pts.get()},{"distance",10.0},{"min_points",4.0}});
    ASSERT_TRUE(c.ok);
    EXPECT_NE(c.ctx->result_text.find("2 clusters; 5 of 45"),std::string::npos) << c.ctx->result_text;
    EXPECT_EQ(Attr(c.Shapes(),"cluster",0),1.0);
    EXPECT_EQ(Attr(c.Shapes(),"cluster",25),2.0);
    EXPECT_EQ(Attr(c.Shapes(),"cluster",44),0.0);
    EXPECT_EQ(Attr(c.Shapes(),"cluster_size",0),20.0);
    //the outlier of the first cluster, and no other
    TRes o = Tool("SpatialOutliers",{{"points",pts.get()},{"attribute",std::string("v")},{"k",8.0},{"threshold",3.0}});
    ASSERT_TRUE(o.ok);
    EXPECT_EQ(Attr(o.Shapes(),"outlier",3),1.0);
    double n = 0;
    for(int i = 0; i < 45; i++) n += Attr(o.Shapes(),"outlier",i);
    EXPECT_EQ(n,1.0) << o.ctx->result_text;
    //a regular grid of points: nearest 10 m, regular (Clark-Evans above 1)
    std::unique_ptr<ShapeFile> grid(fhgis::NewLayer(FHTestWKT(),{},l));
    for(int r = 0; r < 10; r++) for(int k = 0; k < 10; k++) fhgis::AddPoint(l,150000.0 + 10.0 * k,450000.0 - 10.0 * r);
    TRes nn = Tool("NearestNeighbours",{{"points",grid.get()},{"k",4.0}});
    ASSERT_TRUE(nn.ok);
    for(int i = 0; i < 100; i++) EXPECT_NEAR(Attr(nn.Shapes(),"nn_dist",i),10.0,1e-6);
    EXPECT_NEAR(Attr(nn.Shapes(),"nn_mean",55),10.0,1e-6);
    EXPECT_NE(nn.ctx->result_text.find("regular"),std::string::npos) << nn.ctx->result_text;
    //the k-d tree: the nearest of many points as found by looking at all
    fhknn::Index ix;
    std::vector<double> xs, ys;
    std::mt19937 rng(3);
    std::uniform_real_distribution<double> U(0.0,1000.0);
    for(int i = 0; i < 5000; i++) { xs.push_back(U(rng)); ys.push_back(U(rng)); }
    ix.Build(xs,ys);
    std::vector<size_t> id;
    std::vector<double> d;
    for(int q = 0; q < 50; q++)
    {
        double x = U(rng), y = U(rng), best = 1e300;
        for(size_t i = 0; i < xs.size(); i++) best = std::min(best,std::hypot(xs[i] - x,ys[i] - y));
        ASSERT_EQ(ix.Nearest(x,y,3,id,d),3u);
        EXPECT_NEAR(d[0],best,1e-9);
        EXPECT_LE(d[0],d[1]);
    }
}

TEST(ImageCnn, ClassesFromTextureNotValues)
{
    //vertical stripes on the left, horizontal stripes on the right: the same values, only the patches differ
    int R = 60, C = 60;
    MapPtr img = Make(R,C,[&](int r, int c){ return c < 30? (float)((c % 4) < 2) : (float)((r % 4) < 2); });
    MapPtr train = Make(R,C,[&](int r, int c){ return r < 30 && c < 25? 1.0f : (r < 30 && c >= 35? 2.0f : 0.0f); });
    GetDataCatalog().Set<GeoMapf>(img->GetCopy(),"cnn_band","");
    TRes t = Tool("ClassifyCNN",{{"bands",std::string("cnn_band")},{"training",train.get()},{"patch",7.0},{"filters",4.0},{"hidden",16.0},{"epochs",12.0},{"rate",0.005}});
    GetDataCatalog().Remove("cnn_band");
    ASSERT_TRUE(t.ok);
    GeoMapf * cls = t.Map(0);
    double ok = 0, n = 0;
    for(int r = 35; r < R - 4; r++) for(int c = 4; c < C - 4; c++)
    {
        if(c > 24 && c < 35) continue;
        n++;
        ok += cls->data[r][c] == (c < 30? 1.0f : 2.0f);
    }
    EXPECT_GT(ok / n,0.95) << t.ctx->result_text;
    EXPECT_NE(t.ctx->result_text.find("accuracy"),std::string::npos);
}

TEST(Model3D, ExportAndImportAtItsPlace)
{
    int R = 40, C = 50;
    MapPtr dem = Make(R,C,[](int r, int c){ return (float)(100.0 + 0.5 * c); });
    MapPtr depth = Make(R,C,[](int r, int c){ return c >= 5 && c < 10? 1.5f : 0.0f; });
    MapPtr cover = Make(R,C,[](int r, int c){ return r >= 30 && c >= 40? 1.0f : 0.0f; });
    ShapeLayer * l = nullptr;
    std::unique_ptr<ShapeFile> bld(fhgis::NewLayer(FHTestWKT(),{"height"},l));
    //a building of 60 x 60 m, 20 m high, in the middle (x 150250-150310, y 449750-449810)
    fhgis::Poly q;
    q.outer = {{150250.0,449750.0},{150310.0,449750.0},{150310.0,449810.0},{150250.0,449810.0},{150250.0,449750.0}};
    int f = fhgis::AddPolygon(l,q);
    l->SetFeatureAttribute(f,"height",20.0);
    std::unique_ptr<ShapeFile> trees(fhgis::NewLayer(FHTestWKT(),{},l));
    for(int i = 0; i < 3; i++) fhgis::AddPoint(l,150050.0 + 30.0 * i,449650.0);
    std::string glb = (std::filesystem::temp_directory_path() / "fh_test_model.glb").string();
    std::string gltf = (std::filesystem::temp_directory_path() / "fh_test_model.gltf").string();
    TRes e = Tool("Export3DModel",{{"dem",dem.get()},{"file",glb},{"water",depth.get()},{"buildings",bld.get()},{"trees",trees.get()},{"tree_cover",cover.get()},{"tree_spacing",20.0}});
    ASSERT_TRUE(e.ok);
    EXPECT_NE(e.ctx->result_text.find("1 buildings"),std::string::npos) << e.ctx->result_text;
    EXPECT_NE(e.ctx->result_text.find("of water"),std::string::npos) << e.ctx->result_text;
    EXPECT_GT(std::filesystem::file_size(glb),10000u);
    //back onto the grid of the elevation: the roof 20 m above the lowest terrain under it, the terrain elsewhere
    TRes im = Tool("Import3DModel",{{"file",glb},{"reference",dem.get()}});
    ASSERT_TRUE(im.ok);
    GeoMapf * s = im.Map(0);
    int r, c;
    ASSERT_TRUE(fhgis::CellOf(s,150280.0,449780.0,r,c));
    EXPECT_NEAR(s->data[r][c],100.0 + 0.5 * 25 + 20.0,0.6);
    EXPECT_NEAR(s->data[5][20],dem->data[5][20],0.3);
    EXPECT_NEAR(s->data[20][7],dem->data[20][7] + 1.5,0.3);
    EXPECT_NEAR(im.Map(1)->data[5][20],dem->data[5][20],0.3);
    //text glTF with exaggeration: the place and the exaggeration in the file, read back the same
    TRes e2 = Tool("Export3DModel",{{"dem",dem.get()},{"file",gltf},{"exaggeration",3.0}});
    ASSERT_TRUE(e2.ok);
    std::string text;
    {
        //(closed before the file is removed: Windows can not remove an open file)
        std::ifstream in(gltf);
        text.assign((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    }
    EXPECT_NE(text.find("fasthazard"),std::string::npos);
    TRes im2 = Tool("Import3DModel",{{"file",gltf},{"cell_size",10.0}});
    ASSERT_TRUE(im2.ok);
    ASSERT_TRUE(fhgis::CellOf(im2.Map(0),150255.0,449755.0,r,c));
    EXPECT_NEAR(im2.Map(0)->data[r][c],100.0 + 0.5 * (fhgis::CenterOf(im2.Map(0),r,c).first - 150005.0) / 10.0,0.3);
    std::filesystem::remove(glb);
    std::filesystem::remove(gltf);
}

// the geometry of styles in exported figures: dashes, fill patterns in polygons with holes, fills, icons as paths
TEST(VectorStyle, FigureGeometry)
{
    using namespace fhvfig;
    //dashes of 10 on, 10 off along a line of 100: 5 dashes of 10
    std::vector<std::vector<Pt>> d = Dashes({Pt{0,0},Pt{60,0},Pt{100,0}},false,{10,10});
    ASSERT_EQ(d.size(),5u);
    for(const std::vector<Pt> & s : d)
    {
        float len = 0;
        for(size_t i = 1; i < s.size(); i++) len += std::hypot(s[i].x - s[i-1].x,s[i].y - s[i-1].y);
        EXPECT_NEAR(len,10.0f,1e-3f);
    }
    EXPECT_EQ(Dashes({Pt{0,0},Pt{100,0}},false,{}).size(),1u);
    //a square of 100 with a hole of 40: hatch lines of about area / spacing in length, none in the hole
    std::vector<fhvfig::Ring> sq = {{Pt{10,10},Pt{110,10},Pt{110,110},Pt{10,110}},{Pt{40,40},Pt{80,40},Pt{80,80},Pt{40,80}}};
    for(float angle : {0.0f,30.0f,90.0f})
    {
        Pattern h = PatternOf(sq,1,10.0f,angle);
        double len = 0;
        for(const auto & l : h.lines)
        {
            len += std::hypot(l.second.x - l.first.x,l.second.y - l.first.y);
            Pt m{0.5f * (l.first.x + l.second.x),0.5f * (l.first.y + l.second.y)};
            EXPECT_FALSE(m.x > 41 && m.x < 79 && m.y > 41 && m.y < 79) << "a line in the hole";
        }
        EXPECT_NEAR(len,8400.0 / 10.0,90.0) << angle;
    }
    Pattern cross = PatternOf(sq,2,10.0f,0.0f);
    EXPECT_GT(cross.lines.size(),PatternOf(sq,1,10.0f,0.0f).lines.size() * 3 / 2);
    Pattern dots = PatternOf(sq,3,10.0f,0.0f);
    EXPECT_NEAR((double)(dots.dots.size()),84.0,10.0);
    for(const Pt & p : dots.dots) EXPECT_FALSE(p.x > 40 && p.x < 80 && p.y > 40 && p.y < 80);
    //the fill: opaque in the polygon, empty in the hole and outside, the area as the sum of the coverage
    std::vector<uint8_t> px(120 * 120 * 4,0);
    float red[4] = {1.0f,0.0f,0.0f,1.0f};
    FillRings(px,120,120,0,0,sq,red);
    auto alpha = [&](int x, int y){ return (int)(px[((size_t)(y) * 120 + x) * 4 + 3]); };
    EXPECT_EQ(alpha(20,20),255);
    EXPECT_EQ(alpha(60,60),0);
    EXPECT_EQ(alpha(5,5),0);
    EXPECT_EQ(alpha(115,60),0);
    double area = 0;
    for(size_t i = 3; i < px.size(); i += 4) area += px[i] / 255.0;
    EXPECT_NEAR(area,8400.0,20.0);
    //an edge half way through a pixel: half covered
    std::vector<uint8_t> half(10 * 10 * 4,0);
    FillRings(half,10,10,0,0,{{Pt{0,0},Pt{5.5f,0},Pt{5.5f,10},Pt{0,10}}},red);
    EXPECT_NEAR(half[((size_t)(4) * 10 + 5) * 4 + 3],128,3);
    //icons as paths (for PDF and SVG): inside the square of their size, around 0, 0
    std::vector<FHIconShape> shapes;
    std::string err;
    ASSERT_TRUE(FHIconShapes("star",24.0f,"#ff0000",shapes,err)) << err;
    ASSERT_FALSE(shapes.empty());
    EXPECT_NEAR(shapes[0].fill[0],1.0f,1e-3f);
    for(const FHIconShape & s : shapes) for(const std::vector<float> & p : s.paths) for(float v : p) { EXPECT_GE(v,-12.01f); EXPECT_LE(v,12.01f); }
    EXPECT_FALSE(FHIconShapes("no_such_icon_file.svg",24.0f,"",shapes,err));
}

TEST(VectorStyle, TextColorsDashesAndIcons)
{
    MapLayerStyle st;
    std::string err;
    ASSERT_TRUE(fhvstyle::Apply(st,"line_color=#ff0000; line_width=3; line_dash=dashdot; fill_pattern=hatch; pattern_spacing=12; pattern_angle=45; outline_color=0,0,255; outline_dash=6,3; icon=tree; icon_size=24; transparency=0.25",err)) << err;
    EXPECT_NEAR(st.m_LineStyle.m_Color1.r,1.0,1e-6);
    EXPECT_NEAR(st.m_LineStyle.m_Color1.g,0.0,1e-6);
    EXPECT_EQ(st.m_LineStyle.m_Size,3.0f);
    EXPECT_EQ(st.m_LineStyle.m_Pattern.m_Pattern,(std::vector<int>{10,4,2,4}));
    EXPECT_EQ(st.m_FillStyle.m_PatternKind,1);
    EXPECT_EQ(st.m_FillStyle.m_LineSpacing,12.0f);
    EXPECT_TRUE(st.m_OwnOutline);
    EXPECT_NEAR(st.m_OutlineStyle.m_Color1.b,1.0,1e-6);
    EXPECT_EQ(st.m_OutlineStyle.m_Pattern.m_Pattern,(std::vector<int>{6,3}));
    EXPECT_EQ(st.m_PointIcon,"tree");
    EXPECT_NEAR(st.m_transparency,0.25,1e-9);
    EXPECT_EQ(fhvstyle::DashName({2,4}),"dot");
    EXPECT_FALSE(fhvstyle::Apply(st,"line_dash=wiggly; colour=red",err));
    EXPECT_NE(err.find("unknown colour"),std::string::npos);
    ASSERT_TRUE(fhvstyle::Apply(st,"icon=none; fill_pattern=solid",err));
    EXPECT_TRUE(st.m_PointIcon.empty());
    //icons: every built-in icon is drawn (pixels with color), with a color of its own or given
    for(const std::string & n : FHIconNames())
    {
        std::vector<unsigned char> px;
        ASSERT_TRUE(FHRasterizeIcon(n,32,"",px,err)) << n << ": " << err;
        size_t opaque = 0;
        for(size_t i = 3; i < px.size(); i += 4) if(px[i] > 128) opaque++;
        EXPECT_GT(opaque,32u * 32u / 8) << n;
    }
    std::vector<unsigned char> red, blue;
    ASSERT_TRUE(FHRasterizeIcon("circle",32,"#ff0000",red,err));
    ASSERT_TRUE(FHRasterizeIcon("circle",32,"#0000ff",blue,err));
    size_t c = (16 * 32 + 16) * 4;
    EXPECT_GT(red[c],200); EXPECT_LT(red[c + 2],50);
    EXPECT_GT(blue[c + 2],200);
    //(SVG text and a file)
    std::string svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 10 10'><rect x='0' y='0' width='10' height='10' fill='#00ff00'/></svg>";
    std::vector<unsigned char> g;
    ASSERT_TRUE(FHRasterizeIcon(svg,8,"",g,err));
    EXPECT_GT(g[(4 * 8 + 4) * 4 + 1],200);
    EXPECT_FALSE(FHRasterizeIcon("no_such_icon.svg",8,"",g,err));
}

// --- filters as kernels (GPU, or all cores without one), statistics of segments, cancelling --------------------------------

TEST(ImageFilters, KernelsGiveTheResultOfTheFilters)
{
    Grid clean = G(60,70,[](int r, int c){ return (float)(10.0 + 0.1 * r + ((c > 35)? 8.0 : 0.0)); });
    Grid nz = Noisy(clean,1.0,21);
    MapPtr m = Make(60,70,[&](int r, int c){ return nz.At(r,c); });
    auto diff = [](GeoMapf * a, GeoMapf * b, int border, double & mx, double & mean)
    {
        mx = 0; mean = 0; int n = 0;
        for(int r = border; r < a->nrRows() - border; r++) for(int c = border; c < a->nrCols() - border; c++) { double d = std::fabs(a->data[r][c] - b->data[r][c]); mx = std::max(mx,d); mean += d; n++; }
        mean /= std::max(1,n);
    };
    double mx, mean;
    TRes g0 = Tool("GaussianBlur",{{"map",m.get()},{"sigma",2.0}}), g1 = Tool("GaussianBlur",{{"map",m.get()},{"sigma",2.0},{"gpu",std::string("auto")}});
    diff(g0.Map(),g1.Map(),7,mx,mean);
    EXPECT_LT(mx,1e-3);
    TRes b0 = Tool("BoxFilter",{{"map",m.get()},{"radius",3.0}}), b1 = Tool("BoxFilter",{{"map",m.get()},{"radius",3.0},{"gpu",std::string("auto")}});
    diff(b0.Map(),b1.Map(),4,mx,mean);
    EXPECT_LT(mx,1e-3);
    TRes l0 = Tool("BilateralFilter",{{"map",m.get()},{"sigma_range",3.0}}), l1 = Tool("BilateralFilter",{{"map",m.get()},{"sigma_range",3.0},{"gpu",std::string("auto")}});
    diff(l0.Map(),l1.Map(),7,mx,mean);
    EXPECT_LT(mean,0.05);
    TRes a0 = Tool("AnisotropicDiffusion",{{"map",m.get()},{"kappa",3.0}}), a1 = Tool("AnisotropicDiffusion",{{"map",m.get()},{"kappa",3.0},{"gpu",std::string("auto")}});
    diff(a0.Map(),a1.Map(),2,mx,mean);
    EXPECT_LT(mean,0.1);
    //(the step stays)
    EXPECT_GT(a1.Map()->data[30][40] - a1.Map()->data[30][30],6.0);
}

TEST(ImageFilters, SegmentStatisticsAndCancelling)
{
    MapPtr seg = Make(20,20,[](int r, int c){ return (float)(1 + (r >= 10) * 2 + (c >= 10)); });
    MapPtr band = Make(20,20,[](int r, int c){ return (float)(10.0 * (1 + (r >= 10) * 2 + (c >= 10)) + 5.0 * ((r + c) % 2)); });
    Register();
    FHRegisterGISTools();   //(the polygons of the segments: Polygonize)
    GetDataCatalog().Set<GeoMapf>(band->GetCopy(),"seg_band","");
    TRes t = Tool("SegmentStatistics",{{"segments",seg.get()},{"bands",std::string("seg_band")},{"stats",std::string("mean,max")}});
    ASSERT_TRUE(t.ok);
    ShapeFile * s = t.Shapes();
    ASSERT_EQ(Features(s),4);
    ShapeLayer * l = s->GetLayer(0);
    for(int f = 0; f < 4; f++)
    {
        double id = Attr(s,"value",f);
        EXPECT_NEAR(Attr(s,"band1_mean",f),10.0 * id + 2.5,1e-6);
        EXPECT_NEAR(Attr(s,"band1_max",f),10.0 * id + 5.0,1e-6);
        EXPECT_NEAR(Attr(s,"area_m2",f),100 * 100.0,1e-6);
        EXPECT_GT(Attr(s,"contrast",f),0.0);
    }
    (void)(l);
    GetDataCatalog().Remove("seg_band");
    //a run that is cancelled stops and fails
    MapPtr m = Make(200,200,[](int r, int c){ return (float)(r + c); });
    ToolContext ctx;
    ctx.add_to_catalog = false;
    ctx.cancel = true;
    ctx.args.Set("map",std::any(m.get()));
    ctx.args.Set("iterations",std::any(10000.0));
    const ToolInfo * ti = GetToolRegistry().Find("AnisotropicDiffusion");
    ti->ApplyDefaults(ctx.args);
    EXPECT_FALSE(ti->Run(ctx));
    EXPECT_EQ(ctx.error,"Cancelled");
}

// --- benchmarks: the time of the main functions on larger maps (printed; the limits catch large slowdowns) -----------------

TEST(Benchmarks, MainFunctionsOnLargerMaps)
{
    auto time = [](const std::function<void()> & f) { auto t0 = std::chrono::steady_clock::now(); f(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    Grid big = fhfilt::AddNoise(G(1000,1000,[](int r, int c){ return (float)(100.0 + 20.0 * std::sin(r * 0.01) * std::cos(c * 0.013)); }),"gaussian",1.0,3);
    std::vector<std::pair<std::string,double>> t;
    t.push_back({"gaussian sigma 5, 1000 x 1000",time([&](){ fhfilt::Gaussian(big,5.0,5.0); })});
    t.push_back({"box radius 20, 1000 x 1000",time([&](){ fhfilt::BoxMean(big,20,20); })});
    t.push_back({"median radius 2, 1000 x 1000",time([&](){ fhfilt::Median(big,2); })});
    t.push_back({"bilateral sigma 3, 1000 x 1000",time([&](){ fhfilt::Bilateral(big,3.0,3.0); })});
    t.push_back({"dilate disk 15, 1000 x 1000",time([&](){ fhfilt::Morph(big,15,true,true); })});
    Grid mid = fhfilt::AddNoise(G(300,300,[](int r, int c){ return (float)(50.0 + ((r / 30 + c / 30) % 2) * 20.0); }),"gaussian",3.0,4);
    t.push_back({"non-local means 300 x 300",time([&](){ fhfilt::NonLocalMeans({&mid},0,3,10); })});
    MapPtr dem = Make(1000,1000,[&](int r, int c){ return big.At(r,c); });
    fhhazterrain::BreachResult br;
    t.push_back({"breaching 1000 x 1000",time([&](){ fhhazterrain::Breach(dem.get(),0,0.0,true,0.001,br); })});
    double total = 0;
    for(auto & x : t) { std::cout << "[benchmark] " << x.first << ": " << x.second << " s" << std::endl; total += x.second; EXPECT_LT(x.second,60.0) << x.first; }
    std::cout << "[benchmark] total " << total << " s" << std::endl;
}
