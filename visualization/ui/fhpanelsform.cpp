// The panels of the interface: the tool form, its settings and results, and starting a run (see fhpanelsshared.h).
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"

// --- tool form ----------------------------------------------------------------------------------------------------------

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
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    bool changed = false;
    bool required = !p.optional && p.default_value.empty() && p.type != ParamType::Bool;
    std::string label = p.label.empty()? FHPrettyName(p.name) : p.label;
    if(!p.unit.empty())
    {
        label += "  (" + p.unit + ")";
    }
    ImGui::PushID(p.name.c_str());

    //an output file: on or off, with its name
    if(p.toggle)
    {
        if(ImGui::Checkbox("##on",&f.flag))
        {
            f.set = true;
            changed = true;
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
            ImGui::SetNextWindowSize(ImVec2(320.0f * s,0));
            ImGui::BeginTooltip();
            ImGui::TextWrapped("%s",p.description.c_str());
            ImGui::EndTooltip();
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
            std::vector<std::string> res = openFileDialog(FHDataFileFilter("ShapeFile"),false,false);
            if(!res.empty())
            {
                std::string name = FHFreeDataName(res[0]);
                m_Window->Command("DataLoad(" + ScriptQuote(res[0]) + ", " + ScriptQuote(name) + ")");
                f.shape_source = name;
                f.text.clear();
                f.shape_attr_map.clear();
                if(std::shared_ptr<DataItem> di = GetDataCatalog().Find(name))
                {
                    FHAutoMatchShapeAttributes(di->As<ShapeFile>(),shape_spec,f.shape_attr_map);
                }
                changed = true;
            }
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
            //(typed as text: an empty field is no value, the tool chooses, and not a 0 that reads as a value; the range of
            //the option is applied when the field is left)
            bool integer = p.type == ParamType::Integer;
            std::string hint = !p.default_value.empty()? "default: " + p.default_value : (p.optional? std::string("automatic (not set)") : std::string(integer? "a whole number" : "a number"));
            if(ImGui::InputTextWithHint("##v",hint.c_str(),&f.text,integer? ImGuiInputTextFlags_CharsDecimal : ImGuiInputTextFlags_CharsScientific))
            {
                f.set = !f.text.empty();
                changed = true;
            }
            bool bad = false;
            double v = 0.0;
            if(!f.text.empty())
            {
                try { size_t used = 0; v = std::stod(f.text,&used); bad = used != f.text.size() || !std::isfinite(v); } catch(...) { bad = true; }
            }
            if(ImGui::IsItemDeactivatedAfterEdit() && !f.text.empty() && !bad)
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
                if(ImGui::IsItemActive())
                {
                    std::ostringstream o;
                    o.precision(6);
                    if(std::isfinite(p.min) && std::isfinite(p.max)) o << "from " << p.min << " to " << p.max;
                    else if(std::isfinite(p.min)) o << "at least " << p.min;
                    else o << "at most " << p.max;
                    ImGui::SetTooltip("%s",o.str().c_str());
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
            std::string cur = f.text.empty()? "(choose)" : FHPrettyName(f.text);
            if(ImGui::BeginCombo("##v",cur.c_str()))
            {
                if(p.optional && ImGui::Selectable("(none)",f.text.empty()))
                {
                    f.text.clear();
                    f.set = false;
                    changed = true;
                }
                for(const std::string & ch : p.choices)
                {
                    if(ImGui::Selectable(FHPrettyName(ch).c_str(),ch == f.text))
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
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bs - 6.0f * s);
            std::string cur = f.text.empty()? (items.empty()? "No " + (p.data_type.empty()? std::string("data") : p.data_type) + " yet" : "(choose)") : f.text;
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
                std::vector<std::string> res = openFileDialog(FHDataFileFilter(p.data_type),false,false);
                if(!res.empty())
                {
                    //(a name no data has: the field gets this file, not other data of the same name)
                    std::string name = FHFreeDataName(res[0]);
                    m_Window->Command("DataLoad(" + ScriptQuote(res[0]) + ", " + ScriptQuote(name) + ")");
                    f.text = name;
                    f.set = true;
                    changed = true;
                }
            }
            break;
        }
        case ParamType::File:
        case ParamType::SaveFile:
        case ParamType::Folder:
        {
            float bs = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bs - 6.0f * s);
            if(ImGui::InputTextWithHint("##v",p.type == ParamType::Folder? "Folder" : "File",&f.text))
            {
                f.set = !f.text.empty();
                changed = true;
            }
            ImGui::SameLine(0,6.0f * s);
            if(FHUI::IconButton(p.type == ParamType::Folder? ICON_LC_FOLDER : ICON_LC_FOLDER_OPEN,"Browse",false,bs))
            {
                std::vector<std::string> res;
                if(p.type == ParamType::Folder)
                {
                    res = openFolderDialog(false,false);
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
                    res = openFileDialog(filter,p.type == ParamType::SaveFile,false);
                }
                if(!res.empty())
                {
                    f.text = res[0];
                    f.set = true;
                    changed = true;
                }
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
    ImGui::Dummy(ImVec2(1,4.0f * s));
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
        //(settings of another tool: open that one)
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
    //(a simulation on tiles runs as a tool: each tile to the end, the results blended, no live view)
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
    return form.simulation || !form.tool.outputs.empty() || form.tool.id.rfind("AutoHazard",0) == 0;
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
    if(form.tool.id.rfind("AutoHazard",0) == 0)
    {
        stem = form.tool.id.substr(10);
    }else if(form.simulation)
    {
        //(SimulateFullFlood: flood)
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
    //(lower case, letters, digits and _)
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
void FHShell::DrawFormResult(ToolForm & form)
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
        //(a typed name stays; emptied: the name after the tool again)
        form.result_named = !form.result_file.empty();
    }
    ImGui::EndDisabled();
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
    {
        std::string full = FormResultPath(form,form.result_file);
        std::error_code ec;
        bool exists = form.result_named && std::filesystem::exists(fhutf8::U8Path(full),ec);
        bool several = form.tool.outputs.size() > 1 || form.tool.id.rfind("AutoHazard",0) == 0 || form.simulation;
        ImGui::SetTooltip("%s%s%s",full.c_str(),several? "\nSeveral results: a folder of this name with a file for each (.tif maps, .gpkg shapes)" : "\n.tif for maps, .gpkg for shapes",
                          exists? "\nThere is a file of this name: it is replaced" : "");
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
            //(the layer is named after its file, and the data points to it)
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
    //required values
    for(const ToolParam & p : active_form.tool.params)
    {
        const FormField & f = active_form.fields[p.name];
        bool required = !p.optional && p.default_value.empty() && p.type != ParamType::Bool;
        if(active_form.tool.id == "SimulateFullFlood")
        {
            if(m_Form->form_tab == 0 && p.name == "area") required = true;
            if(m_Form->form_tab == 1 && (p.name == "area" || p.name == "dem")) required = false;
        }
        bool has = p.type == ParamType::Region? f.has_region : (!f.text.empty() || !f.shape_source.empty() || !f.shape_points.empty());
        //(a number that is not one)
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
        if(required && !has)
        {
            m_Form->message = (p.type == ParamType::Region? std::string("Draw the area on the map first") : "Fill in " + (p.label.empty()? FHPrettyName(p.name) : p.label));
            return;
        }
    }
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
    if(active_form.tool.id == "SimulateFullFlood" && m_Form->form_tab == 1)
    {
        bool has_area = active_form.fields["area"].has_region;
        bool has_dem = !active_form.fields["dem"].text.empty();
        if(!has_area && !has_dem)
        {
            m_Form->message = "Draw an area on the map or select an elevation model (DEM)";
            return;
        }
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

void FHShell::DrawToolForm()
{
    //(a tab of the hazard forms that is another tool: Hazard and Scenario; the form stays as it was left)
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
    if(form.tool.id.rfind("AutoHazard",0) == 0)
    {
        title = FHHazardLabel(form.tool.id.substr(10)) + " hazard";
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
    if(FormHasResult(form))
    {
        footer += ImGui::GetFrameHeight() + ImGui::GetStyle().ItemSpacing.y;
    }
    ImGui::BeginChild("##formbody",ImVec2(0,-footer),ImGuiChildFlags_None);

    //short description; the rest, the example picture of the help and the help itself when asked for (in place)
    if(!form.tool.description.empty())
    {
        std::string first = FHFirstSentence(form.tool.description,140);
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"%s",first.c_str());
        ImGui::PopTextWrapPos();
        std::string pic = FHUI::DataFolder().empty()? std::string() : (std::filesystem::path(FHUI::DataFolder()) / "docs" / "images" / "examples" / (form.tool.id + ".png")).string();
        std::error_code pec;
        bool has_pic = !pic.empty() && std::filesystem::exists(pic,pec);
        if(first.size() + 2 < form.tool.description.size() || has_pic)
        {
            if(ImGui::TreeNodeEx(has_pic? "More about this tool, with an example" : "More about this tool",ImGuiTreeNodeFlags_SpanAvailWidth))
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
                ImGui::TreePop();
            }
        }
    }
    ImGui::Spacing();

    //not possible without signing in: say so before the form is filled in
    {
        std::string problem = FormAccessProblem(form);
        if(!problem.empty())
        {
            FHUI::BeginCard("##access");
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.warning,"%s  %s",ICON_LC_LOCK,problem.c_str());
            ImGui::PopTextWrapPos();
            if(FHUI::SecondaryButton(ICON_LC_CIRCLE_USER "  Sign in"))
            {
                ShowDrawer(Drawer::Account);
            }
            FHUI::EndCard();
            ImGui::Spacing();
        }
    }

    if(form.tool.id == "SimulateFullFlood")
    {
        int nt = FHSegmented("##simtab",{"Automatic","Custom"},form.form_tab);
        if(nt >= 0) form.form_tab = nt;
        ImGui::Spacing();
        //(the solver: in the automatic tab with the advanced options)
        if(form.form_tab == 1 || form.show_advanced || GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") == "1") DrawSolverChoice(form);
    }else if(FHIsAutoHazardForm(form.tool.id))
    {
        //as on the website: the hazard (return periods), a scenario (one event), or a custom simulation (every option)
        bool is_scen = form.tool.id.rfind("AutoScenario",0) == 0;
        std::string sn = form.tool.id.substr(is_scen? 12 : 10);
        bool has_scen = GetToolRegistry().Find("AutoScenario" + sn) != nullptr;
        bool has_custom = is_scen? GetToolRegistry().Find("AutoHazard" + sn) != nullptr : form.custom_form != nullptr;
        std::vector<std::string> tabs = {"Hazard"};
        if(has_scen) tabs.push_back("Scenario");
        if(has_custom) tabs.push_back("Custom");
        int cur = is_scen? 1 : (form.form_tab == 1? (int)(tabs.size()) - 1 : 0);
        int nt = tabs.size() > 1? FHSegmented("##haztab",tabs,cur) : -1;
        if(nt >= 0 && nt != cur)
        {
            const std::string & t = tabs[(size_t)(nt)];
            if(t == "Scenario") { m_FormSwitchTool = "AutoScenario" + sn; m_FormSwitchTab = 0; }
            else if(is_scen) { m_FormSwitchTool = "AutoHazard" + sn; m_FormSwitchTab = t == "Custom"? 1 : 0; }
            else form.form_tab = t == "Custom"? 1 : 0;
        }
        if(tabs.size() > 1)
        {
            const char * what = cur == 0? "Hazard maps for a return period: the automatic setup of the model for the area" :
                                (is_scen? "One event: a scenario of the model for the area" : "Your own inputs and every option of the model");
            ImGui::TextColored(c.text_secondary,"%s",what);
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
    //(a parameter shown only for a value of another: "mode=a|b" or "mode!=none")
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
        ImGui::Spacing();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        bool open = ImGui::TreeNodeEx("Output files and folder##outputs",ImGuiTreeNodeFlags_SpanAvailWidth);
        ImGui::PopFont();
        FHUI::Tooltip("Which files are written, their names, and the folder (by default a new folder for every run)");
        if(open)
        {
            ImGui::Unindent(ImGui::GetStyle().IndentSpacing);
            for(const ToolParam * p : op)
            {
                if(!visible(*p)) continue;
                DrawField(*p,form.fields[p->name]);
            }
            ImGui::Indent(ImGui::GetStyle().IndentSpacing);
            ImGui::TreePop();
        }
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
        ImGui::Spacing();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        bool open = ImGui::TreeNodeEx("Model setup: elevation, land use, rainfall, boundaries, ...##setup",ImGuiTreeNodeFlags_SpanAvailWidth);
        ImGui::PopFont();
        FHUI::Tooltip("By default the automatic setup of FastFlood; change a part here");
        if(open)
        {
            ImGui::Unindent(ImGui::GetStyle().IndentSpacing);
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
            ImGui::Indent(ImGui::GetStyle().IndentSpacing);
            ImGui::TreePop();
        }
    };

    if(form.tool.id == "SimulateFullFlood" && form.form_tab == 0)
    {
        //Automatic dynamic simulation: FastFlood automatic data pipeline (area, processes, resolution/detail, return period, climate scenario, simulation time)
        static const std::vector<std::string> auto_main = {"area","processes","detail","return_period","climate_scenario","climate_year","climate_quantile","simulation_time","barriers","no_refine"};
        float s = FHUI::Scale();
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
        bool adv = GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") == "1" || form.show_advanced;
        if(ImGui::Checkbox("Show advanced options",&adv))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>("HazardFormAdvanced",adv? "1" : "0");
            form.show_advanced = false;
        }
        FHUI::Tooltip("The solver, the processes, the climate, the level of detail, barriers, the setup of the model (elevation, land use, rainfall, ...), the options of the simulation and the output files. The defaults suit most uses.");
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
                if(p.name == "gpu" || p.name == "gpu_subgrid" || p.name == "gpu_adaptive") continue;   //(the solver choice at the top)
                if(std::find(auto_main.begin(),auto_main.end(),p.name) != auto_main.end()) continue;
                more.push_back(&p);
            }
            if(!more.empty())
            {
                ImGui::Spacing();
                std::string label = "Simulation options (" + std::to_string(more.size()) + ")";
                ImGui::PushFont(FHUI::Font(FHUI::FontBold));
                bool open = ImGui::TreeNodeEx(label.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth);
                ImGui::PopFont();
                if(open)
                {
                    ImGui::Unindent(ImGui::GetStyle().IndentSpacing);
                    for(const ToolParam * p : more)
                    {
                        DrawField(*p,form.fields[p->name]);
                    }
                    ImGui::Indent(ImGui::GetStyle().IndentSpacing);
                    ImGui::TreePop();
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
            if(p.name == "gpu" || p.name == "gpu_subgrid" || p.name == "gpu_adaptive") continue;   //(the solver choice at the top)
            if(p.group.rfind("Setup/",0) == 0) continue;   //(the automatic setup only)
            if(std::find(custom_main.begin(),custom_main.end(),p.name) != custom_main.end()) continue;
            more.push_back(&p);
        }
        if(!more.empty())
        {
            ImGui::Spacing();
            std::string label = "More options (" + std::to_string(more.size()) + ")";
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            bool open = ImGui::TreeNodeEx(label.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth | (form.show_advanced? ImGuiTreeNodeFlags_DefaultOpen : 0));
            ImGui::PopFont();
            form.show_advanced = open;
            if(open)
            {
                ImGui::Unindent(ImGui::GetStyle().IndentSpacing);
                for(const ToolParam * p : more)
                {
                    DrawField(*p,form.fields[p->name]);
                }
                ImGui::Indent(ImGui::GetStyle().IndentSpacing);
                ImGui::TreePop();
            }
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
    //scenario; the detail and every other option behind "Show advanced options" (remembered)
    bool hazard_form = FHIsAutoHazardForm(form.tool.id);
    bool advanced_open = true;
    std::set<std::string> drawn;
    if(hazard_form)
    {
        DrawHazardEssentials(form,drawn);
        ImGui::Spacing();
        bool adv = GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") == "1" || form.show_advanced;
        if(ImGui::Checkbox("Show advanced options",&adv))
        {
            GeneralSettingsManager::getInstance().setSetting<std::string>("HazardFormAdvanced",adv? "1" : "0");
            form.show_advanced = false;
        }
        FHUI::Tooltip("The level of detail, the processes, the setup of the model (elevation, land use, rainfall, ...), the output files, any option of the model and large areas in tiles. The defaults suit most uses.");
        advanced_open = adv;
        if(advanced_open)
        {
            ImGui::Spacing();
            DrawHazardDetail(form,drawn);
        }
    }
    std::vector<std::string> used = FHSettingList("FormUsed:" + form.tool.id);
    auto was_used = [&used](const ToolParam & p){ return std::find(used.begin(),used.end(),p.name) != used.end(); };
    std::vector<const ToolParam *> basic, more, expert;
    //(a tool whose input is a file or a list of values, with either one optional: those are its inputs, not options)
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
        if(p.group.rfind("Setup/",0) == 0) continue;   //(their own section)
        if(p.group == "Outputs" && FHIsAutoHazardForm(form.tool.id)) continue;   //(their own section)
        if(drawn.count(p.name)) continue;              //(the essentials and the detail of the hazard forms)
        if(!visible(p)) continue;
        //(the essentials: the area, the required inputs (data without which the tool can not run), the input files and
        // lists, the parameters marked Main, and a value that has no default; an optional dataset only when the tool
        // has no required one (then it is the input). Everything with a default is an option: the defaults suit most
        // uses, so the form shows the few things that must be chosen)
        bool required_value = !p.optional && p.default_value.empty() && p.type != ParamType::Bool && p.type != ParamType::Data;
        //(a text without a default that does not say it may be empty, such as the bands, an expression or a list of
        // maps, is what the tool works on)
        bool needed_text = p.type == ParamType::Text && p.default_value.empty() && p.description.find("empty") == std::string::npos && p.description.find("optional") == std::string::npos;
        //(without a required dataset, the first two optional datasets are the inputs: dem or ldd, red and nir, ...)
        bool first_inputs = p.type == ParamType::Data && p.optional && !has_required_data && optional_data_shown < 2;
        bool is_basic = p.type == ParamType::Region || p.group == "Main" || is_input(p) || (!p.advanced && p.type == ParamType::Data && !p.optional) || (!p.advanced && first_inputs) ||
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
        //(the hazard forms: the other options only with the advanced options)
        basic.clear();
        more.clear();
        expert.clear();
    }
    for(const ToolParam * p : basic)
    {
        DrawField(*p,form.fields[p->name]);
        ImGui::Spacing();
    }
    //(an option changed from its default)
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
        ImGui::Spacing();
        std::string label = std::string(icon) + "  " + title + " (" + std::to_string(list.size()) + ")" + (nchanged > 0? "  \xc2\xb7  " + std::to_string(nchanged) + " changed" : std::string()) + "##" + title;
        bool remembered = GeneralSettingsManager::getInstance().getSetting<std::string>(setting,"0") == "1";
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        bool open = ImGui::TreeNodeEx(label.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth | (remembered || form.show_advanced? ImGuiTreeNodeFlags_DefaultOpen : 0));
        ImGui::PopFont();
        FHUI::Tooltip(tip);
        //(whether the user keeps this depth open: remembered for every tool)
        if(open != remembered) GeneralSettingsManager::getInstance().setSetting<std::string>(setting,open? "1" : "0");
        if(!open) return;
        ImGui::Unindent(ImGui::GetStyle().IndentSpacing);
        if(list.size() > 8)
        {
            FHUI::SearchField((std::string("##optfilter") + title).c_str(),form.filter,"Find an option");
            ImGui::Spacing();
        }
        //(the options without a group first, then every group in the order of the tool)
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
            if(!g.empty() && groups.size() > 1)
            {
                std::string gl = g + " (" + std::to_string(in.size()) + ")" + (gchanged > 0? "  \xc2\xb7  " + std::to_string(gchanged) + " changed" : std::string()) + "##grp" + title + g;
                gopen = ImGui::TreeNodeEx(gl.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth | (filtering || gchanged > 0? ImGuiTreeNodeFlags_DefaultOpen : 0));
                if(gopen) ImGui::Unindent(ImGui::GetStyle().IndentSpacing * 0.5f);
            }else if(!g.empty())
            {
                FHUI::SectionHeader(g.c_str());
            }
            if(!gopen) continue;
            for(const ToolParam * p : in) DrawField(*p,form.fields[p->name]);
            if(!g.empty() && groups.size() > 1)
            {
                ImGui::Indent(ImGui::GetStyle().IndentSpacing * 0.5f);
                ImGui::TreePop();
            }
        }
        ImGui::Indent(ImGui::GetStyle().IndentSpacing);
        ImGui::TreePop();
    };
    draw_depth(more,"More options",ICON_LC_SLIDERS_HORIZONTAL,"FormMoreOpen","The other options of the tool, in their groups");
    draw_depth(expert,"Expert options",ICON_LC_SETTINGS_2,"FormExpertOpen","The advanced options: the defaults suit most uses. An option you change here moves to More options for this tool.");
    if(advanced_open)
    {
        draw_setup();
        if(FHIsAutoHazardForm(form.tool.id)) draw_outputs();
    }
    }

    //the automatic hazard: any option of the model can be added to override its setup
    bool hide_more = FHIsAutoHazardForm(form.tool.id) && form.form_tab == 0 && GeneralSettingsManager::getInstance().getSetting<std::string>("HazardFormAdvanced","0") != "1" && !form.show_advanced;
    if(form.form_tab == 0 && form.custom_form != nullptr && !form.simulation && !hide_more)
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
        ImGui::Spacing();
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        bool topen = ImGui::TreeNodeEx(ICON_LC_GRID_3X3 "  Large areas (tiles)",ImGuiTreeNodeFlags_SpanAvailWidth | (form.tile_mode > 0? ImGuiTreeNodeFlags_DefaultOpen : 0));
        ImGui::PopFont();
        if(topen)
        {
            ImGui::Unindent(ImGui::GetStyle().IndentSpacing);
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
            ImGui::Indent(ImGui::GetStyle().IndentSpacing);
            ImGui::TreePop();
        }
    }
    ImGui::EndChild();

    //footer: the file of the result and the map, the state of the last run of this tool and the run button
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImVec2 fp = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(ImGui::GetWindowPos().x,fp.y),ImVec2(ImGui::GetWindowPos().x + ImGui::GetWindowWidth(),fp.y),ImGui::ColorConvertFloat4ToU32(c.border));
    ImGui::Dummy(ImVec2(1,6.0f * s));
    if(FormHasResult(form))
    {
        DrawFormResult(form);
    }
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
    //(the line of script of the form: on the right of the status, whatever the status)
    auto script_link = [&]()
    {
        const char * lt = "Show as script";
        float lw = ImGui::CalcTextSize(lt).x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 8.0f * s,ImGui::GetWindowContentRegionMax().x - lw));
        ImGui::PushStyleColor(ImGuiCol_Text,c.accent);
        ImGui::TextUnformatted(lt);
        ImGui::PopStyleColor();
        if(ImGui::IsItemHovered())
        {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::SetTooltip("Opens the line of script that runs this tool with these options in the editor");
        }
        if(ImGui::IsItemClicked())
        {
            OpenScript("","// " + (form.tool.name.empty()? form.tool.id : form.tool.name) + ", as set in its form\n" + FormCommand(form) + "\n");
        }
    };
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
        script_link();
    }else if(last && last->State() == ToolRunState::Failed)
    {
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,FHFirstSentence(last->ctx->error,50).c_str());
        if(ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("%s\n(click: the details of the run)",last->ctx->error.c_str());
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        if(ImGui::IsItemClicked())
        {
            m_SelectedRun = last->id;
            ShowDrawer(Drawer::Runs);
        }
        script_link();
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
        std::string what = std::string(form.simulation? "Results show on the map while it runs" : "Results are added to the map") +
                           (nchanged > 0? ", " + std::to_string(nchanged) + (nchanged == 1? " option" : " options") + " changed" : std::string());
        ImGui::TextColored(c.text_disabled,"%s",what.c_str());
        script_link();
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
        if(FHUI::PrimaryButton(form.simulation? ICON_LC_PLAY "  Start simulation" : ICON_LC_PLAY "  Run",ImVec2(bw - 4.0f * h - 32.0f * s,h)) || run_key)
        {
            StartForm();
        }
        FHUI::Tooltip(run_tip.c_str());
        //back to the defaults (the form keeps what was filled in when it is opened again)
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::IconButton(ICON_LC_ROTATE_CCW,"Back to the defaults of the tool",false,h))
        {
            std::string id = form.tool.id;
            bool sim = form.simulation;
            int tab = form.form_tab;
            m_Form.reset();
            OpenTool(id,sim);
            if(m_Form) m_Form->form_tab = tab;
            EndDrawer();
            return;
        }
        //the settings to a file and back (a run also writes them in its folder: settings.json)
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::IconButton(ICON_LC_SAVE,"Save these settings to a file",false,h))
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
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::IconButton(ICON_LC_FOLDER_OPEN,"Load settings from a file (also the settings.json in a run folder)",false,h))
        {
            std::vector<std::string> res = openFileDialog({{"json","Settings"},{"*","All files"}},false,false);
            std::string err;
            if(!res.empty())
            {
                if(LoadFormSettings(form,res[0],err)) Message("Loaded","The settings of " + std::filesystem::path(res[0]).filename().string(),1);
                else Message("Could not load the settings",err,2);
                EndDrawer();
                return;
            }
        }
        ImGui::SameLine(0,8.0f * s);
        if(FHUI::IconButton(ICON_LC_CODE,"Copy as script",false,h))
        {
            ImGui::SetClipboardText(FormCommand(form).c_str());
            Message("Copied","The line of script that runs this tool",0);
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
    //the return period, with the usual ones to click
    if(const ToolParam * p = param("return_period"))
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
    if(const ToolParam * p = param("angle_wind"))
    {
        FormField & f = form.fields[p->name];
        FHFieldLabel("Wind direction","The direction of the storm, in degrees clockwise from the north; Strongest: the direction of the highest winds of the return period. Any angle with the advanced options.",false);
        if(FHValueChips("##winddir",f.text,{{"max","Strongest"},{"0","N"},{"45","NE"},{"90","E"},{"135","SE"},{"180","S"},{"225","SW"},{"270","W"},{"315","NW"}})) f.set = true;
        drawn.insert(p->name);
        ImGui::Spacing();
    }
    if(const ToolParam * p = param("scenario"))
    {
        //(the climate: the scenarios the model names, as in "scenario (e.g. baseline, ssp245, ssp585)")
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
        if(form.tool.id == "AutoHazardFlood")
        {
            DrawField(*p,form.fields[p->name]);
            drawn.insert(p->name);
            ImGui::Spacing();
        }
    }
    (void)(c);
}
