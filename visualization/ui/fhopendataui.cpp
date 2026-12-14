// The Open data window (satellite catalogs, the open data of AWS, forecasts, live sensors) and the Portfolio window
// (hazard and damage for a list of addresses, kept as portfolio projects). The work is done by script functions
// (fhopendataapi.h), so every action is also a line in the console.
#include "../../common/defines.h"
#include "fhshell.h"
#include "fhui.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../uiscripthost.h"
#include "../fhparallel.h"
#include "../fhopendata.h"
#include "../fhportfolio.h"
#include "../fhsensors.h"
#include "../fhopendataapi.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "fhchart.h"
#include <set>
#include <thread>
#include <mutex>
#include <memory>
#include <filesystem>
#include "../../common/threading/background.h"

namespace
{

// the state of the window, shared with the threads that read the catalogs
struct FHOpenDataState
{
    std::mutex mutex;
    bool busy = false;
    std::string status;
    std::string error;
    //STAC
    int catalog = 0;
    std::vector<std::pair<std::string,std::string>> collections;
    std::set<std::string> chosen;
    std::string col_filter;
    std::string date_from, date_to;
    float cloud = 30.0f;
    std::vector<fhod::StacItem> items;
    int item = -1;
    std::string new_catalog;
    //AWS
    std::vector<fhod::AwsDataset> datasets;
    std::string aws_filter;
    int dataset = -1;
    std::string s3_path;
    std::string s3_region;
    std::vector<fhod::S3Entry> s3;
    std::string new_bucket;
    //forecasts
    int fc_source = 0;
    std::string fc_vars = "tp";
    std::string fc_steps = "0,24,48,72";
    std::string fc_run;
    //sensors
    int provider = 0;
    std::string filter;
    std::vector<fhsens::Reading> readings;
    bool auto_refresh = false;
    float refresh_min = 15.0f;
    double last_refresh = 0.0;
    int reading = -1;
    std::vector<std::pair<std::string,double>> series;
    std::string new_provider;
};

std::shared_ptr<FHOpenDataState> FHOpenData()
{
    static std::shared_ptr<FHOpenDataState> s = std::make_shared<FHOpenDataState>();
    return s;
}

// runs work on a thread, with the busy flag and the status
void FHOpenDataTask(const std::string & what, std::function<void(FHOpenDataState &, std::string &)> work)
{
    std::shared_ptr<FHOpenDataState> st = FHOpenData();
    {
        std::lock_guard<std::mutex> lock(st->mutex);
        if(st->busy) return;
        st->busy = true;
        st->status = what;
        st->error.clear();
    }
    FHRunInBackground([st, work]()
    {
        std::string err;
        try { work(*st,err); } catch(const std::exception & e) { err = e.what(); }
        std::lock_guard<std::mutex> lock(st->mutex);
        st->busy = false;
        st->status.clear();
        st->error = err;
    },"a download of open data");
}

std::string FHRegionText(const BoundingBox & b)
{
    char t[200];
    std::snprintf(t,sizeof(t),"Region(%.6f, %.6f, %.6f, %.6f)",b.GetMinX(),b.GetMaxX(),b.GetMinY(),b.GetMaxY());
    return t;
}

struct FHPortfolioState
{
    std::string name = "My portfolio";
    std::string addresses;
    int geocoder = 0;
    std::string value;
    int curve = 0;
    std::vector<std::pair<std::string,float>> hazards;
    int pick = 0;
    float rp = 100.0f;
    std::string output;
    std::string zero_rp;
};

FHPortfolioState & FHPortfolio()
{
    static FHPortfolioState s;
    return s;
}

} // namespace

// the area of the queries: the drawn area, else the view of the map
BoundingBox FHShell::QueryArea()
{
    if(m_ShowArea && m_Area.GetSizeX() > 0) return m_Area;
    BoundingBox v;
    if(m_Window->GetViewRegionWGS84(v)) return v;
    return BoundingBox(-180,180,-85,85);
}

void FHShell::OpenOpenData(int tab)
{
    m_OpenDataOpen = true;
    m_OpenDataTab = tab;
    m_OpenDataSelectTab = true;
}

