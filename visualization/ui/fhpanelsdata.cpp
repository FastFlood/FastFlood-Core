// The panels of the interface: the datasets, the climate at a point, files, projects, the layer tools and custom
// options (see fhpanelsshared.h).
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"

// --- datasets of FastHazard ---------------------------------------------------------------------------------------------

void FHShell::SourceValuesAt(const std::string & id, double lon, double lat)
{
    const FHDataSource * d = FHFindDataSource(id);
    if(d == nullptr || m_SourceBusy)
    {
        return;
    }
    m_SourceBusy = true;
    m_ShowSourceChart = true;
    char t[200];
    std::snprintf(t,sizeof(t),"%s at %.4f, %.4f",d->title.c_str(),lat,lon);
    m_SourceChartTitle = t;
    m_SourceValues.clear();
    m_SourceLabels.clear();
    std::ostringstream o;
    o.precision(10);
    o << "DataSourceValues(" << ScriptQuote(id) << ", " << lon << ", " << lat << ")";
    GetCommandLog().Add("ui",o.str(),1);
    FHDataSource copy = *d;
    FHRunInBackground([this, copy, lon, lat]()
    {
        std::vector<double> v;
        std::vector<std::string> l;
        std::string err;
        FHDataSourceValues(copy,lon,lat,v,l,err);
        UIPost([this, v, l, err]()
        {
            m_SourceBusy = false;
            m_SourceValues = v;
            m_SourceLabels = l;
            if(v.empty())
            {
                Message("No values",err,2);
            }
        });
    },"a lookup of the data at a place");
}

void FHShell::DrawSources()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Datasets",ICON_LC_CLOUD_DOWNLOAD))
    {
        EndDrawer();
        return;
    }
    FHUI::SearchField("##srcfind",m_SourceSearch,"Search datasets");
    ImGui::Spacing();
    //any cloud optimized geotiff
    static std::string s_CogUrl;
    float bw2 = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - bw2 - 6.0f * s);
    ImGui::InputTextWithHint("##cogurl","Url of a cloud geotiff (or cogdata:path)",&s_CogUrl);
    ImGui::SameLine(0,6.0f * s);
    if(FHUI::IconButton(ICON_LC_MAP_PIN,"Show for the view",false,bw2) && !s_CogUrl.empty())
    {
        m_Window->Command("DataShow(" + ScriptQuote(s_CogUrl) + ")");
    }
    ImGui::Spacing();
    const FHDataSource * sel = m_SourceSelected.empty()? nullptr : FHFindDataSource(m_SourceSelected);
    float detail_h = sel? 260.0f * s : 0.0f;
    ImGui::BeginChild("##srclist",ImVec2(0,-detail_h));
    std::string cat;
    for(const FHDataSource & d : FHDataSources())
    {
        if(!FHMatches(d.id + " " + d.title + " " + d.category + " " + d.description + " " + d.unit,m_SourceSearch))
        {
            continue;
        }
        if(d.category != cat)
        {
            cat = d.category;
            FHUI::SectionHeader(cat.c_str());
        }
        ImGui::PushID(d.id.c_str());
        if(FHUI::ListRow(d.kind == "cog"? ICON_LC_CLOUD : ICON_LC_GRID_3X3,d.title.c_str(),d.unit.c_str(),d.id == m_SourceSelected))
        {
            m_SourceSelected = d.id;
        }
        ImGui::PopID();
    }
    ImGui::EndChild();
    if(sel)
    {
        FHUI::BeginCard("##srcdetail",ImVec2(0,-1));
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextWrapped("%s",sel->title.c_str());
        ImGui::PopFont();
        ImGui::BeginChild("##srcinfo",ImVec2(0,-ImGui::GetFrameHeightWithSpacing() * 2.0f - 6.0f * s));
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"%s",sel->description.c_str());
        ImGui::TextColored(c.text_disabled,"Unit: %s    Script name: %s",sel->unit.c_str(),sel->id.c_str());
        ImGui::PopTextWrapPos();
        ImGui::EndChild();
        float bw = (ImGui::GetContentRegionAvail().x - 6.0f * s) * 0.5f;
        if(FHUI::PrimaryButton(ICON_LC_MAP_PIN "  Show for the view",ImVec2(bw,0)))
        {
            // cloud geotiffs streamed at once, other datasets read for the view
            m_Window->Command(sel->kind == "cog"? "DataShow(" + ScriptQuote(sel->id) + ")" : "DataFetch(" + ScriptQuote(sel->id) + ", MapView())");
        }
        ImGui::SameLine(0,6.0f * s);
        bool probing = m_MapTool == MapTool::Probe && m_ProbeSource == sel->id;
        if(FHUI::SecondaryButton(probing? ICON_LC_CROSSHAIR "  Click on the map" : ICON_LC_CHART_COLUMN "  Values at a point",ImVec2(bw,0)))
        {
            if(probing)
            {
                m_MapTool = MapTool::Navigate;
                m_ProbeSource.clear();
                m_Window->GetMapWidget()->SetInteractive(true);
            }else
            {
                m_MapTool = MapTool::Probe;
                m_ProbeSource = sel->id;
                m_Window->GetMapWidget()->SetInteractive(false);
            }
        }
        if(sel->kind == "cog")
        {
            if(FHUI::SecondaryButton(ICON_LC_DOWNLOAD "  Download whole file",ImVec2(bw,0)))
            {
                std::vector<std::string> res = openFileDialog({{"tif","GeoTIFF"}},true,false);
                if(!res.empty())
                {
                    std::string path = res[0];
                    if(std::filesystem::path(path).extension().empty())
                    {
                        path += ".tif";
                    }
                    FHDataSource copy = *sel;
                    Message("Downloading",copy.title,0);
                    GetCommandLog().Add("ui","DataSourceDownload(" + ScriptQuote(copy.id) + ", " + ScriptQuote(path) + ")",1);
                    FHRunInBackground([this, copy, path]()
                    {
                        std::string err;
                        bool ok = FHDownloadDataSource(copy,path,err);
                        UIPost([this, ok, err, path]()
                        {
                            Message(ok? "Downloaded" : "Download failed",ok? path : err,ok? 1 : 2);
                        });
                    },"reading data");
                }
            }
            ImGui::SameLine(0,6.0f * s);
            if(FHUI::SecondaryButton(ICON_LC_COPY "  Copy url",ImVec2(bw,0)))
            {
                ImGui::SetClipboardText(sel->source.c_str());
            }
        }
        FHUI::EndCard();
    }
    EndDrawer();
}

