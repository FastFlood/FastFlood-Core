// Overlays of two shape sets with their attributes (union, symmetric difference, identity, uncovered areas), the
// repair of polygon coverages (invalid shapes, overlaps, slivers, gaps) and their generalization with shared borders.
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhgistools.h"
#include "fhgismore.h"
#include "../algorithms/vector/coverage.h"

namespace
{
using fhgistools::Geom;

// the attributes of a feature with a prefix to the names
void CopyPrefixed(ShapeLayer * src, int fi, ShapeLayer * dst, int fo, const std::string & prefix)
{
    for(int a = 0; a < (int)(src->GetAttributeCount()); a++)
    {
        std::string n = prefix + src->GetAttributeName(a);
        int t = src->GetAttributeType(a);
        std::string v = src->GetAttributeValue(a,fi);
        if(t == ATTRIBUTE_TYPE_FLOAT64) dst->SetFeatureAttribute(fo,n,std::atof(v.c_str()));
        else if(t == ATTRIBUTE_TYPE_INT32 || t == ATTRIBUTE_TYPE_INT64) dst->SetFeatureAttribute(fo,n,(int64_t)(std::atoll(v.c_str())));
        else dst->SetFeatureAttribute(fo,n,v);
    }
}

void AddPrefixedAttributes(ShapeFile * s, ShapeLayer * l, const std::string & prefix)
{
    for(int li = 0; li < s->GetLayerCount(); li++)
    {
        ShapeLayer * bl = s->GetLayer(li);
        for(int k = 0; k < (int)(bl->GetAttributeCount()); k++)
        {
            std::string n = prefix + bl->GetAttributeName(k);
            if(l->GetAttributeIndex(n) < 0) l->AddAttribute(n,bl->GetAttributeType(k));
        }
    }
}

double Area(const OGRGeometry * g) { return g == nullptr? 0.0 : OGR_G_Area((OGRGeometryH)(const_cast<OGRGeometry *>(g))); }
double Length(const OGRGeometry * g) { return g == nullptr? 0.0 : OGR_G_Length((OGRGeometryH)(const_cast<OGRGeometry *>(g))); }

// the union of geometries (polygons by a cascaded union, others one by one); nullptr: none
Geom UnionAll(const std::vector<const OGRGeometry *> & gs)
{
    if(gs.empty()) return nullptr;
    if(gs.size() == 1) return Geom(gs[0]->clone());
    OGRMultiPolygon mp;
    bool poly = true;
    for(const OGRGeometry * g : gs)
    {
        OGRwkbGeometryType t = wkbFlatten(g->getGeometryType());
        if(t == wkbPolygon) mp.addGeometry(g);
        else if(t == wkbMultiPolygon) { const OGRMultiPolygon * m = g->toMultiPolygon(); for(int i = 0; i < m->getNumGeometries(); i++) mp.addGeometry(m->getGeometryRef(i)); }
        else { poly = false; break; }
    }
    if(poly) { OGRGeometry * u = mp.UnionCascaded(); if(u) return Geom(u); }
    OGRGeometry * acc = gs[0]->clone();
    for(size_t i = 1; i < gs.size() && acc; i++) { OGRGeometry * n = acc->Union(gs[i]); delete acc; acc = n; }
    return Geom(acc);
}

// the union of the geometries of an index that overlap an envelope (nullptr: none)
Geom UnionNear(const fhgistools::Indexed & ix, const OGRGeometry * g, const OGREnvelope & e, std::vector<size_t> * which = nullptr)
{
    std::vector<const OGRGeometry *> gs;
    for(size_t k = 0; k < ix.g.size(); k++)
    {
        if(!ix.g[k] || !e.Intersects(ix.e[k]) || !g->Intersects(ix.g[k].get())) continue;
        gs.push_back(ix.g[k].get());
        if(which) which->push_back(k);
    }
    return UnionAll(gs);
}

// only the polygons of a geometry (lines and points of an overlay of polygons dropped); nullptr: none
Geom Polygonal(const OGRGeometry * g)
{
    if(g == nullptr || g->IsEmpty()) return nullptr;
    std::vector<const OGRGeometry *> parts;
    fhgistools::Parts(g,parts);
    OGRMultiPolygon * m = new OGRMultiPolygon();
    for(const OGRGeometry * p : parts)
    {
        OGRwkbGeometryType t = wkbFlatten(p->getGeometryType());
        if(t == wkbPolygon) m->addGeometry(p);
        else if(t == wkbMultiPolygon) { const OGRMultiPolygon * mp = p->toMultiPolygon(); for(int i = 0; i < mp->getNumGeometries(); i++) m->addGeometry(mp->getGeometryRef(i)); }
    }
    if(m->getNumGeometries() == 0) { delete m; return nullptr; }
    return Geom(m);
}

// a geometry made valid (polygons stay polygons)
Geom Valid(Geom g)
{
    if(!g || g->IsValid()) return g;
    bool poly = OGR_GT_IsSubClassOf(wkbFlatten(g->getGeometryType()),wkbCurvePolygon) || OGR_GT_IsSubClassOf(wkbFlatten(g->getGeometryType()),wkbMultiSurface);
    Geom v(g->MakeValid());
    if(!v) v.reset(g->Buffer(0.0));
    if(v && poly) { Geom p = Polygonal(v.get()); if(p) return p; }
    return v? std::move(v) : std::move(g);
}

// the polygons of a geometry as plain rings (for the coverage algorithms) and back
void ToShape(const OGRGeometry * g, fhalg::Shape2 & out)
{
    std::vector<const OGRGeometry *> parts;
    fhgistools::Parts(g,parts);
    auto ring = [](const OGRLinearRing * r)
    {
        fhalg::Ring2 o;
        for(int i = 0; i < r->getNumPoints(); i++) o.push_back({r->getX(i),r->getY(i)});
        if(o.size() > 1 && o.front().x == o.back().x && o.front().y == o.back().y) o.pop_back();
        return o;
    };
    std::function<void(const OGRGeometry *)> add = [&](const OGRGeometry * p)
    {
        OGRwkbGeometryType t = wkbFlatten(p->getGeometryType());
        if(t == wkbPolygon)
        {
            const OGRPolygon * q = p->toPolygon();
            fhalg::Poly2 pp;
            if(q->getExteriorRing()) pp.rings.push_back(ring(q->getExteriorRing()));
            for(int i = 0; i < q->getNumInteriorRings(); i++) pp.rings.push_back(ring(q->getInteriorRing(i)));
            if(!pp.rings.empty()) out.push_back(pp);
        }
        else if(t == wkbMultiPolygon) { const OGRMultiPolygon * m = p->toMultiPolygon(); for(int i = 0; i < m->getNumGeometries(); i++) add(m->getGeometryRef(i)); }
    };
    for(const OGRGeometry * p : parts) add(p);
}

Geom FromShape(const fhalg::Shape2 & s)
{
    OGRMultiPolygon * m = new OGRMultiPolygon();
    for(const fhalg::Poly2 & p : s)
    {
        OGRPolygon q;
        for(const fhalg::Ring2 & r : p.rings)
        {
            OGRLinearRing lr;
            for(const fhalg::P2 & v : r) lr.addPoint(v.x,v.y);
            lr.closeRings();
            q.addRing(&lr);
        }
        m->addGeometry(&q);
    }
    if(m->getNumGeometries() == 0) { delete m; return nullptr; }
    return Geom(m);
}

// the overlay of two sets: parts of both (with the attributes of both), of the first only and of the second only
struct OverlayParts { bool both = true, first = true, second = true; };
bool Overlay(ToolContext & ctx, const OverlayParts & want, const std::string & id, const std::string & out_name, const std::string & title)
{
    using namespace fhgis;
    using namespace fhgistools;
    ShapeFile * s = NeedShapes(ctx,"shapes","first shapes");
    ShapeFile * ov = s? NeedShapes(ctx,"overlay","second shapes") : nullptr;
    if(s == nullptr || ov == nullptr) return false;
    bool w = false;
    ShapeFile * o2 = Like(ov,s,w);
    Indexed a = Index(s), b = Index(o2);
    for(auto & g : a.g) g = Valid(std::move(g));
    for(auto & g : b.g) g = Valid(std::move(g));
    ShapeLayer * l = nullptr;
    ShapeFile * o = NewLike(s,l);
    if(want.second || want.both) AddPrefixedAttributes(o2,l,"b_");
    if(l->GetAttributeIndex("source") < 0) l->AddAttribute("source",ATTRIBUTE_TYPE_STRING);
    size_t nboth = 0, nfirst = 0, nsecond = 0;
    for(size_t i = 0; i < a.g.size(); i++)
    {
        if(!a.g[i]) continue;
        if(ctx.Cancelled()) break;
        std::vector<size_t> hit;
        Geom ub = UnionNear(b,a.g[i].get(),a.e[i],&hit);
        if(want.both) for(size_t k : hit)
        {
            Geom r(a.g[i]->Intersection(b.g[k].get()));
            if(!r || r->IsEmpty()) continue;
            int f = AddGeom(l,r.get());
            if(f < 0) continue;
            CopyAttributes(a.f[i].first,a.f[i].second,l,f);
            CopyPrefixed(b.f[k].first,b.f[k].second,l,f,"b_");
            l->SetFeatureAttribute(f,"source",std::string("both"));
            nboth++;
        }
        if(want.first)
        {
            Geom r(ub? a.g[i]->Difference(ub.get()) : a.g[i]->clone());
            if(!r || r->IsEmpty()) continue;
            int f = AddGeom(l,r.get());
            if(f < 0) continue;
            CopyAttributes(a.f[i].first,a.f[i].second,l,f);
            l->SetFeatureAttribute(f,"source",std::string("first"));
            nfirst++;
        }
    }
    if(want.second) for(size_t k = 0; k < b.g.size(); k++)
    {
        if(!b.g[k]) continue;
        Geom ua = UnionNear(a,b.g[k].get(),b.e[k]);
        Geom r(ua? b.g[k]->Difference(ua.get()) : b.g[k]->clone());
        if(!r || r->IsEmpty()) continue;
        int f = AddGeom(l,r.get());
        if(f < 0) continue;
        CopyPrefixed(b.f[k].first,b.f[k].second,l,f,"b_");
        l->SetFeatureAttribute(f,"source",std::string("second"));
        nsecond++;
    }
    Free(o2,w);
    Named(o,out_name);
    ctx.Output(o,out_name,title,id);
    ctx.result_text = std::to_string(nboth) + " parts in both, " + std::to_string(nfirst) + " in the first only, " + std::to_string(nsecond) + " in the second only";
    return true;
}
}