void FHShell::DrawOpenData()
{
    if(!m_OpenDataOpen) return;
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    std::shared_ptr<FHOpenDataState> st = FHOpenData();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(760.0f * s,600.0f * s)),ImGuiCond_Appearing);
    if(!ImGui::Begin(ICON_LC_GLOBE "  Online data###opendata",&m_OpenDataOpen,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }
    BoundingBox area = QueryArea();
    std::string region = FHRegionText(area);
    std::unique_lock<std::mutex> lock(st->mutex);
    ImGui::TextColored(c.text_secondary,"Area: %s (%s)",m_ShowArea? "the drawn area" : "the view of the map",region.c_str());
    if(st->busy)
    {
        FHUI::Spinner(ImGui::GetFontSize() * 0.35f);
        ImGui::SameLine();
        ImGui::TextColored(c.text_secondary,"%s",st->status.c_str());
    }
    if(!st->error.empty())
    {
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.error,"%s",st->error.c_str());
        ImGui::PopTextWrapPos();
    }
    if(ImGui::BeginTabBar("##odtabs"))
    {
        const char * names[] = {ICON_LC_SATELLITE "  Satellites (STAC)",ICON_LC_CLOUD "  AWS open data",ICON_LC_CLOUD_RAIN "  Forecasts",ICON_LC_RADIO_TOWER "  Live sensors"};
        for(int t = 0; t < 4; t++)
        {
            ImGuiTabItemFlags fl = m_OpenDataSelectTab && m_OpenDataTab == t? ImGuiTabItemFlags_SetSelected : 0;
            if(!ImGui::BeginTabItem(names[t],nullptr,fl)) continue;
            if(!m_OpenDataSelectTab) m_OpenDataTab = t;
            ImGui::Spacing();
            if(t == 0)
            {
                //--- STAC ---
                std::vector<fhod::StacCatalog> & cats = fhod::Catalogs();
                st->catalog = std::clamp(st->catalog,0,(int)(cats.size()) - 1);
                ImGui::SetNextItemWidth(320.0f * s);
                if(ImGui::BeginCombo("Catalog",cats[(size_t)(st->catalog)].title.c_str()))
                {
                    for(size_t i = 0; i < cats.size(); i++)
                    {
                        if(ImGui::Selectable(cats[i].title.c_str(),(int)(i) == st->catalog)) { st->catalog = (int)(i); st->collections.clear(); st->chosen.clear(); st->items.clear(); }
                        FHUI::Tooltip((cats[i].url + "\n" + cats[i].note).c_str());
                    }
                    ImGui::EndCombo();
                }
                ImGui::SameLine();
                ImGui::TextColored(c.text_secondary,"%s",ICON_LC_INFO);
                FHUI::Tooltip(cats[(size_t)(st->catalog)].note.c_str());
                ImGui::SetNextItemWidth(320.0f * s);
                ImGui::InputTextWithHint("##newcat","https://... (another STAC API)",&st->new_catalog);
                ImGui::SameLine();
                if(FHUI::SecondaryButton("Add catalog") && !st->new_catalog.empty())
                {
                    m_Window->Command("StacAddCatalog(" + ScriptQuote(st->new_catalog) + ", " + ScriptQuote(st->new_catalog) + ")");
                    fhodapi::StacAddCatalog(st->new_catalog,st->new_catalog,"");
                    st->catalog = (int)(cats.size()) - 1;
                    st->new_catalog.clear();
                }
                std::string cat_id = cats[(size_t)(st->catalog)].id;
                if(st->collections.empty() && !st->busy)
                {
                    if(FHUI::SecondaryButton(ICON_LC_LIST "  Read the collections"))
                    {
                        lock.unlock();
                        FHOpenDataTask("Reading the collections",[cat_id](FHOpenDataState & S, std::string & err)
                        {
                            auto cols = fhod::Collections(cat_id,err);
                            std::lock_guard<std::mutex> l(S.mutex);
                            S.collections = cols;
                        });
                        lock.lock();
                    }
                }else
                {
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputTextWithHint("##colf",ICON_LC_SEARCH "  filter the collections (sentinel-2, landsat, dem, ...)",&st->col_filter);
                    ImGui::BeginChild("##cols",ImVec2(-1,110.0f * s),true);
                    std::string f = fhod::Lower(st->col_filter);
                    for(auto & col : st->collections)
                    {
                        if(!f.empty() && fhod::Lower(col.first + " " + col.second).find(f) == std::string::npos) continue;
                        bool on = st->chosen.count(col.first) > 0;
                        if(ImGui::Checkbox((col.second + "##" + col.first).c_str(),&on)) { if(on) st->chosen.insert(col.first); else st->chosen.erase(col.first); }
                        ImGui::SameLine();
                        ImGui::TextColored(c.text_disabled,"%s",col.first.c_str());
                    }
                    ImGui::EndChild();
                }
                ImGui::SetNextItemWidth(130.0f * s);
                ImGui::InputTextWithHint("##from","from 2024-06-01",&st->date_from);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(130.0f * s);
                ImGui::InputTextWithHint("##to","to 2024-06-30",&st->date_to);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(160.0f * s);
                ImGui::SliderFloat("##cloud",&st->cloud,0.0f,100.0f,"cloud < %.0f%%");
                ImGui::SameLine();
                ImGui::BeginDisabled(st->busy || st->chosen.empty());
                if(FHUI::PrimaryButton(ICON_LC_SEARCH "  Search"))
                {
                    std::string cols;
                    for(const std::string & x : st->chosen) cols += (cols.empty()? "" : ",") + x;
                    std::string dates = st->date_from.empty() && st->date_to.empty()? std::string() : (st->date_from.empty()? ".." : st->date_from) + "/" + (st->date_to.empty()? ".." : st->date_to);
                    double cl = st->cloud >= 99.9f? -1.0 : st->cloud;
                    m_Window->Command("StacSearch(" + ScriptQuote(cat_id) + ", " + ScriptQuote(cols) + ", " + region + ", " + ScriptQuote(dates) + (cl >= 0? ", \"cloud=" + std::to_string((int)(cl)) + "\"" : std::string()) + ")");
                    lock.unlock();
                    FHOpenDataTask("Searching",[cat_id, cols, area, dates, cl](FHOpenDataState & S, std::string & err)
                    {
                        fhod::StacQuery q;
                        q.catalog = cat_id;
                        q.collections = fhpar::SplitList(cols);
                        q.area = area;
                        q.datetime = dates;
                        q.max_cloud = cl;
                        q.limit = 100;
                        auto items = fhod::Search(q,err);
                        if(items.empty() && err.empty()) err = "Nothing found for the area and dates";
                        std::lock_guard<std::mutex> l(S.mutex);
                        S.items = items;
                        S.item = items.empty()? -1 : 0;
                    });
                    lock.lock();
                }
                ImGui::EndDisabled();
                if(!st->items.empty())
                {
                    float h = ImGui::GetContentRegionAvail().y;
                    ImGui::BeginChild("##items",ImVec2(330.0f * s,h),true);
                    for(size_t i = 0; i < st->items.size(); i++)
                    {
                        const fhod::StacItem & it = st->items[i];
                        std::string label = it.datetime.substr(0,16) + (it.cloud >= 0? "  " + std::to_string((int)(it.cloud)) + "%" : std::string()) + "\n" + it.collection;
                        if(ImGui::Selectable((label + "##" + it.key).c_str(),(int)(i) == st->item,0,ImVec2(0,ImGui::GetTextLineHeight() * 2))) st->item = (int)(i);
                        FHUI::Tooltip(it.id.c_str());
                    }
                    ImGui::EndChild();
                    ImGui::SameLine();
                    ImGui::BeginChild("##assets",ImVec2(0,h),true);
                    if(st->item >= 0 && st->item < (int)(st->items.size()))
                    {
                        const fhod::StacItem & it = st->items[(size_t)(st->item)];
                        ImGui::TextUnformatted(it.id.c_str());
                        ImGui::Separator();
                        for(auto & a : fhod::Assets(it))
                        {
                            ImGui::PushID(a.first.c_str());
                            ImGui::AlignTextToFramePadding();
                            ImGui::TextUnformatted(a.first.c_str());
                            FHUI::Tooltip(a.second.c_str());
                            ImGui::SameLine(ImGui::GetContentRegionAvail().x - 150.0f * s + ImGui::GetCursorPosX() - ImGui::GetCursorPosX());
                            ImGui::SetCursorPosX(ImGui::GetWindowWidth() - 170.0f * s);
                            if(FHUI::SecondaryButton("Load",ImVec2(70.0f * s,0))) m_Window->Command("StacLoad(" + ScriptQuote(it.key) + ", " + ScriptQuote(a.first) + ", " + region + ")");
                            FHUI::Tooltip("Into the data for the area (cloud optimized geotiffs: only the area is read)");
                            ImGui::SameLine();
                            if(FHUI::SecondaryButton(ICON_LC_DOWNLOAD,ImVec2(36.0f * s,0))) m_Window->Command("StacDownload(" + ScriptQuote(it.key) + ", " + ScriptQuote(a.first) + ")");
                            FHUI::Tooltip("Download the whole file");
                            ImGui::PopID();
                        }
                    }
                    ImGui::EndChild();
                }
            }else if(t == 1)
            {
                //--- AWS ---
                if(st->datasets.empty())
                {
                    ImGui::PushTextWrapPos(0);
                    ImGui::TextColored(c.text_secondary,"The Registry of Open Data on AWS: hundreds of open datasets (satellites, weather, climate, elevation, hydrology, ...) in public buckets. The registry is read from GitHub once and kept for a week.");
                    ImGui::PopTextWrapPos();
                    if(!st->busy && FHUI::PrimaryButton(ICON_LC_DOWNLOAD "  Read the registry"))
                    {
                        lock.unlock();
                        FHOpenDataTask("Reading the registry of open data",[](FHOpenDataState & S, std::string & err)
                        {
                            std::vector<fhod::AwsDataset> d = fhod::AwsRegistry(false,err);
                            std::lock_guard<std::mutex> l(S.mutex);
                            S.datasets = d;
                        });
                        lock.lock();
                    }
                }else
                {
                    ImGui::SetNextItemWidth(-1);
                    ImGui::InputTextWithHint("##awsf",ICON_LC_SEARCH "  search (era5, sentinel, dem, precipitation, flood, ...)",&st->aws_filter);
                    float h = 170.0f * s;
                    ImGui::BeginChild("##awsds",ImVec2(-1,h),true);
                    std::string f = fhod::Lower(st->aws_filter);
                    int shown = 0;
                    for(size_t i = 0; i < st->datasets.size() && shown < 400; i++)
                    {
                        const fhod::AwsDataset & d = st->datasets[i];
                        std::string hay = fhod::Lower(d.name + " " + d.description);
                        for(const std::string & tg : d.tags) hay += " " + fhod::Lower(tg);
                        if(!f.empty() && hay.find(f) == std::string::npos) continue;
                        shown++;
                        if(ImGui::Selectable((d.name + "##" + d.file).c_str(),(int)(i) == st->dataset))
                        {
                            st->dataset = (int)(i);
                            std::string b = d.Bucket();
                            st->s3_path = b.empty()? std::string() : "s3://" + b + (b.find('/') == std::string::npos? "/" : "");
                            st->s3_region = d.resources.empty()? std::string() : d.resources[0].region;
                            st->s3.clear();
                        }
                        FHUI::Tooltip(d.description.substr(0,600).c_str());
                    }
                    ImGui::EndChild();
                    if(st->dataset >= 0 && st->dataset < (int)(st->datasets.size()))
                    {
                        const fhod::AwsDataset & d = st->datasets[(size_t)(st->dataset)];
                        ImGui::PushTextWrapPos(0);
                        ImGui::TextColored(c.text_secondary,"%s",d.description.substr(0,400).c_str());
                        ImGui::TextColored(c.text_disabled,"License: %s",d.license.substr(0,200).c_str());
                        ImGui::PopTextWrapPos();
                    }
                }
                //the buckets: of the registry and your own
                ImGui::Separator();
                ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 200.0f * s);
                ImGui::InputTextWithHint("##s3","s3://bucket/prefix/",&st->s3_path);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(100.0f * s);
                ImGui::InputTextWithHint("##s3r","region",&st->s3_region);
                ImGui::SameLine();
                ImGui::BeginDisabled(st->busy || st->s3_path.empty());
                bool list = FHUI::SecondaryButton(ICON_LC_FOLDER_OPEN "  List");
                ImGui::EndDisabled();
                if(!fhod::UserBuckets().empty() && ImGui::BeginCombo("##mybuckets","Your buckets"))
                {
                    for(auto & b : fhod::UserBuckets()) if(ImGui::Selectable(b.first.c_str())) { st->s3_path = "s3://" + b.first; st->s3_region = b.second; list = true; }
                    ImGui::EndCombo();
                }
                if(FHUI::SecondaryButton(ICON_LC_PLUS "  Keep this bucket") && !st->s3_path.empty())
                {
                    m_Window->Command("S3AddBucket(" + ScriptQuote(st->s3_path) + ", " + ScriptQuote(st->s3_region) + ")");
                    fhodapi::S3AddBucket(st->s3_path,st->s3_region);
                }
                auto do_list = [&](const std::string & path)
                {
                    std::string reg = st->s3_region;
                    st->s3_path = path;
                    lock.unlock();
                    FHOpenDataTask("Listing " + path,[path, reg](FHOpenDataState & S, std::string & err)
                    {
                        auto e = fhod::S3List(path,reg,err);
                        std::lock_guard<std::mutex> l(S.mutex);
                        S.s3 = e;
                    });
                    lock.lock();
                };
                if(list) do_list(st->s3_path);
                if(!st->s3.empty())
                {
                    std::string p = st->s3_path.rfind("s3://",0) == 0? st->s3_path.substr(5) : st->s3_path;
                    std::string bucket = p.substr(0,p.find('/'));
                    ImGui::BeginChild("##s3list",ImVec2(-1,-1),true);
                    std::string prefix = p.find('/') == std::string::npos? std::string() : p.substr(p.find('/') + 1);
                    if(!prefix.empty() && ImGui::Selectable(ICON_LC_ARROW_UP "  .."))
                    {
                        std::string up = prefix;
                        if(!up.empty() && up.back() == '/') up.pop_back();
                        up = up.find('/') == std::string::npos? std::string() : up.substr(0,up.find_last_of('/') + 1);
                        do_list("s3://" + bucket + "/" + up);
                    }
                    std::vector<fhod::S3Entry> entries = st->s3;
                    for(const fhod::S3Entry & e : entries)
                    {
                        ImGui::PushID(e.key.c_str());
                        std::string shown_name = e.key.substr(prefix.size());
                        if(e.dir)
                        {
                            if(ImGui::Selectable((std::string(ICON_LC_FOLDER "  ") + shown_name).c_str())) { do_list("s3://" + bucket + "/" + e.key); ImGui::PopID(); break; }
                        }else
                        {
                            ImGui::AlignTextToFramePadding();
                            ImGui::Text("%s  %s",ICON_LC_FILE,shown_name.c_str());
                            ImGui::SameLine();
                            ImGui::TextColored(c.text_disabled,"%.1f MB",e.size / 1e6);
                            ImGui::SameLine(ImGui::GetWindowWidth() - 150.0f * s);
                            if(FHUI::SecondaryButton("Load",ImVec2(60.0f * s,0))) m_Window->Command("S3Load(" + ScriptQuote("s3://" + bucket + "/" + e.key) + ", " + region + ", " + ScriptQuote(st->s3_region) + ")");
                            FHUI::Tooltip("GeoTIFFs: the area only; other files are downloaded and opened");
                            ImGui::SameLine();
                            if(FHUI::SecondaryButton(ICON_LC_DOWNLOAD,ImVec2(36.0f * s,0))) m_Window->Command("S3Download(" + ScriptQuote("s3://" + bucket + "/" + e.key) + ", \"\", " + ScriptQuote(st->s3_region) + ")");
                        }
                        ImGui::PopID();
                    }
                    ImGui::EndChild();
                }
            }else if(t == 2)
            {
                //--- forecasts ---
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(c.text_secondary,"Open forecasts, only the fields that are asked for are downloaded, cut to the area. ECMWF open data is CC-BY-4.0; GFS is public domain (NOAA).");
                ImGui::PopTextWrapPos();
                const char * srcs[] = {"ECMWF IFS (0.25 degrees)","ECMWF AIFS (machine learning, 0.25 degrees)","NOAA GFS (0.25 degrees)"};
                const char * ids[] = {"ecmwf","ecmwf-aifs","gfs"};
                ImGui::SetNextItemWidth(320.0f * s);
                if(ImGui::Combo("Source",&st->fc_source,srcs,3))
                {
                    st->fc_vars = st->fc_source == 2? "APCP:surface" : "tp";
                    st->fc_run.clear();
                }
                ImGui::SetNextItemWidth(320.0f * s);
                ImGui::InputText("Variables",&st->fc_vars);
                FHUI::Tooltip(st->fc_source == 2? "VAR:LEVEL, comma separated: APCP:surface (precipitation), TMP:2 m above ground, UGRD:10 m above ground, VGRD:10 m above ground, PRMSL:mean sea level, RH:2 m above ground" :
                                                  "tp (total precipitation, m, accumulated from the start), 2t (temperature), 10u, 10v (wind), msl (pressure), tcwv, sp, ... or param:levtype:level (t:pl:850)");
                ImGui::SetNextItemWidth(320.0f * s);
                ImGui::InputText("Steps (hours)",&st->fc_steps);
                if(!st->fc_run.empty()) ImGui::TextColored(c.text_secondary,"Latest run: %s",st->fc_run.c_str());
                ImGui::BeginDisabled(st->busy);
                if(FHUI::SecondaryButton(ICON_LC_CLOCK "  Latest run"))
                {
                    std::string src = ids[st->fc_source];
                    lock.unlock();
                    FHOpenDataTask("Looking for the latest run",[src](FHOpenDataState & S, std::string & err)
                    {
                        fhod::ForecastRun r;
                        if(!fhod::LatestRun(src,0,r,err)) return;
                        std::lock_guard<std::mutex> l(S.mutex);
                        S.fc_run = r.Text();
                    });
                    lock.lock();
                }
                ImGui::SameLine();
                if(FHUI::PrimaryButton(ICON_LC_DOWNLOAD "  Load for the area"))
                {
                    m_Window->Command("ForecastLoad(" + ScriptQuote(ids[st->fc_source]) + ", " + ScriptQuote(st->fc_vars) + ", " + region + ", " + ScriptQuote(st->fc_steps) + ")");
                }
                ImGui::EndDisabled();
            }else
            {
                //--- live sensors ---
                std::vector<fhsens::Provider> & ps = fhsens::Providers();
                st->provider = std::clamp(st->provider,0,(int)(ps.size()) - 1);
                ImGui::SetNextItemWidth(360.0f * s);
                if(ImGui::BeginCombo("Provider",ps[(size_t)(st->provider)].title.c_str()))
                {
                    for(size_t i = 0; i < ps.size(); i++)
                    {
                        if(ImGui::Selectable(ps[i].title.c_str(),(int)(i) == st->provider)) { st->provider = (int)(i); st->readings.clear(); }
                        FHUI::Tooltip((ps[i].url + "\n" + ps[i].note).c_str());
                    }
                    ImGui::EndCombo();
                }
                ImGui::SetNextItemWidth(360.0f * s);
                ImGui::InputTextWithHint("##sensf","filter: water level, discharge, rainfall, ... (USGS: 00065,00060)",&st->filter);
                ImGui::SetNextItemWidth(260.0f * s);
                ImGui::InputTextWithHint("##newprov","https://.../v1.1 (a SensorThings API)",&st->new_provider);
                ImGui::SameLine();
                if(FHUI::SecondaryButton("Add provider") && !st->new_provider.empty())
                {
                    m_Window->Command("SensorAddProvider(" + ScriptQuote(st->new_provider) + ", " + ScriptQuote(st->new_provider) + ")");
                    fhodapi::SensorAddProvider(st->new_provider,st->new_provider,"");
                    st->provider = (int)(ps.size()) - 1;
                    st->new_provider.clear();
                }
                std::string pid = ps[(size_t)(st->provider)].id;
                double now = ImGui::GetTime();
                bool due = st->auto_refresh && !st->busy && now - st->last_refresh > st->refresh_min * 60.0;
                ImGui::BeginDisabled(st->busy);
                bool go = FHUI::PrimaryButton(ICON_LC_REFRESH_CW "  Stations in the area") || due;
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::Checkbox("Refresh every",&st->auto_refresh);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(90.0f * s);
                ImGui::SliderFloat("##every",&st->refresh_min,1.0f,120.0f,"%.0f min");
                if(go)
                {
                    st->last_refresh = now;
                    std::string flt = st->filter;
                    m_Window->Command("SensorsLoad(" + ScriptQuote(pid) + ", " + region + ", " + ScriptQuote(flt) + ")");
                    lock.unlock();
                    FHOpenDataTask("Reading the stations",[pid, area, flt](FHOpenDataState & S, std::string & err)
                    {
                        auto r = fhsens::Latest(pid,area,flt,2000,err);
                        std::sort(r.begin(),r.end(),[](const fhsens::Reading & a, const fhsens::Reading & b){ return a.station < b.station; });
                        std::lock_guard<std::mutex> l(S.mutex);
                        S.readings = r;
                        S.reading = -1;
                        S.series.clear();
                    });
                    lock.lock();
                }
                if(!st->readings.empty())
                {
                    float h = ImGui::GetContentRegionAvail().y;
                    ImGui::BeginChild("##readings",ImVec2(ImGui::GetContentRegionAvail().x * 0.55f,h),true);
                    if(ImGui::BeginTable("##rt",4,ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_Sortable))
                    {
                        ImGui::TableSetupColumn("Station");
                        ImGui::TableSetupColumn("Quantity");
                        ImGui::TableSetupColumn("Value");
                        ImGui::TableSetupColumn("Time");
                        ImGui::TableHeadersRow();
                        for(size_t i = 0; i < st->readings.size(); i++)
                        {
                            const fhsens::Reading & r = st->readings[i];
                            ImGui::TableNextRow();
                            ImGui::TableNextColumn();
                            bool high = std::isfinite(r.high) && r.value > r.high;
                            if(ImGui::Selectable((r.station + "##" + std::to_string(i)).c_str(),(int)(i) == st->reading,ImGuiSelectableFlags_SpanAllColumns))
                            {
                                st->reading = (int)(i);
                                fhsens::Reading sel = r;
                                lock.unlock();
                                FHOpenDataTask("Reading the series",[sel](FHOpenDataState & S, std::string & err)
                                {
                                    auto ser = fhsens::Series(sel,7,err);
                                    std::lock_guard<std::mutex> l(S.mutex);
                                    S.series = ser;
                                });
                                lock.lock();
                            }
                            ImGui::TableNextColumn(); ImGui::TextUnformatted(r.quantity.c_str());
                            ImGui::TableNextColumn();
                            if(high) ImGui::TextColored(c.error,"%.3g %s",r.value,r.unit.c_str()); else ImGui::Text("%.3g %s",r.value,r.unit.c_str());
                            if(std::isfinite(r.high)) FHUI::Tooltip(("Typical high: " + std::to_string(r.high)).c_str());
                            ImGui::TableNextColumn(); ImGui::TextColored(c.text_secondary,"%s",r.time.substr(0,16).c_str());
                        }
                        ImGui::EndTable();
                    }
                    ImGui::EndChild();
                    ImGui::SameLine();
                    ImGui::BeginChild("##series",ImVec2(0,h),true);
                    if(st->reading >= 0 && st->reading < (int)(st->readings.size()) && !st->series.empty())
                    {
                        const fhsens::Reading & r = st->readings[(size_t)(st->reading)];
                        FHChart ch;
                        ch.title = r.station;
                        ch.xlabel = "Hours ago";
                        ch.ylabel = r.quantity + " (" + r.unit + ")";
                        std::vector<double> x, y;
                        // the time as hours before the last measurement
                        size_t n = st->series.size();
                        for(size_t k = 0; k < n; k++) { x.push_back(-(double)(n - 1 - k)); y.push_back(st->series[k].second); }
                        // when the steps are regular, hours from the timestamps would be exact; the index is a fair axis
                        ch.Add(r.quantity,x,y);
                        if(std::isfinite(r.high)) ch.lines.push_back({r.high,"typical high",false});
                        ch.xlabel = "Measurements (latest at 0): " + st->series.front().first.substr(0,16) + " to " + st->series.back().first.substr(0,16);
                        FHDrawChart("##sensorchart",ch,ImGui::GetContentRegionAvail().y - 8.0f * s);
                    }else
                    {
                        ImGui::TextColored(c.text_secondary,"Click a station for its last 7 days.");
                    }
                    ImGui::EndChild();
                }
            }
            ImGui::EndTabItem();
        }
        m_OpenDataSelectTab = false;
        ImGui::EndTabBar();
    }
    lock.unlock();
    ImGui::End();
}

