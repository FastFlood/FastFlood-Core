// The menu next to an input of a form: a map from the data of FastFlood for the area of the form (elevation, land use,
// Manning, infiltration, soil moisture, the climate extremes), the selected map shown or filled with a value; for a number
// the values of that data over the area, or its value for a return period. The data comes from the tool FastFloodData
// (fhmodeldatatools.cpp) with the data key of the account: the loads ask to sign in first.
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../fhmodeldatatools.h"
#include "../fhdatatoken.h"
#include "../fhclimate.h"
#include "../fhdesignstorm.h"
#include "../../common/threading/background.h"
#include "../../geospatial/geocoordtransform.h"

namespace
{
using fhmdt::Layer;

enum class FHAssistKind { None, Map, Number, Both };

// what kind of input a parameter is: a map (a data field of maps, or a raster file to read), a number the data can
// give, or both (an option that takes a value or a map, as -man)
FHAssistKind FHAssistKindOf(const ToolParam & p, std::vector<std::pair<const Layer *,int>> & fits)
{
    fits.clear();
    for(const Layer & l : fhmdt::Layers())
    {
        int f = fhmdt::LayerFit(l,p.name,p.label,p.description);
        if(f > 0) fits.push_back({&l,f});
    }
    std::stable_sort(fits.begin(),fits.end(),[](const auto & a, const auto & b) { return a.second > b.second; });
    // (a file: only one a data of FastFlood fits, the programs take many other files)
    const bool map = (p.type == ParamType::Data && (p.data_type == "Map" || p.data_type == "GeoMapf")) ||
                     (p.type == ParamType::File && p.file_filter.find("tif") != std::string::npos && !fits.empty());
    const bool value_or_map = p.type == ParamType::File && (p.description.find("as a value") != std::string::npos || p.description.find("value or") != std::string::npos);
    const bool number = (p.type == ParamType::Number || p.type == ParamType::Integer || value_or_map) && !fits.empty();
    if(map && number) return FHAssistKind::Both;
    if(map) return FHAssistKind::Map;
    if(number) return FHAssistKind::Number;
    return FHAssistKind::None;
}

// a map for a file input (the hazard models take files): written as a GeoTIFF in the folder of the inputs of the runs;
// its path, or empty when it could not be written
std::string FHInputMapFile(GeoMapf & m, const std::string & stem)
{
    std::error_code ec;
    std::filesystem::path dir = fhutf8::U8Path(CLIRunRoot()) / "inputs";
    std::filesystem::create_directories(dir,ec);
    std::string path = fhutf8::PathText(dir / fhutf8::U8Path(stem + ".tif"));
    return writeRaster(m,path) >= 0? path : std::string();
}

// a rainfall intensity (mm/h): the menu of the field offers the rainfall statistics of the place and the intensity of an
// event of a return period and duration
bool FHAssistRain(const ToolParam & p)
{
    if(p.type != ParamType::Number) return false;
    const std::string t = FHLower(p.name + " " + p.label + " " + p.description);
    return t.find("rain") != std::string::npos && (p.unit == "mm/h" || t.find("intensity") != std::string::npos) &&
           t.find("time between") == std::string::npos;
}

// the intensity (mm/h) of a duration (h) on an IDF curve (durations rising, intensities falling): linear in log-log
// between its durations, beyond them along the nearest two (outside: then true)
double FHIdfIntensity(const std::vector<double> & d, const std::vector<double> & in, double hours, bool & outside)
{
    outside = false;
    const size_t n = std::min(d.size(),in.size());
    if(n == 0 || !(hours > 0.0)) return std::nan("");
    if(n == 1) { outside = hours != d[0]; return in[0]; }
    size_t k = 0;
    while(k + 2 < n && hours > d[k + 1]) k++;
    outside = hours < d[0] || hours > d[n - 1];
    if(!(d[k] > 0.0 && d[k + 1] > d[k] && in[k] > 0.0 && in[k + 1] > 0.0)) return in[k];
    const double w = std::log(hours/d[k])/std::log(d[k + 1]/d[k]);
    return std::exp(std::log(in[k]) + w * (std::log(in[k + 1]) - std::log(in[k])));
}

// the centre of a map (an item of the data, or a raster file) in longitude and latitude
bool FHMapCentreWGS84(const std::string & text, double & lon, double & lat)
{
    double x = 0.0, y = 0.0;
    std::string wkt;
    if(std::shared_ptr<DataItem> d = GetDataCatalog().Find(text))
    {
        GeoMapf * m = d->As<GeoMapf>();
        if(m == nullptr) return false;
        x = m->west() + 0.5 * m->nrCols() * m->cellSizeX();
        y = m->north() + 0.5 * m->nrRows() * m->cellSizeY();
        wkt = m->projectionstring();
    }else
    {
        std::error_code ec;
        if(text.empty() || !std::filesystem::is_regular_file(fhutf8::U8Path(text),ec)) return false;
        GeoMapProps pr = readRasterProps(text);
        if(!pr.can_be_read) return false;
        x = pr.ulx + 0.5 * pr.sizex * pr.cellsizex;
        y = pr.uly + 0.5 * pr.sizey * pr.cellsizey;
        wkt = pr.projection;
    }
    GeoProjection from = GeoProjection::GetFromWKT(wkt);
    if(!from.IsValid()) return false;
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(from,GeoProjection::GetFromEPSG(4326));
    if(!tr) return false;
    LSMVector2 o = tr->Transform(LSMVector2(x,y));
    lon = o.x;
    lat = o.y;
    return std::isfinite(lon) && std::isfinite(lat) && std::fabs(lon) <= 180.0 && std::fabs(lat) <= 90.0;
}

std::string FHAssistNumber(double v)
{
    char b[32];
    std::snprintf(b,sizeof(b),"%.4g",v);
    return b;
}
}

