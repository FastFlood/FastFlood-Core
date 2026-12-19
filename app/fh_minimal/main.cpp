/*
 * fh_minimal: the geographic shell of FastHazard without the hazards
 *
 * The same map, layers, data catalog, tools, script editor and console as the FastHazard app (the same modules of the
 * visualization library), configured with FHAppConfig: no hazard models, live simulation, climate panels, datasets or
 * account. It is also the example of a program made with the shell: a module (FHModule) adds a ribbon tab, a panel and
 * an item to the menu of the map (here: measuring distances and areas).
 *
 *   fh_minimal [-key KEY] [-cores N] [-run script.as]
 */

#include "../../common/defines.h"
#include "../../util/platform/crashhandler.h"
#include <curl/curl.h>
#include <filesystem>
#include <string>
#include <vector>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "proj.h"
#include "../../util/platform/executablepath.h"
#include "../../io/iogdal.h"
#include "../../io/datasetio.h"
#include "../../util/session.h"
#include "../../common/registry/clitools.h"
#include "../../visualization/ui/fhmodule.h"
#include "../../visualization/ui/fhui.h"
#include "../../visualization/ui/fhchart.h"
#include "graphicsmanager.h"
#include "windowmanager.h"
#include "graphicsresourcemanager.h"
#include "scriptmanager.h"
#include "../fh/app.h"
#include "../glbuiscript.h"
#include "imgui.h"
//the terrain filter tool (the algorithm is compiled with the program, as in fh)
#include "filter/dtmfilter.h"

// --- example module: measure distances and areas on the map -------------------------------------------------------------

struct FHMeasure
{
    std::vector<double> lon, lat;
};

inline FHMeasure & GetMeasure()
{
    static FHMeasure m;
    return m;
}

// distance on the sphere in meters
inline double FHHaversine(double lon1, double lat1, double lon2, double lat2)
{
    const double R = 6371008.8, d2r = 3.14159265358979/180.0;
    double dlat = (lat2 - lat1) * d2r, dlon = (lon2 - lon1) * d2r;
    double a = std::sin(dlat * 0.5) * std::sin(dlat * 0.5) + std::cos(lat1 * d2r) * std::cos(lat2 * d2r) * std::sin(dlon * 0.5) * std::sin(dlon * 0.5);
    return 2.0 * R * std::asin(std::min(1.0,std::sqrt(a)));
}

// area of the polygon on the sphere in square meters
inline double FHSphericalArea(const std::vector<double> & lon, const std::vector<double> & lat)
{
    const double R = 6371008.8, d2r = 3.14159265358979/180.0;
    size_t n = lon.size();
    if(n < 3)
    {
        return 0.0;
    }
    double a = 0.0;
    for(size_t i = 0; i < n; i++)
    {
        size_t j = (i + 1) % n;
        a += (lon[j] - lon[i]) * d2r * (2.0 + std::sin(lat[i] * d2r) + std::sin(lat[j] * d2r));
    }
    return std::fabs(a * R * R * 0.5);
}

inline std::string FHLengthText(double m)
{
    char b[64];
    if(m >= 1000.0) std::snprintf(b,sizeof(b),"%.2f km",m/1000.0);
    else std::snprintf(b,sizeof(b),"%.1f m",m);
    return b;
}

