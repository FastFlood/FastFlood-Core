// The panels of the interface: the tool form, its settings and results, and starting a run (see fhpanelsshared.h).
#include "fhi18n.h"
#include "../../common/defines.h"
#include <cstring>

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"

// --- tool form ----------------------------------------------------------------------------------------------------------

namespace
{
std::string FHSspLabel(const std::string & k);
}

std::string FHShell::FormSignature(const ToolForm & form)
{
    std::string sig = std::to_string(form.form_tab) + "|";
    for(const auto & kv : form.fields)
    {
        const FormField & f = kv.second;
        sig += kv.first + "=" + f.text + (f.flag? "1" : "0") + (f.has_region? "r" : "") + f.shape_source + std::to_string(f.shape_points.size()) + ";";
    }
    if(form.custom_form) sig += "#" + FormSignature(*form.custom_form);
    return sig;
}

// the name of a hazard as the ribbon and the forms show it (Slide: Landslide, Coast: Coastal)
std::string FHHazardLabel(std::string shortname)
{
    if(shortname.rfind("Fast",0) == 0) shortname = shortname.substr(4);
    if(shortname == "Slide") return "Landslide";
    if(shortname == "Coast") return "Coastal";
    return shortname;
}

std::vector<std::string> FHOpenDataFiles()
{
    return openFileDialog({{"tif;tiff;gpkg;shp;geojson;json;fgb;kml;asc;nc;vrt;png;jpg;jpeg;webp;pmtiles;mbtiles;csv;xlsx","Data"},
                           {"tif;tiff;asc;nc;vrt","Rasters"},{"gpkg;shp;geojson;json;fgb;kml","Vectors"},{"png;jpg;jpeg;webp;bmp","Images"},
                           {"pmtiles;mbtiles","Tile archives"},{"csv;xlsx;xls;ods","Tables"},{"*","All files"}},false,true);
}

// a name for data opened from a form that no data has yet (the catalog would make another one)
static std::string FHFreeDataName(const std::string & path)
{
    std::string stem = fhutf8::PathText(fhutf8::U8Path(path).stem());
    if(stem.empty()) stem = "data";
    std::string name = stem;
    for(int k = 2; GetDataCatalog().Find(name) && k < 1000; k++) name = stem + " (" + std::to_string(k) + ")";
    return name;
}

// the file kinds of the open dialog of a data field: rasters for maps, vectors for shapes
static std::vector<std::pair<std::string,std::string>> FHDataFileFilter(const std::string & data_type)
{
    if(data_type == "Map" || data_type == "GeoMapf") return {{"tif;tiff;asc;map;img;nc;vrt;png;jpg","Rasters"},{"*","All files"}};
    if(data_type == "ShapeFile") return {{"gpkg;shp;geojson;json;kml;fgb;gml","Vectors"},{"*","All files"}};
    if(data_type == "Table") return {{"csv;xlsx;xls;ods;txt","Tables"},{"*","All files"}};
    return {{"*","All files"}};
}



