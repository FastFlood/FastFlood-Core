#ifndef FHRIVERTOOLS_H
#define FHRIVERTOOLS_H

/*
 * Tools for rivers and their cross sections:
 *  - cross sections of the terrain along rivers (lines across a river at a spacing, with the profile of the terrain),
 *  - an estimate of the bathymetry (the river bed below the water surface of an elevation model) from the discharge
 *    with the hydraulic geometry of FastFlood (width = a Q^b, depth = c Q^d, as -channel),
 *  - HEC-RAS geometry (.g01 and later, text): cross sections to a geometry file, and the reaches and cross sections of
 *    a geometry file to shapes.
 * Lengths are in meters; elevation models in longitude and latitude are handled with a local scale.
 */

#include <string>
#include <vector>
#include <cmath>
#include <fstream>
#include <sstream>
#include <algorithm>
#include "../common/registry/toolregistry.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/geocoordtransform.h"
#include "../geospatial/map/map.h"

namespace fhrivers
{

// a polyline in the coordinates of an elevation model, with the scale of these coordinates to meters
struct Poly
{
    int feature = -1;
    std::vector<LSMVector2> p;
    std::vector<std::pair<std::string,std::string>> attrs;
};

// meters per unit of x and y of a map (1 for projected maps; at the latitude of the map for longitude and latitude)
inline void MetersPerUnit(GeoMapf * m, double & kx, double & ky)
{
    kx = 1.0;
    ky = 1.0;
    GeoProjection p = GeoProjection::FromString(m->projectionstring());
    if(p.IsValid() && !p.IsProjected())
    {
        double lat = m->north() + 0.5 * m->cellSizeY() * m->nrRows();
        ky = 110540.0;
        kx = 111320.0 * std::cos(lat * 3.14159265358979323846/180.0);
    }
}

// the lines of shapes in the coordinates of a map
inline std::vector<Poly> Lines(ShapeFile * sf, GeoMapf * m)
{
    std::vector<Poly> out;
    if(sf == nullptr) return out;
    std::shared_ptr<GeoCoordTransformer> tr;
    GeoProjection from = sf->GetProjection(), to = GeoProjection::FromString(m->projectionstring());
    if(from.IsValid() && to.IsValid() && !from.IsEqualTo(to))
    {
        tr = GeoCoordTransformer::GetCoordTransformerSP(from,to);
    }
    for(int li = 0; li < sf->GetLayerCount(); li++)
    {
        ShapeLayer * sl = sf->GetLayer(li);
        if(sl == nullptr) continue;
        for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
        {
            Feature * f = sl->GetFeature(fi);
            if(f == nullptr) continue;
            std::vector<std::pair<std::string,std::string>> attrs;
            for(int a = 0; a < sl->GetNumberOfAttributes(); a++) attrs.push_back({sl->GetAttributeName(a),sl->GetAttributeValue(a,fi)});
            auto add = [&](LSMLine * l)
            {
                if(l == nullptr || l->GetVertexCount() < 2) return;
                Poly pl;
                pl.feature = fi;
                pl.attrs = attrs;
                for(int i = 0; i < l->GetVertexCount(); i++)
                {
                    LSMVector2 v = l->GetVertex(i);
                    if(tr) v = tr->Transform(v);
                    pl.p.push_back(v);
                }
                out.push_back(pl);
            };
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * s = f->GetShape(si);
                if(s == nullptr) continue;
                if(s->GetType() == FH_SHAPE_LINE) add(static_cast<LSMLine *>(s));
                else if(s->GetType() == FH_SHAPE_MULTILINE)
                {
                    LSMMultiLine * ml = static_cast<LSMMultiLine *>(s);
                    for(int k = 0; k < ml->GetLineCount(); k++) add(ml->GetLine(k));
                }
            }
        }
    }
    return out;
}

