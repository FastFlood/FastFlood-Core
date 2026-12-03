#include "../common/defines.h"

#if FF_HAS_VISUAL

/*
 * Projects: the state of the map in a file, to open it again later or on another computer.
 *
 * A project (.fhproj) is a JSON file:
 *   {
 *     "format": "fasthazard-project", "version": 1,
 *     "paths": "relative" | "absolute",
 *     "root": the root folder when it was saved (absolute, for information),
 *     "view": [west, east, south, north] (longitude, latitude), "map3d": false, "basemap": "satellite",
 *     "working_dir": a path,
 *     "layers": [ { "name", "kind": "file" | "tiles", "path", "abs", "visible", "opacity", "style": {...} }, ... ]
 *               (from the bottom to the top),
 *     "scripts": [ paths of the scripts open in the editor ]
 *   }
 * Paths are relative to the root folder (relative projects, the default, can be moved and copied with their data), or
 * absolute. When a project is opened another root folder can be given; a path that is not found is looked for as stored
 * and then by its file name in the root folder and its subfolders. Data that has no file (results of tools and scripts)
 * can be saved with the project, in the folder <project name>_data next to it.
 *
 * Opening adds the layers with OpenFile and AddTileLayer; their styles are applied when they are on the map (the layers
 * are added by the window between frames: ApplyProjectPending, every frame).
 */

#include "windowmanager.h"
#include "ui/fhshell.h"
#include "ui/fhrecent.h"
#include "layers/geo/maprasterlayer.h"
#include "layers/geo/mapvectorlayer.h"
#include "../common/registry/datacatalog.h"
#include "../util/platform/generalsettingsmanager.h"
#include "uiscripthost.h"
#include "commandrunner.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>
#include <iostream>

namespace fs = std::filesystem;
using json = nlohmann::json;

// --- paths --------------------------------------------------------------------------------------------------------------

// a path as stored: relative to root when it can be (the same drive), with forward slashes
static std::string FHProjectPath(const std::string & path, const fs::path & root, bool relative)
{
    std::error_code ec;
    fs::path p = fs::absolute(fs::path(path),ec);
    if(relative && !root.empty() && p.root_name() == root.root_name())
    {
        fs::path r = fs::relative(p,root,ec);
        if(!ec && !r.empty())
        {
            return r.generic_string();
        }
    }
    return p.generic_string();
}

// a file by its name in a folder and its subfolders (not too deep, not too many entries)
static std::string FHProjectFindByName(const fs::path & dir, const std::string & name)
{
    std::error_code ec;
    if(dir.empty() || !fs::is_directory(dir,ec))
    {
        return "";
    }
    size_t seen = 0;
    fs::recursive_directory_iterator it(dir,fs::directory_options::skip_permission_denied,ec), end;
    for(; !ec && it != end; it.increment(ec))
    {
        if(++seen > 50000)
        {
            break;
        }
        if(it.depth() > 6)
        {
            it.disable_recursion_pending();
            continue;
        }
        if(it->path().filename().string() == name && it->is_regular_file(ec))
        {
            return it->path().string();
        }
    }
    return "";
}

// a stored path on this computer: relative to root, as stored (absolute), then by its name; empty when not found
static std::string FHProjectResolve(const std::string & stored, const std::string & abs, const fs::path & root, const fs::path & project_dir)
{
    std::error_code ec;
    fs::path sp(stored);
    std::vector<fs::path> tries;
    if(sp.is_relative())
    {
        if(!root.empty()) tries.push_back(root / sp);
        tries.push_back(project_dir / sp);
    }else
    {
        tries.push_back(sp);
    }
    if(!abs.empty()) tries.push_back(fs::path(abs));
    for(const fs::path & t : tries)
    {
        if(fs::exists(t,ec))
        {
            return fs::absolute(t,ec).lexically_normal().string();
        }
    }
    std::string name = sp.filename().string();
    std::string found = FHProjectFindByName(root.empty()? project_dir : root,name);
    if(found.empty() && !root.empty() && root != project_dir)
    {
        found = FHProjectFindByName(project_dir,name);
    }
    return found;
}

// --- styles -------------------------------------------------------------------------------------------------------------

static json FHColorJson(const ColorF & c)
{
    return json::array({c.r,c.g,c.b,c.a});
}

static ColorF FHColorFrom(const json & j, const ColorF & def)
{
    if(!j.is_array() || j.size() < 4)
    {
        return def;
    }
    return ColorF(j[0].get<float>(),j[1].get<float>(),j[2].get<float>(),j[3].get<float>());
}

