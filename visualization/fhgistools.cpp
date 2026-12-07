// The registration of the tools of fhgistools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhgistools.h"
#include "../algorithms/rasteralgorithms/poisson.h"

void FHRegisterGISTools()
{
    using namespace fhgistools;
    using fhgis::Add;
    using fhgis::NeedShapes;
    using fhgis::NeedMap;
    auto optional = [](ToolParam p) { p.optional = true; return p; };
    const std::string geo = "Vector/Geoprocessing", sel = "Vector/Selection", att = "Vector/Attributes", ra = "Raster/Analysis", rc = "Raster/Conversion";

    // --- vector geoprocessing ---
    Add("Buffer","Buffer",geo,"The area within a distance of every shape (in the units of the coordinates of the shapes: meters for projected coordinates, degrees for longitude and latitude). A negative distance shrinks polygons.",
        {"buffer","zone","offset","around"},
        {ParamData("shapes","The shapes","Shapes"),ParamNumber("distance","The buffer distance (units of the coordinates)",10.0),ParamInteger("segments","Segments per quarter circle (smoothness of the rounding)",8,1,1000)},
        {ToolOutput("buffer","Shapes","The buffers")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            double d = ctx.args.GetNumber("distance",10.0);
            int seg = std::max(1,(int)(ctx.args.GetNumber("segments",8)));
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(auto & lf : Features(s))
            {
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g) continue;
                Geom b(g->Buffer(d,seg));
                int f = AddGeom(l,b.get());
                if(f >= 0) fhgis::CopyAttributes(lf.first,lf.second,l,f);
            }
            ctx.Output(o,"buffer","Buffers","Buffer");
            return true;
        });
    Add("Simplify","Simplify",geo,"Fewer vertices in lines and polygons (Douglas-Peucker): no vertex moves further than the tolerance. Keeping the topology avoids self-intersections and lost holes.",
        {"simplify","generalize","douglas","peucker","vertices"},
        {ParamData("shapes","The shapes","Shapes"),ParamNumber("tolerance","The largest distance a line may move (units of the coordinates)",1.0,0.0),ParamBool("keep_topology","Keep the topology (no self-intersections)",true)},
        {ToolOutput("simplified","Shapes","The simplified shapes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            double t = ctx.args.GetNumber("tolerance",1.0);
            bool keep = ctx.args.GetBool("keep_topology",true);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(auto & lf : Features(s))
            {
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g) continue;
                Geom r(keep? g->SimplifyPreserveTopology(t) : g->Simplify(t));
                int f = AddGeom(l,r? r.get() : g.get());
                if(f >= 0) fhgis::CopyAttributes(lf.first,lf.second,l,f);
            }
            ctx.Output(o,"simplified","Simplified shapes","Simplify");
            return true;
        });
    Add("Centroids","Centroids",geo,"The centre of mass of every shape as a point, with the attributes of the shape. With 'inside', a point that is certainly inside the shape (for odd polygons whose centroid lies outside).",
        {"centroid","center","centre","point on surface","label point"},
        {ParamData("shapes","The shapes","Shapes"),ParamBool("inside","A point inside the shape instead of the centroid",false)},
        {ToolOutput("centroids","Shapes","The points")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            bool inside = ctx.args.GetBool("inside",false);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(auto & lf : Features(s))
            {
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g || g->IsEmpty()) continue;
                OGRPoint p;
                bool ok = false;
                if(inside)
                {
                    OGRGeometryH h = OGR_G_PointOnSurface(OGRGeometry::ToHandle(g.get()));
                    if(h) { OGRGeometry * q = OGRGeometry::FromHandle(h); if(!q->IsEmpty()) { p = *q->toPoint(); ok = true; } delete q; }
                }
                if(!ok) ok = g->Centroid(&p) == OGRERR_NONE;
                if(!ok) continue;
                int f = fhgis::AddPoint(l,p.getX(),p.getY());
                fhgis::CopyAttributes(lf.first,lf.second,l,f);
            }
            ctx.Output(o,"centroids","Centroids","Centroids");
            return true;
        });
    Add("ConvexHull","Convex hull",geo,"The smallest convex polygon around every shape, or around all shapes together.",
        {"convex hull","hull","envelope","outline","minimum"},
        {ParamData("shapes","The shapes","Shapes"),ParamBool("all","One hull around all shapes",false)},
        {ToolOutput("hull","Shapes","The convex hulls")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            ShapeLayer * l = nullptr;
            if(ctx.args.GetBool("all",false))
            {
                ShapeFile * o = fhgis::NewLayerLike(s,{},l);
                OGRGeometryCollection c;
                for(auto & lf : Features(s)) { Geom g = GeomOf(lf.first->GetFeature(lf.second)); if(g) c.addGeometryDirectly(g.release()); }
                if(c.getNumGeometries() == 0) { delete o; ctx.error = "No shapes"; return false; }
                Geom h(c.ConvexHull());
                AddGeom(l,h.get());
                fhgistools::Named(o,"hull");
                ctx.Output(o,"hull","Convex hull","ConvexHull");
                return true;
            }
            ShapeFile * o = NewLike(s,l);
            for(auto & lf : Features(s))
            {
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g) continue;
                Geom h(g->ConvexHull());
                int f = AddGeom(l,h.get());
                if(f >= 0) fhgis::CopyAttributes(lf.first,lf.second,l,f);
            }
            fhgistools::Named(o,"hull");
            ctx.Output(o,"hull","Convex hulls","ConvexHull");
            return true;
        });
    Add("Dissolve","Dissolve",geo,"Merges shapes into one: all of them, or those with the same value of an attribute (one shape per value, with that value). Shared borders disappear.",
        {"dissolve","union","aggregate","group","combine"},
        {ParamData("shapes","The shapes","Shapes"),optional(ParamText("attribute","The attribute to group by (empty: all shapes into one)",""))},
        {ToolOutput("dissolved","Shapes","The merged shapes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            std::string a = Trim(ctx.args.GetText("attribute",""));
            std::map<std::string,std::vector<Geom>> groups;
            std::map<std::string,std::pair<ShapeLayer *,int>> first;
            int type = ATTRIBUTE_TYPE_STRING;
            for(auto & lf : Features(s))
            {
                std::string key;
                if(!a.empty())
                {
                    int ai = lf.first->GetAttributeIndex(a);
                    if(ai < 0) { ctx.error = "No attribute " + a; return false; }
                    key = lf.first->GetAttributeValue(ai,lf.second);
                    type = lf.first->GetAttributeType(ai);
                }
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g) continue;
                if(first.find(key) == first.end()) first[key] = lf;
                groups[key].push_back(std::move(g));
            }
            ShapeLayer * l = nullptr;
            ShapeFile * o = fhgis::NewLayerLike(s,{},l);
            if(!a.empty()) l->AddAttribute(a,type);
            for(auto & kv : groups)
            {
                OGRGeometryCollection c;
                for(auto & g : kv.second) c.addGeometryDirectly(g.release());
                Geom u(c.UnionCascaded());
                if(!u)
                {
                    OGRGeometry * acc = c.getGeometryRef(0)->clone();
                    for(int i = 1; i < c.getNumGeometries() && acc; i++) { OGRGeometry * n = acc->Union(c.getGeometryRef(i)); delete acc; acc = n; }
                    u.reset(acc);
                }
                int f = AddGeom(l,u.get());
                if(f < 0 || a.empty()) continue;
                if(type == ATTRIBUTE_TYPE_FLOAT64) l->SetFeatureAttribute(f,a,std::atof(kv.first.c_str()));
                else if(type == ATTRIBUTE_TYPE_INT32 || type == ATTRIBUTE_TYPE_INT64) l->SetFeatureAttribute(f,a,(int64_t)(std::atoll(kv.first.c_str())));
                else l->SetFeatureAttribute(f,a,kv.first);
            }
            fhgistools::Named(o,"dissolved");
            ctx.Output(o,"dissolved","Dissolved shapes","Dissolve");
            return true;
        });
    auto overlay = [](ToolContext & ctx, bool keep_inside) -> bool
    {
        ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
        ShapeFile * ov = s? NeedShapes(ctx,"overlay","overlay polygons") : nullptr;
        if(s == nullptr || ov == nullptr) return false;
        bool w = false;
        ShapeFile * o2 = Like(ov,s,w);
        Geom u = UnionOf(o2);
        fhgis::Free(o2,w);
        ShapeLayer * l = nullptr;
        ShapeFile * o = NewLike(s,l);
        OGREnvelope ue;
        if(u) u->getEnvelope(&ue);
        for(auto & lf : Features(s))
        {
            Geom g = GeomOf(lf.first->GetFeature(lf.second));
            if(!g) continue;
            Geom r;
            OGREnvelope e;
            g->getEnvelope(&e);
            bool may = u && e.Intersects(ue);
            if(keep_inside) { if(!may) continue; r.reset(g->Intersection(u.get())); }
            else r.reset(may? g->Difference(u.get()) : g->clone());
            if(!r || r->IsEmpty()) continue;
            int f = AddGeom(l,r.get());
            if(f >= 0) fhgis::CopyAttributes(lf.first,lf.second,l,f);
        }
        ctx.Output(o,keep_inside? "clipped" : "erased",keep_inside? "Clipped shapes" : "Erased shapes",keep_inside? "Clip" : "Erase");
        return true;
    };
    Add("Clip","Clip shapes",geo,"The parts of the shapes inside the overlay polygons (the attributes stay).",
        {"clip","extract","cut","overlay"},
        {ParamData("shapes","The shapes to clip","Shapes"),ParamData("overlay","The polygons to clip with","Shapes")},
        {ToolOutput("clipped","Shapes","The clipped shapes")},
        [overlay](ToolContext & ctx) { return overlay(ctx,true); });
    Add("Erase","Erase (difference)",geo,"The parts of the shapes outside the overlay polygons (the attributes stay).",
        {"erase","difference","subtract","outside","cut out"},
        {ParamData("shapes","The shapes","Shapes"),ParamData("overlay","The polygons to erase","Shapes")},
        {ToolOutput("erased","Shapes","The remaining shapes")},
        [overlay](ToolContext & ctx) { return overlay(ctx,false); });
    Add("Intersection","Intersection (overlay)",geo,"Where shapes of two sets overlap: one shape for every overlapping pair, with the attributes of both (those of the second with the prefix b_).",
        {"intersection","intersect","overlay","union attributes"},
        {ParamData("shapes","The first shapes","Shapes"),ParamData("overlay","The second shapes","Shapes")},
        {ToolOutput("intersection","Shapes","The overlapping parts")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","first shapes");
            ShapeFile * ov = s? NeedShapes(ctx,"overlay","second shapes") : nullptr;
            if(s == nullptr || ov == nullptr) return false;
            bool w = false;
            ShapeFile * o2 = Like(ov,s,w);
            Indexed b = Index(o2);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            //(the attributes of the second with b_)
            std::vector<std::pair<std::string,int>> battr;
            for(int li = 0; li < o2->GetLayerCount(); li++)
            {
                ShapeLayer * bl = o2->GetLayer(li);
                for(int k = 0; k < (int)(bl->GetAttributeCount()); k++)
                {
                    std::string n = "b_" + bl->GetAttributeName(k);
                    if(l->GetAttributeIndex(n) < 0) l->AddAttribute(n,bl->GetAttributeType(k));
                }
            }
            for(auto & lf : Features(s))
            {
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g) continue;
                OGREnvelope e;
                g->getEnvelope(&e);
                for(size_t k = 0; k < b.g.size(); k++)
                {
                    if(!e.Intersects(b.e[k]) || !g->Intersects(b.g[k].get())) continue;
                    Geom r(g->Intersection(b.g[k].get()));
                    if(!r || r->IsEmpty()) continue;
                    int f = AddGeom(l,r.get());
                    if(f < 0) continue;
                    fhgis::CopyAttributes(lf.first,lf.second,l,f);
                    ShapeLayer * bl = b.f[k].first;
                    int bf = b.f[k].second;
                    for(int a = 0; a < (int)(bl->GetAttributeCount()); a++)
                    {
                        std::string n = "b_" + bl->GetAttributeName(a);
                        int t = bl->GetAttributeType(a);
                        std::string v = bl->GetAttributeValue(a,bf);
                        if(t == ATTRIBUTE_TYPE_FLOAT64) l->SetFeatureAttribute(f,n,std::atof(v.c_str()));
                        else if(t == ATTRIBUTE_TYPE_INT32 || t == ATTRIBUTE_TYPE_INT64) l->SetFeatureAttribute(f,n,(int64_t)(std::atoll(v.c_str())));
                        else l->SetFeatureAttribute(f,n,v);
                    }
                }
            }
            fhgis::Free(o2,w);
            fhgistools::Named(o,"intersection");
            ctx.Output(o,"intersection","Intersection","Intersection");
            return true;
        });
    Add("Merge","Merge shape sets",geo,"The shapes of two sets in one (the attributes with the same name are combined; the second set is reprojected to the coordinates of the first).",
        {"merge","append","combine","join layers"},
        {ParamData("shapes","The first shapes","Shapes"),ParamData("other","The second shapes","Shapes")},
        {ToolOutput("merged","Shapes","All shapes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","first shapes");
            ShapeFile * t = s? NeedShapes(ctx,"other","second shapes") : nullptr;
            if(s == nullptr || t == nullptr) return false;
            bool w = false;
            ShapeFile * t2 = Like(t,s,w);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(int li = 0; li < t2->GetLayerCount(); li++) fhgis::AddAttributesOf(t2->GetLayer(li),l);
            for(ShapeFile * src : {s,t2})
            {
                for(auto & lf : Features(src))
                {
                    Feature * f = lf.first->GetFeature(lf.second);
                    Feature * nf = new Feature();
                    for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                    int id = l->AddFeature(nf);
                    //(attributes of the other set: empty text and 0)
                    for(int k = 0; k < (int)(l->GetAttributeCount()); k++)
                    {
                        if(lf.first->GetAttributeIndex(l->GetAttributeName(k)) >= 0) continue;
                        int t = l->GetAttributeType(k);
                        if(t == ATTRIBUTE_TYPE_STRING || t == ATTRIBUTE_TYPE_UNKNOWN) l->SetFeatureAttribute(id,l->GetAttributeName(k),std::string());
                        else l->SetFeatureAttribute(id,l->GetAttributeName(k),0.0);
                    }
                    fhgis::CopyAttributes(lf.first,lf.second,l,id);
                }
            }
            fhgis::Free(t2,w);
            fhgistools::Named(o,"merged");
            ctx.Output(o,"merged","Merged shapes","Merge");
            return true;
        });
    Add("Reproject","Reproject shapes",geo,"The shapes in other coordinates: an EPSG code (4326 longitude and latitude, 3857 web mercator, 28992 the Netherlands, 326xx UTM north, ...) or a full definition (WKT or PROJ).",
        {"reproject","transform","projection","coordinates","crs","epsg","4326"},
        {ParamData("shapes","The shapes","Shapes"),ParamText("crs","The coordinate system (EPSG code, WKT or PROJ)","4326")},
        {ToolOutput("reprojected","Shapes","The shapes in the new coordinates")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            std::string crs = Trim(ctx.args.GetText("crs","4326"));
            bool digits = !crs.empty() && std::all_of(crs.begin(),crs.end(),[](char ch){ return std::isdigit((unsigned char)(ch)) != 0; });
            GeoProjection p = digits? GeoProjection::GetFromEPSG(std::atoi(crs.c_str())) : GeoProjection::FromUserInput(crs);
            if(!p.IsValid() || p.IsGeneric()) { ctx.error = "Unknown coordinate system: " + crs; return false; }
            if(!s->GetProjection().IsValid() || s->GetProjection().IsGeneric()) { ctx.error = "The shapes have no coordinate system to reproject from"; return false; }
            ShapeFile * o = VectorWarp(s,p);
            ctx.Output(o,"reprojected","Reprojected shapes","Reproject");
            return true;
        });

    // --- selection ---
    Add("SelectByAttribute","Select by attribute",sel,"The shapes whose attributes match an expression (SQL as in QGIS: population > 1000 AND type = 'house', name LIKE 'A%', height IS NOT NULL).",
        {"select","query","filter","where","expression"},
        {ParamData("shapes","The shapes","Shapes"),ParamText("where","The expression (SQL WHERE)","")},
        {ToolOutput("selection","Shapes","The selected shapes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            std::string where = Trim(ctx.args.GetText("where",""));
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(int li = 0; li < s->GetLayerCount(); li++)
            {
                ShapeLayer * sl = s->GetLayer(li);
                std::set<int> keep;
                if(where.empty()) for(int fi = 0; fi < sl->GetFeatureCount(); fi++) keep.insert(fi);
                else
                {
                    ShapeFile one;
                    one.SetProjection(s->GetProjection());
                    //(the attributes only: the expression does not need the shapes)
                    ShapeLayer * tl = new ShapeLayer();
                    fhgis::AddAttributesOf(sl,tl);
                    for(int fi = 0; fi < sl->GetFeatureCount(); fi++) { Feature * f = new Feature(); f->AddShape(new LSMPoint(0,0)); int id = tl->AddFeature(f); fhgis::CopyAttributes(sl,fi,tl,id); }
                    one.AddLayer(tl);
                    GDALDataset * ds = MemoryOf(&one);
                    if(ds == nullptr || ds->GetLayerCount() == 0) { if(ds) GDALClose(ds); delete o; ctx.error = "No memory driver of GDAL"; return false; }
                    OGRLayer * ol = ds->GetLayer(0);
                    CPLErrorReset();
                    if(ol->SetAttributeFilter(where.c_str()) != OGRERR_NONE) { std::string e = CPLGetLastErrorMsg(); GDALClose(ds); delete o; ctx.error = "The expression is not valid: " + where + (e.empty()? "" : " (" + e + ")"); return false; }
                    ol->ResetReading();
                    //(the features in the order they were made: their FID is the number)
                    OGRFeature * f;
                    while((f = ol->GetNextFeature()) != nullptr) { keep.insert((int)(f->GetFID())); OGRFeature::DestroyFeature(f); }
                    GDALClose(ds);
                }
                for(int fi : keep)
                {
                    if(fi < 0 || fi >= sl->GetFeatureCount()) continue;
                    Feature * f = sl->GetFeature(fi);
                    Feature * nf = new Feature();
                    for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                    int id = l->AddFeature(nf);
                    fhgis::CopyAttributes(sl,fi,l,id);
                }
            }
            ctx.Output(o,"selection","Selected shapes","SelectByAttribute");
            ctx.result_text = std::to_string(l->GetFeatureCount()) + " shapes selected";
            return true;
        });
    Add("SelectByLocation","Select by location",sel,"The shapes that intersect, are within, contain or do not touch the shapes of a second set (for example the buildings in a flood zone).",
        {"select","location","spatial","intersects","within","contains","disjoint"},
        {ParamData("shapes","The shapes to select from","Shapes"),ParamData("overlay","The shapes to compare with","Shapes"),ParamChoice("relation","The spatial relation",{"intersects","within","contains","disjoint"},"intersects")},
        {ToolOutput("selection","Shapes","The selected shapes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            ShapeFile * ov = s? NeedShapes(ctx,"overlay","shapes to compare with") : nullptr;
            if(s == nullptr || ov == nullptr) return false;
            std::string rel = ctx.args.GetText("relation","intersects");
            bool w = false;
            ShapeFile * o2 = Like(ov,s,w);
            Indexed b = Index(o2);
            Geom u = rel == "within"? UnionOf(o2) : nullptr;
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(auto & lf : Features(s))
            {
                Geom g = GeomOf(lf.first->GetFeature(lf.second));
                if(!g) continue;
                OGREnvelope e;
                g->getEnvelope(&e);
                bool any = false;
                if(rel == "within") any = u && g->Within(u.get());
                else
                {
                    for(size_t k = 0; k < b.g.size() && !any; k++)
                    {
                        if(!e.Intersects(b.e[k])) continue;
                        if(rel == "contains") any = g->Contains(b.g[k].get());
                        else any = g->Intersects(b.g[k].get());
                    }
                    if(rel == "disjoint") any = !any;
                }
                if(!any) continue;
                Feature * f = lf.first->GetFeature(lf.second);
                Feature * nf = new Feature();
                for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                int id = l->AddFeature(nf);
                fhgis::CopyAttributes(lf.first,lf.second,l,id);
            }
            fhgis::Free(o2,w);
            ctx.Output(o,"selection","Selected shapes","SelectByLocation");
            ctx.result_text = std::to_string(l->GetFeatureCount()) + " shapes selected";
            return true;
        });

    // --- attributes ---
    Add("FieldCalculator","Field calculator",att,"A new attribute from an expression of the other attributes and the geometry (SQLite SQL: height * 3.5, area / 10000, CASE WHEN depth > 0.5 THEN 'deep' ELSE 'shallow' END, ST_Area(geom), round(length, 1), upper(name), ...).",
        {"field calculator","calculate","expression","new field","column","attribute"},
        {ParamData("shapes","The shapes","Shapes"),ParamText("name","The name of the new attribute","value"),ParamText("expression","The expression (SQLite SQL)","1")},
        {ToolOutput("calculated","Shapes","The shapes with the new attribute")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            std::string name = Trim(ctx.args.GetText("name","value")), ex = Trim(ctx.args.GetText("expression","1"));
            if(name.empty()) { ctx.error = "No name for the attribute"; return false; }
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(int li = 0; li < s->GetLayerCount(); li++)
            {
                ShapeLayer * sl = s->GetLayer(li);
                ShapeFile one;
                one.SetProjection(s->GetProjection());
                ShapeLayer * tl = new ShapeLayer();
                fhgis::AddAttributesOf(sl,tl);
                //(the number of the feature, to match the rows of the result)
                tl->AddAttribute("fh_row__",ATTRIBUTE_TYPE_INT32);
                for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                {
                    Feature * f = sl->GetFeature(fi);
                    Feature * nf = new Feature();
                    for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                    int id = tl->AddFeature(nf);
                    fhgis::CopyAttributes(sl,fi,tl,id);
                    tl->SetFeatureAttribute(id,"fh_row__",(int64_t)(fi));
                }
                one.AddLayer(tl);
                GDALDataset * ds = MemoryOf(&one);
                if(ds == nullptr || ds->GetLayerCount() == 0) { if(ds) GDALClose(ds); delete o; ctx.error = "No memory driver of GDAL"; return false; }
                std::string lname = ds->GetLayer(0)->GetName();
                std::string geomcol = ds->GetLayer(0)->GetGeometryColumn();
                //(the geometry as geom in SQLite, as in the description; FID in the order of the features)
                std::string sql = "SELECT fh_row__ AS __fid, (" + ex + ") AS \"__value\" FROM \"" + lname + "\"";
                std::string sqlite = "SELECT fh_row__ AS __fid, (" + ex + ") AS \"__value\" FROM (SELECT *, " + (geomcol.empty()? std::string("GEOMETRY") : "\"" + geomcol + "\"") + " AS geom FROM \"" + lname + "\")";
                CPLErrorReset();
                CPLPushErrorHandler(CPLQuietErrorHandler);
                OGRLayer * res = ds->ExecuteSQL(sqlite.c_str(),nullptr,"SQLite");
                if(res == nullptr) res = ds->ExecuteSQL(sql.c_str(),nullptr,"SQLite");
                if(res == nullptr) res = ds->ExecuteSQL(sql.c_str(),nullptr,nullptr);
                CPLPopErrorHandler();
                if(res == nullptr) { std::string e = CPLGetLastErrorMsg(); GDALClose(ds); delete o; ctx.error = "The expression is not valid: " + ex + (e.empty()? "" : " (" + e + ")"); return false; }
                int vf = res->GetLayerDefn()->GetFieldIndex("__value");
                int ff = res->GetLayerDefn()->GetFieldIndex("__fid");
                OGRFieldType t = vf >= 0? res->GetLayerDefn()->GetFieldDefn(vf)->GetType() : OFTString;
                int atype = t == OFTReal? ATTRIBUTE_TYPE_FLOAT64 : (t == OFTInteger? ATTRIBUTE_TYPE_INT32 : (t == OFTInteger64? ATTRIBUTE_TYPE_INT64 : ATTRIBUTE_TYPE_STRING));
                if(l->GetAttributeIndex(name) < 0) l->AddAttribute(name,atype);
                std::map<int,OGRFeature *> rows;
                res->ResetReading();
                OGRFeature * f;
                int k = 0;
                while((f = res->GetNextFeature()) != nullptr) { int id = ff >= 0? f->GetFieldAsInteger(ff) : k; rows[id] = f; k++; }
                for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
                {
                    Feature * sf = sl->GetFeature(fi);
                    Feature * nf = new Feature();
                    for(int q = 0; q < sf->GetShapeCount(); q++) if(sf->GetShape(q)) nf->AddShape(sf->GetShape(q)->Copy());
                    int id = l->AddFeature(nf);
                    fhgis::CopyAttributes(sl,fi,l,id);
                    auto it = rows.find(fi);
                    if(it == rows.end() || vf < 0 || !it->second->IsFieldSetAndNotNull(vf)) continue;
                    if(atype == ATTRIBUTE_TYPE_FLOAT64) l->SetFeatureAttribute(id,name,it->second->GetFieldAsDouble(vf));
                    else if(atype == ATTRIBUTE_TYPE_INT32 || atype == ATTRIBUTE_TYPE_INT64) l->SetFeatureAttribute(id,name,(int64_t)(it->second->GetFieldAsInteger64(vf)));
                    else l->SetFeatureAttribute(id,name,std::string(it->second->GetFieldAsString(vf)));
                }
                for(auto & kv : rows) OGRFeature::DestroyFeature(kv.second);
                ds->ReleaseResultSet(res);
                GDALClose(ds);
            }
            ctx.Output(o,"calculated","Shapes with " + name,"FieldCalculator");
            return true;
        });
    Add("GeometryAttributes","Geometry attributes",att,"Adds the area and perimeter of polygons, the length of lines and the x and y of the centroid as attributes (area, length, cx, cy; units of the coordinates; reproject to meters first for shapes in longitude and latitude).",
        {"area","length","perimeter","coordinates","measure","geometry"},
        {ParamData("shapes","The shapes","Shapes")},
        {ToolOutput("measured","Shapes","The shapes with area, length, x and y")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(const char * a : {"area","length","cx","cy"}) if(l->GetAttributeIndex(a) < 0) l->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
            for(auto & lf : Features(s))
            {
                Feature * f = lf.first->GetFeature(lf.second);
                Feature * nf = new Feature();
                for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                int id = l->AddFeature(nf);
                fhgis::CopyAttributes(lf.first,lf.second,l,id);
                Geom g = GeomOf(f);
                double area = 0, perim = 0, len = 0, x = std::nan(""), y = std::nan("");
                if(g)
                {
                    area = OGR_G_Area(OGRGeometry::ToHandle(g.get()));
                    std::vector<const OGRGeometry *> parts;
                    Parts(g.get(),parts);
                    for(const OGRGeometry * p : parts)
                    {
                        OGRwkbGeometryType t = wkbFlatten(p->getGeometryType());
                        if(t == wkbLineString || t == wkbMultiLineString) len += OGR_G_Length(OGRGeometry::ToHandle(const_cast<OGRGeometry *>(p)));
                        else if(t == wkbPolygon || t == wkbMultiPolygon)
                        {
                            Geom bd(p->Boundary());
                            if(bd) perim += OGR_G_Length(OGRGeometry::ToHandle(bd.get()));
                        }
                    }
                    OGRPoint c;
                    if(g->Centroid(&c) == OGRERR_NONE && !c.IsEmpty()) { x = c.getX(); y = c.getY(); }
                }
                //(length: the perimeter of polygons, the length of lines)
                l->SetFeatureAttribute(id,"area",area);
                l->SetFeatureAttribute(id,"length",perim + len);
                l->SetFeatureAttribute(id,"cx",x);
                l->SetFeatureAttribute(id,"cy",y);
            }
            ctx.Output(o,"measured","Shapes with geometry attributes","GeometryAttributes");
            return true;
        });
    Add("RasterValuesToShapes","Raster values to shapes",att,"Gives every shape an attribute with a value of a map: at its middle (the point, the middle of a line along it, the centroid of a polygon or a point inside it), or a statistic of all cells it covers (the cells inside a polygon, along a line, under the points): mean, minimum, maximum, median, standard deviation, sum or count. For example the ground height of buildings from an elevation model, to stand them up in 3D (layer style, Stand up in 3D: Elevation).",
        {"sample","extract","values","raster to vector","zonal","point values","drape","elevation","height","attribute from raster"},
        {ParamData("shapes","The shapes","Shapes"),ParamData("map","The map with the values","Map"),
         ParamChoice("where","Where: the middle of every shape, or all cells it covers",{"middle","all cells"},"middle"),
         ShownIf(ParamChoice("statistic","All cells: the statistic of their values",{"mean","min","max","median","sd","sum","count"},"mean"),"where=all cells"),
         ParamText("attribute","The name of the new attribute (an attribute of that name gets the new values)","value"),
         ParamNumber("add","A number added to every value (for example the height of the shapes above the ground)",0.0,-1e9,1e9)},
        {ToolOutput("sampled","Shapes","The shapes with the values")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            GeoMapf * m = s? NeedMap(ctx,"map","map") : nullptr;
            if(s == nullptr || m == nullptr) return false;
            bool all = ctx.args.GetText("where","middle") != "middle";
            std::string stat = ctx.args.GetText("statistic","mean");
            std::string attr = ctx.args.GetText("attribute","value");
            if(attr.empty()) attr = "value";
            double add = ctx.args.GetNumber("add",0.0);
            //the shapes in the coordinates of the map to sample them (the output keeps their own)
            bool warped = false;
            ShapeFile * sw = fhgis::LikeMap(s,m,warped);
            const int R = m->nrRows(), C = m->nrCols();
            const double x0 = m->west(), y0 = m->north(), dx = m->cellSizeX(), dy = m->cellSizeY();
            auto rc = [&](double x, double y, int & r, int & c) -> bool
            {
                c = (int)(std::floor((x - x0)/dx));
                r = (int)(std::floor((y - y0)/dy));
                return r >= 0 && c >= 0 && r < R && c < C;
            };
            auto val = [&](int r, int c, double & v) -> bool
            {
                float f = m->data[r][c];
                if(pcr::isMV(f) || !std::isfinite(f)) return false;
                v = f;
                return true;
            };
            auto at = [&](double x, double y, double & v) -> bool
            {
                int r = 0, c = 0;
                return rc(x,y,r,c) && val(r,c,v);
            };
            //the cells inside a polygon (centers inside: even-odd over all its rings), the cells along lines, the cells
            //of points
            auto cells_of = [&](const OGRGeometry * g, std::set<long long> & cells)
            {
                std::vector<const OGRGeometry *> parts;
                Parts(g,parts);
                for(const OGRGeometry * p : parts)
                {
                    OGRwkbGeometryType t = wkbFlatten(p->getGeometryType());
                    if(t == wkbPoint)
                    {
                        const OGRPoint * pt = p->toPoint();
                        int r = 0, c = 0;
                        if(rc(pt->getX(),pt->getY(),r,c)) cells.insert((long long)(r) * C + c);
                    }else if(t == wkbLineString || t == wkbLinearRing)
                    {
                        const OGRLineString * ls = p->toLineString();
                        double stepl = 0.5 * std::min(std::fabs(dx),std::fabs(dy));
                        for(int i = 0; i + 1 < ls->getNumPoints(); i++)
                        {
                            double ax = ls->getX(i), ay = ls->getY(i), bx = ls->getX(i + 1), by = ls->getY(i + 1);
                            double len = std::hypot(bx - ax,by - ay);
                            int n = std::max(1,(int)(std::ceil(len/stepl)));
                            for(int k = 0; k <= n; k++)
                            {
                                double f = (double)(k)/n;
                                int r = 0, c = 0;
                                if(rc(ax + (bx - ax) * f,ay + (by - ay) * f,r,c)) cells.insert((long long)(r) * C + c);
                            }
                        }
                    }else if(t == wkbPolygon)
                    {
                        const OGRPolygon * pg = p->toPolygon();
                        std::vector<const OGRLinearRing *> rings;
                        if(pg->getExteriorRing()) rings.push_back(pg->getExteriorRing());
                        for(int i = 0; i < pg->getNumInteriorRings(); i++) rings.push_back(pg->getInteriorRing(i));
                        OGREnvelope e;
                        pg->getEnvelope(&e);
                        int ca = (int)(std::floor((e.MinX - x0)/dx)), cb = (int)(std::floor((e.MaxX - x0)/dx));
                        int ra = (int)(std::floor((e.MaxY - y0)/dy)), rb = (int)(std::floor((e.MinY - y0)/dy));
                        if(ca > cb) std::swap(ca,cb);
                        if(ra > rb) std::swap(ra,rb);
                        ca = std::max(0,ca); cb = std::min(C - 1,cb); ra = std::max(0,ra); rb = std::min(R - 1,rb);
                        for(int r = ra; r <= rb; r++)
                        {
                            double py = y0 + (r + 0.5) * dy;
                            //(the crossings of the row of cell centers with the edges of the rings)
                            std::vector<double> xs;
                            for(const OGRLinearRing * ring : rings)
                            {
                                int np = ring->getNumPoints();
                                for(int i = 0; i + 1 < np; i++)
                                {
                                    double ay = ring->getY(i), by = ring->getY(i + 1);
                                    if((ay <= py && by > py) || (by <= py && ay > py))
                                    {
                                        double ax = ring->getX(i), bx = ring->getX(i + 1);
                                        xs.push_back(ax + (py - ay)/(by - ay) * (bx - ax));
                                    }
                                }
                            }
                            std::sort(xs.begin(),xs.end());
                            for(size_t i = 0; i + 1 < xs.size(); i += 2)
                            {
                                for(int c = std::max(ca,(int)(std::ceil((xs[i] - x0)/dx - 0.5))); c <= cb; c++)
                                {
                                    double px = x0 + (c + 0.5) * dx;
                                    if(px > xs[i + 1]) break;
                                    if(px >= xs[i]) cells.insert((long long)(r) * C + c);
                                }
                            }
                        }
                    }
                }
            };
            //the middle of a shape: the point, the middle along a line, the centroid of a polygon (a point inside it
            //when the centroid is outside)
            auto middle = [&](const OGRGeometry * g, double & x, double & y) -> bool
            {
                OGRwkbGeometryType t = wkbFlatten(g->getGeometryType());
                if(t == wkbLineString)
                {
                    const OGRLineString * ls = g->toLineString();
                    OGRPoint p;
                    ls->Value(ls->get_Length() * 0.5,&p);
                    x = p.getX();
                    y = p.getY();
                    return true;
                }
                if(t == wkbMultiLineString)
                {
                    //(the middle of the longest line)
                    const OGRMultiLineString * ml = g->toMultiLineString();
                    const OGRLineString * best = nullptr;
                    for(int i = 0; i < ml->getNumGeometries(); i++)
                    {
                        const OGRLineString * ls = ml->getGeometryRef(i);
                        if(best == nullptr || ls->get_Length() > best->get_Length()) best = ls;
                    }
                    if(best == nullptr) return false;
                    OGRPoint p;
                    best->Value(best->get_Length() * 0.5,&p);
                    x = p.getX();
                    y = p.getY();
                    return true;
                }
                OGRPoint p;
                if(g->Centroid(&p) != OGRERR_NONE || p.IsEmpty()) return false;
                if((t == wkbPolygon || t == wkbMultiPolygon) && !p.Within(g))
                {
                    OGRGeometryH h = OGR_G_PointOnSurface(OGRGeometry::ToHandle(const_cast<OGRGeometry *>(g)));
                    if(h)
                    {
                        OGRGeometry * q = OGRGeometry::FromHandle(h);
                        if(!q->IsEmpty()) p = *q->toPoint();
                        delete q;
                    }
                }
                x = p.getX();
                y = p.getY();
                return true;
            };
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            if(l->GetAttributeIndex(attr) < 0) l->AddAttribute(attr,ATTRIBUTE_TYPE_FLOAT64);
            std::vector<std::pair<ShapeLayer *,int>> fs = Features(s), fw = Features(sw);
            int done = 0, none = 0;
            for(size_t i = 0; i < fs.size(); i++)
            {
                if(i % 256 == 0 && !fhgis::Tick((double)(i)/std::max<size_t>(1,fs.size()))) break;
                Feature * f = fs[i].first->GetFeature(fs[i].second);
                Feature * nf = new Feature();
                for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                int id = l->AddFeature(nf);
                fhgis::CopyAttributes(fs[i].first,fs[i].second,l,id);
                double v = std::nan("");
                Geom g = i < fw.size()? GeomOf(fw[i].first->GetFeature(fw[i].second)) : nullptr;
                if(g && !g->IsEmpty())
                {
                    double x = 0.0, y = 0.0, z = 0.0;
                    if(!all)
                    {
                        if(middle(g.get(),x,y) && at(x,y,z)) v = z;
                    }else
                    {
                        std::set<long long> cells;
                        cells_of(g.get(),cells);
                        std::vector<double> vs;
                        for(long long k : cells)
                        {
                            if(val((int)(k/C),(int)(k % C),z)) vs.push_back(z);
                        }
                        //(a shape smaller than a cell: the cell of its middle)
                        if(vs.empty() && middle(g.get(),x,y) && at(x,y,z)) vs.push_back(z);
                        v = fhstats::Statistic(fhstats::Summarize(std::move(vs)),stat);
                    }
                }
                if(std::isfinite(v))
                {
                    //(a height added to values, not to counts, spreads or sums)
                    if(!all || (stat != "count" && stat != "sd" && stat != "sum")) v += add;
                    done++;
                }else
                {
                    none++;
                }
                l->SetFeatureAttribute(id,attr,v);
            }
            fhgis::Free(sw,warped);
            ctx.Log(std::to_string(done) + " shapes with a value of the map" + (none > 0? ", " + std::to_string(none) + " without (outside the map or only missing cells)" : std::string()));
            fhgistools::Named(o,"sampled");
            ctx.Output(o,"sampled","Shapes with " + attr + " of the map","RasterValuesToShapes");
            return true;
        });
    Add("SpatialJoin","Join attributes by location",att,"Gives every shape the attributes of the first shape of a second set that it intersects (with the prefix j_), for example the name of the district of every building.",
        {"spatial join","join","attributes","location","point in polygon"},
        {ParamData("shapes","The shapes that get the attributes","Shapes"),ParamData("join","The shapes with the attributes","Shapes")},
        {ToolOutput("joined","Shapes","The shapes with the joined attributes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            ShapeFile * j = s? NeedShapes(ctx,"join","shapes with the attributes") : nullptr;
            if(s == nullptr || j == nullptr) return false;
            bool w = false;
            ShapeFile * j2 = Like(j,s,w);
            Indexed b = Index(j2);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            for(int li = 0; li < j2->GetLayerCount(); li++)
            {
                ShapeLayer * jl = j2->GetLayer(li);
                for(int k = 0; k < (int)(jl->GetAttributeCount()); k++) { std::string n = "j_" + jl->GetAttributeName(k); if(l->GetAttributeIndex(n) < 0) l->AddAttribute(n,jl->GetAttributeType(k)); }
            }
            int joined = 0;
            for(auto & lf : Features(s))
            {
                Feature * f = lf.first->GetFeature(lf.second);
                Feature * nf = new Feature();
                for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                int id = l->AddFeature(nf);
                fhgis::CopyAttributes(lf.first,lf.second,l,id);
                Geom g = GeomOf(f);
                if(!g) continue;
                OGREnvelope e;
                g->getEnvelope(&e);
                for(size_t k = 0; k < b.g.size(); k++)
                {
                    if(!e.Intersects(b.e[k]) || !g->Intersects(b.g[k].get())) continue;
                    ShapeLayer * jl = b.f[k].first;
                    for(int a = 0; a < (int)(jl->GetAttributeCount()); a++)
                    {
                        std::string n = "j_" + jl->GetAttributeName(a);
                        int t = jl->GetAttributeType(a);
                        std::string v = jl->GetAttributeValue(a,b.f[k].second);
                        if(t == ATTRIBUTE_TYPE_FLOAT64) l->SetFeatureAttribute(id,n,std::atof(v.c_str()));
                        else if(t == ATTRIBUTE_TYPE_INT32 || t == ATTRIBUTE_TYPE_INT64) l->SetFeatureAttribute(id,n,(int64_t)(std::atoll(v.c_str())));
                        else l->SetFeatureAttribute(id,n,v);
                    }
                    joined++;
                    break;
                }
            }
            fhgis::Free(j2,w);
            fhgistools::Named(o,"joined");
            ctx.Output(o,"joined","Joined shapes","SpatialJoin");
            ctx.result_text = std::to_string(joined) + " shapes joined";
            return true;
        });
    Add("NearestDistance","Distance to the nearest shape",att,"Adds the distance from every shape to the nearest shape of a second set (attribute dist_nearest, units of the coordinates), for example the distance of houses to the river.",
        {"distance","nearest","proximity","closest","near"},
        {ParamData("shapes","The shapes","Shapes"),ParamData("other","The shapes to measure to","Shapes")},
        {ToolOutput("distance","Shapes","The shapes with dist_nearest")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            ShapeFile * t = s? NeedShapes(ctx,"other","shapes to measure to") : nullptr;
            if(s == nullptr || t == nullptr) return false;
            bool w = false;
            ShapeFile * t2 = Like(t,s,w);
            Indexed b = Index(t2);
            ShapeLayer * l = nullptr;
            ShapeFile * o = NewLike(s,l);
            if(l->GetAttributeIndex("dist_nearest") < 0) l->AddAttribute("dist_nearest",ATTRIBUTE_TYPE_FLOAT64);
            for(auto & lf : Features(s))
            {
                Feature * f = lf.first->GetFeature(lf.second);
                Feature * nf = new Feature();
                for(int k = 0; k < f->GetShapeCount(); k++) if(f->GetShape(k)) nf->AddShape(f->GetShape(k)->Copy());
                int id = l->AddFeature(nf);
                fhgis::CopyAttributes(lf.first,lf.second,l,id);
                Geom g = GeomOf(f);
                double best = std::nan("");
                if(g)
                {
                    OGREnvelope e;
                    g->getEnvelope(&e);
                    //(the nearest envelopes first; stop when an envelope is farther than the best)
                    std::vector<std::pair<double,size_t>> order;
                    for(size_t k = 0; k < b.g.size(); k++)
                    {
                        double ddx = std::max({0.0,b.e[k].MinX - e.MaxX,e.MinX - b.e[k].MaxX}), ddy = std::max({0.0,b.e[k].MinY - e.MaxY,e.MinY - b.e[k].MaxY});
                        order.push_back({std::hypot(ddx,ddy),k});
                    }
                    std::sort(order.begin(),order.end());
                    for(auto & ok : order)
                    {
                        if(std::isfinite(best) && ok.first > best) break;
                        double d = g->Distance(b.g[ok.second].get());
                        if(d >= 0 && (!std::isfinite(best) || d < best)) best = d;
                    }
                }
                l->SetFeatureAttribute(id,"dist_nearest",best);
            }
            fhgis::Free(t2,w);
            fhgistools::Named(o,"distance");
            ctx.Output(o,"distance","Shapes with the distance to the nearest shape","NearestDistance");
            return true;
        });

    // --- raster conversion and analysis ---
    Add("Contours","Contour lines",rc,"Lines of equal value (contour lines of an elevation model, isolines of any map) every interval, starting at a base value; attribute value.",
        {"contour","isoline","isolines","elevation lines","height lines"},
        {ParamData("map","The map","Map"),ParamNumber("interval","The interval between the lines",10.0,0.0),ParamNumber("base","A value that has a line",0.0)},
        {ToolOutput("contours","Shapes","The contour lines")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            double iv = ctx.args.GetNumber("interval",10.0);
            if(iv <= 0) { ctx.error = "The interval must be larger than 0"; return false; }
            GDALDataset * rd = RasterMemory(m);
            OGRLayer * lay = nullptr;
            GDALDataset * vd = rd? VectorMemory(m->projectionstring(),wkbLineString,lay) : nullptr;
            if(rd == nullptr || vd == nullptr) { if(rd) GDALClose(rd); ctx.error = "No memory driver of GDAL"; return false; }
            OGRFieldDefn fid("id",OFTInteger), fv("value",OFTReal);
            if(lay->CreateField(&fid) != OGRERR_NONE || lay->CreateField(&fv) != OGRERR_NONE)
            {
                GDALClose(vd); GDALClose(rd); ctx.error = "Could not make the fields of the contour lines"; return false;
            }
            CPLErr e = GDALContourGenerate(GDALRasterBand::ToHandle(rd->GetRasterBand(1)),iv,ctx.args.GetNumber("base",0.0),0,nullptr,TRUE,-FLT_MAX,OGRLayer::ToHandle(lay),0,1,nullptr,nullptr);
            ShapeFile * o = e == CE_None? ShapesOf(vd,m) : nullptr;
            GDALClose(vd);
            GDALClose(rd);
            if(o == nullptr) { ctx.error = "No contour lines"; return false; }
            fhgistools::Named(o,"contours");
            ctx.Output(o,"contours","Contour lines","Contours");
            return true;
        });
    Add("Polygonize","Raster to polygons",rc,"Polygons of the connected areas of cells with the same value (classes, flooded areas, land use); attribute value. Continuous values are rounded to whole numbers first unless they are classes already.",
        {"polygonize","raster to vector","vectorize","polygons","areas"},
        {ParamData("map","The map (classes)","Map"),ParamBool("eight","Cells that touch at a corner are connected",false)},
        {ToolOutput("polygons","Shapes","The polygons")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            //(whole numbers in an integer band; missing values masked)
            std::unique_ptr<GeoMapf> r(m->GetCopy());
            for(int a = 0; a < r->nrRows(); a++) for(int b = 0; b < r->nrCols(); b++) { float v = r->data[a][b]; if(!fhgis::IsMV(v)) r->data[a][b] = std::round(v); }
            GDALDataset * rd = RasterMemory(r.get(),GDT_Int32);
            OGRLayer * lay = nullptr;
            GDALDataset * vd = rd? VectorMemory(m->projectionstring(),wkbPolygon,lay) : nullptr;
            if(rd == nullptr || vd == nullptr) { if(rd) GDALClose(rd); ctx.error = "No memory driver of GDAL"; return false; }
            OGRFieldDefn fv("value",OFTReal);
            if(lay->CreateField(&fv) != OGRERR_NONE)
            {
                GDALClose(vd); GDALClose(rd); ctx.error = "Could not make the field of the polygons"; return false;
            }
            char ** opt = nullptr;
            if(ctx.args.GetBool("eight",false)) opt = CSLSetNameValue(opt,"8CONNECTED","8");
            GDALRasterBand * band = rd->GetRasterBand(1);
            CPLErr e = GDALPolygonize(GDALRasterBand::ToHandle(band),GDALRasterBand::ToHandle(band->GetMaskBand()),OGRLayer::ToHandle(lay),0,opt,nullptr,nullptr);
            CSLDestroy(opt);
            ShapeFile * o = e == CE_None? ShapesOf(vd,m) : nullptr;
            GDALClose(vd);
            GDALClose(rd);
            if(o == nullptr) { ctx.error = "No polygons"; return false; }
            fhgistools::Named(o,"polygons");
            ctx.Output(o,"polygons","Polygons","Polygonize");
            return true;
        });
    Add("Sieve","Sieve (remove small areas)",ra,"Areas of connected cells with the same value that are smaller than a number of cells get the value of their largest neighbour (cleans noisy classifications and flood maps).",
        {"sieve","small areas","clean","majority","noise"},
        {ParamData("map","The map (classes)","Map"),ParamInteger("cells","The smallest area that stays (cells)",10,1,100000000),ParamBool("eight","Cells that touch at a corner are connected",true)},
        {ToolOutput("sieved","Map","The cleaned map")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            ctx.Output(fhgistools::Sieve(m,(int)(ctx.args.GetNumber("cells",10)),ctx.args.GetBool("eight",true)),"sieved","Sieved map","Sieve");
            return true;
        });
    Add("PoissonSolve","Poisson equation",ra,"Solves the Poisson equation laplacian(u) = f on the grid: u is known (fixed) where the map fixed has values, f (source, in units of u per m²) is a map or a number, and no flow crosses the edge of the domain (the cells of domain, or of fixed and source). With f = 0 (the Laplace equation) u is the smoothest surface through the known cells: a harmonic fill of gaps, a potential between boundaries. With a source: the groundwater head of a recharge (f = -recharge / transmissivity), a pressure, a temperature in steady state. Conjugate gradients, coarse to fine.",
        {"poisson","laplace","harmonic","pde","solver","potential","groundwater","fill","interpolate","steady state","diffusion"},
        {ParamData("fixed","Known values (missing: to solve)","Map"),ParamData("source","The source f (units of u per m²)","Map",true),ParamNumber("source_value","Or f as a number",0.0),
         ParamData("domain","The domain (cells with a value; empty: fixed and source)","Map",true),ParamNumber("tolerance","Relative residual to reach",1e-6,1e-14,0.1),ParamInteger("iterations","Iterations at most",5000,1,1000000)},
        {ToolOutput("solution","Map","The solution u")},
        [](ToolContext & ctx)
        {
            GeoMapf * fx = fhgis::NeedMap(ctx,"fixed","known values");
            if(fx == nullptr) return false;
            GeoMapf * src = ctx.args.GetData<GeoMapf>("source"), * dom = ctx.args.GetData<GeoMapf>("domain");
            for(GeoMapf * m : {src,dom}) if(m && !fhgis::SameGrid(m,fx)) { ctx.error = "The maps need the rows and columns of the known values"; return false; }
            PoissonProblem p;
            p.rows = fx->nrRows(); p.cols = fx->nrCols();
            fhgis::CellMeters(fx,p.dx,p.dy);
            size_t N = (size_t)(p.rows) * p.cols;
            p.domain.assign(N,0); p.fixed.assign(N,0); p.value.assign(N,0.0); p.f.assign(N,ctx.args.GetNumber("source_value",0.0));
            double sum = 0.0; size_t nf = 0;
            for(int r = 0; r < p.rows; r++) for(int c = 0; c < p.cols; c++)
            {
                size_t i = (size_t)(r) * p.cols + c;
                float v = fx->data[r][c];
                bool known = !fhgis::IsMV(v);
                if(known) { p.fixed[i] = 1; p.value[i] = v; sum += v; nf++; }
                if(src && !fhgis::IsMV(src->data[r][c])) p.f[i] = src->data[r][c];
                p.domain[i] = dom? !fhgis::IsMV(dom->data[r][c]) : (known || (src && !fhgis::IsMV(src->data[r][c])) || (!src && !dom));
            }
            //(a first guess: the mean of the known values)
            double mean = nf > 0? sum / nf : 0.0;
            for(size_t i = 0; i < N; i++) if(!p.fixed[i]) p.value[i] = mean;
            PoissonResult res = PoissonSolve(p,ctx.args.GetNumber("tolerance",1e-6),(int)(ctx.args.GetNumber("iterations",5000)),[&ctx](int it) { ctx.Progress(std::min(0.95,it / 2000.0)); return !ctx.Cancelled(); });
            GeoMapf * o = fhgis::NewMV(fx);
            for(int r = 0; r < p.rows; r++) for(int c = 0; c < p.cols; c++) { size_t i = (size_t)(r) * p.cols + c; if(p.domain[i]) o->data[r][c] = (float)(res.u[i]); }
            char b[160];
            std::snprintf(b,sizeof(b),"%d iterations, relative residual %.2g%s",res.iterations,res.residual,nf == 0? " (no known values: the solution is known up to a constant)" : "");
            ctx.Log(b);
            ctx.result_text = b;
            ctx.Output(o,"solution","Solution","PoissonSolve");
            return true;
        });

    Add("Proximity","Proximity (distance to cells)",ra,"The distance of every cell to the nearest cell with one of the given values (or any value that is not 0 and not missing): the distance to rivers, roads or buildings in a grid. In the units of the coordinates. Methods: exact (Euclidean); fast sweeping (the eikonal equation in sweeps over the grid, within about a cell); jump flooding (log2 passes in which every cell looks at the nearest cells known k cells away, k halving; nearly always exact, and on the GPU when there is one).",
        {"proximity","distance","euclidean","buffer raster","distance map","distance transform","jump flooding","fast sweeping"},
        {ParamData("map","The map with the target cells","Map"),optional(ParamText("values","The values of the target cells (empty: every value that is not 0)","")),ParamNumber("max_distance","The largest distance (0: no limit)",0.0,0.0),
         ParamChoice("method","How the distance is found",{"exact","fast sweeping","jump flooding"},"exact"),ShownIf(ParamBool("gpu","On the GPU when there is one",true),"method=jump flooding")},
        {ToolOutput("distance","Map","The distance")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            std::vector<double> vals = fhgis::Numbers(ctx.args.GetText("values",""));
            int R = m->nrRows(), C = m->nrCols();
            std::vector<char> t((size_t)(R) * C,0);
            bool any = false;
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                float v = m->data[r][c];
                if(fhgis::IsMV(v)) continue;
                bool is = vals.empty()? v != 0.0f : InList(vals,v);
                t[(size_t)(r) * C + c] = is;
                any = any || is;
            }
            if(!any) { ctx.error = "No target cells"; return false; }
            double mx = ctx.args.GetNumber("max_distance",0.0);
            double dx = std::fabs(m->cellSizeX()), dy = std::fabs(m->cellSizeY());
            std::string method = ctx.args.GetText("method","exact");
            //the distance of every cell (negative: beyond the largest distance)
            std::vector<float> d;
            if(method == "fast sweeping")
            {
                d = griddist::SweepDistance(t,R,C,dx,dy);
            }else if(method == "jump flooding")
            {
                std::vector<int> nearest;
                std::string device;
                d = fhdist::JumpFlood(t,R,C,dx,dy,ctx.args.GetBool("gpu",true),nearest,device);
                ctx.Log("Jump flooding on the " + device);
            }else
            {
                //exact: GDAL (the target cells 1, the others 0), else our own exact transform
                if(!GdalProximity(m,t,mx,d)) d = griddist::ExactDistance(t,R,C,dx,dy);
            }
            GeoMapf * o = m->GetCopy0();
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                float v = d[(size_t)(r) * C + c];
                if(v < 0.0f || (mx > 0 && v > mx)) pcr::setMV(o->data[r][c]);
                else o->data[r][c] = v;
            }
            ctx.Output(o,"distance","Distance to the cells","Proximity");
            return true;
        });
    Add("Viewshed","Viewshed",ra,"The cells that can be seen from an observer above the terrain (1 visible, 0 not), for a target at a height above the terrain; within a largest distance. The observer in the coordinates of the elevation model.",
        {"viewshed","visibility","line of sight","view","observer"},
        {ParamData("dem","The elevation model","Map"),ParamNumber("x","X of the observer (coordinates of the elevation model)",0.0),ParamNumber("y","Y of the observer",0.0),
         ParamNumber("observer_height","Height of the observer above the terrain",1.7,0.0,1e5,"m"),ParamNumber("target_height","Height of what is seen above the terrain",0.0,0.0,1e5,"m"),ParamNumber("max_distance","The largest distance (0: no limit)",0.0,0.0)},
        {ToolOutput("viewshed","Map","1 visible, 0 not visible")},
        [](ToolContext & ctx)
        {
            GeoMapf * dem = NeedMap(ctx,"dem","elevation model");
            if(dem == nullptr) return false;
            int r, c;
            if(!fhgis::CellOf(dem,ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0),r,c)) { ctx.error = "The observer is outside the elevation model"; return false; }
            if(fhgis::IsMV(dem->data[r][c])) { ctx.error = "The elevation model has no value at the observer"; return false; }
            GDALDataset * rd = RasterMemory(dem);
            if(rd == nullptr) { ctx.error = "No memory driver of GDAL"; return false; }
            GDALDatasetH vh = GDALViewshedGenerate(GDALRasterBand::ToHandle(rd->GetRasterBand(1)),"MEM","",nullptr,ctx.args.GetNumber("x",0.0),ctx.args.GetNumber("y",0.0),
                                                   ctx.args.GetNumber("observer_height",1.7),ctx.args.GetNumber("target_height",0.0),1.0,0.0,0.0,0.0,0.85714,GVM_Edge,ctx.args.GetNumber("max_distance",0.0),
                                                   nullptr,nullptr,GVOT_NORMAL,nullptr);
            GeoMapf * v = dem->GetCopy0();
            if(vh)
            {
                GDALDataset * vd = GDALDataset::FromHandle(vh);
                std::vector<float> row((size_t)(v->nrCols()));
                for(int a = 0; a < v->nrRows(); a++)
                {
                    if(vd->GetRasterBand(1)->RasterIO(GF_Read,0,a,v->nrCols(),1,row.data(),v->nrCols(),1,GDT_Float32,0,0) != CE_None) break;
                    for(int b = 0; b < v->nrCols(); b++) v->data[a][b] = row[(size_t)(b)] > 0.5f? 1.0f : 0.0f;
                }
                GDALClose(vh);
            }
            else fhvis::Viewshed(dem,r,c,ctx.args.GetNumber("observer_height",1.7),ctx.args.GetNumber("target_height",0.0),ctx.args.GetNumber("max_distance",0.0),v);
            GDALClose(rd);
            for(int a = 0; a < v->nrRows(); a++) for(int b = 0; b < v->nrCols(); b++) { if(fhgis::IsMV(dem->data[a][b])) pcr::setMV(v->data[a][b]); else if(fhgis::IsMV(v->data[a][b])) v->data[a][b] = 0.0f; }
            ctx.Output(v,"viewshed","Viewshed","Viewshed");
            return true;
        });
    Add("Reclassify","Reclassify",ra,"New values for ranges of values: a table of lines 'from to value' (from inclusive, to exclusive; * for no limit), for example '* 0.1 0; 0.1 0.5 1; 0.5 * 2' for flood depth classes. Values in no range get the value 'otherwise' (empty: missing).",
        {"reclassify","classify","recode","ranges","classes"},
        {ParamData("map","The map","Map"),ParamText("table","The ranges: from to value; from to value; ...","* 0.1 0; 0.1 0.5 1; 0.5 * 2"),optional(ParamText("otherwise","The value outside all ranges (empty: missing value)",""))},
        {ToolOutput("classes","Map","The new values")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            std::vector<Range> rg;
            std::string err;
            if(!Ranges(ctx.args.GetText("table",""),rg,err)) { ctx.error = err; return false; }
            std::string ot = Trim(ctx.args.GetText("otherwise",""));
            bool hasot = !ot.empty();
            float otv = hasot? (float)(std::atof(ot.c_str())) : 0.0f;
            GeoMapf * o = m->GetCopy0();
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
            {
                float v = m->data[r][c];
                if(fhgis::IsMV(v)) { pcr::setMV(o->data[r][c]); continue; }
                bool found = false;
                for(auto & q : rg) if(v >= q.lo && v < q.hi) { o->data[r][c] = (float)(q.v); found = true; break; }
                if(!found) { if(hasot) o->data[r][c] = otv; else pcr::setMV(o->data[r][c]); }
            }
            ctx.Output(o,"classes","Reclassified map","Reclassify");
            return true;
        });
    Add("Mosaic","Mosaic (merge rasters)",ra,"Maps combined into one map that covers all of them, on the grid of the first (its cell size and coordinates). Where maps overlap the later one wins.",
        {"mosaic","merge","join rasters","stitch","combine"},
        {ParamData("map","The first map (its cell size and coordinates)","Map"),ParamData("map2","The second map","Map"),ParamData("map3","A third map","Map",true),ParamData("map4","A fourth map","Map",true)},
        {ToolOutput("mosaic","Map","The merged map")},
        [](ToolContext & ctx)
        {
            std::vector<const GeoMapf *> maps;
            for(const char * n : {"map","map2","map3","map4"}) if(GeoMapf * m = ctx.args.GetData<GeoMapf>(n)) maps.push_back(m);
            if(maps.size() < 2 || ctx.args.GetData<GeoMapf>("map") == nullptr) { ctx.error = "Give at least two maps"; return false; }
            ctx.Output(fhgistools::Mosaic(maps),"mosaic","Mosaic","Mosaic");
            return true;
        });
    Add("ClipToPolygons","Clip map to polygons",ra,"The cells of a map inside polygons; all other cells become missing values. Optionally the map is cut to the extent of the polygons.",
        {"clip","extract by mask","mask","polygon","area of interest","crop"},
        {ParamData("map","The map","Map"),ParamData("polygons","The polygons","Shapes"),ParamBool("crop","Cut the map to the extent of the polygons",true)},
        {ToolOutput("clipped","Map","The clipped map")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            ShapeFile * p = m? NeedShapes(ctx,"polygons","polygons") : nullptr;
            if(m == nullptr || p == nullptr) return false;
            std::unique_ptr<GeoMapf> mask(m->GetCopy0());
            Rasterize(mask.get(),p,"",true,1.0f,false,false,false,true);
            int r0 = m->nrRows(), r1 = -1, c0 = m->nrCols(), c1 = -1;
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
            {
                float v = mask->data[r][c];
                if(fhgis::IsMV(v) || v < 0.5f) continue;
                r0 = std::min(r0,r); r1 = std::max(r1,r); c0 = std::min(c0,c); c1 = std::max(c1,c);
            }
            if(r1 < 0) { ctx.error = "The polygons do not cover the map"; return false; }
            bool crop = ctx.args.GetBool("crop",true);
            if(!crop) { r0 = 0; c0 = 0; r1 = m->nrRows() - 1; c1 = m->nrCols() - 1; }
            int R = r1 - r0 + 1, C = c1 - c0 + 1;
            GeoMapf * o = new GeoMapf(MaskedRaster<float>(R,C,m->north() + r0 * m->cellSizeY(),m->west() + c0 * m->cellSizeX(),m->cellSizeX(),m->cellSizeY()),m->projectionstring(),"");
            for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
            {
                float v = mask->data[r + r0][c + c0];
                if(fhgis::IsMV(v) || v < 0.5f) pcr::setMV(o->data[r][c]); else o->data[r][c] = m->data[r + r0][c + c0];
            }
            ctx.Output(o,"clipped","Map clipped to the polygons","ClipToPolygons");
            return true;
        });
    Add("RasterToPoints","Raster to points",rc,"A point at the centre of every cell with a value (attribute value), optionally only the cells above a threshold; for a coarse map or a selection of cells.",
        {"raster to points","points","cells","sample"},
        {ParamData("map","The map","Map"),optional(ParamText("above","Only cells with a value above this (empty: all cells)",""))},
        {ToolOutput("points","Shapes","The points")},
        [](ToolContext & ctx)
        {
            GeoMapf * m = NeedMap(ctx,"map","map");
            if(m == nullptr) return false;
            std::string ab = Trim(ctx.args.GetText("above",""));
            bool has = !ab.empty();
            double th = has? std::atof(ab.c_str()) : 0.0;
            ShapeLayer * l = nullptr;
            ShapeFile * o = fhgis::NewLayer(m->projectionstring(),{"value"},l);
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
            {
                float v = m->data[r][c];
                if(fhgis::IsMV(v) || (has && v <= th)) continue;
                XY p = fhgis::CenterOf(m,r,c);
                int f = fhgis::AddPoint(l,p.first,p.second);
                l->SetFeatureAttribute(f,"value",(double)(v));
            }
            fhgistools::Named(o,"points");
            ctx.Output(o,"points","Points of the cells","RasterToPoints");
            ctx.result_text = std::to_string(l->GetFeatureCount()) + " points";
            return true;
        });
    Add("Heatmap","Heatmap (point density)",rc,"The density of points on the grid of a reference map (kernel density with a quartic kernel of a radius, points per square unit of the coordinates), optionally weighted by an attribute.",
        {"heatmap","density","kernel density","hotspot","points"},
        {ParamData("points","The points","Shapes"),ParamData("reference","The grid of the output","Map"),ParamNumber("radius","The radius of the kernel (units of the coordinates)",100.0,0.0),optional(ParamText("weight","An attribute with the weight of every point (empty: 1)",""))},
        {ToolOutput("density","Map","The density")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"points","points");
            GeoMapf * ref = s? NeedMap(ctx,"reference","grid of the output") : nullptr;
            if(s == nullptr || ref == nullptr) return false;
            double rad = ctx.args.GetNumber("radius",100.0);
            if(rad <= 0) { ctx.error = "The radius must be larger than 0"; return false; }
            std::string wa = Trim(ctx.args.GetText("weight",""));
            bool w = false;
            ShapeFile * p = fhgis::LikeMap(s,ref,w);
            //(the points, or the centroids of other shapes)
            std::vector<int> fid;
            std::vector<XY> xy;
            ShapeLayer * pl = p->GetLayerCount() > 0? p->GetLayer(0) : nullptr;
            if(pl) for(int fi = 0; fi < pl->GetFeatureCount(); fi++)
            {
                Geom g = GeomOf(pl->GetFeature(fi));
                OGRPoint cp;
                if(!g || g->Centroid(&cp) != OGRERR_NONE || cp.IsEmpty()) continue;
                xy.push_back({cp.getX(),cp.getY()});
                fid.push_back(fi);
            }
            GeoMapf * o = ref->GetCopy0();
            std::vector<double> acc((size_t)(o->nrRows()) * o->nrCols(),0.0);
            double cx = std::fabs(ref->cellSizeX()), cy = std::fabs(ref->cellSizeY());
            int rx = (int)(std::ceil(rad / cx)) + 1, ry = (int)(std::ceil(rad / cy)) + 1;
            double norm = 3.0 / (3.14159265358979 * rad * rad);
            for(size_t k = 0; k < xy.size(); k++)
            {
                if(!std::isfinite(xy[k].first)) continue;
                double wt = wa.empty() || pl == nullptr? 1.0 : fhgis::Attribute(pl,wa,fid[k],std::nan(""));
                if(!std::isfinite(wt)) continue;
                int r0 = (int)(std::floor((xy[k].second - ref->north()) / ref->cellSizeY())), c0 = (int)(std::floor((xy[k].first - ref->west()) / ref->cellSizeX()));
                for(int a = -ry; a <= ry; a++) for(int b = -rx; b <= rx; b++)
                {
                    int r = r0 + a, c = c0 + b;
                    if(r < 0 || c < 0 || r >= o->nrRows() || c >= o->nrCols()) continue;
                    XY q = fhgis::CenterOf(ref,r,c);
                    double d2 = (q.first - xy[k].first) * (q.first - xy[k].first) + (q.second - xy[k].second) * (q.second - xy[k].second);
                    if(d2 >= rad * rad) continue;
                    double t = 1.0 - d2 / (rad * rad);
                    acc[(size_t)(r) * o->nrCols() + c] += wt * norm * t * t;
                }
            }
            for(int r = 0; r < o->nrRows(); r++) for(int c = 0; c < o->nrCols(); c++) o->data[r][c] = (float)(acc[(size_t)(r) * o->nrCols() + c]);
            fhgis::Free(p,w);
            ctx.Output(o,"density","Point density","Heatmap");
            return true;
        });
}