// the value of a map at a place (bilinear, NaN outside or missing)
inline double Sample(GeoMapf * m, double x, double y)
{
    double c = (x - m->west())/m->cellSizeX() - 0.5, r = (y - m->north())/m->cellSizeY() - 0.5;
    int c0 = (int)(std::floor(c)), r0 = (int)(std::floor(r));
    double fc = c - c0, fr = r - r0;
    double sum = 0.0, wsum = 0.0;
    for(int dr = 0; dr <= 1; dr++)
    {
        for(int dc = 0; dc <= 1; dc++)
        {
            int rr = r0 + dr, cc = c0 + dc;
            if(rr < 0 || cc < 0 || rr >= m->nrRows() || cc >= m->nrCols()) continue;
            float v = m->data[rr][cc];
            if(pcr::isMV(v) || !std::isfinite(v)) continue;
            double w = (dr? fr : 1.0 - fr) * (dc? fc : 1.0 - fc);
            sum += w * v;
            wsum += w;
        }
    }
    return wsum > 1e-9? sum/wsum : std::nan("");
}

inline double AttrNumber(const Poly & p, const std::string & name, double def)
{
    std::string l = name;
    std::transform(l.begin(),l.end(),l.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    for(const auto & kv : p.attrs)
    {
        std::string k = kv.first;
        std::transform(k.begin(),k.end(),k.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        if(k != l) continue;
        char * end = nullptr;
        double v = std::strtod(kv.second.c_str(),&end);
        if(end != kv.second.c_str() && std::isfinite(v)) return v;
    }
    return def;
}

// cross sections of a polyline: every spacing meters a line across it, half_width meters to both sides (left first,
// looking downstream: in the direction of the line)
struct Section
{
    int feature = -1;
    double station = 0.0;                      // meters along the line
    LSMVector2 a, b;                           // left and right end (map coordinates)
    std::vector<double> d, z;                  // distance from the left end (m), elevation
};

inline std::vector<Section> Sections(const Poly & pl, GeoMapf * dem, double spacing, double half_width, int samples)
{
    std::vector<Section> out;
    double kx, ky;
    MetersPerUnit(dem,kx,ky);
    //(the line in meters)
    std::vector<LSMVector2> q;
    for(const LSMVector2 & v : pl.p) q.push_back(LSMVector2((float)(v.x * kx),(float)(v.y * ky)));
    std::vector<double> cum(1,0.0);
    for(size_t i = 1; i < q.size(); i++) cum.push_back(cum.back() + std::hypot(q[i].x - q[i - 1].x,q[i].y - q[i - 1].y));
    double total = cum.back();
    if(total <= 0.0) return out;
    for(double s = std::min(spacing * 0.5,total * 0.5); s <= total; s += spacing)
    {
        size_t i = 1;
        while(i < cum.size() - 1 && cum[i] < s) i++;
        double seg = cum[i] - cum[i - 1];
        double f = seg > 0.0? (s - cum[i - 1])/seg : 0.0;
        double cx = q[i - 1].x + f * (q[i].x - q[i - 1].x), cy = q[i - 1].y + f * (q[i].y - q[i - 1].y);
        //the direction: smoothed over the neighbouring segments
        size_t i0 = i > 1? i - 2 : i - 1, i1 = std::min(q.size() - 1,i + 1);
        double dx = q[i1].x - q[i0].x, dy = q[i1].y - q[i0].y;
        double len = std::hypot(dx,dy);
        if(len <= 0.0) continue;
        dx /= len;
        dy /= len;
        //(left of the direction)
        double nx = -dy, ny = dx;
        Section sc;
        sc.feature = pl.feature;
        sc.station = s;
        sc.a = LSMVector2((float)((cx + nx * half_width)/kx),(float)((cy + ny * half_width)/ky));
        sc.b = LSMVector2((float)((cx - nx * half_width)/kx),(float)((cy - ny * half_width)/ky));
        for(int k = 0; k < samples; k++)
        {
            double t = samples > 1? (double)(k)/(double)(samples - 1) : 0.5;
            double px = sc.a.x + t * (sc.b.x - sc.a.x), py = sc.a.y + t * (sc.b.y - sc.a.y);
            double z = Sample(dem,px,py);
            if(!std::isfinite(z)) continue;
            sc.d.push_back(t * 2.0 * half_width);
            sc.z.push_back(z);
        }
        if(sc.z.size() >= 3) out.push_back(sc);
    }
    return out;
}

inline std::string ProfileText(const std::vector<double> & d, const std::vector<double> & z)
{
    std::ostringstream o;
    o.setf(std::ios::fixed);
    for(size_t i = 0; i < d.size(); i++)
    {
        o.precision(1);
        o << (i? ";" : "") << d[i] << ":";
        o.precision(2);
        o << z[i];
    }
    return o.str();
}

inline bool ParseProfile(const std::string & s, std::vector<double> & d, std::vector<double> & z)
{
    d.clear();
    z.clear();
    std::istringstream is(s);
    std::string item;
    while(std::getline(is,item,';'))
    {
        size_t p = item.find(':');
        if(p == std::string::npos) continue;
        d.push_back(std::strtod(item.substr(0,p).c_str(),nullptr));
        z.push_back(std::strtod(item.substr(p + 1).c_str(),nullptr));
    }
    return d.size() >= 2;
}

// the lowest point and the banks of a profile: the highest points on both sides of the lowest point, within the
// section (simple, for the bank stations of HEC-RAS)
inline void Banks(const std::vector<double> & z, size_t & low, size_t & left, size_t & right)
{
    low = 0;
    for(size_t i = 1; i < z.size(); i++) if(z[i] < z[low]) low = i;
    left = 0;
    right = z.size() - 1;
    //the first rise above the bed by a part of the relief, from the bed outwards
    double zmax = *std::max_element(z.begin(),z.end());
    double lim = z[low] + 0.5 * (zmax - z[low]);
    for(size_t i = low; i-- > 0;) if(z[i] >= lim) { left = i; break; }
    for(size_t i = low + 1; i < z.size(); i++) if(z[i] >= lim) { right = i; break; }
}

inline ShapeFile * SectionShapes(const std::vector<Section> & secs, GeoMapf * dem)
{
    ShapeFile * sf = new ShapeFile();
    sf->SetProjection(GeoProjection::FromString(dem->projectionstring()));
    ShapeLayer * l = new ShapeLayer();
    sf->AddLayer(l);
    l->AddAttribute("reach",ATTRIBUTE_TYPE_INT32);
    l->AddAttribute("station_m",ATTRIBUTE_TYPE_FLOAT64);
    l->AddAttribute("bed_m",ATTRIBUTE_TYPE_FLOAT64);
    l->AddAttribute("left_bank_m",ATTRIBUTE_TYPE_FLOAT64);
    l->AddAttribute("right_bank_m",ATTRIBUTE_TYPE_FLOAT64);
    l->AddAttribute("bank_width_m",ATTRIBUTE_TYPE_FLOAT64);
    l->AddAttribute("profile",ATTRIBUTE_TYPE_STRING);
    for(const Section & s : secs)
    {
        Feature * f = new Feature();
        LSMLine * line = new LSMLine();
        line->AddVertex(s.a.x,s.a.y);
        line->AddVertex(s.b.x,s.b.y);
        f->AddShape(line);
        int id = l->AddFeature(f);
        size_t low, lb, rb;
        Banks(s.z,low,lb,rb);
        l->SetFeatureAttribute(id,"reach",(int64_t)(s.feature + 1));
        l->SetFeatureAttribute(id,"station_m",s.station);
        l->SetFeatureAttribute(id,"bed_m",s.z[low]);
        l->SetFeatureAttribute(id,"left_bank_m",s.z[lb]);
        l->SetFeatureAttribute(id,"right_bank_m",s.z[rb]);
        l->SetFeatureAttribute(id,"bank_width_m",s.d[rb] - s.d[lb]);
        l->SetFeatureAttribute(id,"profile",ProfileText(s.d,s.z));
    }
    return sf;
}

// --- HEC-RAS geometry ------------------------------------------------------------------------------------------------

inline std::string F8(double v)
{
    char b[32];
    double a = std::fabs(v);
    std::snprintf(b,sizeof(b),a >= 1e5? "%8.0f" : (a >= 1e3? "%8.1f" : "%8.2f"),v);
    std::string s = b;
    return s.size() > 8? s.substr(0,8) : s;
}
inline std::string F16(double v)
{
    char b[48];
    std::snprintf(b,sizeof(b),"%16.6f",v);
    std::string s = b;
    return s.size() > 16? s.substr(0,16) : s;
}
inline std::string Pad(const std::string & s, size_t n)
{
    std::string r = s.substr(0,n);
    while(r.size() < n) r += ' ';
    return r;
}

// writes reaches (their center lines) and their cross sections as a HEC-RAS geometry file
inline bool WriteHecRas(const std::string & path, const std::vector<Poly> & reaches, const std::vector<Section> & secs, double manning_channel,
                        double manning_banks, GeoMapf * dem, std::string & err)
{
    std::ofstream f(path);
    if(!f.good())
    {
        err = "Could not write " + path;
        return false;
    }
    double kx, ky;
    MetersPerUnit(dem,kx,ky);
    f << "Geom Title=FastHazard cross sections\r\n";
    f << "Program Version=6.00\r\n";
    f << "Viewing Rectangle=" << dem->west() << " , " << dem->west() + dem->cellSizeX() * dem->nrCols() << " , " << dem->north() << " , " << dem->north() + dem->cellSizeY() * dem->nrRows() << "\r\n\r\n";
    for(const Poly & r : reaches)
    {
        std::vector<const Section *> rs;
        for(const Section & s : secs) if(s.feature == r.feature) rs.push_back(&s);
        if(rs.empty()) continue;
        std::string reach = "Reach " + std::to_string(r.feature + 1);
        f << "River Reach=" << Pad("River " + std::to_string(r.feature + 1),16) << "," << Pad(reach,16) << "\r\n";
        f << "Reach XY= " << r.p.size() << " \r\n";
        for(size_t i = 0; i < r.p.size(); i++)
        {
            f << F16(r.p[i].x) << F16(r.p[i].y);
            if(i % 2 == 1 || i + 1 == r.p.size()) f << "\r\n";
        }
        LSMVector2 mid = r.p[r.p.size()/2];
        f << "Rch Text X Y=" << mid.x << "," << mid.y << "\r\n";
        f << "Reverse River Text= 0 \r\n\r\n";
        //(river stations: the distance to the downstream end, the upstream section first)
        double total = rs.back()->station + (rs.size() > 1? rs.back()->station - rs[rs.size() - 2]->station : 0.0);
        for(size_t k = 0; k < rs.size(); k++)
        {
            const Section & s = *rs[k];
            double rm = total - s.station;
            double len = k + 1 < rs.size()? rs[k + 1]->station - s.station : 0.0;
            f << "Type RM Length L Ch R = 1 ," << Pad(F8(rm),8) << "," << len << "," << len << "," << len << "\r\n";
            f << "XS GIS Cut Line=2\r\n" << F16(s.a.x) << F16(s.a.y) << F16(s.b.x) << F16(s.b.y) << "\r\n";
            f << "Node Last Edited Time=\r\n";
            f << "#Sta/Elev= " << s.d.size() << " \r\n";
            for(size_t i = 0; i < s.d.size(); i++)
            {
                f << F8(s.d[i]) << F8(s.z[i]);
                if(i % 5 == 4 || i + 1 == s.d.size()) f << "\r\n";
            }
            size_t low, lb, rb;
            Banks(s.z,low,lb,rb);
            f << "#Mann= 3 , 0 , 0 \r\n";
            f << F8(s.d.front()) << F8(manning_banks) << F8(0.0) << F8(s.d[lb]) << F8(manning_channel) << F8(0.0) << F8(s.d[rb]) << F8(manning_banks) << F8(0.0) << "\r\n";
            f << "Bank Sta=" << s.d[lb] << "," << s.d[rb] << "\r\n";
            f << "XS Rating Curve= 0 ,0\r\n";
            f << "Exp/Cntr=0.3,0.1\r\n\r\n";
        }
    }
    (void)kx;
    (void)ky;
    return f.good();
}

// reads the reaches and cross sections of a HEC-RAS geometry file (sections without a GIS cut line are counted)
inline bool ReadHecRas(const std::string & path, ShapeFile * & reaches_out, ShapeFile * & sections_out, int & no_cutline, const GeoProjection & proj, std::string & err)
{
    std::ifstream f(path);
    if(!f.good())
    {
        err = "Could not read " + path;
        return false;
    }
    std::vector<std::string> lines;
    std::string ln;
    while(std::getline(f,ln))
    {
        if(!ln.empty() && ln.back() == '\r') ln.pop_back();
        lines.push_back(ln);
    }
    auto fixed = [](const std::string & s, size_t w)
    {
        std::vector<double> v;
        for(size_t i = 0; i + 1 <= s.size(); i += w)
        {
            std::string t = s.substr(i,std::min(w,s.size() - i));
            if(t.find_first_not_of(' ') == std::string::npos) continue;
            v.push_back(std::strtod(t.c_str(),nullptr));
        }
        return v;
    };
    auto count = [](const std::string & s){ size_t p = s.find('='); return p == std::string::npos? 0 : std::atoi(s.substr(p + 1).c_str()); };
    reaches_out = new ShapeFile();
    reaches_out->SetProjection(proj);
    ShapeLayer * rl = new ShapeLayer();
    reaches_out->AddLayer(rl);
    rl->AddAttribute("river",ATTRIBUTE_TYPE_STRING);
    rl->AddAttribute("reach",ATTRIBUTE_TYPE_STRING);
    sections_out = new ShapeFile();
    sections_out->SetProjection(proj);
    ShapeLayer * sl = new ShapeLayer();
    sections_out->AddLayer(sl);
    sl->AddAttribute("river",ATTRIBUTE_TYPE_STRING);
    sl->AddAttribute("reach",ATTRIBUTE_TYPE_STRING);
    sl->AddAttribute("station",ATTRIBUTE_TYPE_STRING);
    sl->AddAttribute("bed_m",ATTRIBUTE_TYPE_FLOAT64);
    sl->AddAttribute("left_bank_sta",ATTRIBUTE_TYPE_FLOAT64);
    sl->AddAttribute("right_bank_sta",ATTRIBUTE_TYPE_FLOAT64);
    sl->AddAttribute("profile",ATTRIBUTE_TYPE_STRING);
    std::string river, reach;
    no_cutline = 0;
    auto trim = [](std::string s){ while(!s.empty() && s.back() == ' ') s.pop_back(); while(!s.empty() && s[0] == ' ') s.erase(0,1); return s; };
    for(size_t i = 0; i < lines.size(); i++)
    {
        const std::string & L = lines[i];
        if(L.rfind("River Reach=",0) == 0)
        {
            std::string v = L.substr(12);
            size_t c = v.find(',');
            river = trim(v.substr(0,c));
            reach = c == std::string::npos? std::string() : trim(v.substr(c + 1));
        }else if(L.rfind("Reach XY=",0) == 0)
        {
            int n = count(L);
            std::vector<double> v;
            size_t j = i + 1;
            while((int)(v.size()) < 2 * n && j < lines.size())
            {
                std::vector<double> w = fixed(lines[j++],16);
                v.insert(v.end(),w.begin(),w.end());
            }
            LSMLine * line = new LSMLine();
            for(int k = 0; k + 1 < (int)(v.size()); k += 2) line->AddVertex(v[(size_t)(k)],v[(size_t)(k + 1)]);
            Feature * ft = new Feature();
            ft->AddShape(line);
            int id = rl->AddFeature(ft);
            rl->SetFeatureAttribute(id,"river",river);
            rl->SetFeatureAttribute(id,"reach",reach);
            i = j - 1;
        }else if(L.rfind("Type RM Length L Ch R",0) == 0)
        {
            //a cross section (type 1): its station, cut line, profile and banks, up to the next one
            std::string rest = L.substr(L.find('=') + 1);
            std::vector<std::string> parts;
            std::istringstream is(rest);
            std::string p;
            while(std::getline(is,p,',')) parts.push_back(trim(p));
            if(parts.empty() || std::atoi(parts[0].c_str()) != 1) continue;
            std::string station = parts.size() > 1? parts[1] : std::string();
            std::vector<double> cut, sta, elev;
            double lbs = std::nan(""), rbs = std::nan("");
            size_t j = i + 1;
            for(; j < lines.size() && lines[j].rfind("Type RM Length",0) != 0 && lines[j].rfind("River Reach=",0) != 0; j++)
            {
                const std::string & M = lines[j];
                if(M.rfind("XS GIS Cut Line=",0) == 0)
                {
                    int n = count(M);
                    size_t k = j + 1;
                    while((int)(cut.size()) < 2 * n && k < lines.size())
                    {
                        std::vector<double> w = fixed(lines[k++],16);
                        cut.insert(cut.end(),w.begin(),w.end());
                    }
                    j = k - 1;
                }else if(M.rfind("#Sta/Elev=",0) == 0)
                {
                    int n = count(M);
                    std::vector<double> v;
                    size_t k = j + 1;
                    while((int)(v.size()) < 2 * n && k < lines.size())
                    {
                        std::vector<double> w = fixed(lines[k++],8);
                        v.insert(v.end(),w.begin(),w.end());
                    }
                    for(size_t q = 0; q + 1 < v.size(); q += 2) { sta.push_back(v[q]); elev.push_back(v[q + 1]); }
                    j = k - 1;
                }else if(M.rfind("Bank Sta=",0) == 0)
                {
                    std::string b = M.substr(9);
                    size_t c = b.find(',');
                    lbs = std::strtod(b.substr(0,c).c_str(),nullptr);
                    if(c != std::string::npos) rbs = std::strtod(b.substr(c + 1).c_str(),nullptr);
                }
            }
            i = j - 1;
            if(cut.size() < 4)
            {
                no_cutline++;
                continue;
            }
            LSMLine * line = new LSMLine();
            for(size_t k = 0; k + 1 < cut.size(); k += 2) line->AddVertex(cut[k],cut[k + 1]);
            Feature * ft = new Feature();
            ft->AddShape(line);
            int id = sl->AddFeature(ft);
            sl->SetFeatureAttribute(id,"river",river);
            sl->SetFeatureAttribute(id,"reach",reach);
            sl->SetFeatureAttribute(id,"station",station);
            double bed = elev.empty()? std::nan("") : *std::min_element(elev.begin(),elev.end());
            sl->SetFeatureAttribute(id,"bed_m",bed);
            sl->SetFeatureAttribute(id,"left_bank_sta",lbs);
            sl->SetFeatureAttribute(id,"right_bank_sta",rbs);
            sl->SetFeatureAttribute(id,"profile",ProfileText(sta,elev));
        }
    }
    if(rl->GetFeatureCount() == 0 && sl->GetFeatureCount() == 0)
    {
        err = "No reaches or cross sections with coordinates in " + path;
        return false;
    }
    return true;
}

} // namespace fhrivers

// (defined in fhrivertools.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterRiverTools();

#endif // FHRIVERTOOLS_H