void FHShell::DrawSourceChart()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ImGui::SetNextWindowPos(ImVec2(m_MapMin.x + 16.0f * s,MapBottom() - 56.0f * s),ImGuiCond_Appearing,ImVec2(0.0f,1.0f));
    FHUI::CapNextWindow();
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(520.0f * s,280.0f * s)),ImGuiCond_Appearing);
    bool open = true;
    std::string title = m_SourceChartTitle + "###sourcechart";
    if(ImGui::Begin(title.c_str(),&open,ImGuiWindowFlags_NoCollapse))
    {
        if(m_SourceBusy)
        {
            FHUI::Spinner(ImGui::GetFontSize() * 0.4f);
            ImGui::SameLine();
            ImGui::TextColored(c.text_secondary,"Reading the values...");
        }else if(m_SourceValues.empty())
        {
            ImGui::TextColored(c.text_secondary,"No values here.");
        }else if(m_SourceValues.size() == 1)
        {
            ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
            ImGui::Text("%.6g",m_SourceValues[0]);
            ImGui::PopFont();
        }else if(ImPlot::BeginPlot("##sv",ImVec2(-1,-ImGui::GetFrameHeightWithSpacing()),ImPlotFlags_NoLegend | ImPlotFlags_NoMenus))
        {
            std::vector<double> xs;
            std::vector<const char *> ticks;
            for(size_t i = 0; i < m_SourceValues.size(); i++)
            {
                xs.push_back((double)(i));
                ticks.push_back(m_SourceLabels[i].c_str());
            }
            ImPlot::SetupAxes(nullptr,nullptr,ImPlotAxisFlags_AutoFit,ImPlotAxisFlags_AutoFit);
            if(m_SourceValues.size() <= 16)
            {
                ImPlot::SetupAxisTicks(ImAxis_X1,xs.data(),(int)(xs.size()),ticks.data());
            }
            ImPlotSpec spec;
            spec.FillColor = c.accent;
            spec.LineColor = c.accent;
            ImPlot::PlotBars("##bars",xs.data(),m_SourceValues.data(),(int)(xs.size()),0.6,spec);
            ImPlot::EndPlot();
        }
        if(!m_SourceValues.empty() && ImGui::SmallButton(ICON_LC_COPY " Copy values"))
        {
            std::string t;
            for(size_t i = 0; i < m_SourceValues.size(); i++)
            {
                t += m_SourceLabels[i] + "\t" + std::to_string(m_SourceValues[i]) + "\n";
            }
            ImGui::SetClipboardText(t.c_str());
        }
    }
    ImGui::End();
    if(!open)
    {
        m_ShowSourceChart = false;
    }
}

// --- climate and extremes at a point ------------------------------------------------------------------------------------

void FHShell::ClimateAt(double lon, double lat)
{
    if(m_ClimateBusy)
    {
        return;
    }
    std::string problem = m_ClimateHazard == "forecast"? std::string() : FHAccessProblem("the climate statistics",FHAccessNeed::Data);
    if(!problem.empty())
    {
        Message("Not signed in",problem,2);
        return;
    }
    m_ClimateBusy = true;
    std::string hz = m_ClimateHazard;
    std::ostringstream o;
    o.precision(10);
    o << "ClimateStats(" << ScriptQuote(hz) << ", " << lon << ", " << lat << ")";
    GetCommandLog().Add("ui",o.str(),1);
    FHRunInBackground([this, hz, lon, lat]()
    {
        auto r = std::make_shared<FHClimateResult>(FHClimateAt(hz,lon,lat));
        UIPost([this, r]()
        {
            m_ClimateBusy = false;
            m_Climate = r;
        });
    },"a lookup of a hazard at a place");
}

void FHShell::DrawClimate()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    if(!BeginDrawer("Climate and extremes",ICON_LC_THERMOMETER))
    {
        EndDrawer();
        return;
    }
    static const char * ids[] = {"climate","wind","heat","hail","discharge","rain","forecast"};
    int cur = 0;
    for(int i = 0; i < 7; i++)
    {
        if(m_ClimateHazard == ids[i]) cur = i;
    }
    int n = FHSegmented("##climhz",{"Climate","Wind","Heat","Hail","Rivers","Rain","Forecast"},cur);
    if(n >= 0 && n != cur)
    {
        m_ClimateHazard = ids[n];
        if(m_Climate)
        {
            ClimateAt(m_Climate->lon,m_Climate->lat);
        }
    }
    ImGui::Spacing();
    bool probing = m_MapTool == MapTool::Probe && m_ProbeClimate;
    if(probing? FHUI::PrimaryButton(ICON_LC_CROSSHAIR "  Click on the map...",ImVec2(-1,0)) : FHUI::SecondaryButton(ICON_LC_MAP_PIN "  Pick a place on the map",ImVec2(-1,0)))
    {
        m_MapTool = probing? MapTool::Navigate : MapTool::Probe;
        m_ProbeClimate = !probing;
        m_ProbeSource.clear();
        m_Window->GetMapWidget()->SetInteractive(probing);
    }
    ImGui::Spacing();
    ImGui::BeginChild("##climbody");
    if(m_ClimateBusy)
    {
        FHUI::Spinner(ImGui::GetFontSize() * 0.4f);
        ImGui::SameLine();
        ImGui::TextColored(c.text_secondary,"Reading the statistics...");
    }else if(!m_Climate)
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"Pick a place (or right click on the map) to see the climate, the extremes and the climate change there. Uses the climate data of your FastHazard account.");
        ImGui::PopTextWrapPos();
        std::string problem = FHAccessProblem("the climate statistics",FHAccessNeed::Data);
        if(!problem.empty())
        {
            ImGui::Spacing();
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.warning,"%s  %s",ICON_LC_LOCK,problem.c_str());
            ImGui::PopTextWrapPos();
            if(FHUI::SecondaryButton(ICON_LC_CIRCLE_USER "  Sign in"))
            {
                ShowDrawer(Drawer::Account);
            }
        }
    }else
    {
        const FHClimateResult & r = *m_Climate;
        ImGui::TextColored(c.text_secondary,"%.4f, %.4f",r.lat,r.lon);
        if(!r.error.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.error,"%s",r.error.c_str());
            ImGui::PopTextWrapPos();
        }
        for(const auto & f : r.facts)
        {
            FHUI::BeginCard(f.first.c_str());
            ImGui::TextColored(c.text_secondary,"%s",f.first.c_str());
            ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
            ImGui::TextUnformatted(f.second.c_str());
            ImGui::PopFont();
            FHUI::EndCard();
        }
        for(size_t k = 0; k < r.charts.size(); k++)
        {
            const FHClimateChart & ch = r.charts[k];
            FHUI::SectionHeader(ch.title.c_str());
            std::string id = "climchart" + std::to_string(k);
            FHDrawChart(id.c_str(),ch,230.0f * s);
            ImGui::Spacing();
        }
        //the Chicago design storm from the IDF curves (as on the website)
        if(r.hazard == "rain" && !r.charts.empty())
        {
            auto idf = FHIdfFromChart(r.charts[0]);
            if(!idf.empty())
            {
                FHUI::SectionHeader("Design storm (Chicago)");
                std::vector<double> rps;
                std::vector<std::string> labels;
                for(const auto & kv : idf) { rps.push_back(kv.first); labels.push_back(std::to_string((int)(kv.first)) + " years"); }
                m_StormRp = std::clamp(m_StormRp,0,(int)(rps.size()) - 1);
                std::vector<const char *> lp;
                for(const std::string & l : labels) lp.push_back(l.c_str());
                ImGui::TextColored(c.text_secondary,"Return period");
                ImGui::SetNextItemWidth(-1);
                ImGui::Combo("##stormrp",&m_StormRp,lp.data(),(int)(lp.size()));
                ImGui::TextColored(c.text_secondary,"Duration (hours)");
                ImGui::SetNextItemWidth(-1);
                ImGui::SliderFloat("##stormdur",&m_StormHours,0.5f,72.0f,"%.1f h");
                ImGui::TextColored(c.text_secondary,"Time step (minutes)");
                ImGui::SetNextItemWidth(-1);
                ImGui::SliderFloat("##stormstep",&m_StormStep,1.0f,60.0f,"%.0f min");
                ImGui::TextColored(c.text_secondary,"Position of the peak");
                ImGui::SetNextItemWidth(-1);
                ImGui::SliderFloat("##stormpeak",&m_StormPeak,0.05f,0.95f,"%.2f");
                const auto & curve = idf[rps[(size_t)(m_StormRp)]];
                FHSherman sh = FHFitSherman(curve.first,curve.second);
                FHDesignStorm d = FHChicagoStorm(sh,m_StormHours,m_StormStep,m_StormPeak);
                d.rp = rps[(size_t)(m_StormRp)];
                FHUI::BeginCard("storm");
                ImGui::TextColored(c.text_secondary,"Total %.1f mm, peak %.1f mm/h",d.total,d.peak);
                ImGui::TextColored(c.text_disabled,"i(t) = %.2f / (t + %.3f)^%.3f   R2 %.3f",sh.a,sh.b,sh.n,sh.r2);
                FHUI::EndCard();
                FHDrawChart("##stormchart",FHDesignStormChart(d),220.0f * s);
                std::string csv = FHDesignStormCsv(d);
                if(FHUI::SecondaryButton(ICON_LC_COPY "  Copy table"))
                {
                    ImGui::SetClipboardText(csv.c_str());
                    Message("Copied","The hyetograph is on the clipboard (CSV)",0);
                }
                ImGui::SameLine();
                if(FHUI::SecondaryButton(ICON_LC_SAVE "  Save CSV"))
                {
                    std::string wd = GetUIScriptHost().get_working_dir? GetUIScriptHost().get_working_dir() : std::string(".");
                    std::string f = (std::filesystem::path(wd) / ("chicago_storm_" + std::to_string((int)(d.rp)) + "y_" + std::to_string((int)(std::lround(m_StormHours))) + "h.csv")).string();
                    std::ofstream of(f);
                    of << csv;
                    Message("Saved",f,0);
                }
                ImGui::SameLine();
                ImGui::Checkbox("Table",&m_StormTable);
                if(m_StormTable && ImGui::BeginTable("##stormtab",4,ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_ScrollY,ImVec2(-1,200.0f * s)))
                {
                    ImGui::TableSetupColumn("min");
                    ImGui::TableSetupColumn("mm/h");
                    ImGui::TableSetupColumn("mm");
                    ImGui::TableSetupColumn("total");
                    ImGui::TableHeadersRow();
                    for(const FHHyetoStep & st : d.steps)
                    {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn(); ImGui::Text("%.0f",st.t_min);
                        ImGui::TableNextColumn(); ImGui::Text("%.2f",st.intensity);
                        ImGui::TableNextColumn(); ImGui::Text("%.2f",st.depth);
                        ImGui::TableNextColumn(); ImGui::Text("%.1f",st.cum);
                    }
                    ImGui::EndTable();
                }
            }
        }
    }
    ImGui::EndChild();
    EndDrawer();
}