static json FHGradientJson(const ColorGradient & g)
{
    json j;
    j["stops"] = g.m_Gradient_Stops;
    json cs = json::array();
    for(const ColorF & c : g.m_Gradient_Colors)
    {
        cs.push_back(FHColorJson(c));
    }
    j["colors"] = cs;
    return j;
}

static void FHGradientFrom(const json & j, ColorGradient & g)
{
    if(!j.is_object() || !j.contains("stops") || !j.contains("colors") || j["stops"].size() != j["colors"].size() || j["stops"].size() < 2)
    {
        return;
    }
    g.m_Gradient_Stops = j["stops"].get<std::vector<float>>();
    g.m_Gradient_Colors.clear();
    for(const json & c : j["colors"])
    {
        g.m_Gradient_Colors.push_back(FHColorFrom(c,ColorF(0.0f,0.0f,0.0f,1.0f)));
    }
}

// the style of a layer as JSON: colors, range, opacity, interpolation, shading, points, lines and fills
static json FHStyleJson(const MapLayerStyle & st)
{
    json j;
    j["gradient"] = FHGradientJson(st.m_ColorGradientb1);
    j["min"] = st.m_Intervalb1.m_min;
    j["max"] = st.m_Intervalb1.m_max;
    j["transparency"] = st.m_transparency;
    j["interpolation"] = st.m_Interpolation;
    j["range_follow_view"] = st.m_RangeFollowView;
    j["range_manual"] = st.m_RangeManual;
    j["range_plow"] = st.m_RangePLow;
    j["range_phigh"] = st.m_RangePHigh;
    j["hillshade"] = {{"on",st.m_IsHS},{"mode",st.m_HSMode},{"azimuth",st.m_HSAngleHor},{"altitude",st.m_HSAngleVer},{"z",st.m_HSZ},{"zscale",st.m_ZScale}};
    j["point_size"] = st.m_PointSize;
    j["line"] = {{"color",FHColorJson(st.m_LineStyle.m_Color1)},{"color2",FHColorJson(st.m_LineStyle.m_Color2)},{"size",st.m_LineStyle.m_Size},
                 {"attribute",st.m_LineStyle.m_AttributeName},{"amin",st.m_LineStyle.m_AttributeInterval.m_min},{"amax",st.m_LineStyle.m_AttributeInterval.m_max},
                 {"gradient",FHGradientJson(st.m_LineStyle.m_ColorGradient1)}};
    j["fill"] = {{"color",FHColorJson(st.m_FillStyle.m_Color1)},{"color2",FHColorJson(st.m_FillStyle.m_Color2)},
                 {"attribute",st.m_FillStyle.m_AttributeName},{"amin",st.m_FillStyle.m_AttributeInterval.m_min},{"amax",st.m_FillStyle.m_AttributeInterval.m_max},
                 {"gradient",FHGradientJson(st.m_FillStyle.m_ColorGradient1)},{"lines",st.m_FillStyle.m_IsLines},{"line_size",st.m_FillStyle.m_LineSize},
                 {"line_spacing",st.m_FillStyle.m_LineSpacing},{"line_angle",st.m_FillStyle.m_LineAngle},{"pattern",st.m_FillStyle.m_PatternKind}};
    j["line"]["dash"] = st.m_LineStyle.m_Pattern.m_Pattern;
    j["outline"] = {{"own",st.m_OwnOutline},{"color",FHColorJson(st.m_OutlineStyle.m_Color1)},{"size",st.m_OutlineStyle.m_Size},{"dash",st.m_OutlineStyle.m_Pattern.m_Pattern}};
    j["icon"] = {{"name",st.m_PointIcon},{"color",st.m_IconColor},{"size",st.m_IconSize}};
    j["extrude"] = {{"on",st.m_Extrude3D},{"attribute",st.m_ExtrudeAttribute},{"height",st.m_ExtrudeHeight},{"scale",st.m_ExtrudeScale},
                    {"absolute",st.m_ExtrudeAbsolute},{"width",st.m_ExtrudeWidth}};
    return j;
}