bool FHShell::DrawField(const ToolParam & p, FormField & f)
{
    // the field again when a file dialog answers: at once on a desktop (this field), in a later frame in a page (the
    // browser hands the files over later, util/platform/filedialog.h): then found by its tool and name in the open
    // form, nothing when that form is closed
#if defined(__EMSCRIPTEN__)
    auto field_later = [&]() -> std::function<FormField *()>
    {
        if(!m_Form) return [](){ return (FormField *)nullptr; };
        bool custom = m_Form->custom_form && m_Form->custom_form->fields.count(p.name) > 0 && &m_Form->custom_form->fields[p.name] == &f;
        if(!custom && (m_Form->fields.count(p.name) == 0 || &m_Form->fields[p.name] != &f)) return [](){ return (FormField *)nullptr; };
        std::string tool = m_Form->tool.id, name = p.name;
        return [this,tool,name,custom]() -> FormField *
        {
            if(!m_Form || m_Form->tool.id != tool) return nullptr;
            ToolForm * tf = custom? m_Form->custom_form.get() : m_Form.get();
            if(tf == nullptr) return nullptr;
            auto it = tf->fields.find(name);
            return it == tf->fields.end()? nullptr : &it->second;
        };
    };
#else
    auto field_later = [&]() -> std::function<FormField *()> { FormField * fp = &f; return [fp](){ return fp; }; };
#endif
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    bool changed = false;
    bool required = !p.optional && p.default_value.empty() && p.type != ParamType::Bool;
    std::string label = fhi18n::Text((p.label.empty()? FHPrettyName(p.name) : p.label).c_str());
    if(!p.unit.empty())
    {
        label += " (" + p.unit + ")";
    }

    //a point as two numbers (name_x and name_y): one field with both and a pick on the map; the _y is drawn with it
    if((p.type == ParamType::Number || p.type == ParamType::Integer) && p.name.size() > 2 && m_Form)
    {
        std::string base = p.name.substr(0,p.name.size() - 2), end = p.name.substr(p.name.size() - 2);
        ToolForm * tf = m_Form.get();
        if(m_Form->custom_form && m_Form->custom_form->fields.count(p.name) > 0 && &m_Form->custom_form->fields[p.name] == &f) tf = m_Form->custom_form.get();
        const ToolParam * other = (end == "_x" || end == "_y")? tf->tool.Param(base + (end == "_x"? "_y" : "_x")) : nullptr;
        if(other != nullptr && end == "_y") return false;
        if(other != nullptr)
        {
            FormField & fy = tf->fields[base + "_y"];
            std::string pl = p.label;
            if(pl.empty())
            {
                // the words of the description before the colon: "Inflow" of "Inflow: x of the point ..."
                size_t colon = p.description.find(':');
                pl = colon != std::string::npos && colon < 40? p.description.substr(0,colon) + " point" : FHPrettyName(base);
            }
            ImGui::PushID(p.name.c_str());
            FHFieldLabel(fhi18n::Text(pl.c_str()),p.description + "\n" + other->description,false);
            float bs = ImGui::GetFrameHeight();
            float w = (ImGui::GetContentRegionAvail().x - bs - 12.0f * s) * 0.5f;
            // -1 (or empty) is no point
            auto coord = [&](const char * id, const char * hint, FormField & ff, const ToolParam & pp)
            {
                std::string t = ff.text.empty()? pp.default_value : ff.text;
                if(t == "-1" || t == "-1.0") t.clear();
                ImGui::SetNextItemWidth(w);
                if(ImGui::InputTextWithHint(id,hint,&t,ImGuiInputTextFlags_CharsScientific))
                {
                    ff.text = t.empty()? std::string("-1") : t;
                    ff.set = true;
                    changed = true;
                }
            };
            coord("##x","x (none)",f,p);
            ImGui::SameLine(0,6.0f * s);
            coord("##y","y",fy,*other);
            ImGui::SameLine(0,6.0f * s);
            bool picking = m_MapTool == MapTool::PickPoint && m_PickTarget == p.name;
            if(FHUI::IconButton(ICON_LC_MAP_PIN,picking? "Click on the map to place the point" : "Pick the point on the map",picking,bs))
            {
                if(picking)
                {
                    m_MapTool = MapTool::Navigate;
                    m_PickTarget.clear();
                    m_Window->GetMapWidget()->SetInteractive(true);
                }else
                {
                    m_MapTool = MapTool::PickPoint;
                    m_PickTarget = p.name;
                    m_Window->GetMapWidget()->SetInteractive(false);
                }
            }
            ImGui::Dummy(ImVec2(1,0.0f));
            ImGui::PopID();
            return changed;
        }
    }
    ImGui::PushID(p.name.c_str());

    // the source areas of a debris flow: polygons drawn on the map, each with its depths and friction
    // (ui/fhdebrissources.cpp)
    if(p.type == ParamType::Data && p.name == "sources" && p.data_type == "Shapes")
    {
        FHFieldLabel(label,p.description,required);
        changed = DrawSourceAreasField(p,f);
        ImGui::PopID();
        return changed;
    }

    //an output file: on or off, with its name
    if(p.toggle)
    {
        if(ImGui::Checkbox("##on",&f.flag))
        {
            f.set = true;
            changed = true;
            // an output that is off by default: its file name when it is switched on, see clitools.h
            if(f.flag && (f.text.empty() || f.text == "none")) f.text = p.file_filter.empty()? p.name : p.file_filter;
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(f.flag? c.text : c.text_disabled,"%s",label.c_str());
        if(!p.description.empty()) FHUI::Tooltip(p.description.c_str());
        if(f.flag)
        {
            ImGui::SetNextItemWidth(-1);
            if(ImGui::InputTextWithHint("##file","file name",&f.text))
            {
                f.set = true;
                changed = true;
            }
        }
        ImGui::PopID();
        return changed;
    }

    if(p.type == ParamType::Region)
    {
        FHFieldLabel(p.label.empty()? "Area" : p.label,p.description,required);
        FHUI::BeginCard("##area",ImVec2(0,0));
        if(f.has_region)
        {
            ImGui::TextColored(c.accent,"%s",ICON_LC_SQUARE_DASHED);
            ImGui::SameLine();
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            ImGui::TextUnformatted(SizeText(f.region).c_str());
            ImGui::PopFont();
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::TextColored(c.text_secondary,"%.4f, %.4f  to  %.4f, %.4f",f.region.GetMinX(),f.region.GetMinY(),f.region.GetMaxX(),f.region.GetMaxY());
            ImGui::PopFont();
        }else
        {
            ImGui::TextColored(c.text_secondary,"Draw the area on the map, or use the map view.");
        }
        ImGui::Spacing();
        float bw = (ImGui::GetContentRegionAvail().x - 8.0f * s) * 0.5f;
        bool drawing = m_MapTool == MapTool::DrawArea && m_DrawTarget == p.name;
        if(drawing? FHUI::SecondaryButton(ICON_LC_X "  Cancel",ImVec2(bw,0)) : FHUI::PrimaryButton(ICON_LC_PENCIL "  Draw on map",ImVec2(bw,0)))
        {
            if(drawing)
            {
                StopMapTool();
            }else
            {
                m_MapTool = MapTool::DrawArea;
                m_DrawTarget = p.name;
                m_Window->GetMapWidget()->SetInteractive(false);
            }
        }
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_SCAN "  Map view",ImVec2(bw,0)))
        {
            BoundingBox b;
            if(m_Window->GetViewRegionWGS84(b))
            {
                f.region = b;
                f.has_region = true;
                f.set = true;
                m_Area = b;
                m_ShowArea = true;
                changed = true;
            }
        }
        if(f.has_region)
        {
            if(ImGui::SmallButton(ICON_LC_LOCATE "  Zoom to area"))
            {
                double dx = (f.region.GetMaxX() - f.region.GetMinX()) * 0.15, dy = (f.region.GetMaxY() - f.region.GetMinY()) * 0.15;
                m_Window->ZoomToWGS84(BoundingBox(f.region.GetMinX() - dx,f.region.GetMaxX() + dx,f.region.GetMinY() - dy,f.region.GetMaxY() + dy));
            }
            ImGui::SameLine();
            if(ImGui::SmallButton(ICON_LC_TRASH_2 "  Clear"))
            {
                f.has_region = false;
                f.set = false;
                m_ShowArea = false;
                changed = true;
            }
        }
        FHUI::EndCard();
        ImGui::PopID();
        return changed;
    }

    if(p.type == ParamType::Bool)
    {
        changed = ImGui::Checkbox(label.c_str(),&f.flag);
        if(changed)
        {
            f.text = f.flag? "true" : "false";
            f.set = true;
        }
        if(!p.description.empty() && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
        {
            FHUI::ShowTooltip(p.description);
        }
        ImGui::PopID();
        return changed;
    }

    FHShapeSpec shape_spec = FHGetShapeSpec(p);
    if(shape_spec.is_shape)
    {
        FHFieldLabel(label,p.description,required);
        FHUI::BeginCard("##shape",ImVec2(0,0));

        std::vector<std::shared_ptr<DataItem>> items;
        for(const auto & it : GetDataCatalog().Items())
        {
            if(it->TypeName() == "ShapeFile")
            {
                items.push_back(it);
            }
        }
        float bs = ImGui::GetFrameHeight();
        bool has_clear = !f.shape_source.empty() || !f.text.empty();
        float right_btns = bs + (has_clear? bs + 6.0f * s : 0.0f) + 6.0f * s;
        ImGui::SetNextItemWidth(std::max(80.0f * s,ImGui::GetContentRegionAvail().x - right_btns));
        std::string cur = !f.shape_source.empty()? f.shape_source : (!f.text.empty()? f.text : (items.empty()? "No vector loaded (optional)" : "(none / choose vector)"));
        if(ImGui::BeginCombo("##vec",cur.c_str()))
        {
            if(ImGui::Selectable("(none)",f.shape_source.empty() && f.text.empty()))
            {
                f.shape_source.clear();
                f.shape_attr_map.clear();
                f.text.clear();
                changed = true;
            }
            for(const auto & it : items)
            {
                std::string l = std::string(FHKindIcon(it->Kind())) + "  " + it->Name();
                if(ImGui::Selectable(l.c_str(),it->Name() == f.shape_source))
                {
                    f.shape_source = it->Name();
                    f.text.clear();
                    f.shape_attr_map.clear();
                    FHAutoMatchShapeAttributes(it->As<ShapeFile>(),shape_spec,f.shape_attr_map);
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine(0,6.0f * s);
        if(FHUI::IconButton(ICON_LC_FOLDER_OPEN,"Open vector file",false,bs))
        {
            auto picked = std::make_shared<bool>(false);   // (set by the dialog only when it answers at once)
            openFileDialogThen(FHDataFileFilter("ShapeFile"),false,[this,ff = field_later(),shape_spec,picked](const std::vector<std::string> & res)
            {
                FormField * fp = ff();
                if(fp == nullptr) return;
                std::string name = FHFreeDataName(res[0]);
                m_Window->Command("DataLoad(" + ScriptQuote(res[0]) + ", " + ScriptQuote(name) + ")");
                fp->shape_source = name;
                fp->text.clear();
                fp->shape_attr_map.clear();
                if(std::shared_ptr<DataItem> di = GetDataCatalog().Find(name))
                {
                    FHAutoMatchShapeAttributes(di->As<ShapeFile>(),shape_spec,fp->shape_attr_map);
                }
                *picked = true;
            });
            if(*picked) changed = true;
        }
        if(has_clear)
        {
            ImGui::SameLine(0,6.0f * s);
            if(FHUI::IconButton(ICON_LC_X,"Clear vector",false,bs))
            {
                f.shape_source.clear();
                f.shape_attr_map.clear();
                f.text.clear();
                changed = true;
            }
        }

        //attribute mapping for loaded vector
        if(!f.shape_source.empty() && !shape_spec.attrs.empty())
        {
            std::shared_ptr<DataItem> di = GetDataCatalog().Find(f.shape_source);
            ShapeFile * sf = di? di->As<ShapeFile>() : nullptr;
            if(sf != nullptr && sf->GetLayerCount() > 0)
            {
                ShapeLayer * sl = sf->GetLayer(0);
                FHAutoMatchShapeAttributes(sf,shape_spec,f.shape_attr_map);
                ImGui::Spacing();
                ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
                ImGui::TextColored(c.text_secondary,"Attribute mapping:");
                ImGui::PopFont();
                for(const FHShapeAttrSpec & a : shape_spec.attrs)
                {
                    ImGui::PushID(a.key.c_str());
                    std::string mapped = f.shape_attr_map[a.key];
                    std::string acur = mapped.empty()? "(default: " + a.default_value + ")" : mapped;
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(c.text_secondary,"%s",a.label.c_str());
                    ImGui::SameLine(145.0f * s);
                    ImGui::SetNextItemWidth(-1);
                    if(ImGui::BeginCombo("##attr",acur.c_str()))
                    {
                        if(ImGui::Selectable(("(default: " + a.default_value + ")").c_str(),mapped.empty()))
                        {
                            f.shape_attr_map[a.key].clear();
                            changed = true;
                        }
                        for(int ai = 0; ai < sl->GetNumberOfAttributes(); ai++)
                        {
                            std::string col = sl->GetAttributeName(ai);
                            if(ImGui::Selectable(col.c_str(),col == mapped))
                            {
                                f.shape_attr_map[a.key] = col;
                                changed = true;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    ImGui::PopID();
                }
            }
        }

        //manual points on map
        ImGui::Spacing();
        bool picking = m_MapTool == MapTool::PickPoint && m_PickTarget == p.name;
        if(picking? FHUI::PrimaryButton(ICON_LC_CHECK "  Done adding points",ImVec2(-1,0)) : FHUI::SecondaryButton(ICON_LC_MAP_PIN "  Add point on map",ImVec2(-1,0)))
        {
            if(picking)
            {
                m_MapTool = MapTool::Navigate;
                m_PickTarget.clear();
                m_Window->GetMapWidget()->SetInteractive(true);
            }else
            {
                m_MapTool = MapTool::PickPoint;
                m_PickTarget = p.name;
                m_Window->GetMapWidget()->SetInteractive(false);
            }
        }
        int remove_idx = -1;
        for(size_t pi = 0; pi < f.shape_points.size(); pi++)
        {
            ShapePoint & pt = f.shape_points[pi];
            ImGui::PushID((int)pi);
            ImGui::Separator();
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(c.accent,"#%zu",pi + 1);
            ImGui::SameLine();
            ImGui::TextColored(c.text_secondary,"%.5f, %.5f",pt.lon,pt.lat);
            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 22.0f * s + ImGui::GetCursorPosX());
            if(FHUI::IconButton(ICON_LC_TRASH_2,"Remove point",false,22.0f * s))
            {
                remove_idx = (int)pi;
            }
            ImGui::PopFont();
            for(const FHShapeAttrSpec & a : shape_spec.attrs)
            {
                if(pt.attrs.find(a.key) == pt.attrs.end())
                {
                    pt.attrs[a.key] = a.default_value;
                }
                ImGui::PushID(a.key.c_str());
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(c.text_secondary,"%s",a.label.c_str());
                ImGui::SameLine(145.0f * s);
                ImGui::SetNextItemWidth(-1);
                if(ImGui::InputText("##val",&pt.attrs[a.key]))
                {
                    changed = true;
                }
                ImGui::PopID();
            }
            ImGui::PopID();
        }
        if(remove_idx >= 0)
        {
            f.shape_points.erase(f.shape_points.begin() + remove_idx);
            changed = true;
        }
        f.set = !f.shape_source.empty() || !f.text.empty() || !f.shape_points.empty();
        FHUI::EndCard();
        ImGui::PopID();
        return changed;
    }

    FHFieldLabel(label,p.description,required);
    ImGui::SetNextItemWidth(-1);
    switch(p.type)
    {
        case ParamType::Number:
        case ParamType::Integer:
        {
            // typed as text: an empty field is no value, the tool chooses, and not a 0 that reads as a value; the range of
            //the option is applied when the field is left
            bool integer = p.type == ParamType::Integer;
            std::string hint = !p.default_value.empty()? "default: " + p.default_value : (p.optional? std::string("automatic (not set)") : std::string(integer? "a whole number" : "a number"));
            // a default that means "not set" (-1: of the material): what it means, as the description says
            if(!p.default_value.empty())
            {
                size_t k = p.description.find(p.default_value + ": ");
                if(k != std::string::npos && (k == 0 || p.description[k - 1] == '(' || p.description[k - 1] == ' '))
                {
                    std::string m = p.description.substr(k + p.default_value.size() + 2);
                    size_t e = m.find_first_of(");");
                    if(e != std::string::npos) m = m.substr(0,e);
                    if(!m.empty() && m.size() < 48) hint = m;
                }
            }
            const float assist_w = InputAssistWidth(p);
            if(assist_w > 0.0f) ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - assist_w);
            if(ImGui::InputTextWithHint("##v",hint.c_str(),&f.text,integer? ImGuiInputTextFlags_CharsDecimal : ImGuiInputTextFlags_CharsScientific))
            {
                f.set = !f.text.empty();
                changed = true;
            }
            const bool edited = ImGui::IsItemDeactivatedAfterEdit(), editing = ImGui::IsItemActive();
            if(assist_w > 0.0f) changed = DrawInputAssist(p,f) || changed;
            bool bad = false;
            double v = 0.0;
            if(!f.text.empty())
            {
                try { size_t used = 0; v = std::stod(f.text,&used); bad = used != f.text.size() || !std::isfinite(v); } catch(...) { bad = true; }
            }
            if(edited && !f.text.empty() && !bad)
            {
                double c0 = v;
                if(std::isfinite(p.min)) v = std::max(v,p.min);
                if(std::isfinite(p.max)) v = std::min(v,p.max);
                if(integer) v = (double)(std::llround(v));
                if(v != c0 || integer)
                {
                    std::ostringstream o;
                    o.precision(10);
                    o << v;
                    f.text = o.str();
                }
            }
            if(bad)
            {
                ImGui::TextColored(c.error,"%s  Not a number",ICON_LC_CIRCLE_ALERT);
            }else if(std::isfinite(p.min) || std::isfinite(p.max))
            {
                if(editing)
                {
                    std::ostringstream o;
                    o.precision(6);
                    if(std::isfinite(p.min) && std::isfinite(p.max)) o << "from " << p.min << " to " << p.max;
                    else if(std::isfinite(p.min)) o << "at least " << p.min;
                    else o << "at most " << p.max;
                    FHUI::ShowTooltip(o.str());
                }
            }
            break;
        }
        case ParamType::Choice:
        {
            //the flood processes: switches that combine
            if(std::find(p.choices.begin(),p.choices.end(),"flashflood") != p.choices.end() && std::find(p.choices.begin(),p.choices.end(),"fluvialflood") != p.choices.end())
            {
                if(f.text.empty()) f.text = p.default_value.empty()? std::string("flashflood") : p.default_value;
                changed = FHProcessChips(f.text) || changed;
                f.set = true;
                break;
            }
            //the level of detail, as on the website: four levels, or (advanced) a resolution in meters
            if(std::find(p.choices.begin(),p.choices.end(),"veryhigh") != p.choices.end())
            {
                static const std::vector<std::string> levels = {"low","medium","high","veryhigh"};
                static const std::vector<std::string> meters = {"1m","2m","5m","10m","20m","40m","80m","150m","300m","600m"};
                ImGuiStorage * st = ImGui::GetStateStorage();
                ImGuiID adv_id = ImGui::GetID("##advres");
                bool is_m = std::find(meters.begin(),meters.end(),f.text) != meters.end() || (!f.text.empty() && f.text.back() == 'm' && std::isdigit((unsigned char)(f.text[0])));
                bool adv = st->GetBool(adv_id,is_m);
                float tb = ImGui::CalcTextSize("Advanced").x + ImGui::GetStyle().FramePadding.x * 2.0f;
                float w = ImGui::GetContentRegionAvail().x - tb - 6.0f * s;
                if(!adv)
                {
                    std::string cur = f.text.empty()? (p.default_value.empty()? std::string("medium") : p.default_value) : f.text;
                    int sel = (int)(std::find(levels.begin(),levels.end(),cur) - levels.begin());
                    int ns = FHSegmented("##lvl",{"Low","Medium","High","Very high"},sel < 4? sel : -1,w);
                    if(ns >= 0 && ns < 4)
                    {
                        f.text = levels[ns];
                        f.set = true;
                        changed = true;
                    }
                }else
                {
                    ImGui::SetNextItemWidth(w);
                    std::string cur = is_m? f.text : std::string("(choose a resolution)");
                    if(ImGui::BeginCombo("##m",cur.c_str()))
                    {
                        for(const std::string & m : meters)
                        {
                            if(ImGui::Selectable(m.c_str(),m == f.text))
                            {
                                f.text = m;
                                f.set = true;
                                changed = true;
                            }
                        }
                        ImGui::EndCombo();
                    }
                    FHUI::Tooltip("The size of the cells of the model; finer is slower and needs more memory, very fine resolutions only for small areas");
                }
                ImGui::SameLine(0,6.0f * s);
                if(ImGui::Button(adv? "Levels" : "Advanced"))
                {
                    adv = !adv;
                    st->SetBool(adv_id,adv);
                    //back to a level, or the resolution of the current level
                    f.text = adv? std::string("20m") : std::string("medium");
                    f.set = true;
                    changed = true;
                }
                FHUI::Tooltip(adv? "Choose a level of detail (the resolution follows the size of the area)" : "Choose the resolution in meters");
                break;
            }
            // the words shown for a choice: SSP2-4.5 for ssp245, the strength of a climate change, else the value in words
            auto choice_label = [&p](const std::string & v) -> std::string
            {
                if(v.size() == 6 && v.rfind("ssp",0) == 0) return FHSspLabel(v);
                if(p.name.find("quantile") != std::string::npos)
                {
                    if(v == "15") return "Mild (15th percentile)";
                    if(v == "50") return "Median (50th)";
                    if(v == "85") return "Strong (85th percentile)";
                }
                return FHPrettyName(v);
            };
            // "(none)" only when there is no default among the choices (else the default is the value when nothing is set)
            bool none_item = p.optional && (p.default_value.empty() || std::find(p.choices.begin(),p.choices.end(),p.default_value) == p.choices.end());
            std::string shown = f.text.empty() && !none_item? p.default_value : f.text;
            // a few short choices side by side (one click, all of them in view), else a list
            {
                std::vector<std::string> labels;
                float need = 0.0f;
                for(const std::string & ch : p.choices) { labels.push_back(choice_label(ch)); need += ImGui::CalcTextSize(labels.back().c_str()).x + 26.0f * s; }
                if(!none_item && labels.size() >= 2 && labels.size() <= 4 && need <= ImGui::GetContentRegionAvail().x)
                {
                    int sel = (int)(std::find(p.choices.begin(),p.choices.end(),shown) - p.choices.begin());
                    int ns = FHSegmented("##seg",labels,sel < (int)(p.choices.size())? sel : -1,ImGui::GetContentRegionAvail().x);
                    if(ns >= 0 && ns < (int)(p.choices.size()) && p.choices[ns] != f.text)
                    {
                        f.text = p.choices[ns];
                        f.set = true;
                        changed = true;
                    }
                    break;
                }
            }
            std::string cur = shown.empty()? "(choose)" : choice_label(shown);
            if(ImGui::BeginCombo("##v",cur.c_str()))
            {
                if(none_item && ImGui::Selectable("(none)",f.text.empty()))
                {
                    f.text.clear();
                    f.set = false;
                    changed = true;
                }
                for(const std::string & ch : p.choices)
                {
                    if(ImGui::Selectable(choice_label(ch).c_str(),ch == shown))
                    {
                        f.text = ch;
                        f.set = true;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            break;
        }
        case ParamType::Data:
        {
            std::vector<std::shared_ptr<DataItem>> items;
            for(const auto & it : GetDataCatalog().Items())
            {
                if(p.data_type.empty() || it->TypeName() == p.data_type)
                {
                    items.push_back(it);
                }
            }
            float bs = ImGui::GetFrameHeight();
            const float assist_w = InputAssistWidth(p);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bs - 6.0f * s - assist_w);
            std::string cur = f.text.empty()? (items.empty()? "No " + (p.data_type.empty()? std::string("data") : p.data_type) + " yet" : (p.optional? "(none)" : "(choose)")) : f.text;
            if(ImGui::BeginCombo("##v",cur.c_str()))
            {
                if(p.optional && ImGui::Selectable("(none)",f.text.empty()))
                {
                    f.text.clear();
                    f.set = false;
                    changed = true;
                }
                for(const auto & it : items)
                {
                    std::string l = std::string(FHKindIcon(it->Kind())) + "  " + it->Name();
                    if(ImGui::Selectable(l.c_str(),it->Name() == f.text))
                    {
                        f.text = it->Name();
                        f.set = true;
                        changed = true;
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine(0,6.0f * s);
            bool open_file = FHUI::IconButton(ICON_LC_FOLDER_OPEN,"Open a file",false,bs);
            if(assist_w > 0.0f) changed = DrawInputAssist(p,f) || changed;
            //a band of an image: the tool can run on all its bands (ApplyToBands), the result an image again
            {
                std::shared_ptr<DataItem> sel = f.text.empty()? nullptr : GetDataCatalog().Find(f.text);
                std::string img = sel? sel->GetMeta("image","") : std::string();
                size_t nb = 0;
                if(!img.empty()) for(const auto & it : items) if(it->GetMeta("image","") == img) nb++;
                if(nb >= 2)
                {
                    std::string l = "All " + std::to_string(nb) + " bands of " + img;
                    if(ImGui::Checkbox(l.c_str(),&f.all_bands)) changed = true;
                    FHUI::Tooltip("The tool runs on every band of the image with the same settings; the result is an image in its colors");
                }else
                {
                    f.all_bands = false;
                }
            }
            if(open_file)
            {
                auto picked = std::make_shared<bool>(false);   // (set by the dialog only when it answers at once)
                openFileDialogThen(FHDataFileFilter(p.data_type),false,[this,ff = field_later(),picked](const std::vector<std::string> & res)
                {
                    FormField * fp = ff();
                    if(fp == nullptr) return;
                    // a name no data has: the field gets this file, not other data of the same name
                    std::string name = FHFreeDataName(res[0]);
                    m_Window->Command("DataLoad(" + ScriptQuote(res[0]) + ", " + ScriptQuote(name) + ")");
                    fp->text = name;
                    fp->set = true;
                    *picked = true;
                });
                if(*picked) changed = true;
            }
            break;
        }
        case ParamType::File:
        case ParamType::SaveFile:
        case ParamType::Folder:
        {
            float bs = ImGui::GetFrameHeight();
            const float assist_w = InputAssistWidth(p);
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bs - 6.0f * s - assist_w);
            if(ImGui::InputTextWithHint("##v",p.type == ParamType::Folder? "Folder" : "File",&f.text))
            {
                f.set = !f.text.empty();
                changed = true;
            }
            ImGui::SameLine(0,6.0f * s);
            const bool browse = FHUI::IconButton(p.type == ParamType::Folder? ICON_LC_FOLDER : ICON_LC_FOLDER_OPEN,"Browse",false,bs);
            if(assist_w > 0.0f) changed = DrawInputAssist(p,f) || changed;
            if(browse)
            {
                std::vector<std::string> res;
                auto picked = std::make_shared<bool>(false);   // (set by the dialog only when it answers at once)
                auto set_field = [ff = field_later(),picked](const std::string & path)
                {
                    FormField * fp = ff();
                    if(fp == nullptr) return;
                    fp->text = path;
                    fp->set = true;
                    *picked = true;
                };
                if(p.type == ParamType::Folder)
                {
                    openFolderDialogThen(set_field);
                }else
                {
                    std::vector<std::pair<std::string,std::string>> filter;
                    std::stringstream ss(p.file_filter);
                    std::string e;
                    while(std::getline(ss,e,';'))
                    {
                        if(!e.empty())
                        {
                            filter.push_back({e,e});
                        }
                    }
                    filter.push_back({"*","All files"});
                    if(p.type == ParamType::SaveFile)
                    {
                        // (a save dialog answers at once, in a page too: a path in /downloads, see filedialog.h)
                        res = openFileDialog(filter,true,false);
                        if(!res.empty()) set_field(res[0]);
                    }else
                    {
                        openFileDialogThen(filter,false,[set_field](const std::vector<std::string> & r) { set_field(r[0]); });
                    }
                }
                if(*picked) changed = true;
            }
            break;
        }
        case ParamType::Projection:
        {
            double vlon = NAN, vlat = NAN;
            ViewCenter(vlon,vlat);
            if(FHCrsPicker("##v",f.text,vlon,vlat))
            {
                f.set = !f.text.empty();
                changed = true;
            }
            break;
        }
        default:
        {
            if(ImGui::InputText("##v",&f.text))
            {
                f.set = !f.text.empty();
                changed = true;
            }
            break;
        }
    }
    // the space between two fields, the same everywhere: the item spacing on both sides of this line
    ImGui::Dummy(ImVec2(1,0.0f));
    ImGui::PopID();
    return changed;
}

// the tiling chosen in a form
template<typename FORM>
static FHTiling FormTiling(const FORM & form)
{
    FHTiling t;
    t.mode = form.tile_mode == 1? "single" : "ab";
    t.size_km = std::max(0.5f,form.tile_km);
    t.overlap = std::max(0.0f,std::min(50.0f,form.tile_overlap))/100.0;
    static const char * blends[] = {"smooth","linear","none"};
    static const char * combines[] = {"max","mean"};
    t.blend = blends[std::max(0,std::min(2,form.tile_blend))];
    t.combine = combines[std::max(0,std::min(1,form.tile_combine))];
    t.parallel = std::max(1,form.tile_parallel);
    t.folder = form.tile_folder;
    return t;
}

bool FHShell::SaveFormSettings(const ToolForm & form, const std::string & path)
{
    nlohmann::json js = {{"tool",form.tool.id},{"name",form.tool.name},{"args",nlohmann::json::object()}};
    auto put = [&js](const ToolForm & fm)
    {
        for(const ToolParam & p : fm.tool.params)
        {
            auto it = fm.fields.find(p.name);
            if(it == fm.fields.end() || !it->second.set) continue;
            const FormField & f = it->second;
            if(p.type == ParamType::Region)
            {
                if(!f.has_region) continue;
                std::ostringstream o;
                o.precision(8);
                o << f.region.GetMinX() << " " << f.region.GetMinY() << " " << f.region.GetMaxX() << " " << f.region.GetMaxY();
                js["args"][p.name] = o.str();
            }else if(p.type == ParamType::Bool)
            {
                js["args"][p.name] = f.flag? "true" : "false";
            }else if(p.toggle)
            {
                js["args"][p.name] = f.flag && !f.text.empty()? f.text : std::string("none");
            }else if(!f.text.empty())
            {
                js["args"][p.name] = f.text;
            }
        }
    };
    put(form);
    if(form.custom_form)
    {
        js["custom"] = nlohmann::json::object();
        nlohmann::json keep = js["args"];
        js["args"] = nlohmann::json::object();
        put(*form.custom_form);
        js["custom"] = js["args"];
        js["args"] = keep;
        js["custom_tool"] = form.custom_form->tool.id;
    }
    //what is done with the result (a typed file name; the name after the tool is made again when loaded)
    if(FormHasResult(form))
    {
        js["result"] = {{"save",form.save_result},{"file",form.result_named? form.result_file : std::string()},{"add_to_map",form.result_to_map}};
    }
    std::ofstream f(path);
    if(!f.good()) return false;
    f << js.dump(2);
    return f.good();
}

bool FHShell::LoadFormSettings(ToolForm & form, const std::string & path, std::string & err)
{
    nlohmann::json js;
    try
    {
        std::ifstream f(path);
        js = nlohmann::json::parse(f);
    }catch(...)
    {
        err = "The file is not a settings file (json)";
        return false;
    }
    std::string tool = js.value("tool",std::string());
    if(!tool.empty() && tool != form.tool.id)
    {
        // settings of another tool: open that one
        if(GetToolRegistry().Find(tool) == nullptr)
        {
            err = "The settings are of the tool " + tool + ", which is not available";
            return false;
        }
        OpenTool(tool);
        if(!m_Form || m_Form->tool.id != tool)
        {
            err = "Could not open the tool " + tool;
            return false;
        }
        return LoadFormSettings(*m_Form,path,err);
    }
    auto get = [](ToolForm & fm, const nlohmann::json & a)
    {
        if(!a.is_object()) return;
        for(const ToolParam & p : fm.tool.params)
        {
            if(!a.contains(p.name)) continue;
            std::string v = a[p.name].is_string()? a[p.name].get<std::string>() : a[p.name].dump();
            FormField & f = fm.fields[p.name];
            f.set = true;
            if(p.type == ParamType::Region)
            {
                std::istringstream is(v);
                double w,s,e,n;
                if(is >> w >> s >> e >> n)
                {
                    f.region = BoundingBox(w,e,s,n);
                    f.has_region = true;
                }
            }else if(p.type == ParamType::Bool)
            {
                std::string l = FHLower(v);
                f.flag = l == "true" || l == "1" || l == "yes";
            }else if(p.toggle)
            {
                f.flag = v != "none";
                f.text = f.flag? v : p.default_value;
            }else
            {
                f.text = v;
            }
        }
    };
    get(form,js.contains("args")? js["args"] : nlohmann::json());
    if(form.custom_form && js.contains("custom"))
    {
        get(*form.custom_form,js["custom"]);
    }
    if(js.contains("result") && js["result"].is_object())
    {
        const nlohmann::json & r = js["result"];
        form.result_init = true;
        form.save_result = r.value("save",form.save_result);
        form.result_to_map = r.value("add_to_map",form.result_to_map);
        std::string file = r.value("file",std::string());
        form.result_named = !file.empty();
        form.result_file = file;
    }
    return true;
}

// the values of a form as the arguments of RunTool (name=value; name=value)
std::string FHShell::FormArgs(const ToolForm & form)
{
    std::string args;
    for(const ToolParam & p : form.tool.params)
    {
        auto it = form.fields.find(p.name);
        if(it == form.fields.end() || !it->second.set)
        {
            continue;
        }
        const FormField & f = it->second;
        std::string v;
        if(p.type == ParamType::Region)
        {
            if(!f.has_region)
            {
                continue;
            }
            v = RegionText(f.region);
        }else if(p.type == ParamType::Bool)
        {
            v = f.flag? "true" : "false";
            std::string d = FHLower(p.default_value);
            bool def = d == "true" || d == "1" || d == "yes";
            if(f.flag == def)
            {
                continue;
            }
        }else if(p.toggle)
        {
            v = f.flag? f.text : std::string("none");
            if(v.empty()) v = "none";
            if(v == p.default_value)
            {
                continue;
            }
        }else
        {
            FHShapeSpec shape_spec = FHGetShapeSpec(p);
            if(shape_spec.is_shape && (!f.shape_source.empty() || !f.shape_points.empty()))
            {
                v = FHMaterializeShapeField(p,f.shape_source,f.shape_attr_map,f.shape_points,shape_spec);
            }else
            {
                v = f.text;
            }
            if(v.empty() || (v == p.default_value && !p.default_value.empty()))
            {
                continue;
            }
        }
        if(!args.empty())
        {
            args += "; ";
        }
        args += p.name + "=" + v;
    }
    //the measures of the adaptation panel: as the options of the model of the same name (barriers, adaptations, ...)
    {
        std::vector<std::pair<std::string,std::string>> meas = const_cast<FHShell *>(this)->MeasureFiles(FHHazardOfTool(form.tool.id));
        std::string extra;
        for(const auto & m : meas)
        {
            if(args.find(m.first + "=") != std::string::npos)
            {
                continue;
            }
            if(form.tool.Param(m.first) != nullptr)
            {
                args += (args.empty()? "" : "; ") + m.first + "=" + m.second;
            }else if(form.tool.Param("extra_arguments") != nullptr && (form.custom_form == nullptr || form.custom_form->tool.Param(m.first) != nullptr))
            {
                extra += " -" + m.first + " \"" + m.second + "\"";
            }
        }
        if(!extra.empty())
        {
            size_t p = args.find("extra_arguments=");
            if(p == std::string::npos)
            {
                args += (args.empty()? "" : "; ") + std::string("extra_arguments=") + extra;
            }else
            {
                size_t e = args.find("; ",p);
                args.insert(e == std::string::npos? args.size() : e,extra);
            }
        }
    }
    return args;
}

std::string FHShell::FormCommand(const ToolForm & form)
{
    std::string args = FormArgs(form);
    // a simulation on tiles runs as a tool: each tile to the end, the results blended, no live view
    if(form.tile_mode > 0 && FHToolTileKind(form.tool) != FHTileKind::None)
    {
        return "RunTiledAsync(" + ScriptQuote(form.tool.id) + ", " + ScriptQuote(args) + ", " + ScriptQuote(FormTiling(form).Text()) + ")";
    }
    if(form.simulation)
    {
        return "SimulationStart(" + ScriptQuote(form.tool.id) + ", " + ScriptQuote(args) + ")";
    }
    if(form.tile_mode > 0 && FHToolTileKind(form.tool) != FHTileKind::None)
    {
        return "RunTiledAsync(" + ScriptQuote(form.tool.id) + ", " + ScriptQuote(args) + ", " + ScriptQuote(FormTiling(form).Text()) + ")";
    }
    return "RunToolAsync(" + ScriptQuote(form.tool.id) + ", " + ScriptQuote(args) + ")";
}

// --- the result of a form: a file in the working folder and the map ------------------------------------------------------

bool FHShell::FormHasResult(const ToolForm & form) const
{
    return form.simulation || !form.tool.outputs.empty() || FHIsAutoHazardForm(form.tool.id);
}

// a path in the working folder (a relative name), or the path as it is
std::string FHShell::FormResultPath(const std::string & file) const
{
    std::filesystem::path p = fhutf8::U8Path(file);
    if(p.is_relative())
    {
        std::string wd = GetUIScriptHost().get_working_dir? GetUIScriptHost().get_working_dir() : std::string();
        if(!wd.empty()) p = fhutf8::U8Path(wd) / p;
    }
    return fhutf8::PathText(p);
}

// the folder of the results of a form when the name has no folder: the folder of the first input map or shapes that is
// a file on this computer, else the current working directory
std::string FHShell::FormResultDir(const ToolForm & form) const
{
    std::error_code ec;
    for(const ToolParam & p : form.tool.params)
    {
        if(p.type != ParamType::Data) continue;
        auto it = form.fields.find(p.name);
        if(it == form.fields.end() || it->second.text.empty()) continue;
        std::shared_ptr<DataItem> di = GetDataCatalog().Find(it->second.text);
        if(!di || di->Source().empty()) continue;
        std::filesystem::path src = fhutf8::U8Path(di->Source());
        if(std::filesystem::is_regular_file(src,ec) && src.has_parent_path())
        {
            return fhutf8::PathText(src.parent_path());
        }
    }
    std::filesystem::path cwd = std::filesystem::current_path(ec);
    return ec? std::string() : fhutf8::PathText(cwd);
}

// the full path of the result of a form: a name without folder goes in FormResultDir
std::string FHShell::FormResultPath(const ToolForm & form, const std::string & file) const
{
    std::filesystem::path p = fhutf8::U8Path(file);
    if(p.is_relative())
    {
        std::string dir = FormResultDir(form);
        if(!dir.empty()) return fhutf8::PathText(fhutf8::U8Path(dir) / p);
    }
    return FormResultPath(file);
}

// the name of the file of the result: as typed, or after the tool (slope.tif, flood/ for a model with several
// results), with a number when that file or folder is there already (no result is written over by the next run)
std::string FHShell::FormResultFile(const ToolForm & form) const
{
    if(form.result_named && !form.result_file.empty())
    {
        return form.result_file;
    }
    std::string stem;
    bool vector = false;
    std::string model;
    int kind = FHAutoHazardKind(form.tool.id,&model);
    if(kind >= 0)
    {
        stem = model + (kind == 1? "Scenario" : (kind == 2? "Forecast" : ""));
    }else if(form.simulation)
    {
        // SimulateFullFlood: flood
        stem = form.tool.id.rfind("Simulate",0) == 0? form.tool.id.substr(8) : form.tool.id;
        if(stem.size() > 4 && stem.rfind("Full",0) == 0) stem = stem.substr(4);
    }else if(form.tool.outputs.size() == 1)
    {
        stem = form.tool.outputs[0].name;
    }else
    {
        stem = form.tool.id;
    }
    if(!form.tool.outputs.empty())
    {
        vector = form.tool.outputs[0].data_type == "Shapes";
    }
    // lower case, letters, digits and _
    std::string clean;
    for(size_t i = 0; i < stem.size(); i++)
    {
        unsigned char ch = (unsigned char)(stem[i]);
        if(std::isupper(ch) && i > 0 && !clean.empty() && clean.back() != '_' && std::islower((unsigned char)(stem[i - 1]))) clean += '_';
        if(std::isalnum(ch)) clean += (char)(std::tolower(ch));
        else if(!clean.empty() && clean.back() != '_') clean += '_';
    }
    while(!clean.empty() && clean.back() == '_') clean.pop_back();
    if(clean.empty()) clean = "result";
    std::string ext = vector? ".gpkg" : ".tif";
    std::error_code ec;
    std::string name = clean + ext;
    for(int i = 2; i < 10000; i++)
    {
        std::string base = name.substr(0,name.size() - ext.size());
        if(!std::filesystem::exists(fhutf8::U8Path(FormResultPath(form,name)),ec) && !std::filesystem::exists(fhutf8::U8Path(FormResultPath(form,base)),ec))
        {
            break;
        }
        name = clean + "_" + std::to_string(i) + ext;
    }
    return name;
}

// one line in the footer of a form: save to a file (the name), and add to the map
// the file of the result and whether it goes on the map: its fields when open (else only their defaults are set)
void FHShell::DrawFormResult(ToolForm & form, bool open)
{
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    if(!form.result_init)
    {
        form.result_init = true;
        form.result_to_map = m_AutoShow;
    }
    if(!form.result_named)
    {
        form.result_file = FormResultFile(form);
    }
    if(!open) return;
    ImGui::PushID("##result");
    ImGui::Checkbox("##save",&form.save_result);
    FHUI::Tooltip("Save the result to a file (a name without folder: in the folder of the input map, else the working folder). Off: the result is only in this session, until it is saved from the layers.");
    ImGui::SameLine(0,4.0f * s);
    const char * map_label = ICON_LC_MAP " Add to map";
    float map_w = ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize(map_label).x;
    float browse_w = ImGui::GetFrameHeight() + 4.0f * s;
    float in_w = ImGui::GetContentRegionAvail().x - map_w - browse_w - 10.0f * s;
    ImGui::BeginDisabled(!form.save_result);
    ImGui::SetNextItemWidth(std::max(60.0f * s,in_w));
    std::string before = form.result_file;
    if(ImGui::InputTextWithHint("##file","File of the result (.tif, .gpkg)",&form.result_file))
    {
        // a typed name stays; emptied: the name after the tool again
        form.result_named = !form.result_file.empty();
    }
    ImGui::EndDisabled();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        std::string full = FormResultPath(form,form.result_file);
        std::error_code ec;
        bool exists = form.result_named && std::filesystem::exists(fhutf8::U8Path(full),ec);
        bool several = form.tool.outputs.size() > 1 || FHIsAutoHazardForm(form.tool.id) || form.simulation;
        FHUI::ShowTooltip(full + (several? "\nSeveral results: a folder of this name with a file for each (.tif maps, .gpkg shapes)" : "\n.tif for maps, .gpkg for shapes") +
                          (exists? "\nThere is a file of this name: it is replaced" : ""));
    }
    //choose the file and its folder
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_FOLDER_OPEN,"Save the result as... (choose the folder and the name)",false,ImGui::GetFrameHeight()))
    {
        bool vector = !form.tool.outputs.empty() && form.tool.outputs[0].data_type == "Shapes";
        std::vector<std::string> res = openFileDialog(vector? std::vector<std::pair<std::string,std::string>>{{"gpkg","GeoPackage"},{"tif","GeoTIFF"}}
                                                            : std::vector<std::pair<std::string,std::string>>{{"tif","GeoTIFF"},{"gpkg","GeoPackage"}},true,false);
        if(!res.empty() && !res[0].empty())
        {
            std::filesystem::path p = fhutf8::U8Path(res[0]);
            if(!p.has_extension()) p += vector? ".gpkg" : ".tif";
            form.result_file = fhutf8::PathText(p);
            form.result_named = true;
            form.save_result = true;
        }
    }
    ImGui::SameLine(0,10.0f * s);
    ImGui::Checkbox(map_label,&form.result_to_map);
    FHUI::Tooltip(form.simulation? "Add the results to the map when the simulation is done or stopped (the live maps show while it runs)" : "Add the result to the map when the run is done");
    (void)c;
    ImGui::PopID();
}

// after a run of a form: its results saved as asked (one result: the file, named after it in the layers; several: a
// folder with a file for each); returns where they are, or empty
std::string FHShell::SaveRunResults(ToolContext & ctx, const RunResult & rr)
{
    if(!rr.save || rr.file.empty())
    {
        return "";
    }
    DataCatalog & cat = GetDataCatalog();
    std::vector<std::shared_ptr<DataItem>> items;
    for(const auto & o : ctx.Outputs())
    {
        if((o->Kind() == DataKind::Raster || o->Kind() == DataKind::Vector) && o->GetMeta("input","") != "1" && cat.Find(o->Name()))
        {
            items.push_back(o);
        }
    }
    if(items.empty())
    {
        return "";
    }
    auto ext_of = [](const std::shared_ptr<DataItem> & o, const std::string & want)
    {
        std::string e = want;
        std::transform(e.begin(),e.end(),e.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        static const std::set<std::string> raster = {".tif",".tiff",".img",".asc",".map",".sdat",".vrt",".rst",".nc"};
        static const std::set<std::string> vector = {".gpkg",".shp",".geojson",".json",".kml",".gml",".fgb",".csv"};
        if(o->Kind() == DataKind::Raster) return raster.count(e)? want : std::string(".tif");
        return vector.count(e)? want : std::string(".gpkg");
    };
    std::filesystem::path base = fhutf8::U8Path(FormResultPath(rr.file));
    std::string want_ext = base.extension().string();
    std::error_code ec;
    std::string where, failed;
    if(items.size() == 1)
    {
        const std::shared_ptr<DataItem> & o = items[0];
        std::filesystem::path p = base;
        p.replace_extension(ext_of(o,want_ext));
        if(p.has_parent_path()) std::filesystem::create_directories(p.parent_path(),ec);
        std::string ps = fhutf8::PathText(p);
        if(cat.Save(o->Name(),ps))
        {
            // the layer is named after its file, and the data points to it
            cat.Update(o,[&ps](DataItem & d){ d.SetSource(ps); });
            cat.Rename(o->Name(),fhutf8::PathText(p.stem()));
            where = ps;
        }else
        {
            failed = o->Name();
        }
    }else
    {
        std::filesystem::path dir = base;
        dir.replace_extension("");
        std::filesystem::create_directories(dir,ec);
        int n = 0;
        for(const auto & o : items)
        {
            std::string fn;
            for(unsigned char ch : o->Name()) fn += std::isalnum(ch) || ch == '-' || ch == '.'? (char)(ch) : '_';
            std::filesystem::path p = dir / fhutf8::U8Path(fn);
            p.replace_extension(ext_of(o,want_ext));
            std::string ps = fhutf8::PathText(p);
            if(cat.Save(o->Name(),ps))
            {
                cat.Update(o,[&ps](DataItem & d){ d.SetSource(ps); });
                n++;
            }else
            {
                failed += (failed.empty()? "" : ", ") + o->Name();
            }
        }
        if(n > 0) where = fhutf8::PathText(dir);
    }
    if(!failed.empty())
    {
        Message("Not all results were saved","Could not write " + failed + " (" + fhutf8::PathText(base) + ")",2);
    }
    return where;
}

// the first input a form still needs before it can run, as an instruction; empty when nothing is missing
std::string FHShell::MissingInput(const ToolForm & form) const
{
    const ToolForm & tf = form.form_tab == 1 && form.custom_form? *form.custom_form : form;
    const bool live = tf.tool.id == "SimulateFullFlood";
    auto has = [&tf](const ToolParam & p)
    {
        auto it = tf.fields.find(p.name);
        if(it == tf.fields.end()) return false;
        const FormField & f = it->second;
        return p.type == ParamType::Region? f.has_region : (!f.text.empty() || !f.shape_source.empty() || !f.shape_points.empty());
    };
    if(live && form.form_tab == 1)
    {
        const ToolParam * area = tf.tool.Param("area"), * dem = tf.tool.Param("dem");
        if(!(area != nullptr && has(*area)) && !(dem != nullptr && has(*dem))) return "Draw an area on the map or select an elevation model (DEM)";
    }
    for(const ToolParam & p : tf.tool.params)
    {
        bool required = !p.optional && p.default_value.empty() && p.type != ParamType::Bool;
        if(live && form.form_tab == 0 && p.name == "area") required = true;
        if(live && form.form_tab == 1 && (p.name == "area" || p.name == "dem")) required = false;
        if(!required || has(p)) continue;
        return p.type == ParamType::Region? std::string("Draw the area on the map first") : (p.type == ParamType::Data? "Choose: " : "Fill in: ") + (p.label.empty()? FHPrettyName(p.name) : p.label);
    }
    return std::string();
}

void FHShell::StartForm()
{
    if(!m_Form)
    {
        return;
    }
    ToolForm & active_form = (m_Form->form_tab == 1 && m_Form->custom_form)? *m_Form->custom_form : *m_Form;
    //the custom simulation: the guided form into the options of the model
    if(m_Form->form_tab == 1 && m_Form->custom_form)
    {
        std::string perr;
        if(!PrepareCustomRun(*m_Form,perr))
        {
            m_Form->message = perr;
            return;
        }
    }
    if(active_form.tool.id == "SimulateFullFlood")
    {
        FormField & df = active_form.fields["data"];
        df.text = m_Form->form_tab == 0? "automatic" : "custom";
        df.set = true;
    }
    for(const ToolParam & p : active_form.tool.params)
    {
        const FormField & f = active_form.fields[p.name];
        // a number that is not one
        if((p.type == ParamType::Number || p.type == ParamType::Integer) && f.set && !f.text.empty())
        {
            bool bad = false;
            try { size_t used = 0; double v = std::stod(f.text,&used); bad = used != f.text.size() || !std::isfinite(v); } catch(...) { bad = true; }
            if(bad)
            {
                m_Form->message = (p.label.empty()? FHPrettyName(p.name) : p.label) + " is not a number: " + f.text;
                return;
            }
        }
    }
    m_Form->message = MissingInput(*m_Form);
    if(!m_Form->message.empty()) return;
    //remembered for the next time: the tool among the recent ones, and the advanced options this user changes (they
    //show with the other options of the tool from now on)
    {
        FHRememberRecent("RecentTools",active_form.tool.id);
        std::vector<std::string> used = FHSettingList("FormUsed:" + active_form.tool.id);
        size_t before = used.size();
        for(const ToolParam & p : active_form.tool.params)
        {
            auto it = active_form.fields.find(p.name);
            if(!p.advanced || it == active_form.fields.end() || !it->second.set) continue;
            bool differs = p.type == ParamType::Bool? (it->second.flag? "true" : "false") != p.default_value : (!it->second.text.empty() && it->second.text != p.default_value);
            if(differs && std::find(used.begin(),used.end(),p.name) == used.end()) used.push_back(p.name);
        }
        if(used.size() != before) FHSetSettingList("FormUsed:" + active_form.tool.id,used);
    }
    //the hazard models need a key, the automatic data of the simulation the account
    std::string problem = FormAccessProblem(active_form);
    if(!problem.empty())
    {
        m_Form->message = problem;
        Message("Not signed in",problem,2);
        return;
    }
    m_Form->message.clear();
    std::string cmd;
    std::string band_tool;
    if(m_Form->form_tab == 1 && m_Form->custom_form)
    {
        //the custom simulation: the options of the guided form and the ones that were added, nothing else
        ToolForm & cf = *m_Form->custom_form;
        std::set<std::string> keep = {"dem","rain","dur","shape","rain_dt","bcond","load_outputs","extra_arguments"};
        keep.insert(cf.added.begin(),cf.added.end());
        for(const ToolParam & p : cf.tool.params)
        {
            std::string n = FHLower(p.name);
            if(p.type == ParamType::SaveFile || (n.size() > 3 && n.rfind("out") == n.size() - 3)) keep.insert(p.name);
        }
        std::map<std::string,bool> saved;
        for(auto & kv : cf.fields)
        {
            if(keep.count(kv.first) == 0)
            {
                saved[kv.first] = kv.second.set;
                kv.second.set = false;
            }
        }
        cmd = FormCommand(cf);
        for(auto & kv : saved)
        {
            cf.fields[kv.first].set = kv.second;
        }
    }else if(m_Form->form_tab == 0 && m_Form->custom_form && !m_Form->added.empty())
    {
        //the automatic hazard with the added options after its own (the last value of an option counts)
        FormField & ex = m_Form->fields["extra_arguments"];
        FormField old = ex;
        ex.text = old.text + OptionArguments(*m_Form,*m_Form->custom_form);
        ex.set = true;
        cmd = FormCommand(*m_Form);
        ex = old;
    }else
    {
        cmd = FormCommand(active_form);
        //a map field on all the bands of its image: the tool runs through ApplyToBands
        for(const ToolParam & p : active_form.tool.params)
        {
            auto fit = active_form.fields.find(p.name);
            if(p.type != ParamType::Data || fit == active_form.fields.end() || !fit->second.all_bands || fit->second.text.empty()) continue;
            std::shared_ptr<DataItem> sel = GetDataCatalog().Find(fit->second.text);
            std::string img = sel? sel->GetMeta("image","") : std::string();
            if(img.empty()) continue;
            ToolForm copy;
            copy.tool = active_form.tool;
            copy.fields = active_form.fields;
            copy.fields[p.name].set = false;
            std::string args = FormArgs(copy);
            std::replace(args.begin(),args.end(),';','|');
            cmd = "RunToolAsync(\"ApplyToBands\", " + ScriptQuote("tool=" + active_form.tool.id + "; image=" + img + "; band_param=" + p.name + "; args=" + args) + ")";
            band_tool = "ApplyToBands";
            break;
        }
    }
    //measures of the adaptation panel that this model has no input for: said, not silently left out
    {
        std::string hz = FHHazardOfTool(active_form.tool.id);
        std::string missing;
        for(const auto & m : MeasureFiles(hz))
        {
            if(cmd.find(m.second) == std::string::npos)
            {
                missing += (missing.empty()? "" : ", ") + m.first;
            }
        }
        if(!missing.empty())
        {
            Message("Some measures are not used","This model has no input for: " + missing + ". The program needs an option of that name (see Help > Adaptation measures).",2);
        }
    }
    //what is done with the results: noted for the run that this command starts (found by its tool when it is there)
    if(FormHasResult(*m_Form))
    {
        RunResult rr;
        rr.save = m_Form->save_result;
        rr.file = FormResultPath(*m_Form,FormResultFile(*m_Form));
        rr.show = m_Form->result_to_map;
        rr.named = m_Form->result_named;
        for(const auto & r : GetToolRunManager().Runs()) rr.start_after = std::max(rr.start_after,r->id);
        m_PendingResults[band_tool.empty()? active_form.tool.id : band_tool] = rr;
    }
    m_Window->Command(cmd);
    if(active_form.simulation && cmd.rfind("SimulationStart",0) == 0)
    {
        ShowDrawer(Drawer::Simulation);
    }
}

std::string FHShell::FormAccessProblem(const ToolForm & f) const
{
    std::string what = f.tool.name.empty()? FHPrettyName(f.tool.id) : f.tool.name;
    FHAccessNeed need;
    if(FHToolNeedsAccess(f.tool,need))
    {
        return FHAccessProblem(what,need);
    }
    if(f.tool.id == "SimulateFullFlood" && m_Form && m_Form->form_tab == 0)
    {
        return FHAccessProblem("the automatic data of the simulation",FHAccessNeed::Data);
    }
    return "";
}

// the solver of the live flood simulation: the CPU (adaptive grid) or the GPU, and on the GPU the subgrid cells
void FHShell::DrawSolverChoice(ToolForm & form)
{
    const FHUI::Palette & c = FHUI::Colors();
    FormField & fg = form.fields["gpu"];
    FormField & fs = form.fields["gpu_subgrid"];
    FHFieldLabel("Solver","CPU: the adaptive grid of the model. GPU: every cell on the graphics card (OpenGL 4.3), much faster on large areas.",false);
#if FF_HAS_FULLFLOOD_GPU
    int cur = fg.flag? 1 : 0;
    int ns = FHSegmented("##solver",{ICON_LC_CPU "  CPU",ICON_LC_ZAP "  GPU"},cur);
    if(ns >= 0)
    {
        fg.flag = ns == 1;
        fg.set = true;
    }
    if(fg.flag)
    {
        ImGui::Spacing();
        FHFieldLabel("Subgrid","Cells of N x N cells of the elevation model that keep the storage and the connections of the pixels; depths and velocities are given at full resolution. The size is the base, for areas where little happens. Off: every cell, the same terms as the CPU.",false);
        static const int sizes[9] = {1,0,2,4,8,16,32,64,128};
        static const char * names[9] = {"Off","Automatic (about 60 m)","2 x 2","4 x 4","8 x 8","16 x 16","32 x 32","64 x 64 (very large areas)","128 x 128 (very large areas)"};
        int sg = fs.set && !fs.text.empty()? std::atoi(fs.text.c_str()) : 0;
        int si = 1;
        for(int k = 0; k < 9; k++)
        {
            if(sg == sizes[k]) si = k;
        }
        ImGui::SetNextItemWidth(-1);
        if(ImGui::BeginCombo("##subgrid",names[si]))
        {
            for(int k = 0; k < 9; k++)
            {
                if(ImGui::Selectable(names[k],k == si)) si = k;
            }
            ImGui::EndCombo();
        }
        fs.text = std::to_string(sizes[si]);
        fs.set = true;
        if(si != 0)
        {
            FormField & fa = form.fields["gpu_adaptive"];
            bool adaptive = fa.set? fa.flag : true;
            if(ImGui::Checkbox("Finer along streams, in towns and at walls",&adaptive))
            {
                fa.flag = adaptive;
                fa.set = true;
            }
            if(!fa.set)
            {
                fa.flag = true;
            }
            FHUI::Tooltip("Tiles get smaller cells (down to about 5 m) along streams by their upstream area, in rough terrain (buildings, walls, barriers) and at sources and channels; the base size stays where little happens");
        }
        ImGui::PushTextWrapPos(0);
        if(sizes[si] >= 64)
        {
            ImGui::TextColored(c.warning,"%s  Very coarse cells where nothing refines them: only for very large areas; flow paths and small barriers there are coarse.",ICON_LC_TRIANGLE_ALERT);
        }else
        {
            const char * note = si == 0? "Full resolution in every cell (slowest, closest to the CPU solver)" : (si == 1? "Coarse cells where little happens, fine cells where water flows: the fastest for most areas" : "The base size for areas where little happens");
            ImGui::TextColored(c.text_secondary,"%s",note);
        }
        ImGui::PopTextWrapPos();
    }
#else
    ImGui::TextColored(c.text_secondary,"%s  CPU (the GPU solver is not available on this system)",ICON_LC_CPU);
    fg.flag = false;
#endif
    ImGui::Spacing();
}

namespace
{
bool FHValueChips(const char * id, std::string & text, const std::vector<std::pair<std::string,std::string>> & values, const std::string & tip_prefix);
std::string FHSspLabel(const std::string & k);

// the categories of the extra options of the hazard forms: what users look for, each a closed section with the number
// of changed options in its title (as the website: simple by default, the rest a click away)
enum FHHazardCat { FHCatLandUse, FHCatHydrology, FHCatRivers, FHCatOcean, FHCatCalibration, FHCatClimate, FHCatElevation, FHCatForecast,
                   FHCatDynamic, FHCatMore, FHCatCount };

bool FHHasText(const std::string & s, const char * w)
{
    return s.find(w) != std::string::npos;
}

// the category of a parameter of the hazard form itself (the setup of the flood model in its groups, the forecast);
// -1: not in the categories (the area and the outputs have their own place)
int FHHazardParamCategory(const ToolParam & p)
{
    const std::string & g = p.group;
    if(g == "Outputs" || g == "Area" || p.type == ParamType::Region) return -1;
    if(g == "Forecast") return FHCatForecast;
    if(p.name == "precalib" || p.name == "mult_bath" || g == "Setup/Multipliers") return FHCatCalibration;
    if(g == "Setup/Climate change") return FHCatClimate;
    if(g == "Setup/Land use" || g == "Setup/Infiltration") return FHCatLandUse;
    if(g == "Setup/Rainfall") return FHCatHydrology;
    if(g == "Setup/Boundary conditions") return FHCatRivers;
    if(g == "Setup/Coastal") return FHCatOcean;
    if(g == "Setup/Elevation") return FHCatElevation;
    return FHCatMore;
}

// the category of an option of the model (its command line), by what it is about; -1: not offered here (the automatic
// setup itself, the outputs, access keys and the run)
int FHHazardOptionCategory(const ToolParam & p)
{
    static const std::set<std::string> skip = {"key","token","use_key_cache","version","help","helpfull","verbose","sim","outdir","cores",
                                               "cog","pseudomercator","customurl","extra_arguments","load_outputs","prepareonly","gpulist",
                                               "outputs","output_folder","autohazard","autoscenario","autoforecast"};
    const std::string n = FHLower(p.name), d = FHLower(p.description);
    if(skip.count(n) > 0 || p.group == "Automatic setup" || p.group == "Outputs" || p.group == "Run" || p.type == ParamType::SaveFile) return -1;
    auto any = [&n](std::initializer_list<const char *> ws) { for(const char * w : ws) if(FHHasText(n,w)) return true; return false; };
    auto starts = [&n](std::initializer_list<const char *> ws) { for(const char * w : ws) if(n.rfind(w,0) == 0) return true; return false; };
    auto says = [&d](std::initializer_list<const char *> ws) { for(const char * w : ws) if(FHHasText(d,w)) return true; return false; };
    // the solver and the forecast first: their names hold words of the other groups
    if(starts({"dynamic","dyn_","dyn","gpu"}) || n == "dt" || n == "dtmin" || n == "whinitial") return FHCatDynamic;
    if(n.rfind("forecast",0) == 0 && n != "forecast_q") return FHCatForecast;
    if(any({"climate","ssp"}) || n == "climout") return FHCatClimate;
    if(starts({"mult_","cal","obs_","d_obs"}) || n == "d_cal" || n == "precalib" || says({"calibrat","multiplier"})) return FHCatCalibration;
    if(any({"coast","ocean","tide","surge","wave","slr","sealevel"}) || n == "d_hs" || n == "d_tp" || says({"sea level","storm surge","ocean"})) return FHCatOcean;
    if(any({"bcond","baseflow","river","discharge","chan","backwater","predist","reach","culvert","swd","reservoir","watermanagement","protectionlevel",
            "fpl","inflowsnap","flowlen","bath","qin","dain","split"}) || starts({"dam","slopemin","d_urban"}) || n == "nourban" || n == "keepdetail" ||
       n == "difc" || n == "autoprocessgridfeed" || n == "relmindabcond" || n == "autoriver" || n == "noautoriver" || n == "noautobcond") return FHCatRivers;
    if(any({"rain","storm","snow","runoff","idf","p24h","arf","critdur","evap","sscomp"}) || n == "dur" || n == "shape" || n == "raf" || n == "sm" ||
       n == "d_sm" || n == "sm_offset" || n == "designdatadur" || n == "nowcheck" || says({"precipitation","rainfall","soil moisture"})) return FHCatHydrology;
    if(any({"lu","manning","inf","ksat","soil","landuse","landcover","canopy","vegetation","building","roughness"}) || n == "man" || starts({"d_lu","d_inf"}) ||
       says({"land use","roughness","infiltration","soil depth","cohesion"})) return FHCatLandUse;
    if(any({"dem","fillgaps","burn","flat","osm","hydro"}) || starts({"df","d_dem"}) || n == "ddepr" || n == "delta" || n == "barriers" || n == "adaptations" ||
       n == "bn" || n == "bs" || n == "be" || n == "bw" || n == "noautoblock" || n == "nogem15" || says({"elevation","terrain"})) return FHCatElevation;
    return FHCatMore;
}

// the climate change option of a model (-climate) as choices: today or a future climate, the scenario, the year and
// how strong the change is. The option is one text (ssp2452050q50) or five values (ssp245 2050 50 <return period>
// <duration>); rp: the return period of the form. True when the value changed.
bool FHClimateOption(const ToolParam & p, std::string & text, bool & set, const std::string & rp)
{
    std::string d = FHLower(p.description);
    bool one = p.description.find("[5 values") == std::string::npos;
    std::vector<std::string> scen;
    for(size_t k = d.find("ssp"); k != std::string::npos; k = d.find("ssp",k + 3))
    {
        std::string key = d.substr(k,6);
        bool digits = key.size() == 6 && std::isdigit((unsigned char)(key[3])) && std::isdigit((unsigned char)(key[4])) && std::isdigit((unsigned char)(key[5]));
        if(digits && std::find(scen.begin(),scen.end(),key) == scen.end()) scen.push_back(key);
    }
    if(scen.size() < 2) scen = {"ssp126","ssp245","ssp370","ssp585"};
    //the current choice
    std::string sc, year = "2050", q = "50", dur = "1";
    std::string t = FHLower(text);
    if(one)
    {
        if(t.rfind("ssp",0) == 0 && t.size() >= 6)
        {
            sc = t.substr(0,6);
            std::string r = t.substr(6);
            size_t qp = r.find('q');
            std::string y = r.substr(0,qp);
            if(y.size() == 4) year = y;
            if(qp != std::string::npos && qp + 1 < r.size()) q = r.substr(qp + 1);
        }
    }else
    {
        std::istringstream is(t);
        std::vector<std::string> tok;
        for(std::string w; is >> w;) tok.push_back(w);
        if(!tok.empty() && tok[0].rfind("ssp",0) == 0) sc = tok[0];
        if(tok.size() >= 2) year = tok[1];
        if(tok.size() >= 3) q = tok[2];
        if(tok.size() >= 5) dur = tok[4];
    }
    bool on = !sc.empty();
    float w = ImGui::GetContentRegionAvail().x;
    FHFieldLabel("Climate change",p.description + ". A future climate here sets the climate of the model, also when the scenario is today's.",false);
    int sel = FHSegmented((std::string("##ccon") + p.name).c_str(),{ICON_LC_SUN "  Today",ICON_LC_THERMOMETER_SUN "  Future climate"},on? 1 : 0,w);
    if(sel == 0) on = false;
    if(sel == 1 && !on)
    {
        on = true;
        sc = std::find(scen.begin(),scen.end(),"ssp245") != scen.end()? std::string("ssp245") : scen[0];
    }
    if(on)
    {
        ImGui::SetNextItemWidth(w);
        if(ImGui::BeginCombo((std::string("##ccscen") + p.name).c_str(),FHSspLabel(sc).c_str()))
        {
            for(const std::string & k : scen) if(ImGui::Selectable(FHSspLabel(k).c_str(),k == sc)) sc = k;
            ImGui::EndCombo();
        }
        FHUI::Tooltip("The emission scenario of the climate models: SSP1 low emissions to SSP5 very high");
        static const char * years[] = {"2030","2050","2080","2100"};
        int yi = 1;
        for(int i = 0; i < 4; i++) if(year == years[i]) yi = i;
        int ny = FHSegmented((std::string("##ccyear") + p.name).c_str(),{"2030","2050","2080","2100"},yi,w);
        if(ny >= 0) year = years[ny];
        static const char * qs[] = {"15","50","85"};
        int qi = q == "15"? 0 : (q == "85"? 2 : 1);
        int nq = FHSegmented((std::string("##ccq") + p.name).c_str(),{"Mild change","Median","Strong change"},qi,w);
        if(nq >= 0) q = qs[nq];
        FHUI::Tooltip("How strong the change is: the 15th, 50th or 85th percentile of the climate models");
        if(!one && FHHasText(d,"1,3 or 7"))
        {
            static const char * ds[] = {"1","3","7"};
            int di = dur == "3"? 1 : (dur == "7"? 2 : 0);
            int nd = FHSegmented((std::string("##ccdur") + p.name).c_str(),{"1 day","3 days","7 days"},di,w);
            if(nd >= 0) dur = ds[nd];
            FHUI::Tooltip("The duration of the extreme event that the change is for");
        }
    }
    std::string nt;
    if(on) nt = one? sc + year + "q" + q : sc + " " + year + " " + q + " " + (rp.empty()? std::string("100") : rp) + " " + dur;
    if(nt == text) return false;
    text = nt;
    set = !nt.empty();
    return true;
}
}

// the menu of a form (at the right of Run); true when the form was replaced by another one
bool FHShell::DrawFormMenu(ToolForm & form, bool has_result)
{
    if(has_result && ImGui::MenuItem(ICON_LC_FILE_OUTPUT "  Name and place of the result",nullptr,m_FormResultOpen)) m_FormResultOpen = !m_FormResultOpen;
    if(ImGui::MenuItem(ICON_LC_ROTATE_CCW "  Back to the defaults"))
    {
        const std::string id = form.tool.id;
        const bool sim = form.simulation;
        const int tab = form.form_tab;
        m_Form.reset();
        OpenTool(id,sim);
        if(m_Form) m_Form->form_tab = tab;
        return true;
    }
    ImGui::Separator();
    // the settings to a file and back (a run also writes them in its folder: settings.json)
    if(ImGui::MenuItem(ICON_LC_SAVE "  Save these settings..."))
    {
        std::vector<std::string> res = openFileDialog({{"json","Settings"}},true,false);
        if(!res.empty())
        {
            std::string p = res[0];
            if(std::filesystem::path(p).extension().empty()) p += ".json";
            if(SaveFormSettings(form,p)) Message("Saved","The settings are in " + p,1);
            else Message("Could not save the settings",p,2);
        }
    }
    if(ImGui::MenuItem(ICON_LC_FOLDER_OPEN "  Load settings..."))
    {
        std::vector<std::string> res = openFileDialog({{"json","Settings"},{"*","All files"}},false,false);
        std::string err;
        if(!res.empty())
        {
            if(LoadFormSettings(form,res[0],err)) Message("Loaded","The settings of " + std::filesystem::path(res[0]).filename().string(),1);
            else Message("Could not load the settings",err,2);
            return true;
        }
    }
    FHUI::Tooltip("From a file saved here, or the settings.json in the folder of a run");
    ImGui::Separator();
    // the line of script that runs this tool with these options: the way into scripting
    if(ImGui::MenuItem(ICON_LC_CODE "  Show as script"))
    {
        OpenScript("","// " + (form.tool.name.empty()? form.tool.id : form.tool.name) + ", as set in its form\n" + FormCommand(form) + "\n");
    }
    if(ImGui::MenuItem(ICON_LC_COPY "  Copy as script"))
    {
        ImGui::SetClipboardText(FormCommand(form).c_str());
        Message("Copied","The line of script that runs this tool",0);
    }
    return false;
}

void FHShell::DrawToolForm()
{
    // a tab of the hazard forms that is another tool: Hazard and Scenario; the form stays as it was left
    if(!m_FormSwitchTool.empty())
    {
        std::string id = m_FormSwitchTool;
        int tab = m_FormSwitchTab;
        m_FormSwitchTool.clear();
        if(OpenTool(id) && m_Form) m_Form->form_tab = tab;
    }
    if(!m_Form)
    {
        m_Drawer = Drawer::None;
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ToolForm & form = *m_Form;
    std::string title = form.tool.name.empty()? FHPrettyName(form.tool.id) : form.tool.name;
    std::string hz_model;
    if(FHAutoHazardKind(form.tool.id,&hz_model) >= 0)
    {
        // the scenario and the forecast are tabs of the same form
        title = FHHazardLabel(hz_model) + " hazard";
    }
    //a message about what is missing goes once something is changed
    if(!form.message.empty())
    {
        std::string sig = FormSignature(form);
        if(form.message_sig.empty()) form.message_sig = sig;
        else if(sig != form.message_sig) { form.message.clear(); form.message_sig.clear(); }
    }else
    {
        form.message_sig.clear();
    }
    m_DrawerHelp = form.tool.id;
    if(!BeginDrawer(title.c_str(),form.simulation? ICON_LC_WAVES : ICON_LC_ZAP))
    {
        EndDrawer();
        return;
    }
    float footer = ImGui::GetFrameHeight() * 2.0f + 40.0f * s;
    const bool has_result = FormHasResult(form);
    if(has_result && m_FormResultOpen)
    {
        footer += ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    }
    ImGui::BeginChild("##formbody",ImVec2(0,-footer),ImGuiChildFlags_None);

    // the experimental models: a badge, so it is clear that their names, settings and results may still change; the
    // dynamic models: whether they run on the GPU
    if(form.tool.category.rfind("Experimental",0) == 0)
    {
        FHUI::Badge(ICON_LC_FLASK_CONICAL " Experimental",c.warning);
        FHUI::Tooltip("An experimental model: its names, settings and results may still change. Scripts call it as Experimental::...");
        ImGui::SameLine();
    }
    {
        bool gpu = false;
        for(const ToolParam & p : form.tool.params) if(p.name == "gpu") gpu = true;
        if(gpu)
        {
            FHUI::Badge(ICON_LC_CPU " Dynamic, GPU",c.accent);
            FHUI::Tooltip("A dynamic model: it runs on the GPU when there is one (the option gpu under Solver or Run), else on the CPU");
        }else if(form.tool.category.rfind("Experimental",0) == 0) ImGui::NewLine();
    }
    //short description; the rest, the example picture of the help and the help itself when asked for (in place)
    const bool hazard = FHIsAutoHazardForm(form.tool.id);
    auto draw_about = [&]()
    {
        if(form.tool.description.empty()) return;
        std::string first = hazard? std::string() : FHFirstSentence(form.tool.description,140);
        if(!hazard)
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s",first.c_str());
            ImGui::PopTextWrapPos();
        }
        std::string pic = FHUI::DataFolder().empty()? std::string() : (std::filesystem::path(FHUI::DataFolder()) / "docs" / "images" / "examples" / (form.tool.id + ".png")).string();
        std::error_code pec;
        bool has_pic = !pic.empty() && std::filesystem::exists(pic,pec);
        if(first.size() + 2 < form.tool.description.size() || has_pic)
        {
            if(FHUI::BeginSection("##about",nullptr,has_pic? "More about this tool, with an example" : "More about this tool",nullptr,false,nullptr,1))
            {
                if(first.size() + 2 < form.tool.description.size())
                {
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextColored(c.text_secondary,"%s",form.tool.description.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImVec2 isz;
                ImTextureID tex = has_pic? FHUI::ImageFile(pic,&isz) : 0;
                if(tex != 0 && isz.x > 0.0f)
                {
                    float iw = ImGui::GetContentRegionAvail().x;
                    ImGui::Image(tex,ImVec2(iw,iw * isz.y / isz.x));
                    FHUI::Tooltip("The example of the help: the inputs and the result, on the example data");
                }
                ImGui::PushStyleColor(ImGuiCol_Text,c.accent);
                ImGui::TextUnformatted(ICON_LC_BOOK_OPEN "  The help of this tool, with its example script");
                ImGui::PopStyleColor();
                if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                if(ImGui::IsItemClicked()) OpenDoc(form.tool.id);
                FHUI::EndSection();
            }
        }
    };
    // (a hazard form: what it does is said below its tabs, the rest at the end of the form)
    if(!hazard) draw_about();
    ImGui::Spacing();

    //not possible without signing in (or without a key for the models): one short line before the form is filled in,
    //the whole story in its tooltip, the account one click away
    {
        std::string problem = FormAccessProblem(form);
        if(!problem.empty())
        {
            const bool signed_in = GetSessionManager().Current().signed_in;
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::TextColored(c.warning,"%s  %s",ICON_LC_LOCK,signed_in? "Your account can not run this yet" : "Sign in to run this");
            FHUI::Tooltip(problem.c_str());
            ImGui::SameLine(0,8.0f * s);
            if(ImGui::TextLink(signed_in? "Account" : "Sign in"))
            {
                ShowDrawer(Drawer::Account);
            }
            ImGui::PopFont();
        }
    }

    if(form.tool.id == "SimulateFullFlood")
    {
        int nt = FHSegmented("##simtab",{"Automatic","Own data"},form.form_tab);
        if(nt >= 0) form.form_tab = nt;
        ImGui::Spacing();
        // the solver: in the automatic tab with the advanced options
        if(form.form_tab == 1 || form.show_advanced || GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") == "1") DrawSolverChoice(form);
    }else if(FHIsAutoHazardForm(form.tool.id))
    {
        //as on the website: the hazard (return periods), a scenario (one event), a forecast (the weather of the coming
        //days) or a custom simulation (every option); a tab of another kind opens that tool in the form
        std::string sn;
        int kind = FHAutoHazardKind(form.tool.id,&sn);
        struct Tab { std::string label, tool; int form_tab; const char * what; };
        std::vector<Tab> tabs;
        bool has_hazard = GetToolRegistry().Find("AutoHazard" + sn) != nullptr;
        if(has_hazard) tabs.push_back({"Return period","AutoHazard" + sn,0,"How bad it gets once in so many years. The data and the model are set up for you."});
        if(GetToolRegistry().Find("AutoScenario" + sn) != nullptr) tabs.push_back({"Scenario","AutoScenario" + sn,0,"One event that you describe. The data and the model are set up for you."});
        if(GetToolRegistry().Find("AutoForecast" + sn) != nullptr) tabs.push_back({"Forecast","AutoForecast" + sn,0,"What the weather of the coming days can cause, from the ECMWF forecast."});
        if(has_hazard && (kind != 0 || form.custom_form != nullptr)) tabs.push_back({"Own data","AutoHazard" + sn,1,"Your own data, and every option of the model."});
        int cur = 0;
        for(size_t i = 0; i < tabs.size(); i++)
        {
            if(tabs[i].tool == form.tool.id && tabs[i].form_tab == (kind == 0? form.form_tab : 0)) cur = (int)(i);
        }
        int nt = tabs.size() > 1? FHSegmented("##haztab",[&tabs]{ std::vector<std::string> l; for(const Tab & t : tabs) l.push_back(t.label); return l; }(),cur) : -1;
        // what the chosen way is, below the choice
        if(tabs.size() > 1 && cur < (int)(tabs.size()))
        {
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s",fhi18n::Tr(tabs[(size_t)(cur)].what));
            ImGui::PopTextWrapPos();
            ImGui::PopFont();
        }
        if(nt >= 0 && nt != cur)
        {
            const Tab & t = tabs[(size_t)(nt)];
            if(t.tool == form.tool.id) form.form_tab = t.form_tab;
            else { m_FormSwitchTool = t.tool; m_FormSwitchTab = t.form_tab; }
        }
        ImGui::Spacing();
    }

    auto find_param = [](const ToolForm & tf, const std::string & name) -> const ToolParam *
    {
        for(const ToolParam & p : tf.tool.params)
        {
            if(p.name == name) return &p;
        }
        return nullptr;
    };
    // a parameter shown only for a value of another: "mode=a|b" or "mode!=none"
    auto visible = [&form](const ToolParam & p) -> bool
    {
        if(p.show_if.empty()) return true;
        bool neg = p.show_if.find("!=") != std::string::npos;
        size_t eq = p.show_if.find(neg? "!=" : "=");
        if(eq == std::string::npos) return true;
        std::string other = p.show_if.substr(0,eq), vals = p.show_if.substr(eq + (neg? 2 : 1));
        std::string cur;
        auto it = form.fields.find(other);
        if(it != form.fields.end()) cur = it->second.text;
        if(cur.empty())
        {
            for(const ToolParam & q : form.tool.params) if(q.name == other) cur = q.default_value;
        }
        bool match = false;
        std::stringstream ss(vals);
        std::string v;
        while(std::getline(ss,v,'|')) match = match || v == cur;
        return neg? !match : match;
    };
    //the output files (on or off, with their names) and the folder they go in: a section of their own
    auto draw_outputs = [&]()
    {
        std::vector<const ToolParam *> op;
        for(const ToolParam & p : form.tool.params)
        {
            if(p.group == "Outputs") op.push_back(&p);
        }
        if(op.empty()) return;
        if(FHUI::BeginSection("##outputs",ICON_LC_FILE_OUTPUT,"Output files and folder",nullptr,false,"Which files are written, their names, and the folder (by default a new folder for every run)"))
        {
            for(const ToolParam * p : op)
            {
                if(!visible(*p)) continue;
                DrawField(*p,form.fields[p->name]);
            }
            FHUI::EndSection();
        }
    };
    //the outputs of a hazard form: a closed, optional group. The main maps of the model are on (switches), every other
    //output of it can be switched on; the file names and the folder in a section of their own
    auto draw_hazard_outputs = [&]()
    {
        std::vector<const ToolParam *> mains, inputs, others, files;
        for(const ToolParam & p : form.tool.params)
        {
            if(p.group != "Outputs") continue;
            if(p.toggle) (p.advanced? others : (p.data_type == "input"? inputs : mains)).push_back(&p);
            else if(p.name != "extra_arguments" && p.name != "extra_outputs") files.push_back(&p);
        }
        if(mains.empty() && others.empty()) return;
        int non = 0;
        for(const ToolParam * p : mains) if(form.fields[p->name].flag) non++;
        for(const ToolParam * p : inputs) if(form.fields[p->name].flag) non++;
        for(const ToolParam * p : others) if(form.fields[p->name].flag) non++;
        std::string note = std::to_string(non) + (non == 1? " map" : " maps");
        if(!FHUI::BeginSection("##hzoutputs",ICON_LC_FILE_OUTPUT,"Outputs",note.c_str(),false,"What the model writes: water height, velocity, discharge, the river network, ... Switch any on or off; the defaults are the main maps")) return;
        float s = FHUI::Scale();
        //where the files go: the folder of the form, else a new folder for every run in the runs folder
        const ToolParam * pfold = form.tool.Param("output_folder");
        std::string fold = pfold? form.fields[pfold->name].text : std::string();
        // (with the separators of the system)
        std::string where = fhutf8::PathText((fhutf8::U8Path(fold.empty()? CLIRunRoot() : fold) / (fold.empty()? "<a new folder for every run>" : "")).make_preferred());
        while(!where.empty() && (where.back() == '/' || where.back() == '\\')) where.pop_back();
        // an output as a row: the switch, what it is, the file it becomes; a click on the row opens what it is and its
        // file name to change
        static std::map<std::string,std::set<std::string>> expanded_of;
        std::set<std::string> & expanded = expanded_of[form.tool.id];
        auto chips = [&](std::vector<const ToolParam *> & list)
        {
            for(const ToolParam * p : list)
            {
                FormField & f = form.fields[p->name];
                std::string lbl = p->label.empty()? p->name : p->label;
                for(const char * pre : {"Downloads and writes to a csv table, ","Downloads and writes to a csv table "})
                    if(lbl.rfind(pre,0) == 0) { lbl = lbl.substr(std::strlen(pre)); if(!lbl.empty()) lbl[0] = (char)(std::toupper((unsigned char)(lbl[0]))); }
                for(const char * cut : {" (return"," (-",": the"," of the static"," in the simulation"})
                {
                    size_t cp = lbl.find(cut);
                    if(cp != std::string::npos && cp > 10) lbl = lbl.substr(0,cp);
                }
                if(lbl.size() > 40) { size_t sp = lbl.rfind(' ',38); lbl = lbl.substr(0,sp == std::string::npos || sp < 20? 38 : sp) + "\xe2\x80\xa6"; }
                std::string file = f.flag? f.text : (p->file_filter.empty()? p->default_value : p->file_filter);
                if(file == "none" || file.empty()) file = p->file_filter.empty()? p->name : p->file_filter;
                bool open = expanded.count(p->name) > 0;
                ImGui::PushID(p->name.c_str());
                // an open row: its background behind the switch too, so the switch and the row read as one
                if(open)
                {
                    ImVec2 r0 = ImGui::GetCursorScreenPos();
                    ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(r0.x - 4.0f * s,r0.y - 2.0f * s),ImVec2(r0.x + ImGui::GetContentRegionAvail().x + 2.0f * s,r0.y + ImGui::GetFrameHeight() + 2.0f * s),
                                                              ImGui::ColorConvertFloat4ToU32(c.accent_soft),6.0f * s);
                }
                if(ImGui::Checkbox("##on",&f.flag))
                {
                    f.set = true;
                    if(f.flag && (f.text.empty() || f.text == "none")) f.text = file;
                }
                FHUI::Tooltip(f.flag? "Written: click to leave it out" : "Not written: click to write it too");
                ImGui::SameLine(0,6.0f * s);
                float row_w = ImGui::GetContentRegionAvail().x;
                ImVec2 rp = ImGui::GetCursorPos();
                if(ImGui::Selectable("##row",open,ImGuiSelectableFlags_AllowOverlap,ImVec2(row_w,ImGui::GetFrameHeight())))
                {
                    if(open) expanded.erase(p->name); else expanded.insert(p->name);
                    open = !open;
                }
                if(ImGui::IsItemHovered())
                {
                    FHUI::Tooltip((lbl + "\nFile: " + where + "/" + file + "\n(click: what it is, and its file name)").c_str());
                }
                float ty = rp.y + (ImGui::GetFrameHeight() - ImGui::GetTextLineHeight()) * 0.5f;
                ImGui::SetCursorPos(ImVec2(rp.x + 2.0f * s,ty));
                // the name shortened to the room left of the file name; both in full in the tooltip
                float fw = ImGui::CalcTextSize(file.c_str()).x;
                float room = row_w - std::min(fw,row_w * 0.45f) - 18.0f * s;
                std::string shown = lbl;
                while(shown.size() > 4 && ImGui::CalcTextSize(shown.c_str()).x > room)
                {
                    shown.pop_back();
                    while(!shown.empty() && ((unsigned char)(shown.back()) & 0xC0) == 0x80) shown.pop_back();
                }
                if(shown != lbl) shown += "\xe2\x80\xa6";
                ImGui::TextColored(f.flag? c.text : c.text_secondary,"%s",shown.c_str());
                // the file name shortened from the start when it is long: its end says what it is
                if(fw > row_w * 0.45f)
                {
                    std::string fs = file;
                    while(fs.size() > 6 && ImGui::CalcTextSize(("\xe2\x80\xa6" + fs).c_str()).x > row_w * 0.45f) fs.erase(0,1);
                    file = "\xe2\x80\xa6" + fs;
                    fw = ImGui::CalcTextSize(file.c_str()).x;
                }
                ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f * s,rp.x + row_w - fw - 4.0f * s));
                ImGui::SetCursorPosY(ty);
                ImGui::TextColored(c.text_disabled,"%s",file.c_str());
                ImGui::SetCursorPos(ImVec2(rp.x - ImGui::GetFrameHeight() - 6.0f * s,rp.y + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y));
                ImGui::Dummy(ImVec2(0,0));
                if(open)
                {
                    // what it is, its file name, where it goes
                    ImGui::Indent(ImGui::GetFrameHeight() + 6.0f * s);
                    // the description: "<title> (-<option>: <what it is>)" or "<title> (-<option>; ...)"
                    std::string desc = p->description, opt, what;
                    size_t dp = desc.rfind(" (-");
                    if(dp != std::string::npos)
                    {
                        size_t e = desc.find_first_of(":;)",dp + 3);
                        opt = desc.substr(dp + 2,(e == std::string::npos? desc.size() : e) - dp - 2);
                        if(e != std::string::npos && desc[e] == ':')
                        {
                            what = desc.substr(e + 2);
                            if(!what.empty() && what.back() == ')') what.pop_back();
                        }
                    }else what = desc;
                    if(!what.empty())
                    {
                        what[0] = (char)(std::toupper((unsigned char)(what[0])));
                        ImGui::PushTextWrapPos(0);
                        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
                        ImGui::TextColored(c.text_secondary,"%s",what.c_str());
                        ImGui::PopFont();
                        ImGui::PopTextWrapPos();
                    }
                    ImGui::SetNextItemWidth(-1);
                    char buf[512];
                    std::snprintf(buf,sizeof(buf),"%s",file.c_str());
                    if(ImGui::InputText("##file",buf,sizeof(buf)))
                    {
                        f.text = buf;
                        f.flag = !f.text.empty() && f.text != "none";
                        f.set = true;
                    }
                    FHUI::Tooltip("The file name (in the folder of the run), or a full path");
                    ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextColored(c.text_disabled,"Saved in %s",where.c_str());
                    if(!opt.empty()) ImGui::TextColored(c.text_disabled,"Command line option: %s",opt.c_str());
                    ImGui::PopTextWrapPos();
                    ImGui::PopFont();
                    ImGui::Unindent(ImGui::GetFrameHeight() + 6.0f * s);
                    ImGui::Spacing();
                }
                ImGui::PopID();
            }
        };
        // the folder, first: where all of it goes
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"%s  %s",ICON_LC_FOLDER,fold.empty()? "A new folder for every run, in" : "Saved in");
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_disabled,"%s",fold.empty()? CLIRunRoot().c_str() : fold.c_str());
        ImGui::PopTextWrapPos();
        ImGui::PopFont();
        ImGui::Spacing();
        ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
        ImGui::TextColored(c.text_secondary,"%s","Results");
        ImGui::PopFont();
        chips(mains);
        if(!inputs.empty())
        {
            ImGui::Spacing();
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            ImGui::TextColored(c.text_secondary,"The inputs it prepared");
            ImGui::PopFont();
            FHUI::Tooltip("The data the model downloaded and set up for the area, to check or use again");
            chips(inputs);
        }
        if(!others.empty())
        {
            ImGui::Spacing();
            int oon = 0;
            for(const ToolParam * p : others) if(form.fields[p->name].flag) oon++;
            std::string ol = "More outputs of the model (" + std::to_string(others.size()) + ")";
            std::string on = oon > 0? std::to_string(oon) + " on" : std::string();
            if(FHUI::BeginSection("##moreouts",nullptr,ol.c_str(),on.c_str(),oon > 0,nullptr,1))
            {
                chips(others);
                FHUI::EndSection();
            }
        }
        if(FHUI::BeginSection("##outfiles",nullptr,"Folder and other options",nullptr,false,nullptr,1))
        {
            for(const ToolParam * p : files) if(visible(*p)) { DrawField(*p,form.fields[p->name]); }
            if(const ToolParam * ea = form.tool.Param("extra_arguments")) DrawField(*ea,form.fields[ea->name]);
            FHUI::EndSection();
        }
        FHUI::EndSection();
    };
    //the detailed setup of a flood model (groups Setup/...): a closed section, the automatic setup by default
    auto draw_setup = [&]()
    {
        std::vector<const ToolParam *> sp;
        for(const ToolParam & p : form.tool.params)
        {
            if(p.group.rfind("Setup/",0) == 0) sp.push_back(&p);
        }
        if(sp.empty()) return;
        if(FHUI::BeginSection("##setup",ICON_LC_SLIDERS_HORIZONTAL,"Model setup: elevation, land use, rainfall, boundaries, ...",nullptr,false,"By default the automatic setup of FastFlood; change a part here"))
        {
            std::string group;
            for(const ToolParam * p : sp)
            {
                if(!visible(*p)) continue;
                if(p->group != group)
                {
                    group = p->group;
                    FHUI::SectionHeader(group.substr(6).c_str());
                }
                DrawField(*p,form.fields[p->name]);
            }
            FHUI::EndSection();
        }
        FHUI::SectionListEnd();
    };

    if(form.tool.id == "SimulateFullFlood" && form.form_tab == 0)
    {
        //Automatic dynamic simulation: FastFlood automatic data pipeline (area, processes, resolution/detail, return period, climate scenario, simulation time)
        static const std::vector<std::string> auto_main = {"area","processes","detail","return_period","climate_scenario","climate_year","climate_quantile","simulation_time","barriers","no_refine"};
        //the processes as switches (they are combined into the processes of the model, at least one stays on)
        auto draw_processes = [&]()
        {
            FormField & f = form.fields["processes"];
            FHFieldLabel("Processes","The floods to simulate; several can be on at once",false);
            if(FHProcessChips(f.text)) f.set = true;
            f.set = true;
            ImGui::Spacing();
        };
        //climate: today or a future climate, then the scenario, period and how strong the change of the climate models
        auto draw_climate = [&]()
        {
            FormField & fs = form.fields["climate_scenario"];
            FormField & fy = form.fields["climate_year"];
            FormField & fq = form.fields["climate_quantile"];
            bool future = !fs.text.empty() && fs.text != "none";
            FHFieldLabel("Climate","Today's climate, or a future climate (CMIP6 scenarios: the rainfall and sea level change for it)",false);
            int sel = FHSegmented("##climtoday",{ICON_LC_SUN "  Today",ICON_LC_THERMOMETER_SUN "  Future"},future? 1 : 0);
            if(sel == 0 && future) { fs.text = "none"; fs.set = true; future = false; }
            if(sel == 1 && !future) { fs.text = "ssp245"; fs.set = true; future = true; }
            if(future)
            {
                struct Opt { const char * key; const char * label; };
                static const Opt scen[] = {{"ssp124","Low emissions (SSP1-2.6)"},{"ssp245","Middle (SSP2-4.5)"},{"ssp460","High (SSP4-6.0)"},{"ssp585","Very high (SSP5-8.5)"}};
                static const Opt quant[] = {{"15","Mild"},{"50","Median"},{"85","Strong"}};
                float w = ImGui::GetContentRegionAvail().x;
                ImGui::SetNextItemWidth(w);
                std::string cur_label = fs.text;
                for(const Opt & o : scen) if(fs.text == o.key) cur_label = o.label;
                if(ImGui::BeginCombo("##climscen",cur_label.c_str()))
                {
                    for(const Opt & o : scen)
                    {
                        if(ImGui::Selectable(o.label,fs.text == o.key)) { fs.text = o.key; fs.set = true; }
                    }
                    ImGui::EndCombo();
                }
                FHUI::Tooltip("The emission scenario of the climate models");
                std::string y = fy.text.empty()? std::string("2050") : fy.text;
                int yi = FHSegmented("##climyear",{"2030","2050","2080","2100"},y == "2030"? 0 : y == "2080"? 2 : y == "2100"? 3 : 1,w);
                if(yi >= 0) { static const char * ys[] = {"2030","2050","2080","2100"}; fy.text = ys[yi]; fy.set = true; }
                std::string q = fq.text.empty()? std::string("50") : fq.text;
                int qi = FHSegmented("##climq",{"Mild change","Median","Strong change"},q == "15"? 0 : q == "85"? 2 : 1,w);
                if(qi >= 0) { fq.text = quant[qi].key; fq.set = true; }
                FHUI::Tooltip("How strong the change is: the 15th, 50th or 85th percentile of the climate models");
            }
            ImGui::Spacing();
        };
        //as the website: the area, the return period and how long to simulate; the rest with the advanced options
        std::set<std::string> drawn;
        DrawHazardEssentials(form,drawn);
        if(const ToolParam * p = find_param(form,"simulation_time"))
        {
            DrawField(*p,form.fields[p->name]);
            drawn.insert(p->name);
            ImGui::Spacing();
        }
        bool adv = DrawAdvancedToggle(form,"The solver, the processes, the climate, the level of detail, barriers, the setup of the model (elevation, land use, rainfall, ...), the options of the simulation and the output files. The defaults suit most uses.");
        if(adv)
        {
        ImGui::Spacing();
        for(const std::string & pn : auto_main)
        {
            if(drawn.count(pn)) continue;
            if(pn == "processes") { draw_processes(); continue; }
            if(pn == "climate_scenario") { draw_climate(); continue; }
            if(pn == "climate_year" || pn == "climate_quantile") continue;
            if(const ToolParam * p = find_param(form,pn))
            {
                DrawField(*p,form.fields[p->name]);
                ImGui::Spacing();
            }
        }
        draw_setup();
        //the options of the simulation itself (timestep, rainfall duration, solver), as in the custom tab
        {
            std::vector<const ToolParam *> more;
            for(const ToolParam & p : form.tool.params)
            {
                if(p.group != "Simulation" && p.name != "rain_duration" && p.name != "initial_depth" && p.name != "barrier_height") continue;
                if(p.name == "gpu" || p.name == "gpu_subgrid" || p.name == "gpu_adaptive") continue;   // the solver choice at the top
                if(std::find(auto_main.begin(),auto_main.end(),p.name) != auto_main.end()) continue;
                more.push_back(&p);
            }
            if(!more.empty())
            {
                std::string label = "Simulation options (" + std::to_string(more.size()) + ")";
                if(FHUI::BeginSection("##simopts",ICON_LC_SLIDERS_HORIZONTAL,label.c_str(),nullptr,false))
                {
                    for(const ToolParam * p : more)
                    {
                        DrawField(*p,form.fields[p->name]);
                    }
                    FHUI::EndSection();
                }
            }
        }
        draw_outputs();
        }
    }else if(form.tool.id == "SimulateFullFlood" && form.form_tab == 1)
    {
        //Custom dynamic simulation: either draw an area or load an existing DEM, plus custom rainfall, duration, bcond, and more options
        static const std::vector<std::string> custom_main = {"area","dem","resolution","rain_intensity","rain_duration","simulation_time","bcond","barriers"};
        for(const std::string & pn : custom_main)
        {
            if(const ToolParam * p = find_param(form,pn))
            {
                DrawField(*p,form.fields[p->name]);
                ImGui::Spacing();
            }
        }
        std::vector<const ToolParam *> more;
        for(const ToolParam & p : form.tool.params)
        {
            if(p.name == "data" || p.name == "processes" || p.name == "detail" || p.name == "return_period" || p.name == "climate_scenario" || p.name == "climate_year") continue;
            if(p.name == "gpu" || p.name == "gpu_subgrid" || p.name == "gpu_adaptive") continue;   // the solver choice at the top
            if(p.group.rfind("Setup/",0) == 0) continue;   // the automatic setup only
            if(std::find(custom_main.begin(),custom_main.end(),p.name) != custom_main.end()) continue;
            more.push_back(&p);
        }
        if(!more.empty())
        {
            std::string label = "More options (" + std::to_string(more.size()) + ")";
            bool open = FHUI::BeginSection("##simmore",ICON_LC_SLIDERS_HORIZONTAL,label.c_str(),nullptr,form.show_advanced);
            form.show_advanced = open;
            if(open)
            {
                for(const ToolParam * p : more)
                {
                    DrawField(*p,form.fields[p->name]);
                }
                FHUI::EndSection();
            }
            FHUI::SectionListEnd();
        }
    }else if(form.form_tab == 1 && form.custom_form != nullptr)
    {
        //the custom simulation: elevation model, rainfall, discharge, outputs and any option by searching
        DrawCustomSimulation(form);
    }else
    {
    //three depths: the essentials (the area and the required values), More options (in their groups, closed, each
    //with what was changed in it) and Expert options (the advanced ones; open when the user opened them before). An
    //advanced option that was used in an earlier run of the tool is with the other options (it matters to this user).
    //the automatic hazard forms (as the website): the area, the return period and the one or two choices that make the
    //scenario; the detail and every other option behind "More options" (remembered)
    bool hazard_form = FHIsAutoHazardForm(form.tool.id);
    bool advanced_open = true;
    std::set<std::string> drawn;
    if(hazard_form)
    {
        DrawHazardEssentials(form,drawn);
        advanced_open = DrawAdvancedToggle(form,"The level of detail, the processes, the setup of the model (elevation, land use, rainfall, ...), the output files, any option of the model and large areas in tiles. The defaults suit most uses.");
        if(advanced_open)
        {
            ImGui::Spacing();
            DrawHazardDetail(form,drawn);
        }
    }
    std::vector<std::string> used = FHSettingList("FormUsed:" + form.tool.id);
    auto was_used = [&used](const ToolParam & p){ return std::find(used.begin(),used.end(),p.name) != used.end(); };
    std::vector<const ToolParam *> basic, more, expert;
    // a tool whose input is a file or a list of values, with either one optional: those are its inputs, not options
    bool file_input = false;
    for(const ToolParam & p : form.tool.params) if(p.type == ParamType::File && !p.advanced) file_input = true;
    int optional_data_shown = 0;
    bool has_required_data = false;
    for(const ToolParam & p : form.tool.params) if(p.type == ParamType::Data && !p.optional) has_required_data = true;
    auto is_input = [file_input](const ToolParam & p)
    {
        if(p.advanced) return false;
        if(p.type == ParamType::File) return true;
        static const char * names[] = {"values","value","input","data","series","text","list"};
        if(file_input && p.type == ParamType::Text && p.default_value.empty()) for(const char * n : names) if(p.name == n) return true;
        return false;
    };
    for(const ToolParam & p : form.tool.params)
    {
        if(p.group.rfind("Setup/",0) == 0) continue;   // their own section
        if(p.group == "Outputs" && FHIsAutoHazardForm(form.tool.id)) continue;   // their own section
        if(drawn.count(p.name)) continue;              // the essentials and the detail of the hazard forms
        if(!visible(p)) continue;
        // the essentials: the area, the required inputs (data without which the tool can not run), the input files and
        // lists, the parameters marked Main, and a value that has no default; an optional dataset only when the tool
        // has no required one (then it is the input). Everything with a default is an option: the defaults suit most
        // uses, so the form shows the few things that must be chosen
        bool required_value = !p.optional && p.default_value.empty() && p.type != ParamType::Bool && p.type != ParamType::Data;
        // a text without a default that does not say it may be empty, such as the bands, an expression or a list of
        // maps, is what the tool works on
        bool needed_text = p.type == ParamType::Text && p.default_value.empty() && p.description.find("empty") == std::string::npos && p.description.find("optional") == std::string::npos;
        // without a required dataset, the first two optional datasets are the inputs: dem or ldd, red and nir, ...
        bool first_inputs = p.type == ParamType::Data && p.optional && !has_required_data && optional_data_shown < 2;
        // a group "Main/Source": shown with the essentials, under the title Source
        bool is_basic = p.type == ParamType::Region || p.group == "Main" || p.group.rfind("Main/",0) == 0 || is_input(p) || (!p.advanced && p.type == ParamType::Data && !p.optional) || (!p.advanced && first_inputs) ||
                        (!p.advanced && required_value) || (!p.advanced && needed_text);
        if(is_basic && p.type == ParamType::Data && p.optional) optional_data_shown++;
        if(is_basic) basic.push_back(&p);
        else if(p.advanced && !was_used(p)) expert.push_back(&p);
        else more.push_back(&p);
    }
    //a region first, then the required data (the input at the top), then the rest in the order of the tool
    auto rank = [](const ToolParam * p) { return p->type == ParamType::Region? 0 : (p->type == ParamType::Data && !p->optional? 1 : 2); };
    std::stable_sort(basic.begin(),basic.end(),[&rank](const ToolParam * a, const ToolParam * b){ return rank(a) < rank(b); });
    if(hazard_form && !advanced_open)
    {
        // the hazard forms: the other options only with the advanced options
        basic.clear();
        more.clear();
        expert.clear();
    }
    std::string basic_group;
    for(const ToolParam * p : basic)
    {
        if(p->group.rfind("Main/",0) == 0 && p->group != basic_group) FHUI::SectionHeader(p->group.substr(5).c_str());
        basic_group = p->group;
        DrawField(*p,form.fields[p->name]);
    }
    // an option changed from its default
    auto changed = [&form](const ToolParam * p) -> bool
    {
        auto it = form.fields.find(p->name);
        if(it == form.fields.end() || !it->second.set) return false;
        const FormField & f = it->second;
        if(p->type == ParamType::Bool) return (f.flag? "true" : "false") != p->default_value;
        return !f.text.empty() && f.text != p->default_value;
    };
    //the options of a depth in their groups; a group is a closed section with the number of options and the changed
    //ones in its title, so a long list reads as a few lines
    auto draw_depth = [&](std::vector<const ToolParam *> & list, const char * title, const char * icon, const char * setting, const char * tip)
    {
        if(list.empty()) return;
        int nchanged = 0;
        for(const ToolParam * p : list) if(changed(p)) nchanged++;
        std::string label = fhi18n::Text(title) + " (" + std::to_string(list.size()) + ")";
        std::string note = nchanged > 0? std::to_string(nchanged) + " " + fhi18n::Tr("changed") : std::string();
        bool remembered = GeneralSettingsManager::getInstance().getSetting<std::string>(setting,"0") == "1";
        bool open = FHUI::BeginSection((std::string("##depth") + title).c_str(),icon,label.c_str(),note.c_str(),remembered || form.show_advanced,tip);
        // whether the user keeps this depth open: remembered for every tool
        if(open != remembered) GeneralSettingsManager::getInstance().setSetting<std::string>(setting,open? "1" : "0");
        if(!open) return;
        if(list.size() > 8)
        {
            FHUI::SearchField((std::string("##optfilter") + title).c_str(),form.filter,"Find an option");
            ImGui::Spacing();
        }
        // the options without a group first, then every group in the order of the tool
        std::vector<std::string> groups;
        for(const ToolParam * p : list) if(std::find(groups.begin(),groups.end(),p->group) == groups.end()) groups.push_back(p->group);
        std::stable_sort(groups.begin(),groups.end(),[](const std::string & a, const std::string & b){ return a.empty() && !b.empty(); });
        bool filtering = !form.filter.empty();
        for(const std::string & g : groups)
        {
            std::vector<const ToolParam *> in;
            int gchanged = 0;
            for(const ToolParam * p : list)
            {
                if(p->group != g) continue;
                if(filtering && !FHMatches(p->name + " " + p->label + " " + p->description,form.filter)) continue;
                in.push_back(p);
                if(changed(p)) gchanged++;
            }
            if(in.empty()) continue;
            bool gopen = true;
            bool sub = !g.empty() && groups.size() > 1;
            if(sub)
            {
                std::string gl = fhi18n::Text(g.c_str()) + " (" + std::to_string(in.size()) + ")";
                std::string gn = gchanged > 0? std::to_string(gchanged) + " " + fhi18n::Tr("changed") : std::string();
                gopen = FHUI::BeginSection((std::string("##grp") + title + g).c_str(),nullptr,gl.c_str(),gn.c_str(),gchanged > 0,nullptr,1,filtering);
            }else if(!g.empty())
            {
                FHUI::SectionHeader(g.c_str());
            }
            if(!gopen) continue;
            for(const ToolParam * p : in) { DrawField(*p,form.fields[p->name]); }
            if(sub) FHUI::EndSection();
        }
        FHUI::EndSection();
    };
    //the hazard forms: the extra options in the categories users look for (climate, calibration, own data, the
    //forecast, river discharge, the ocean, and the rest), each a closed section with the number changed in its title;
    //the options of the model itself (its command line) are in the categories too, and any other one can be added
    auto changed_in = [](const ToolForm & tf, const ToolParam * p) -> bool
    {
        auto it = tf.fields.find(p->name);
        if(it == tf.fields.end() || !it->second.set) return false;
        const FormField & f = it->second;
        if(p->type == ParamType::Bool) return (f.flag? "true" : "false") != p->default_value;
        return !f.text.empty() && f.text != p->default_value;
    };
    auto draw_categories = [&](bool all)
    {
        int kind = FHAutoHazardKind(form.tool.id);
        std::set<std::string> shown = drawn;
        for(const ToolParam * p : basic) shown.insert(p->name);
        std::vector<const ToolParam *> own[FHCatCount], opt[FHCatCount];
        for(const ToolParam & p : form.tool.params)
        {
            if(shown.count(p.name) > 0 || !visible(p)) continue;
            int k = FHHazardParamCategory(p);
            if(k >= 0) own[k].push_back(&p);
        }
        std::set<std::string> in_cats = {"autohazard","autoscenario","autoforecast","extra_arguments","load_outputs"};
        ToolForm * cf = form.custom_form.get();
        if(cf != nullptr)
        {
            for(const ToolParam & p : cf->tool.params)
            {
                if(form.tool.Param(p.name) != nullptr) { in_cats.insert(p.name); continue; }   // the form has it
                int k = FHHazardOptionCategory(p);
                if(k < 0) { in_cats.insert(p.name); continue; }
                if(k == FHCatMore) continue;                                                     // found by searching
                if(k == FHCatClimate && p.name == "climate" && !own[FHCatClimate].empty()) { in_cats.insert(p.name); continue; }
                opt[k].push_back(&p);
                in_cats.insert(p.name);
            }
        }
        std::string rp = form.fields.count("return_period") > 0? form.fields["return_period"].text : std::string();
        //an option of the model: drawn from the full form, and passed to the run while it differs from its default
        auto draw_option = [&](const ToolParam * q)
        {
            FormField & f = cf->fields[q->name];
            if(q->name == "climate") FHClimateOption(*q,f.text,f.set,rp);
            else DrawField(*q,f);
            bool ch = changed_in(*cf,q);
            auto it = std::find(form.added.begin(),form.added.end(),q->name);
            if(ch && it == form.added.end()) form.added.push_back(q->name);
            if(!ch && it != form.added.end()) form.added.erase(it);
        };
        auto draw_cat = [&](int k, const char * icon, const char * title, const char * tip, bool open_default, bool extra_more)
        {
            std::vector<const ToolParam *> & a = own[k];
            std::vector<const ToolParam *> & b = opt[k];
            if(a.empty() && b.empty() && !extra_more) return;
            int nch = 0, bch = 0;
            for(const ToolParam * p : a) if(changed_in(form,p)) nch++;
            for(const ToolParam * p : b) if(changed_in(*cf,p)) bch++;
            int extra_added = 0;
            if(extra_more) for(const std::string & n : form.added) if(in_cats.count(n) == 0) extra_added++;
            nch += bch + extra_added;
            std::string note = nch > 0? std::to_string(nch) + " " + fhi18n::Tr("changed") : std::string();
            if(!FHUI::BeginSection((std::string("##hzcat") + title).c_str(),icon,title,note.c_str(),open_default || nch > 0,tip)) return;
            ImGui::PushID(title);
            // the form's own options, under the name of their setup group when there are several groups
            std::set<std::string> groups;
            for(const ToolParam * p : a) groups.insert(p->group);
            std::string group;
            for(const ToolParam * p : a)
            {
                if(groups.size() > 1 && p->group != group)
                {
                    group = p->group;
                    std::string g = group.rfind("Setup/",0) == 0? group.substr(6) : group;
                    if(!g.empty()) FHUI::SectionHeader(g.c_str());
                }
                DrawField(*p,form.fields[p->name]);
            }
            // the options of the model: in a closed section of their own below the form's own options
            if(!b.empty())
            {
                bool nested = !a.empty();
                bool bopen = true;
                if(nested)
                {
                    // the options of the model itself in this category, below the ones of the form
                    std::string bl = "Options of the model (" + std::to_string(b.size()) + ")";
                    std::string bn = bch > 0? std::to_string(bch) + " changed" : std::string();
                    bopen = FHUI::BeginSection("##catopt",ICON_LC_SETTINGS_2,bl.c_str(),bn.c_str(),bch > 0,"More options of the model for this part: they override the automatic setup",1);
                }
                if(bopen)
                {
                    if(b.size() > 8)
                    {
                        FHUI::SearchField("##catfilter",form.filter,"Find an option");
                        ImGui::Spacing();
                    }
                    for(const ToolParam * q : b)
                    {
                        if(!form.filter.empty() && b.size() > 8 && !FHMatches(q->name + " " + q->label + " " + q->description,form.filter)) continue;
                        draw_option(q);
                    }
                    if(nested) FHUI::EndSection();
                }
            }
            // the rest: any other option of the model, by searching
            if(extra_more && cf != nullptr)
            {
                ImGui::Spacing();
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(c.text_secondary,"Any other option of the model: search by name or what it does. It overrides the automatic setup.");
                ImGui::PopTextWrapPos();
                DrawOptionSearch(form,*cf,in_cats,"Add an option of the model");
            }
            ImGui::PopID();
            FHUI::EndSection();
        };
        if(kind == 2)
        {
            draw_cat(FHCatForecast,ICON_LC_CALENDAR_CLOCK,"Forecast date and details","The forecast run, the start and the hours of the forecast, exactly",false,false);
        }
        if(!all) return;
        // the groups users look for, all closed and optional: the automatic setup is used for what is not changed
        draw_cat(FHCatLandUse,ICON_LC_TREES,"Land use and soils","The land use, the roughness of the surface, the infiltration and the soils: downloaded, or your own maps and values",false,false);
        draw_cat(FHCatHydrology,ICON_LC_CLOUD_RAIN,"Hydrology","The rainfall (design storm, duration, shape, your own rain), snowmelt, soil moisture and runoff",false,false);
        draw_cat(FHCatRivers,ICON_LC_WAVES,"Rivers and drainage","The rivers flowing into the area, the channels and their bathymetry, dams, culverts, storm drains and flood protection",false,false);
        draw_cat(FHCatOcean,ICON_LC_ANCHOR,"Ocean","The sea: storm surge, tides, waves and sea level rise",false,false);
        draw_cat(FHCatCalibration,ICON_LC_GAUGE,"Calibration","Multipliers of the roughness, the infiltration, the rain and the channels, and calibration with observations",false,false);
        draw_cat(FHCatClimate,ICON_LC_THERMOMETER_SUN,"Climate","Today's climate or a future one (CMIP6 scenarios): how the events change",false,false);
        draw_cat(FHCatElevation,ICON_LC_MOUNTAIN,"Elevation and terrain","The elevation model (downloaded or your own), its filters and corrections, barriers and the edges of the area",false,false);
        // the forecast details: on the Forecast tab only, which sets them up
        draw_cat(FHCatDynamic,ICON_LC_ACTIVITY,"Dynamic mode","The dynamic solver instead of the fast one, its time step, its grid and the GPU",false,false);
        draw_cat(FHCatMore,ICON_LC_SLIDERS_HORIZONTAL,"Other advanced","Other settings of the setup",false,false);
        FHUI::SectionListEnd();
        // then every other option of the model, by searching: it overrides the automatic setup
        if(cf != nullptr)
        {
            ImGui::Spacing();
            ImGui::Spacing();
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"Any other option of the model: search by name or what it does. It overrides the automatic setup.");
            ImGui::PopTextWrapPos();
            DrawOptionSearch(form,*cf,in_cats,"Search all options of the model");
        }
    };
    if(hazard_form)
    {
        bool forecast_form = FHAutoHazardKind(form.tool.id) == 2;
        if(advanced_open) draw_hazard_outputs();
        if(advanced_open || forecast_form) draw_categories(advanced_open);
    }else
    {
        draw_depth(more,"More options",ICON_LC_SLIDERS_HORIZONTAL,"FormMoreOpen","The other options of the tool, in their groups");
        draw_depth(expert,"Expert options",ICON_LC_SETTINGS_2,"FormExpertOpen","The advanced options: the defaults suit most uses. An option you change here moves to More options for this tool.");
        if(!more.empty() || !expert.empty()) FHUI::SectionListEnd();
        if(advanced_open) draw_setup();
    }
    }

    //the automatic hazard: any option of the model can be added to override its setup
    bool hide_more = FHIsAutoHazardForm(form.tool.id) && form.form_tab == 0 && GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") != "1" && !form.show_advanced;
    if(form.form_tab == 0 && form.custom_form != nullptr && !form.simulation && !hide_more && !FHIsAutoHazardForm(form.tool.id))
    {
        ImGui::Spacing();
        FHUI::SectionHeader("Custom options");
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"Add any option of the model by searching for it: it overrides the automatic setup.");
        ImGui::PopTextWrapPos();
        static const std::set<std::string> excl = {"autohazard","autoscenario","extra_arguments","load_outputs"};
        DrawOptionSearch(form,*form.custom_form,excl,"Add an option: search by name or what it does");
    }

    //large areas: the tool runs on overlapping tiles and the results are blended into one map per output
    ToolForm & tile_form = (form.form_tab == 1 && form.custom_form)? *form.custom_form : form;
    FHTileKind tile_kind = FHToolTileKind(tile_form.tool);
    if(tile_kind != FHTileKind::None && !hide_more)
    {
        bool topen = FHUI::BeginSection("##tiles",ICON_LC_GRID_3X3,"Large areas (tiles)",form.tile_mode > 0? "on" : nullptr,form.tile_mode > 0);
        if(topen)
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"%s",tile_kind == FHTileKind::Area? (tile_form.simulation? "Runs the simulation on overlapping tiles of the area, each to the end (without the live view), and blends the tiles into one map per output (cloud optimized geotiffs)." : "Runs the model on overlapping tiles of the area and blends the tiles into one map per output (cloud optimized geotiffs).") : "Runs the tool on overlapping tiles of the input maps and blends the tiles into one map per output (cloud optimized geotiffs).");
            ImGui::PopTextWrapPos();
            const char * modes[] = {"No tiles","One grid of tiles","Grids A and B (staggered)"};
            ImGui::SetNextItemWidth(-1);
            ImGui::Combo("##tilemode",&form.tile_mode,modes,3);
            if(form.tile_mode > 0)
            {
                float lw = 90.0f * s;
                auto label = [&](const char * t)
                {
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(c.text_secondary,"%s",t);
                    ImGui::SameLine(lw);
                    ImGui::SetNextItemWidth(-1);
                };
                label("Tile size");
                ImGui::SliderFloat("##tilekm",&form.tile_km,1.0f,100.0f,"%.0f km",ImGuiSliderFlags_Logarithmic);
                label("Overlap");
                ImGui::SliderFloat("##tileov",&form.tile_overlap,2.0f,40.0f,"%.0f %%");
                const char * blends[] = {"Smooth","Linear","None (nearest tile)"};
                label("Blending");
                ImGui::Combo("##tileblend",&form.tile_blend,blends,3);
                if(form.tile_mode == 2)
                {
                    const char * combines[] = {"Maximum of A and B","Mean of A and B"};
                    label("Grids");
                    ImGui::Combo("##tilecomb",&form.tile_combine,combines,2);
                }
                if(form.tool.origin == "Hazard model")
                {
                    label("Parallel");
                    ImGui::SliderInt("##tilepar",&form.tile_parallel,1,16,"%d at once");
                }
                label("Folder");
                ImGui::InputTextWithHint("##tilefolder","a new folder in the runs folder",&form.tile_folder);
                //the number of tiles for the area of the form
                if(tile_kind == FHTileKind::Area)
                {
                    for(const ToolParam & p : form.tool.params)
                    {
                        auto it = form.fields.find(p.name);
                        if(p.type == ParamType::Region && it != form.fields.end() && it->second.has_region)
                        {
                            const BoundingBox & b = it->second.region;
                            double x0, y0, x1, y1;
                            FHLonLatToMercator(b.GetMinX(),b.GetMinY(),x0,y0);
                            FHLonLatToMercator(b.GetMaxX(),b.GetMaxY(),x1,y1);
                            double lat = 0.5 * (b.GetMinY() + b.GetMaxY());
                            double size = form.tile_km * 1000.0/std::max(0.05,std::cos(lat * 3.14159265358979/180.0));
                            size_t n = FHMakeTiles(x0,y0,x1,y1,size,size,FormTiling(form)).size();
                            ImGui::TextColored(c.text_disabled,"%zu tiles for this area",n);
                            break;
                        }
                    }
                }
            }
            FHUI::EndSection();
        }
        FHUI::SectionListEnd();
    }
    if(hazard)
    {
        ImGui::Spacing();
        draw_about();
    }
    ImGui::EndChild();

    //footer: the file of the result and the map, the state of the last run of this tool and the run button
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImVec2 fp = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(ImGui::GetWindowPos().x,fp.y),ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(),fp.y),ImGui::ColorConvertFloat4ToU32(c.border));
    ImGui::Dummy(ImVec2(1,6.0f * s));
    if(has_result) DrawFormResult(form,m_FormResultOpen);
    std::shared_ptr<ToolRun> last;
    if(!form.simulation)
    {
        for(const auto & r : GetToolRunManager().Runs())
        {
            bool mine = r->tool_id == form.tool.id || (r->tool_id == "TiledRun" && r->ctx && r->ctx->args.GetText("tool","") == form.tool.id);
            if(mine && (!last || r->id > last->id))
            {
                last = r;
            }
        }
    }
    bool running = last && last->State() == ToolRunState::Running;
    if(!form.message.empty())
    {
        ImGui::PushTextWrapPos(ImGui::GetWindowContentRegionMax().x - 8.0f * s);
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,form.message.c_str());
        ImGui::PopTextWrapPos();
    }else if(running)
    {
        std::string st = last->ctx->Status();
        float pr = (float)(last->ctx->progress.load());
        FHUI::Spinner(ImGui::GetFontSize() * 0.4f);
        ImGui::SameLine();
        ImGui::TextColored(c.text_secondary,"%s  %s",st.empty()? "Running" : st.c_str(),FHTimeText(last->Elapsed()).c_str());
        if(pr > 0.0f)
        {
            ImGui::SameLine(ImGui::GetWindowWidth() - 60.0f * s);
            ImGui::TextColored(c.accent,"%.0f%%",pr * 100.0f);
        }
    }else if(last && last->State() == ToolRunState::Done)
    {
        ImGui::TextColored(c.success,"%s  Last run finished in %s",ICON_LC_CIRCLE_CHECK,FHTimeText(last->Elapsed()).c_str());
    }else if(last && last->State() == ToolRunState::Failed)
    {
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,FHFirstSentence(last->ctx->error,50).c_str());
        if(ImGui::IsItemHovered())
        {
            FHUI::ShowTooltip(last->ctx->error + "\n(click: the details of the run)");
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        if(ImGui::IsItemClicked())
        {
            m_SelectedRun = last->id;
            ShowDrawer(Drawer::Runs);
        }
    }else
    {
        //what will run: the options changed from the defaults, and the line of script (the way into scripting)
        int nchanged = 0;
        for(const ToolParam & p : form.tool.params)
        {
            auto it = form.fields.find(p.name);
            if(it == form.fields.end() || !it->second.set || p.type == ParamType::Region || p.type == ParamType::Data) continue;
            if(p.type == ParamType::Bool? (it->second.flag? "true" : "false") != p.default_value : (!it->second.text.empty() && it->second.text != p.default_value)) nchanged++;
        }
        // a hazard form: how many maps it writes, named in the tooltip, so it is clear the run gives more than one map
        std::string maps;
        int nmaps = 0;
        if(FHIsAutoHazardForm(form.tool.id))
        {
            for(const ToolParam & p : form.tool.params)
            {
                if(p.group != "Outputs" || !p.toggle) continue;
                auto it = form.fields.find(p.name);
                if(it == form.fields.end() || !it->second.flag) continue;
                nmaps++;
                maps += "\n  " + (p.label.empty()? p.name : p.label);
            }
        }
        const std::string missing = MissingInput(form);
        std::string changed = nchanged > 0? "  \xc2\xb7  " + std::to_string(nchanged) + " " + fhi18n::Tr("changed") : std::string();
        if(!missing.empty())
        {
            // what is still to do, before Run says it
            ImGui::TextColored(c.text_secondary,"%s  %s",ICON_LC_CIRCLE,fhi18n::Tr(missing.c_str()));
        }else if(!has_result)
        {
            ImGui::TextColored(c.text_secondary,"%s  %s%s",ICON_LC_CIRCLE_CHECK,fhi18n::Tr("Ready to run"),changed.c_str());
        }else
        {
            // what the run gives; a click opens where it goes and its name
            std::string file = form.save_result? (nmaps > 1? std::to_string(nmaps) + " maps" : std::filesystem::path(form.result_file).filename().string()) : std::string(fhi18n::Tr("Not saved"));
            std::string what = file + (form.result_to_map? std::string(", ") + fhi18n::Tr("added to the map") : std::string()) + changed;
            ImGui::TextColored(c.text_secondary,"%s  %s  %s",ICON_LC_FILE_OUTPUT,what.c_str(),m_FormResultOpen? ICON_LC_CHEVRON_DOWN : ICON_LC_CHEVRON_UP);
            if(ImGui::IsItemHovered()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if(ImGui::IsItemClicked()) m_FormResultOpen = !m_FormResultOpen;
            if(nmaps == 0) FHUI::Tooltip("The result: click for its file and whether it is shown on the map");
        }
        if(nmaps > 0) FHUI::Tooltip(("The maps of the run (switch them on or off under More options, Outputs):" + maps).c_str());
    }
    float bw = ImGui::GetContentRegionAvail().x;
    float h = ImGui::GetFrameHeight() * 1.25f;
    if(running)
    {
        if(FHUI::SecondaryButton(ICON_LC_SQUARE "  Cancel",ImVec2(bw * 0.5f - 4.0f * s,h)))
        {
            m_Window->Command("RunCancel(" + std::to_string(last->id) + ")");
        }
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::SecondaryButton(ICON_LC_LIST_CHECKS "  Details",ImVec2(bw * 0.5f - 4.0f * s,h)))
        {
            m_SelectedRun = last->id;
            ShowDrawer(Drawer::Runs);
        }
    }else
    {
        std::string run_tip = std::string(form.simulation? "Start the simulation" : "Run the tool") + " (Ctrl+Enter)";
        bool run_key = ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) && ImGui::GetIO().KeyCtrl &&
                       (ImGui::IsKeyPressed(ImGuiKey_Enter,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false));
        if(FHUI::PrimaryButton(form.simulation? ICON_LC_PLAY "  Start simulation" : ICON_LC_PLAY "  Run",ImVec2(bw - h - 8.0f * s,h)) || run_key)
        {
            StartForm();
        }
        FHUI::Tooltip(run_tip.c_str());
        // the rest of what can be done with the form: one menu, with words
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::IconButton(ICON_LC_ELLIPSIS,"Result file, defaults, save or load these settings, as a script",ImGui::IsPopupOpen("##formmenu"),h)) ImGui::OpenPopup("##formmenu");
        FHUI::CapNextWindow();
        if(ImGui::BeginPopup("##formmenu"))
        {
            const bool replaced = DrawFormMenu(form,has_result);
            ImGui::EndPopup();
            // (another form took the place of this one)
            if(replaced)
            {
                EndDrawer();
                return;
            }
        }
    }
    EndDrawer();
}