// --- file browser drawer, save layer as, and raster/vector processing modals ---------------------------------------------

void FHShell::DrawFiles()
{
    if(!BeginDrawer("Files", ICON_LC_FOLDER))
    {
        EndDrawer();
        return;
    }
    std::string cur_wd = GetUIScriptHost().get_working_dir ? GetUIScriptHost().get_working_dir() : std::string();
    m_FileBrowser.working_dir_hint = cur_wd;
    if(m_FileBrowser.current_dir.empty() && !cur_wd.empty())
    {
        m_FileBrowser.SetDirectory(cur_wd);
    }
    if(m_FileBrowser.filters.empty())
    {
        m_FileBrowser.filters = {
            {"", "All files"},
            {".tif;.tiff;.img;.asc;.map;.vrt", "Rasters"},
            {".gpkg;.shp;.geojson;.json;.kml;.pmtiles;.mbtiles", "Vectors & tiles (PMTiles, MBTiles)"},
            {".as", "AngelScript (.as)"}
        };
    }
    m_FileBrowser.on_reveal = [this](const std::string & p)
    {
        m_Window->Command("RevealInExplorer(" + ScriptQuote(p) + ")");
    };
    m_FileBrowser.on_set_working_dir = [this](const std::string & dir)
    {
        m_Window->Command("SetScriptWorkingDir(" + ScriptQuote(dir) + ")");
    };
    m_FileBrowser.on_inspect = [this](const std::string & file)
    {
        OpenStructure(file);
    };
    m_FileBrowser.on_confirm = [this](const std::string & file)
    {
        m_Window->Command("OpenFile(" + ScriptQuote(file) + ")");
    };
    m_FileBrowser.DrawInline(0.0f);
    EndDrawer();
}

struct FHFormatChoice
{
    const char * label;
    const char * driver;
    const char * ext;
};

static const FHFormatChoice s_RasterFormats[] = {
    {"GeoTIFF (.tif)", "GTiff", ".tif"},
    {"Cloud Optimized GeoTIFF (.tif)", "COG", ".tif"},
    {"Erdas Imagine (.img)", "HFA", ".img"},
    {"ASCII Grid (.asc)", "AAIGrid", ".asc"},
    {"PCRaster (.map)", "PCRaster", ".map"},
    {"SAGA Grid (.sdat)", "SAGA", ".sdat"},
    {"GDAL VRT (.vrt)", "VRT", ".vrt"},
    {"PNG (.png)", "PNG", ".png"}
};

static const FHFormatChoice s_VectorFormats[] = {
    {"GeoPackage (.gpkg)", "GPKG", ".gpkg"},
    {"ESRI Shapefile (.shp)", "ESRI Shapefile", ".shp"},
    {"GeoJSON (.geojson)", "GeoJSON", ".geojson"},
    {"KML (.kml)", "KML", ".kml"},
    {"GML (.gml)", "GML", ".gml"},
    {"PMTiles (.pmtiles)", "PMTILES", ".pmtiles"}
};