// a style from JSON (what is not in the JSON stays as it is)
static void FHStyleFrom(const json & j, MapLayerStyle & st)
{
    if(!j.is_object())
    {
        return;
    }
    if(j.contains("gradient")) FHGradientFrom(j["gradient"],st.m_ColorGradientb1);
    st.m_Intervalb1.m_min = j.value("min",st.m_Intervalb1.m_min);
    st.m_Intervalb1.m_max = j.value("max",st.m_Intervalb1.m_max);
    st.m_transparency = j.value("transparency",st.m_transparency);
    st.m_Interpolation = j.value("interpolation",st.m_Interpolation);
    st.m_RangeFollowView = j.value("range_follow_view",st.m_RangeFollowView);
    st.m_RangeManual = j.value("range_manual",st.m_RangeManual);
    st.m_RangePLow = j.value("range_plow",st.m_RangePLow);
    st.m_RangePHigh = j.value("range_phigh",st.m_RangePHigh);
    if(j.contains("hillshade") && j["hillshade"].is_object())
    {
        const json & h = j["hillshade"];
        st.m_IsHS = h.value("on",st.m_IsHS);
        st.m_HSMode = h.value("mode",st.m_HSMode);
        st.m_HSAngleHor = h.value("azimuth",st.m_HSAngleHor);
        st.m_HSAngleVer = h.value("altitude",st.m_HSAngleVer);
        st.m_HSZ = h.value("z",st.m_HSZ);
        st.m_ZScale = h.value("zscale",st.m_ZScale);
    }
    st.m_PointSize = j.value("point_size",st.m_PointSize);
    if(j.contains("line") && j["line"].is_object())
    {
        const json & l = j["line"];
        st.m_LineStyle.m_Color1 = FHColorFrom(l.value("color",json()),st.m_LineStyle.m_Color1);
        st.m_LineStyle.m_Color2 = FHColorFrom(l.value("color2",json()),st.m_LineStyle.m_Color2);
        st.m_LineStyle.m_Size = l.value("size",st.m_LineStyle.m_Size);
        st.m_LineStyle.m_AttributeName = l.value("attribute",st.m_LineStyle.m_AttributeName);
        st.m_LineStyle.m_AttributeInterval.m_min = l.value("amin",st.m_LineStyle.m_AttributeInterval.m_min);
        st.m_LineStyle.m_AttributeInterval.m_max = l.value("amax",st.m_LineStyle.m_AttributeInterval.m_max);
        if(l.contains("gradient")) FHGradientFrom(l["gradient"],st.m_LineStyle.m_ColorGradient1);
        if(l.contains("dash") && l["dash"].is_array()) st.m_LineStyle.m_Pattern.m_Pattern = l["dash"].get<std::vector<int>>();
    }
    if(j.contains("fill") && j["fill"].is_object())
    {
        const json & f = j["fill"];
        st.m_FillStyle.m_Color1 = FHColorFrom(f.value("color",json()),st.m_FillStyle.m_Color1);
        st.m_FillStyle.m_Color2 = FHColorFrom(f.value("color2",json()),st.m_FillStyle.m_Color2);
        st.m_FillStyle.m_AttributeName = f.value("attribute",st.m_FillStyle.m_AttributeName);
        st.m_FillStyle.m_AttributeInterval.m_min = f.value("amin",st.m_FillStyle.m_AttributeInterval.m_min);
        st.m_FillStyle.m_AttributeInterval.m_max = f.value("amax",st.m_FillStyle.m_AttributeInterval.m_max);
        if(f.contains("gradient")) FHGradientFrom(f["gradient"],st.m_FillStyle.m_ColorGradient1);
        st.m_FillStyle.m_IsLines = f.value("lines",st.m_FillStyle.m_IsLines);
        st.m_FillStyle.m_LineSize = f.value("line_size",st.m_FillStyle.m_LineSize);
        st.m_FillStyle.m_LineSpacing = f.value("line_spacing",st.m_FillStyle.m_LineSpacing);
        st.m_FillStyle.m_LineAngle = f.value("line_angle",st.m_FillStyle.m_LineAngle);
        st.m_FillStyle.m_PatternKind = f.value("pattern",st.m_FillStyle.m_PatternKind);
    }
    if(j.contains("outline") && j["outline"].is_object())
    {
        const json & o = j["outline"];
        st.m_OwnOutline = o.value("own",st.m_OwnOutline);
        st.m_OutlineStyle.m_Color1 = FHColorFrom(o.value("color",json()),st.m_OutlineStyle.m_Color1);
        st.m_OutlineStyle.m_Size = o.value("size",st.m_OutlineStyle.m_Size);
        if(o.contains("dash") && o["dash"].is_array()) st.m_OutlineStyle.m_Pattern.m_Pattern = o["dash"].get<std::vector<int>>();
    }
    if(j.contains("icon") && j["icon"].is_object())
    {
        const json & ic = j["icon"];
        st.m_PointIcon = ic.value("name",st.m_PointIcon);
        st.m_IconColor = ic.value("color",st.m_IconColor);
        st.m_IconSize = ic.value("size",st.m_IconSize);
    }
    if(j.contains("extrude") && j["extrude"].is_object())
    {
        const json & e = j["extrude"];
        st.m_Extrude3D = e.value("on",st.m_Extrude3D);
        st.m_ExtrudeAttribute = e.value("attribute",st.m_ExtrudeAttribute);
        st.m_ExtrudeHeight = e.value("height",st.m_ExtrudeHeight);
        st.m_ExtrudeScale = e.value("scale",st.m_ExtrudeScale);
        st.m_ExtrudeAbsolute = e.value("absolute",st.m_ExtrudeAbsolute);
        st.m_ExtrudeWidth = e.value("width",st.m_ExtrudeWidth);
    }
}

