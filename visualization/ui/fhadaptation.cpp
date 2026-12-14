#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * Adaptation: the measures of the database of adaptation options (common/registry/adaptationdb.h) on the map
 *  - choose a hazard, find an option (green, gray, model inputs) with its description, cost and maintenance
 *  - draw it on the map (line, area or point) with its values, or take the shapes of a vector layer (the values from
 *    its attributes, found by their names)
 *  - the measures are vector layers "Measures: <layer>" (editable with the shape editor), with an overview of what,
 *    how much and the indicative cost
 *  - the runs of the models get them: every layer as the option of the model with the same name (barriers,
 *    adaptations, channels, ...)
 */

#include "fhshell.h"
#include "fhui.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../../geospatial/shape/shapefile.h"
#include "../../common/registry/adaptationdb.h"
#include "../../common/registry/clitools.h"
#include <cmath>
#include <algorithm>
#include <sstream>
#include <filesystem>
#include "misc/cpp/imgui_stdlib.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../../util/platform/openexternal.h"
#include "../../geospatial/geocoordtransform.h"
#include "../../io/iogdalshape.h"
#include "../../util/textnumber.h"

struct FHAdaptState
{
    std::string hazard = "flood";
    std::string search;
    std::string selected;
    bool show_expert = false;
    std::map<std::string,double> values;        // of the selected option
    std::map<std::string,std::string> texts;
    bool drawing = false;
    std::vector<std::pair<double,double>> pts;  // longitude, latitude
    bool use_in_runs = true;
    std::string import_layer;
};

FHAdaptState & FHShell::AS()
{
    if(!m_AS)
    {
        m_AS = std::make_shared<FHAdaptState>();
    }
    return *m_AS;
}

void FHShell::SetAdaptationHazard(const std::string & hazard)
{
    if(AS().hazard != hazard)
    {
        AS().hazard = hazard;
        AS().selected.clear();
    }
}

static std::string FHMeasuresLayerName(const std::string & key)
{
    const FHAdaptLayer * l = FHAdaptationDB::Get().Layer(key);
    return "Measures: " + (l != nullptr && !l->name.empty()? l->name : key);
}