float FHShell::InputAssistWidth(const ToolParam & p)
{
    std::vector<std::pair<const Layer *,int>> fits;
    return FHAssistKindOf(p,fits) == FHAssistKind::None && !FHAssistRain(p)? 0.0f : ImGui::GetFrameHeight() + 6.0f * FHUI::Scale();
}

bool FHShell::DrawInputAssist(const ToolParam & p, FormField & f)
{
    std::vector<std::pair<const Layer *,int>> fits;
    FHAssistKind kind = FHAssistKindOf(p,fits);
    const bool rain = FHAssistRain(p);
    // (the form of the field: the one drawn now, else the form of the tool)
    ToolForm * form = m_FieldOwner != nullptr? m_FieldOwner : m_Form.get();
    if((kind == FHAssistKind::None && !rain) || form == nullptr) return false;
    const float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    const std::string key = form->tool.id + "/" + p.name;
    bool changed = false;
    InputAssist * job = nullptr;
    {
        auto it = m_InputAssist.find(key);
        if(it != m_InputAssist.end()) job = &it->second;
    }
    const bool maps = kind == FHAssistKind::Map || kind == FHAssistKind::Both;
    const bool numbers = kind == FHAssistKind::Number || kind == FHAssistKind::Both;

    // a load that finished: the map into the field, the values for the menu (opened to show them)
    bool open_now = false;
    if(job != nullptr && job->run && job->run->State() != ToolRunState::Running)
    {
        std::shared_ptr<ToolRun> run = job->run;
        job->run.reset();
        if(run->State() != ToolRunState::Done)
        {
            job->error = run->ctx && !run->ctx->error.empty()? run->ctx->error : std::string("The data could not be loaded");
        }else if(run->ctx)
        {
            const fhmdt::Layer * l = fhmdt::FindLayer(job->layer);
            std::istringstream is(run->ctx->result_text);
            double v[6];
            int n = 0;
            while(n < 6 && (is >> v[n])) n++;
            if(n == 6) { std::copy(v,v + 6,job->stats); job->has_stats = true; open_now = !job->set_value && !job->fill; }
            if(job->set_value && n >= 1)
            {
                // a value of a return period: the mean over the area (the sea level: the value of the coast)
                f.text = FHAssistNumber(v[0]);
                f.set = true;
                changed = true;
            }
            std::shared_ptr<DataItem> out;
            for(const auto & o : run->ctx->Outputs()) if(o && o->Kind() == DataKind::Raster) out = o;
            if(job->fill && out)
            {
                if(p.type == ParamType::Data)
                {
                    f.text = out->Name();
                }else if(GeoMapf * m = out->As<GeoMapf>())
                {
                    // a file input (the hazard models): the map as a file in the folder of the inputs
                    std::string path = FHInputMapFile(*m,(l != nullptr? l->id : std::string("data")) + "_" + std::to_string(run->id));
                    if(!path.empty()) f.text = path;
                    else job->error = "The map could not be written to the folder of the inputs";
                }
                f.set = !f.text.empty();
                changed = true;
            }
        }
    }
    const bool busy = job != nullptr && job->run != nullptr;

    float bs = ImGui::GetFrameHeight();
    ImGui::SameLine(0,6.0f * s);
    ImGui::PushID("assist");
    if(FHUI::IconButton(busy? ICON_LC_LOADER : ICON_LC_CHEVRON_DOWN,busy? "Loading the data of FastFlood for the area" :
                        (maps? "Load data for the area, show or fill this map" : rain && !numbers? "The rainfall statistics of the area, or the intensity of an event" :
                         "The values of the area, or of a return period"),false,bs))
    {
        ImGui::OpenPopup("##assist");
    }
    if(open_now) ImGui::OpenPopup("##assist");

    // the area: the area of the form, else the map view
    auto area = [&](BoundingBox & b) -> bool
    {
        for(const auto & kv : form->fields) if(kv.second.has_region) { b = kv.second.region; return true; }
        return m_Window->GetViewRegionWGS84(b);
    };
    // the place of the rainfall: the centre of the area of the form, else of its elevation model, else of the map view
    auto place = [&](double & lon, double & lat) -> bool
    {
        for(const auto & kv : form->fields)
        {
            if(!kv.second.has_region) continue;
            lon = 0.5 * (kv.second.region.GetMinX() + kv.second.region.GetMaxX());
            lat = 0.5 * (kv.second.region.GetMinY() + kv.second.region.GetMaxY());
            return true;
        }
        for(const char * n : {"dem","elevation","dem_in"})
        {
            auto fit = form->fields.find(n);
            if(fit != form->fields.end() && FHMapCentreWGS84(fit->second.text,lon,lat)) return true;
        }
        BoundingBox b;
        if(!m_Window->GetViewRegionWGS84(b)) return false;
        lon = 0.5 * (b.GetMinX() + b.GetMaxX());
        lat = 0.5 * (b.GetMinY() + b.GetMaxY());
        return true;
    };
    // the duration of the rainfall in the form (hours), else 3; and whether its shape in time is not flat
    auto form_text = [&](std::initializer_list<const char *> names) -> std::string
    {
        for(const char * n : names)
        {
            auto fit = form->fields.find(n);
            if(fit != form->fields.end() && !fit->second.text.empty()) return fit->second.text;
            for(const ToolParam & q : form->tool.params) if(q.name == n && !q.default_value.empty()) return q.default_value;
        }
        return "";
    };
    auto form_hours = [&]() -> double
    {
        try { double v = std::stod(form_text({"__dur","rain_duration","auto_rain_duration","dur","rain_dur"})); if(v > 0.0) return v; } catch(...) {}
        return 3.0;
    };
    auto form_shaped = [&]() -> bool
    {
        std::string t = FHLower(form_text({"__shape","rain_shape","shape"}));
        if(t.empty() || t == "flat") return false;
        try { return std::stod(t) != 0.0; } catch(...) { return true; }
    };
    // the return period of the form (a field named after it), else 100 years
    auto form_rp = [&]() -> double
    {
        for(const ToolParam & q : form->tool.params)
        {
            if(q.name.find("return") == std::string::npos) continue;
            auto fit = form->fields.find(q.name);
            std::string t = fit != form->fields.end() && !fit->second.text.empty()? fit->second.text : q.default_value;
            try { double v = std::stod(t); if(v >= 1.0) return v; } catch(...) {}
        }
        return 100.0;
    };
    // the elevation of the form (another map field with an elevation), for maps on its grid
    auto form_dem = [&]() -> std::shared_ptr<DataItem>
    {
        const Layer * el = fhmdt::FindLayer("elevation");
        for(const ToolParam & q : form->tool.params)
        {
            if(q.name == p.name || q.type != ParamType::Data || fhmdt::LayerFit(*el,q.name,q.label,q.description) == 0) continue;
            auto fit = form->fields.find(q.name);
            if(fit != form->fields.end() && !fit->second.text.empty()) if(auto d = GetDataCatalog().Find(fit->second.text)) return d;
        }
        return nullptr;
    };
    auto start = [&](const Layer & l, bool fill, double rp, bool set_value)
    {
        BoundingBox b;
        InputAssist & a = m_InputAssist[key];
        InputAssist keep;
        keep.idf = a.idf;
        keep.idf_rp = a.idf_rp;
        keep.idf_hours = a.idf_hours;
        a = keep;
        a.layer = l.id;
        a.fill = fill;
        a.return_period = rp;
        a.set_value = set_value;
        if(!area(b)) { a.error = "No area: draw one in the form, or show it on the map"; return; }
        auto ctx = std::make_shared<ToolContext>();
        ctx->args.Set("area",b);
        ctx->args.Set("layer",l.id);
        ctx->args.Set("return_period",rp);
        ctx->args.Set("grid",std::string(fill? "elevation" : "coarse"));
        if(fill && l.id != "elevation") if(auto d = form_dem()) ctx->args.Set("dem",d);
        // the values only: nothing in the data
        ctx->add_to_catalog = fill && p.type == ParamType::Data;
        a.run = GetToolRunManager().Start("FastFloodData",ctx);
        if(!a.run) a.error = "The data could not be loaded";
    };

    const bool signed_in = !FHDataToken().empty();
    ImGui::SetNextWindowSizeConstraints(ImVec2(260.0f * s,0.0f),ImVec2(420.0f * s,FLT_MAX));
    if(ImGui::BeginPopup("##assist"))
    {
        if(!signed_in)
        {
            ImGui::TextColored(c.text_secondary,"%s  Sign in to load the data of FastFlood",ICON_LC_LOG_IN);
            ImGui::Separator();
        }
        ImGui::BeginDisabled(!signed_in || busy);
        if(maps)
        {
            ImGui::TextColored(c.text_secondary,"Load for the area");
            // the data that fits this input first
            std::vector<const Layer *> order;
            for(const auto & ft : fits) if(ft.first->map) order.push_back(ft.first);
            const size_t fitting = order.size();
            for(const Layer & l : fhmdt::Layers()) if(l.map && std::find(order.begin(),order.end(),&l) == order.end()) order.push_back(&l);
            for(size_t k = 0; k < order.size(); k++)
            {
                const Layer & l = *order[k];
                if(k == fitting && fitting > 0) ImGui::Separator();
                std::string label = std::string(ICON_LC_DOWNLOAD) + "  FastFlood " + l.label + (l.return_period? " (" + FHAssistNumber(form_rp()) + " years)" : "");
                if(ImGui::Selectable(label.c_str(),false)) start(l,true,form_rp(),false);
                if(k < fitting) { ImGui::SameLine(); ImGui::TextColored(c.accent,"%s",ICON_LC_CHECK); }
            }
        }
        if(numbers)
        {
            if(maps) ImGui::Separator();
            for(const auto & ft : fits)
            {
                const Layer & l = *ft.first;
                if(!l.map)
                {
                    std::string label = std::string(ICON_LC_CALENDAR_CLOCK) + "  " + l.label + " of " + FHAssistNumber(form_rp()) + " years";
                    if(ImGui::Selectable(label.c_str(),false)) start(l,false,form_rp(),true);
                    continue;
                }
                std::string label = std::string(ICON_LC_CHART_COLUMN) + "  Values of the " + l.label + " over the area";
                if(ImGui::Selectable(label.c_str(),false)) start(l,false,form_rp(),false);
                if(l.return_period)
                {
                    label = std::string(ICON_LC_CALENDAR_CLOCK) + "  Use the " + l.label + " of " + FHAssistNumber(form_rp()) + " years";
                    if(ImGui::Selectable(label.c_str(),false)) start(l,false,form_rp(),true);
                }
                break;   // the best fit only: one kind of number per input
            }
        }
        if(rain)
        {
            if(maps || numbers) ImGui::Separator();
            // the rainfall statistics of the place (the global GEV of FastFlood, as the Climate drawer and the website)
            double lon = 0.0, lat = 0.0;
            const bool has_place = place(lon,lat);
            InputAssist & a = m_InputAssist[key];
            if(ImGui::Selectable(ICON_LC_CHART_SPLINE "  Rainfall statistics (IDF) of the area"))
            {
                if(!has_place) a.error = "No area: give an elevation model, draw an area or show it on the map";
                else
                {
                    m_ClimateHazard = "rain";
                    ClimateAt(lon,lat);
                    ShowDrawer(Drawer::Climate);
                }
            }
            FHUI::Tooltip("The intensity of every duration and return period at the centre of the area, in the Climate drawer");
            // an event: the intensity of a return period and duration from those curves (read once per place)
            const bool stale = a.idf && (std::fabs(a.idf->lon - lon) > 0.05 || std::fabs(a.idf->lat - lat) > 0.05);
            if(has_place && signed_in && !a.idf_busy && (!a.idf || stale))
            {
                a.idf_busy = true;
                const std::string k = key;
                FHRunInBackground([this, k, lon, lat]()
                {
                    auto r = std::make_shared<FHClimateResult>(FHClimateAt("rain",lon,lat));
                    UIPost([this, k, r]()
                    {
                        InputAssist & x = m_InputAssist[k];
                        x.idf_busy = false;
                        x.idf = r;
                    });
                },"the rainfall statistics of a place");
            }
            ImGui::Spacing();
            ImGui::TextColored(c.text_secondary,"Rainfall of an event");
            const std::vector<double> & rps = FHReturnPeriods();
            if(a.idf_hours <= 0.0) a.idf_hours = form_hours();
            ImGui::SetNextItemWidth(110.0f * s);
            std::string rp_label = FHAssistNumber(a.idf_rp) + " years";
            if(ImGui::BeginCombo("##idfrp",rp_label.c_str()))
            {
                for(double T : rps)
                {
                    if(ImGui::Selectable((FHAssistNumber(T) + " years").c_str(),T == a.idf_rp)) a.idf_rp = T;
                }
                ImGui::EndCombo();
            }
            FHUI::Tooltip("The return period of the event");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(90.0f * s);
            ImGui::InputDouble("h##idfdur",&a.idf_hours,0.0,0.0,"%g");
            if(a.idf_hours <= 0.0) a.idf_hours = form_hours();
            FHUI::Tooltip("The duration of the event in hours (at first that of the form)");
            if(a.idf_busy)
            {
                ImGui::TextColored(c.text_disabled,"%s  Reading the rainfall statistics of the area",ICON_LC_LOADER);
            }else if(a.idf && !a.idf->error.empty())
            {
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(c.error,"%s",a.idf->error.c_str());
                ImGui::PopTextWrapPos();
            }else if(a.idf && !a.idf->charts.empty())
            {
                auto curves = FHIdfFromChart(a.idf->charts[0]);
                auto it = curves.find(a.idf_rp);
                bool outside = false;
                double v = it != curves.end()? FHIdfIntensity(it->second.first,it->second.second,a.idf_hours,outside) : std::nan("");
                if(std::isfinite(v))
                {
                    std::string label = std::string(ICON_LC_CLOUD_RAIN) + "  Use " + FHAssistNumber(v) + " mm/h (" +
                                        FHAssistNumber(v * a.idf_hours) + " mm in " + FHAssistNumber(a.idf_hours) + " h)";
                    if(ImGui::Selectable(label.c_str()))
                    {
                        f.text = FHAssistNumber(v);
                        f.set = true;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }
                    FHUI::Tooltip("The mean intensity over the duration of the event of this return period at the centre of the area. Set the duration of the form to the same value.");
                    if(outside)
                    {
                        ImGui::TextColored(c.text_disabled,"(beyond the statistics of 1 to 240 hours: extrapolated)");
                    }
                    if(form_shaped())
                    {
                        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 360.0f * s);
                        ImGui::TextColored(c.text_secondary,"This is the mean intensity; with a shape other than flat the field is the peak of the event.");
                        ImGui::PopTextWrapPos();
                    }
                }
            }
        }
        ImGui::EndDisabled();
        // the selected map: shown, or filled with one value
        if(maps && !f.text.empty())
        {
            ImGui::Separator();
            // (an item of the data catalog, or a file: a path the user typed or picked)
            std::shared_ptr<DataItem> sel = GetDataCatalog().Find(f.text);
            std::error_code ec;
            const bool file = !sel && std::filesystem::is_regular_file(fhutf8::U8Path(f.text),ec);
            if(ImGui::Selectable(ICON_LC_EYE "  Show the selected map"))
            {
                if(sel) m_Window->ShowData(sel,true);
                else m_Window->Command("MapShow(DataLoad(" + ScriptQuote(f.text) + "))");
            }
            GeoMapf * m = sel? sel->As<GeoMapf>() : nullptr;
            if(m != nullptr || file)
            {
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(ICON_LC_PAINT_BUCKET "  Fill with");
                ImGui::SameLine();
                ImGui::SetNextItemWidth(80.0f * s);
                ImGui::InputText("##fillv",&m_InputAssistFill,ImGuiInputTextFlags_CharsScientific);
                ImGui::SameLine();
                if(ImGui::SmallButton("Fill"))
                {
                    try
                    {
                        float v = std::stof(m_InputAssistFill);
                        GeoMapf * filled = m != nullptr? m->GetCopy() : readRaster(f.text);
                        if(filled == nullptr) throw std::runtime_error("not a raster");
                        for(int r = 0; r < filled->nrRows(); r++) for(int cc = 0; cc < filled->nrCols(); cc++)
                        {
                            if(!pcr::isMV(filled->data[r][cc])) filled->data[r][cc] = v;
                        }
                        const std::string base = file? fhutf8::PathText(fhutf8::U8Path(f.text).stem()) : f.text;
                        if(p.type == ParamType::Data)
                        {
                            auto nk = DataTypeNameKind<GeoMapf>();
                            auto item = std::make_shared<TypedDataItem<GeoMapf>>(DataHolder<GeoMapf>(filled),nk.first,nk.second);
                            item->SetName(base + " = " + m_InputAssistFill);
                            item->SetDescription(f.text + " with every cell " + m_InputAssistFill);
                            GetDataCatalog().Add(item);
                            f.text = item->Name();
                        }else
                        {
                            // a file input: the filled map as a file in the folder of the inputs
                            std::unique_ptr<GeoMapf> own(filled);
                            std::string path = FHInputMapFile(*own,base + "_filled");
                            if(path.empty()) throw std::runtime_error("not written");
                            f.text = path;
                        }
                        f.set = true;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }catch(...) {}
                }
                FHUI::Tooltip("A copy of the selected map with this value in every cell that has one (the same grid), for this input");
            }
        }
        // the values of the area of the last load
        if(job != nullptr && job->has_stats)
        {
            ImGui::Separator();
            const Layer * l = fhmdt::FindLayer(job->layer);
            ImGui::TextColored(c.text_secondary,"%s over the area%s",l != nullptr? l->label.c_str() : "Values",
                               l != nullptr && !l->unit.empty()? (" (" + l->unit + ")").c_str() : "");
            const char * names[6] = {"Mean","Lowest","10 %","Median","90 %","Highest"};
            const bool can_use = p.type != ParamType::Data;
            for(int k = 0; k < 6; k++)
            {
                ImGui::PushID(k);
                std::string v = FHAssistNumber(job->stats[k]);
                ImGui::TextUnformatted(names[k]);
                ImGui::SameLine(90.0f * s);
                ImGui::TextUnformatted(v.c_str());
                if(can_use)
                {
                    ImGui::SameLine(170.0f * s);
                    if(ImGui::SmallButton("Use"))
                    {
                        f.text = v;
                        f.set = true;
                        changed = true;
                        ImGui::CloseCurrentPopup();
                    }
                }
                ImGui::PopID();
            }
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
    // under the field: what is loading, or why it failed
    if(job != nullptr && job->run)
    {
        const Layer * l = fhmdt::FindLayer(job->layer);
        ImGui::TextColored(c.text_secondary,"%s  Loading %s for the area...",ICON_LC_LOADER,l != nullptr? l->label.c_str() : "data");
    }else if(job != nullptr && !job->error.empty())
    {
        ImGui::TextColored(c.error,"%s  %s",ICON_LC_CIRCLE_ALERT,job->error.c_str());
        if(ImGui::IsItemClicked()) job->error.clear();
    }
    return changed;
}

#endif // FF_HAS_VISUAL
