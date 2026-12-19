// New data from scratch (Data > Create): an empty raster, vector layer or 3D field. The coordinate system, the extent and
// the cell size are typed, copied from data that is open (all three at once), taken from the map view, or dragged on the
// map. The new data is added to the session and shown; a raster or vector layer can be edited right away.
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "fhcrs.h"
#include "../fhfield3d.h"
#include "../../geospatial/geocoordtransform.h"

namespace
{
const char * kCreateTitles[] = {"Create a raster", "Create a vector layer", "Create a 3D field"};
const char * kCreateAbout[] = {"A grid of cells with one value, to edit or to use as an input.",
                               "An empty layer of points, lines or polygons with the attributes you choose, to draw in.",
                               "Values on levels above the ground or at heights (a map for every level), shown in the 3D view."};
const char * kGeometries[] = {"Points", "Lines", "Polygons"};
const char * kFieldTypes[] = {"Number", "Whole number", "Text"};

// the system of a projection as it is typed: EPSG:<code> when it has one, else its WKT
std::string FHCrsText(GeoProjection p)
{
    if(!p.IsValid() || p.IsGeneric()) return "";
    int e = p.GetEPSG();
    return e > 0? "EPSG:" + std::to_string(e) : p.GetWKT();
}

// a box of longitude and latitude in a coordinate system (the box around its corners and edges)
bool FHBoxToCrs(const BoundingBox & wgs, const GeoProjection & to, double box[4])
{
    GeoProjection from = GeoProjection::GetFromEPSG(4326);
    std::shared_ptr<GeoCoordTransformer> t = GeoCoordTransformer::GetCoordTransformerSP(from,to);
    double x0 = 1e300, y0 = 1e300, x1 = -1e300, y1 = -1e300;
    for(int i = 0; i <= 8; i++)
    {
        double f = i / 8.0;
        const double pts[4][2] = {{wgs.GetMinX() + f * wgs.GetSizeX(),wgs.GetMinY()},{wgs.GetMinX() + f * wgs.GetSizeX(),wgs.GetMaxY()},
                                  {wgs.GetMinX(),wgs.GetMinY() + f * wgs.GetSizeY()},{wgs.GetMaxX(),wgs.GetMinY() + f * wgs.GetSizeY()}};
        for(const auto & p : pts)
        {
            LSMVector2 v(p[0],p[1]);
            if(t) v = t->Transform(v);
            if(!std::isfinite(v.x) || !std::isfinite(v.y)) continue;
            x0 = std::min(x0,(double)(v.x)); x1 = std::max(x1,(double)(v.x));
            y0 = std::min(y0,(double)(v.y)); y1 = std::max(y1,(double)(v.y));
        }
    }
    if(!(x1 > x0 && y1 > y0)) return false;
    box[0] = x0; box[1] = y0; box[2] = x1; box[3] = y1;
    return true;
}

// the levels of a field from a list of heights (comma or space separated, going up)
bool FHParseLevels(const std::string & text, std::vector<double> & out)
{
    out.clear();
    std::string t = text;
    for(char & ch : t) if(ch == ',' || ch == ';') ch = ' ';
    std::istringstream is(t);
    double v;
    while(is >> v)
    {
        if(!out.empty() && !(v > out.back())) return false;
        out.push_back(v);
    }
    return !out.empty() && out.size() <= 64;
}

// a free name for new data
std::string FHFreeName(const std::string & base)
{
    std::string name = base.empty()? std::string("new data") : base;
    for(int k = 2; GetDataCatalog().Find(name) && k < 1000; k++) name = base + " (" + std::to_string(k) + ")";
    return name;
}
}

void FHShell::OpenCreateData(int kind)
{
    CreateData & d = m_Create;
    d.kind = std::clamp(kind,0,2);
    d.name = FHFreeName(kind == 0? "new raster" : (kind == 1? "new layer" : "new field"));
    d.message.clear();
    // the map view to start with, in its system
    if(!d.has_extent)
    {
        BoundingBox b;
        if(m_Window->GetViewRegionWGS84(b)) d.has_extent = FHBoxToCrs(b,GeoProjection::FromUserInput(d.crs),d.box);
    }
    d.open = true;
}

