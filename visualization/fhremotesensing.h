#ifndef FHREMOTESENSING_H
#define FHREMOTESENSING_H
/*
 * Remote sensing of hazards on maps (no outside libraries):
 *  - spectral indices from the bands of a sensor (Sentinel-2, Landsat, PlanetScope, RGB): NDVI, NDWI, MNDWI, NBR, NDBI,
 *    SAVI, EVI, NDMI, NDSI, GNDVI, NDRE, MSAVI, BSI, AWEI; reflectance scale and offset per sensor
 *  - cloud and shadow masks: the scene classification of Sentinel-2 (SCL), the QA_PIXEL bits of Landsat collection 2,
 *    or spectral tests; with a buffer
 *  - change detection: differences of two dates with a threshold (Otsu), change vector analysis (magnitude and
 *    direction), the flood extent from water before and after (a water index, or SAR backscatter: low is water)
 *  - co-registration: the shift between two images by phase correlation (FFT, sub-cell), coarse to fine, and the shifted
 *    image
 *  - time series of dated rasters: composites (median, mean, maximum, minimum, the date of the maximum), trends (Theil-Sen
 *    slope per year, Mann-Kendall test), anomalies (z-scores of a date against a reference period), climatologies per
 *    month; dates from the file names or given; streamed in blocks so the series can be of any size
 */
#include <vector>
#include <string>
#include <map>
#include <set>
#include <cmath>
#include <complex>
#include <algorithm>
#include <numeric>
#include <regex>
#include <ctime>
#include "fhimagefilters.h"
#include "fhstream.h"

namespace fhrs
{

using fhfilt::Grid;
using fhfilt::NaNf;
const double PI = 3.14159265358979323846;

// --- sensors and spectral indices ------------------------------------------------------------------------------------

// the position (1 is the first) of the bands of a sensor in a stack of its bands, and the reflectance scale and offset of
// its usual surface reflectance products (reflectance = scale * value + offset)
struct Sensor
{
    std::map<std::string,int> band;
    double scale = 1.0, offset = 0.0;
};

inline std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }

inline bool SensorOf(const std::string & name, Sensor & s, std::string & err)
{
    std::string n = Lower(name);
    s = Sensor();
    if(n == "sentinel2" || n == "sentinel-2" || n == "s2" || n == "sentinel2_l2a")
    {
        //(L2A: 12 bands B1 B2 B3 B4 B5 B6 B7 B8 B8A B9 B11 B12; reflectance = value / 10000 - 0.1 since baseline 04.00)
        s.band = {{"coastal",1},{"blue",2},{"green",3},{"red",4},{"re1",5},{"re2",6},{"re3",7},{"nir",8},{"nir2",9},{"wv",10},{"swir1",11},{"swir2",12}};
        s.scale = 0.0001; s.offset = -0.1;
    }else if(n == "sentinel2_l1c")
    {
        s.band = {{"coastal",1},{"blue",2},{"green",3},{"red",4},{"re1",5},{"re2",6},{"re3",7},{"nir",8},{"nir2",9},{"wv",10},{"cirrus",11},{"swir1",12},{"swir2",13}};
        s.scale = 0.0001; s.offset = -0.1;
    }else if(n == "landsat8" || n == "landsat9" || n == "landsat")
    {
        //(OLI collection 2 level 2: SR_B1..SR_B7; reflectance = 0.0000275 value - 0.2)
        s.band = {{"coastal",1},{"blue",2},{"green",3},{"red",4},{"nir",5},{"swir1",6},{"swir2",7}};
        s.scale = 0.0000275; s.offset = -0.2;
    }else if(n == "landsat5" || n == "landsat7" || n == "landsat4")
    {
        //(TM/ETM+ collection 2 level 2 without the thermal band: SR_B1 B2 B3 B4 B5 B7)
        s.band = {{"blue",1},{"green",2},{"red",3},{"nir",4},{"swir1",5},{"swir2",6}};
        s.scale = 0.0000275; s.offset = -0.2;
    }else if(n == "planetscope" || n == "rgbn" || n == "bgrn")
    {
        s.band = {{"blue",1},{"green",2},{"red",3},{"nir",4}};
        s.scale = 0.0001; s.offset = 0.0;
    }else if(n == "rgb")
    {
        s.band = {{"red",1},{"green",2},{"blue",3}};
        s.scale = 1.0 / 255.0; s.offset = 0.0;
    }else if(n == "reflectance" || n == "custom")
    {
        s.band = {};
    }else
    {
        err = "Unknown sensor " + name + " (sentinel2, sentinel2_l1c, landsat8, landsat9, landsat7, landsat5, planetscope, rgb, custom)";
        return false;
    }
    return true;
}

