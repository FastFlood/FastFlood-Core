#include "../../common/defines.h"

#if FF_HAS_VISUAL

/*
 * The dialog of web services (fhwebservices.h): an address of a WMS, WMTS, WFS, OGC API Features or ArcGIS REST service
 * (or a services directory), the layers it offers, and adding them: image layers as tiles on the map, features downloaded
 * for the area in view as a vector layer. Known open services are listed to start from. Reading a service runs in the
 * background, the interface stays responsive.
 */

#include "fhshell.h"
#include "fhui.h"
#include "../windowmanager.h"
#include "../uicommands.h"
#include "../fhwebservices.h"
#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include <thread>
#include <mutex>
#include <filesystem>
#include <chrono>
#include "../../common/threading/background.h"

// the state of the dialog, shared with the thread that reads a service
struct FHServicesState
{
    std::mutex mutex;
    std::string url;
    std::vector<FHServiceLayer> layers;
    std::string error;
    std::string note;
    bool busy = false;
    std::vector<std::string> back;      // addresses visited before (folders of a services directory)
    std::string filter;
};

// services to start from: open data of public bodies, with the terms of their providers (shown when chosen). Services
// of companies whose terms need an account or licence for use in other programs (such as the ArcGIS Online basemaps of
// Esri) are not in this list; their addresses can still be typed by users who have that account or licence.
struct FHServicePreset
{
    const char * title;
    const char * url;
    const char * terms;
};
static const FHServicePreset s_ServicePresets[] =
{
    {"USGS The National Map (USA: topography, imagery, hydrography)","https://basemap.nationalmap.gov/arcgis/rest/services",
     "Public domain (U.S. Geological Survey); credit USGS The National Map."},
    {"NASA GIBS (satellite images of every day, WMTS)","https://gibs.earthdata.nasa.gov/wmts/epsg3857/best/1.0.0/WMTSCapabilities.xml",
     "NASA open data (no restrictions unless marked); credit NASA EOSDIS GIBS."},
    {"EEA discomap (Europe: land cover, environment)","https://image.discomap.eea.europa.eu/arcgis/rest/services",
     "European Environment Agency: reuse with attribution, unless a dataset says otherwise; check the dataset."},
    {"PDOK BRT background map (the Netherlands, WMTS)","https://service.pdok.nl/brt/achtergrondkaart/wmts/v2_0?request=GetCapabilities&service=WMTS",
     "Kadaster / PDOK open data (CC BY 4.0); credit Kadaster."},
    {"terrestris OpenStreetMap (WMS)","https://ows.terrestris.de/osm/service?SERVICE=WMS&REQUEST=GetCapabilities",
     "Free with attribution: (c) OpenStreetMap contributors, (c) terrestris; detailed scales are watermarked (premium service)."},
};

static std::shared_ptr<FHServicesState> & FHServices()
{
    static std::shared_ptr<FHServicesState> s = std::make_shared<FHServicesState>();
    return s;
}

// reads a service in the background
static void FHServicesRead(const std::string & url, bool remember)
{
    std::shared_ptr<FHServicesState> st = FHServices();
    {
        std::lock_guard<std::mutex> lock(st->mutex);
        if(st->busy) return;
        if(remember && !st->url.empty() && st->url != url) st->back.push_back(st->url);
        st->url = url;
        st->busy = true;
        st->error.clear();
        st->note.clear();
        st->layers.clear();
        st->filter.clear();
    }
    FHRunInBackground([st,url]()
    {
        std::vector<FHServiceLayer> layers;
        std::string err;
        FHDiscoverService(url,layers,err);
        std::lock_guard<std::mutex> lock(st->mutex);
        st->layers = layers;
        st->error = layers.empty()? (err.empty()? std::string("Nothing found") : err) : std::string();
        st->busy = false;
    },"a request of the services");
}

void FHShell::OpenServices()
{
    m_ServicesOpen = true;
}

