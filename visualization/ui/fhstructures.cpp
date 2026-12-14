#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * Structures: levees, walls, buildings, bridges and imported 3D objects placed on the map (the layer "Structures"),
 *  - drawn as lines (levee, wall, bridge), outlines (building) or placed at a point (an object from a .obj or .glb
 *    file), with their dimensions; standing up in the 3D view
 *  - given to the next runs of the hazard models as barriers (what blocks the flow: a bridge with its piers only)
 *  - their loads after a run (StructureLoads): per face the force and pressure, the totals, the forces in time for a
 *    dynamic run, as tables and charts, and the faces in 3D colored by the largest pressure
 */

#include "fhshell.h"
#include "fhui.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../common/registry/clitools.h"
#include "../../common/registry/datacatalog.h"
#include "../../io/iogdalshape.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../fhstructuretools.h"
#include "fhgradients.h"
#include "../../util/platform/filedialog.h"
#include "misc/cpp/imgui_stdlib.h"
#include "implot.h"
#include <filesystem>
#include <fstream>
#include <sstream>
#include <map>

struct FHStructRow
{
    std::string structure, face;
    double area = 0, loaded = 0, fx = 0, fy = 0, fz = 0, fh = 0, p_max = 0, p_mean = 0, impact = 0, t = 0;
};

struct FHStructState
{
    std::string kind = "levee";
    bool drawing = false;
    std::vector<std::pair<double,double>> pts;
    double height = 3.0, width = 0.3, crest = 3.0, slope = 2.0;
    double deck_bottom = 5.0, deck_thickness = 1.2, deck_width = 8.0, pier_spacing = 30.0, pier_size = 1.5;
    bool pier_round = true;
    std::string object_file;
    double rotation = 0.0, scale = 1.0;
    bool z_up = false;
    bool use_in_runs = true;
    int selected = -1;
    //loads
    int load = 0;                       // 0 water, 1 wind
    std::string dem, depth, vx, vy, speed, history, wind_folder;
    double density = 1000.0, wind_speed = 30.0, wind_dir = 270.0, alpha = 0.16;
    std::string table;                  // the file of the last computation
    std::filesystem::file_time_type table_time;
    bool waiting = false;
    std::vector<FHStructRow> rows;
    std::map<std::string,std::vector<std::array<double,6>>> series;   // structure: t, fx, fy, fz, horizontal, moment
    std::string show;                   // the structure in the charts
    std::string status;
};

namespace
{
const char * kStructLayer = "Structures";

MapVectorLayer * FHStructLayer(FFUIWindow * w, bool create)
{
    for(const std::shared_ptr<UILayer> & l : w->Layers())
    {
        if(l && l->GetName() == kStructLayer)
        {
            MapVectorLayer * v = dynamic_cast<MapVectorLayer *>(l.get());
            if(v != nullptr && v->m_VectorDataProvider && v->m_VectorDataProvider->GetShapeFile(0) != nullptr) return v;
        }
    }
    if(!create) return nullptr;
    ShapeFile * sf = new ShapeFile();
    ShapeLayer * sl = new ShapeLayer();
    sf->AddLayer(sl);
    sf->SetProjection(GeoProjection::GetFromEPSG(4326));
    sl->AddAttribute("kind",ATTRIBUTE_TYPE_STRING);
    sl->AddAttribute("name",ATTRIBUTE_TYPE_STRING);
    for(const char * a : {"height","width","crest","slope","deck_bottom","deck_thickness","deck_width","pier_spacing","pier_size","pier_round","rotation","scale","z_up","base_height"})
        sl->AddAttribute(a,ATTRIBUTE_TYPE_FLOAT64);
    sl->AddAttribute("file",ATTRIBUTE_TYPE_STRING);
    std::shared_ptr<MapVectorLayer> l = std::make_shared<MapVectorLayer>(sf);
    l->SetName(kStructLayer);
    l->SetProjection(GeoProjection::GetFromEPSG(4326));
    MapLayerStyle * st = l->GetStyleRP();
    st->m_LineStyle.m_Color1 = ColorF(0.42f,0.40f,0.38f,1.0f);
    st->m_LineStyle.m_Size = 4.0;
    st->m_FillStyle.m_Color1 = ColorF(0.70f,0.67f,0.62f,0.85f);
    st->m_Extrude3D = true;
    st->m_ExtrudeAttribute = "height";
    st->m_ExtrudeWidth = 2.0;
    w->AddLayer(l);
    return l.get();
}

void FHStructChanged(MapVectorLayer * v)
{
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    v->m_DoDirectReplaceBufferUpdate = true;
    if(sf != nullptr && sf->GetFeatureCount() > 0) v->SetExtent(sf->GetAndCalcBoundingBox());
}

double FHAttr(ShapeLayer * l, const char * n, int fi, double def)
{
    int i = l->GetAttributeIndex(n);
    if(i < 0) return def;
    std::string v = l->GetAttributeValue(i,fi);
    char * e = nullptr;
    double d = std::strtod(v.c_str(),&e);
    return (v.empty() || e == v.c_str())? def : d;
}
std::string FHAttrS(ShapeLayer * l, const char * n, int fi)
{
    int i = l->GetAttributeIndex(n);
    return i < 0? std::string() : l->GetAttributeValue(i,fi);
}

// the height shown in 3D: a bridge from its deck, the rest from the ground
void FHStructDisplayHeights(ShapeLayer * l, int fi)
{
    std::string k = FHAttrS(l,"kind",fi);
    if(k == "bridge")
    {
        double db = FHAttr(l,"deck_bottom",fi,5.0), dt = FHAttr(l,"deck_thickness",fi,1.2);
        l->SetFeatureAttribute(fi,std::string("base_height"),db);
        l->SetFeatureAttribute(fi,std::string("height"),db + dt);
    }else l->SetFeatureAttribute(fi,std::string("base_height"),0.0);
}

std::vector<std::string> FHSplitCsv(const std::string & line)
{
    std::vector<std::string> out;
    std::string cur;
    bool q = false;
    for(char ch : line)
    {
        if(ch == '"') { q = !q; continue; }
        if(ch == ',' && !q) { out.push_back(cur); cur.clear(); continue; }
        cur.push_back(ch);
    }
    out.push_back(cur);
    return out;
}

std::string FHKN(double n)
{
    char b[64];
    double a = std::fabs(n);
    if(a >= 1e6) std::snprintf(b,sizeof(b),"%.2f MN",n / 1e6);
    else if(a >= 1e3) std::snprintf(b,sizeof(b),"%.1f kN",n / 1e3);
    else std::snprintf(b,sizeof(b),"%.0f N",n);
    return b;
}
}