// band=position pairs that replace those of the sensor ("red=3, nir=4"), and scale= and offset=
inline bool ApplyBandText(const std::string & text, Sensor & s, std::string & err)
{
    for(const std::string & part : fhstream::Split(text,','))
    {
        size_t eq = part.find('=');
        if(eq == std::string::npos) { err = "bands are name=position, for example red=3, nir=4"; return false; }
        std::string k = Lower(fhstream::Trim(part.substr(0,eq)));
        double v = std::atof(part.substr(eq + 1).c_str());
        if(k == "scale") s.scale = v;
        else if(k == "offset") s.offset = v;
        else s.band[k] = (int)(v);
    }
    return true;
}

struct IndexInfo { const char * name; std::vector<const char *> needs; const char * what; };
inline const std::vector<IndexInfo> & Indices()
{
    static std::vector<IndexInfo> v = {
        {"ndvi",{"nir","red"},"vegetation: (nir - red) / (nir + red)"},
        {"ndwi",{"green","nir"},"open water (McFeeters): (green - nir) / (green + nir)"},
        {"mndwi",{"green","swir1"},"open water, also in towns (Xu): (green - swir1) / (green + swir1)"},
        {"nbr",{"nir","swir2"},"burned areas: (nir - swir2) / (nir + swir2); dNBR = NBR before - NBR after"},
        {"ndbi",{"swir1","nir"},"built-up: (swir1 - nir) / (swir1 + nir)"},
        {"savi",{"nir","red"},"vegetation on bright soil: 1.5 (nir - red) / (nir + red + 0.5)"},
        {"evi",{"nir","red","blue"},"vegetation, dense canopies: 2.5 (nir - red) / (nir + 6 red - 7.5 blue + 1)"},
        {"ndmi",{"nir","swir1"},"moisture of vegetation: (nir - swir1) / (nir + swir1)"},
        {"ndsi",{"green","swir1"},"snow: (green - swir1) / (green + swir1)"},
        {"gndvi",{"nir","green"},"chlorophyll: (nir - green) / (nir + green)"},
        {"ndre",{"nir","re1"},"chlorophyll with the red edge: (nir - re1) / (nir + re1)"},
        {"msavi",{"nir","red"},"vegetation, soil adjusted without a parameter: (2 nir + 1 - sqrt((2 nir + 1)^2 - 8 (nir - red))) / 2"},
        {"bsi",{"swir1","red","nir","blue"},"bare soil: ((swir1 + red) - (nir + blue)) / ((swir1 + red) + (nir + blue))"},
        {"awei",{"green","nir","swir1","swir2"},"water without shadows (Feyisa, nsh): 4 (green - swir1) - (0.25 nir + 2.75 swir2)"},
        {"awei_sh",{"blue","green","nir","swir1","swir2"},"water with shadows (Feyisa, sh): blue + 2.5 green - 1.5 (nir + swir1) - 0.25 swir2"},
    };
    return v;
}

// a spectral index from reflectances (missing when a band is missing or the index is not defined)
inline float IndexValue(const std::string & idx, const std::map<std::string,float> & b)
{
    auto g = [&](const char * k) { auto it = b.find(k); return it == b.end()? NaNf : it->second; };
    auto nd = [](float a, float c) { float s = a + c; return std::fabs(s) < 1e-12f? NaNf : (a - c) / s; };
    float nir = g("nir"), red = g("red"), green = g("green"), blue = g("blue"), swir1 = g("swir1"), swir2 = g("swir2"), re1 = g("re1");
    if(idx == "ndvi") return nd(nir,red);
    if(idx == "ndwi") return nd(green,nir);
    if(idx == "mndwi" || idx == "ndsi") return nd(green,swir1);
    if(idx == "nbr") return nd(nir,swir2);
    if(idx == "ndbi") return nd(swir1,nir);
    if(idx == "ndmi") return nd(nir,swir1);
    if(idx == "gndvi") return nd(nir,green);
    if(idx == "ndre") return nd(nir,re1);
    if(idx == "savi") { float d = nir + red + 0.5f; return std::fabs(d) < 1e-12f? NaNf : 1.5f * (nir - red) / d; }
    if(idx == "evi") { float d = nir + 6.0f * red - 7.5f * blue + 1.0f; return std::fabs(d) < 1e-6f? NaNf : 2.5f * (nir - red) / d; }
    if(idx == "msavi") { float q = (2 * nir + 1) * (2 * nir + 1) - 8 * (nir - red); return q < 0? NaNf : (2 * nir + 1 - std::sqrt(q)) / 2; }
    if(idx == "bsi") return nd(swir1 + red,nir + blue);
    if(idx == "awei") return 4.0f * (green - swir1) - (0.25f * nir + 2.75f * swir2);
    if(idx == "awei_sh") return blue + 2.5f * green - 1.5f * (nir + swir1) - 0.25f * swir2;
    return NaNf;
}