// --- the scripts of the editor ------------------------------------------------------------------------------------------

std::vector<std::string> FHShell::OpenScriptFiles() const
{
    std::vector<std::string> r;
    for(const EditorTab & t : m_EditorTabs)
    {
        if(!t.path.empty())
        {
            r.push_back(t.path);
        }
    }
    return r;
}

// --- save ---------------------------------------------------------------------------------------------------------------

// a name that can be a file name
static std::string FHSafeFileName(const std::string & s)
{
    std::string r;
    for(char c : s)
    {
        r.push_back((std::isalnum((unsigned char)(c)) || c == '-' || c == '_' || c == '.')? c : '_');
    }
    return r.empty()? std::string("layer") : r;
}

bool FFUIWindow::SaveProject(const std::string & file_in, bool relative, bool save_data, std::string & report, bool session)
{
    std::error_code ec;
    fs::path file = fs::absolute(fs::path(file_in),ec);
    if(file.extension().empty())
    {
        file += ".fhproj";
    }
    fs::path dir = file.parent_path();
    fs::create_directories(dir,ec);
    fs::path root = dir;
    json j;
    j["format"] = "fasthazard-project";
    j["version"] = 1;
    j["paths"] = relative? "relative" : "absolute";
    j["root"] = root.generic_string();
    BoundingBox v;
    if(GetViewRegionWGS84(v))
    {
        j["view"] = {v.GetMinX(),v.GetMaxX(),v.GetMinY(),v.GetMaxY()};
    }
    j["map3d"] = m_Is3D;
    j["map_crs"] = m_MapCrs;
    j["basemap"] = m_BaseMap;
    std::string wd = m_Commands? m_Commands->working_dir : GetWorkingDir();
    if(!wd.empty())
    {
        j["working_dir"] = FHProjectPath(wd,root,relative);
    }
    json layers = json::array();
    std::vector<std::string> skipped;
    size_t saved_data = 0;
    for(const std::shared_ptr<UILayer> & l : Layers())
    {
        if(!l || l == m_BaseLayer || l == m_LiveLayer || l == m_LiveVectorLayer || l->GetStyleRP() == nullptr)
        {
            continue;
        }
        std::string name = l->GetName();
        std::string path = !l->GetFileNames().empty()? l->GetFileNames()[0] : std::string();
        if(path.empty())
        {
            if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get()))
            {
                if(rl->m_RasterDataProvider && !rl->m_RasterDataProvider->GetFiles().empty()) path = rl->m_RasterDataProvider->GetFiles()[0];
            }else if(MapVectorLayer * vl = dynamic_cast<MapVectorLayer *>(l.get()))
            {
                if(vl->m_VectorDataProvider && !vl->m_VectorDataProvider->GetFiles().empty()) path = vl->m_VectorDataProvider->GetFiles()[0];
            }
        }
        std::shared_ptr<DataItem> item = GetDataCatalog().Find(name);
        if(path.empty() && item && !item->Source().empty() && fs::exists(fs::path(item->Source()),ec))
        {
            path = item->Source();
        }
        //(the session keeps the files that were opened, not the outputs of runs or data without a file)
        if(session && (path.empty() || path.find("://") != std::string::npos || FHIsTemporaryOutput(path)))
        {
            continue;
        }
        json lj;
        lj["name"] = name;
        bool web = path.find("://") != std::string::npos;
        bool tiles = path.rfind("fhservice:",0) == 0 || (web && (path.find("{z}") != std::string::npos || path.find("{bbox-epsg-3857}") != std::string::npos || path.find("{q}") != std::string::npos));
        web = web || tiles;
        if(path.empty() && item && save_data)
        {
            //data without a file: written next to the project
            fs::path ddir = dir / (file.stem().string() + "_data");
            fs::create_directories(ddir,ec);
            bool vector = item->Kind() == DataKind::Vector;
            fs::path df = ddir / (FHSafeFileName(name) + (vector? ".gpkg" : ".tif"));
            if(GetDataCatalog().Save(name,df.string()))
            {
                path = df.string();
                saved_data++;
            }
        }
        if(path.empty())
        {
            skipped.push_back(name);
            continue;
        }
        lj["kind"] = tiles? "tiles" : "file";
        lj["path"] = web? path : FHProjectPath(path,root,relative);
        if(!web)
        {
            lj["abs"] = fs::absolute(fs::path(path),ec).generic_string();
        }
        lj["visible"] = l->IsActive();
        lj["style"] = FHStyleJson(*l->GetStyleRP());
        layers.push_back(lj);
    }
    j["layers"] = layers;
    json scripts = json::array();
    if(m_Shell)
    {
        for(const std::string & s : m_Shell->OpenScriptFiles())
        {
            scripts.push_back(FHProjectPath(s,root,relative));
        }
    }
    j["scripts"] = scripts;
    if(session && layers.empty())
    {
        //(the last session with files stays)
        report = "No files on the map";
        return false;
    }
    std::ofstream f(file,std::ios::binary);
    if(!f.good())
    {
        report = "Could not write " + file.string();
        return false;
    }
    f << j.dump(2);
    f.close();
    if(session)
    {
        report = std::to_string(layers.size()) + " files kept for the next start";
        return true;
    }
    m_ProjectFile = file.string();
    m_ProjectRoot = root.string();
    m_ProjectSerial++;
    FHRecentAdd("projects",m_ProjectFile);
    GeneralSettingsManager::getInstance().setSetting<std::string>("LastProject",m_ProjectFile);
    report = std::to_string(layers.size()) + " layers saved";
    if(saved_data > 0)
    {
        report += ", " + std::to_string(saved_data) + " without a file written to " + file.stem().string() + "_data";
    }
    if(!skipped.empty())
    {
        report += "; not saved (no file):";
        for(const std::string & s : skipped) report += " " + s;
    }
    return true;
}