FHStructState & FHShell::ST()
{
    if(!m_ST) m_ST = std::make_shared<FHStructState>();
    return *m_ST;
}

void FHShell::AddStructure(const std::vector<std::pair<double,double>> & pts)
{
    FHStructState & a = ST();
    if(pts.empty()) return;
    MapVectorLayer * v = FHStructLayer(m_Window,true);
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    ShapeLayer * sl = sf->GetLayer(0);
    Feature * f = new Feature();
    if(a.kind == "object")
    {
        f->AddShape(new LSMPoint(pts[0].first,pts[0].second));
    }else if(a.kind == "building" && pts.size() >= 3)
    {
        LSMPolygon * poly = new LSMPolygon();
        Ring * ring = new Ring();
        for(const auto & p : pts) ring->AddVertex(p.first,p.second);
        ring->AddVertex(pts[0].first,pts[0].second);
        poly->SetExtRing(ring);
        f->AddShape(poly);
    }else if(pts.size() >= 2)
    {
        LSMLine * line = new LSMLine();
        for(const auto & p : pts) line->AddVertex(p.first,p.second);
        f->AddShape(line);
    }else
    {
        delete f;
        return;
    }
    int fi = sl->AddFeature(f);
    if(fi < 0) fi = sl->GetFeatureCount() - 1;
    int same = 0;
    for(int i = 0; i < sl->GetFeatureCount(); i++) if(FHAttrS(sl,"kind",i) == a.kind) same++;
    std::string name = a.kind;
    name[0] = (char)(std::toupper((unsigned char)(name[0])));
    sl->SetFeatureAttribute(fi,std::string("kind"),a.kind);
    sl->SetFeatureAttribute(fi,std::string("name"),name + " " + std::to_string(same));
    sl->SetFeatureAttribute(fi,std::string("height"),a.height);
    sl->SetFeatureAttribute(fi,std::string("width"),a.width);
    sl->SetFeatureAttribute(fi,std::string("crest"),a.crest);
    sl->SetFeatureAttribute(fi,std::string("slope"),a.slope);
    sl->SetFeatureAttribute(fi,std::string("deck_bottom"),a.deck_bottom);
    sl->SetFeatureAttribute(fi,std::string("deck_thickness"),a.deck_thickness);
    sl->SetFeatureAttribute(fi,std::string("deck_width"),a.deck_width);
    sl->SetFeatureAttribute(fi,std::string("pier_spacing"),a.pier_spacing);
    sl->SetFeatureAttribute(fi,std::string("pier_size"),a.pier_size);
    sl->SetFeatureAttribute(fi,std::string("pier_round"),a.pier_round? 1.0 : 0.0);
    sl->SetFeatureAttribute(fi,std::string("rotation"),a.rotation);
    sl->SetFeatureAttribute(fi,std::string("scale"),a.scale);
    sl->SetFeatureAttribute(fi,std::string("z_up"),a.z_up? 1.0 : 0.0);
    sl->SetFeatureAttribute(fi,std::string("file"),a.object_file);
    FHStructDisplayHeights(sl,fi);
    a.selected = fi;
    FHStructChanged(v);
    GetCommandLog().Add("ui","// structure added: " + name,1);
}