void FHShell::CreateDataAreaDrawn(const BoundingBox & wgs84)
{
    CreateData & d = m_Create;
    d.has_extent = FHBoxToCrs(wgs84,GeoProjection::FromUserInput(d.crs),d.box);
    d.open = true;
}

// takes the system, the extent and (rasters) the cell size of data that is open
void FHShell::CreateDataCopyFrom(const std::string & name)
{
    CreateData & d = m_Create;
    std::shared_ptr<DataItem> di = GetDataCatalog().Find(name);
    if(!di) return;
    if(GeoMapf * m = di->As<GeoMapf>())
    {
        d.crs = FHCrsText(m->GetProjection());
        double x0 = m->west(), x1 = m->west() + m->nrCols() * m->cellSizeX();
        double y0 = m->north(), y1 = m->north() + m->nrRows() * m->cellSizeY();
        d.box[0] = std::min(x0,x1); d.box[2] = std::max(x0,x1);
        d.box[1] = std::min(y0,y1); d.box[3] = std::max(y0,y1);
        d.cell = std::fabs(m->cellSizeX());
        d.has_extent = true;
        d.message = "The system, extent and cell size of " + name;
    }else if(ShapeFile * sf = di->As<ShapeFile>())
    {
        d.crs = FHCrsText(sf->GetProjection());
        BoundingBox b = sf->GetAndCalcBoundingBox();
        if(b.GetSizeX() > 0.0 && b.GetSizeY() > 0.0)
        {
            d.box[0] = b.GetMinX(); d.box[1] = b.GetMinY(); d.box[2] = b.GetMaxX(); d.box[3] = b.GetMaxY();
            d.has_extent = true;
        }
        d.message = "The system and extent of " + name;
    }
}