// --- open ---------------------------------------------------------------------------------------------------------------

bool FFUIWindow::OpenProject(const std::string & file_in, const std::string & root_in, bool replace, std::vector<std::string> & missing, std::string & report, bool session)
{
    std::error_code ec;
    fs::path file = fs::absolute(fs::path(file_in),ec);
    std::ifstream f(file,std::ios::binary);
    if(!f.good())
    {
        report = "Could not read " + file.string();
        return false;
    }
    json j;
    try
    {
        f >> j;
    }catch(const std::exception & e)
    {
        report = std::string("Not a project file: ") + e.what();
        return false;
    }
    if(j.value("format",std::string()) != "fasthazard-project")
    {
        report = "Not a FastHazard project: " + file.string();
        return false;
    }
    fs::path dir = file.parent_path();
    fs::path root = root_in.empty()? dir : fs::absolute(fs::path(root_in),ec);
    if(replace)
    {
        for(const std::shared_ptr<UILayer> & l : Layers())
        {
            if(l && l != m_BaseLayer && l != m_LiveLayer && l != m_LiveVectorLayer)
            {
                RemoveLayer(l);
            }
        }
    }
    if(j.contains("map_crs") && j["map_crs"].is_string() && j["map_crs"].get<std::string>() != m_MapCrs)
    {
        std::string err;
        SetMapCrs(j["map_crs"].get<std::string>(),err);
    }
    if(j.contains("basemap") && j["basemap"].is_string())
    {
        SetBaseMap(j["basemap"].get<std::string>());
    }
    if(j.contains("working_dir") && j["working_dir"].is_string())
    {
        std::string wd = FHProjectResolve(j["working_dir"].get<std::string>(),"",root,dir);
        if(!wd.empty() && fs::is_directory(fs::path(wd),ec))
        {
            GetUIScriptHost().set_working_dir(wd);
        }
    }
    size_t opened = 0;
    if(j.contains("layers") && j["layers"].is_array())
    {
        for(const json & lj : j["layers"])
        {
            std::string kind = lj.value("kind",std::string("file"));
            std::string stored = lj.value("path",std::string());
            std::string name = lj.value("name",std::string());
            size_t uid = 0;
            if(kind == "tiles" || stored.find("://") != std::string::npos)
            {
                uid = kind == "tiles"? AddTileLayer(stored,name) : OpenFile(stored,true);
            }else
            {
                std::string p = FHProjectResolve(stored,lj.value("abs",std::string()),root,dir);
                if(p.empty())
                {
                    missing.push_back(stored);
                    continue;
                }
                uid = OpenFile(p,true);
            }
            if(uid > 1)
            {
                ProjectPending pp;
                pp.uid = uid;
                pp.settings = lj.dump();
                m_ProjectPending.push_back(pp);
            }
            opened++;
        }
    }
    if(m_Shell && j.contains("scripts") && j["scripts"].is_array())
    {
        for(const json & s : j["scripts"])
        {
            std::string p = s.is_string()? FHProjectResolve(s.get<std::string>(),"",root,dir) : std::string();
            if(!p.empty())
            {
                m_Shell->OpenScript(p);
            }else if(s.is_string())
            {
                missing.push_back(s.get<std::string>());
            }
        }
    }
    if(j.contains("view") && j["view"].is_array() && j["view"].size() == 4)
    {
        m_ProjectView = BoundingBox(j["view"][0].get<double>(),j["view"][1].get<double>(),j["view"][2].get<double>(),j["view"][3].get<double>());
        m_ProjectViewPending = true;
    }
    if(j.value("map3d",false) != m_Is3D)
    {
        Set3D(j.value("map3d",false));
    }
    m_ProjectMissing = missing;
    if(!session)
    {
        m_ProjectFile = file.string();
        m_ProjectRoot = root.string();
        m_ProjectSerial++;
        FHRecentAdd("projects",m_ProjectFile);
        GeneralSettingsManager::getInstance().setSetting<std::string>("LastProject",m_ProjectFile);
    }
    report = std::to_string(opened) + " layers opened";
    if(!missing.empty())
    {
        report += ", " + std::to_string(missing.size()) + " files not found (choose another root folder to look for them)";
    }
    return true;
}