#endif

// --- the hazard forms, as the website: simple by default ------------------------------------------------------------

namespace
{
// a row of chips for the values of a field; true when one was clicked
bool FHValueChips(const char * id, std::string & text, const std::vector<std::pair<std::string,std::string>> & values, const std::string & tip_prefix = "")
{
    float s = FHUI::Scale();
    bool changed = false, first = true;
    ImGui::PushID(id);
    for(size_t i = 0; i < values.size(); i++)
    {
        const std::string & key = values[i].first, & label = values[i].second;
        if(!first) FHChipSameLine(6.0f * s,label.c_str());
        first = false;
        bool on = FHLower(text) == FHLower(key);
        ImGui::PushID((int)(i));
        std::string tip = tip_prefix.empty()? std::string() : tip_prefix + label;
        if(FHChip(label.c_str(),on,tip.empty()? nullptr : tip.c_str()))
        {
            text = key;
            changed = true;
        }
        ImGui::PopID();
    }
    ImGui::PopID();
    return changed;
}

// SSP2-4.5 of ssp245
std::string FHSspLabel(const std::string & k)
{
    if(k.size() == 6 && k.rfind("ssp",0) == 0) return "SSP" + k.substr(3,1) + "-" + k.substr(4,1) + "." + k.substr(5,1);
    return k;
}
}