inline void RegisterMeasureModule()
{
    FHModule m;
    m.id = "measure";
    m.description = "Distances and areas of points clicked on the map";
    m.home_group = "Measure";
    m.home = []()
    {
        if(FHUI::RibbonButton(ICON_LC_RULER,"Measure",false,"Distances and areas: right click on the map to add points"))
        {
            FHShowPanel("measure");
        }
    };
    m.context.push_back({ICON_LC_RULER "  Add a measuring point here",[](double lon, double lat)
    {
        GetMeasure().lon.push_back(lon);
        GetMeasure().lat.push_back(lat);
        FHShowPanel("measure");
    }});
    m.panels.push_back({"measure","Measure",ICON_LC_RULER,[]()
    {
        const FHUI::Palette & c = FHUI::Colors();
        FHMeasure & ms = GetMeasure();
        if(ms.lon.empty())
        {
            ImGui::PushTextWrapPos(0);
            ImGui::TextColored(c.text_secondary,"Right click on the map and choose \"Add a measuring point here\". The distance along the points and the area they enclose show here.");
            ImGui::PopTextWrapPos();
            return;
        }
        double total = 0.0;
        FHChart profile;
        profile.title = "Distance along the points";
        profile.xlabel = "Point";
        profile.ylabel = "Distance (km)";
        std::vector<double> px, py;
        if(ImGui::BeginTable("##pts",4,ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        {
            ImGui::TableSetupColumn("#");
            ImGui::TableSetupColumn("Latitude");
            ImGui::TableSetupColumn("Longitude");
            ImGui::TableSetupColumn("Segment");
            ImGui::TableHeadersRow();
            for(size_t i = 0; i < ms.lon.size(); i++)
            {
                double seg = i > 0? FHHaversine(ms.lon[i - 1],ms.lat[i - 1],ms.lon[i],ms.lat[i]) : 0.0;
                total += seg;
                px.push_back((double)(i + 1));
                py.push_back(total/1000.0);
                ImGui::TableNextRow();
                ImGui::TableNextColumn(); ImGui::Text("%d",(int)(i + 1));
                ImGui::TableNextColumn(); ImGui::Text("%.6f",ms.lat[i]);
                ImGui::TableNextColumn(); ImGui::Text("%.6f",ms.lon[i]);
                ImGui::TableNextColumn(); ImGui::TextUnformatted(i > 0? FHLengthText(seg).c_str() : "");
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        FHUI::BeginCard("##total");
        ImGui::TextColored(c.text_secondary,"Distance");
        ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
        ImGui::TextUnformatted(FHLengthText(total).c_str());
        ImGui::PopFont();
        if(ms.lon.size() >= 3)
        {
            double a = FHSphericalArea(ms.lon,ms.lat);
            char b[64];
            if(a >= 1e6) std::snprintf(b,sizeof(b),"%.3f km2",a/1e6);
            else std::snprintf(b,sizeof(b),"%.0f m2 (%.2f ha)",a,a/1e4);
            ImGui::TextColored(c.text_secondary,"Area of the polygon");
            ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
            ImGui::TextUnformatted(b);
            ImGui::PopFont();
        }
        FHUI::EndCard();
        if(ms.lon.size() >= 2)
        {
            profile.Add("Distance",px,py,FHChartKind::Line).unit = "km";
            FHDrawChart("measurechart",profile,180.0f * FHUI::Scale());
        }
        ImGui::Spacing();
        if(FHUI::SecondaryButton(ICON_LC_UNDO_2 "  Remove the last point"))
        {
            ms.lon.pop_back();
            ms.lat.pop_back();
        }
        ImGui::SameLine();
        if(FHUI::SecondaryButton(ICON_LC_TRASH_2 "  Clear"))
        {
            ms.lon.clear();
            ms.lat.clear();
        }
    }});
    FHRegisterModule(m);
}

// --- the program --------------------------------------------------------------------------------------------------------

int main(int argc, const char ** argv)
{
    FHInstallCrashHandler("fh_minimal");
    //the connections are made from several threads (map tiles, terrain, account, data): set up once, before any thread
    curl_global_init(CURL_GLOBAL_DEFAULT);
    //the shell of FastHazard with the geographic parts only
    FHAppConfig & cfg = FHGetAppConfig();
    cfg.name = "FastHazard GIS";
    cfg.logo = "";
    cfg.hazards = false;
    cfg.simulation = false;
    cfg.climate = false;
    cfg.datasets = false;
    cfg.account = false;
    cfg.start_page = false;
    RegisterMeasureModule();

    std::string cwd = std::filesystem::current_path().string();
    std::string exepath = getExecutableDirectory();
    const char * paths[2] = {exepath.c_str(),cwd.c_str()};
    proj_context_set_search_paths(PJ_DEFAULT_CTX,1,&(paths[0]));

    for(int i = 1; i < argc; i++)
    {
        std::string a = argv[i];
        if((a == "-key" || a == "--key") && i + 1 < argc)
        {
            //a key for tools that download data
            GetCommandLineSettings().key = argv[++i];
            GetSessionManager().UseKey(GetCommandLineSettings().key);
        }else if((a == "-cores" || a == "--cores") && i + 1 < argc)
        {
            GetCommandLineSettings().cores = std::atoi(argv[++i]);
        }else if(a == "-help" || a == "--help" || a == "-h")
        {
            std::printf("fh_minimal: the map, data, tools and scripts of FastHazard\n  -key KEY    key for tools that download data\n  -cores N    number of cores of the tools\n");
            return 0;
        }
    }

#if FF_HAS_GDAL
    PreInitializeGDAL(std::filesystem::current_path().generic_string());
    InitializeGDAL();
#endif
    RegisterDefaultDataTypes();

    g_App = Ref<FFApp>(new FFApp());
    RegisterUIToScriptEngine(GetorInitGlobalScriptEngine().get());
    g_EventDispatcher = g_App.Get();
    if(!g_App->IsInitialized())
    {
        std::fprintf(stderr,"Could not open the window: %s\n",FFLastError().c_str());
        return -1;
    }
    g_App->MainLoop();
    g_App->AwaitUserQuit();

    GetToolRunManager().CancelAll();
    GeneralSettingsManager::getInstance().Flush();
    std::fflush(nullptr);
    std::_Exit(0);
}
