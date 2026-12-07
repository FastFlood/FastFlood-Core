// The registration of the tools of fhrivertools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhrivertools.h"

void FHRegisterRiverTools()
{
    using namespace fhrivers;
    if(GetToolRegistry().Find("CrossSections") == nullptr)
    {
        ToolInfo t;
        t.id = "CrossSections";
        t.name = "Cross sections from the terrain";
        t.category = "Hydrology/Rivers";
        t.description = "Lines across rivers at a spacing, with the profile of the elevation model, the bed and the banks. Click a section for its profile; export them to HEC-RAS with Export HEC-RAS geometry.";
        t.keywords = {"cross section","profile","river","channel","hec-ras","bathymetry","terrain"};
        t.origin = "C++";
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        t.params.push_back(ParamData("rivers","The rivers (lines, in the direction of the flow), for example the river network of a flood run","Shapes"));
        t.params.push_back(ParamNumber("spacing","Distance between the sections",100.0,1.0,100000.0,"m"));
        t.params.push_back(ParamNumber("half_width","Length of a section to each side of the river",100.0,1.0,100000.0,"m"));
        ToolParam sm = ParamInteger("samples","Points of the profile of a section",41,3,1001);
        sm.advanced = true;
        t.params.push_back(sm);
        t.outputs.push_back(ToolOutput("sections","Shapes","The cross sections"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            ShapeFile * rivers = ctx.args.GetData<ShapeFile>("rivers");
            if(dem == nullptr || rivers == nullptr)
            {
                ctx.error = dem == nullptr? "No elevation model" : "No rivers";
                return false;
            }
            std::vector<Section> all;
            std::vector<Poly> lines = Lines(rivers,dem);
            for(size_t i = 0; i < lines.size(); i++)
            {
                std::vector<Section> s = Sections(lines[i],dem,ctx.args.GetNumber("spacing",100.0),ctx.args.GetNumber("half_width",100.0),(int)(ctx.args.GetNumber("samples",41)));
                all.insert(all.end(),s.begin(),s.end());
                ctx.Progress(0.9 * (i + 1)/(double)(lines.size()),"Sections");
            }
            if(all.empty())
            {
                ctx.error = "No cross sections: the rivers are not on the elevation model";
                return false;
            }
            ctx.Log(std::to_string(all.size()) + " cross sections along " + std::to_string(lines.size()) + " lines");
            ctx.Output(SectionShapes(all,dem),"Cross sections","Cross sections of " + ctx.args.GetText("dem","the elevation") + " (click one for its profile)","CrossSections");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("BathymetryEstimate") == nullptr)
    {
        ToolInfo t;
        t.id = "BathymetryEstimate";
        t.name = "Estimate river bathymetry";
        t.category = "Hydrology/Rivers";
        t.description = "Cuts an estimated river bed into an elevation model (which shows the water surface of rivers): the width and depth from the discharge with the hydraulic geometry of FastFlood (width = a Q^b, depth = c Q^d), with a parabolic or rectangular shape.";
        t.keywords = {"bathymetry","river bed","channel","burn","depth","width","hydraulic geometry"};
        t.origin = "C++";
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        t.params.push_back(ParamData("rivers","The rivers (lines), for example the river network of a flood run (its q is the discharge)","Shapes"));
        ToolParam qa = ParamText("discharge_attribute","Attribute of the rivers with the discharge (m3/s)","q");
        t.params.push_back(qa);
        t.params.push_back(ParamNumber("discharge","Discharge of rivers without the attribute",50.0,0.0,1e7,"m3/s"));
        ToolParam wa = ParamNumber("width_scale","Width = width_scale Q^width_exponent",2.25,0.0,1000.0); wa.advanced = true; t.params.push_back(wa);
        ToolParam wb = ParamNumber("width_exponent","Exponent of the discharge in the width (Width = width_scale Q^width_exponent)",0.35,0.0,2.0); wb.advanced = true; t.params.push_back(wb);
        ToolParam da = ParamNumber("depth_scale","Depth = depth_scale Q^depth_exponent",1.25,0.0,1000.0); da.advanced = true; t.params.push_back(da);
        ToolParam db = ParamNumber("depth_exponent","Exponent of the discharge in the depth (Depth = depth_scale Q^depth_exponent)",0.21,0.0,2.0); db.advanced = true; t.params.push_back(db);
        t.params.push_back(ParamChoice("shape","Shape of the bed",{"parabolic","rectangular"},"parabolic"));
        t.outputs = {ToolOutput("dem_bathymetry","Map","The elevation with the river beds"),ToolOutput("river_depth","Map","The depth of the beds below the elevation (m)")};
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            ShapeFile * rivers = ctx.args.GetData<ShapeFile>("rivers");
            if(dem == nullptr || rivers == nullptr)
            {
                ctx.error = dem == nullptr? "No elevation model" : "No rivers";
                return false;
            }
            double kx, ky;
            MetersPerUnit(dem,kx,ky);
            std::string qattr = ctx.args.GetText("discharge_attribute","q");
            double qdef = ctx.args.GetNumber("discharge",50.0);
            double wa = ctx.args.GetNumber("width_scale",2.25), wb = ctx.args.GetNumber("width_exponent",0.35);
            double da = ctx.args.GetNumber("depth_scale",1.25), db = ctx.args.GetNumber("depth_exponent",0.21);
            bool parabolic = ctx.args.GetText("shape","parabolic") != "rectangular";
            GeoMapf * out = dem->GetCopy();
            GeoMapf * depth = dem->GetCopy0();
            std::vector<Poly> lines = Lines(rivers,dem);
            double cw = std::fabs(dem->cellSizeX()) * kx, ch = std::fabs(dem->cellSizeY()) * ky;
            for(size_t li = 0; li < lines.size(); li++)
            {
                const Poly & pl = lines[li];
                double q = std::max(0.0,AttrNumber(pl,qattr,qdef));
                double w = std::max(std::max(cw,ch),wa * std::pow(q,wb)), d = da * std::pow(q,db);
                if(!(d > 0.0)) continue;
                for(size_t i = 1; i < pl.p.size(); i++)
                {
                    //the segment in meters, and the water surface at its ends
                    double ax = pl.p[i - 1].x * kx, ay = pl.p[i - 1].y * ky, bx = pl.p[i].x * kx, by = pl.p[i].y * ky;
                    double za = Sample(dem,pl.p[i - 1].x,pl.p[i - 1].y), zb = Sample(dem,pl.p[i].x,pl.p[i].y);
                    if(!std::isfinite(za)) za = zb;
                    if(!std::isfinite(zb)) zb = za;
                    if(!std::isfinite(za)) continue;
                    double minx = std::min(ax,bx) - w, maxx = std::max(ax,bx) + w, miny = std::min(ay,by) - w, maxy = std::max(ay,by) + w;
                    int c0 = (int)(std::floor((minx/kx - dem->west())/dem->cellSizeX())), c1 = (int)(std::floor((maxx/kx - dem->west())/dem->cellSizeX()));
                    int r0 = (int)(std::floor((miny/ky - dem->north())/dem->cellSizeY())), r1 = (int)(std::floor((maxy/ky - dem->north())/dem->cellSizeY()));
                    if(c0 > c1) std::swap(c0,c1);
                    if(r0 > r1) std::swap(r0,r1);
                    c0 = std::max(0,c0); r0 = std::max(0,r0);
                    c1 = std::min(dem->nrCols() - 1,c1); r1 = std::min(dem->nrRows() - 1,r1);
                    double sx = bx - ax, sy = by - ay, sl2 = sx * sx + sy * sy;
                    for(int r = r0; r <= r1; r++)
                    {
                        for(int c = c0; c <= c1; c++)
                        {
                            if(pcr::isMV(dem->data[r][c])) continue;
                            double px = (dem->west() + (c + 0.5) * dem->cellSizeX()) * kx, py = (dem->north() + (r + 0.5) * dem->cellSizeY()) * ky;
                            double tt = sl2 > 0.0? std::max(0.0,std::min(1.0,((px - ax) * sx + (py - ay) * sy)/sl2)) : 0.0;
                            double dist = std::hypot(px - (ax + tt * sx),py - (ay + tt * sy));
                            if(dist > 0.5 * w) continue;
                            double f = parabolic? 1.0 - (2.0 * dist/w) * (2.0 * dist/w) : 1.0;
                            double bed = (za + tt * (zb - za)) - d * f;
                            if(bed < out->data[r][c])
                            {
                                out->data[r][c] = (float)(bed);
                                depth->data[r][c] = (float)(std::max((double)(depth->data[r][c]),dem->data[r][c] - bed));
                            }
                        }
                    }
                }
                ctx.Progress((li + 1)/(double)(lines.size()),"Cutting the river beds");
            }
            ctx.Output(out,"dem_bathymetry","Elevation with estimated river beds","BathymetryEstimate");
            ctx.Output(depth,"river_depth","Depth of the estimated river beds below the elevation (m)","BathymetryEstimate");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("ExportHecRas") == nullptr)
    {
        ToolInfo t;
        t.id = "ExportHecRas";
        t.name = "Export HEC-RAS geometry";
        t.category = "Hydrology/Rivers";
        t.description = "Writes rivers and cross sections of the terrain along them as a HEC-RAS geometry file (.g01): reaches with their center lines, cross sections with cut lines, station and elevation, banks and Manning values.";
        t.keywords = {"hec-ras","hecras","geometry","g01","cross section","export"};
        t.origin = "C++";
        t.params.push_back(ParamData("dem","The elevation model","Map"));
        t.params.push_back(ParamData("rivers","The rivers (lines, in the direction of the flow)","Shapes"));
        t.params.push_back(ParamFile("file","The geometry file to write","g01",true));
        t.params.push_back(ParamNumber("spacing","Distance between the sections",100.0,1.0,100000.0,"m"));
        t.params.push_back(ParamNumber("half_width","Length of a section to each side of the river",100.0,1.0,100000.0,"m"));
        ToolParam sm = ParamInteger("samples","Points of a section (HEC-RAS allows up to 500)",41,3,500); sm.advanced = true; t.params.push_back(sm);
        ToolParam mc = ParamNumber("manning_channel","Manning value of the channel",0.035,0.001,1.0); mc.advanced = true; t.params.push_back(mc);
        ToolParam mb = ParamNumber("manning_banks","Manning value of the banks",0.06,0.001,1.0); mb.advanced = true; t.params.push_back(mb);
        t.outputs.push_back(ToolOutput("sections","Shapes","The cross sections written"));
        t.run = [](ToolContext & ctx) -> bool
        {
            GeoMapf * dem = ctx.args.GetData<GeoMapf>("dem");
            ShapeFile * rivers = ctx.args.GetData<ShapeFile>("rivers");
            std::string path = ctx.args.GetText("file","");
            if(dem == nullptr || rivers == nullptr || path.empty())
            {
                ctx.error = dem == nullptr? "No elevation model" : (rivers == nullptr? "No rivers" : "No file");
                return false;
            }
            std::vector<Poly> lines = Lines(rivers,dem);
            std::vector<Section> all;
            for(const Poly & pl : lines)
            {
                std::vector<Section> s = Sections(pl,dem,ctx.args.GetNumber("spacing",100.0),ctx.args.GetNumber("half_width",100.0),(int)(ctx.args.GetNumber("samples",41)));
                all.insert(all.end(),s.begin(),s.end());
            }
            if(all.empty())
            {
                ctx.error = "No cross sections: the rivers are not on the elevation model";
                return false;
            }
            std::string err;
            if(!WriteHecRas(path,lines,all,ctx.args.GetNumber("manning_channel",0.035),ctx.args.GetNumber("manning_banks",0.06),dem,err))
            {
                ctx.error = err;
                return false;
            }
            ctx.Log("Wrote " + std::to_string(all.size()) + " cross sections to " + path + " (coordinates in the projection of the elevation model)");
            ctx.result_text = path;
            ctx.Output(SectionShapes(all,dem),"Cross sections","Cross sections written to " + path,"ExportHecRas");
            return true;
        };
        GetToolRegistry().Register(t);
    }
    if(GetToolRegistry().Find("ImportHecRas") == nullptr)
    {
        ToolInfo t;
        t.id = "ImportHecRas";
        t.name = "Import HEC-RAS geometry";
        t.category = "Hydrology/Rivers";
        t.description = "Reads the reaches and cross sections (with their profiles and banks) of a HEC-RAS geometry file (.g01 and later) as shapes. Cross sections need a GIS cut line.";
        t.keywords = {"hec-ras","hecras","geometry","g01","cross section","import"};
        t.origin = "C++";
        t.params.push_back(ParamFile("file","The HEC-RAS geometry file","g01;g02;g03;g04;g05;g06;g07;g08;g09;g10"));
        ToolParam ep = ParamInteger("epsg","EPSG code of the coordinates in the file (0: unknown)",0,0,999999);
        t.params.push_back(ep);
        t.outputs = {ToolOutput("reaches","Shapes","The reaches"),ToolOutput("sections","Shapes","The cross sections")};
        t.run = [](ToolContext & ctx) -> bool
        {
            std::string path = ctx.args.GetText("file","");
            int epsg = (int)(ctx.args.GetNumber("epsg",0));
            GeoProjection proj = epsg > 0? GeoProjection::GetFromEPSG(epsg) : GeoProjection();
            ShapeFile * reaches = nullptr;
            ShapeFile * sections = nullptr;
            int nocut = 0;
            std::string err;
            if(!ReadHecRas(path,reaches,sections,nocut,proj,err))
            {
                delete reaches;
                delete sections;
                ctx.error = err;
                return false;
            }
            ctx.Log(std::to_string(reaches->GetLayer(0)->GetFeatureCount()) + " reaches and " + std::to_string(sections->GetLayer(0)->GetFeatureCount()) + " cross sections");
            if(nocut > 0) ctx.Log("Warning: " + std::to_string(nocut) + " cross sections have no GIS cut line and are not on the map");
            if(epsg <= 0) ctx.Log("Warning: no EPSG code given, the coordinates are placed as they are");
            std::string stem = std::filesystem::path(path).stem().string();
            ctx.Output(reaches,stem + " reaches","Reaches of the HEC-RAS geometry " + path,"HEC-RAS");
            ctx.Output(sections,stem + " cross sections","Cross sections of the HEC-RAS geometry " + path + " (click one for its profile)","HEC-RAS");
            return true;
        };
        GetToolRegistry().Register(t);
    }
}