void FHShell::OpenSaveLayerModal(const std::string & layer_name, bool is_vector)
{
    m_SaveLayerName = layer_name;
    m_SaveLayerIsVector = is_vector;
    m_SaveLayerFormatIdx = 0;
    std::string wd = GetUIScriptHost().get_working_dir ? GetUIScriptHost().get_working_dir() : std::string();
    std::string safe = layer_name;
    for(char & ch : safe)
    {
        if(ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' || ch == '<' || ch == '>' || ch == '|') ch = '_';
    }
    const char * ext = is_vector ? s_VectorFormats[0].ext : s_RasterFormats[0].ext;
    std::string full = wd.empty() ? (safe + ext) : (wd + (wd.back() == '/' || wd.back() == '\\' ? "" : "/") + safe + ext);
    snprintf(m_SaveLayerPath, sizeof(m_SaveLayerPath), "%s", full.c_str());
    m_SaveLayerOpen = true;
}

// --- projects ------------------------------------------------------------------------------------------------------------

void FHShell::OpenProjectDialog(int kind)
{
    if(kind == 2)
    {
        std::vector<std::string> f = openFileDialog({{"fhproj","FastHazard project"},{"*","All files"}},false,false);
        if(f.empty())
        {
            return;
        }
        std::snprintf(m_ProjPath,sizeof(m_ProjPath),"%s",f[0].c_str());
        std::snprintf(m_ProjRoot,sizeof(m_ProjRoot),"%s",std::filesystem::path(f[0]).parent_path().string().c_str());
    }else
    {
        std::string cur = m_Window->m_ProjectFile;
        if(cur.empty())
        {
            std::string wd = GetUIScriptHost().get_working_dir? GetUIScriptHost().get_working_dir() : std::string();
            cur = (std::filesystem::path(wd) / "project.fhproj").string();
        }
        std::snprintf(m_ProjPath,sizeof(m_ProjPath),"%s",cur.c_str());
    }
    m_Window->m_ProjectMissing.clear();
    m_ProjectDialog = kind;
    m_ProjectDialogOpen = true;
}

void FHShell::SaveProjectNow()
{
    if(m_Window->m_ProjectFile.empty())
    {
        OpenProjectDialog(1);
        return;
    }
    m_Window->Command("MapProjectSave(" + ScriptQuote(m_Window->m_ProjectFile) + ", " + (m_ProjRelative? "true" : "false") + ", " + (m_ProjSaveData? "true" : "false") + ")");
    Message("Project saved",m_Window->m_ProjectFile,1);
}

void FHShell::DrawProjectDialog()
{
    if(m_ProjectDialogOpen)
    {
        ImGui::OpenPopup("Project");
        m_ProjectDialogOpen = false;
    }
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    if(!FHBeginDialog("Project",560.0f))
    {
        return;
    }
    bool save = m_ProjectDialog == 1;
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted(save? ICON_LC_SAVE "  Save the project" : ICON_LC_FOLDER_OPEN "  Open a project");
    ImGui::PopFont();
    ImGui::TextColored(c.text_secondary,"%s",save? "The layers with their files, order and styles, the view, the background map, the working folder and the open scripts." :
                                                   "Files are looked for relative to the root folder, then as stored, then by their name in the root folder and its subfolders.");
    FHDialogLabel("Project file");
    ImGui::SetNextItemWidth(-96.0f * s);
    ImGui::InputText("##projpath",m_ProjPath,sizeof(m_ProjPath));
    ImGui::SameLine();
    if(FHUI::SecondaryButton("Browse...",ImVec2(88.0f * s,0)))
    {
        std::vector<std::string> f = openFileDialog({{"fhproj","FastHazard project"},{"*","All files"}},save,false);
        if(!f.empty())
        {
            std::string p = f[0];
            if(save && std::filesystem::path(p).extension().empty()) p += ".fhproj";
            std::snprintf(m_ProjPath,sizeof(m_ProjPath),"%s",p.c_str());
            if(!save) std::snprintf(m_ProjRoot,sizeof(m_ProjRoot),"%s",std::filesystem::path(p).parent_path().string().c_str());
        }
    }
    if(save)
    {
        ImGui::Spacing();
        ImGui::Checkbox("Relative paths (move or copy the project folder with its data)",&m_ProjRelative);
        ImGui::Checkbox("Save data without a file (results of tools) next to the project",&m_ProjSaveData);
    }else
    {
        FHDialogLabel("Root folder","Where the files of the project are looked for; choose another folder when the project was moved or comes from another computer");
        ImGui::SetNextItemWidth(-96.0f * s);
        ImGui::InputText("##projroot",m_ProjRoot,sizeof(m_ProjRoot));
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Choose...",ImVec2(88.0f * s,0)))
        {
            std::vector<std::string> d = openFolderDialog(false,false);
            if(!d.empty())
            {
                std::snprintf(m_ProjRoot,sizeof(m_ProjRoot),"%s",d[0].c_str());
            }
        }
        ImGui::Spacing();
        ImGui::Checkbox("Replace the layers that are on the map",&m_ProjReplace);
        //the files that were not found the last time: another root folder can be tried
        const std::vector<std::string> & miss = m_Window->m_ProjectMissing;
        if(!miss.empty())
        {
            ImGui::Spacing();
            ImGui::TextColored(c.error,"%d files were not found; choose another root folder and open again:",(int)(miss.size()));
            ImGui::BeginChild("##projmiss",ImVec2(-1.0f,std::min(140.0f * s,(float)(miss.size()) * ImGui::GetTextLineHeightWithSpacing() + 8.0f * s)),true);
            for(const std::string & m : miss)
            {
                ImGui::TextUnformatted(m.c_str());
            }
            ImGui::EndChild();
        }
    }
    int act = FHDialogButtons(save? ICON_LC_SAVE "  Save" : ICON_LC_FOLDER_OPEN "  Open",m_ProjPath[0] != 0);
    bool close = act == 2;
    if(act == 1 && save)
    {
        m_Window->Command("MapProjectSave(" + ScriptQuote(m_ProjPath) + ", " + (m_ProjRelative? "true" : "false") + ", " + (m_ProjSaveData? "true" : "false") + ")");
        Message("Project saved",m_ProjPath,1);
        close = true;
    }else if(act == 1)
    {
        m_Window->m_ProjectMissing.clear();
        std::string root = m_ProjRoot;
        if(root == std::filesystem::path(m_ProjPath).parent_path().string())
        {
            root.clear();
        }
        m_Window->Command("MapProjectOpen(" + ScriptQuote(m_ProjPath) + ", " + ScriptQuote(root) + ", " + (m_ProjReplace? "true" : "false") + ")");
        // the dialog stays open a moment: when files are missing they are listed; else it closes
        m_ProjectCheckFrames = 90;
    }
    if(!save && m_ProjectCheckFrames > 0)
    {
        m_ProjectCheckFrames--;
        if(m_ProjectCheckFrames == 0 && m_Window->m_ProjectMissing.empty())
        {
            close = true;
        }
    }
    if(close)
    {
        ImGui::CloseCurrentPopup();
    }
    FHEndDialog();
}

void FHShell::DrawSaveLayerModal()
{
    if(m_SaveLayerOpen)
    {
        ImGui::OpenPopup("Save Layer As");
        m_SaveLayerOpen = false;
    }
    float s = FHUI::Scale();
    if(FHBeginDialog("Save Layer As",520.0f))
    {
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        ImGui::TextUnformatted(m_SaveLayerName.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextColored(FHUI::Colors().text_secondary,"%s",m_SaveLayerIsVector ? "vector" : "raster");

        const FHFormatChoice * fmts = m_SaveLayerIsVector ? s_VectorFormats : s_RasterFormats;
        int nfmts = m_SaveLayerIsVector ? (int)(sizeof(s_VectorFormats) / sizeof(s_VectorFormats[0])) : (int)(sizeof(s_RasterFormats) / sizeof(s_RasterFormats[0]));
        if(m_SaveLayerFormatIdx < 0 || m_SaveLayerFormatIdx >= nfmts) m_SaveLayerFormatIdx = 0;

        FHDialogLabel("Format");
        if(ImGui::BeginCombo("##format", fmts[m_SaveLayerFormatIdx].label))
        {
            for(int i = 0; i < nfmts; i++)
            {
                bool sel = (i == m_SaveLayerFormatIdx);
                if(ImGui::Selectable(fmts[i].label, sel))
                {
                    m_SaveLayerFormatIdx = i;
                    std::filesystem::path p(m_SaveLayerPath);
                    p.replace_extension(fmts[i].ext);
                    snprintf(m_SaveLayerPath, sizeof(m_SaveLayerPath), "%s", p.string().c_str());
                }
            }
            ImGui::EndCombo();
        }

        FHDialogLabel("File");
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 96.0f * s);
        ImGui::InputText("##savepath", m_SaveLayerPath, sizeof(m_SaveLayerPath));
        ImGui::SameLine();
        if(FHUI::SecondaryButton("Browse...", ImVec2(88.0f * s, 0)))
        {
            std::string wd = GetUIScriptHost().get_working_dir ? GetUIScriptHost().get_working_dir() : std::string();
            m_FilePicker.working_dir_hint = wd;
            m_FilePicker.on_reveal = [this](const std::string & p){ m_Window->Command("RevealInExplorer(" + ScriptQuote(p) + ")"); };
            m_FilePicker.on_confirm = [this](const std::string & p)
            {
                snprintf(m_SaveLayerPath, sizeof(m_SaveLayerPath), "%s", p.c_str());
            };
            std::filesystem::path cur(m_SaveLayerPath);
            m_FilePicker.OpenPicker(FHFileBrowser::Mode::SaveFile, "Choose Output File", cur.parent_path().string(), cur.filename().string(), {{fmts[m_SaveLayerFormatIdx].ext, fmts[m_SaveLayerFormatIdx].label}, {"", "All files"}});
        }

        m_FilePicker.DrawModal();

        int act = FHDialogButtons(ICON_LC_SAVE "  Save",m_SaveLayerPath[0] != 0);
        if(act == 1)
        {
            std::string cmd = "SaveLayerAs(" + ScriptQuote(m_SaveLayerName) + ", " + ScriptQuote(m_SaveLayerPath) + ", " + ScriptQuote(fmts[m_SaveLayerFormatIdx].driver) + ")";
            m_Window->Command(cmd);
        }
        if(act != 0)
        {
            ImGui::CloseCurrentPopup();
        }
        FHEndDialog();
    }
    (void)s;
}

void FHShell::OpenGeoToolModal(int kind, const std::string & src_layer)
{
    m_GeoToolKind = kind;
    m_GeoToolSrc = src_layer;
    if(m_GeoToolSrc.empty())
    {
        for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
        {
            if(l == m_Window->m_BaseLayer) continue;
            bool is_r = dynamic_cast<MapRasterLayer *>(l.get()) != nullptr;
            bool is_v = dynamic_cast<MapVectorLayer *>(l.get()) != nullptr;
            if((kind == 2 && is_r) || (kind == 3 && is_v) || ((kind == 0 || kind == 1) && (is_r || is_v)))
            {
                m_GeoToolSrc = l->GetName();
                break;
            }
        }
    }
    m_GeoToolTarget.clear();
    if(kind == 3)
    {
        for(const std::shared_ptr<UILayer> & l : m_Window->Layers())
        {
            if(l != m_Window->m_BaseLayer && dynamic_cast<MapRasterLayer *>(l.get()) != nullptr)
            {
                m_GeoToolTarget = l->GetName();
                break;
            }
        }
    }
    if(m_Area.GetSizeX() > 0.0 && m_Area.GetSizeY() > 0.0)
    {
        m_GeoToolAreaMode = 0;
        m_GeoToolBox[0] = m_Area.GetMinX();
        m_GeoToolBox[1] = m_Area.GetMinY();
        m_GeoToolBox[2] = m_Area.GetMaxX();
        m_GeoToolBox[3] = m_Area.GetMaxY();
    }
    else
    {
        m_GeoToolAreaMode = 1;
        BoundingBox vb;
        if(GetUIScriptHost().get_view && GetUIScriptHost().get_view(vb))
        {
            m_GeoToolBox[0] = vb.GetMinX();
            m_GeoToolBox[1] = vb.GetMinY();
            m_GeoToolBox[2] = vb.GetMaxX();
            m_GeoToolBox[3] = vb.GetMaxY();
        }
    }
    const char * suffix = kind == 0 ? "_warped" : (kind == 1 ? "_clipped" : (kind == 2 ? "_resampled" : "_rasterized"));
    snprintf(m_GeoToolOutName, sizeof(m_GeoToolOutName), "%s", (m_GeoToolSrc.empty() ? std::string("output") : m_GeoToolSrc + suffix).c_str());
    m_GeoToolOpen = true;
}

void FHShell::DrawGeoToolModal()
{
    static const char * kTitles[] = {"Reproject a layer", "Clip a layer", "Resample a raster", "Rasterize a vector layer"};
    static const char * kAbout[] = {"To another coordinate system, or to the grid of another layer.",
                                    "The part of the layer inside an area.",
                                    "Finer or coarser cells.",
                                    "The shapes on the cells of a raster."};
    const char * title = kTitles[std::clamp(m_GeoToolKind, 0, 3)];
    if(m_GeoToolOpen)
    {
        ImGui::OpenPopup(title);
        m_GeoToolOpen = false;
    }
    float s = FHUI::Scale();
    if(FHBeginDialog(title,460.0f))
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(FHUI::Colors().text_secondary,"%s",kAbout[std::clamp(m_GeoToolKind, 0, 3)]);
        ImGui::PopTextWrapPos();
        // Source layer selector
        std::vector<std::shared_ptr<UILayer>> all = m_Window->Layers();
        bool src_is_vec = false;
        FHDialogLabel("Layer");
        if(ImGui::BeginCombo("##src", m_GeoToolSrc.empty() ? "(choose a layer)" : m_GeoToolSrc.c_str()))
        {
            for(const std::shared_ptr<UILayer> & l : all)
            {
                if(l == m_Window->m_BaseLayer) continue;
                bool is_r = dynamic_cast<MapRasterLayer *>(l.get()) != nullptr;
                bool is_v = dynamic_cast<MapVectorLayer *>(l.get()) != nullptr;
                if(m_GeoToolKind == 2 && !is_r) continue;
                if(m_GeoToolKind == 3 && !is_v) continue;
                if(!is_r && !is_v) continue;
                bool sel = (l->GetName() == m_GeoToolSrc);
                if(ImGui::Selectable(l->GetName().c_str(), sel))
                {
                    m_GeoToolSrc = l->GetName();
                }
            }
            ImGui::EndCombo();
        }
        if(std::shared_ptr<UILayer> sl = m_Window->GetLayerByName(m_GeoToolSrc))
        {
            src_is_vec = (dynamic_cast<MapVectorLayer *>(sl.get()) != nullptr);
        }

        if(m_GeoToolKind == 0) // Warp
        {
            FHDialogLabel("Coordinate system (EPSG:4326), or the name of a layer","An EPSG code such as EPSG:32631, or the name of a layer on the map to take its coordinate system (and for rasters its grid)");
            {
                std::string crs = m_GeoToolTargetCRS;
                double vlon = NAN, vlat = NAN;
                ViewCenter(vlon,vlat);
                if(FHCrsPicker("##crs",crs,vlon,vlat))
                {
                    std::snprintf(m_GeoToolTargetCRS,sizeof(m_GeoToolTargetCRS),"%s",crs.c_str());
                }
            }
            if(!src_is_vec)
            {
                const char * interps[] = {"nearest", "bilinear", "cubic"};
                FHDialogLabel("Interpolation");
                ImGui::Combo("##interp", &m_GeoToolInterpIdx, interps, 3);
            }
        }
        else if(m_GeoToolKind == 1) // Clip
        {
            const char * modes[] = {"The drawn area", "The map view", "Coordinates (longitude and latitude)"};
            FHDialogLabel("Area");
            if(ImGui::Combo("##extent", &m_GeoToolAreaMode, modes, 3))
            {
                if(m_GeoToolAreaMode == 0 && (m_Area.GetSizeX() > 0.0 && m_Area.GetSizeY() > 0.0))
                {
                    m_GeoToolBox[0] = m_Area.GetMinX(); m_GeoToolBox[1] = m_Area.GetMinY();
                    m_GeoToolBox[2] = m_Area.GetMaxX(); m_GeoToolBox[3] = m_Area.GetMaxY();
                }
                else if(m_GeoToolAreaMode == 1)
                {
                    BoundingBox vb;
                    if(GetUIScriptHost().get_view && GetUIScriptHost().get_view(vb))
                    {
                        m_GeoToolBox[0] = vb.GetMinX(); m_GeoToolBox[1] = vb.GetMinY();
                        m_GeoToolBox[2] = vb.GetMaxX(); m_GeoToolBox[3] = vb.GetMaxY();
                    }
                }
            }
            if(m_GeoToolAreaMode == 2)
            {
                float hw = (ImGui::GetContentRegionAvail().x - 8.0f * s) * 0.5f;
                FHDialogLabel("West and east (longitude)");
                ImGui::SetNextItemWidth(hw);
                ImGui::InputDouble("##west", &m_GeoToolBox[0],0.0,0.0,"%.6f");
                ImGui::SameLine(0,8.0f * s);
                ImGui::SetNextItemWidth(hw);
                ImGui::InputDouble("##east", &m_GeoToolBox[2],0.0,0.0,"%.6f");
                FHDialogLabel("South and north (latitude)");
                ImGui::SetNextItemWidth(hw);
                ImGui::InputDouble("##south", &m_GeoToolBox[1],0.0,0.0,"%.6f");
                ImGui::SameLine(0,8.0f * s);
                ImGui::SetNextItemWidth(hw);
                ImGui::InputDouble("##north", &m_GeoToolBox[3],0.0,0.0,"%.6f");
            }
        }
        else if(m_GeoToolKind == 2) // Resample
        {
            FHDialogLabel("Scale (2: cells half the size, 0.5: twice the size)");
            ImGui::InputFloat("##scale", &m_GeoToolScale, 0.25f, 1.0f, "%.3f");
            const char * methods[] = {"nearest", "bilinear", "cubic"};
            FHDialogLabel("Method");
            ImGui::Combo("##method", &m_GeoToolInterpIdx, methods, 3);
        }
        else if(m_GeoToolKind == 3) // Rasterize
        {
            FHDialogLabel("Raster of which the grid is used");
            if(ImGui::BeginCombo("##target", m_GeoToolTarget.empty() ? "(choose a raster)" : m_GeoToolTarget.c_str()))
            {
                for(const std::shared_ptr<UILayer> & l : all)
                {
                    if(l == m_Window->m_BaseLayer || dynamic_cast<MapRasterLayer *>(l.get()) == nullptr) continue;
                    bool sel = (l->GetName() == m_GeoToolTarget);
                    if(ImGui::Selectable(l->GetName().c_str(), sel)) m_GeoToolTarget = l->GetName();
                }
                ImGui::EndCombo();
            }
            ImGui::Spacing();
            ImGui::Checkbox("One value for all shapes", &m_GeoToolBurn);
            if(m_GeoToolBurn)
            {
                FHDialogLabel("Value");
                ImGui::InputFloat("##burn", &m_GeoToolBurnVal);
            }else
            {
                FHDialogLabel("Attribute with the values");
                ImGui::InputText("##attr", m_GeoToolAttr, sizeof(m_GeoToolAttr));
            }
        }

        FHDialogLabel("Name of the result");
        ImGui::InputText("##out", m_GeoToolOutName, sizeof(m_GeoToolOutName));

        bool can_run = !m_GeoToolSrc.empty() && (m_GeoToolKind != 3 || !m_GeoToolTarget.empty());
        int act = FHDialogButtons(ICON_LC_PLAY "  Run",can_run);
        if(act == 2)
        {
            ImGui::CloseCurrentPopup();
        }
        if(act == 1)
        {
            std::string cmd;
            if(m_GeoToolKind == 0)
            {
                if(src_is_vec)
                {
                    cmd = "MapVectorWarp(" + ScriptQuote(m_GeoToolSrc) + ", " + ScriptQuote(m_GeoToolTargetCRS) + ", " + ScriptQuote(m_GeoToolOutName) + ")";
                }
                else
                {
                    const char * interps[] = {"nearest", "bilinear", "cubic"};
                    cmd = "MapRasterWarp(" + ScriptQuote(m_GeoToolSrc) + ", " + ScriptQuote(m_GeoToolTargetCRS) + ", " + ScriptQuote(interps[std::clamp(m_GeoToolInterpIdx,0,2)]) + ", " + ScriptQuote(m_GeoToolOutName) + ")";
                }
            }
            else if(m_GeoToolKind == 1)
            {
                std::string reg;
                if(m_GeoToolAreaMode == 1)
                {
                    reg = "MapView()";
                }
                else
                {
                    char buf[256];
                    snprintf(buf, sizeof(buf), "Region(%.7f, %.7f, %.7f, %.7f)", m_GeoToolBox[0], m_GeoToolBox[2], m_GeoToolBox[1], m_GeoToolBox[3]);
                    reg = buf;
                }
                cmd = std::string(src_is_vec ? "MapVectorClip(" : "MapRasterClip(") + ScriptQuote(m_GeoToolSrc) + ", " + reg + ", " + ScriptQuote(m_GeoToolOutName) + ")";
            }
            else if(m_GeoToolKind == 2)
            {
                const char * methods[] = {"nearest", "bilinear", "cubic"};
                char buf[64];
                snprintf(buf, sizeof(buf), "%.4f", std::max(0.01f, m_GeoToolScale));
                cmd = "MapRasterResample(" + ScriptQuote(m_GeoToolSrc) + ", " + std::string(buf) + ", " + ScriptQuote(methods[std::clamp(m_GeoToolInterpIdx,0,2)]) + ", " + ScriptQuote(m_GeoToolOutName) + ")";
            }
            else if(m_GeoToolKind == 3)
            {
                char buf[64];
                snprintf(buf, sizeof(buf), "%.4f", m_GeoToolBurnVal);
                cmd = "MapRasterize(" + ScriptQuote(m_GeoToolSrc) + ", " + ScriptQuote(m_GeoToolTarget) + ", " + ScriptQuote(m_GeoToolAttr) + ", " + (m_GeoToolBurn ? "true" : "false") + ", " + std::string(buf) + ", " + ScriptQuote(m_GeoToolOutName) + ")";
            }
            if(!cmd.empty()) m_Window->Command(cmd);
            ImGui::CloseCurrentPopup();
        }
        FHEndDialog();
    }
}
// --- custom options and the custom simulation ---------------------------------------------------------------------------