void FHRegisterVectorOverlayTools()
{
    using namespace fhgis;
    using namespace fhgistools;
    const std::string geo = "Vector";
    const std::string attrs = " Every part keeps the attributes of the shape it comes from (those of the second set with the prefix b_) and gets source: both, first or second.";
    Add("Union","Union (overlay)",geo,"All of the area of both sets (OR; as v.overlay or): the parts where they overlap (with the attributes of both), the parts of the first only and the parts of the second only." + attrs + " Overlaps within one set stay overlaps (see CleanPolygons).",
        {"union","overlay","or","v.overlay","combine","attributes"},
        {ParamData("shapes","The first shapes","Shapes"),ParamData("overlay","The second shapes","Shapes")},
        {ToolOutput("union","Shapes","All parts")},
        [](ToolContext & ctx) { return Overlay(ctx,{true,true,true},"Union","union","Union"); });
    Add("SymmetricDifference","Symmetric difference (XOR)",geo,"The area of exactly one of the sets (XOR; as v.overlay xor): the parts of the first outside the second and the parts of the second outside the first." + attrs,
        {"symmetric difference","xor","exclusive or","overlay","v.overlay","change"},
        {ParamData("shapes","The first shapes","Shapes"),ParamData("overlay","The second shapes","Shapes")},
        {ToolOutput("difference","Shapes","The parts in one set only")},
        [](ToolContext & ctx) { return Overlay(ctx,{false,true,true},"SymmetricDifference","difference","Symmetric difference"); });
    Add("Identity","Identity (overlay)",geo,"The shapes of the first set cut by the second (as v.overlay identity / ArcGIS Identity): the parts inside the second get its attributes too (prefix b_), the parts outside keep only their own. The total is the first set." + attrs,
        {"identity","overlay","split","attributes","v.overlay","tag"},
        {ParamData("shapes","The first shapes","Shapes"),ParamData("overlay","The second shapes","Shapes")},
        {ToolOutput("identity","Shapes","The first shapes cut by the second")},
        [](ToolContext & ctx) { return Overlay(ctx,{true,true,false},"Identity","identity","Identity"); });
    Add("Uncovered","Uncovered area (NOR)",geo,"The area covered by neither set (NOR): the extent (polygons, or the bounding box of both sets with a margin) minus both sets. For gaps in coverage: places no service area, catchment or survey reaches.",
        {"nor","not","uncovered","gaps","complement","outside","coverage"},
        {ParamData("shapes","The first shapes","Shapes"),ParamData("overlay","The second shapes (empty: the first only)","Shapes",true),ParamData("extent","The polygons of the extent (empty: the bounding box)","Shapes",true),ParamNumber("margin","Margin around the bounding box (m)",0.0,0.0,1e8,"m")},
        {ToolOutput("uncovered","Shapes","The uncovered area")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","first shapes");
            if(s == nullptr) return false;
            ShapeFile * ov = ctx.args.GetData<ShapeFile>("overlay");
            ShapeFile * ex = ctx.args.GetData<ShapeFile>("extent");
            bool w1 = false, w2 = false;
            ShapeFile * o2 = ov? Like(ov,s,w1) : nullptr;
            ShapeFile * e2 = ex? Like(ex,s,w2) : nullptr;
            Geom ua = UnionOf(s), ub = o2? UnionOf(o2) : nullptr;
            Geom all;
            if(ua && ub) all.reset(ua->Union(ub.get())); else if(ua) all = std::move(ua); else if(ub) all = std::move(ub);
            Geom extent;
            if(e2) extent = UnionOf(e2);
            else if(all)
            {
                OGREnvelope e;
                all->getEnvelope(&e);
                double m = ctx.args.GetNumber("margin",0.0);
                OGRLinearRing r;
                r.addPoint(e.MinX - m,e.MinY - m); r.addPoint(e.MaxX + m,e.MinY - m); r.addPoint(e.MaxX + m,e.MaxY + m); r.addPoint(e.MinX - m,e.MaxY + m);
                r.closeRings();
                OGRPolygon * p = new OGRPolygon();
                p->addRing(&r);
                extent.reset(p);
            }
            if(o2) Free(o2,w1);
            if(e2) Free(e2,w2);
            if(!extent) { ctx.error = "No extent (no shapes)"; return false; }
            Geom r(all? extent->Difference(all.get()) : extent->clone());
            r = Polygonal(r.get());
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLayerLike(s,{"area"},l);
            double area = 0;
            if(r)
            {
                //(one feature per separate area)
                OGRMultiPolygon * m = r->toMultiPolygon();
                for(int i = 0; i < m->getNumGeometries(); i++)
                {
                    int f = AddGeom(l,m->getGeometryRef(i));
                    double a = Area(m->getGeometryRef(i));
                    if(f >= 0) l->SetFeatureAttribute(f,"area",a);
                    area += a;
                }
            }
            Named(o,"uncovered");
            ctx.Output(o,"uncovered","Uncovered area","Uncovered");
            ctx.result_text = "uncovered: " + std::to_string(area) + " (" + std::to_string(l->GetFeatureCount()) + " areas)";
            return true;
        });
    Add("CleanPolygons","Clean polygons",geo,"Repairs a set of polygons into a clean coverage (as v.clean for areas): invalid shapes made valid (self-intersections, bow ties), overlaps removed (the area goes to the first or to the largest shape), slivers (parts smaller than the area) merged into the neighbour that shares the longest border, and gaps between the polygons smaller than the area filled in the same way. The attributes stay; the report counts the repairs.",
        {"v.clean","clean","repair","slivers","overlaps","gaps","topology","make valid","coverage"},
        {ParamData("shapes","The polygons","Shapes"),ParamNumber("min_area","Slivers and gaps below this area are merged (map units²)",1.0,0.0,1e12),ParamChoice("overlaps","Who keeps an overlap",{"first","largest","keep"},"largest"),ParamBool("fill_gaps","Fill small gaps between the polygons",true)},
        {ToolOutput("cleaned","Shapes","The clean polygons")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","polygons");
            if(s == nullptr) return false;
            Indexed ix = Index(s);
            size_t n = ix.g.size(), fixed = 0, overlaps = 0, slivers = 0, gaps = 0, dropped = 0;
            for(auto & g : ix.g)
            {
                bool ok = g && g->IsValid();
                g = Valid(std::move(g));
                g = Polygonal(g.get());
                if(!ok) fixed++;
            }
            //(overlaps: in the order of the file or the largest first, every shape loses what earlier ones have)
            std::string ovm = ctx.args.GetText("overlaps","largest");
            std::vector<size_t> order(n);
            for(size_t i = 0; i < n; i++) order[i] = i;
            if(ovm == "largest") std::stable_sort(order.begin(),order.end(),[&](size_t a, size_t b) { return Area(ix.g[a].get()) > Area(ix.g[b].get()); });
            if(ovm != "keep")
            {
                std::vector<char> done(n,0);
                for(size_t i : order)
                {
                    if(!ix.g[i]) continue;
                    std::vector<const OGRGeometry *> c;
                    for(size_t k = 0; k < n; k++) if(done[k] && ix.g[k] && ix.e[i].Intersects(ix.e[k]) && ix.g[i]->Intersects(ix.g[k].get())) c.push_back(ix.g[k].get());
                    done[i] = 1;
                    Geom u = UnionAll(c);
                    if(!u) continue;
                    double before = Area(ix.g[i].get());
                    Geom d(ix.g[i]->Difference(u.get()));
                    ix.g[i] = Polygonal(d.get());
                    if(Area(ix.g[i].get()) < before * (1.0 - 1e-9)) overlaps++;
                    if(ix.g[i]) ix.g[i]->getEnvelope(&ix.e[i]);
                }
            }
            //(merges a small polygon into the neighbour with the longest shared border; false: none)
            double min_area = ctx.args.GetNumber("min_area",1.0);
            auto merge = [&](const OGRGeometry * piece, size_t self) -> bool
            {
                OGREnvelope e;
                piece->getEnvelope(&e);
                Geom bd(piece->Boundary());
                if(!bd) return false;
                double best = 0;
                size_t bk = n;
                for(size_t k = 0; k < n; k++)
                {
                    if(k == self || !ix.g[k] || !e.Intersects(ix.e[k]) || !piece->Intersects(ix.g[k].get())) continue;
                    Geom sh(bd->Intersection(ix.g[k].get()));
                    double len = Length(sh.get());
                    if(len > best) { best = len; bk = k; }
                }
                if(bk == n) return false;
                Geom u(ix.g[bk]->Union(piece));
                if(!u) return false;
                ix.g[bk] = Polygonal(u.get());
                if(ix.g[bk]) ix.g[bk]->getEnvelope(&ix.e[bk]);
                return true;
            };
            if(min_area > 0)
            {
                for(size_t i = 0; i < n; i++)
                {
                    if(!ix.g[i]) continue;
                    OGRMultiPolygon * m = ix.g[i]->toMultiPolygon();
                    std::vector<int> small;
                    for(int p = 0; p < m->getNumGeometries(); p++) if(Area(m->getGeometryRef(p)) < min_area) small.push_back(p);
                    if(small.empty()) continue;
                    //(a shape that is all small parts: merged as a whole when it has a neighbour)
                    std::vector<char> gone(m->getNumGeometries(),0);
                    for(int p : small) { Geom piece(m->getGeometryRef(p)->clone()); if(merge(piece.get(),i)) { gone[(size_t)p] = 1; slivers++; } }
                    OGRMultiPolygon * rest = new OGRMultiPolygon();
                    for(int p = 0; p < m->getNumGeometries(); p++) if(!gone[(size_t)p]) rest->addGeometry(m->getGeometryRef(p));
                    if(rest->getNumGeometries() == 0) { delete rest; ix.g[i].reset(); dropped++; }
                    else { ix.g[i].reset(rest); ix.g[i]->getEnvelope(&ix.e[i]); }
                }
                if(ctx.args.GetBool("fill_gaps",true))
                {
                    std::vector<const OGRGeometry *> c;
                    for(auto & g : ix.g) if(g) c.push_back(g.get());
                    Geom u = UnionAll(c);
                    Geom up = Polygonal(u.get());
                    if(up)
                    {
                        OGRMultiPolygon * m = up->toMultiPolygon();
                        for(int p = 0; p < m->getNumGeometries(); p++)
                        {
                            const OGRPolygon * q = m->getGeometryRef(p);
                            for(int h = 0; h < q->getNumInteriorRings(); h++)
                            {
                                //(a copy of the ring: addRing takes a non-const ring in older GDAL versions)
                                OGRLinearRing inner(*q->getInteriorRing(h));
                                OGRPolygon hole;
                                hole.addRing(&inner);
                                if(Area(&hole) < min_area && merge(&hole,n)) gaps++;
                            }
                        }
                    }
                }
            }
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(size_t i = 0; i < n; i++)
            {
                if(!ix.g[i]) continue;
                int f = AddGeom(l,ix.g[i].get());
                if(f >= 0) CopyAttributes(ix.f[i].first,ix.f[i].second,l,f);
            }
            Named(o,"cleaned");
            ctx.Output(o,"cleaned","Clean polygons","CleanPolygons");
            ctx.result_text = std::to_string(fixed) + " made valid, " + std::to_string(overlaps) + " overlaps removed, " + std::to_string(slivers) + " slivers merged, " + std::to_string(gaps) + " gaps filled, " + std::to_string(dropped) + " shapes merged away";
            return true;
        });
    Add("GeneralizeCoverage","Generalize polygons with shared borders",geo,"Simplifies or smooths polygons that share borders without gaps or overlaps appearing (as v.generalize on a topological map): the borders are broken into arcs between the points where three or more polygons meet, every arc is generalized once and every polygon rebuilt from the same arcs. Methods: douglas (Douglas-Peucker, no point moves more than the tolerance), visvalingam (removes points of the smallest triangles, below the tolerance squared), chaikin (corner cutting) or douglas+chaikin. For polygons from a raster (Polygonize), administrative units and parcels; they must share their vertices.",
        {"v.generalize","generalize","simplify","smooth","topology","shared borders","coverage","douglas peucker","visvalingam","chaikin"},
        {ParamData("shapes","The polygons","Shapes"),ParamChoice("method","The method",{"douglas","visvalingam","chaikin","douglas+chaikin"},"douglas"),ParamNumber("tolerance","Tolerance (map units)",10.0,0.0,1e9),ParamInteger("iterations","Iterations of chaikin",2,1,8)},
        {ToolOutput("generalized","Shapes","The generalized polygons")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","polygons");
            if(s == nullptr) return false;
            Indexed ix = Index(s);
            std::vector<fhalg::Shape2> in(ix.g.size());
            for(size_t i = 0; i < ix.g.size(); i++) if(ix.g[i]) ToShape(ix.g[i].get(),in[i]);
            fhalg::CoverageOptions opt;
            opt.method = ctx.args.GetText("method","douglas");
            opt.tolerance = ctx.args.GetNumber("tolerance",10.0);
            opt.iterations = (int)(ctx.args.GetNumber("iterations",2));
            fhalg::CoverageReport rep;
            std::vector<fhalg::Shape2> out = fhalg::GeneralizeCoverage(in,opt,rep);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            size_t invalid = 0;
            for(size_t i = 0; i < out.size(); i++)
            {
                Geom g = FromShape(out[i]);
                if(!g) continue;
                if(!g->IsValid()) { invalid++; g = Valid(std::move(g)); }
                int f = AddGeom(l,g.get());
                if(f >= 0) CopyAttributes(ix.f[i].first,ix.f[i].second,l,f);
            }
            Named(o,"generalized");
            ctx.Output(o,"generalized","Generalized polygons","GeneralizeCoverage");
            ctx.result_text = std::to_string(rep.arcs) + " arcs between " + std::to_string(rep.nodes) + " nodes; vertices " + std::to_string(rep.vertices_in) + " -> " + std::to_string(rep.vertices_out) + "; " + std::to_string(rep.polygons_dropped) + " polygons and " + std::to_string(rep.rings_dropped) + " rings too small; " + std::to_string(invalid) + " repaired";
            return true;
        });
}