void FHShell::DrawServices()
{
    if(!m_ServicesOpen)
    {
        return;
    }
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    std::shared_ptr<FHServicesState> st = FHServices();
    ImGuiIO & io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f,io.DisplaySize.y * 0.5f),ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(720.0f * s,560.0f * s)),ImGuiCond_Appearing);
    if(!ImGui::Begin(ICON_LC_SERVER "  Web services###services",&m_ServicesOpen,ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings))
    {
        ImGui::End();
        return;
    }
    std::lock_guard<std::mutex> lock(st->mutex);
    ImGui::TextColored(c.text_secondary,"WMS, WMTS, WFS, OGC API Features or ArcGIS REST (MapServer, ImageServer, FeatureServer, rest/services)");
    ImGui::TextColored(c.text_secondary,"The data and its terms of use are those of the provider of the service: check them before you use or publish it.");
    float bs = ImGui::GetFrameHeight();
    ImGui::BeginDisabled(st->back.empty() || st->busy);
    if(FHUI::IconButton(ICON_LC_ARROW_LEFT,"Back",false,bs))
    {
        std::string prev = st->back.back();
        st->back.pop_back();
        st->busy = false;
        std::string u = prev;
        st->mutex.unlock();
        FHServicesRead(u,false);
        st->mutex.lock();
    }
    ImGui::EndDisabled();
    ImGui::SameLine(0,4.0f * s);
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 96.0f * s);
    bool go = ImGui::InputTextWithHint("##svcurl","https://.../MapServer, ...?SERVICE=WMS, .../WMTSCapabilities.xml",&m_ServicesUrl,ImGuiInputTextFlags_EnterReturnsTrue);
    ImGui::SameLine(0,4.0f * s);
    ImGui::BeginDisabled(st->busy || m_ServicesUrl.empty());
    go = FHUI::PrimaryButton(st->busy? "Reading..." : "Connect",ImVec2(88.0f * s,0)) || go;
    ImGui::EndDisabled();
    if(go && !m_ServicesUrl.empty() && !st->busy)
    {
        st->back.clear();
        st->mutex.unlock();
        FHServicesRead(m_ServicesUrl,false);
        st->mutex.lock();
    }
    if(ImGui::BeginCombo("##presets","Open services to start from"))
    {
        for(const FHServicePreset & p : s_ServicePresets)
        {
            if(ImGui::Selectable(p.title))
            {
                m_ServicesUrl = p.url;
                st->back.clear();
                st->mutex.unlock();
                FHServicesRead(m_ServicesUrl,false);
                st->mutex.lock();
                st->note = std::string("Terms: ") + p.terms;
            }
            FHUI::Tooltip((std::string(p.url) + "\n" + p.terms).c_str());
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();
    if(!st->error.empty())
    {
        ImGui::TextColored(c.error,"%s",st->error.c_str());
    }
    if(!st->note.empty())
    {
        ImGui::TextColored(c.text_secondary,"%s",st->note.c_str());
    }
    if(!st->layers.empty())
    {
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##svcfilter",ICON_LC_SEARCH "  filter the layers",&st->filter);
        std::string fl = FHLower(st->filter);
        ImGui::BeginChild("##svclayers",ImVec2(-1.0f,-1.0f));
        std::string open_url;
        for(size_t i = 0; i < st->layers.size(); i++)
        {
            const FHServiceLayer & l = st->layers[i];
            if(!fl.empty() && FHLower(l.title + " " + l.name).find(fl) == std::string::npos) continue;
            ImGui::PushID((int)(i));
            const char * icon = l.kind == "tiles"? ICON_LC_IMAGE : (l.kind == "features"? ICON_LC_SHAPES : ICON_LC_FOLDER);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(c.accent,"%s",icon);
            ImGui::SameLine();
            ImGui::TextUnformatted(l.title.c_str());
            if(!l.info.empty()) FHUI::Tooltip(l.info.substr(0,600).c_str());
            // an image in another coordinate system than web mercator: shown reprojected; the map can take that system
            bool other_crs = l.kind == "tiles" && !l.crs.empty() && l.crs != "EPSG:3857";
            if(other_crs)
            {
                ImGui::SameLine();
                ImGui::TextColored(c.text_secondary,"%s",l.crs.c_str());
                ImGui::SameLine(ImGui::GetWindowWidth() - 230.0f * s);
                ImGui::BeginDisabled(m_Window->m_MapCrs == l.crs);
                if(FHUI::SecondaryButton("Map in this system",ImVec2(112.0f * s,0)))
                {
                    m_Window->Command("MapSetCrs(" + ScriptQuote(l.crs) + ")");
                }
                ImGui::EndDisabled();
                FHUI::Tooltip("The coordinate system of the map becomes that of the service, so its images are shown as the service makes them");
            }
            ImGui::SameLine(ImGui::GetWindowWidth() - 110.0f * s);
            if(l.kind == "service")
            {
                if(FHUI::SecondaryButton("Open",ImVec2(90.0f * s,0))) open_url = l.url;
            }else if(l.kind == "tiles")
            {
                if(FHUI::PrimaryButton("Add",ImVec2(90.0f * s,0)))
                {
                    m_Window->Command("AddTileLayer(" + ScriptQuote(l.url) + ", " + ScriptQuote(l.title) + ", 22)");
                    st->note = "Added: " + l.title;
                }
                FHUI::Tooltip("Add as an image layer of the map");
            }else
            {
                if(FHUI::PrimaryButton("Download",ImVec2(90.0f * s,0)))
                {
                    m_Window->Command("ServiceDownload(" + ScriptQuote(st->url) + ", " + ScriptQuote(l.name) + ")");
                    st->note = "Downloading the features of " + l.title + " in view (see the console)";
                }
                FHUI::Tooltip("Download the features in the area in view as a vector layer (at most 50000)");
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        if(!open_url.empty())
        {
            m_ServicesUrl = open_url;
            st->mutex.unlock();
            FHServicesRead(open_url,true);
            st->mutex.lock();
        }
    }else if(st->busy)
    {
        ImGui::TextColored(c.text_secondary,"Reading the service...");
    }
    ImGui::End();
}

#endif