// options of the model added by searching: the added ones (with their value and a button to remove them) and a field
// that finds options by name or by what they do (the explanation shows in the list and as tooltip)
void FHShell::DrawOptionSearch(ToolForm & owner, ToolForm & opts, const std::set<std::string> & exclude, const char * hint)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    for(size_t i = 0; i < owner.added.size(); i++)
    {
        const std::string name = owner.added[i];
        const ToolParam * p = opts.tool.Param(name);
        if(p == nullptr || exclude.count(name) > 0)
        {
            // an option shown elsewhere in the form, as in the categories of the hazard forms
            continue;
        }
        ImGui::PushID(name.c_str());
        FHUI::BeginCard("##opt");
        DrawField(*p,opts.fields[name]);
        if(ImGui::SmallButton(ICON_LC_X " Remove"))
        {
            //back to the value of the model
            FormField f;
            f.text = p->default_value;
            f.set = !p->default_value.empty();
            std::string d = FHLower(p->default_value);
            f.flag = d == "true" || d == "1" || d == "yes";
            opts.fields[name] = f;
            owner.added.erase(owner.added.begin() + (long)(i));
            i--;
        }
        ImGui::SameLine();
        ImGui::TextColored(c.text_disabled,"-%s",name.c_str());
        FHUI::EndCard();
        ImGui::PopID();
    }
    ImGui::PushID(&owner);
    FHUI::SearchField("##addopt",owner.opt_search,hint);
    if(!owner.opt_search.empty())
    {
        std::vector<const ToolParam *> found;
        for(const ToolParam & p : opts.tool.params)
        {
            if(exclude.count(p.name) > 0 || std::find(owner.added.begin(),owner.added.end(),p.name) != owner.added.end())
            {
                continue;
            }
            if(FHMatches(p.name + " " + p.label + " " + p.description + " " + p.group,owner.opt_search))
            {
                found.push_back(&p);
            }
        }
        float row = ImGui::GetTextLineHeightWithSpacing() * 2.2f;
        float h = std::min(6.0f,(float)(std::max<size_t>(1,found.size()))) * row + 8.0f * s;
        ImGui::BeginChild("##optresults",ImVec2(0,h),ImGuiChildFlags_Borders);
        if(found.empty())
        {
            ImGui::TextColored(c.text_secondary,"No option matches \"%s\"",owner.opt_search.c_str());
        }
        for(size_t k = 0; k < found.size() && k < 60; k++)
        {
            const ToolParam * p = found[k];
            ImGui::PushID(p->name.c_str());
            ImVec2 pos = ImGui::GetCursorScreenPos();
            bool clicked = ImGui::Selectable("##pick",false,0,ImVec2(0,row - 4.0f * s));
            bool hovered = ImGui::IsItemHovered();
            ImDrawList * dl = ImGui::GetWindowDrawList();
            std::string title = (p->label.empty()? FHPrettyName(p->name) : p->label) + "   -" + p->name;
            dl->AddText(FHUI::Font(FHUI::FontBold),ImGui::GetFontSize(),ImVec2(pos.x + 4.0f * s,pos.y + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text),title.c_str());
            std::string d = FHFirstSentence(p->description,90);
            dl->AddText(ImVec2(pos.x + 4.0f * s,pos.y + 4.0f * s + ImGui::GetFontSize()),ImGui::ColorConvertFloat4ToU32(c.text_secondary),d.c_str());
            if(hovered && !p->description.empty())
            {
                ImGui::BeginTooltip();
                ImGui::PushTextWrapPos(380.0f * s);
                ImGui::TextUnformatted(p->description.c_str());
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
            if(clicked)
            {
                owner.added.push_back(p->name);
                FormField & f = opts.fields[p->name];
                f.set = true;
                if(p->type == ParamType::Bool)
                {
                    //a switch of the model is added to turn it on
                    f.flag = true;
                }
                owner.opt_search.clear();
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
    }
    ImGui::PopID();
}

// the command line arguments of the added options (for the automatic hazard: they override its setup)
std::string FHShell::OptionArguments(const ToolForm & owner, const ToolForm & opts)
{
    std::string a;
    for(const std::string & name : owner.added)
    {
        const ToolParam * p = opts.tool.Param(name);
        auto it = opts.fields.find(name);
        if(p == nullptr || it == opts.fields.end())
        {
            continue;
        }
        const FormField & f = it->second;
        if(p->type == ParamType::Bool)
        {
            if(f.flag)
            {
                a += " -" + name;
            }
            continue;
        }
        std::string v;
        FHShapeSpec spec = FHGetShapeSpec(*p);
        if(spec.is_shape && (!f.shape_source.empty() || !f.shape_points.empty()))
        {
            v = FHMaterializeShapeField(*p,f.shape_source,f.shape_attr_map,f.shape_points,spec);
        }else
        {
            v = f.text;
        }
        if(v.empty())
        {
            continue;
        }
        bool file = p->type == ParamType::File || p->type == ParamType::SaveFile || spec.is_shape;
        if(file && v.find(' ') != std::string::npos && v.front() != '"')
        {
            v = "\"" + v + "\"";
        }
        a += " -" + name + " " + v;
    }
    return a;
}

// the guided form of a custom simulation: the elevation model, the rainfall and the discharge boundary conditions (as the
// custom setup of the website), the outputs, and any other option of the model by searching
void FHShell::DrawCustomSimulation(ToolForm & host)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ToolForm & cf = *host.custom_form;
    //(the menus of its fields read this form: its elevation, duration and return period)
    struct OwnerScope
    {
        ToolForm *& slot;
        ToolForm * before;
        OwnerScope(ToolForm *& sl, ToolForm * f) : slot(sl), before(sl) { slot = f; }
        ~OwnerScope() { slot = before; }
    } owner_scope(m_FieldOwner,&cf);
    auto note = [&](const char * t)
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.text_secondary,"%s",t);
        ImGui::PopTextWrapPos();
    };
    int sec = 1;
    auto header = [&](const char * t)
    {
        std::string h = std::to_string(sec++) + ". " + t;
        ImGui::Spacing();
        FHUI::SectionHeader(h.c_str());
    };
    std::set<std::string> shown = {"dem","rain","dur","shape","rain_dt","bcond","load_outputs","extra_arguments","autohazard","autoscenario"};

    //the elevation model
    header("Elevation model");
    if(const ToolParam * p = cf.tool.Param("dem"))
    {
        ToolParam q = *p;
        q.label = "Elevation model (GeoTIFF)";
        q.optional = false;
        DrawField(q,cf.fields["dem"]);
    }
    note("Sets the area and the resolution of the simulation. Land use, soils and other inputs are downloaded for it unless you give them below.");

    //rainfall and discharge (the flood model)
    bool flood = cf.tool.Param("rain") != nullptr && cf.tool.Param("dur") != nullptr && cf.tool.Param("shape") != nullptr;
    if(flood)
    {
        header("Rainfall");
        int m = FHSegmented("##rainmode",{"None","Event","Map","Series","Maps"},host.rain_mode);
        if(m >= 0)
        {
            host.rain_mode = m;
        }
        ImGui::Spacing();
        auto labeled = [](ToolParam p, const char * label){ p.label = label; return p; };
        static const ToolParam p_int = labeled(ParamNumber("__rain_i","Rainfall intensity in mm per hour (the peak of the event for shapes other than flat)",50.0,0.0,1000.0,"mm/h"),"Rainfall intensity");
        static const ToolParam p_dur = labeled(ParamNumber("__dur","Duration of the rainfall event in hours",3.0,0.0,1000.0,"h"),"Duration");
        static const ToolParam p_shape = labeled(ParamChoice("__shape","Shape of the event in time: flat (constant), triangular (a peak in the middle) or quadratic (a sharper peak)",{"Flat","Triangular","Quadratic"},"Flat"),"Shape in time");
        static const ToolParam p_map = labeled(ParamFile("__rain_map","Rainfall intensity map in mm per hour (a GeoTIFF; with several bands every band is a time step)","tif;tiff"),"Rainfall map");
        static const ToolParam p_csv = labeled(ParamFile("__rain_csv","Time series as csv: per line the time in hours and the intensity in mm per hour (or the time and a GeoTIFF of the intensity)","csv;txt"),"Rainfall time series");
        static const ToolParam p_step = labeled(ParamNumber("__rain_step","Time between the maps in hours",1.0,0.001,1000.0,"h"),"Time between the maps");
        auto ensure = [&](const ToolParam & p)
        {
            FormField & f = cf.fields[p.name];
            if(!f.set && f.text.empty())
            {
                f.text = p.default_value;
                f.set = true;
            }
            return &f;
        };
        if(host.rain_mode == 0)
        {
            note("No rainfall: only the discharge boundary conditions and other sources bring water.");
        }else if(host.rain_mode == 1)
        {
            DrawField(p_int,*ensure(p_int));
            DrawField(p_dur,*ensure(p_dur));
            DrawField(p_shape,*ensure(p_shape));
        }else if(host.rain_mode == 2)
        {
            DrawField(p_map,cf.fields[p_map.name]);
            DrawField(p_dur,*ensure(p_dur));
            DrawField(p_shape,*ensure(p_shape));
        }else if(host.rain_mode == 3)
        {
            DrawField(p_csv,cf.fields[p_csv.name]);
            //a preview of the time series
            std::string path = cf.fields[p_csv.name].text;
            if(!path.empty())
            {
                static std::string s_path;
                static FHChart s_chart;
                static bool s_ok = false;
                if(path != s_path)
                {
                    s_path = path;
                    std::ifstream in(path);
                    std::stringstream ss;
                    ss << in.rdbuf();
                    std::string txt = ss.str();
                    //a header line for the chart
                    std::string first = txt.substr(0,txt.find('\n'));
                    bool header_line = !first.empty() && (std::isalpha((unsigned char)(first[0])) != 0);
                    std::string err;
                    s_ok = FHChartFromCsv("Rainfall",header_line? txt : "time (h),intensity (mm/h)\n" + txt,"bars; ylabel=mm/h",s_chart,err) && !s_chart.series.empty() && s_chart.series[0].x.size() > 1;
                }
                if(s_ok)
                {
                    FHDrawChart("raincsv",s_chart,150.0f * s);
                }else
                {
                    note("A csv with GeoTIFF maps per time, or the file could not be read for a preview.");
                }
            }
        }else
        {
            if(FHUI::SecondaryButton(ICON_LC_PLUS "  Add rainfall maps"))
            {
                std::vector<std::string> files = openFileDialog({{"tif;tiff","GeoTIFF"},{"*","All files"}},false,true);
                host.rain_maps.insert(host.rain_maps.end(),files.begin(),files.end());
            }
            for(size_t k = 0; k < host.rain_maps.size(); k++)
            {
                ImGui::PushID((int)(k));
                if(ImGui::SmallButton(ICON_LC_X))
                {
                    host.rain_maps.erase(host.rain_maps.begin() + (long)(k));
                    ImGui::PopID();
                    break;
                }
                ImGui::SameLine();
                std::string fn = std::filesystem::path(host.rain_maps[k]).filename().string();
                ImGui::TextColored(c.text_secondary,"%d  %s",(int)(k + 1),fn.c_str());
                if(ImGui::IsItemHovered()) FHUI::ShowTooltip(host.rain_maps[k]);
                ImGui::PopID();
            }
            DrawField(p_step,*ensure(p_step));
            note("The maps are the rainfall intensity (mm per hour) one after the other, in the order of the list.");
        }

        header("Discharge boundary conditions");
        if(const ToolParam * p = cf.tool.Param("bcond"))
        {
            ToolParam q = *p;
            q.label = "Rivers and inflows";
            DrawField(q,cf.fields["bcond"]);
        }
        note("Points or lines with a discharge (m3/s) and optionally the drainage area (km2): a vector file, or click the points on the map. Without them, river inflows are found automatically from global discharge data.");
    }

    //outputs: the maps the model writes
    header("Outputs");
    std::vector<const ToolParam *> outs;
    for(const ToolParam & p : cf.tool.params)
    {
        std::string n = FHLower(p.name);
        if(p.type == ParamType::SaveFile || (n.size() > 3 && n.rfind("out") == n.size() - 3))
        {
            outs.push_back(&p);
            shown.insert(p.name);
        }
    }
    int nsel = 0;
    for(const ToolParam * p : outs)
    {
        if(!cf.fields[p->name].text.empty()) nsel++;
    }
    std::string ol = std::to_string(nsel) + " of " + std::to_string(outs.size()) + " outputs";
    if(ImGui::TreeNodeEx(ol.c_str(),ImGuiTreeNodeFlags_SpanAvailWidth))
    {
        for(const ToolParam * p : outs)
        {
            FormField & f = cf.fields[p->name];
            bool on = !f.text.empty();
            std::string label = FHFirstSentence(p->description.empty()? p->name : p->description,60);
            if(ImGui::Checkbox((label + "##" + p->name).c_str(),&on))
            {
                std::string file = p->name.size() > 3? p->name.substr(0,p->name.size() - 3) : p->name;
                bool table = p->description.find("csv") != std::string::npos || p->description.find("geojson") != std::string::npos;
                f.text = on? file + (table? (p->description.find("geojson") != std::string::npos? ".geojson" : ".csv") : ".tif") : std::string();
                f.set = on;
            }
            if(ImGui::IsItemHovered() && !p->description.empty()) FHUI::ShowTooltip("-" + p->name + ": " + p->description);
        }
        ImGui::TreePop();
    }

    //any other option
    header("Options");
    note("Add any option of the model by searching for it; it overrides what the model sets up itself.");
    DrawOptionSearch(cf,cf,shown,"Add an option: search by name or what it does");
}