void FHShell::DrawCreateDataModal()
{
    CreateData & d = m_Create;
    const char * title = kCreateTitles[std::clamp(d.kind,0,2)];
    if(d.open)
    {
        ImGui::OpenPopup(title);
        d.open = false;
    }
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    if(!FHBeginDialog(title,480.0f))
    {
        return;
    }
    ImGui::PushTextWrapPos(0);
    ImGui::TextColored(c.text_secondary,"%s",kCreateAbout[std::clamp(d.kind,0,2)]);
    ImGui::PopTextWrapPos();

    FHDialogLabel("Name");
    ImGui::InputText("##name",&d.name);

    // copy the system, extent (and cells) of open data
    FHDialogLabel("Copy from data","The coordinate system, the extent and (from a raster) the cell size of data that is open");
    if(ImGui::BeginCombo("##copy","(choose data to copy from)"))
    {
        for(const std::shared_ptr<DataItem> & it : GetDataCatalog().Items())
        {
            if(it->Kind() != DataKind::Raster && it->Kind() != DataKind::Vector) continue;
            std::string l = std::string(FHKindIcon(it->Kind())) + "  " + it->Name();
            if(ImGui::Selectable(l.c_str(),false)) CreateDataCopyFrom(it->Name());
        }
        ImGui::EndCombo();
    }

    FHDialogLabel("Coordinate system");
    {
        double vlon = NAN, vlat = NAN;
        ViewCenter(vlon,vlat);
        std::string before = d.crs;
        if(FHCrsPicker("##crs",d.crs,vlon,vlat) && d.has_extent && before != d.crs)
        {
            // the same place in the new system
            GeoProjection from = GeoProjection::FromUserInput(before), to = GeoProjection::FromUserInput(d.crs);
            if(from.IsValid() && to.IsValid())
            {
                std::shared_ptr<GeoCoordTransformer> back = GeoCoordTransformer::GetCoordTransformerSP(from,GeoProjection::GetFromEPSG(4326));
                LSMVector2 a(d.box[0],d.box[1]), b(d.box[2],d.box[3]);
                if(back) { a = back->Transform(a); b = back->Transform(b); }
                FHBoxToCrs(BoundingBox(std::min(a.x,b.x),std::max(a.x,b.x),std::min(a.y,b.y),std::max(a.y,b.y)),to,d.box);
            }
        }
    }
    GeoProjection crs = GeoProjection::FromUserInput(d.crs);
    if(!crs.IsValid()) ImGui::TextColored(c.error,"%s  Not a coordinate system (for example EPSG:32631)",ICON_LC_CIRCLE_ALERT);

    // the extent: typed, the map view or dragged on the map
    FHDialogLabel("Extent (west, south, east, north, in the units of the system)");
    {
        float bw = (ImGui::GetContentRegionAvail().x - 3.0f * 6.0f * s) / 4.0f;
        const char * ids[4] = {"##w","##s","##e","##n"};
        for(int k = 0; k < 4; k++)
        {
            if(k > 0) ImGui::SameLine(0,6.0f * s);
            ImGui::SetNextItemWidth(bw);
            if(ImGui::InputDouble(ids[k],&d.box[k],0.0,0.0,"%.6g")) d.has_extent = true;
        }
        if(FHUI::SecondaryButton(ICON_LC_SCAN "  Map view"))
        {
            BoundingBox b;
            if(m_Window->GetViewRegionWGS84(b)) d.has_extent = FHBoxToCrs(b,crs,d.box);
        }
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_SQUARE_DASHED "  Drag on the map"))
        {
            // the dialog closes while the area is dragged, and opens again with it (CreateDataAreaDrawn)
            m_MapTool = MapTool::DrawArea;
            m_DrawTarget = kCreateDataTarget;
            m_Window->GetMapWidget()->SetInteractive(false);
            ImGui::CloseCurrentPopup();
        }
    }
    const bool extent_ok = d.has_extent && d.box[2] > d.box[0] && d.box[3] > d.box[1];

    int nc = 0, nr = 0;
    if(d.kind == 0 || d.kind == 2)
    {
        FHDialogLabel("Cell size (units of the system)");
        ImGui::InputDouble("##cell",&d.cell,0.0,0.0,"%.6g");
        if(extent_ok && d.cell > 0.0)
        {
            nc = (int)(std::ceil((d.box[2] - d.box[0]) / d.cell));
            nr = (int)(std::ceil((d.box[3] - d.box[1]) / d.cell));
            bool big = (double)(nc) * nr > 1.0e8 || (d.kind == 2 && (double)(nc) * nr > 4.0e6);
            ImGui::TextColored(big? c.error : c.text_secondary,"%d x %d cells%s",nc,nr,big? " (too many: choose larger cells)" : "");
            if(big) nc = nr = 0;
        }
        FHDialogLabel("Value of every cell (empty: no value)");
        ImGui::InputText("##fill",&d.fill,ImGuiInputTextFlags_CharsScientific);
    }
    if(d.kind == 1)
    {
        FHDialogLabel("Shapes");
        ImGui::Combo("##geom",&d.geometry,kGeometries,3);
        FHDialogLabel("Attributes");
        int remove = -1;
        for(size_t i = 0; i < d.fields.size(); i++)
        {
            ImGui::PushID((int)(i));
            float w = ImGui::GetContentRegionAvail().x;
            ImGui::SetNextItemWidth(w * 0.55f);
            ImGui::InputTextWithHint("##fn","name",&d.fields[i].first);
            ImGui::SameLine(0,6.0f * s);
            ImGui::SetNextItemWidth(w * 0.45f - ImGui::GetFrameHeight() - 12.0f * s);
            ImGui::Combo("##ft",&d.fields[i].second,kFieldTypes,3);
            ImGui::SameLine(0,6.0f * s);
            if(FHUI::IconButton(ICON_LC_X,"Remove the attribute")) remove = (int)(i);
            ImGui::PopID();
        }
        if(remove >= 0) d.fields.erase(d.fields.begin() + remove);
        if(ImGui::SmallButton(ICON_LC_PLUS "  Attribute")) d.fields.push_back({"",0});
    }
    std::vector<double> levels;
    bool levels_ok = true;
    if(d.kind == 2)
    {
        FHDialogLabel("Heights of the levels (m, going up)","For example 2, 10, 50, 100, 200");
        ImGui::InputText("##levels",&d.levels);
        levels_ok = FHParseLevels(d.levels,levels);
        if(!levels_ok) ImGui::TextColored(c.error,"%s  Give heights that go up (at most 64)",ICON_LC_CIRCLE_ALERT);
        ImGui::Checkbox("Above the ground (else above sea level)",&d.terrain_following);
        FHDialogLabel("Ground (an elevation, optional)");
        if(ImGui::BeginCombo("##ground",d.ground.empty()? "(flat)" : d.ground.c_str()))
        {
            if(ImGui::Selectable("(flat)",d.ground.empty())) d.ground.clear();
            for(const std::shared_ptr<DataItem> & it : GetDataCatalog().Items())
            {
                if(it->Kind() == DataKind::Raster && ImGui::Selectable(it->Name().c_str(),it->Name() == d.ground)) d.ground = it->Name();
            }
            ImGui::EndCombo();
        }
    }
    if(!d.message.empty())
    {
        ImGui::TextColored(c.text_secondary,"%s",d.message.c_str());
    }

    const bool ok = crs.IsValid() && extent_ok && !d.name.empty() && (d.kind == 1 || (nc > 0 && nr > 0)) && levels_ok;
    int act = FHDialogButtons(ICON_LC_PLUS "  Create",ok);
    if(act == 2)
    {
        ImGui::CloseCurrentPopup();
    }
    if(act == 1)
    {
        float fill = 0.0f;
        bool has_fill = true;
        try { fill = std::stof(d.fill); } catch(...) { has_fill = false; }
        const std::string name = FHFreeName(d.name);
        auto grid = [&]()
        {
            GeoMapf * m = new GeoMapf(MaskedRaster<float>(nr,nc,d.box[3],d.box[0],d.cell,-d.cell),crs.GetWKT(),"");
            for(int r = 0; r < nr; r++) for(int cc = 0; cc < nc; cc++)
            {
                if(has_fill) m->data[r][cc] = fill; else pcr::setMV(m->data[r][cc]);
            }
            return m;
        };
        if(d.kind == 0)
        {
            std::shared_ptr<DataItem> item = GetDataCatalog().Add(grid(),name,"Created","A new raster");
            if(item)
            {
                m_Window->ShowData(item,true);
                StartRasterEdit(item->Name());
            }
        }else if(d.kind == 1)
        {
            ShapeFile * sf = new ShapeFile();
            ShapeLayer * sl = new ShapeLayer();
            sl->SetType(d.geometry == 0? FH_SHAPE_POINT : (d.geometry == 1? FH_SHAPE_LINE : FH_SHAPE_POLYGON));
            for(const auto & fd : d.fields)
            {
                if(fd.first.empty() || sl->GetAttributeListIndex(fd.first) >= 0) continue;
                sl->AddAttribute(fd.first,fd.second == 0? ATTRIBUTE_TYPE_FLOAT64 : (fd.second == 1? ATTRIBUTE_TYPE_INT32 : ATTRIBUTE_TYPE_STRING));
            }
            sf->AddLayer(sl);
            sf->SetProjection(crs);
            std::shared_ptr<DataItem> item = GetDataCatalog().Add(sf,name,"Created","A new vector layer");
            if(item)
            {
                m_Window->ShowData(item,false);
                m_Window->ZoomToWGS84(BoundingBox(d.box[0],d.box[2],d.box[1],d.box[3]));
                StartVectorEdit(item->Name());
            }
        }else
        {
            // a map for every level, and the field of them in the 3D view
            std::vector<const GeoMapf *> maps;
            for(double h : levels)
            {
                std::ostringstream ln;
                ln << name << " " << h << " m";
                std::shared_ptr<DataItem> item = GetDataCatalog().Add(grid(),FHFreeName(ln.str()),"Created","A level of the field " + name);
                if(item && item->As<GeoMapf>()) maps.push_back(item->As<GeoMapf>());
            }
            std::shared_ptr<DataItem> ground = d.ground.empty()? nullptr : GetDataCatalog().Find(d.ground);
            auto f = std::make_shared<FHField3D>();
            std::string err;
            if(maps.size() == levels.size() && FHField3DFromMaps(maps,levels,ground? ground->As<GeoMapf>() : nullptr,d.terrain_following,*f,err))
            {
                f->name = name;
                ShowField3D(f);
            }else
            {
                Message("Create a 3D field",err.empty()? std::string("The field could not be made") : err,2);
            }
        }
        ImGui::CloseCurrentPopup();
    }
    FHEndDialog();
}

#endif // FF_HAS_VISUAL
