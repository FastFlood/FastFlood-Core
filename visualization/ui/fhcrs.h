#ifndef FHCRS_H
#define FHCRS_H

/*
 * The coordinate systems of the PROJ database (proj.db), to choose one by name, code, kind or area
 *  - FHCrsList: all coordinate systems of the authorities EPSG, ESRI and IGNF (read once, about 13000), with their kind
 *    (geographic, projected, compound, ...), the area where they are used and whether they are deprecated
 *  - FHCrsSearch: the systems that match a text (every word in the code, name or area), ranked: exact codes first,
 *    then systems in use, systems whose area contains a place, shorter names
 *  - FHCrsPicker: an input field with a list to search (the picker of tool forms, dialogs and the status bar); systems
 *    for the place in view come first (the UTM zone, national grids)
 *  - script: CrsSearch(text, max) (uiscriptapi.h)
 */

#include <proj.h>
#include <ogr_srs_api.h>
#include <cpl_string.h>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <mutex>

// a coordinate system of the database
struct FHCrsInfo
{
    std::string id;             // "EPSG:32631"
    std::string name;           // "WGS 84 / UTM zone 31N"
    std::string kind;           // geographic 2D, geographic 3D, geocentric, projected, vertical, compound, ...
    std::string area;           // where it is used
    std::string method;         // the projection method (projected systems)
    bool deprecated = false;
    bool has_area = false;
    double west = 0.0, south = 0.0, east = 0.0, north = 0.0;
    std::string lower;          // id, name and area in lower case, for searching
};

inline const char * FHCrsKindName(PJ_TYPE t)
{
    switch(t)
    {
        case PJ_TYPE_GEOGRAPHIC_2D_CRS: return "geographic 2D";
        case PJ_TYPE_GEOGRAPHIC_3D_CRS: return "geographic 3D";
        case PJ_TYPE_GEOCENTRIC_CRS: return "geocentric";
        case PJ_TYPE_PROJECTED_CRS: return "projected";
        case PJ_TYPE_VERTICAL_CRS: return "vertical";
        case PJ_TYPE_COMPOUND_CRS: return "compound";
        case PJ_TYPE_ENGINEERING_CRS: return "engineering";
        case PJ_TYPE_BOUND_CRS: return "bound";
        case PJ_TYPE_GEODETIC_CRS: return "geodetic";
        default: return "other";
    }
}

// all coordinate systems of the database (read once; empty when proj.db is not found)
inline const std::vector<FHCrsInfo> & FHCrsList()
{
    static std::vector<FHCrsInfo> list;
    static std::once_flag once;
    std::call_once(once,[]()
    {
        //(a context of its own, with the folders where GDAL finds proj.db when the default ones do not have it)
        PJ_CONTEXT * ctx = proj_context_create();
        const char * db = proj_context_get_database_path(ctx);
        if(db == nullptr || db[0] == '\0')
        {
            char ** paths = OSRGetPROJSearchPaths();
            int n = CSLCount(paths);
            if(n > 0)
            {
                proj_context_set_search_paths(ctx,n,(const char * const *)(paths));
            }
            CSLDestroy(paths);
        }
        const char * auths[] = {"EPSG","ESRI","IGNF"};
        for(const char * auth : auths)
        {
            int count = 0;
            PROJ_CRS_LIST_PARAMETERS * params = proj_get_crs_list_parameters_create();
            PROJ_CRS_INFO ** infos = proj_get_crs_info_list_from_database(ctx,auth,params,&count);
            proj_get_crs_list_parameters_destroy(params);
            if(infos == nullptr)
            {
                continue;
            }
            for(int i = 0; i < count; i++)
            {
                const PROJ_CRS_INFO * p = infos[i];
                FHCrsInfo c;
                c.id = std::string(p->auth_name? p->auth_name : auth) + ":" + (p->code? p->code : "");
                c.name = p->name? p->name : "";
                c.kind = FHCrsKindName(p->type);
                c.area = p->area_name? p->area_name : "";
                c.method = p->projection_method_name? p->projection_method_name : "";
                c.deprecated = p->deprecated != 0;
                c.has_area = p->bbox_valid != 0;
                c.west = p->west_lon_degree;
                c.south = p->south_lat_degree;
                c.east = p->east_lon_degree;
                c.north = p->north_lat_degree;
                //(words separated by spaces, with a space in front: words are matched at their start)
                c.lower = " " + c.id + " " + c.name + " " + c.area + " " + c.kind;
                std::transform(c.lower.begin(),c.lower.end(),c.lower.begin(),[](unsigned char ch){ return (std::isalnum(ch) || ch == '.' || ch >= 128)? (char)(std::tolower(ch)) : ' '; });
                list.push_back(std::move(c));
            }
            proj_crs_info_list_destroy(infos);
        }
        proj_context_destroy(ctx);
    });
    return list;
}