// the indices of grids of a stack (positions as in the sensor); scale: 0 = of the sensor when the values look like
// digital numbers (above 1.5), else 1
inline bool ComputeIndices(const std::vector<const Grid *> & bands, const Sensor & s, const std::vector<std::string> & which, std::vector<Grid> & out, std::string & err)
{
    std::set<std::string> known;
    for(const IndexInfo & i : Indices()) known.insert(i.name);
    std::set<std::string> need;
    for(const std::string & w : which)
    {
        if(!known.count(w)) { err = "Unknown index " + w; return false; }
        for(const IndexInfo & i : Indices()) if(w == i.name) for(const char * n : i.needs) need.insert(n);
    }
    std::map<std::string,const Grid *> g;
    for(const std::string & n : need)
    {
        auto it = s.band.find(n);
        if(it == s.band.end()) { err = "The index needs the " + n + " band: give its position, for example bands=" + n + "=4"; return false; }
        if(it->second < 1 || it->second > (int)(bands.size())) { err = "The " + n + " band is band " + std::to_string(it->second) + ", but there are " + std::to_string(bands.size()) + " bands"; return false; }
        g[n] = bands[(size_t)(it->second - 1)];
    }
    //(digital numbers or reflectance: from the values)
    double mx = 0;
    for(auto & kv : g) for(size_t i = 0; i < kv.second->N(); i += 97) if(!std::isnan(kv.second->v[i])) mx = std::max(mx,(double)(kv.second->v[i]));
    bool dn = mx > 1.5;
    double sc = dn? s.scale : 1.0, of = dn? s.offset : 0.0;
    size_t N = bands[0]->N();
    out.assign(which.size(),Grid(bands[0]->w,bands[0]->h,NaNf));
    fhfilt::Rows(bands[0]->h,[&](int r)
    {
        std::map<std::string,float> b;
        for(int c = 0; c < bands[0]->w; c++)
        {
            size_t i = (size_t)(r) * bands[0]->w + c;
            bool ok = true;
            for(auto & kv : g) { float v = kv.second->v[i]; if(std::isnan(v)) { ok = false; break; } b[kv.first] = (float)(sc * v + of); }
            if(!ok) continue;
            for(size_t k = 0; k < which.size(); k++) out[k].v[i] = IndexValue(which[k],b);
        }
    });
    (void)(N);
    return true;
}

// --- cloud and shadow masks ------------------------------------------------------------------------------------------

// 1 where a cell is cloud, cloud shadow or cirrus (and snow with snow=true), 0 where it is clear, missing where the
// classification is missing; kind: scl (Sentinel-2 scene classification), qa (Landsat collection 2 QA_PIXEL bits)
inline Grid CloudMaskOf(const Grid & qa, const std::string & kind, bool snow, bool shadow, bool cirrus)
{
    Grid m(qa.w,qa.h,NaNf);
    for(size_t i = 0; i < qa.N(); i++)
    {
        float v = qa.v[i];
        if(std::isnan(v)) continue;
        int q = (int)(std::lround(v));
        bool bad = false;
        if(kind == "scl")
        {
            //(0 no data, 1 saturated, 2 dark, 3 cloud shadow, 4 vegetation, 5 bare, 6 water, 7 unclassified, 8 cloud medium,
            // 9 cloud high, 10 thin cirrus, 11 snow)
            if(q == 0) continue;
            bad = q == 1 || q == 8 || q == 9 || (shadow && q == 3) || (cirrus && q == 10) || (snow && q == 11);
        }else
        {
            //(bit 0 fill, 1 dilated cloud, 2 cirrus, 3 cloud, 4 cloud shadow, 5 snow)
            if(q & 1) continue;
            bad = (q & (1 << 3)) || (q & (1 << 1)) || (cirrus && (q & (1 << 2))) || (shadow && (q & (1 << 4))) || (snow && (q & (1 << 5)));
        }
        m.v[i] = bad? 1.0f : 0.0f;
    }
    return m;
}

