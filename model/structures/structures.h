#ifndef FH_STRUCTURES_H
#define FH_STRUCTURES_H

/*
 * Structures in the hazard models: levees, walls, buildings, bridges and imported 3D objects.
 *
 *  - geometry: every structure is a closed triangle mesh in a local metric frame (x east, y north, z elevation in m),
 *    its triangles grouped into named faces (the slopes of a levee, the walls and roof of a building, the piers and the
 *    deck of a bridge, the sides of the parts of an object), oriented outwards
 *  - in the models: what blocks the flow is given to the programs as barriers (a height above the ground along lines
 *    and over polygons, the -barriers option of FastFlood, FastSlide, FastWind and FastTsunami). A bridge blocks with
 *    its piers only (a short line across the deck for each, so a pier narrower than a cell still holds its cell); the
 *    deck is above the flow. Of an imported object only the parts standing on the ground block, so an imported bridge
 *    blocks with its piers too
 *  - loads, estimated from the results of a run (the water depth and velocity next to every face, or the wind at the
 *    height of every face):
 *      water: hydrostatic pressure rho g (eta - z) below the surface eta, and the hydrodynamic pressure
 *             0.5 rho Cd u_n^2 on the wetted faces that the flow runs against (FEMA P-55 2011, ASCE 7-22 5.4; Cd 2.0
 *             for walls, 1.2 round piers, 2.0 square piers); the pressure under a submerged deck lifts it. The impact
 *             of one floating object (FEMA P-55: 1000 lb, 0.03 s) is given per face as a point load, not added in
 *      wind:  q(z) = 0.5 rho_air V(z)^2 with the pressure coefficients of a closed building (EN 1991-1-4 7.2, simplified:
 *             +0.8 windward, -0.5 leeward, -0.7 sides and roof)
 *    per face the force vector, the largest and the mean pressure and the wetted area; for the structure the resultant,
 *    the sliding force (horizontal) and the overturning moment about its base. These are screening estimates for the
 *    design of the structure, not a structural analysis.
 */

#include <vector>
#include <string>
#include <array>
#include <functional>
#include <cmath>
#include <algorithm>
#include <map>
#include <numeric>