// whether a place is in the area where a system is used (areas over the date line too)
inline bool FHCrsCovers(const FHCrsInfo & c, double lon, double lat)
{
    if(!c.has_area || lat < c.south || lat > c.north)
    {
        return false;
    }
    if(c.west <= c.east)
    {
        return lon >= c.west && lon <= c.east;
    }
    return lon >= c.west || lon <= c.east;
}

// the systems that match a text, best first (at most max); with a place (lon, lat finite), the systems used there come
// first, and an empty text lists the systems of that place
inline std::vector<const FHCrsInfo *> FHCrsSearch(const std::string & text, size_t max, double lon = NAN, double lat = NAN, bool projected_only = false)
{
    std::string q = text;
    std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    std::vector<std::string> words;
    std::string w;
    for(char ch : q + " ")
    {
        if(!(std::isalnum((unsigned char)(ch)) || ch == '.' || (unsigned char)(ch) >= 128))
        {
            if(!w.empty()) words.push_back(w);
            w.clear();
        }else
        {
            w.push_back(ch);
        }
    }
    bool place = std::isfinite(lon) && std::isfinite(lat);
    std::vector<std::pair<double,const FHCrsInfo *>> hits;
    for(const FHCrsInfo & c : FHCrsList())
    {
        if(projected_only && c.kind != "projected")
        {
            continue;
        }
        bool all = true;
        for(const std::string & ww : words)
        {
            if(c.lower.find(" " + ww) == std::string::npos)
            {
                all = false;
                break;
            }
        }
        if(!all)
        {
            continue;
        }
        bool covers = place && FHCrsCovers(c,lon,lat);
        if(words.empty() && !covers)
        {
            continue;
        }
        //(lower is better)
        double score = (double)(c.name.size()) * 0.01;
        std::string code = c.id.substr(c.id.find(':') + 1);
        std::string auth = c.id.substr(0,c.id.find(':'));
        std::transform(auth.begin(),auth.end(),auth.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        if((words.size() == 1 && words[0] == code) || (words.size() == 2 && words[0] == auth && words[1] == code)) score -= 100.0;
        if(c.deprecated) score += 50.0;
        if(c.id.rfind("EPSG:",0) != 0) score += 5.0;
        if(covers)
        {
            score -= 10.0;
            //(systems of a smaller area fit the place better: national and local grids before world systems)
            double a = std::max(0.0,(c.east - c.west)) * std::max(0.0,(c.north - c.south));
            score += std::min(8.0,a / 4000.0);
        }
        if(c.kind != "projected" && c.kind != "geographic 2D") score += 3.0;
        hits.push_back({score,&c});
    }
    std::sort(hits.begin(),hits.end(),[](const auto & a, const auto & b){ return a.first < b.first; });
    std::vector<const FHCrsInfo *> r;
    for(size_t i = 0; i < hits.size() && r.size() < max; i++)
    {
        r.push_back(hits[i].second);
    }
    return r;
}

// the name of a system by its id ("" when unknown)
inline std::string FHCrsName(const std::string & id)
{
    std::string u = id;
    std::transform(u.begin(),u.end(),u.begin(),[](unsigned char ch){ return (char)(std::toupper(ch)); });
    for(const FHCrsInfo & c : FHCrsList())
    {
        if(c.id == u)
        {
            return c.name;
        }
    }
    return "";
}

// --- the picker ---------------------------------------------------------------------------------------------------------

#include "imgui.h"
#include "misc/cpp/imgui_stdlib.h"
#include "fhui.h"

// an input of a coordinate system with a searchable list of the database (button next to the field); lon and lat: the place
// in view, whose systems come first; width: of the field (0: the available width); true when the value changed
inline bool FHCrsPicker(const char * id, std::string & value, double lon, double lat, float width = 0.0f)
{
    float s = FHUI::Scale();
    const FHUI::Palette & c = FHUI::Colors();
    bool changed = false;
    ImGui::PushID(id);
    float bs = ImGui::GetFrameHeight();
    float w = width > 0.0f? width : ImGui::GetContentRegionAvail().x;
    ImGui::SetNextItemWidth(std::max(60.0f * s,w - bs - 4.0f * s));
    if(ImGui::InputTextWithHint("##crs","EPSG:4326",&value))
    {
        changed = true;
    }
    std::string nm = FHCrsName(value);
    if(!nm.empty() && ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("%s",nm.c_str());
    }
    ImGui::SameLine(0,4.0f * s);
    static std::string search;
    if(ImGui::Button(ICON_LC_LIST,ImVec2(bs,bs)))
    {
        search.clear();
        ImGui::OpenPopup("##crslist");
    }
    FHUI::Tooltip("Choose from all coordinate systems (EPSG, ESRI, IGNF)");
    ImGui::SetNextWindowSize(ImVec2(560.0f * s,420.0f * s),ImGuiCond_Always);
    if(ImGui::BeginPopup("##crslist"))
    {
        if(ImGui::IsWindowAppearing())
        {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##search",ICON_LC_SEARCH "  code, name or area: utm 31, rd new, lambert france, 3857",&search);
        bool place = std::isfinite(lon) && std::isfinite(lat);
        std::vector<const FHCrsInfo *> hits = FHCrsSearch(search,300,lon,lat);
        if(search.empty())
        {
            ImGui::TextColored(c.text_secondary,place? "Used at the place in view:" : "Type to search");
        }else
        {
            ImGui::TextColored(c.text_secondary,"%d found%s",(int)(hits.size()),hits.size() >= 300? " (the first 300)" : "");
        }
        if(FHCrsList().empty())
        {
            ImGui::TextColored(c.error,"The database of PROJ (proj.db) was not found");
        }
        ImGui::BeginChild("##hits",ImVec2(-1.0f,-1.0f));
        //the column of the names: after the widest code (bold), at most 40 % of the width; longer codes end in ...
        float row_w = ImGui::GetContentRegionAvail().x;
        float code_w = 90.0f * s;
        ImGui::PushFont(FHUI::Font(FHUI::FontBold));
        for(const FHCrsInfo * h : hits) code_w = std::max(code_w,ImGui::CalcTextSize(h->id.c_str()).x);
        float code_max = std::max(90.0f * s,0.4f * row_w);
        code_w = std::min(code_w,code_max);
        ImGui::PopFont();
        float name_x = 4.0f * s + code_w + 14.0f * s;
        //(a text cut to a width, ending in ... when it is longer)
        auto fit = [](const std::string & t, float w) -> std::string
        {
            if(ImGui::CalcTextSize(t.c_str()).x <= w) return t;
            size_t lo = 0, hi = t.size();
            while(lo < hi)
            {
                size_t m = (lo + hi + 1) / 2;
                std::string x = t.substr(0,m) + "...";
                if(ImGui::CalcTextSize(x.c_str()).x <= w) lo = m; else hi = m - 1;
            }
            //(not in the middle of a character of UTF-8)
            while(lo > 0 && (t[lo] & 0xC0) == 0x80) lo--;
            return t.substr(0,lo) + "...";
        };
        for(const FHCrsInfo * h : hits)
        {
            ImGui::PushID(h->id.c_str());
            bool sel = h->id == value;
            ImVec2 p0 = ImGui::GetCursorScreenPos();
            if(ImGui::Selectable("##row",sel,0,ImVec2(0,ImGui::GetTextLineHeight() * 2.0f + 4.0f * s)))
            {
                value = h->id;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            if(ImGui::IsItemHovered() && ImGui::CalcTextSize(h->id.c_str()).x > code_w) ImGui::SetTooltip("%s\n%s",h->id.c_str(),h->name.c_str());
            ImDrawList * dl = ImGui::GetWindowDrawList();
            ImU32 tc = ImGui::ColorConvertFloat4ToU32(h->deprecated? c.text_disabled : c.text);
            ImGui::PushFont(FHUI::Font(FHUI::FontBold));
            dl->AddText(ImVec2(p0.x + 4.0f * s,p0.y + 1.0f * s),tc,fit(h->id,code_w).c_str());
            ImGui::PopFont();
            float text_w = row_w - name_x - 6.0f * s;
            dl->AddText(ImVec2(p0.x + name_x,p0.y + 1.0f * s),tc,fit(h->name,text_w).c_str());
            std::string sub = h->kind + (h->deprecated? "  (deprecated)" : "") + "  \xc2\xb7  " + h->area;
            dl->AddText(ImVec2(p0.x + name_x,p0.y + ImGui::GetTextLineHeight() + 2.0f * s),ImGui::ColorConvertFloat4ToU32(c.text_secondary),fit(sub,text_w).c_str());
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return changed;
}

#endif // FHCRS_H