// clouds and shadows from reflectances (when there is no classification): bright and white (blue > thr, a flat
// visible spectrum, not snow by NDSI) is cloud; dark in the near and short-wave infrared and not water is shadow
inline Grid CloudMaskSpectral(const Grid & blue, const Grid & green, const Grid & red, const Grid & nir, const Grid * swir1, double thr)
{
    Grid m(blue.w,blue.h,NaNf);
    for(size_t i = 0; i < blue.N(); i++)
    {
        float b = blue.v[i], g = green.v[i], r = red.v[i], n = nir.v[i];
        if(std::isnan(b) || std::isnan(g) || std::isnan(r) || std::isnan(n)) continue;
        float mean = (b + g + r) / 3.0f;
        float white = mean > 0? (std::fabs(b - mean) + std::fabs(g - mean) + std::fabs(r - mean)) / mean : 1.0f;
        bool cloud = b > thr && white < 0.7f;
        if(swir1 && !std::isnan(swir1->v[i]))
        {
            float s = swir1->v[i];
            float ndsi = (g + s) > 0? (g - s) / (g + s) : 0;
            if(ndsi > 0.4f) cloud = false;   //(snow)
        }
        float ndwi = (g + n) > 0? (g - n) / (g + n) : 0;
        bool dark = n < 0.08f && (swir1 == nullptr || std::isnan(swir1->v[i]) || swir1->v[i] < 0.06f) && ndwi < 0.0f;
        m.v[i] = (cloud || dark)? 1.0f : 0.0f;
    }
    return m;
}

// a mask grown by a radius (cells)
inline Grid GrowMask(const Grid & m, int radius)
{
    if(radius <= 0) return m;
    Grid z = m;
    for(float & v : z.v) if(std::isnan(v)) v = 0.0f;
    Grid d = fhfilt::Morph(z,radius,true,true);
    for(size_t i = 0; i < d.N(); i++) if(std::isnan(m.v[i])) d.v[i] = NaNf;
    return d;
}

// --- change detection ------------------------------------------------------------------------------------------------

// Otsu's threshold of the values of a grid (missing left out)
inline double OtsuOf(const Grid & g) { return fhfilt::Otsu(g); }

// change vector analysis of bands of two dates: magnitude (the length of the difference) and direction (degrees, of the
// first two bands: the angle of (d1, d2))
inline void ChangeVector(const std::vector<const Grid *> & before, const std::vector<const Grid *> & after, Grid & magnitude, Grid & direction)
{
    int w = before[0]->w, h = before[0]->h;
    magnitude = Grid(w,h,NaNf);
    direction = Grid(w,h,NaNf);
    size_t nb = std::min(before.size(),after.size());
    fhfilt::Rows(h,[&](int r)
    {
        for(int c = 0; c < w; c++)
        {
            size_t i = (size_t)(r) * w + c;
            double s = 0;
            bool ok = true;
            double d0 = 0, d1 = 0;
            for(size_t b = 0; b < nb; b++)
            {
                float x = before[b]->v[i], y = after[b]->v[i];
                if(std::isnan(x) || std::isnan(y)) { ok = false; break; }
                double d = (double)(y) - x;
                s += d * d;
                if(b == 0) d0 = d; else if(b == 1) d1 = d;
            }
            if(!ok) continue;
            magnitude.v[i] = (float)(std::sqrt(s));
            if(nb >= 2) { double a = std::atan2(d1,d0) * 180.0 / PI; direction.v[i] = (float)(a < 0? a + 360.0 : a); }
        }
    });
}

// --- co-registration: phase correlation ------------------------------------------------------------------------------