// the values of the guided form into the options of the model, before the custom simulation starts
bool FHShell::PrepareCustomRun(ToolForm & host, std::string & err)
{
    ToolForm & cf = *host.custom_form;
    if(cf.tool.Param("dem") != nullptr && cf.fields["dem"].text.empty())
    {
        err = "Choose the elevation model (a GeoTIFF): it sets the area and the resolution of the simulation";
        return false;
    }
    bool flood = cf.tool.Param("rain") != nullptr && cf.tool.Param("dur") != nullptr && cf.tool.Param("shape") != nullptr;
    if(flood)
    {
        auto set = [&](const std::string & n, const std::string & v){ FormField & f = cf.fields[n]; f.text = v; f.set = !v.empty(); };
        auto get = [&](const std::string & n, const std::string & def){ auto it = cf.fields.find(n); return it == cf.fields.end() || it->second.text.empty()? def : it->second.text; };
        std::string shape = get("__shape","Flat");
        std::string sh = shape == "Triangular"? "1" : (shape == "Quadratic"? "2" : "0");
        set("rain","");
        set("dur","");
        set("shape","");
        set("rain_dt","");
        if(host.rain_mode == 0)
        {
            set("rain","0");
        }else if(host.rain_mode == 1)
        {
            set("rain",get("__rain_i","50"));
            set("dur",get("__dur","3"));
            set("shape",sh);
        }else if(host.rain_mode == 2)
        {
            if(get("__rain_map","").empty())
            {
                err = "Choose the rainfall map";
                return false;
            }
            set("rain",get("__rain_map",""));
            set("dur",get("__dur","3"));
            set("shape",sh);
        }else if(host.rain_mode == 3)
        {
            if(get("__rain_csv","").empty())
            {
                err = "Choose the csv file of the rainfall time series";
                return false;
            }
            set("rain",get("__rain_csv",""));
        }else
        {
            if(host.rain_maps.empty())
            {
                err = "Add the rainfall maps";
                return false;
            }
            //a csv with the time and the map of every step, as the model reads time series
            double step = std::atof(get("__rain_step","1").c_str());
            std::error_code ec;
            std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "fasthazard";
            std::filesystem::create_directories(dir,ec);
            std::filesystem::path csv = dir / ("rain_series_" + std::to_string((long long)(std::time(nullptr))) + ".csv");
            std::ofstream o(csv.string());
            for(size_t k = 0; k < host.rain_maps.size(); k++)
            {
                o << (double)(k) * step << "," << host.rain_maps[k] << "\n";
            }
            set("rain",csv.string());
        }
    }
    return true;
}

#endif