void FHShell::DrawPortfolio()
{
    if(!m_PortfolioOpen) return;
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    FHPortfolioState & p = FHPortfolio();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(620.0f * s,600.0f * s)),ImGuiCond_Appearing);
    if(!ImGui::Begin(ICON_LC_BRIEFCASE "  Portfolio: hazard for addresses###portfolio",&m_PortfolioOpen,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }
    //the portfolio projects to return to
    std::vector<std::pair<std::string,std::string>> projects = fhport::Projects();
    if(!projects.empty())
    {
        FHUI::SectionHeader("Your portfolios");
        for(auto & pr : projects)
        {
            ImGui::PushID(pr.first.c_str());
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(pr.first.c_str());
            FHUI::Tooltip(pr.second.c_str());
            ImGui::SameLine(ImGui::GetWindowWidth() - 150.0f * s);
            if(FHUI::SecondaryButton("Open",ImVec2(70.0f * s,0))) m_Window->Command("PortfolioOpen(" + ScriptQuote(pr.first) + ")");
            ImGui::SameLine();
            if(FHUI::SecondaryButton(ICON_LC_X,ImVec2(36.0f * s,0))) fhport::Unregister(pr.first);
            FHUI::Tooltip("Remove from the list (the files stay)");
            ImGui::PopID();
        }
    }
    FHUI::SectionHeader("Assess");
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##pname","Name of the portfolio",&p.name);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##paddr","A CSV file (address or lon/lat; name, value), or the name of points/polygons in the data",&p.addresses);
    std::vector<std::shared_ptr<DataItem>> shapes;
    for(auto & it : GetDataCatalog().Items()) if(it->As<ShapeFile>()) shapes.push_back(it);
    if(!shapes.empty() && ImGui::BeginCombo("##pickshape","or points/polygons of the data"))
    {
        for(auto & it : shapes) if(ImGui::Selectable(it->Name().c_str())) p.addresses = it->Name();
        ImGui::EndCombo();
    }
    const char * geos[] = {"auto (PDOK for Dutch addresses, else Nominatim)","Nominatim (OpenStreetMap)","PDOK locatieserver (the Netherlands)","none (lon/lat columns)"};
    const char * geoids[] = {"auto","nominatim","pdok","none"};
    ImGui::SetNextItemWidth(-1);
    ImGui::Combo("##geo",&p.geocoder,geos,4);
    FHUI::SectionHeader("Hazard maps (with their return period)");
    std::vector<std::string> maps;
    for(auto & it : GetDataCatalog().Items()) if(it->As<GeoMapf>()) maps.push_back(it->Name());
    for(size_t i = 0; i < p.hazards.size(); i++)
    {
        ImGui::PushID((int)(i));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(p.hazards[i].first.c_str());
        ImGui::SameLine(ImGui::GetWindowWidth() - 190.0f * s);
        ImGui::SetNextItemWidth(110.0f * s);
        ImGui::InputFloat("##rp",&p.hazards[i].second,0,0,"%.0f years");
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_X,ImVec2(36.0f * s,0))) { p.hazards.erase(p.hazards.begin() + (long)(i)); ImGui::PopID(); break; }
        ImGui::PopID();
    }
    if(!maps.empty())
    {
        p.pick = std::clamp(p.pick,0,(int)(maps.size()) - 1);
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 230.0f * s);
        if(ImGui::BeginCombo("##hmap",maps[(size_t)(p.pick)].c_str()))
        {
            for(size_t i = 0; i < maps.size(); i++) if(ImGui::Selectable(maps[i].c_str(),(int)(i) == p.pick)) p.pick = (int)(i);
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(110.0f * s);
        ImGui::InputFloat("##newrp",&p.rp,0,0,"%.0f years");
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_PLUS "  Add")) p.hazards.push_back({maps[(size_t)(p.pick)],p.rp});
    }else
    {
        ImGui::TextColored(c.text_secondary,"Load hazard maps (for example flood depths of return periods) first.");
    }
    FHUI::SectionHeader("Damage");
    const char * curves[] = {"residential","commercial","industrial","agriculture","none"};
    ImGui::SetNextItemWidth(200.0f * s);
    ImGui::Combo("Depth-damage curve",&p.curve,curves,5);
    FHUI::Tooltip("After the JRC global flood depth-damage functions (Huizinga et al. 2017, Europe); your own: PortfolioAssess with curve=0:0,0.5:0.3,...");
    ImGui::SetNextItemWidth(200.0f * s);
    ImGui::InputTextWithHint("Value of an asset","when the table has no value",&p.value);
    ImGui::SetNextItemWidth(200.0f * s);
    ImGui::InputTextWithHint("Return period without damage","for example 2 (empty: not counted)",&p.zero_rp);
    ImGui::SetNextItemWidth(-1);
    ImGui::InputTextWithHint("##pout","A folder for the table and the report (optional)",&p.output);
    ImGui::Spacing();
    ImGui::BeginDisabled(p.addresses.empty() || p.hazards.empty());
    if(FHUI::PrimaryButton(ICON_LC_PLAY "  Assess",ImVec2(140.0f * s,0)))
    {
        std::string hz;
        for(auto & h : p.hazards) hz += (hz.empty()? "" : "; ") + h.first + "|" + std::to_string((int)(h.second));
        std::string opts = "geocoder=" + std::string(geoids[p.geocoder]) + "; curve=" + curves[p.curve] + "; name=" + p.name;
        if(!p.value.empty()) opts += "; value=" + p.value;
        if(!p.zero_rp.empty()) opts += "; zero_rp=" + p.zero_rp;
        m_Window->Command("PortfolioAssess(" + ScriptQuote(p.addresses) + ", " + ScriptQuote(hz) + ", " + ScriptQuote(p.output) + ", " + ScriptQuote(opts) + ")");
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if(FHUI::SecondaryButton(ICON_LC_SAVE "  Keep as a portfolio project"))
    {
        m_Window->Command("PortfolioSave(" + ScriptQuote(p.name) + ")");
    }
    FHUI::Tooltip("Saves the map (layers, styles, data) as a project in your folder, listed above to return to");
    const fhport::Result & R = fhport::Last();
    if(!R.summary.empty())
    {
        ImGui::Spacing();
        ImGui::PushTextWrapPos(0);
        ImGui::TextColored(c.accent,"%s",R.summary.c_str());
        ImGui::PopTextWrapPos();
        if(!R.report.empty() && FHUI::SecondaryButton(ICON_LC_FILE_TEXT "  Show the report")) m_Window->Command("RevealInExplorer(" + ScriptQuote(R.report) + ")");
    }
    ImGui::End();
}