// the barriers of the structures for the runs (a GeoJSON in the folder of the runs), with the ground of an elevation
// on the map when there is one under them, else flat ground
std::string FHShell::StructureBarrierFile()
{
    if(m_ST && !m_ST->use_in_runs) return "";
    MapVectorLayer * v = FHStructLayer(m_Window,false);
    if(v == nullptr || !v->IsActive()) return "";
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    if(sf == nullptr || sf->GetFeatureCount() == 0) return "";
    BoundingBox bb = sf->GetAndCalcBoundingBox();
    // an elevation on the map that covers the structures
    GeoMapf * dem = nullptr;
    for(const auto & it : GetDataCatalog().ItemsOfType<GeoMapf>())
    {
        std::string n = it->Name();
        for(char & ch : n) ch = (char)(std::tolower((unsigned char)(ch)));
        if(n.find("elevation") == std::string::npos && n.find("dem") == std::string::npos) continue;
        GeoMapf * m = it->As<GeoMapf>();
        if(m == nullptr) continue;
        GeoProjection p = m->GetProjection();
        std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326),p);
        double x[2] = {bb.GetMinX(),bb.GetMaxX()}, y[2] = {bb.GetMinY(),bb.GetMaxY()};
        if(t) t->Transform(2,x,y);
        double w = m->west(), e = m->west() + m->nrCols() * m->cellSizeX(), n0 = m->north(), s0 = m->north() + m->nrRows() * m->cellSizeY();
        if(std::min(x[0],x[1]) >= std::min(w,e) && std::max(x[0],x[1]) <= std::max(w,e) && std::min(y[0],y[1]) >= std::min(n0,s0) && std::max(y[0],y[1]) <= std::max(n0,s0)) { dem = m; break; }
    }
    std::unique_ptr<GeoMapf> flat;
    if(dem == nullptr)
    {
        double pad = 0.01;
        flat.reset(new GeoMapf(MaskedRaster<float>(4,4,bb.GetMaxY() + pad,bb.GetMinX() - pad,(bb.GetSizeX() + 2 * pad) / 4.0,-(bb.GetSizeY() + 2 * pad) / 4.0),GeoProjection::GetFromEPSG(4326).GetWKT(),""));
        for(int r = 0; r < 4; r++) for(int c = 0; c < 4; c++) flat->data[r][c] = 0.0f;
        dem = flat.get();
    }
    std::string err;
    std::vector<fhstruct::Structure> ss = FHStructuresOf(sf,dem,err,nullptr);
    if(ss.empty()) return "";
    ShapeFile * b = FHStructureBarriers(ss,dem);
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::path(CLIRunRoot()) / "measures";
    std::filesystem::create_directories(dir,ec);
    std::string path = (dir / "structures_barriers.geojson").string();
    std::filesystem::remove(path,ec);
    ShapeFile * w = VectorWarp(b,GeoProjection::GetFromEPSG(4326));
    SaveVector(w? w : b,path,"GeoJSON",false);
    if(w) { w->Destroy(); delete w; }
    b->Destroy(); delete b;
    return std::filesystem::exists(path,ec)? path : std::string();
}

void FHShell::DrawStructureTool()
{
    if(!m_ST || !m_ST->drawing) return;
    FHStructState & a = *m_ST;
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    size_t need = a.kind == "object"? 1u : (a.kind == "building"? 3u : 2u);
    if(m_MapTool != MapTool::DrawStructure)
    {
        if(a.pts.size() >= need) AddStructure(a.pts);
        a.drawing = false;
        a.pts.clear();
        m_Window->GetMapWidget()->SetLeftDragBlocked(false);
        return;
    }
    if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left,6.0f * s))
    {
        if(a.kind == "object") { AddStructure({{m_CursorLon,m_CursorLat}}); }
        else if(a.pts.empty() || std::fabs(a.pts.back().first - m_CursorLon) > 1e-12 || std::fabs(a.pts.back().second - m_CursorLat) > 1e-12) a.pts.push_back({m_CursorLon,m_CursorLat});
    }
    bool done = (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m_CursorOnMap && !io.WantCaptureMouse) || (ImGui::IsKeyPressed(ImGuiKey_Enter,false) && !io.WantTextInput);
    if(done && a.pts.size() >= need)
    {
        AddStructure(a.pts);
        a.pts.clear();
    }
    ImDrawList * fg = ImGui::GetBackgroundDrawList();
    fg->PushClipRect(m_MapMin,m_MapMax,true);
    std::vector<ImVec2> sp;
    for(const auto & p : a.pts) { ImVec2 q; if(LonLatToScreen(p.first,p.second,q)) sp.push_back(q); }
    if(m_CursorOnMap && !sp.empty()) sp.push_back(io.MousePos);
    if(a.kind == "building" && sp.size() > 2) sp.push_back(sp[0]);
    ImU32 col = IM_COL32(90,86,80,255);
    if(sp.size() >= 2)
    {
        fg->AddPolyline(sp.data(),(int)(sp.size()),IM_COL32(255,255,255,220),0,6.0f * s);
        fg->AddPolyline(sp.data(),(int)(sp.size()),col,0,3.0f * s);
    }
    for(const ImVec2 & q : sp) fg->AddCircleFilled(q,3.5f * s,col);
    fg->PopClipRect();
}