// (M_PI is not in standard C++: strict compilers, MinGW with -std=c++20, leave it out of <cmath>)
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace fhstruct
{

struct P3 { double x = 0, y = 0, z = 0; };
inline P3 operator+(P3 a, P3 b) { return {a.x + b.x,a.y + b.y,a.z + b.z}; }
inline P3 operator-(P3 a, P3 b) { return {a.x - b.x,a.y - b.y,a.z - b.z}; }
inline P3 operator*(P3 a, double s) { return {a.x * s,a.y * s,a.z * s}; }
inline P3 Cross(P3 a, P3 b) { return {a.y * b.z - a.z * b.y,a.z * b.x - a.x * b.z,a.x * b.y - a.y * b.x}; }
inline double Dot(P3 a, P3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline double Len(P3 a) { return std::sqrt(Dot(a,a)); }

struct Face
{
    std::string name;
    double cd = 2.0;          // drag coefficient for the water on it
};

struct Mesh
{
    std::vector<P3> v;
    std::vector<std::array<int,3>> t;
    std::vector<int> face;    // of every triangle
    std::vector<Face> faces;
    int AddFace(const std::string & n, double cd = 2.0) { faces.push_back({n,cd}); return (int)(faces.size()) - 1; }
    int V(P3 p) { v.push_back(p); return (int)(v.size()) - 1; }
    void Tri(int a, int b, int c, int f) { t.push_back({a,b,c}); face.push_back(f); }
    // a quad a b c d (counter-clockwise seen from outside)
    void Quad(P3 a, P3 b, P3 c, P3 d, int f) { int i = V(a), j = V(b), k = V(c), l = V(d); Tri(i,j,k,f); Tri(i,k,l,f); }
    double Area(int ti) const { const auto & q = t[(size_t)(ti)]; return 0.5 * Len(Cross(v[(size_t)(q[1])] - v[(size_t)(q[0])],v[(size_t)(q[2])] - v[(size_t)(q[0])])); }
    P3 Normal(int ti) const
    {
        const auto & q = t[(size_t)(ti)];
        P3 n = Cross(v[(size_t)(q[1])] - v[(size_t)(q[0])],v[(size_t)(q[2])] - v[(size_t)(q[0])]);
        double l = Len(n);
        return l > 0.0? n * (1.0 / l) : P3{0,0,1};
    }
    P3 Centroid(int ti) const { const auto & q = t[(size_t)(ti)]; return (v[(size_t)(q[0])] + v[(size_t)(q[1])] + v[(size_t)(q[2])]) * (1.0 / 3.0); }
    double MinZ() const { double z = 1e300; for(const P3 & p : v) z = std::min(z,p.z); return z; }
    void Append(const Mesh & o)
    {
        int nv = (int)(v.size()), nf = (int)(faces.size());
        v.insert(v.end(),o.v.begin(),o.v.end());
        for(size_t i = 0; i < o.t.size(); i++) { t.push_back({o.t[i][0] + nv,o.t[i][1] + nv,o.t[i][2] + nv}); face.push_back(o.face[i] + nf); }
        faces.insert(faces.end(),o.faces.begin(),o.faces.end());
    }
};

enum class Kind { Levee, Wall, Building, Bridge, Object };

inline const char * KindName(Kind k)
{
    switch(k)
    {
        case Kind::Levee: return "levee";
        case Kind::Wall: return "wall";
        case Kind::Building: return "building";
        case Kind::Bridge: return "bridge";
        default: return "object";
    }
}
inline Kind KindOf(const std::string & s)
{
    std::string l = s;
    for(char & c : l) c = (char)(std::tolower((unsigned char)(c)));
    if(l == "levee" || l == "dike" || l == "dyke" || l == "embankment") return Kind::Levee;
    if(l == "wall" || l == "floodwall" || l == "barrier") return Kind::Wall;
    if(l == "building" || l == "house") return Kind::Building;
    if(l == "bridge") return Kind::Bridge;
    return Kind::Object;
}

struct Structure
{
    std::string name;
    Kind kind = Kind::Wall;
    std::vector<std::pair<double,double>> pts;   // the line (levee, wall, bridge), the outline (building), the place (object)
    double height = 2.0;          // levee, wall: crest above the ground; building: height
    double width = 0.3;           // wall: thickness
    double crest = 3.0;           // levee: width of the crest
    double slope = 2.0;           // levee: horizontal over vertical of its sides
    double deck_bottom = 5.0;     // bridge: underside of the deck above the ground at its ends (their mean)
    double deck_thickness = 1.2;
    double deck_width = 8.0;
    double pier_spacing = 30.0;   // between piers (no piers: 0)
    double pier_size = 1.5;       // diameter (round) or side (square)
    bool pier_round = true;
    Mesh object;                  // an imported object: in the frame (x, y in m, z elevation), its faces as it gives them
};

using Ground = std::function<double(double, double)>;

namespace detail
{
inline std::string Compass(double nx, double ny)
{
    static const char * d[8] = {"east","north-east","north","north-west","west","south-west","south","south-east"};
    double a = std::atan2(ny,nx);
    int k = (int)(std::lround(a / (M_PI / 4.0)));
    return d[((k % 8) + 8) % 8];
}

// a box between two points of a line: from z0 to z1 at a and b, half width w (left: +, right: -)
inline void Box(Mesh & m, double ax, double ay, double bx, double by, double za0, double za1, double zb0, double zb1, double w,
                int f_left, int f_right, int f_top, int f_bottom, int f_enda, int f_endb)
{
    double dx = bx - ax, dy = by - ay, l = std::hypot(dx,dy);
    if(l <= 1e-9) return;
    double nx = -dy / l * w, ny = dx / l * w;    // to the left
    P3 al0{ax + nx,ay + ny,za0}, al1{ax + nx,ay + ny,za1}, ar0{ax - nx,ay - ny,za0}, ar1{ax - nx,ay - ny,za1};
    P3 bl0{bx + nx,by + ny,zb0}, bl1{bx + nx,by + ny,zb1}, br0{bx - nx,by - ny,zb0}, br1{bx - nx,by - ny,zb1};
    m.Quad(al0,al1,bl1,bl0,f_left);      // left side, normal to the left
    m.Quad(ar0,br0,br1,ar1,f_right);
    if(f_top >= 0) m.Quad(al1,ar1,br1,bl1,f_top);
    if(f_bottom >= 0) m.Quad(al0,bl0,br0,ar0,f_bottom);
    if(f_enda >= 0) m.Quad(al0,ar0,ar1,al1,f_enda);
    if(f_endb >= 0) m.Quad(bl0,bl1,br1,br0,f_endb);
}

// ear clipping of a simple polygon (counter-clockwise), indices of triangles
inline std::vector<std::array<int,3>> Triangulate(const std::vector<std::pair<double,double>> & p)
{
    std::vector<std::array<int,3>> out;
    int n = (int)(p.size());
    if(n < 3) return out;
    std::vector<int> idx(n);
    std::iota(idx.begin(),idx.end(),0);
    auto cross = [&](int a, int b, int c) { return (p[b].first - p[a].first) * (p[c].second - p[a].second) - (p[b].second - p[a].second) * (p[c].first - p[a].first); };
    auto inside = [&](int a, int b, int c, int q)
    {
        double d1 = cross(a,b,q), d2 = cross(b,c,q), d3 = cross(c,a,q);
        return d1 >= 0 && d2 >= 0 && d3 >= 0;
    };
    int guard = 0;
    while(idx.size() > 3 && guard++ < 10000)
    {
        bool cut = false;
        for(size_t i = 0; i < idx.size(); i++)
        {
            int a = idx[(i + idx.size() - 1) % idx.size()], b = idx[i], c = idx[(i + 1) % idx.size()];
            if(cross(a,b,c) <= 1e-12) continue;
            bool ear = true;
            for(int q : idx) if(q != a && q != b && q != c && inside(a,b,c,q)) { ear = false; break; }
            if(!ear) continue;
            out.push_back({a,b,c});
            idx.erase(idx.begin() + (long)(i));
            cut = true;
            break;
        }
        if(!cut) break;
    }
    if(idx.size() == 3) out.push_back({idx[0],idx[1],idx[2]});
    return out;
}

inline double SignedArea(const std::vector<std::pair<double,double>> & p)
{
    double a = 0;
    for(size_t i = 0; i < p.size(); i++) { const auto & u = p[i], & w = p[(i + 1) % p.size()]; a += u.first * w.second - w.first * u.second; }
    return 0.5 * a;
}

// a prism over a polygon (ccw) from z0 to z1, its walls named by the direction they face
inline void Prism(Mesh & m, std::vector<std::pair<double,double>> p, double z0, double z1, const std::string & prefix, double cd, bool bottom)
{
    if(p.size() > 1 && p.front() == p.back()) p.pop_back();
    if(p.size() < 3) return;
    if(SignedArea(p) < 0) std::reverse(p.begin(),p.end());
    for(size_t i = 0; i < p.size(); i++)
    {
        const auto & a = p[i], & b = p[(i + 1) % p.size()];
        double dx = b.first - a.first, dy = b.second - a.second;
        if(std::hypot(dx,dy) < 1e-9) continue;
        int f = m.AddFace(prefix + "wall " + std::to_string(i + 1) + " (" + Compass(dy,-dx) + ")",cd);
        m.Quad({a.first,a.second,z0},{b.first,b.second,z0},{b.first,b.second,z1},{a.first,a.second,z1},f);
    }
    int fr = m.AddFace(prefix + "roof",cd);
    for(auto & tr : Triangulate(p))
    {
        int a = m.V({p[(size_t)(tr[0])].first,p[(size_t)(tr[0])].second,z1}), b = m.V({p[(size_t)(tr[1])].first,p[(size_t)(tr[1])].second,z1}), c = m.V({p[(size_t)(tr[2])].first,p[(size_t)(tr[2])].second,z1});
        m.Tri(a,b,c,fr);
    }
    if(bottom)
    {
        int fb = m.AddFace(prefix + "underside",cd);
        for(auto & tr : Triangulate(p))
        {
            int a = m.V({p[(size_t)(tr[0])].first,p[(size_t)(tr[0])].second,z0}), b = m.V({p[(size_t)(tr[1])].first,p[(size_t)(tr[1])].second,z0}), c = m.V({p[(size_t)(tr[2])].first,p[(size_t)(tr[2])].second,z0});
            m.Tri(a,c,b,fb);
        }
    }
}

// the places of the piers along a line: every spacing, not closer than half a spacing to the ends
inline std::vector<std::array<double,4>> Piers(const std::vector<std::pair<double,double>> & line, double spacing)
{
    std::vector<std::array<double,4>> out;   // x, y, direction of the line (unit)
    if(spacing <= 0.0 || line.size() < 2) return out;
    double total = 0;
    for(size_t i = 1; i < line.size(); i++) total += std::hypot(line[i].first - line[i - 1].first,line[i].second - line[i - 1].second);
    int n = (int)(std::floor(total / spacing + 1e-9));
    if(n < 1) return out;
    double first = 0.5 * (total - (n - 1) * spacing);
    if(n == 1) first = 0.5 * total;
    for(int k = 0; k < n; k++)
    {
        double s = first + k * spacing, run = 0;
        for(size_t i = 1; i < line.size(); i++)
        {
            double dx = line[i].first - line[i - 1].first, dy = line[i].second - line[i - 1].second, l = std::hypot(dx,dy);
            if(run + l >= s - 1e-9 && l > 0)
            {
                double f = (s - run) / l;
                out.push_back({line[i - 1].first + f * dx,line[i - 1].second + f * dy,dx / l,dy / l});
                break;
            }
            run += l;
        }
    }
    return out;
}

inline double DeckLevel(const Structure & s, const Ground & g)
{
    if(s.pts.empty()) return s.deck_bottom;
    return 0.5 * (g(s.pts.front().first,s.pts.front().second) + g(s.pts.back().first,s.pts.back().second)) + s.deck_bottom;
}
}

// the mesh of a structure on the ground
inline Mesh Build(const Structure & s, const Ground & g)
{
    Mesh m;
    const std::string pre = s.name.empty()? std::string() : s.name + ": ";
    if(s.kind == Kind::Levee || s.kind == Kind::Wall)
    {
        bool levee = s.kind == Kind::Levee;
        int fl = m.AddFace(pre + (levee? "left slope" : "left side")), fr = m.AddFace(pre + (levee? "right slope" : "right side")), ft = m.AddFace(pre + (levee? "crest" : "top"));
        int fa = m.AddFace(pre + "start"), fb = m.AddFace(pre + "end");
        for(size_t i = 1; i < s.pts.size(); i++)
        {
            double ax = s.pts[i - 1].first, ay = s.pts[i - 1].second, bx = s.pts[i].first, by = s.pts[i].second;
            double ga = g(ax,ay), gb = g(bx,by);
            // the crest level: the height above the higher ground of the line, so the crest is level along a segment
            if(levee)
            {
                double l = std::hypot(bx - ax,by - ay);
                if(l <= 1e-9) continue;
                double nx = -(by - ay) / l, ny = (bx - ax) / l;
                double za = ga + s.height, zb = gb + s.height;
                double base = 0.5 * s.crest + s.slope * s.height, top = 0.5 * s.crest;
                P3 alb{ax + nx * base,ay + ny * base,ga}, alt{ax + nx * top,ay + ny * top,za}, art{ax - nx * top,ay - ny * top,za}, arb{ax - nx * base,ay - ny * base,ga};
                P3 blb{bx + nx * base,by + ny * base,gb}, blt{bx + nx * top,by + ny * top,zb}, brt{bx - nx * top,by - ny * top,zb}, brb{bx - nx * base,by - ny * base,gb};
                m.Quad(alb,alt,blt,blb,fl);
                m.Quad(art,arb,brb,brt,fr);
                m.Quad(alt,art,brt,blt,ft);
                if(i == 1) { int a = m.V(alb), b = m.V(arb), c = m.V(art), d = m.V(alt); m.Tri(a,b,c,fa); m.Tri(a,c,d,fa); }
                if(i + 1 == s.pts.size()) { int a = m.V(blb), b = m.V(blt), c = m.V(brt), d = m.V(brb); m.Tri(a,b,c,fb); m.Tri(a,c,d,fb); }
            }else
            {
                detail::Box(m,ax,ay,bx,by,ga,ga + s.height,gb,gb + s.height,0.5 * std::max(0.05,s.width),fl,fr,ft,-1,i == 1? fa : -1,i + 1 == s.pts.size()? fb : -1);
            }
        }
    }else if(s.kind == Kind::Building)
    {
        double z0 = 1e300;
        for(const auto & p : s.pts) z0 = std::min(z0,g(p.first,p.second));
        if(z0 > 1e299) return m;
        detail::Prism(m,s.pts,z0,z0 + s.height,pre,2.0,false);
    }else if(s.kind == Kind::Bridge)
    {
        if(s.pts.size() < 2) return m;
        double soffit = detail::DeckLevel(s,g), top = soffit + s.deck_thickness;
        int fu = m.AddFace(pre + "deck underside",2.0), fl = m.AddFace(pre + "deck left side",2.0), fr = m.AddFace(pre + "deck right side",2.0), ft = m.AddFace(pre + "deck top",2.0);
        int fa = m.AddFace(pre + "deck start",2.0), fb = m.AddFace(pre + "deck end",2.0);
        for(size_t i = 1; i < s.pts.size(); i++)
            detail::Box(m,s.pts[i - 1].first,s.pts[i - 1].second,s.pts[i].first,s.pts[i].second,soffit,top,soffit,top,0.5 * s.deck_width,fl,fr,ft,fu,i == 1? fa : -1,i + 1 == s.pts.size()? fb : -1);
        auto piers = detail::Piers(s.pts,s.pier_spacing);
        for(size_t k = 0; k < piers.size(); k++)
        {
            double x = piers[k][0], y = piers[k][1];
            double z0 = g(x,y);
            if(!(soffit > z0)) continue;
            double r = 0.5 * s.pier_size;
            std::vector<std::pair<double,double>> ring;
            int sides = s.pier_round? 12 : 4;
            double rot = std::atan2(piers[k][3],piers[k][2]) + (s.pier_round? 0.0 : M_PI / 4.0);
            double rr = s.pier_round? r : r * std::sqrt(2.0);
            for(int j = 0; j < sides; j++) { double a = rot + 2.0 * M_PI * j / sides; ring.push_back({x + rr * std::cos(a),y + rr * std::sin(a)}); }
            Mesh pm;
            detail::Prism(pm,ring,z0,soffit,"",s.pier_round? 1.2 : 2.0,false);
            // one face for the pier: its sides and top together
            pm.faces.assign(1,{pre + "pier " + std::to_string(k + 1),s.pier_round? 1.2 : 2.0});
            for(int & f : pm.face) f = 0;
            m.Append(pm);
        }
    }else
    {
        //an imported object: its faces by the part they belong to (the triangles that share vertices) and where they face
        const Mesh & o = s.object;
        std::vector<int> part(o.v.size());
        std::iota(part.begin(),part.end(),0);
        std::function<int(int)> find = [&](int a) { while(part[(size_t)(a)] != a) { part[(size_t)(a)] = part[(size_t)(part[(size_t)(a)])]; a = part[(size_t)(a)]; } return a; };
        // vertices at the same place are the same vertex: files often repeat them per face
        std::map<std::array<long long,3>,int> at;
        for(size_t i = 0; i < o.v.size(); i++)
        {
            std::array<long long,3> k{std::llround(o.v[i].x * 1000.0),std::llround(o.v[i].y * 1000.0),std::llround(o.v[i].z * 1000.0)};
            auto it = at.find(k);
            if(it == at.end()) at[k] = (int)(i); else part[(size_t)(find((int)(i)))] = find(it->second);
        }
        for(const auto & tr : o.t) { int a = find(tr[0]); part[(size_t)(find(tr[1]))] = a; part[(size_t)(find(tr[2]))] = find(a); }
        std::map<int,int> partno;
        std::map<std::pair<int,int>,int> fid;
        m.v = o.v;
        for(size_t ti = 0; ti < o.t.size(); ti++)
        {
            int p = find(o.t[ti][0]);
            if(!partno.count(p)) { int n = (int)(partno.size()) + 1; partno[p] = n; }
            P3 n = o.Normal((int)(ti));
            int dir = n.z > 0.7? 8 : n.z < -0.7? 9 : (int)(((std::lround(std::atan2(n.y,n.x) / (M_PI / 2.0)) % 4) + 4) % 4);
            auto key = std::make_pair(partno[p],dir);
            if(!fid.count(key))
            {
                static const char * dn[10] = {"east side","north side","west side","south side","","","","","top","underside"};
                fid[key] = m.AddFace(pre + "part " + std::to_string(partno[p]) + " " + dn[dir],2.0);
            }
            m.Tri(o.t[ti][0],o.t[ti][1],o.t[ti][2],fid[key]);
        }
    }
    return m;
}

// --- what blocks the flow ------------------------------------------------------------------------------------------------

struct Barrier
{
    std::vector<std::pair<double,double>> pts;
    bool polygon = false;
    double height = 0;        // above the ground
    std::string name;
};

inline std::vector<Barrier> Barriers(const Structure & s, const Ground & g)
{
    std::vector<Barrier> out;
    if(s.kind == Kind::Levee || s.kind == Kind::Wall)
    {
        if(s.pts.size() >= 2) out.push_back({s.pts,false,s.height,s.name});
    }else if(s.kind == Kind::Building)
    {
        if(s.pts.size() >= 3) out.push_back({s.pts,true,s.height,s.name});
    }else if(s.kind == Kind::Bridge)
    {
        double soffit = detail::DeckLevel(s,g);
        auto piers = detail::Piers(s.pts,s.pier_spacing);
        for(size_t k = 0; k < piers.size(); k++)
        {
            double x = piers[k][0], y = piers[k][1], h = soffit - g(x,y);
            if(h <= 0.0) continue;
            // a short line across the deck, as wide as the pier
            double r = 0.5 * s.pier_size, nx = -piers[k][3], ny = piers[k][2];
            out.push_back({{{x - nx * r,y - ny * r},{x + nx * r,y + ny * r}},false,h,s.name + " pier " + std::to_string(k + 1)});
        }
    }else
    {
        //the parts of an object that stand on the ground (their lowest point within 0.5 m of it): their outline (the
        //convex hull of the part) as high as their top above the ground
        Mesh m = Build(s,g);
        std::map<std::string,std::vector<P3>> parts;
        for(size_t ti = 0; ti < m.t.size(); ti++)
        {
            std::string n = m.faces[(size_t)(m.face[ti])].name;
            size_t sp = n.rfind("part ");
            std::string key = sp == std::string::npos? n : n.substr(0,n.find(' ',sp + 5));
            for(int k = 0; k < 3; k++) parts[key].push_back(m.v[(size_t)(m.t[ti][k])]);
        }
        for(auto & kv : parts)
        {
            auto & p = kv.second;
            double zmin = 1e300, zmax = -1e300, cx = 0, cy = 0;
            for(const P3 & q : p) { zmin = std::min(zmin,q.z); zmax = std::max(zmax,q.z); cx += q.x; cy += q.y; }
            cx /= p.size(); cy /= p.size();
            double gz = g(cx,cy);
            if(zmin - gz > 0.5 || zmax - gz <= 0.0) continue;
            // the convex hull, Andrew's monotone chain
            std::vector<std::pair<double,double>> xy;
            for(const P3 & q : p) xy.push_back({q.x,q.y});
            std::sort(xy.begin(),xy.end());
            xy.erase(std::unique(xy.begin(),xy.end()),xy.end());
            if(xy.size() < 3) continue;
            std::vector<std::pair<double,double>> h(2 * xy.size());
            size_t k = 0;
            auto cr = [](std::pair<double,double> o, std::pair<double,double> a, std::pair<double,double> b) { return (a.first - o.first) * (b.second - o.second) - (a.second - o.second) * (b.first - o.first); };
            for(size_t i = 0; i < xy.size(); i++) { while(k >= 2 && cr(h[k - 2],h[k - 1],xy[i]) <= 0) k--; h[k++] = xy[i]; }
            for(size_t i = xy.size() - 1, t = k + 1; i > 0; i--) { while(k >= t && cr(h[k - 2],h[k - 1],xy[i - 1]) <= 0) k--; h[k++] = xy[i - 1]; }
            h.resize(k - 1);
            if(h.size() >= 3) out.push_back({h,true,zmax - gz,kv.first});
        }
    }
    return out;
}

// --- loads -----------------------------------------------------------------------------------------------------------

struct WaterSample { double depth = 0, u = 0, v = 0; bool ok = false; };
struct WindSample { double u = 0, v = 0, w = 0; bool ok = false; };
using WaterField = std::function<WaterSample(double, double)>;            // x, y
using WindField = std::function<WindSample(double, double, double)>;       // x, y, height above the ground

struct FaceLoad
{
    std::string name;
    double area = 0, wetted = 0;
    double fx = 0, fy = 0, fz = 0;      // N
    double p_max = 0, p_mean = 0;       // Pa (the mean over the loaded area)
    double impact = 0;                  // N: one floating object (water), not in the forces
    double Horizontal() const { return std::hypot(fx,fy); }
};

struct Loads
{
    std::vector<FaceLoad> faces;
    double fx = 0, fy = 0, fz = 0, moment = 0;   // N, N m (overturning: about the horizontal axes through the base)
    double Horizontal() const { return std::hypot(fx,fy); }
};

struct WaterSettings
{
    double rho = 1000.0;                // kg/m3 (a debris flow: 1800 to 2200)
    double offset = 1.0;                // m out from a face where the water is read (half a cell or more)
    double debris_weight = 4450.0;      // N (FEMA P-55: 1000 lb)
    double debris_dt = 0.03;            // s, the duration of the impact
};

// the mesh with no edge longer than maxlen (every triangle split in four until it holds), so the loads follow the water
// line and the wind profile
inline Mesh Refine(const Mesh & in, double maxlen)
{
    Mesh m;
    m.faces = in.faces;
    m.v = in.v;
    std::vector<std::pair<std::array<int,3>,int>> todo;
    for(size_t i = 0; i < in.t.size(); i++) todo.push_back({in.t[i],in.face[i]});
    size_t guard = 0;
    while(!todo.empty() && guard++ < 4000000)
    {
        auto [tr,f] = todo.back();
        todo.pop_back();
        P3 a = m.v[(size_t)(tr[0])], b = m.v[(size_t)(tr[1])], c = m.v[(size_t)(tr[2])];
        double l = std::max({Len(b - a),Len(c - b),Len(a - c)});
        if(l <= maxlen || m.t.size() + todo.size() > 2000000) { m.Tri(tr[0],tr[1],tr[2],f); continue; }
        int ab = m.V((a + b) * 0.5), bc = m.V((b + c) * 0.5), ca = m.V((c + a) * 0.5);
        todo.push_back({{tr[0],ab,ca},f}); todo.push_back({{ab,tr[1],bc},f}); todo.push_back({{ca,bc,tr[2]},f}); todo.push_back({{ab,bc,ca},f});
    }
    return m;
}

namespace detail
{
// the points of a triangle to integrate over: the centroids of its 4 sub-triangles, each a quarter of the area
inline std::array<P3,4> Quad4(const Mesh & m, int ti)
{
    const auto & q = m.t[(size_t)(ti)];
    P3 a = m.v[(size_t)(q[0])], b = m.v[(size_t)(q[1])], c = m.v[(size_t)(q[2])];
    P3 ab = (a + b) * 0.5, bc = (b + c) * 0.5, ca = (c + a) * 0.5;
    return {(a + ab + ca) * (1.0 / 3.0),(ab + b + bc) * (1.0 / 3.0),(ca + bc + c) * (1.0 / 3.0),(ab + bc + ca) * (1.0 / 3.0)};
}

inline Loads Sum(const Mesh & m, const std::vector<FaceLoad> & f, const std::vector<std::array<double,3>> & tri_force)
{
    Loads L;
    L.faces = f;
    double zb = m.MinZ(), cx = 0, cy = 0;
    for(const P3 & p : m.v) { cx += p.x; cy += p.y; }
    if(!m.v.empty()) { cx /= m.v.size(); cy /= m.v.size(); }
    double mx = 0, my = 0;
    for(size_t ti = 0; ti < m.t.size(); ti++)
    {
        const auto & F = tri_force[ti];
        L.fx += F[0]; L.fy += F[1]; L.fz += F[2];
        P3 r = m.Centroid((int)(ti)) - P3{cx,cy,zb};
        P3 M = Cross(r,{F[0],F[1],F[2]});
        mx += M.x; my += M.y;
    }
    L.moment = std::hypot(mx,my);
    return L;
}
}

inline Loads WaterLoads(const Mesh & m, const Ground & g, const WaterField & water, const WaterSettings & ws = WaterSettings())
{
    const double G = 9.81;
    std::vector<FaceLoad> f(m.faces.size());
    for(size_t i = 0; i < f.size(); i++) f[i].name = m.faces[i].name;
    std::vector<std::array<double,3>> tf(m.t.size(),{0,0,0});
    std::vector<double> loaded(f.size(),0.0), psum(f.size(),0.0);
    for(size_t ti = 0; ti < m.t.size(); ti++)
    {
        int fi = m.face[ti];
        FaceLoad & fl = f[(size_t)(fi)];
        double A = m.Area((int)(ti));
        fl.area += A;
        P3 n = m.Normal((int)(ti));
        double hn = std::hypot(n.x,n.y);
        P3 c = m.Centroid((int)(ti));
        // the water next to the face: out along its horizontal normal; under a deck or on a roof, at its place
        double sx = c.x + (hn > 0.2? n.x / hn * ws.offset : 0.0), sy = c.y + (hn > 0.2? n.y / hn * ws.offset : 0.0);
        WaterSample w = water(sx,sy);
        if(!w.ok || w.depth <= 0.01) continue;
        double eta = g(sx,sy) + w.depth;
        double un = hn > 0.2? -(w.u * n.x + w.v * n.y) / hn : 0.0;   // towards the face
        double dyn = un > 0.0? 0.5 * ws.rho * m.faces[(size_t)(fi)].cd * un * un : 0.0;
        double wet = 0.0;
        for(const P3 & q : detail::Quad4(m,(int)(ti)))
        {
            if(q.z >= eta) continue;
            double p = ws.rho * G * (eta - q.z) + dyn;
            double a = 0.25 * A;
            tf[ti][0] -= p * n.x * a; tf[ti][1] -= p * n.y * a; tf[ti][2] -= p * n.z * a;
            fl.p_max = std::max(fl.p_max,p);
            psum[(size_t)(fi)] += p * a;
            wet += a;
        }
        fl.wetted += wet;
        loaded[(size_t)(fi)] += wet;
        if(un > 0.0 && w.depth >= 0.3 && hn > 0.7)
            fl.impact = std::max(fl.impact,M_PI * ws.debris_weight * un / (2.0 * G * ws.debris_dt));
    }
    for(size_t ti = 0; ti < m.t.size(); ti++) { FaceLoad & fl = f[(size_t)(m.face[ti])]; fl.fx += tf[ti][0]; fl.fy += tf[ti][1]; fl.fz += tf[ti][2]; }
    for(size_t i = 0; i < f.size(); i++) f[i].p_mean = loaded[i] > 0.0? psum[i] / loaded[i] : 0.0;
    return detail::Sum(m,f,tf);
}

// the pressure coefficient of a face for the wind: c = cos of the angle between the outward normal and where the wind
// comes from (1 windward, -1 leeward); roofs and undersides (|nz| > 0.7) -0.7
inline double WindCp(P3 n, double wu, double wv)
{
    if(std::fabs(n.z) > 0.7) return -0.7;
    double hn = std::hypot(n.x,n.y), ws = std::hypot(wu,wv);
    if(hn <= 0.0 || ws <= 0.0) return 0.0;
    double c = -(n.x * wu + n.y * wv) / (hn * ws);
    return c >= 0.0? -0.7 + 1.5 * c * c : -0.7 + 0.2 * c * c;
}

inline Loads WindLoads(const Mesh & m, const Ground & g, const WindField & wind, double rho_air = 1.225, double offset = 2.0)
{
    std::vector<FaceLoad> f(m.faces.size());
    for(size_t i = 0; i < f.size(); i++) f[i].name = m.faces[i].name;
    std::vector<std::array<double,3>> tf(m.t.size(),{0,0,0});
    std::vector<double> psum(f.size(),0.0), loaded(f.size(),0.0);
    for(size_t ti = 0; ti < m.t.size(); ti++)
    {
        int fi = m.face[ti];
        FaceLoad & fl = f[(size_t)(fi)];
        double A = m.Area((int)(ti));
        fl.area += A;
        P3 n = m.Normal((int)(ti)), c = m.Centroid((int)(ti));
        double hn = std::hypot(n.x,n.y);
        double sx = c.x + (hn > 0.2? n.x / hn * offset : 0.0), sy = c.y + (hn > 0.2? n.y / hn * offset : 0.0);
        double gz = g(sx,sy);
        for(const P3 & q : detail::Quad4(m,(int)(ti)))
        {
            WindSample w = wind(sx,sy,std::max(0.5,q.z - gz));
            if(!w.ok) continue;
            double V2 = w.u * w.u + w.v * w.v + w.w * w.w;
            double p = 0.5 * rho_air * V2 * WindCp(n,w.u,w.v);
            double a = 0.25 * A;
            tf[ti][0] -= p * n.x * a; tf[ti][1] -= p * n.y * a; tf[ti][2] -= p * n.z * a;
            if(std::fabs(p) > std::fabs(fl.p_max)) fl.p_max = p;
            psum[(size_t)(fi)] += p * a;
            loaded[(size_t)(fi)] += a;
        }
    }
    for(size_t ti = 0; ti < m.t.size(); ti++) { FaceLoad & fl = f[(size_t)(m.face[ti])]; fl.fx += tf[ti][0]; fl.fy += tf[ti][1]; fl.fz += tf[ti][2]; }
    for(size_t i = 0; i < f.size(); i++) { f[i].p_mean = loaded[i] > 0.0? psum[i] / loaded[i] : 0.0; f[i].wetted = loaded[i]; }
    return detail::Sum(m,f,tf);
}

// a wind with a power-law profile (exponent alpha; 0.16 open country, 0.22 suburbs, 0.3 cities) of speed v10 at 10 m
// from a direction (degrees from north, where it comes from)
inline WindField PowerLawWind(double v10, double from_deg, double alpha = 0.16)
{
    double a = from_deg * M_PI / 180.0;
    double ux = -std::sin(a), uy = -std::cos(a);
    return [=](double, double, double z) { double v = v10 * std::pow(std::max(0.5,z) / 10.0,alpha); return WindSample{ux * v,uy * v,0.0,true}; };
}

// the largest load of every face over a series (the time of the largest horizontal force of the structure)
struct Series
{
    std::vector<double> t;
    std::vector<Loads> loads;
    Loads Peak() const
    {
        Loads p;
        if(loads.empty()) return p;
        size_t best = 0;
        for(size_t i = 0; i < loads.size(); i++) if(loads[i].Horizontal() > loads[best].Horizontal()) best = i;
        p = loads[best];
        // per face its own largest
        for(size_t k = 0; k < p.faces.size(); k++)
            for(const Loads & L : loads)
                if(k < L.faces.size())
                {
                    if(L.faces[k].Horizontal() > p.faces[k].Horizontal()) { double pm = p.faces[k].p_max, im = p.faces[k].impact; p.faces[k] = L.faces[k]; p.faces[k].p_max = std::max(pm,L.faces[k].p_max); p.faces[k].impact = std::max(im,L.faces[k].impact); }
                    else { p.faces[k].p_max = std::max(p.faces[k].p_max,L.faces[k].p_max); p.faces[k].impact = std::max(p.faces[k].impact,L.faces[k].impact); }
                }
        for(const Loads & L : loads) p.moment = std::max(p.moment,L.moment);
        return p;
    }
};

}

#endif