void FFUIWindow::ApplyProjectPending()
{
    if(m_ProjectPending.empty())
    {
        if(m_ProjectViewPending)
        {
            m_ProjectViewPending = false;
            ZoomToWGS84(m_ProjectView);
        }
        return;
    }
    for(size_t i = 0; i < m_ProjectPending.size();)
    {
        ProjectPending & pp = m_ProjectPending[i];
        std::shared_ptr<UILayer> l = GetLayerByUID(pp.uid);
        if(!l || l->GetStyleRP() == nullptr)
        {
            //(not on the map yet; given up after about half a minute)
            if(++pp.frames > 2000)
            {
                m_ProjectPending.erase(m_ProjectPending.begin() + (long)(i));
            }else
            {
                i++;
            }
            continue;
        }
        try
        {
            json lj = json::parse(pp.settings);
            if(lj.contains("style"))
            {
                MapLayerStyle * st = l->GetStyleRP();
                FHStyleFrom(lj["style"],*st);
                if(l->IsHillshadeAble())
                {
                    l->SetHillshade(st->m_IsHS);
                }
            }
            l->SetActive(lj.value("visible",true));
        }catch(const std::exception & e)
        {
            //(the layer stays with its default style)
            std::cerr << "The style of a layer of the project could not be read: " << e.what() << std::endl;
        }
        if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get())) rl->m_DoDirectReplaceBufferUpdate = true;
        if(MapVectorLayer * vl = dynamic_cast<MapVectorLayer *>(l.get())) vl->m_DoDirectReplaceBufferUpdate = true;
        m_ProjectPending.erase(m_ProjectPending.begin() + (long)(i));
    }
}

// the style of a layer as text and back (the undo of style changes in the interface)
std::string FHStyleText(const MapLayerStyle & st)
{
    return FHStyleJson(st).dump();
}

bool FHStyleFromText(const std::string & text, MapLayerStyle & st)
{
    try
    {
        FHStyleFrom(json::parse(text),st);
        return true;
    }catch(const std::exception & e)
    {
        std::cerr << "A style could not be restored: " << e.what() << std::endl;
        return false;
    }
}

#endif