// reads the tables of the last computation of the loads
static void FHReadLoads(FHStructState & a)
{
    a.rows.clear();
    a.series.clear();
    std::ifstream in(a.table);
    std::string line;
    bool head = true;
    while(std::getline(in,line))
    {
        if(head) { head = false; continue; }
        auto v = FHSplitCsv(line);
        if(v.size() < 12) continue;
        FHStructRow r;
        r.structure = v[0]; r.face = v[1];
        r.area = std::atof(v[2].c_str()); r.loaded = std::atof(v[3].c_str());
        r.fx = std::atof(v[4].c_str()) * 1e3; r.fy = std::atof(v[5].c_str()) * 1e3; r.fz = std::atof(v[6].c_str()) * 1e3; r.fh = std::atof(v[7].c_str()) * 1e3;
        r.p_max = std::atof(v[8].c_str()) * 1e3; r.p_mean = std::atof(v[9].c_str()) * 1e3; r.impact = std::atof(v[10].c_str()) * 1e3; r.t = std::atof(v[11].c_str());
        a.rows.push_back(r);
    }
    std::ifstream ts(std::filesystem::path(a.table).replace_extension("").string() + "_time.csv");
    head = true;
    while(std::getline(ts,line))
    {
        if(head) { head = false; continue; }
        auto v = FHSplitCsv(line);
        if(v.size() < 7) continue;
        a.series[v[0]].push_back({std::atof(v[1].c_str()),std::atof(v[2].c_str()) * 1e3,std::atof(v[3].c_str()) * 1e3,std::atof(v[4].c_str()) * 1e3,std::atof(v[5].c_str()) * 1e3,std::atof(v[6].c_str()) * 1e3});
    }
    //(the charts start with the structure that gets the most)
    std::map<std::string,double> tot;
    for(const FHStructRow & r : a.rows) tot[r.structure] += std::fabs(r.fh) + std::fabs(r.fz);
    double best = -1;
    for(const auto & kv : tot) if(kv.second > best) { best = kv.second; a.show = kv.first; }
}