// the options of the hazard forms below the essentials, shown or not (remembered for all forms): a row as the sections of
// the other tools, "More options"; whether they are shown
bool FHShell::DrawAdvancedToggle(ToolForm & form, const char * tip)
{
    const bool adv = GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") == "1" || form.show_advanced;
    ImGui::Spacing();
    if(FHUI::SectionRow("##advtoggle",ICON_LC_SLIDERS_HORIZONTAL,"More options",adv? nullptr : "optional",adv,tip))
    {
        GeneralSettingsManager::getInstance().setSetting<std::string>("HazardFormAdvanced",adv? "0" : "1");
        form.show_advanced = false;
        return !adv;
    }
    return adv;
}

void FHShell::DrawHazardEssentials(ToolForm & form, std::set<std::string> & drawn)
{
    float s = FHUI::Scale();
    auto param = [&form](const char * n) -> const ToolParam *
    {
        for(const ToolParam & p : form.tool.params) if(p.name == n) return &p;
        return nullptr;
    };
    //the area
    for(const ToolParam & p : form.tool.params)
    {
        if(p.type != ParamType::Region) continue;
        DrawField(p,form.fields[p.name]);
        drawn.insert(p.name);
        ImGui::Spacing();
    }
    //the return period, with the usual ones to click (not with a forecast: its weather is the event)
    const ToolParam * rpp = param("return_period");
    if(rpp != nullptr && rpp->advanced) rpp = nullptr;
    if(const ToolParam * p = rpp)
    {
        FormField & f = form.fields[p->name];
        DrawField(*p,f);
        float s2 = FHUI::Scale();
        static const int rps[] = {10,25,50,100,250,500,1000};
        bool first = true;
        ImGui::PushID("##rpchips");
        for(int rp : rps)
        {
            std::string l = std::to_string(rp);
            if(!first) FHChipSameLine(6.0f * s2,l.c_str());
            first = false;
            bool on = std::fabs(std::atof(f.text.c_str()) - rp) < 1e-9 && !f.text.empty();
            ImGui::PushID(rp);
            char pct[16];
            std::snprintf(pct,sizeof(pct),"%g",100.0 / rp);
            std::string tip = "An event of " + l + " years: on average once in " + l + " years (a chance of " + std::string(pct) + " % in any year)";
            if(FHChip(l.c_str(),on,tip.c_str()))
            {
                f.text = l;
                f.set = true;
            }
            ImGui::PopID();
        }
        ImGui::PopID();
        drawn.insert(p->name);
        ImGui::Spacing();
    }
    //the forecast: the newest one or one of a day, and the hour (wind, heat, wildfire) or how long it rains (floods);
    //the start and the exact values with "Forecast date and details"
    const ToolParam * fdate = param("forecast_date");
    if(fdate == nullptr) fdate = param("forecast_run");
    if(fdate != nullptr)
    {
        FormField & f = form.fields[fdate->name];
        bool run = fdate->name == "forecast_run";
        bool latest = f.text.empty() || FHLower(f.text) == "latest";
        FHFieldLabel("Forecast","The ECMWF forecast to use: the newest one, or the one of a day (YYYY_MM_DD" + std::string(run? ", with /1 or /2 for the run of that day)" : ")"),false);
        int sel = FHSegmented("##fcwhen",{ICON_LC_CALENDAR_CLOCK "  Latest",ICON_LC_CALENDAR "  A day"},latest? 0 : 1);
        if(sel == 0 && !latest)
        {
            f.text = "latest";
            f.set = true;
            latest = true;
        }
        if(sel == 1 && latest)
        {
            std::time_t now = std::time(nullptr);
            char day[32];
            std::strftime(day,sizeof(day),"%Y_%m_%d",std::gmtime(&now));
            f.text = std::string(day) + (run? "/1" : "");
            f.set = true;
            latest = false;
        }
        if(!latest)
        {
            char buf[64];
            std::snprintf(buf,sizeof(buf),"%s",f.text.c_str());
            ImGui::SetNextItemWidth(-1);
            if(ImGui::InputTextWithHint("##fcday",run? "2026_11_23/1" : "2026_11_23",buf,sizeof(buf)))
            {
                f.text = buf;
                f.set = true;
            }
        }
        drawn.insert(fdate->name);
        ImGui::Spacing();
        if(const ToolParam * h = param("forecast_hour"))
        {
            FormField & fh = form.fields[h->name];
            FHFieldLabel("When","The hour after the start of the forecast whose weather is simulated: the coming hours or days",false);
            if(FHValueChips("##fchour",fh.text,{{"0","Now"},{"6","+6 h"},{"12","+12 h"},{"24","Tomorrow"},{"48","In 2 days"},{"72","In 3 days"}})) fh.set = true;
            ImGui::Spacing();
        }
        if(const ToolParam * h = param("forecast_duration"))
        {
            FormField & fh = form.fields[h->name];
            FHFieldLabel("Rain of","How many hours of the forecast rain are simulated",false);
            if(FHValueChips("##fcdur",fh.text,{{"6","6 hours"},{"12","12 hours"},{"24","1 day"},{"48","2 days"},{"72","3 days"}})) fh.set = true;
            ImGui::Spacing();
        }
    }
    //what makes the scenario: the noise metric or source, the direction of the wind, today's climate or a future one
    if(const ToolParam * p = param("noise_metric"))
    {
        FHFieldLabel("Noise indicator",p->description,false);
        if(FHValueChips("##noisem",form.fields[p->name].text,{{"lden","Day-evening-night (Lden)"},{"lday","Day (Lday)"},{"levening","Evening (Levening)"},{"lnight","Night (Lnight)"}})) form.fields[p->name].set = true;
        drawn.insert(p->name);
        ImGui::Spacing();
    }
    if(const ToolParam * p = param("source_type"))
    {
        FHFieldLabel("Source",p->description,false);
        if(FHValueChips("##noisesrc",form.fields[p->name].text,{{"road","Roads"},{"rail","Railways"},{"industry","Industry"},{"aircraft","Aircraft"}})) form.fields[p->name].set = true;
        drawn.insert(p->name);
        ImGui::Spacing();
    }
    const ToolParam * angp = param("angle_wind");
    if(angp != nullptr && angp->advanced) angp = nullptr;
    if(const ToolParam * p = angp)
    {
        FormField & f = form.fields[p->name];
        FHFieldLabel("Wind direction","The direction of the storm, in degrees clockwise from the north; Strongest: the direction of the highest winds of the return period. Any angle with the advanced options.",false);
        if(FHValueChips("##winddir",f.text,{{"max","Strongest"},{"0","N"},{"45","NE"},{"90","E"},{"135","SE"},{"180","S"},{"225","SW"},{"270","W"},{"315","NW"}})) f.set = true;
        drawn.insert(p->name);
        ImGui::Spacing();
    }
    if(const ToolParam * p = param("scenario"))
    {
        // the climate: the scenarios the model names, as in "scenario (e.g. baseline, ssp245, ssp585)"
        std::vector<std::pair<std::string,std::string>> v;
        std::string d = FHLower(p->description);
        if(d.find("baseline") != std::string::npos) v.push_back({"baseline","Today"});
        for(size_t k = d.find("ssp"); k != std::string::npos; k = d.find("ssp",k + 3))
        {
            std::string key = d.substr(k,6);
            bool digits = key.size() == 6 && std::isdigit((unsigned char)(key[3])) && std::isdigit((unsigned char)(key[4])) && std::isdigit((unsigned char)(key[5]));
            if(digits && std::find_if(v.begin(),v.end(),[&key](const std::pair<std::string,std::string> & x){ return x.first == key; }) == v.end()) v.push_back({key,FHSspLabel(key)});
        }
        if(v.size() > 1)
        {
            FHFieldLabel("Climate",p->description + ". Today: the climate of now; SSP: a future climate of the climate models (low to very high emissions).",false);
            if(FHValueChips("##climate",form.fields[p->name].text,v)) form.fields[p->name].set = true;
            drawn.insert(p->name);
            ImGui::Spacing();
        }
    }
    (void)(s);
}

