// The registration of the tools of fhvectorcleantools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhvectorcleantools.h"

void FHRegisterVectorCleanTools()
{
    using namespace fhgis;
    const std::string cat = "Vector/Geometry";
    Add("CleanLines","Clean lines",cat,"Repairs lines for networks and overlays (as v.clean): snaps vertices closer than the tolerance, splits lines where they cross or where an end touches another line, removes zero length and duplicate segments and dangles (pieces with a free end) shorter than the dangle length, and joins the pieces between junctions. The pieces keep the attributes of their line.",
        {"v.clean","topology","snap","break","dangles","duplicates","repair","network"},
        {ParamData("lines","The lines","Shapes"),ParamNumber("tolerance","Snap distance (in the units of the data)",0.01,0.0,1e9),ParamNumber("dangle","Remove dangles shorter than (0: keep)",0.0,0.0,1e9),ParamBool("split","Split at crossings and touching ends",true)},
        {ToolOutput("cleaned","Shapes","The cleaned lines")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"lines","lines");
            if(s == nullptr) return false;
            std::vector<std::pair<Path,int>> lines;
            ShapeLayer * src = s->GetLayerCount() > 0? s->GetLayer(0) : nullptr;
            if(src == nullptr) { ctx.error = "No layer"; return false; }
            for(int fi = 0; fi < src->GetFeatureCount(); fi++)
            {
                std::vector<Path> v;
                FeatureLines(src->GetFeature(fi),v);
                for(auto & p : v) lines.push_back({p,fi});
            }
            fhclean::Report rep;
            auto out = fhclean::Clean(lines,ctx.args.GetNumber("tolerance",0.01),ctx.args.GetNumber("dangle",0.0),ctx.args.GetBool("split",true),rep);
            ShapeLayer * l = nullptr;
            ShapeFile * res = NewLayerLike(s,{},l);
            AddAttributesOf(src,l);
            for(auto & p : out) { int f = AddLine(l,p.first); CopyAttributes(src,p.second,l,f); }
            ctx.Output(res,"cleaned","Cleaned lines","CleanLines");
            std::ostringstream o;
            o << rep.snapped << " vertices snapped, " << rep.splits << " splits, " << rep.zero << " zero length and " << rep.duplicates << " duplicate segments removed, " << rep.dangles << " dangles removed, " << rep.pieces << " lines";
            ctx.result_text = o.str();
            ctx.Log(o.str());
            return true;
        });
    Add("SmoothShapes","Smooth lines and polygons",cat,"Smooths lines and the rings of polygons (as v.generalize): Chaikin corner cutting (iterations double the vertices; the ends of lines stay) or a sliding average over a window of vertices. For example the edges of flood extents from a raster.",
        {"smooth","chaikin","v.generalize","generalize","polygons","lines","flood extent"},
        {ParamData("shapes","Lines or polygons","Shapes"),ParamChoice("method","The smoothing",{"chaikin","sliding_average"},"chaikin"),ParamInteger("iterations","Iterations",2,1,10),ParamInteger("window","Vertices of the sliding average",3,3,99)},
        {ToolOutput("smoothed","Shapes","The smooth shapes")},
        [](ToolContext & ctx)
        {
            ShapeFile * s = NeedShapes(ctx,"shapes","shapes");
            if(s == nullptr) return false;
            std::string m = ctx.args.GetText("method","chaikin");
            int it = (int)(ctx.args.GetNumber("iterations",2)), w = (int)(ctx.args.GetNumber("window",3));
            ShapeLayer * src = s->GetLayerCount() > 0? s->GetLayer(0) : nullptr;
            if(src == nullptr) { ctx.error = "No layer"; return false; }
            ShapeLayer * l = nullptr;
            ShapeFile * res = NewLayerLike(s,{},l);
            AddAttributesOf(src,l);
            for(int fi = 0; fi < src->GetFeatureCount(); fi++)
            {
                Feature * f = src->GetFeature(fi);
                Feature * nf = new Feature();
                std::vector<Path> lines;
                std::vector<Poly> polys;
                FeatureLines(f,lines);
                FeaturePolys(f,polys);
                for(auto & p : lines)
                {
                    LSMLine * ln = new LSMLine();
                    for(auto & v : fhclean::Smooth(p,m,it,w,false)) ln->AddVertex(v.first,v.second);
                    nf->AddShape(ln);
                }
                for(auto & q : polys)
                {
                    Poly sq;
                    sq.outer = fhclean::Smooth(q.outer,m,it,w,true);
                    for(auto & h : q.holes) sq.holes.push_back(fhclean::Smooth(h,m,it,w,true));
                    nf->AddShape(MakePolygon(sq));
                }
                for(int si = 0; si < f->GetShapeCount(); si++)
                {
                    LSMShape * sh = f->GetShape(si);
                    if(sh && sh->GetType() == LISEM_SHAPE_POINT) nf->AddShape(new LSMPoint(((LSMPoint *)(sh))->GetX(),((LSMPoint *)(sh))->GetY()));
                }
                int id = l->AddFeature(nf);
                CopyAttributes(src,fi,l,id);
            }
            ctx.Output(res,"smoothed","Smoothed shapes","SmoothShapes");
            return true;
        });
}