void FHShell::DrawStructures()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHStructState & a = ST();
    if(!BeginDrawer("Structures",ICON_LC_BRIDGE))
    {
        EndDrawer();
        return;
    }
    ImGui::PushTextWrapPos(0);
    FHUI::TextSecondary("Levees, walls, buildings, bridges and 3D objects on the map: the next runs of the models flow around them, and their loads come from the results.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();
    //what to add
    FHUI::SectionHeader("Add");
    struct K { const char * id, * icon, * label, * tip; };
    static const K kinds[] = {{"levee",ICON_LC_CONSTRUCTION,"Levee","An embankment along a line: crest height, crest width and side slopes"},
                              {"wall",ICON_LC_BOX,"Wall","A flood wall along a line: height and thickness"},
                              {"building",ICON_LC_BUILDING_2,"Building","A building over an outline: its height"},
                              {"bridge",ICON_LC_BRIDGE,"Bridge","A deck along a line on piers: only the piers block the flow"},
                              {"object",ICON_LC_BOXES,"3D object","An object from a .obj or .glb file, placed at a point"}};
    for(int i = 0; i < 5; i++)
    {
        if(i > 0) ImGui::SameLine();
        if(FHUI::RibbonButton(kinds[i].icon,kinds[i].label,a.kind == kinds[i].id,kinds[i].tip)) { a.kind = kinds[i].id; }
    }
    ImGui::NewLine();
    ImGui::Spacing();
    //its dimensions
    ImGui::PushItemWidth(110.0f * s);
    auto num = [&](const char * label, double & v, double mn, double mx, const char * unit)
    {
        float f = (float)(v);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        ImGui::SameLine(150.0f * s);
        ImGui::PushID(label);
        if(ImGui::DragFloat("##v",&f,0.05f,(float)(mn),(float)(mx),(std::string("%.2f ") + unit).c_str())) v = f;
        ImGui::PopID();
    };
    if(a.kind == "levee") { num("Crest height",a.height,0.1,50,"m"); num("Crest width",a.crest,0.5,50,"m"); num("Side slope (h:v)",a.slope,0.5,10,""); }
    else if(a.kind == "wall") { num("Height",a.height,0.1,30,"m"); num("Thickness",a.width,0.05,5,"m"); }
    else if(a.kind == "building") { num("Height",a.height,1,300,"m"); }
    else if(a.kind == "bridge")
    {
        num("Clearance (deck underside)",a.deck_bottom,0.5,100,"m");
        num("Deck thickness",a.deck_thickness,0.2,10,"m");
        num("Deck width",a.deck_width,1,60,"m");
        num("Pier spacing (0: none)",a.pier_spacing,0,500,"m");
        num("Pier size",a.pier_size,0.2,20,"m");
        ImGui::Checkbox("Round piers",&a.pier_round);
    }else
    {
        ImGui::SetNextItemWidth(-80.0f * s);
        ImGui::InputTextWithHint("##file","a .obj, .glb or .gltf file",&a.object_file);
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Choose...",ImVec2(-1,0)))
        {
            std::vector<std::string> f = openFileDialog({{"obj;glb;gltf","3D objects"},{"*","All files"}},false,false);
            if(!f.empty()) a.object_file = f[0];
        }
        num("Rotation (clockwise)",a.rotation,-360,360,"deg");
        num("Scale",a.scale,0.001,1000,"x");
        ImGui::Checkbox("The file has z up (CAD; glTF has y up)",&a.z_up);
    }
    ImGui::PopItemWidth();
    bool drawing = a.drawing && m_MapTool == MapTool::DrawStructure;
    bool can = a.kind != "object" || !a.object_file.empty();
    ImGui::BeginDisabled(!can);
    std::string what = a.kind == "object"? "Place it on the map" : (a.kind == "building"? "Draw the outline on the map" : "Draw the line on the map");
    if(drawing? FHUI::SecondaryButton(ICON_LC_CHECK "  Done",ImVec2(-1,0)) : FHUI::PrimaryButton((std::string(ICON_LC_PENCIL "  ") + what).c_str(),ImVec2(-1,0)))
    {
        StopMapTool();
        if(!drawing)
        {
            a.drawing = true;
            a.pts.clear();
            m_MapTool = MapTool::DrawStructure;
            m_Window->GetMapWidget()->SetLeftDragBlocked(true);
        }
    }
    ImGui::EndDisabled();
    if(drawing)
    {
        ImGui::PushTextWrapPos(0);
        FHUI::TextSecondary(a.kind == "object"? "A click places the object." : "Click the points; a double click (or Enter) ends it. Esc stops.");
        ImGui::PopTextWrapPos();
    }
    //the structures
    MapVectorLayer * v = FHStructLayer(m_Window,false);
    ShapeFile * sf = v? v->m_VectorDataProvider->GetShapeFile(0) : nullptr;
    ShapeLayer * sl = sf && sf->GetLayerCount() > 0? sf->GetLayer(0) : nullptr;
    ImGui::Spacing();
    FHUI::SectionHeader("On the map");
    if(sl == nullptr || sl->GetFeatureCount() == 0)
    {
        FHUI::TextSecondary("None yet.");
    }else
    {
        int del = -1;
        for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
        {
            ImGui::PushID(fi);
            std::string k = FHAttrS(sl,"kind",fi), n = FHAttrS(sl,"name",fi);
            const char * icon = k == "levee"? ICON_LC_CONSTRUCTION : k == "wall"? ICON_LC_BOX : k == "building"? ICON_LC_BUILDING_2 : k == "bridge"? ICON_LC_BRIDGE : ICON_LC_BOXES;
            if(ImGui::Selectable((std::string(icon) + "  " + n).c_str(),a.selected == fi)) a.selected = a.selected == fi? -1 : fi;
            if(a.selected == fi)
            {
                ImGui::Indent(12.0f * s);
                std::string nm = n;
                ImGui::SetNextItemWidth(-1);
                if(ImGui::InputText("##name",&nm)) sl->SetFeatureAttribute(fi,std::string("name"),nm);
                auto edit = [&](const char * label, const char * attr, double def, double mn, double mx, const char * unit)
                {
                    float f = (float)(FHAttr(sl,attr,fi,def));
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(label);
                    ImGui::SameLine(150.0f * s);
                    ImGui::SetNextItemWidth(110.0f * s);
                    if(ImGui::DragFloat((std::string("##") + attr).c_str(),&f,0.05f,(float)(mn),(float)(mx),(std::string("%.2f ") + unit).c_str()))
                    {
                        sl->SetFeatureAttribute(fi,std::string(attr),(double)(f));
                        FHStructDisplayHeights(sl,fi);
                        FHStructChanged(v);
                    }
                };
                if(k == "levee") { edit("Crest height","height",3,0.1,50,"m"); edit("Crest width","crest",3,0.5,50,"m"); edit("Side slope","slope",2,0.5,10,""); }
                else if(k == "wall") { edit("Height","height",2,0.1,30,"m"); edit("Thickness","width",0.3,0.05,5,"m"); }
                else if(k == "building") edit("Height","height",6,1,300,"m");
                else if(k == "bridge") { edit("Clearance","deck_bottom",5,0.5,100,"m"); edit("Deck thickness","deck_thickness",1.2,0.2,10,"m"); edit("Deck width","deck_width",8,1,60,"m"); edit("Pier spacing","pier_spacing",30,0,500,"m"); edit("Pier size","pier_size",1.5,0.2,20,"m"); }
                else { edit("Rotation","rotation",0,-360,360,"deg"); edit("Scale","scale",1,0.001,1000,"x"); FHUI::TextSecondary("%s",std::filesystem::path(FHAttrS(sl,"file",fi)).filename().string().c_str()); }
                if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Remove",ImVec2(-1,0))) del = fi;
                ImGui::Unindent(12.0f * s);
            }
            ImGui::PopID();
        }
        if(del >= 0)
        {
            sl->RemoveFeature(del);
            a.selected = -1;
            FHStructChanged(v);
        }
        ImGui::Checkbox("Use in the next runs",&a.use_in_runs);
        if(ImGui::IsItemHovered()) FHUI::ShowTooltip("The flood, landslide, wind and tsunami models get what blocks the flow as barriers: levees and walls, buildings, the piers of bridges, the parts of objects on the ground.");
        if(FHUI::SecondaryButton(ICON_LC_DOWNLOAD "  Export as 3D model...",ImVec2(-1,0)))
        {
            std::vector<std::string> fs = openFileDialog({{"glb","glTF binary"},{"obj","Wavefront OBJ"}},true,false);
            std::string f = fs.empty()? std::string() : fs[0];
            std::string dem;
            for(const auto & it : GetDataCatalog().ItemsOfType<GeoMapf>()) { std::string n = it->Name(); for(char & ch : n) ch = (char)(std::tolower((unsigned char)(ch))); if(n.find("elevation") != std::string::npos || n.find("dem") != std::string::npos) { dem = it->Name(); break; } }
            if(!f.empty() && !dem.empty())
            {
                std::string path = (std::filesystem::path(CLIRunRoot()) / "measures" / "structures.geojson").string();
                std::error_code ec;
                std::filesystem::create_directories(std::filesystem::path(path).parent_path(),ec);
                std::filesystem::remove(path,ec);
                SaveVector(sf,path,"GeoJSON",false);
                GetDataCatalog().Remove("Structures (file)");
                GetDataCatalog().Load(path,"Structures (file)","Structures");
                m_Window->Command("RunToolAsync(\"StructureModel\", " + ScriptQuote("structures=Structures (file); dem=" + dem + "; file=" + f) + ")");
            }else if(!f.empty()) Message("No elevation","The structures stand on an elevation: open or download one first.",2);
        }
    }
    //the loads
    ImGui::Spacing();
    FHUI::SectionHeader("Loads");
    {
        const char * modes[] = {"Water","Wind"};
        for(int i = 0; i < 2; i++) { if(i) ImGui::SameLine(); if(ImGui::RadioButton(modes[i],a.load == i)) a.load = i; }
        // the maps on the map, for the choices
        std::vector<std::string> maps;
        for(const auto & it : GetDataCatalog().ItemsOfType<GeoMapf>()) maps.push_back(it->Name());
        auto pick = [&](const char * label, std::string & v, std::initializer_list<const char *> guess)
        {
            if(v.empty() || !GetDataCatalog().Find(v))
            {
                v.clear();
                for(const std::string & m : maps) { std::string l = m; for(char & ch : l) ch = (char)(std::tolower((unsigned char)(ch))); for(const char * g : guess) if(v.empty() && l.find(g) != std::string::npos) v = m; }
            }
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine(110.0f * s);
            ImGui::SetNextItemWidth(-1);
            ImGui::PushID(label);
            if(ImGui::BeginCombo("##m",v.empty()? "(none)" : v.c_str()))
            {
                if(ImGui::Selectable("(none)",v.empty())) v.clear();
                for(const std::string & m : maps) if(ImGui::Selectable(m.c_str(),m == v)) v = m;
                ImGui::EndCombo();
            }
            ImGui::PopID();
        };
        pick("Elevation",a.dem,{"elevation","dem"});
        const std::string & dem = a.dem;
        if(a.load == 0)
        {
            pick("Depth",a.depth,{"inundation","water height","depth","wave height"});
            pick("Velocity x",a.vx,{"velocity x","vx"});
            pick("Velocity y",a.vy,{"velocity y","vy"});
            if(a.vx.empty() || a.vy.empty()) pick("Speed",a.speed,{"velocity","speed"});
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Or a run in time");
            ImGui::SameLine(110.0f * s);
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##hist","a folder with history.json",&a.history);
            float d = (float)(a.density);
            ImGui::SetNextItemWidth(160.0f * s);
            if(ImGui::DragFloat("Density",&d,5.0f,900.0f,2700.0f,"%.0f kg/m3")) a.density = d;
        }else
        {
            ImGui::SetNextItemWidth(-1);
            ImGui::InputTextWithHint("##wf","a folder of wind layers (or empty: the wind below)",&a.wind_folder);
            float sp = (float)(a.wind_speed), dir = (float)(a.wind_dir), al = (float)(a.alpha);
            ImGui::SetNextItemWidth(160.0f * s); if(ImGui::DragFloat("At 10 m",&sp,0.2f,0,120,"%.1f m/s")) a.wind_speed = sp;
            ImGui::SetNextItemWidth(160.0f * s); if(ImGui::DragFloat("From",&dir,1,0,360,"%.0f deg")) a.wind_dir = dir;
            ImGui::SetNextItemWidth(160.0f * s); if(ImGui::DragFloat("Profile exponent",&al,0.005f,0.05f,0.5f,"%.2f")) a.alpha = al;
        }
        bool ready = sl != nullptr && sl->GetFeatureCount() > 0 && !dem.empty() && (a.load == 1 || !a.depth.empty() || !a.history.empty());
        ImGui::BeginDisabled(!ready || a.waiting);
        if(FHUI::PrimaryButton(a.waiting? ICON_LC_LOADER "  Computing..." : ICON_LC_CHART_BAR "  Compute the loads",ImVec2(-1,0)))
        {
            std::error_code ec;
            std::filesystem::path dir = std::filesystem::path(CLIRunRoot()) / "structures";
            std::filesystem::create_directories(dir,ec);
            std::string path = (dir / "structures.geojson").string();
            std::filesystem::remove(path,ec);
            SaveVector(sf,path,"GeoJSON",false);
            GetDataCatalog().Remove("Structures (file)");
            GetDataCatalog().Load(path,"Structures (file)","Structures");
            a.table = (dir / "loads.csv").string();
            std::filesystem::remove(a.table,ec);
            std::filesystem::remove(std::filesystem::path(a.table).replace_extension("").string() + "_time.csv",ec);
            std::string args = "structures=Structures (file); dem=" + dem + "; load=" + std::string(a.load == 0? "water" : "wind") + "; table=" + a.table + "; gltf=" + (dir / "loads.glb").string();
            if(a.load == 0)
            {
                if(!a.history.empty()) args += "; history=" + a.history;
                else
                {
                    args += "; depth=" + a.depth;
                    if(!a.vx.empty() && !a.vy.empty()) args += "; vx=" + a.vx + "; vy=" + a.vy;
                    else if(!a.speed.empty()) args += "; speed=" + a.speed;
                }
                args += "; density=" + std::to_string(a.density);
            }else
            {
                if(!a.wind_folder.empty()) args += "; wind_folder=" + a.wind_folder;
                args += "; wind_speed=" + std::to_string(a.wind_speed) + "; wind_direction=" + std::to_string(a.wind_dir) + "; roughness_exponent=" + std::to_string(a.alpha);
            }
            m_Window->Command("RunToolAsync(\"StructureLoads\", " + ScriptQuote(args) + ")");
            a.waiting = true;
            a.status.clear();
        }
        ImGui::EndDisabled();
        if(a.waiting && std::filesystem::exists(a.table))
        {
            a.waiting = false;
            FHReadLoads(a);
            // the faces in 3D, colored by the largest pressure
            for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
            {
                std::string n = l? l->GetName() : "";
                if(n.find("loads on the faces") == std::string::npos && n.find("faces") != 0) continue;
                MapLayerStyle * st = l->GetStyleRP();
                if(st == nullptr) continue;
                st->m_Extrude3D = true;
                st->m_ExtrudeAttribute = "height";
                st->m_FillStyle.m_AttributeName = "p_max_kPa";
                if(const FHGradientPreset * p = FHFindGradient("Pressure")) st->m_FillStyle.m_ColorGradient1 = FHGradientOf(*p,nullptr,nullptr);
            }
        }
        if(!a.rows.empty())
        {
            //the structure of the charts
            std::vector<std::string> names;
            for(const FHStructRow & r : a.rows) if(std::find(names.begin(),names.end(),r.structure) == names.end()) names.push_back(r.structure);
            ImGui::SetNextItemWidth(-1);
            if(ImGui::BeginCombo("##show",a.show.c_str()))
            {
                for(const std::string & n : names) if(ImGui::Selectable(n.c_str(),n == a.show)) a.show = n;
                ImGui::EndCombo();
            }
            double fx = 0, fy = 0, fz = 0;
            std::vector<const FHStructRow *> rs;
            for(const FHStructRow & r : a.rows) if(r.structure == a.show) { rs.push_back(&r); fx += r.fx; fy += r.fy; fz += r.fz; }
            double mom = 0;
            if(a.series.count(a.show)) for(const auto & q : a.series[a.show]) mom = std::max(mom,q[5]);
            // the totals as tiles
            ImGui::Text("%s horizontal", FHKN(std::hypot(fx,fy)).c_str());
            ImGui::SameLine(0,16.0f * s);
            ImGui::Text("%s vertical",FHKN(fz).c_str());
            if(mom > 0) { ImGui::SameLine(0,16.0f * s); ImGui::Text("%s m overturning",FHKN(mom).c_str()); }
            //the force on every face
            std::vector<double> h, p;
            std::vector<std::string> lab;
            std::vector<const char *> labp;
            for(const FHStructRow * r : rs) if(r->fh > 1.0 || r->p_max > 1.0) { h.push_back(r->fh / 1e3); p.push_back(r->p_max / 1e3); std::string l = r->face; size_t q = l.find(": "); lab.push_back(q != std::string::npos? l.substr(q + 2) : l); }
            for(const std::string & l : lab) labp.push_back(l.c_str());
            if(!h.empty() && ImPlot::BeginPlot("##faces",ImVec2(-1,std::max(140.0f,22.0f * h.size()) * s),ImPlotFlags_NoMenus | ImPlotFlags_NoLegend))
            {
                std::vector<double> ys(h.size());
                for(size_t i = 0; i < ys.size(); i++) ys[i] = (double)(i);
                ImPlot::SetupAxes("kN",nullptr,ImPlotAxisFlags_AutoFit,ImPlotAxisFlags_AutoFit);
                ImPlot::SetupAxisTicks(ImAxis_Y1,ys.data(),(int)(ys.size()),labp.data());
                ImPlotSpec spec;
                spec.Flags = ImPlotBarsFlags_Horizontal;
                ImPlot::PlotBars("horizontal force",h.data(),(int)(h.size()),0.6,0.0,spec);
                ImPlot::EndPlot();
            }
            //in time
            if(a.series.count(a.show) && a.series[a.show].size() > 1)
            {
                const auto & q = a.series[a.show];
                std::vector<double> t, fhh, fzz;
                for(const auto & e : q) { t.push_back(e[0] / 60.0); fhh.push_back(e[4] / 1e3); fzz.push_back(e[3] / 1e3); }
                if(ImPlot::BeginPlot("##time",ImVec2(-1,170.0f * s),ImPlotFlags_NoMenus))
                {
                    ImPlot::SetupAxes("minutes","kN",ImPlotAxisFlags_AutoFit,ImPlotAxisFlags_AutoFit);
                    ImPlot::PlotLine("horizontal",t.data(),fhh.data(),(int)(t.size()));
                    ImPlot::PlotLine("vertical",t.data(),fzz.data(),(int)(t.size()));
                    ImPlot::EndPlot();
                }
            }
            //the table
            if(ImGui::BeginTable("##loads",4,ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY,ImVec2(-1,std::min(260.0f,26.0f * (rs.size() + 1)) * s)))
            {
                ImGui::TableSetupColumn("Face");
                ImGui::TableSetupColumn("Force",ImGuiTableColumnFlags_WidthFixed,80.0f * s);
                ImGui::TableSetupColumn("Max pressure",ImGuiTableColumnFlags_WidthFixed,90.0f * s);
                ImGui::TableSetupColumn("Impact",ImGuiTableColumnFlags_WidthFixed,70.0f * s);
                ImGui::TableHeadersRow();
                for(const FHStructRow * r : rs)
                {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    std::string l = r->face; size_t q = l.find(": ");
                    ImGui::TextUnformatted(q != std::string::npos? l.substr(q + 2).c_str() : l.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(FHKN(std::sqrt(r->fx * r->fx + r->fy * r->fy + r->fz * r->fz)).c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f kPa",r->p_max / 1e3);
                    ImGui::TableNextColumn(); if(r->impact > 0) ImGui::TextUnformatted(FHKN(r->impact).c_str()); else FHUI::TextSecondary("-");
                }
                ImGui::EndTable();
            }
            ImGui::PushTextWrapPos(0);
            FHUI::TextSecondary("Estimates for screening and design checks (FEMA P-55, ASCE 7, EN 1991-1-4), not a structural analysis. Impact: one floating object of 1000 lb, a point load, not in the totals.");
            ImGui::PopTextWrapPos();
            if(FHUI::SecondaryButton(ICON_LC_FOLDER_OPEN "  Open the tables",ImVec2(-1,0))) m_Window->Command("RevealInExplorer(" + ScriptQuote(a.table) + ")");
        }
        (void)c;
    }
    EndDrawer();
}

#endif