void FHShell::DrawHazardDetail(ToolForm & form, std::set<std::string> & drawn)
{
    const FHUI::Palette & c = FHUI::Colors();
    auto param = [&form](const char * n) -> const ToolParam *
    {
        for(const ToolParam & p : form.tool.params) if(p.name == n) return &p;
        return nullptr;
    };
    if(const ToolParam * p = param("resolution"))
    {
        FormField & f = form.fields[p->name];
        FHFieldLabel("Detail","How fine the cells are: Low, Medium, High and Very high choose a cell size for the size of the area (finer for small areas); an exact cell size is the same for any area (a fine one takes long for large areas).",false);
        static const char * keys[] = {"low","medium","high","veryhigh"};
        int sel = -1;
        for(int i = 0; i < 4; i++) if(FHLower(f.text) == keys[i]) sel = i;
        bool exact = sel < 0 && !f.text.empty();
        int n = FHSegmented("##hzdetail",{"Low","Medium","High","Very high"},exact? -1 : sel);
        if(n >= 0)
        {
            f.text = keys[n];
            f.set = true;
            exact = false;
        }
        bool ex = exact;
        if(ImGui::Checkbox("Exact cell size",&ex))
        {
            f.text = ex? "20m" : "medium";
            f.set = true;
        }
        if(ex)
        {
            ImGui::SameLine();
            static const char * sizes[] = {"1m","2.5m","5m","10m","20m","40m","80m","100m","150m","300m","600m"};
            ImGui::SetNextItemWidth(110.0f * FHUI::Scale());
            if(ImGui::BeginCombo("##hzcell",f.text.c_str()))
            {
                for(const char * z : sizes) if(ImGui::Selectable(z,f.text == z)) { f.text = z; f.set = true; }
                ImGui::EndCombo();
            }
        }
        drawn.insert(p->name);
        ImGui::Spacing();
    }
    //the flood processes (on the website with the advanced options too)
    if(const ToolParam * p = param("scenario"))
    {
        if(form.tool.id == "AutoHazardFlood" || form.tool.id == "AutoForecastFlood")
        {
            DrawField(*p,form.fields[p->name]);
            drawn.insert(p->name);
            ImGui::Spacing();
        }
    }
    (void)(c);
}