// the hazard of the database for a tool (AutoHazardFlood, RunFastFlood, SimulateFullFlood, ...)
std::string FHHazardOfTool(const std::string & tool_id)
{
    std::string t = tool_id;
    std::transform(t.begin(),t.end(),t.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    static const std::pair<const char *,const char *> map[] = {
        {"tsunami","tsunami"},{"slide","landslide"},{"landslide","landslide"},{"coast","coastal"},{"wave","coastal"},{"fire","wildfire"},{"erosion","erosion"},
        {"noise","noise"},{"hail","hail"},{"heat","heat"},{"drought","drought"},{"wind","wind"},{"flood","flood"}
    };
    for(const auto & m : map)
    {
        if(t.find(m.first) != std::string::npos) return m.second;
    }
    return "";
}

// length (m) of the lines and area (m²) of the polygons of a feature in longitude and latitude
static void FHFeatureSize(Feature * f, double & length, double & area)
{
    length = 0.0;
    area = 0.0;
    for(int s = 0; s < f->GetShapeCount(); s++)
    {
        LSMShape * sh = f->GetShape(s);
        int n = sh->GetVertexCount();
        if(n < 2)
        {
            continue;
        }
        double lat0 = 0.0;
        for(int i = 0; i < n; i++) lat0 += sh->GetVertex(i).y;
        lat0 /= n;
        double kx = 111320.0 * std::cos(lat0 * M_PI/180.0), ky = 110540.0;
        double a = 0.0;
        for(int i = 0; i < n; i++)
        {
            LSMVector2 p = sh->GetVertex(i), q = sh->GetVertex((i + 1) % n);
            if(i + 1 < n || sh->GetType() == FH_SHAPE_POLYGON)
            {
                length += std::sqrt(std::pow((q.x - p.x) * kx,2.0) + std::pow((q.y - p.y) * ky,2.0));
            }
            a += (p.x * kx) * (q.y * ky) - (q.x * kx) * (p.y * ky);
        }
        if(sh->GetType() == FH_SHAPE_POLYGON)
        {
            area += std::fabs(a) * 0.5;
        }
    }
}

// the vector layer of the measures of a layer of the models (made when needed)
static MapVectorLayer * FHMeasuresLayer(FFUIWindow * w, const std::string & key, bool create)
{
    std::string name = FHMeasuresLayerName(key);
    for(const std::shared_ptr<UILayer> & l : w->Layers())
    {
        if(l && l->GetName() == name)
        {
            MapVectorLayer * v = dynamic_cast<MapVectorLayer *>(l.get());
            if(v != nullptr && v->m_VectorDataProvider && v->m_VectorDataProvider->GetShapeFile(0) != nullptr)
            {
                return v;
            }
        }
    }
    if(!create)
    {
        return nullptr;
    }
    ShapeFile * sf = new ShapeFile();
    sf->AddLayer(new ShapeLayer());
    sf->SetProjection(GeoProjection::GetFromEPSG(4326));
    std::shared_ptr<MapVectorLayer> l = std::make_shared<MapVectorLayer>(sf);
    l->SetName(name);
    l->SetProjection(GeoProjection::GetFromEPSG(4326));
    //lines and edges in a color of measures
    l->GetStyleRP()->m_LineStyle.m_Color1 = ColorF(0.85f,0.33f,0.10f,1.0f);
    l->GetStyleRP()->m_LineStyle.m_Size = 3.0;
    l->GetStyleRP()->m_FillStyle.m_Color1 = ColorF(0.95f,0.55f,0.15f,0.35f);
    w->AddLayer(l);
    return l.get();
}

static void FHMeasureChanged(MapVectorLayer * v)
{
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    v->m_DoDirectReplaceBufferUpdate = true;
    if(sf != nullptr && sf->GetFeatureCount() > 0)
    {
        v->SetExtent(sf->GetAndCalcBoundingBox());
    }
}

// the values of an option on a feature (attributes made when the layer does not have them yet)
static void FHSetMeasureAttributes(ShapeLayer * sl, int fi, const FHAdaptOption & o, const std::map<std::string,double> & values, const std::map<std::string,std::string> & texts)
{
    auto ensure = [&](const std::string & name, int type)
    {
        if(sl->GetAttributeListIndex(name) < 0)
        {
            sl->AddAttribute(name,type);
        }
    };
    ensure("measure_id",ATTRIBUTE_TYPE_STRING);
    ensure("measure_name",ATTRIBUTE_TYPE_STRING);
    sl->SetFeatureAttribute(fi,std::string("measure_id"),o.id);
    sl->SetFeatureAttribute(fi,std::string("measure_name"),o.name);
    for(const FHAdaptParam & p : o.params)
    {
        if(p.numeric)
        {
            ensure(p.key,ATTRIBUTE_TYPE_FLOAT64);
            auto it = values.find(p.key);
            sl->SetFeatureAttribute(fi,p.key,(double)(it != values.end()? it->second : p.value));
        }else
        {
            ensure(p.key,ATTRIBUTE_TYPE_STRING);
            auto it = texts.find(p.key);
            sl->SetFeatureAttribute(fi,p.key,it != texts.end()? it->second : p.text);
        }
    }
}

void FHShell::AddMeasure(const std::string & option_id, const std::vector<std::pair<double,double>> & pts)
{
    FHAdaptState & a = AS();
    const FHAdaptOption * o = FHAdaptationDB::Get().Find(option_id);
    if(o == nullptr || o->layer.empty() || pts.empty())
    {
        return;
    }
    MapVectorLayer * v = FHMeasuresLayer(m_Window,o->layer,true);
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    if(sf->GetLayerCount() == 0) sf->AddLayer(new ShapeLayer());
    ShapeLayer * sl = sf->GetLayer(0);
    Feature * f = new Feature();
    if(o->geometry == "point")
    {
        f->AddShape(new LSMPoint(pts[0].first,pts[0].second));
    }else if(o->geometry == "polygon" && pts.size() >= 3)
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
    FHSetMeasureAttributes(sl,fi,*o,a.values,a.texts);
    FHMeasureChanged(v);
    GetCommandLog().Add("ui","// measure added: " + o->name,1);
}

// a measure from a script: points as longitude, latitude, ...; values as "key=value; key=value"
bool FHShell::AddMeasureFromScript(const std::string & option_id, const std::vector<double> & lonlat, const std::string & values, std::string & err)
{
    const FHAdaptOption * o = FHAdaptationDB::Get().Find(option_id);
    if(o == nullptr)
    {
        err = "No adaptation option " + option_id + " (AdaptationOptions lists them)";
        return false;
    }
    if(o->layer.empty() || o->geometry.empty())
    {
        err = o->name + " is not drawn on the map (it changes the land cover or a setting of the model)";
        return false;
    }
    std::vector<std::pair<double,double>> pts;
    for(size_t i = 0; i + 1 < lonlat.size(); i += 2) pts.push_back({lonlat[i],lonlat[i + 1]});
    size_t need = o->geometry == "point"? 1 : (o->geometry == "polygon"? 3 : 2);
    if(pts.size() < need)
    {
        err = o->name + " is drawn as a " + o->geometry + ": it needs at least " + std::to_string(need) + " points";
        return false;
    }
    FHAdaptState & a = AS();
    std::map<std::string,double> keep_v = a.values;
    std::map<std::string,std::string> keep_t = a.texts;
    a.values.clear();
    a.texts.clear();
    std::stringstream ss(values);
    std::string item;
    while(std::getline(ss,item,';'))
    {
        size_t eq = item.find('=');
        if(eq == std::string::npos) continue;
        std::string k = item.substr(0,eq), v = item.substr(eq + 1);
        auto trim = [](std::string & s){ s.erase(0,s.find_first_not_of(" \t")); s.erase(s.find_last_not_of(" \t") + 1); };
        trim(k);
        trim(v);
        auto lower = [](std::string s){ for(char & ch : s) ch = (char)(std::tolower((unsigned char)(ch))); return s; };
        bool known = false;
        for(const FHAdaptParam & p : o->params)
        {
            if(p.key != k && std::find(p.aliases.begin(),p.aliases.end(),lower(k)) == p.aliases.end()) continue;
            known = true;
            if(p.numeric)
            {
                char * end = nullptr;
                double d = std::strtod(v.c_str(),&end);
                if(end == v.c_str())
                {
                    err = p.key + " needs a number (not " + v + ")";
                    a.values = keep_v;
                    a.texts = keep_t;
                    return false;
                }
                a.values[p.key] = d;
            }else
            {
                a.texts[p.key] = v;
            }
        }
        if(!known)
        {
            std::string names;
            for(const FHAdaptParam & p : o->params) names += (names.empty()? "" : ", ") + p.key;
            err = o->name + " has no parameter " + k + " (it has: " + (names.empty()? std::string("none") : names) + ")";
            a.values = keep_v;
            a.texts = keep_t;
            return false;
        }
    }
    AddMeasure(option_id,pts);
    SetAdaptationHazard(o->hazard);
    a.values = keep_v;
    a.texts = keep_t;
    return true;
}

// the shapes of a vector layer as measures of an option: values from attributes with a known name, else the values set
static int FHImportMeasures(FFUIWindow * w, const std::string & layer, const FHAdaptOption & o, const std::map<std::string,double> & values, const std::map<std::string,std::string> & texts, std::string & report)
{
    std::shared_ptr<UILayer> src;
    for(const std::shared_ptr<UILayer> & l : w->Layers())
    {
        if(l && l->GetName() == layer) src = l;
    }
    MapVectorLayer * sv = src? dynamic_cast<MapVectorLayer *>(src.get()) : nullptr;
    ShapeFile * ssf = sv != nullptr && sv->m_VectorDataProvider? sv->m_VectorDataProvider->GetShapeFile(0) : nullptr;
    if(ssf == nullptr || ssf->GetLayerCount() == 0)
    {
        report = "The layer has no shapes in memory";
        return 0;
    }
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(sv->GetProjection(),GeoProjection::GetFromEPSG(4326));
    MapVectorLayer * v = FHMeasuresLayer(w,o.layer,true);
    ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
    if(sf->GetLayerCount() == 0) sf->AddLayer(new ShapeLayer());
    ShapeLayer * dl = sf->GetLayer(0);
    //which attribute of the source gives which value
    std::map<std::string,int> from;
    ShapeLayer * l0 = ssf->GetLayer(0);
    for(const FHAdaptParam & p : o.params)
    {
        for(int ai = 0; ai < l0->GetNumberOfAttributes() && from.count(p.key) == 0; ai++)
        {
            std::string an = l0->GetAttributeName(ai);
            std::transform(an.begin(),an.end(),an.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            for(const std::string & al : p.aliases)
            {
                if(an == al)
                {
                    from[p.key] = ai;
                    break;
                }
            }
        }
    }
    int n = 0;
    for(int li = 0; li < ssf->GetLayerCount(); li++)
    {
        ShapeLayer * sl = ssf->GetLayer(li);
        for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
        {
            Feature * f = sl->GetFeature(fi)->Copy();
            //to longitude and latitude
            if(tr != nullptr)
            {
                for(int s = 0; s < f->GetShapeCount(); s++)
                {
                    LSMShape * sh = f->GetShape(s);
                    for(int k = 0; k < sh->GetVertexCount(); k++)
                    {
                        LSMVector2 p = sh->GetVertex(k);
                        BoundingBox b = tr->Transform(BoundingBox(p.x,p.x,p.y,p.y));
                        sh->SetVertex(k,LSMVector2((float)(b.GetMinX()),(float)(b.GetMinY())));
                    }
                }
            }
            int di = dl->AddFeature(f);
            if(di < 0) di = dl->GetFeatureCount() - 1;
            std::map<std::string,double> vals = values;
            std::map<std::string,std::string> txts = texts;
            if(li == 0)
            {
                for(const auto & kv : from)
                {
                    std::string sv2 = sl->GetAttributeValue(kv.second,fi);
                    char * end = nullptr;
                    double d = std::strtod(sv2.c_str(),&end);
                    if(end != sv2.c_str() && std::isfinite(d)) vals[kv.first] = d;
                    else txts[kv.first] = sv2;
                }
            }
            FHSetMeasureAttributes(dl,di,o,vals,txts);
            n++;
        }
    }
    FHMeasureChanged(v);
    std::string used;
    for(const auto & kv : from) used += (used.empty()? "" : ", ") + kv.first + " from " + l0->GetAttributeName(kv.second);
    report = std::to_string(n) + " shapes" + (used.empty()? std::string(", the values set here") : ", " + used);
    return n;
}

// the measures as files for the models: the layer name of the models and a GeoJSON file
std::vector<std::pair<std::string,std::string>> FHShell::MeasureFiles(const std::string & hazard)
{
    std::vector<std::pair<std::string,std::string>> r;
    if(m_AS && !m_AS->use_in_runs)
    {
        return r;
    }
    std::error_code ec;
    std::filesystem::path dir = std::filesystem::path(CLIRunRoot()) / "measures";
    for(const auto & kv : FHAdaptationDB::Get().Layers())
    {
        MapVectorLayer * v = FHMeasuresLayer(m_Window,kv.first,false);
        if(v == nullptr || !v->IsActive())
        {
            continue;
        }
        ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
        if(sf == nullptr || sf->GetFeatureCount() == 0)
        {
            continue;
        }
        //only the measures of this hazard (or of no hazard in particular)
        if(!hazard.empty())
        {
            bool any = false;
            ShapeLayer * sl = sf->GetLayer(0);
            int ai = sl->GetAttributeListIndex("measure_id");
            for(int fi = 0; fi < sl->GetFeatureCount() && !any; fi++)
            {
                const FHAdaptOption * o = ai >= 0? FHAdaptationDB::Get().Find(sl->GetAttributeValue(ai,fi)) : nullptr;
                any = o == nullptr || o->hazard == hazard;
            }
            if(!any)
            {
                continue;
            }
        }
        std::filesystem::create_directories(dir,ec);
        std::string path = (dir / (kv.first + ".geojson")).string();
        std::filesystem::remove(path,ec);
        SaveVector(sf,path,"GeoJSON",false);
        if(std::filesystem::exists(path,ec))
        {
            r.push_back({kv.second.option,path});
        }
    }
    //the structures: their barriers, with those of the measures in one file (the programs take one)
    if(hazard.empty() || hazard == "flood" || hazard == "landslide" || hazard == "wind" || hazard == "tsunami")
    {
        std::string sb = StructureBarrierFile();
        if(!sb.empty())
        {
            auto it = std::find_if(r.begin(),r.end(),[](const std::pair<std::string,std::string> & p) { return p.first == "barriers"; });
            if(it == r.end()) r.push_back({"barriers",sb});
            else
            {
                ShapeFile * a = LoadVector(it->second), * b = LoadVector(sb);
                if(a != nullptr && b != nullptr && a->GetLayerCount() > 0 && b->GetLayerCount() > 0)
                {
                    ShapeLayer * la = a->GetLayer(0), * lb = b->GetLayer(0);
                    if(la->GetAttributeIndex("height") < 0) la->AddAttribute("height",ATTRIBUTE_TYPE_FLOAT64);
                    for(int fi = 0; fi < lb->GetFeatureCount(); fi++)
                    {
                        int fo = la->AddFeature(lb->GetFeature(fi)->Copy());
                        if(fo < 0) fo = la->GetFeatureCount() - 1;
                        la->SetFeatureAttribute(fo,std::string("height"),std::atof(lb->GetAttributeValue(lb->GetAttributeIndex("height"),fi).c_str()));
                    }
                    std::string merged = (dir / "barriers_all.geojson").string();
                    std::filesystem::remove(merged,ec);
                    SaveVector(a,merged,"GeoJSON",false);
                    it->second = merged;
                }
                if(a) { a->Destroy(); delete a; }
                if(b) { b->Destroy(); delete b; }
            }
        }
    }
    return r;
}

void FHShell::DrawAdaptationTool()
{
    if(!m_AS || !m_AS->drawing)
    {
        return;
    }
    FHAdaptState & a = *m_AS;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGuiIO & io = ImGui::GetIO();
    const FHAdaptOption * o = FHAdaptationDB::Get().Find(a.selected);
    if(o == nullptr || m_MapTool != MapTool::DrawMeasure)
    {
        //stopped (Esc): a line or area that has enough points is kept
        if(o != nullptr && a.pts.size() >= (o->geometry == "polygon"? 3u : 2u))
        {
            AddMeasure(o->id,a.pts);
        }
        a.drawing = false;
        a.pts.clear();
        m_Window->GetMapWidget()->SetLeftDragBlocked(false);
        return;
    }
    if(m_CursorOnMap && !io.WantCaptureMouse && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left,6.0f * s))
    {
        if(o->geometry == "point")
        {
            AddMeasure(o->id,{{m_CursorLon,m_CursorLat}});
        }else if(a.pts.empty() || std::fabs(a.pts.back().first - m_CursorLon) > 1e-12 || std::fabs(a.pts.back().second - m_CursorLat) > 1e-12)
        {
            a.pts.push_back({m_CursorLon,m_CursorLat});
        }
    }
    bool done = (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && m_CursorOnMap && !io.WantCaptureMouse) || (ImGui::IsKeyPressed(ImGuiKey_Enter,false) && !io.WantTextInput);
    if(done && a.pts.size() >= (o->geometry == "polygon"? 3u : 2u))
    {
        AddMeasure(o->id,a.pts);
        a.pts.clear();
    }
    //the shape that is drawn
    ImDrawList * fg = ImGui::GetBackgroundDrawList();
    fg->PushClipRect(m_MapMin,m_MapMax,true);
    std::vector<ImVec2> sp;
    for(const auto & p : a.pts)
    {
        ImVec2 q;
        if(LonLatToScreen(p.first,p.second,q)) sp.push_back(q);
    }
    if(m_CursorOnMap && !sp.empty()) sp.push_back(io.MousePos);
    if(o->geometry == "polygon" && sp.size() > 2) sp.push_back(sp[0]);
    ImU32 col = IM_COL32(217,84,26,255);
    if(sp.size() >= 2)
    {
        fg->AddPolyline(sp.data(),(int)(sp.size()),IM_COL32(255,255,255,220),0,5.0f * s);
        fg->AddPolyline(sp.data(),(int)(sp.size()),col,0,2.5f * s);
    }
    for(const ImVec2 & q : sp) fg->AddCircleFilled(q,3.5f * s,col);
    fg->PopClipRect();
    (void)c;
}

static const char * FHHazardLabel(const std::string & h)
{
    static const std::map<std::string,const char *> names = {
        {"flood","Flood"},{"landslide","Landslide"},{"wind","Wind"},{"heat","Heat"},{"drought","Drought"},{"coastal","Coastal"},
        {"erosion","Erosion"},{"noise","Noise"},{"wildfire","Wildfire"},{"hail","Hail"}
    };
    auto it = names.find(h);
    return it == names.end()? h.c_str() : it->second;
}

static std::string FHMoney(double v)
{
    char b[64];
    if(v >= 1e9) std::snprintf(b,sizeof(b),"$%.1fB",v/1e9);
    else if(v >= 1e6) std::snprintf(b,sizeof(b),"$%.1fM",v/1e6);
    else if(v >= 1e3) std::snprintf(b,sizeof(b),"$%.0fk",v/1e3);
    else std::snprintf(b,sizeof(b),"$%.0f",v);
    return b;
}

void FHShell::DrawAdaptation()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    FHAdaptState & a = AS();
    FHAdaptationDB & db = FHAdaptationDB::Get();
    if(!BeginDrawer("Adaptation",ICON_LC_SHIELD))
    {
        EndDrawer();
        return;
    }
    ImGui::PushTextWrapPos(0);
    FHUI::TextSecondary("Measures on the map that the next runs of the models use: draw them, or take the shapes of a layer.");
    ImGui::PopTextWrapPos();
    if(!db.Error().empty())
    {
        ImGui::TextColored(c.warning,"%s",db.Error().c_str());
    }
    //the hazard
    ImGui::SetNextItemWidth(-1);
    if(ImGui::BeginCombo("##hz",FHHazardLabel(a.hazard)))
    {
        for(const std::string & h : db.Hazards())
        {
            if(ImGui::Selectable(FHHazardLabel(h),h == a.hazard))
            {
                a.hazard = h;
                a.selected.clear();
            }
        }
        ImGui::EndCombo();
    }
    FHUI::SearchField("##adsearch",a.search,"Find a measure (levee, forest, green roof, ...)");
    ImGui::Checkbox("Expert options and model inputs",&a.show_expert);

    //the options of the hazard, by kind
    std::string q = a.search;
    std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    float list_h = std::min(260.0f * s,ImGui::GetContentRegionAvail().y * 0.4f);
    ImGui::BeginChild("##adlist",ImVec2(0,list_h),ImGuiChildFlags_Borders);
    static const std::pair<const char *,const char *> kinds[] = {{"green","Nature based (green)"},{"gray","Structures (gray)"},{"model","Model inputs"}};
    for(const auto & k : kinds)
    {
        bool header = false;
        for(const FHAdaptOption & o : db.Options())
        {
            if(o.hazard != a.hazard || o.kind != k.first || ((o.expert || o.kind == std::string("model")) && !a.show_expert))
            {
                continue;
            }
            if(!q.empty())
            {
                std::string t = o.name + " " + o.description + " " + o.layer;
                std::transform(t.begin(),t.end(),t.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
                if(t.find(q) == std::string::npos) continue;
            }
            if(!header)
            {
                ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
                ImGui::TextColored(c.text_secondary,"%s",k.second);
                ImGui::PopFont();
                header = true;
            }
            const char * icon = o.geometry == "line"? ICON_LC_SPLINE : (o.geometry == "polygon"? ICON_LC_PENTAGON : (o.geometry == "point"? ICON_LC_MAP_PIN : ICON_LC_SETTINGS_2));
            std::string label = std::string(icon) + "  " + o.name;
            if(ImGui::Selectable(label.c_str(),o.id == a.selected))
            {
                a.selected = o.id;
                a.values.clear();
                a.texts.clear();
                for(const FHAdaptParam & p : o.params)
                {
                    if(p.numeric) a.values[p.key] = p.value;
                    else a.texts[p.key] = p.text;
                }
            }
            if(ImGui::IsItemHovered())
            {
                ImGui::BeginTooltip();
                ImGui::PushTextWrapPos(std::min(360.0f * s,FHUI::TooltipWidth()));
                ImGui::TextUnformatted(o.description.c_str());
                if(!o.cost_text.empty()) ImGui::TextColored(c.text_secondary,"Cost: %s", o.cost_text.c_str());
                if(!o.maintenance.empty()) ImGui::TextColored(c.text_secondary,"Maintenance: %s",o.maintenance.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
            if(!o.cost_text.empty() && o.cost_text != "N/A")
            {
                ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::CalcTextSize(o.cost_text.c_str()).x - 4.0f * s);
                ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
                ImGui::TextColored(c.text_secondary,"%s",o.cost_text.c_str());
                ImGui::PopFont();
            }
        }
    }
    ImGui::EndChild();

    //the chosen option: its values, drawing and importing
    const FHAdaptOption * o = db.Find(a.selected);
    if(o != nullptr)
    {
        ImGui::Spacing();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(o->name.c_str());
        ImGui::PopFont();
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"%s",o->description.c_str());
        if(!o->cost_text.empty() || !o->maintenance.empty())
        {
            ImGui::TextColored(c.text_secondary,"%s%s%s",o->cost_text.empty()? "" : ("Cost " + o->cost_text).c_str(),(!o->cost_text.empty() && !o->maintenance.empty())? "   " : "",o->maintenance.empty()? "" : ("Maintenance " + o->maintenance).c_str());
        }
        if(const FHAdaptLayer * L = db.Layer(o->layer))
        {
            ImGui::TextColored(c.text_disabled,"In the models: %s (%s)",L->name.c_str(),L->option.c_str());
            FHUI::Tooltip(L->description.c_str());
        }
        ImGui::PopTextWrapPos();
        for(const FHAdaptParam & p : o->params)
        {
            ImGui::PushID(p.key.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted((p.label + (p.unit.empty()? std::string() : " (" + p.unit + ")")).c_str());
            if(!p.description.empty()) FHUI::Tooltip(p.description.c_str());
            ImGui::SameLine(ImGui::GetContentRegionAvail().x * 0.55f);
            ImGui::SetNextItemWidth(-1);
            if(p.numeric)
            {
                double v = a.values.count(p.key)? a.values[p.key] : p.value;
                if(ImGui::InputDouble("##v",&v,0.0,0.0,"%.4g")) a.values[p.key] = v;
            }else
            {
                std::string t = a.texts.count(p.key)? a.texts[p.key] : p.text;
                if(ImGui::InputText("##t",&t)) a.texts[p.key] = t;
            }
            ImGui::PopID();
        }
        if(!o->geometry.empty() && !o->layer.empty())
        {
            bool drawing = a.drawing && m_MapTool == MapTool::DrawMeasure;
            std::string what = o->geometry == "line"? "line" : (o->geometry == "polygon"? "area" : "points");
            if(drawing? FHUI::SecondaryButton((std::string(ICON_LC_CHECK "  Done drawing")).c_str(),ImVec2(-1,0)) : FHUI::PrimaryButton((std::string(ICON_LC_PENCIL "  Draw the ") + what + " on the map").c_str(),ImVec2(-1,0)))
            {
                if(drawing)
                {
                    StopMapTool();
                }else
                {
                    StopMapTool();
                    a.drawing = true;
                    a.pts.clear();
                    m_MapTool = MapTool::DrawMeasure;
                    m_Window->GetMapWidget()->SetLeftDragBlocked(true);
                }
            }
            if(drawing)
            {
                ImGui::PushTextWrapPos(0);
                FHUI::TextSecondary(o->geometry == "point"? "Every click adds one." : "Click the points, a double click (or Enter) ends the shape; draw more, Esc stops.");
                ImGui::PopTextWrapPos();
            }
            //the shapes of a layer
            std::vector<std::string> vlayers;
            for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
            {
                MapVectorLayer * v = l? dynamic_cast<MapVectorLayer *>(l.get()) : nullptr;
                if(v != nullptr && l->GetName().rfind("Measures: ",0) != 0) vlayers.push_back(l->GetName());
            }
            if(!vlayers.empty())
            {
                float bw = 90.0f * s;
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw - 6.0f * s);
                if(ImGui::BeginCombo("##imp",a.import_layer.empty()? "Take the shapes of a layer..." : a.import_layer.c_str()))
                {
                    for(const std::string & n : vlayers)
                    {
                        if(ImGui::Selectable(n.c_str(),n == a.import_layer)) a.import_layer = n;
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine(0,6.0f * s);
                ImGui::BeginDisabled(a.import_layer.empty());
                if(FHUI::SecondaryButton("Take",ImVec2(bw,0)))
                {
                    std::string report;
                    int n = FHImportMeasures(m_Window,a.import_layer,*o,a.values,a.texts,report);
                    Message(n > 0? "Measures added" : "No measures added",report,n > 0? 1 : 2);
                }
                ImGui::EndDisabled();
                FHUI::Tooltip("The values come from attributes with a known name (height, h, manning, ksat, width, ...); missing ones get the values above");
            }
        }
        if(!o->examples.empty() && ImGui::TreeNode("Examples"))
        {
            for(const FHAdaptExample & e : o->examples)
            {
                ImGui::PushID(e.url.c_str());
                ImGui::PushTextWrapPos(0);
                if(ImGui::Selectable((e.project + " (" + e.country + ")").c_str()))
                {
                    FHOpenExternal(e.url);
                }
                FHUI::Tooltip((e.document + "\n" + e.url).c_str());
                ImGui::PopTextWrapPos();
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }

    //what is on the map: per layer of the models, every measure with its size and indicative cost
    FHUI::SectionHeader("Measures on the map");
    double tot_lo = 0.0, tot_hi = 0.0;
    int total = 0;
    for(const auto & kv : db.Layers())
    {
        MapVectorLayer * v = FHMeasuresLayer(m_Window,kv.first,false);
        if(v == nullptr) continue;
        ShapeFile * sf = v->m_VectorDataProvider->GetShapeFile(0);
        if(sf == nullptr || sf->GetLayerCount() == 0 || sf->GetFeatureCount() == 0) continue;
        ShapeLayer * sl = sf->GetLayer(0);
        ImGui::PushID(kv.first.c_str());
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(kv.second.name.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        if(ImGui::SmallButton(ICON_LC_PENCIL "##ed"))
        {
            StartVectorEdit(v->GetName());
        }
        FHUI::Tooltip("Edit the shapes and their values");
        int ai_id = sl->GetAttributeListIndex("measure_id");
        int remove = -1;
        for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
        {
            Feature * f = sl->GetFeature(fi);
            const FHAdaptOption * mo = ai_id >= 0? db.Find(sl->GetAttributeValue(ai_id,fi)) : nullptr;
            double len = 0.0, area = 0.0;
            FHFeatureSize(f,len,area);
            std::string size = area > 0.0? (area >= 1e4? std::to_string((int)(std::round(area/1e4 * 100.0)) / 100) + "." + std::to_string(((int)(std::round(area/1e4 * 100.0))) % 100) + " ha" : std::to_string((int)(area)) + " m²") : (len > 0.0? std::to_string((int)(len)) + " m" : std::string("1"));
            double lo = 0.0, hi = 0.0;
            std::string basis;
            double height = 0.0;
            for(const char * hk : {"height","depth_m","height_m","crest_height_m"})
            {
                int hi_idx = sl->GetAttributeListIndex(hk);
                if(hi_idx >= 0)
                {
                    TryParseNumber(sl->GetAttributeValue(hi_idx,fi), height);
                    break;
                }
            }
            bool has_cost = mo != nullptr && FHAdaptationDB::Cost(*mo,len,area,1,height,lo,hi,basis);
            if(has_cost)
            {
                tot_lo += lo;
                tot_hi += hi;
            }
            total++;
            ImGui::PushID(fi);
            ImGui::BulletText("%s  %s",mo != nullptr? mo->name.c_str() : "Shape",size.c_str());
            if(has_cost)
            {
                FHUI::Tooltip((FHMoney(lo) + " to " + FHMoney(hi) + " for " + basis).c_str());
            }
            ImGui::SameLine(ImGui::GetContentRegionMax().x - ImGui::GetFrameHeight());
            if(ImGui::SmallButton(ICON_LC_X)) remove = fi;
            ImGui::PopID();
        }
        if(remove >= 0)
        {
            sl->RemoveFeature(remove);
            FHMeasureChanged(v);
        }
        ImGui::PopID();
    }
    if(total == 0)
    {
        FHUI::TextSecondary("None yet.");
    }else
    {
        ImGui::Spacing();
        if(tot_hi > 0.0)
        {
            ImGui::Text("Indicative cost %s to %s",FHMoney(tot_lo).c_str(),FHMoney(tot_hi).c_str());
            FHUI::Tooltip("From the unit costs of the options times the length, area, volume or number; an indication, not an estimate of a project");
        }
        ImGui::Checkbox("Use in the next runs",&a.use_in_runs);
        FHUI::Tooltip("Every layer of measures goes to the models as the option of the same name (barriers, adaptations, channels, ...) when the model has it");
    }
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
    ImGui::TextColored(c.text_disabled,"%zu options, database: %s",db.Options().size(),db.Source().c_str());
    ImGui::PopFont();
    EndDrawer();
}

#endif