// in place FFT of length a power of two (inverse: scaled by 1/n)
inline void FFT(std::vector<std::complex<double>> & a, bool inverse)
{
    size_t n = a.size();
    for(size_t i = 1, j = 0; i < n; i++)
    {
        size_t bit = n >> 1;
        for(; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if(i < j) std::swap(a[i],a[j]);
    }
    for(size_t len = 2; len <= n; len <<= 1)
    {
        double ang = 2 * PI / (double)(len) * (inverse? 1 : -1);
        std::complex<double> wl(std::cos(ang),std::sin(ang));
        for(size_t i = 0; i < n; i += len)
        {
            std::complex<double> w(1);
            for(size_t j = 0; j < len / 2; j++)
            {
                std::complex<double> u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wl;
            }
        }
    }
    if(inverse) for(auto & x : a) x /= (double)(n);
}
inline void FFT2(std::vector<std::complex<double>> & a, int n, bool inverse)
{
    std::vector<std::complex<double>> line((size_t)(n));
    for(int r = 0; r < n; r++)
    {
        for(int c = 0; c < n; c++) line[(size_t)(c)] = a[(size_t)(r) * n + c];
        FFT(line,inverse);
        for(int c = 0; c < n; c++) a[(size_t)(r) * n + c] = line[(size_t)(c)];
    }
    for(int c = 0; c < n; c++)
    {
        for(int r = 0; r < n; r++) line[(size_t)(r)] = a[(size_t)(r) * n + c];
        FFT(line,inverse);
        for(int r = 0; r < n; r++) a[(size_t)(r) * n + c] = line[(size_t)(r)];
    }
}

// the shift (cells: dx to the east, dy to the south) that moves `moving` onto `reference`, by phase correlation of a
// square window of n cells (a power of two) around the centre, with a Hann window and a sub-cell peak (parabolas);
// peak: the height of the correlation peak (near 1: certain, near 0: no match)
inline bool PhaseCorrelation(const Grid & reference, const Grid & moving, int n, double & dx, double & dy, double & peak)
{
    int w = reference.w, h = reference.h;
    int r0 = std::max(0,h / 2 - n / 2), c0 = std::max(0,w / 2 - n / 2);
    auto window = [&](const Grid & g, std::vector<std::complex<double>> & a)
    {
        a.assign((size_t)(n) * n,0.0);
        double s = 0; size_t k = 0;
        for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
        {
            int rr = r0 + r, cc = c0 + c;
            if(rr >= h || cc >= w) continue;
            float v = g.At(rr,cc);
            if(!std::isnan(v)) { s += v; k++; }
        }
        double mean = k? s / k : 0.0;
        for(int r = 0; r < n; r++) for(int c = 0; c < n; c++)
        {
            int rr = r0 + r, cc = c0 + c;
            float v = (rr < h && cc < w)? g.At(rr,cc) : NaNf;
            double hw = (0.5 - 0.5 * std::cos(2 * PI * r / (n - 1))) * (0.5 - 0.5 * std::cos(2 * PI * c / (n - 1)));
            a[(size_t)(r) * n + c] = std::isnan(v)? 0.0 : (v - mean) * hw;
        }
    };
    std::vector<std::complex<double>> A, B;
    window(reference,A);
    window(moving,B);
    FFT2(A,n,false);
    FFT2(B,n,false);
    for(size_t i = 0; i < A.size(); i++)
    {
        std::complex<double> x = A[i] * std::conj(B[i]);
        double m = std::abs(x);
        A[i] = m > 1e-30? x / m : 0.0;
    }
    FFT2(A,n,true);
    int br = 0, bc = 0;
    double best = -1e300;
    for(int r = 0; r < n; r++) for(int c = 0; c < n; c++) { double v = A[(size_t)(r) * n + c].real(); if(v > best) { best = v; br = r; bc = c; } }
    auto at = [&](int r, int c) { r = ((r % n) + n) % n; c = ((c % n) + n) % n; return A[(size_t)(r) * n + c].real(); };
    auto sub = [](double a, double b, double c) { double d = a - 2 * b + c; return std::fabs(d) < 1e-12? 0.0 : 0.5 * (a - c) / d; };
    double fr = br + sub(at(br - 1,bc),at(br,bc),at(br + 1,bc));
    double fc = bc + sub(at(br,bc - 1),at(br,bc),at(br,bc + 1));
    if(fr > n / 2) fr -= n;
    if(fc > n / 2) fc -= n;
    dx = fc; dy = fr;
    peak = best;
    return best > 0;
}

// a grid shifted by (dx, dy) cells, bilinear (cells that come from outside are missing)
inline Grid Shifted(const Grid & g, double dx, double dy)
{
    Grid o(g.w,g.h,NaNf);
    fhfilt::Rows(g.h,[&](int r)
    {
        for(int c = 0; c < g.w; c++)
        {
            double x = c - dx, y = r - dy;
            int x0 = (int)(std::floor(x)), y0 = (int)(std::floor(y));
            double fx = x - x0, fy = y - y0;
            if(x0 < 0 || y0 < 0 || x0 + 1 >= g.w || y0 + 1 >= g.h)
            {
                int xr = (int)(std::lround(x)), yr = (int)(std::lround(y));
                if(xr >= 0 && yr >= 0 && xr < g.w && yr < g.h && std::fabs(x - xr) < 1e-6 && std::fabs(y - yr) < 1e-6) o.At(r,c) = g.At(yr,xr);
                continue;
            }
            float a = g.At(y0,x0), b = g.At(y0,x0 + 1), cc = g.At(y0 + 1,x0), d = g.At(y0 + 1,x0 + 1);
            if(std::isnan(a) || std::isnan(b) || std::isnan(cc) || std::isnan(d)) continue;
            o.At(r,c) = (float)((1 - fy) * ((1 - fx) * a + fx * b) + fy * ((1 - fx) * cc + fx * d));
        }
    });
    return o;
}

// the shift between two images: phase correlation at a coarse level for large shifts, refined at full resolution
inline bool Coregister(const Grid & reference, const Grid & moving, int window, double & dx, double & dy, double & peak)
{
    int n = 1;
    while(n * 2 <= std::min({window,reference.w,reference.h})) n *= 2;
    if(n < 16) return false;
    //(coarse: a quarter of the resolution, then the moving image shifted by that and refined)
    double cx = 0, cy = 0, cp = 0;
    if(std::min(reference.w,reference.h) >= 4 * 32)
    {
        auto down = [](const Grid & g)
        {
            Grid d(g.w / 4,g.h / 4,NaNf);
            for(int r = 0; r < d.h; r++) for(int c = 0; c < d.w; c++)
            {
                double s = 0; int k = 0;
                for(int a = 0; a < 4; a++) for(int b = 0; b < 4; b++) { float v = g.At(4 * r + a,4 * c + b); if(!std::isnan(v)) { s += v; k++; } }
                if(k) d.At(r,c) = (float)(s / k);
            }
            return d;
        };
        Grid rd = down(reference), md = down(moving);
        int nc = 1;
        while(nc * 2 <= std::min({window,rd.w,rd.h})) nc *= 2;
        if(nc >= 16 && PhaseCorrelation(rd,md,nc,cx,cy,cp)) { cx *= 4; cy *= 4; }
        else cx = cy = 0;
    }
    Grid m1 = (cx != 0 || cy != 0)? Shifted(moving,cx,cy) : moving;
    double fx = 0, fy = 0;
    if(!PhaseCorrelation(reference,m1,n,fx,fy,peak)) return false;
    dx = cx + fx; dy = cy + fy;
    //(the peak of the correlation is not exact between cells: the rest of the shift is measured again on the moved
    // image, a few times)
    for(int it = 0; it < 4; it++)
    {
        double rx = 0, ry = 0, p2 = 0;
        if(!PhaseCorrelation(reference,Shifted(moving,dx,dy),n,rx,ry,p2)) break;
        if(std::fabs(rx) > 1.0 || std::fabs(ry) > 1.0) break;
        dx += rx; dy += ry;
        peak = std::max(peak,p2);
        if(std::fabs(rx) < 0.01 && std::fabs(ry) < 0.01) break;
    }
    return true;
}

// --- time series -----------------------------------------------------------------------------------------------------

// a date (days since 1970) from a file name: YYYYMMDD, YYYY-MM-DD, YYYY_MM_DD, or YYYYDDD (day of the year) after a
// letter; false when there is none
inline bool DateOf(const std::string & name, double & days)
{
    std::string f = std::filesystem::path(name).filename().string();
    std::smatch m;
    auto mk = [&](int y, int mo, int d) -> bool
    {
        if(y < 1900 || y > 2200 || mo < 1 || mo > 12 || d < 1 || d > 31) return false;
        //(days since 1970 without the time zone: the civil date algorithm)
        int yy = y - (mo <= 2? 1 : 0);
        int era = (yy >= 0? yy : yy - 399) / 400;
        unsigned yoe = (unsigned)(yy - era * 400);
        unsigned doy = (153 * (mo + (mo > 2? -3 : 9)) + 2) / 5 + d - 1;
        unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        days = era * 146097.0 + (double)(doe) - 719468.0;
        return true;
    };
    if(std::regex_search(f,m,std::regex("((?:19|20|21)\\d\\d)[-_.]?(0[1-9]|1[0-2])[-_.]?(0[1-9]|[12]\\d|3[01])"))) return mk(std::stoi(m[1]),std::stoi(m[2]),std::stoi(m[3]));
    if(std::regex_search(f,m,std::regex("((?:19|20|21)\\d\\d)(\\d\\d\\d)(?!\\d)")))
    {
        int y = std::stoi(m[1]), doy = std::stoi(m[2]);
        if(doy < 1 || doy > 366 || !mk(y,1,1)) return false;
        days += doy - 1;
        return true;
    }
    return false;
}
// a date of text (YYYY-MM-DD) as days since 1970
inline bool DateText(const std::string & t, double & days) { return DateOf("d" + t,days); }
inline int MonthOf(double days)
{
    //(civil from days)
    long z = (long)(std::floor(days)) + 719468;
    long era = (z >= 0? z : z - 146096) / 146097;
    unsigned doe = (unsigned)(z - era * 146097);
    unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    unsigned mp = (5 * doy + 2) / 153;
    return (int)(mp < 10? mp + 3 : mp - 9);
}

// the statistics of a series per cell; t: the dates (days); method: median, mean, max, min, count, std, date_max,
// date_min, trend (Theil-Sen slope per year), trend_p (Mann-Kendall p value), anomaly (z-score of the last date, or of
// the date `at`, against the dates from..to), month_mean (12 bands: the mean per month); masks: 1 = not valid
struct SeriesSpec
{
    std::string method = "median";
    double at = NAN, from = NAN, to = NAN;
};

inline double NormalCdf(double z) { return 0.5 * std::erfc(-z / std::sqrt(2.0)); }

inline int SeriesOutputs(const std::string & method) { return method == "month_mean"? 12 : (method == "trend"? 2 : 1); }

inline bool SeriesOfCells(const std::vector<const Grid *> & series, const std::vector<const Grid *> & masks, const std::vector<double> & t, const SeriesSpec & s,
                          std::vector<Grid> & out, std::string & err)
{
    static const std::set<std::string> methods = {"median","mean","max","min","count","std","date_max","date_min","trend","trend_p","anomaly","month_mean"};
    if(!methods.count(s.method)) { err = "Unknown method " + s.method + " (median, mean, max, min, count, std, date_max, date_min, trend, trend_p, anomaly, month_mean)"; return false; }
    if(series.empty()) { err = "No maps"; return false; }
    if(t.size() != series.size()) { err = "A date for every map is needed"; return false; }
    int w = series[0]->w, h = series[0]->h;
    out.assign((size_t)(SeriesOutputs(s.method)),Grid(w,h,NaNf));
    size_t n = series.size();
    double at = s.at;
    if(s.method == "anomaly" && std::isnan(at)) at = *std::max_element(t.begin(),t.end());
    fhfilt::Rows(h,[&](int r)
    {
        std::vector<double> v, d;
        for(int c = 0; c < w; c++)
        {
            size_t i = (size_t)(r) * w + c;
            v.clear(); d.clear();
            for(size_t k = 0; k < n; k++)
            {
                float x = series[k]->v[i];
                if(std::isnan(x)) continue;
                if(k < masks.size() && masks[k] != nullptr) { float m = masks[k]->v[i]; if(!std::isnan(m) && m != 0.0f) continue; }
                v.push_back(x); d.push_back(t[k]);
            }
            const std::string & me = s.method;
            if(me == "count") { out[0].v[i] = (float)(v.size()); continue; }
            if(v.empty()) continue;
            if(me == "median") { std::vector<double> u = v; size_t m = u.size() / 2; std::nth_element(u.begin(),u.begin() + (long)(m),u.end()); double med = u[m]; if(u.size() % 2 == 0) { med = 0.5 * (med + *std::max_element(u.begin(),u.begin() + (long)(m))); } out[0].v[i] = (float)(med); }
            else if(me == "mean") out[0].v[i] = (float)(std::accumulate(v.begin(),v.end(),0.0) / v.size());
            else if(me == "max") out[0].v[i] = (float)(*std::max_element(v.begin(),v.end()));
            else if(me == "min") out[0].v[i] = (float)(*std::min_element(v.begin(),v.end()));
            else if(me == "std") { double m = std::accumulate(v.begin(),v.end(),0.0) / v.size(); double q = 0; for(double x : v) q += (x - m) * (x - m); out[0].v[i] = v.size() > 1? (float)(std::sqrt(q / (v.size() - 1))) : 0.0f; }
            else if(me == "date_max" || me == "date_min")
            {
                size_t b = 0;
                for(size_t k = 1; k < v.size(); k++) if(me == "date_max"? v[k] > v[b] : v[k] < v[b]) b = k;
                out[0].v[i] = (float)(d[b]);
            }else if(me == "trend" || me == "trend_p")
            {
                size_t m = v.size();
                if(m < 3) continue;
                //(Theil-Sen: the median of the pairwise slopes, per year; Mann-Kendall S with its normal approximation)
                std::vector<double> sl;
                sl.reserve(m * (m - 1) / 2);
                double S = 0;
                for(size_t a = 0; a < m; a++) for(size_t b = a + 1; b < m; b++)
                {
                    double dt = d[b] - d[a];
                    if(std::fabs(dt) > 1e-9) sl.push_back((v[b] - v[a]) / dt * 365.25);
                    double sg = (v[b] - v[a]) * (dt >= 0? 1 : -1);
                    S += sg > 0? 1 : (sg < 0? -1 : 0);
                }
                double var = m * (m - 1.0) * (2.0 * m + 5.0) / 18.0;
                double z = S > 0? (S - 1) / std::sqrt(var) : (S < 0? (S + 1) / std::sqrt(var) : 0.0);
                double p = 2.0 * (1.0 - NormalCdf(std::fabs(z)));
                if(me == "trend")
                {
                    if(sl.empty()) continue;
                    size_t k = sl.size() / 2;
                    std::nth_element(sl.begin(),sl.begin() + (long)(k),sl.end());
                    out[0].v[i] = (float)(sl[k]);
                    out[1].v[i] = (float)(p);
                }else out[0].v[i] = (float)(p);
            }else if(me == "anomaly")
            {
                double x = NAN, sm = 0, sq = 0;
                int k = 0;
                for(size_t a = 0; a < v.size(); a++)
                {
                    if(std::fabs(d[a] - at) < 0.5) x = v[a];
                    bool in = (std::isnan(s.from) || d[a] >= s.from) && (std::isnan(s.to) || d[a] <= s.to) && std::fabs(d[a] - at) >= 0.5;
                    if(in) { sm += v[a]; sq += v[a] * v[a]; k++; }
                }
                if(std::isnan(x) || k < 2) continue;
                double m = sm / k, sd = std::sqrt(std::max(0.0,(sq - k * m * m) / (k - 1)));
                out[0].v[i] = sd > 0? (float)((x - m) / sd) : 0.0f;
            }else if(me == "month_mean")
            {
                double sm[12] = {0}; int k[12] = {0};
                for(size_t a = 0; a < v.size(); a++) { int mo = MonthOf(d[a]) - 1; sm[mo] += v[a]; k[mo]++; }
                for(int mo = 0; mo < 12; mo++) if(k[mo]) out[(size_t)(mo)].v[i] = (float)(sm[mo] / k[mo]);
            }
        }
    });
    return true;
}

inline std::vector<std::string> SeriesNames(const std::string & method)
{
    if(method == "month_mean") return {"jan","feb","mar","apr","may","jun","jul","aug","sep","oct","nov","dec"};
    if(method == "trend") return {"slope_per_year","p_value"};
    return {method};
}

} // namespace fhrs


// --- the tools -------------------------------------------------------------------------------------------------------

namespace fhrs
{

// the bands of a tool: maps by name (bands=a,b,c), in the order of the sensor
inline std::vector<const GeoMapf *> NamedBands(ToolContext & ctx, const char * param, std::string & err)
{
    std::vector<const GeoMapf *> b = fhgis::MapsOfNames(ctx.args.GetText(param,""),err);
    for(const GeoMapf * m : b) if(m != nullptr && !fhgis::SameGrid(m,b[0])) { err = "The bands need the same rows and columns"; break; }
    return b;
}
using fhfilt::GridsOf;
using fhfilt::Ptrs;
inline std::vector<std::string> ListOf(const std::string & t)
{
    std::vector<std::string> v;
    for(std::string x : fhstream::Split(t,',')) { x = Lower(fhstream::Trim(x)); if(!x.empty()) v.push_back(x); }
    return v;
}
// files of a list (separated by ;) or of a folder with a pattern (*.tif), sorted
inline std::vector<std::string> FilesOf(const std::string & list, const std::string & folder, const std::string & pattern)
{
    std::vector<std::string> f = fhstream::Split(list,';');
    if(f.empty() && !folder.empty())
    {
        std::string pat = pattern.empty()? std::string("*.tif") : pattern;
        std::string re;
        for(char c : pat) { if(c == '*') re += ".*"; else if(c == '?') re += "."; else if(std::string(".+()[]{}^$|\\").find(c) != std::string::npos) { re += '\\'; re += c; } else re += c; }
        std::regex rx(re,std::regex::icase);
        std::error_code ec;
        for(auto & e : std::filesystem::directory_iterator(folder,ec)) if(e.is_regular_file() && std::regex_match(e.path().filename().string(),rx)) f.push_back(e.path().string());
        std::sort(f.begin(),f.end());
    }
    return f;
}
// the dates of files: given (YYYY-MM-DD separated by commas) or from the file names
inline bool DatesOf(const std::vector<std::string> & files, const std::string & given, std::vector<double> & t, std::string & err)
{
    t.clear();
    std::vector<std::string> g = fhstream::Split(given,',');
    if(!g.empty() && g.size() != files.size()) { err = std::to_string(g.size()) + " dates for " + std::to_string(files.size()) + " maps"; return false; }
    for(size_t i = 0; i < files.size(); i++)
    {
        double d = 0;
        bool ok = g.empty()? DateOf(files[i],d) : DateText(g[i],d);
        if(!ok) { err = "No date in " + (g.empty()? files[i] : g[i]) + " (YYYYMMDD or YYYY-MM-DD in the file name, or give dates=)"; return false; }
        t.push_back(d);
    }
    return true;
}
inline double OptDate(const std::string & s)
{
    double d = NAN;
    if(!fhstream::Trim(s).empty() && !DateText(fhstream::Trim(s),d)) return NAN;
    return d;
}

} // namespace fhrs

// (defined in fhremotesensing.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterRemoteSensingTools();

#endif // FHREMOTESENSING_H
