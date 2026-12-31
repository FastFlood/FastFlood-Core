#ifndef UISCRIPTAPI_H
#define UISCRIPTAPI_H

/*
 * The interface in the scripting language
 *
 * Everything the user can do with the mouse can be done with a script: show data on the map, zoom, switch between 2D and
 * 3D, open panels and tool forms, run tools in the background, control simulations and look at their results over time.
 * The buttons of the interface run these same functions as commands (see uicommands.h), so the console shows the line
 * of script for every action.
 *
 * The window sets the functions of UIScriptHost; the script functions run them on the thread of the window.
 */

#include <thread>
#include <filesystem>
#include <chrono>
#include "ui/fhgradients.h"
#include <string>
#include <vector>
#include <functional>
#include <sstream>
#include "uicommands.h"
#include "../scripting/scriptengine.h"
#include "../external/angelscript/scriptarray.h"
#include "../geospatial/shape/boundingbox.h"
#include "../common/registry/toolregistry.h"
#include "../scripting/extensions/scriptregistry.h"
#include "../model/simulation.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhclimate.h"
#include "fhtiling.h"
#include "fhterraintools.h"
#include "fhstations.h"
#include "fhrivertools.h"
#include "fhterrainanalysis.h"
#include "fhinterpolation.h"
#include "fhstatstools.h"
#include "fhgistools.h"
#include "fhgisanalysis.h"
#include "fhtiletools.h"
#include "fhparallel.h"
#include "fhreclass.h"
#include "fhdemcondition.h"
#include "fhdesignstorm.h"
#include "fhmltools.h"
#include "fhtorch.h"
#include "fhvisibility.h"
#include "fhnetwork.h"
#include "fhscriptcharts.h"
#include "../scripting/extensions/scriptstats.h"
#include "../common/registry/adaptationdb.h"
#include "fhhydrotools.h"
#include <algorithm>
#include <memory>
#include "uiscripthost.h"
#include "ui/fhanimexport.h"
#include <thread>
#include <fstream>
#include <nlohmann/json.hpp>


// --- the script functions -----------------------------------------------------------------------------------------------

inline void UIScriptError(const std::string & msg)
{
    ScriptSetException(msg);
}


// false (with a script error and a message in the window) when the user can not do this, see FHAccessProblem
inline bool UIScriptAccess(const std::string & what, FHAccessNeed need)
{
    std::string problem = FHAccessProblem(what,need);
    if(problem.empty())
    {
        return true;
    }
    UIScriptHost & h = GetUIScriptHost();
    UIPost([&h, problem](){ if(h.message) h.message("Not signed in",problem); });
    UIScriptError(problem);
    return false;
}

inline bool UIScriptToolAccess(const ToolInfo & t)
{
    FHAccessNeed need;
    return !FHToolNeedsAccess(t,need) || UIScriptAccess(t.name.empty()? t.id : t.name,need);
}

// without a window (fhscript) there is no map: the functions that only show something do nothing then, so the same
// script runs in the program and on its own
inline bool UIScriptNoMap()
{
    return !GetUIScriptHost().show_data;
}

// a map as a layer, its data replaced in place when the layer is there (live results of a script that loops)
inline bool UIScriptMapLive(const std::string & name, const GeoMapf * m)
{
    if(m == nullptr || UIScriptNoMap())
    {
        return false;
    }
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ ok = h.live_map && h.live_map(name,m); });
    return ok;
}

inline void UIScriptMapShow(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    if(UIScriptNoMap())
    {
        return;
    }
    bool ok = false;
    UIInvoke([&](){ ok = h.show_data && h.show_data(name); });
    if(!ok)
    {
        UIScriptError("No dataset " + name + " to show (see DataSearch)");
    }
}

inline bool UIScriptVectorField(const std::string & vx_file, const std::string & vy_file, const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.add_vector_field) ok = h.add_vector_field(vx_file,vy_file,name); });
    return ok;
}

inline void UIScriptSetWorkingDir(const std::string & path)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_working_dir) h.set_working_dir(path); });
}

inline std::string UIScriptGetWorkingDir()
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.get_working_dir) r = h.get_working_dir(); });
    return r;
}

inline std::string UIScriptLayerFile(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.layer_file) r = h.layer_file(name); });
    return r;
}

inline bool UIScriptRevealInExplorer(const std::string & layer_or_path)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.reveal_in_explorer) ok = h.reveal_in_explorer(layer_or_path); });
    if(!ok)
    {
        UIScriptError("Could not reveal in Explorer: " + layer_or_path);
    }
    return ok;
}

// what a left click on a feature of a layer shows (auto, attributes, river, boundary, culvert, none)
inline void UIScriptSetLayerClick(const std::string & layer, const std::string & kind)
{
    static const std::set<std::string> kinds = {"","auto","attributes","river","boundary","culvert","none"};
    if(kinds.count(kind) == 0)
    {
        UIScriptError("SetLayerClick: unknown kind '" + kind + "' (auto, attributes, river, boundary, culvert or none)");
        return;
    }
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_layer_click) h.set_layer_click(layer,kind); });
}

inline bool UIScriptShowFeatureCard(const std::string & layer, int feature)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.show_feature_card) ok = h.show_feature_card(layer,feature); });
    if(!ok)
    {
        UIScriptError("ShowFeatureCard: layer '" + layer + "' has no feature " + std::to_string(feature));
    }
    return ok;
}

inline bool UIScriptSimHistorySave(const std::string & dir)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string report;
    UIInvoke([&](){ if(h.sim_history_save) ok = h.sim_history_save(dir,report); });
    if(!ok) UIScriptError("Could not save the history: " + report);
    return ok;
}

inline bool UIScriptSimHistoryOpen(const std::string & path)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string report;
    UIInvoke([&](){ if(h.sim_history_open) ok = h.sim_history_open(path,report); });
    // without a window there is no time slider to open it in: nothing to do
    if(!ok && !UIScriptNoMap()) UIScriptError("Could not open the history: " + report);
    return ok;
}

// an animation of a saved history (its folder or history.json): opened in the player, every frame shown on the map and
// written as a GIF or a video (by the extension of out); waits until it is written
inline bool UIScriptSimAnimation(const std::string & history, const std::string & out, double fps, int width, const std::string & title, int every)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string report;
    UIInvoke([&](){ if(h.sim_history_open) ok = h.sim_history_open(history,report); });
    if(!ok)
    {
        if(!UIScriptNoMap()) UIScriptError("Could not open the history: " + report);
        return false;
    }
    // the times of the frames
    std::filesystem::path hp(history);
    std::error_code ec;
    if(std::filesystem::is_directory(hp,ec)) hp /= "history.json";
    std::vector<double> times;
    try
    {
        std::ifstream in(hp);
        nlohmann::json j;
        in >> j;
        times = j.value("times",std::vector<double>());
    }catch(...) {}
    if(times.size() < 2) { UIScriptError("The history has fewer than two frames"); return false; }
    FHAnimationRequest req;
    req.source = 1;
    req.times = times;
    req.first = 0;
    req.last = times.size() - 1;
    req.every = std::max(1,every);
    req.path = out;
    req.fps = std::clamp(fps,0.5,60.0);
    req.max_width = std::max(0,width);
    req.title = title;
    req.stamp = true;
    req.history = hp.parent_path().string();
    UIInvoke([&](){ FHAnimationBegin(req); });
    // on the interface thread itself, as a command typed in the app, it is started and written while the app draws: no
    // waiting there, that would stop the drawing
    if(UIInvokeQueue::Get().IsUIThread()) return true;
    // the frames are written by the interface while it draws them
    while(true)
    {
        bool active = true;
        UIInvoke([&](){ active = FHAnimation().active; });
        if(!active) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    int done = 0;
    std::string rep;
    UIInvoke([&](){ done = FHAnimation().done; rep = FHAnimation().last_report; });
    if(done != 1) UIScriptError("The animation was not written: " + rep);
    return done == 1;
}

inline std::string UIScriptSimMaxMap(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.sim_max_map) r = h.sim_max_map(name); });
    return r;
}

inline bool UIScriptSetMapCrs(const std::string & crs)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string err;
    UIInvoke([&](){ if(h.set_map_crs) ok = h.set_map_crs(crs,err); });
    if(!ok) UIScriptError(err.empty()? "Could not set the coordinate system of the map" : err);
    return ok;
}

inline std::string UIScriptMapCrs()
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.map_crs) r = h.map_crs(); });
    return r;
}

#ifndef FH_UISCRIPTAPI_NO_DEFINITIONS
bool UIScriptProjectSave(const std::string & file, bool relative, bool save_data)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.project_save) ok = h.project_save(file,relative,save_data); });
    if(!ok)
    {
        UIScriptError("Could not save the project '" + file + "'");
    }
    return ok;
}

bool UIScriptProjectOpen(const std::string & file, const std::string & root, bool replace)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.project_open) ok = h.project_open(file,root,replace); });
    if(!ok)
    {
        UIScriptError("Could not open the project '" + file + "'");
    }
    return ok;
}
#endif

inline std::string UIScriptProjectFile()
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.project_file) r = h.project_file(); });
    return r;
}

inline bool UIScriptSelectFeatures(const std::string & layer, CScriptArray * features)
{
    UIScriptHost & h = GetUIScriptHost();
    std::vector<int> f;
    if(features != nullptr)
    {
        for(asUINT i = 0; i < features->GetSize(); i++) f.push_back(*static_cast<int*>(features->At(i)));
    }
    bool ok = false;
    UIInvoke([&](){ if(h.select_features) ok = h.select_features(layer,f); });
    return ok;
}

inline std::string UIScriptSelectedLayer()
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.selected_layer) r = h.selected_layer(); });
    return r;
}

inline CScriptArray * UIScriptSelectedFeatures()
{
    UIScriptHost & h = GetUIScriptHost();
    std::vector<int> f;
    UIInvoke([&](){ if(h.selected_features) f = h.selected_features(); });
    asIScriptContext * ctx = asGetActiveContext();
    if(ctx == nullptr) return nullptr;
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<int>"),(asUINT)(f.size()));
    for(asUINT i = 0; i < f.size(); i++) *static_cast<int*>(a->At(i)) = f[i];
    return a;
}

inline std::string UIScriptSelectionToLayer(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.selection_to_layer) r = h.selection_to_layer(name); });
    return r;
}

inline bool UIScriptSaveLayerAs(const std::string & layer, const std::string & path, const std::string & format)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.save_layer_as) ok = h.save_layer_as(layer,path,format); });
    if(!ok)
    {
        UIScriptError("Could not save layer '" + layer + "' to '" + path + "'");
    }
    return ok;
}

inline std::string UIScriptMapRasterWarp(const std::string & layer, const std::string & target, const std::string & interp, const std::string & out_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.raster_warp) r = h.raster_warp(layer,target,interp,out_name); });
    if(r.empty()) UIScriptError("Raster warp failed for layer: " + layer);
    return r;
}

inline std::string UIScriptMapRasterClip(const std::string & layer, const BoundingBox & area, const std::string & out_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.raster_clip) r = h.raster_clip(layer,area.GetMinX(),area.GetMinY(),area.GetMaxX(),area.GetMaxY(),out_name); });
    if(r.empty()) UIScriptError("Raster clip failed for layer: " + layer);
    return r;
}

inline std::string UIScriptMapRasterResample(const std::string & layer, double scale, const std::string & method, const std::string & out_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.raster_resample) r = h.raster_resample(layer,scale,method,out_name); });
    if(r.empty()) UIScriptError("Raster resample failed for layer: " + layer);
    return r;
}

inline std::string UIScriptMapRasterize(const std::string & vlayer, const std::string & rlayer, const std::string & attr, bool burn, double burn_val, const std::string & out_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.rasterize) r = h.rasterize(vlayer,rlayer,attr,burn,burn_val,out_name); });
    if(r.empty()) UIScriptError("Rasterize failed for layer: " + vlayer);
    return r;
}

inline std::string UIScriptMapVectorWarp(const std::string & layer, const std::string & target, const std::string & out_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.vector_warp) r = h.vector_warp(layer,target,out_name); });
    if(r.empty()) UIScriptError("Vector warp failed for layer: " + layer);
    return r;
}

inline std::string UIScriptMapVectorClip(const std::string & layer, const BoundingBox & area, const std::string & out_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.vector_clip) r = h.vector_clip(layer,area.GetMinX(),area.GetMinY(),area.GetMaxX(),area.GetMaxY(),out_name); });
    if(r.empty()) UIScriptError("Vector clip failed for layer: " + layer);
    return r;
}

inline void UIScriptMapRemove(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.remove_layer) h.remove_layer(name); });
}

inline void UIScriptLayerVisible(const std::string & name, bool v)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_layer_visible) h.set_layer_visible(name,v); });
}

inline void UIScriptLayerOpacity(const std::string & name, double v)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_layer_opacity) h.set_layer_opacity(name,v); });
}

inline CScriptArray * UIScriptLayers()
{
    UIScriptHost & h = GetUIScriptHost();
    std::vector<std::string> names;
    UIInvoke([&](){ if(h.layer_names) names = h.layer_names(); });
    return ScriptStringArray(names);
}

inline void UIScriptZoom(const BoundingBox & b)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.zoom_to) h.zoom_to(b); });
}

inline void UIScriptZoomLayer(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.zoom_to_layer) h.zoom_to_layer(name); });
}

inline void UIScriptZoomData()
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.zoom_to_data) h.zoom_to_data(); });
}

inline void UIScriptMoveLayer(const std::string & name, int delta)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.move_layer) h.move_layer(name,delta); });
}

// renames a layer (and its data in the catalog): the name it got, unique among the layers and the data
inline std::string UIScriptRenameLayer(const std::string & name, const std::string & new_name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.rename_layer) r = h.rename_layer(name,new_name); });
    if(r.empty() && !UIScriptNoMap())
    {
        UIScriptError("MapLayerRename: no layer " + name + " or no new name");
    }
    return r;
}

// the whole style of a layer as JSON (the colors, range, drawing, hillshade, lines, fills, icons, 3D), and back: what is
// not in the JSON stays as it is, so a part of it changes only that part
inline bool UIScriptLayerStyle(const std::string & name, const std::string & style)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string err;
    UIInvoke([&](){ if(h.set_layer_style) ok = h.set_layer_style(name,style,err); else err = "the map is not available"; });
    if(!ok && !UIScriptNoMap())
    {
        UIScriptError("MapLayerStyle " + name + ": " + err);
    }
    return ok;
}

inline std::string UIScriptLayerStyleOf(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.layer_style) r = h.layer_style(name); });
    return r;
}

// the style of a vector layer from text (see fhvectorstyle.h)
inline bool UIScriptVectorStyle(const std::string & name, const std::string & style)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string err;
    UIInvoke([&](){ if(h.set_vector_style) ok = h.set_vector_style(name,style,err); else err = "the map is not available"; });
    if(!ok && !UIScriptNoMap())
    {
        UIScriptError("MapVectorStyle " + name + ": " + err);
    }
    return ok;
}

inline bool UIScriptLayerColors(const std::string & name, const std::string & gradient)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.set_layer_colors) ok = h.set_layer_colors(name,gradient); });
    if(!ok && !UIScriptNoMap())
    {
        UIScriptError("No layer " + name + " or no gradient " + gradient + " (see ColorGradients)");
    }
    return ok;
}

// shows another band of a layer of a cloud optimized geotiff (band 1 is the first)
inline bool UIScriptLayerBand(const std::string & name, int band)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.set_layer_band) ok = h.set_layer_band(name,band - 1); });
    if(!ok && !UIScriptNoMap())
    {
        UIScriptError("No cloud geotiff layer " + name + " with band " + std::to_string(band));
    }
    return ok;
}

inline bool UIScriptLayerRange(const std::string & name, double mn, double mx)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.set_layer_range) ok = h.set_layer_range(name,mn,mx); });
    return ok;
}

// the hillshade of a layer: mode none (off), grey (one sun), multi (multidirectional, tinted) or hybrid (the colors with the
// shade), the sun (azimuth clockwise from the north, altitude above the horizon, degrees) and the vertical exaggeration
inline bool UIScriptLayerHillshade(const std::string & name, const std::string & mode, double az, double alt, double z)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.set_layer_hillshade) ok = h.set_layer_hillshade(name,mode,az,alt,z); });
    return ok;
}

// how a raster layer is drawn between the cells: nearest (the cells as blocks), linear or bicubic
inline bool UIScriptLayerInterpolation(const std::string & name, const std::string & mode)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.set_layer_interpolation) ok = h.set_layer_interpolation(name,mode); });
    return ok;
}

// the range of the colors of a layer from its histogram: percentiles (0 and 100: all values), of the cells in view only
inline bool UIScriptLayerAutoRange(const std::string & name, double plow, double phigh, bool view)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.auto_layer_range) ok = h.auto_layer_range(name,plow,phigh,view); });
    return ok;
}

inline CScriptArray * UIScriptGradients()
{
    std::vector<std::string> names;
    for(const FHGradientPreset & g : FHGradients())
    {
        names.push_back(g.name);
    }
    return ScriptStringArray(names);
}

inline BoundingBox UIScriptView()
{
    UIScriptHost & h = GetUIScriptHost();
    BoundingBox b;
    UIInvoke([&](){ if(h.get_view) h.get_view(b); });
    return b;
}

inline void UIScriptSet3D(bool v)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_3d) h.set_3d(v); });
}

inline bool UIScriptIs3D()
{
    UIScriptHost & h = GetUIScriptHost();
    bool v = false;
    UIInvoke([&](){ v = h.is_3d && h.is_3d(); });
    return v;
}

inline void UIScriptBasemap(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.add_basemap) h.add_basemap(name); });
}

inline bool UIScriptScreenshot(const std::string & file)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ ok = h.screenshot && h.screenshot(file); });
    return ok;
}

// saves a chart of the Charts panel as an image (png, jpg, bmp): the panel is opened, the chart drawn, and that part of
// the window saved; waits until the file is written
inline bool UIScriptChartSave(const std::string & title, const std::string & file)
{
    UIScriptHost & h = GetUIScriptHost();
    if(UIScriptNoMap())
    {
        return false;
    }
    UIInvoke([&](){ if(h.show_panel) h.show_panel("charts"); });
    std::error_code ec;
    std::filesystem::remove(file,ec);
    FHChartRect r;
    for(int i = 0; i < 40 && !GetScriptChartRects().Get(title,r); i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    // two frames so the chart is drawn where it is now
    std::this_thread::sleep_for(std::chrono::milliseconds(150));
    if(!GetScriptChartRects().Get(title,r))
    {
        ScriptSetException("There is no chart " + title + " in the Charts panel");
        return false;
    }
    bool ok = false;
    UIInvoke([&](){ ok = h.screenshot_rect && h.screenshot_rect(file,r.x,r.y,r.w,r.h); });
    for(int i = 0; ok && i < 60 && !std::filesystem::exists(file,ec); i++)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return ok && std::filesystem::exists(file,ec);
}

inline void UIScriptPanel(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.show_panel) h.show_panel(name); });
}

inline void UIScriptTool(const std::string & id)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ ok = h.open_tool && h.open_tool(id); });
    if(!ok)
    {
        UIScriptError("No tool " + id + " (see ToolSearch)");
    }
}

inline void UIScriptMessage(const std::string & title, const std::string & text)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.message) h.message(title,text); });
}

inline void UIScriptTheme(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_theme) h.set_theme(name); });
}

inline void UIScriptRibbon(bool always_open)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_ribbon) h.set_ribbon(always_open); });
}

inline void UIScriptAutoShow(bool v)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.set_auto_show) h.set_auto_show(v); });
}


// --- the hazard models with the same simple parameters ---------------------------------------------------------------
//
// RunHazard("flood", area, process, detail, return_period, options) runs the automatic hazard workflow of a model:
//  - area: the region (longitude and latitude),
//  - process, detail and return period: matched to the options of the model by their meaning (empty or 0: the default),
//  - options: "name=value; name=value" for anything else: options of the automatic workflow, or options of the model
//    program (for example dem=my_dem.tif or rain=rainfall_series.tif) that replace a single input dataset.
// RunFlood, RunLandslide, ... are the same for one model. The models describe their own options, so new models and new
// options work without changes here (see HazardOptions).

// while a tile of TileArea or TileMaps runs: the data its script adds (removed after the tile, not shown on the map)
inline thread_local std::vector<std::string> * g_UITileScratch = nullptr;

inline void UIShowOutputs(const std::vector<std::shared_ptr<DataItem>> & items)
{
    UIScriptHost & h = GetUIScriptHost();
    for(const auto & o : items)
    {
        if(g_UITileScratch != nullptr)
        {
            g_UITileScratch->push_back(o->Name());
            continue;
        }
        if(o->Kind() == DataKind::Raster || o->Kind() == DataKind::Vector)
        {
            std::string n = o->Name();
            UIPost([&h, n](){ if(h.show_data) h.show_data(n); });
        }
    }
}

// the automatic tool of a hazard (flood, landslide, wind, ...), nullptr when there is none
inline const ToolInfo * UIHazardTool(const std::string & hazard, std::string * program = nullptr)
{
    auto low = [](std::string x){ std::transform(x.begin(),x.end(),x.begin(),[](unsigned char c){ return (char)(std::tolower(c)); }); return x; };
    std::string h = low(hazard);
    if(h == "landslide" || h == "landslides") h = "slide";
    if(h == "coastal") h = "coast";
    if(h == "fire") h = "wildfire";
    for(const CommandLineProgram & p : GetCommandLinePrograms())
    {
        std::string shortname = p.name.rfind("Fast",0) == 0? p.name.substr(4) : p.name;
        if(low(shortname) == h || low(p.id) == h || low(p.name) == h || low(p.executable) == h)
        {
            if(program != nullptr)
            {
                *program = p.name;
            }
            return GetToolRegistry().Find("AutoHazard" + shortname);
        }
    }
    return nullptr;
}

// the parameter of the tool whose name or label has one of the words
inline std::string UIHazardParam(const ToolInfo & t, const std::vector<std::string> & words)
{
    for(const ToolParam & p : t.params)
    {
        std::string l = p.name + " " + p.label;
        std::transform(l.begin(),l.end(),l.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        for(const std::string & w : words)
        {
            if(l.find(w) != std::string::npos)
            {
                return p.name;
            }
        }
    }
    return "";
}

// the arguments of the tool from the simple parameters and the options
inline bool UIHazardArgs(const ToolInfo & t, const BoundingBox & area, const std::string & process, const std::string & detail, double return_period, const std::string & options, ToolContext & ctx, std::string & err)
{
    std::ostringstream a;
    a.precision(12);
    a << "area=" << area.GetMinX() << " " << area.GetMinY() << " " << area.GetMaxX() << " " << area.GetMaxY();
    auto add = [&](const std::vector<std::string> & words, const std::string & value)
    {
        if(value.empty())
        {
            return;
        }
        std::string n = UIHazardParam(t,words);
        if(!n.empty())
        {
            a << "; " << n << "=" << value;
        }
    };
    add({"process","type","scenario","event","hazard"},process);
    add({"detail","resolution","level","quality"},detail);
    if(return_period > 0.0)
    {
        std::ostringstream rp;
        rp << return_period;
        add({"return","period","rp"},rp.str());
    }
    //options: parameters of the tool, or options of the model program (added to its command line)
    ToolArgs opts;
    ScriptParseToolArgs(options,opts);
    std::string extra;
    std::stringstream ss(options);
    std::string part;
    while(std::getline(ss,part,';'))
    {
        size_t eq = part.find('=');
        if(eq == std::string::npos)
        {
            continue;
        }
        auto trim = [](std::string x){ size_t b = x.find_first_not_of(" \t"); size_t e = x.find_last_not_of(" \t"); return b == std::string::npos? std::string() : x.substr(b,e - b + 1); };
        std::string k = trim(part.substr(0,eq)), v = trim(part.substr(eq + 1));
        if(t.Param(k) != nullptr)
        {
            a << "; " << k << "=" << v;
        }else if(!k.empty())
        {
            extra += (extra.empty()? "" : " ") + std::string("-") + k + (v.empty()? "" : " " + v);
        }
    }
    if(!extra.empty())
    {
        if(t.Param("extra_arguments") == nullptr)
        {
            err = "The model has no option for: " + extra;
            return false;
        }
        a << "; extra_arguments=" << extra;
    }
    return UIParseToolArgs(t,a.str(),ctx.args,err);
}

inline CScriptArray * UIScriptRunHazard(const std::string & hazard, const BoundingBox & area, const std::string & process, const std::string & detail, double return_period, const std::string & options)
{
    const ToolInfo * t = UIHazardTool(hazard);
    if(t == nullptr)
    {
        UIScriptError("No hazard model " + hazard + " (see HazardModels)");
        return ScriptStringArray({});
    }
    if(!UIScriptToolAccess(*t))
    {
        return ScriptStringArray({});
    }
    ToolContext ctx;
    std::string err;
    //tiles=single or tiles=ab (with tile_size, tile_overlap, ...) runs the model on tiles and blends them
    std::string opts = options;
    FHTiling tiling;
    bool tiled = false;
    if(!FHTiling::Extract(opts,tiling,tiled,err) || !UIHazardArgs(*t,area,process,detail,return_period,opts,ctx,err))
    {
        UIScriptError(err);
        return ScriptStringArray({});
    }
    ctx.on_log = [](const std::string & l){ FF::cout << l << std::endl; };
    if(tiled && tiling.Enabled())
    {
        t->ApplyDefaults(ctx.args);
        FHTiledResult res;
        if(!FHRunToolTiled(*t,ctx.args,ctx,tiling,res))
        {
            UIScriptError(ctx.error);
            return ScriptStringArray({});
        }
    }else if(!GetToolRegistry().Run(t->id,ctx))
    {
        UIScriptError(ctx.error);
        return ScriptStringArray({});
    }
    std::vector<std::string> names;
    for(const auto & o : ctx.Outputs())
    {
        names.push_back(o->Name());
    }
    UIShowOutputs(ctx.Outputs());
    return ScriptStringArray(names);
}

inline uint64_t UIScriptRunHazardAsync(const std::string & hazard, const BoundingBox & area, const std::string & process, const std::string & detail, double return_period, const std::string & options)
{
    const ToolInfo * t = UIHazardTool(hazard);
    if(t == nullptr)
    {
        UIScriptError("No hazard model " + hazard + " (see HazardModels)");
        return 0;
    }
    if(!UIScriptToolAccess(*t))
    {
        return 0;
    }
    auto ctx = std::make_shared<ToolContext>();
    std::string err;
    std::string opts = options;
    FHTiling tiling;
    bool tiled = false;
    if(!FHTiling::Extract(opts,tiling,tiled,err) || !UIHazardArgs(*t,area,process,detail,return_period,opts,*ctx,err))
    {
        UIScriptError(err);
        return 0;
    }
    if(tiled && tiling.Enabled())
    {
        FHRegisterTiledRunTool();
        ctx->args.Set("tool",t->id);
        ctx->args.Set("tiling",tiling.Text());
        std::shared_ptr<ToolRun> run = GetToolRunManager().Start("TiledRun",ctx);
        return run? (uint64_t)(run->id) : 0;
    }
    std::shared_ptr<ToolRun> run = GetToolRunManager().Start(t->id,ctx);
    return run? (uint64_t)(run->id) : 0;
}

inline CScriptArray * UIScriptHazardModels()
{
    std::vector<std::string> names;
    for(const CommandLineProgram & p : GetCommandLinePrograms())
    {
        std::string shortname = p.name.rfind("Fast",0) == 0? p.name.substr(4) : p.name;
        if(GetToolRegistry().Find("AutoHazard" + shortname) != nullptr)
        {
            names.push_back(shortname);
        }
    }
    return ScriptStringArray(names);
}

// the options of a hazard model: the parameters of its automatic workflow and the options of its program
inline std::string UIScriptHazardOptions(const std::string & hazard)
{
    std::string program;
    const ToolInfo * t = UIHazardTool(hazard,&program);
    if(t == nullptr)
    {
        return "No hazard model " + hazard;
    }
    std::ostringstream o;
    o << t->name << "\n\nSimple parameters: area, process, detail, return_period\n";
    o << "  process -> " << UIHazardParam(*t,{"process","type","scenario","event","hazard"}) << "\n";
    o << "  detail -> " << UIHazardParam(*t,{"detail","resolution","level","quality"}) << "\n";
    o << "  return_period -> " << UIHazardParam(*t,{"return","period","rp"}) << "\n\nOptions of the workflow (options = \"name=value; ...\"):\n";
    for(const ToolParam & p : t->params)
    {
        o << "  " << p.name << " (" << ParamTypeName(p.type) << (p.default_value.empty()? "" : ", default " + p.default_value) << ")";
        if(!p.choices.empty())
        {
            o << " one of:";
            for(const std::string & c : p.choices) o << " " << c;
        }
        o << "\n";
    }
    o << "\nAny other name=value is passed to the model program as -name value, for example to replace an input dataset\n";
    o << "(see ToolHelp(\"Run" << program << "\") for all options of the program).\n";
    return o.str();
}

// runs a tool in the background (the run shows in the runs panel), returns the number of the run
inline uint64_t UIScriptRunToolAsync(const std::string & id, const std::string & args)
{
    const ToolInfo * info = GetToolRegistry().Find(id);
    if(info == nullptr)
    {
        UIScriptError("No tool " + id + " (see ToolSearch)");
        return 0;
    }
    if(!UIScriptToolAccess(*info))
    {
        return 0;
    }
    auto ctx = std::make_shared<ToolContext>();
    std::string err;
    if(!UIParseToolArgs(*info,args,ctx->args,err))
    {
        UIScriptError(err);
        return 0;
    }
    std::shared_ptr<ToolRun> run = GetToolRunManager().Start(id,ctx);
    return run? (uint64_t)(run->id) : 0;
}

inline void UIScriptRunCancel(uint64_t id)
{
    GetToolRunManager().Cancel((size_t)id);
}

// a run by its number (nullptr when there is none, for example after the finished runs were cleared)
inline std::shared_ptr<ToolRun> UIScriptFindRun(uint64_t id)
{
    for(const std::shared_ptr<ToolRun> & r : GetToolRunManager().Runs())
    {
        if((uint64_t)(r->id) == id)
        {
            return r;
        }
    }
    return nullptr;
}

// the progress of a run (0 to 1; 1 when it has finished)
inline double UIScriptRunProgress(uint64_t id)
{
    std::shared_ptr<ToolRun> r = UIScriptFindRun(id);
    if(!r || !r->ctx)
    {
        return 1.0;
    }
    return r->State() == ToolRunState::Running? r->ctx->progress.load() : 1.0;
}

// the state of a run: running, done, failed, cancelled or unknown
inline std::string UIScriptRunState(uint64_t id)
{
    std::shared_ptr<ToolRun> r = UIScriptFindRun(id);
    if(!r)
    {
        return "unknown";
    }
    switch(r->State())
    {
        case ToolRunState::Running: return "running";
        case ToolRunState::Done: return "done";
        case ToolRunState::Failed: return "failed";
        case ToolRunState::Cancelled: return "cancelled";
    }
    return "unknown";
}

// the status line of a run (what it is doing), or its error when it failed
inline std::string UIScriptRunStatus(uint64_t id)
{
    std::shared_ptr<ToolRun> r = UIScriptFindRun(id);
    if(!r || !r->ctx)
    {
        return "";
    }
    if(r->State() == ToolRunState::Failed)
    {
        return r->ctx->error;
    }
    return r->ctx->Status();
}

inline bool UIScriptRunDone(uint64_t id)
{
    std::shared_ptr<ToolRun> r = UIScriptFindRun(id);
    return !r || r->State() != ToolRunState::Running;
}

// the result of a finished run: its result text, or the names of its outputs (one per line)
inline std::string UIScriptRunResult(uint64_t id)
{
    std::shared_ptr<ToolRun> r = UIScriptFindRun(id);
    if(!r || !r->ctx || r->State() == ToolRunState::Running)
    {
        return "";
    }
    if(!r->ctx->result_text.empty())
    {
        return r->ctx->result_text;
    }
    std::string s;
    for(const std::shared_ptr<DataItem> & d : r->ctx->Outputs())
    {
        s += (s.empty()? "" : "\n") + d->Name();
    }
    return s;
}

// the log of a run from a line on
inline std::string UIScriptRunLog(uint64_t id, int from)
{
    std::shared_ptr<ToolRun> r = UIScriptFindRun(id);
    if(!r || !r->ctx)
    {
        return "";
    }
    std::string s;
    for(const std::string & l : r->ctx->LogLines((size_t)(std::max(0,from))))
    {
        s += l + "\n";
    }
    return s;
}

// waits until a run has finished (at most seconds; < 0: no limit), printing its progress now and then; true when done
inline bool UIScriptRunWait(uint64_t id, double seconds)
{
    auto start = std::chrono::steady_clock::now();
    int last = -1;
    while(!UIScriptRunDone(id))
    {
        double el = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if(seconds >= 0.0 && el > seconds)
        {
            return false;
        }
        int pct = (int)(UIScriptRunProgress(id) * 100.0);
        if(pct / 10 != last / 10)
        {
            last = pct;
            AS_PRINT_STRING(std::to_string(pct) + "% " + UIScriptRunStatus(id));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
    return UIScriptRunState(id) == "done";
}

inline bool UIScriptSimStart(const std::string & type, const std::string & args)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ ok = h.sim_start && h.sim_start(type,args); });
    return ok;
}

inline void UIScriptSimControl(const std::string & what)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.sim_control) h.sim_control(what); });
}
inline void UIScriptSimPlay() { UIScriptSimControl("play"); }
inline void UIScriptSimPause() { UIScriptSimControl("pause"); }
inline void UIScriptSimStep() { UIScriptSimControl("step"); }
inline void UIScriptSimStop() { UIScriptSimControl("stop"); }

inline void UIScriptSimSeek(double hours)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.sim_seek) h.sim_seek(hours); });
}

inline void UIScriptSimShow(const std::string & name)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.sim_show) h.sim_show(name); });
}

inline void UIScriptProfile(const std::string & layer, double lon0, double lat0, double lon1, double lat1)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.profile) h.profile(layer,lon0,lat0,lon1,lat1); });
}

inline bool UIScriptAddTileLayer(const std::string & url, const std::string & name, int max_zoom)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    UIInvoke([&](){ if(h.add_tile_layer) ok = h.add_tile_layer(url,name,max_zoom); });
    if(!ok)
    {
        UIScriptError("Not a tile address: " + url + " (needs {z}, {x} and {y}, or {bbox-epsg-3857} for a WMS)");
    }
    return ok;
}

inline bool UIScriptMapExport(const std::string & path, const std::string & options)
{
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string err;
    UIInvoke([&](){ if(h.map_export) ok = h.map_export(path,options,err); });
    if(!ok)
    {
        UIScriptError(err.empty()? std::string("The map could not be exported") : err);
        return false;
    }
    //the image is made after the next frame: wait for it (at most a minute)
    for(int i = 0; i < 1200; i++)
    {
        int d = 0;
        UIInvoke([&](){ if(h.map_export_done) d = h.map_export_done(); });
        if(d != 0)
        {
            if(d < 0) UIScriptError("The map could not be exported to " + path);
            return d > 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    UIScriptError("The export of the map took too long");
    return false;
}

inline void UIScriptEditLayer(const std::string & layer)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.edit_layer) h.edit_layer(layer); });
}

inline void UIScriptTimeSeries(double lon, double lat)
{
    UIScriptHost & h = GetUIScriptHost();
    UIInvoke([&](){ if(h.time_series) h.time_series(lon,lat); });
}

// waits until the simulation is done (or stopped), for scripts that run a simulation and then use its results
inline bool UIScriptSimWait(double timeout_seconds)
{
    UIScriptHost & h = GetUIScriptHost();
    auto start = std::chrono::steady_clock::now();
    while(true)
    {
        SimulationRunner * r = h.sim_runner? h.sim_runner() : nullptr;
        if(r == nullptr || !r->Active())
        {
            return r != nullptr && r->GetState() == SimulationRunner::State::Done;
        }
        if(timeout_seconds > 0.0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() > timeout_seconds)
        {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
}

inline double UIScriptSimTime()
{
    UIScriptHost & h = GetUIScriptHost();
    SimulationRunner * r = h.sim_runner? h.sim_runner() : nullptr;
    if(r == nullptr)
    {
        return 0.0;
    }
    return r->Snapshot().time/3600.0;
}

// --- tiled runs ---------------------------------------------------------------------------------------------------------
//
// Every model and map function can run on tiles of a large area, with the results blended into one map per output (and
// written as cloud optimized geotiffs). The tiling is a short text: "ab" (two staggered grids, the default), "single", and
// options: size (km, 25), overlap (fraction, 0.1), blend (smooth, linear, none), combine (max, mean), folder, parallel.
//  - RunFlood(area, "flashflood", "medium", 100, "tiles=ab; tile_size=25")    any hazard model, tiles as options
//  - RunTiled("DTMFilter", "dem=srtm", "ab")                                 any tool with an area or input maps
//  - TileArea(function, area, "ab", "names")                                 a script function for every tile of an area
//  - TileMaps(function, {dem, rain}, "ab", "names")                          a script function for every tile of maps
// The functions return the names of the blended maps in the data catalog.

inline CScriptArray * UIScriptRunTiled(const std::string & id, const std::string & args, const std::string & tiling)
{
    const ToolInfo * info = GetToolRegistry().Find(id);
    if(info == nullptr)
    {
        UIScriptError("No tool " + id + " (see ToolSearch)");
        return ScriptStringArray({});
    }
    if(FHToolTileKind(*info) == FHTileKind::None)
    {
        UIScriptError(id + " can not run tiled: it has no area or input map");
        return ScriptStringArray({});
    }
    if(!UIScriptToolAccess(*info))
    {
        return ScriptStringArray({});
    }
    FHTiling tl;
    std::string err;
    ToolContext ctx;
    if(!FHTiling::Parse(tiling,tl,err) || !UIParseToolArgs(*info,args,ctx.args,err))
    {
        UIScriptError(err);
        return ScriptStringArray({});
    }
    ctx.on_log = [](const std::string & l){ FF::cout << l << std::endl; };
    FHTiledResult res;
    if(!FHRunToolTiled(*info,ctx.args,ctx,tl,res))
    {
        UIScriptError(ctx.error);
        return ScriptStringArray({});
    }
    UIShowOutputs(ctx.Outputs());
    return ScriptStringArray(res.names);
}

inline uint64_t UIScriptRunTiledAsync(const std::string & id, const std::string & args, const std::string & tiling)
{
    const ToolInfo * info = GetToolRegistry().Find(id);
    if(info == nullptr)
    {
        UIScriptError("No tool " + id + " (see ToolSearch)");
        return 0;
    }
    if(!UIScriptToolAccess(*info))
    {
        return 0;
    }
    FHTiling tl;
    std::string err;
    if(!FHTiling::Parse(tiling,tl,err))
    {
        UIScriptError(err);
        return 0;
    }
    FHRegisterTiledRunTool();
    auto ctx = std::make_shared<ToolContext>();
    ctx->args.Set("tool",id);
    ctx->args.Set("arguments",args);
    ctx->args.Set("tiling",tl.Text());
    std::shared_ptr<ToolRun> run = GetToolRunManager().Start("TiledRun",ctx);
    return run? (uint64_t)(run->id) : 0;
}

// calls a script function with one argument from within a running script, the returned array (with a reference) or
// nullptr with the error
inline CScriptArray * UIScriptCallTile(asIScriptFunction * fn, void * arg, std::string & err)
{
    asIScriptContext * c = asGetActiveContext();
    if(c == nullptr || fn == nullptr)
    {
        err = "no script function";
        return nullptr;
    }
    if(c->PushState() < 0)
    {
        err = "can not call the function from here";
        return nullptr;
    }
    CScriptArray * a = nullptr;
    if(c->Prepare(fn) >= 0 && c->SetArgObject(0,arg) >= 0)
    {
        int r = c->Execute();
        if(r == asEXECUTION_FINISHED)
        {
            a = static_cast<CScriptArray *>(c->GetReturnObject());
            if(a != nullptr)
            {
                a->AddRef();
            }else
            {
                err = "the function returned no maps";
            }
        }else if(r == asEXECUTION_EXCEPTION)
        {
            err = c->GetExceptionString() == nullptr? std::string("exception") : std::string(c->GetExceptionString());
        }else
        {
            err = "the function did not finish";
        }
    }else
    {
        err = "can not prepare the function";
    }
    c->PopState();
    return a;
}

// the maps of an array returned by a tile function, named by names (a, b, c) or output_1, output_2, ...
inline void UIScriptTileCollect(CScriptArray * a, const std::vector<std::string> & names, FHTileOutputs & out)
{
    std::shared_ptr<void> hold(a,[](void * p){ static_cast<CScriptArray *>(p)->Release(); });
    for(asUINT i = 0; i < a->GetSize(); i++)
    {
        GeoMapf * m = *static_cast<GeoMapf **>(a->At(i));
        std::string n = i < names.size()? names[i] : "output_" + std::to_string(i + 1);
        out.Add(n,m,hold);
    }
}

inline std::vector<std::string> UIScriptSplitNames(const std::string & s)
{
    std::vector<std::string> v;
    std::string cur;
    for(char ch : s + ",")
    {
        if(ch == ',' || ch == ';')
        {
            v.push_back(FHTiling::Trim(cur));
            cur.clear();
        }else
        {
            cur += ch;
        }
    }
    while(!v.empty() && v.back().empty())
    {
        v.pop_back();
    }
    return v;
}

// removes the data a tile function added to the catalog
struct UITileScratch
{
    std::vector<std::string> names;
    std::vector<std::string> * previous = nullptr;
    UITileScratch() { previous = g_UITileScratch; g_UITileScratch = &names; }
    ~UITileScratch()
    {
        g_UITileScratch = previous;
        for(const std::string & n : names)
        {
            GetDataCatalog().Remove(n);
        }
    }
};

inline CScriptArray * UIScriptTiledFinish(bool ok, ToolContext & ctx, const FHTiledResult & res, asIScriptFunction * fn)
{
    if(fn != nullptr)
    {
        fn->Release();
    }
    if(!ok)
    {
        UIScriptError(ctx.error);
        return ScriptStringArray({});
    }
    UIShowOutputs(ctx.Outputs());
    return ScriptStringArray(res.names);
}

inline CScriptArray * UIScriptTileArea(asIScriptFunction * fn, const BoundingBox & area, const std::string & tiling, const std::string & names)
{
    FHTiling tl;
    std::string err;
    ToolContext ctx;
    if(!FHTiling::Parse(tiling,tl,err))
    {
        ctx.error = err;
        return UIScriptTiledFinish(false,ctx,FHTiledResult(),fn);
    }
    tl.parallel = 1;
    ctx.output_category = "Results/Tiled";
    ctx.on_log = [](const std::string & l){ FF::cout << l << std::endl; };
    std::vector<std::string> nm = UIScriptSplitNames(names);
    FHTileFunction f = [fn, nm](const FHTileJob & job, FHTileOutputs & out, std::string & e) -> bool
    {
        UITileScratch scratch;
        BoundingBox b = job.lonlat;
        CScriptArray * a = UIScriptCallTile(fn,&b,e);
        if(a == nullptr)
        {
            return false;
        }
        UIScriptTileCollect(a,nm,out);
        return true;
    };
    FHTiledResult res;
    bool ok = FHRunTiledArea("script",area,tl,f,ctx,res);
    return UIScriptTiledFinish(ok,ctx,res,fn);
}

inline CScriptArray * UIScriptTileMaps(asIScriptFunction * fn, CScriptArray * maps, const std::string & tiling, const std::string & names)
{
    FHTiling tl;
    std::string err;
    ToolContext ctx;
    std::vector<GeoMapf *> inputs;
    for(asUINT i = 0; maps != nullptr && i < maps->GetSize(); i++)
    {
        GeoMapf * m = *static_cast<GeoMapf **>(maps->At(i));
        if(m != nullptr)
        {
            inputs.push_back(m);
        }
    }
    if(!FHTiling::Parse(tiling,tl,err) || inputs.empty())
    {
        ctx.error = err.empty()? std::string("No maps to tile") : err;
        return UIScriptTiledFinish(false,ctx,FHTiledResult(),fn);
    }
    tl.parallel = 1;
    ctx.output_category = "Results/Tiled";
    ctx.on_log = [](const std::string & l){ FF::cout << l << std::endl; };
    std::vector<std::string> nm = UIScriptSplitNames(names);
    asITypeInfo * at = asGetActiveContext()->GetEngine()->GetTypeInfoByDecl("array<Map@>");
    FHTileFunction f = [fn, nm, at](const FHTileJob & job, FHTileOutputs & out, std::string & e) -> bool
    {
        UITileScratch scratch;
        CScriptArray * in = CScriptArray::Create(at,(asUINT)(job.inputs.size()));
        for(asUINT i = 0; i < job.inputs.size(); i++)
        {
            GeoMapf * m = job.inputs[i];
            in->SetValue(i,&m);
        }
        CScriptArray * a = UIScriptCallTile(fn,in,e);
        in->Release();
        if(a == nullptr)
        {
            return false;
        }
        UIScriptTileCollect(a,nm,out);
        return true;
    };
    FHTiledResult res;
    bool ok = FHRunTiledMaps("script",inputs,tl,f,ctx,res);
    return UIScriptTiledFinish(ok,ctx,res,fn);
}

// the tools that can run tiled
inline CScriptArray * UIScriptTileableTools()
{
    std::vector<std::string> ids;
    for(const ToolInfo * t : GetToolRegistry().All())
    {
        if(t != nullptr && FHToolTileKind(*t) != FHTileKind::None)
        {
            ids.push_back(t->id);
        }
    }
    return ScriptStringArray(ids);
}

inline std::string UIScriptGpuInfo()
{
    UIScriptHost & h = GetUIScriptHost();
    return h.gpu_info? h.gpu_info() : std::string("No GPU information");
}

// --- registration -------------------------------------------------------------------------------------------------------



// --- datasets of FastHazard (models and website) ----------------------------------------------------------------------

inline BoundingBox UILonLatTo3857(const BoundingBox & b)
{
    auto x = [](double lon){ return lon * 20037508.342789/180.0; };
    auto y = [](double lat){ lat = std::max(-85.05,std::min(85.05,lat)); return std::log(std::tan((90.0 + lat) * M_PI/360.0)) * 6378137.0; };
    return BoundingBox(x(b.GetMinX()),x(b.GetMaxX()),y(b.GetMinY()),y(b.GetMaxY()));
}

inline CScriptArray * UIScriptDataSources(const std::string & query)
{
    std::vector<std::string> ids;
    std::string q = query;
    std::transform(q.begin(),q.end(),q.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    for(const FHDataSource & d : FHDataSources())
    {
        std::string all = d.id + " " + d.title + " " + d.category + " " + d.description + " " + d.unit;
        std::transform(all.begin(),all.end(),all.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        if(q.empty() || all.find(q) != std::string::npos)
        {
            ids.push_back(d.id);
        }
    }
    return ScriptStringArray(ids);
}

inline std::string UIScriptDataSourceInfo(const std::string & id)
{
    const FHDataSource * d = FHFindDataSource(id);
    if(d == nullptr)
    {
        return "No dataset " + id + " (see DataSources)";
    }
    return d->title + "\nCategory: " + d->category + "\nUnit: " + d->unit + "\nSource: " + d->source + "\n" + d->description;
}

// fetches a dataset for an area (longitude and latitude) into the data catalog and shows it, returns the name
inline std::string UIScriptDataFetch(const std::string & id, const BoundingBox & area, int pixels)
{
    const FHDataSource * d = FHFindDataSource(id);
    if(d == nullptr)
    {
        UIScriptError("No dataset " + id + " (see DataSources)");
        return "";
    }
    if((d->kind != "cog" || d->source.rfind("cogdata:",0) == 0) && !UIScriptAccess("Downloading " + d->title,FHAccessNeed::Data))
    {
        return "";
    }
    std::string err;
    std::vector<GeoMapf *> bands = FHFetchDataSource(*d,UILonLatTo3857(area),pixels > 0? pixels : 1024,err);
    if(bands.empty())
    {
        UIScriptError(err);
        return "";
    }
    std::string first;
    for(size_t b = 0; b < bands.size(); b++)
    {
        std::string n = GetDataCatalog().UniqueName(d->title + (bands.size() > 1? " band " + std::to_string(b + 1) : std::string()));
        GetDataCatalog().Add<GeoMapf>(bands[b],n,d->category,d->description + " (" + d->unit + ")",d->source);
        if(b == 0)
        {
            first = n;
        }
    }
    UIScriptHost & h = GetUIScriptHost();
    std::string sid = d->id;
    UIPost([&h, first, sid](){ if(h.show_data) h.show_data(first); if(h.track_source) h.track_source(first,sid,"",0); });
    return first;
}

// a dataset or cloud optimized geotiff on the map, streamed: only the tiles of the view are read, while the map moves
// (nothing is read for the whole area first, so it shows at once); band from 0. DataFetch puts data in the catalog.
inline std::string UIScriptShowStreamed(const std::string & id_or_url, int band)
{
    const FHDataSource * d = FHFindDataSource(id_or_url);
    std::string url = d != nullptr? d->source : id_or_url;
    if(d != nullptr && d->kind != "cog")
    {
        UIScriptError(d->title + " is not a cloud geotiff and can not be streamed: use DataFetch");
        return "";
    }
    if(url.rfind("cogdata:",0) == 0 && !UIScriptAccess("the FastHazard climate data",FHAccessNeed::Data))
    {
        return "";
    }
    // the header is read here, on the thread of the script: the interface then finds it in the cache and does not wait
    {
        std::string oerr;
        if(!FHOpenCog(url,oerr))
        {
            UIScriptError(oerr.empty()? "Could not open " + url : oerr);
            return "";
        }
    }
    std::string title = d != nullptr? d->title : url.substr(url.find_last_of("/:") + 1);
    UIScriptHost & h = GetUIScriptHost();
    std::string name = title;
    // a name no layer has yet
    for(int k = 2; k < 1000; k++)
    {
        bool used = false;
        UIInvoke([&](){ used = h.layer_exists && h.layer_exists(name); });
        if(!used) break;
        name = title + " " + std::to_string(k);
    }
    std::string sid = d != nullptr? d->id : std::string();
    std::string u = d != nullptr? std::string() : url;
    std::string err;
    bool ok = false;
    UIInvoke([&](){ ok = h.stream_source && h.stream_source(name,sid,u,std::max(0,band),err); });
    if(!ok)
    {
        UIScriptError(err.empty()? "Could not open " + url : err);
        return "";
    }
    return name;
}

// any cloud optimized geotiff (url, or cogdata:path for the FastHazard climate data) for an area into the catalog
inline std::string UIScriptCogFetch(const std::string & url, const BoundingBox & area, int pixels)
{
    if(url.rfind("cogdata:",0) == 0 && !UIScriptAccess("the FastHazard climate data",FHAccessNeed::Data))
    {
        return "";
    }
    static std::vector<FHDataSource> extra;
    FHDataSource d;
    d.id = url;
    d.title = url.substr(url.find_last_of("/:") + 1);
    d.category = "Cloud geotiffs";
    d.kind = "cog";
    d.source = url;
    std::string err;
    std::vector<GeoMapf *> bands = FHFetchDataSource(d,UILonLatTo3857(area),pixels > 0? pixels : 1024,err);
    if(bands.empty())
    {
        UIScriptError(err);
        return "";
    }
    std::string first;
    for(size_t b = 0; b < bands.size(); b++)
    {
        std::string n = GetDataCatalog().UniqueName(d.title + (bands.size() > 1? " band " + std::to_string(b + 1) : std::string()));
        GetDataCatalog().Add<GeoMapf>(bands[b],n,d.category,"",url);
        if(b == 0) first = n;
    }
    UIScriptHost & h = GetUIScriptHost();
    UIPost([&h, first, url](){ if(h.show_data) h.show_data(first); if(h.track_source) h.track_source(first,"",url,0); });
    return first;
}

inline bool UIScriptAddPMTilesLayer(const std::string & path_or_url, const std::string & name, const std::string & height_attr)
{
    UIScriptHost & h = GetUIScriptHost();
    if(!h.add_pmtiles) return false;
    UIPost([&h, path_or_url, name, height_attr]()
    {
        h.add_pmtiles(path_or_url, name, height_attr);
    });
    return true;
}

inline CScriptArray * UIScriptDataSourceValues(const std::string & id, double lon, double lat)
{
    asIScriptContext * ctx = asGetActiveContext();
    asITypeInfo * ti = ctx->GetEngine()->GetTypeInfoByDecl("array<double>");
    std::vector<double> v;
    std::vector<std::string> labels;
    std::string err;
    const FHDataSource * d = FHFindDataSource(id);
    if(d == nullptr || !FHDataSourceValues(*d,lon,lat,v,labels,err))
    {
        UIScriptError(d == nullptr? "No dataset " + id : err);
    }
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++)
    {
        *(double *)(a->At((asUINT)(i))) = v[i];
    }
    return a;
}

inline bool UIScriptDataSourceDownload(const std::string & id, const std::string & path)
{
    const FHDataSource * d = FHFindDataSource(id);
    std::string err;
    if(d == nullptr || !FHDownloadDataSource(*d,path,err))
    {
        UIScriptError(d == nullptr? "No dataset " + id : err);
        return false;
    }
    return true;
}

// the extremes and climate change at a point as text (facts, then every chart as columns: x, value, low, high)
// a chart of comma separated values in the Charts panel (see FHChartFromCsv for the options)
inline bool UIScriptChartShow(const std::string & title, const std::string & csv, const std::string & options)
{
    FHChart ch;
    std::string err;
    if(!FHChartFromCsv(title,csv,options,ch,err))
    {
        UIScriptError(err);
        return false;
    }
    GetScriptCharts().Set(ch);
    UIScriptHost & h = GetUIScriptHost();
    UIPost([&h](){ if(h.show_panel) h.show_panel("charts"); });
    return true;
}

// the numbers of an array (or the cells of a map that have a value)
inline std::vector<double> UIScriptNumbers(const CScriptArray * a)
{
    std::vector<double> v;
    if(a == nullptr || a->GetElementTypeId() != asTYPEID_DOUBLE)
    {
        return v;
    }
    for(asUINT i = 0; i < a->GetSize(); i++)
    {
        double x = *(const double *)(a->At(i));
        if(std::isfinite(x)) v.push_back(x);
    }
    return v;
}

inline std::vector<double> UIScriptNumbers(const GeoMapf * m)
{
    std::vector<double> v;
    if(m == nullptr)
    {
        return v;
    }
    for(int r = 0; r < m->nrRows(); r++)
    {
        for(int c = 0; c < m->nrCols(); c++)
        {
            float x = m->data[r][c];
            if(!pcr::isMV(x) && std::isfinite(x)) v.push_back(x);
        }
    }
    return v;
}

inline void UIScriptShowChart(const FHChart & ch)
{
    GetScriptCharts().Set(ch);
    UIScriptHost & h = GetUIScriptHost();
    UIPost([&h](){ if(h.show_panel) h.show_panel("charts"); });
}

// a histogram in the Charts panel (FHChartHistogram: the number of values, the mean and the median in the note)
inline bool UIScriptShowHistogramV(std::vector<double> v, const std::string & title, int bins, const std::string & xlabel)
{
    FHChart ch;
    if(!FHChartHistogram(std::move(v),title,bins,xlabel,ch))
    {
        UIScriptError("ShowHistogram: there are no values");
        return false;
    }
    UIScriptShowChart(ch);
    return true;
}

inline bool UIScriptShowHistogramA(const CScriptArray * a, const std::string & title, int bins, const std::string & xlabel)
{
    return UIScriptShowHistogramV(UIScriptNumbers(a),title,bins,xlabel);
}

inline bool UIScriptShowHistogramM(const GeoMapf * m, const std::string & title, int bins, const std::string & xlabel)
{
    return UIScriptShowHistogramV(UIScriptNumbers(m),title,bins,xlabel);
}

// points of y against x with the straight line through them (at most 20000 points are drawn)
inline bool UIScriptShowScatterV(const std::vector<double> & x, const std::vector<double> & y, const std::string & title, const std::string & xlabel, const std::string & ylabel)
{
    FHChart ch;
    if(!FHChartScatter(x,y,title,xlabel,ylabel,ch))
    {
        UIScriptError("ShowScatter: x and y need the same number of values (at least two)");
        return false;
    }
    UIScriptShowChart(ch);
    return true;
}

inline bool UIScriptShowScatterA(const CScriptArray * x, const CScriptArray * y, const std::string & title, const std::string & xlabel, const std::string & ylabel)
{
    std::vector<double> vx, vy;
    if(x == nullptr || y == nullptr || x->GetSize() != y->GetSize())
    {
        UIScriptError("ShowScatter: x and y need the same number of values");
        return false;
    }
    for(asUINT i = 0; i < x->GetSize(); i++)
    {
        double a = *(const double *)(x->At(i)), b = *(const double *)(y->At(i));
        if(std::isfinite(a) && std::isfinite(b)) { vx.push_back(a); vy.push_back(b); }
    }
    return UIScriptShowScatterV(vx,vy,title,xlabel,ylabel);
}

inline bool UIScriptShowScatterM(const GeoMapf * x, const GeoMapf * y, const std::string & title, const std::string & xlabel, const std::string & ylabel)
{
    std::vector<double> vx, vy;
    if(x == nullptr || y == nullptr || x->nrRows() != y->nrRows() || x->nrCols() != y->nrCols())
    {
        UIScriptError("ShowScatter: the maps need the same number of rows and columns");
        return false;
    }
    for(int r = 0; r < x->nrRows(); r++)
    {
        for(int c = 0; c < x->nrCols(); c++)
        {
            float a = x->data[r][c], b = y->data[r][c];
            if(!pcr::isMV(a) && !pcr::isMV(b) && std::isfinite(a) && std::isfinite(b)) { vx.push_back(a); vy.push_back(b); }
        }
    }
    return UIScriptShowScatterV(vx,vy,title,xlabel,ylabel);
}

// --- adaptation ---------------------------------------------------------------------------------------------------------

inline CScriptArray * UIScriptAdaptationOptions(const std::string & hazard)
{
    std::vector<std::string> ids;
    for(const FHAdaptOption & o : FHAdaptationDB::Get().Options())
    {
        if(hazard.empty() || o.hazard == hazard) ids.push_back(o.id);
    }
    asITypeInfo * ti = asGetActiveContext()->GetEngine()->GetTypeInfoByDecl("array<string>");
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(ids.size()));
    for(size_t i = 0; i < ids.size(); i++) *(std::string *)(a->At((asUINT)(i))) = ids[i];
    return a;
}

inline std::string UIScriptAdaptationInfo(const std::string & id)
{
    const FHAdaptOption * o = FHAdaptationDB::Get().Find(id);
    if(o == nullptr)
    {
        UIScriptError("No adaptation option " + id + " (AdaptationOptions lists them)");
        return "";
    }
    std::ostringstream s;
    s << o->name << " (" << o->hazard << ", " << o->kind << ")\n" << o->description << "\n";
    if(!o->layer.empty())
    {
        const FHAdaptLayer * l = FHAdaptationDB::Get().Layer(o->layer);
        s << "model input: " << (l != nullptr && !l->name.empty()? l->name : o->layer) << ", drawn as " << (o->geometry.empty()? "-" : o->geometry) << "\n";
    }
    for(const FHAdaptParam & p : o->params)
    {
        s << "  " << p.key << " (" << p.label << (p.unit.empty()? "" : ", " + p.unit) << ") = ";
        if(p.numeric) s << p.value; else s << p.text;
        s << "\n";
    }
    if(o->has_cost) s << "cost: " << o->cost_low << " to " << o->cost_high << " USD per " << o->cost_unit << "\n";
    else if(!o->cost_text.empty()) s << "cost: " << o->cost_text << "\n";
    if(!o->maintenance.empty()) s << "maintenance: " << o->maintenance << "\n";
    for(const FHAdaptExample & e : o->examples) s << "example: " << e.project << (e.country.empty()? "" : " (" + e.country + ")") << "\n";
    return s.str();
}

inline std::string UIScriptAdaptationCost(const std::string & id, double length_m, double area_m2, int count, double height_m)
{
    const FHAdaptOption * o = FHAdaptationDB::Get().Find(id);
    if(o == nullptr)
    {
        UIScriptError("No adaptation option " + id);
        return "";
    }
    double lo = 0.0, hi = 0.0;
    std::string basis;
    if(!FHAdaptationDB::Cost(*o,length_m,area_m2,count,height_m,lo,hi,basis))
    {
        return o->cost_text.empty()? std::string("no indicative cost") : o->cost_text;
    }
    std::ostringstream s;
    s.precision(4);
    s << lo << " to " << hi << " USD for " << basis;
    return s.str();
}

inline bool UIScriptAdaptationAdd(const std::string & id, const CScriptArray * lonlat, const std::string & values)
{
    std::vector<double> c;
    for(asUINT i = 0; lonlat != nullptr && i < lonlat->GetSize(); i++) c.push_back(*(const double *)(lonlat->At(i)));
    if(c.size() < 2 || c.size() % 2 != 0)
    {
        UIScriptError("AdaptationAdd: give the points as longitude, latitude, longitude, latitude, ...");
        return false;
    }
    UIScriptHost & h = GetUIScriptHost();
    bool ok = false;
    std::string err;
    UIInvoke([&](){ if(h.add_measure) ok = h.add_measure(id,c,values,err); });
    if(!ok)
    {
        UIScriptError(err.empty()? std::string("The measure could not be added") : err);
    }
    return ok;
}

inline std::string UIScriptAdaptationMeasures(const std::string & hazard)
{
    UIScriptHost & h = GetUIScriptHost();
    std::string r;
    UIInvoke([&](){ if(h.measure_files) r = h.measure_files(hazard); });
    return r;
}

// the help page of a function, tool, hazard:<id> or topic:<name>
inline void UIScriptHelp(const std::string & key)
{
    UIScriptHost & h = GetUIScriptHost();
    UIPost([&h,key](){ if(h.open_doc) h.open_doc(key); });
}

// the flow network of FastFlood (the 4 gradient fractions) as an array of maps, and the accumulation over it
inline CScriptArray * UIScriptLddInfNetwork(const GeoMapf * dem)
{
    asITypeInfo * ti = asGetActiveContext()->GetEngine()->GetTypeInfoByDecl("array<Map@>");
    std::vector<GeoMapf *> n = GetDInfiniteNetwork(const_cast<GeoMapf *>(dem),0.0f,0);
    CScriptArray * a = CScriptArray::Create(ti,(asUINT)(n.size()));
    for(size_t i = 0; i < n.size(); i++)
    {
        *(GeoMapf **)(a->At((asUINT)(i))) = n[i];
    }
    return a;
}

inline GeoMapf * UIScriptAccufluxNetwork(const CScriptArray * net, const GeoMapf * material)
{
    if(net == nullptr || net->GetSize() != 4)
    {
        UIScriptError("AccufluxNetwork needs the 4 maps of LddInfNetwork");
        return material->GetCopy();
    }
    GeoMapf * f[4];
    for(asUINT i = 0; i < 4; i++)
    {
        f[i] = *(GeoMapf **)(const_cast<CScriptArray *>(net)->At(i));
        if(f[i] == nullptr || f[i]->nrRows() != material->nrRows() || f[i]->nrCols() != material->nrCols())
        {
            UIScriptError("AccufluxNetwork: the network and the material need the same number of rows and columns");
            return material->GetCopy();
        }
    }
    return SpreadFlowMD2(const_cast<GeoMapf *>(material),f[0],f[1],f[2],f[3],0);
}

inline void UIScriptChartClear()
{
    GetScriptCharts().Clear();
}

inline std::string UIScriptClimateStats(const std::string & hazard, double lon, double lat)
{
    // the rainfall forecast is open data
    if(hazard != "forecast" && !UIScriptAccess("the climate statistics",FHAccessNeed::Data))
    {
        return "";
    }
    FHClimateResult r = FHClimateAt(hazard,lon,lat);
    if(!r.error.empty())
    {
        UIScriptError(r.error);
        return "";
    }
    std::ostringstream o;
    for(const auto & f : r.facts)
    {
        o << f.first << ": " << f.second << "\n";
    }
    for(const FHClimateChart & c : r.charts)
    {
        o << "\n" << c.title << " (" << c.xlabel << "; " << c.ylabel << ")\n";
        for(const FHClimateSeries & sr : c.series)
        {
            o << sr.name << "\n";
            for(size_t i = 0; i < sr.x.size(); i++)
            {
                o << (c.ticks.size() > i? c.ticks[i] : std::to_string(sr.x[i])) << "\t" << sr.y[i];
                if(i < sr.lo.size() && i < sr.hi.size()) o << "\t" << sr.lo[i] << "\t" << sr.hi[i];
                o << "\n";
            }
        }
    }
    return o.str();
}

// RunFlood, RunLandslide, ...: RunHazard for one model (the name of the model is the auxiliary pointer)
inline void UIScriptRunHazardGeneric(asIScriptGeneric * gen)
{
    const std::string * hazard = (const std::string *)(gen->GetAuxiliary());
    const BoundingBox * area = (const BoundingBox *)(gen->GetArgObject(0));
    const std::string * process = (const std::string *)(gen->GetArgObject(1));
    const std::string * detail = (const std::string *)(gen->GetArgObject(2));
    double rp = gen->GetArgDouble(3);
    const std::string * options = (const std::string *)(gen->GetArgObject(4));
    CScriptArray * r = UIScriptRunHazard(*hazard,*area,*process,*detail,rp,*options);
    gen->SetReturnAddress(r);
}

#include "fhopendataapi.h"
#include "fhscriptservices.h"
#include "fhscriptcall.h"

#ifndef FH_UISCRIPTAPI_NO_DEFINITIONS
void RegisterUIScriptAPI(asIScriptEngine * engine)
{
    std::vector<UIScriptFunctionDoc> & docs = UIScriptDocs();
    docs.clear();
    // the statistics and matrices of the scripting library
    for(const FHScriptStatsDoc & d : ScriptStatsDocs())
    {
        docs.push_back({d.decl,"Analysis/" + d.category,d.description});
    }
    auto reg = [engine, &docs](const char * decl, const asSFuncPtr & f, const char * cat, const char * desc)
    {
        int r = engine->RegisterGlobalFunction(decl,f,FH_SCRIPT_CONV_CDECL);
        if(r >= 0)
        {
            docs.push_back({decl,cat,desc});
        }
    };
    reg("bool MapVectorStyle(const string &in layer, const string &in style)",FH_SCRIPT_PTR_FUNCTION(UIScriptVectorStyle),"Interface/Map","The style of a vector layer as name=value; pairs: line_color, line_width (pixels), line_dash (solid, dash, longdash, dot, dashdot, or pixels on and off: 8,4); fill_color, fill_pattern (solid, hatch, cross, dots, none), pattern_spacing, pattern_width, pattern_angle, pattern_background; outline_color, outline_width, outline_dash (polygon outlines; outline=line goes back to the line style); icon (circle, square, triangle, diamond, star, cross, pin, house, tree, drop, warning, hospital, fire, people, flag, gauge, an .svg file, or none), icon_size, icon_color; point_size; transparency; in the 3D view: extrude (an attribute with the height, a height in meters, or none), extrude_scale (the attribute times this), extrude_height (above_ground, or elevation: the top at that height above sea level), extrude_width (points: the width of the columns, m). Colors as #rrggbb, #rrggbbaa, r,g,b[,a] or a name.");
    reg("void MapShow(const string &in data)",FH_SCRIPT_PTR_FUNCTION(UIScriptMapShow),"Interface/Map","Shows a dataset of the data catalog as a layer on the map.");
    reg("bool MapLive(const string &in layer, const Map &in map)",FH_SCRIPT_PTR_FUNCTION(UIScriptMapLive),"Interface/Map","Shows a map as a layer for live results: the first call adds the layer, later calls with the same name replace its cells in place (the colors and range stay), so a loop can show every step of a model without making layers. Not in the data catalog (DataAdd keeps a map); false without a window (fhscript).");
    reg("bool VectorField(const string &in vx_file, const string &in vy_file, const string &in name = \"Vector field\")",FH_SCRIPT_PTR_FUNCTION(UIScriptVectorField),"Interface/Map","Loads two GeoTIFF/raster files (X and Y components) and displays them as an animated-style GPU arrow vector field layer.");
    reg("void MapRemoveLayer(const string &in layer)",FH_SCRIPT_PTR_FUNCTION(UIScriptMapRemove),"Interface/Map","Removes a layer from the map.");
    reg("void MapLayerVisible(const string &in layer, bool visible)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerVisible),"Interface/Map","Shows or hides a layer.");
    reg("void MapLayerOpacity(const string &in layer, double opacity)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerOpacity),"Interface/Map","Sets the opacity of a layer (0 to 1).");
    reg("array<string>@ MapLayers()",FH_SCRIPT_PTR_FUNCTION(UIScriptLayers),"Interface/Map","The names of the layers on the map.");
    reg("void MapZoom(const Region &in area)",FH_SCRIPT_PTR_FUNCTION(UIScriptZoom),"Interface/Map","Zooms the map to an area: Region(west, east, south, north) in longitude and latitude.");
    reg("void MapZoomToLayer(const string &in layer)",FH_SCRIPT_PTR_FUNCTION(UIScriptZoomLayer),"Interface/Map","Zooms the map to a layer.");
    reg("void MapZoomToData()",FH_SCRIPT_PTR_FUNCTION(UIScriptZoomData),"Interface/Map","Zooms the map to all layers with data.");
    reg("void MapLayerMove(const string &in layer, int steps)",FH_SCRIPT_PTR_FUNCTION(UIScriptMoveLayer),"Interface/Map","Moves a layer up (positive steps) or down in the drawing order by that many places; the other layers keep their order.");
    reg("string MapLayerRename(const string &in layer, const string &in new_name)",FH_SCRIPT_PTR_FUNCTION(UIScriptRenameLayer),"Interface/Map","Renames a layer, and its data in the data catalog when no other layer shows it; returns the name it got (a number is added when the name is taken).");
    reg("bool MapLayerStyle(const string &in layer, const string &in style)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerStyle),"Interface/Map","Sets the style of a layer from JSON as MapLayerStyleOf gives it (gradient, min, max, transparency, interpolation, hillshade, line, fill, outline, icon, extrude, ...); what is not in the JSON stays, so {\"interpolation\": 2} changes only that.");
    reg("string MapLayerStyleOf(const string &in layer)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerStyleOf),"Interface/Map","The whole style of a layer as JSON (for MapLayerStyle, also on another layer).");
    reg("bool MapLayerBand(const string &in layer, int band)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerBand),"Interface/Map","Shows another band of a layer of a cloud optimized geotiff (DataFetch, CogFetch), band 1 is the first: months, epochs or scenarios of the climate data.");
    reg("bool MapLayerColors(const string &in layer, const string &in gradient)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerColors),"Interface/Map","Colors a layer with a gradient (Rainbow, Water, Discharge, Elevation, ...; see ColorGradients).");
    reg("bool MapLayerRange(const string &in layer, double min, double max)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerRange),"Interface/Map","The range of values of a layer that the colors span.");
    reg("bool MapLayerAutoRange(const string &in layer, double low = 2, double high = 98, bool view = false)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerAutoRange),"Interface/Map","The range of the colors of a layer from its histogram: the low and high percentile (0 and 100: all values), of all cells or only of those in the map view.");
    reg("bool MapLayerInterpolation(const string &in layer, const string &in mode)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerInterpolation),"Interface/Map","How a raster layer is drawn between its cells: nearest (the exact cells, as blocks), linear or bicubic (smooth).");
    reg("bool MapLayerHillshade(const string &in layer, const string &in mode = \"grey\", double azimuth = 315, double altitude = 45, double z = 1)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerHillshade),"Interface/Map","Hillshade of a layer: mode none, grey (one sun), multi (multidirectional, tinted), hybrid (the colors with a soft shade) or adaptive (the adaptive terrain view: as hybrid, the colors and the exaggeration following the view); the sun direction (degrees clockwise from the north) and height (degrees), and the vertical exaggeration.");
    reg("array<string>@ ColorGradients()",FH_SCRIPT_PTR_FUNCTION(UIScriptGradients),"Interface/Map","The names of the color gradients.");
    reg("Region MapView()",FH_SCRIPT_PTR_FUNCTION(UIScriptView),"Interface/Map","The area of the map view in longitude and latitude.");
    reg("void Map3D(bool on)",FH_SCRIPT_PTR_FUNCTION(UIScriptSet3D),"Interface/Map","Switches between the 2D and the 3D view.");
    reg("bool MapIs3D()",FH_SCRIPT_PTR_FUNCTION(UIScriptIs3D),"Interface/Map","Is the map in 3D?");
    reg("void MapBasemap(const string &in name)",FH_SCRIPT_PTR_FUNCTION(UIScriptBasemap),"Interface/Map","Adds a background map: satellite or osm.");
    reg("bool MapScreenshot(const string &in file)",FH_SCRIPT_PTR_FUNCTION(UIScriptScreenshot),"Interface/Map","Saves an image of the window (png).");
    reg("void SetScriptWorkingDir(const string &in path)",FH_SCRIPT_PTR_FUNCTION(UIScriptSetWorkingDir),"Interface/Files","Sets the working directory for scripts (empty resets to default).");
    reg("string GetScriptWorkingDir()",FH_SCRIPT_PTR_FUNCTION(UIScriptGetWorkingDir),"Interface/Files","Returns the current script working directory.");
    reg("string MapLayerFile(const string &in layer)",FH_SCRIPT_PTR_FUNCTION(UIScriptLayerFile),"Interface/Files","Returns the file path backing a map layer, or empty if in-memory.");
    reg("void SetLayerClick(const string &in layer, const string &in kind = \"attributes\")",FH_SCRIPT_PTR_FUNCTION(UIScriptSetLayerClick),"Interface/Map","Sets what a left click on a feature of a vector layer shows: a card with its key attributes (attributes), a river reach with its constructed hydrograph (river), a discharge boundary condition (boundary), a culvert (culvert), the default (auto: the river network and boundary conditions of the flood models) or nothing (none).");
    reg("bool ShowFeatureCard(const string &in layer, int feature)",FH_SCRIPT_PTR_FUNCTION(UIScriptShowFeatureCard),"Interface/Map","Shows the card of a feature of a vector layer (index from 0), as a left click on it does.");
    reg("bool RevealInExplorer(const string &in layer_or_path)",FH_SCRIPT_PTR_FUNCTION(UIScriptRevealInExplorer),"Interface/Files","Opens the file or folder (or a layer's file) in the system file explorer.");
    reg("bool MapSelectFeatures(const string &in layer, const array<int> &in features)",FH_SCRIPT_PTR_FUNCTION(UIScriptSelectFeatures),"Interface/Map","Selects features of a vector layer on the map (indices from 0); an empty list clears the selection. The selection is drawn on the map with its panel (attributes, zoom, a new layer).");
    reg("string MapSelectedLayer()",FH_SCRIPT_PTR_FUNCTION(UIScriptSelectedLayer),"Interface/Map","The layer of the selected features (empty when nothing is selected).");
    reg("array<int>@ MapSelectedFeatures()",FH_SCRIPT_PTR_FUNCTION(UIScriptSelectedFeatures),"Interface/Map","The indices of the selected features, made with the Select tool or MapSelectFeatures.");
    reg("string MapSelectionToLayer(const string &in name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptSelectionToLayer),"Interface/Map","The selected features as a new vector layer (a copy); returns its name.");
    reg("bool SimulationHistorySave(const string &in folder)",FH_SCRIPT_PTR_FUNCTION(UIScriptSimHistorySave),"Interface/Simulation","Saves the frames that the live simulation kept (every map of every frame as a GeoTIFF, with history.json) in a folder, to play back later with SimulationHistoryOpen.");
    reg("bool SimulationHistoryOpen(const string &in path)",FH_SCRIPT_PTR_FUNCTION(UIScriptSimHistoryOpen),"Interface/Simulation","Opens a saved simulation history (its folder or history.json) to play it back on the map.");
    reg("bool SimulationAnimation(const string &in history, const string &in path, double fps = 8, int width = 1280, const string &in title = \"\", int every = 1)",FH_SCRIPT_PTR_FUNCTION(UIScriptSimAnimation),"Interface/Simulation","Writes the frames of a saved simulation history (its folder or history.json, as the dynamic models write it) as an animation, as the map shows them, with the legend and the time: an animated GIF (out ending in .gif, built in) or a video (.mp4, .webm, .mov) with the ffmpeg of the system. fps: frames per second; width: pixels (0: as the map); title: above the time; every: every n-th frame. Waits until it is written.");
    reg("string SimulationMaxMap(const string &in map = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptSimMaxMap),"Interface/Simulation","The maximum of a kept map of the simulation over all frames (empty: the first, the water height) and the time it was reached, as new data; returns the name of the maximum.");
    reg("bool MapSetCrs(const string &in crs)",FH_SCRIPT_PTR_FUNCTION(UIScriptSetMapCrs),"Interface/Map","Sets the coordinate system of the map (an EPSG code such as EPSG:28992, a PROJ string or WKT; EPSG:3857 is web mercator, the default). Layers, background maps and web layers are reprojected to it; the view stays where it is.");
    reg("string MapCrs()",FH_SCRIPT_PTR_FUNCTION(UIScriptMapCrs),"Interface/Map","The coordinate system of the map (as set with MapSetCrs, EPSG:3857 by default).");
    reg("bool MapProjectSave(const string &in file, bool relative_paths = true, bool save_data = true)",FH_SCRIPT_PTR_FUNCTION(UIScriptProjectSave),"Interface/Files","Saves the map as a project (.fhproj): the layers with their files, order, visibility and styles, the view, the background map, the working folder and the open scripts. With relative_paths the files are stored relative to the folder of the project, so the project can be moved or copied with its data; save_data writes data without a file (results of tools) to a folder <name>_data next to the project.");
    reg("bool MapProjectOpen(const string &in file, const string &in root = \"\", bool replace = true)",FH_SCRIPT_PTR_FUNCTION(UIScriptProjectOpen),"Interface/Files","Opens a project (.fhproj). Relative paths are looked for in root (empty: the folder of the project), then as stored, then by their file name in the root folder and its subfolders. replace removes the layers that are on the map first.");
    reg("string MapProjectFile()",FH_SCRIPT_PTR_FUNCTION(UIScriptProjectFile),"Interface/Files","The project file that was opened or saved last (empty when none).");
    reg("bool SaveLayerAs(const string &in layer, const string &in path, const string &in format = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptSaveLayerAs),"Interface/Files","Saves a raster or vector map layer to disk in any GDAL/OGR format (GTiff, COG, HFA, AAIGrid, GPKG, ESRI Shapefile, GeoJSON, ...).");
    reg("string MapRasterWarp(const string &in layer, const string &in target_crs_or_layer, const string &in interpolation = \"bilinear\", const string &in out_name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapRasterWarp),"Interface/Processing","Reprojects/warps a raster layer to a target EPSG/CRS or another layer's grid and adds the result to the map.");
    reg("string MapRasterClip(const string &in layer, const Region &in area, const string &in out_name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapRasterClip),"Interface/Processing","Clips/cuts a raster layer to a WGS84 Region(west, east, south, north) and adds the result to the map.");
    reg("string MapRasterResample(const string &in layer, double scale, const string &in method = \"bilinear\", const string &in out_name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapRasterResample),"Interface/Processing","Resamples a raster layer by a scale factor (>1 finer, <1 coarser) using nearest, bilinear or cubic.");
    reg("string MapRasterize(const string &in vector_layer, const string &in target_raster_layer, const string &in attribute = \"\", bool burn = false, double burn_value = 1.0, const string &in out_name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapRasterize),"Interface/Processing","Rasterizes a vector layer onto a target raster layer's grid and adds the result to the map.");
    reg("string MapVectorWarp(const string &in layer, const string &in target_crs_or_layer, const string &in out_name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapVectorWarp),"Interface/Processing","Reprojects a vector layer to a target EPSG/CRS or another layer's CRS and adds the result to the map.");
    reg("string MapVectorClip(const string &in layer, const Region &in area, const string &in out_name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapVectorClip),"Interface/Processing","Clips a vector layer to a WGS84 Region(west, east, south, north) and adds the result to the map.");
    reg("void UIPanel(const string &in name)",FH_SCRIPT_PTR_FUNCTION(UIScriptPanel),"Interface/Panels","Opens a panel: layers, data, tools, runs, simulation, scenarios, adaptation, structures, charts, reference, console, settings.");
    reg("void UITool(const string &in id)",FH_SCRIPT_PTR_FUNCTION(UIScriptTool),"Interface/Panels","Opens the form of a tool.");
    reg("void UIMessage(const string &in title, const string &in text)",FH_SCRIPT_PTR_FUNCTION(UIScriptMessage),"Interface/Panels","Shows a message.");
    reg("void UITheme(const string &in name)",FH_SCRIPT_PTR_FUNCTION(UIScriptTheme),"Interface/Panels","Sets the theme: light or dark.");
    reg("void UIRibbon(bool always_open)",FH_SCRIPT_PTR_FUNCTION(UIScriptRibbon),"Interface/Panels","Keeps the ribbon open, or opens it over the map when a tab is clicked.");
    reg("void UIAutoShow(bool on)",FH_SCRIPT_PTR_FUNCTION(UIScriptAutoShow),"Interface/Panels","Shows the map outputs of tools on the map when they finish.");
    reg("array<string>@ RunHazard(const string &in hazard, const Region &in area, const string &in process = \"\", const string &in detail = \"\", double return_period = 0, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptRunHazard),"Hazard","Runs the automatic workflow of a hazard model (flood, landslide, wind, heat, ...) for an area; process, detail and return period as on the website, options (name=value; ...) for anything else, including replacing single inputs (for example rain=series.tif). Returns the names of the results.");
    reg("uint64 RunHazardAsync(const string &in hazard, const Region &in area, const string &in process = \"\", const string &in detail = \"\", double return_period = 0, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptRunHazardAsync),"Hazard","RunHazard in the background (shows in the runs panel), returns the number of the run.");
    //one function per model: RunFlood(area, process, detail, return_period, options), RunLandslide(...), ...
    for(const CommandLineProgram & p : GetCommandLinePrograms())
    {
        std::string shortname = p.name.rfind("Fast",0) == 0? p.name.substr(4) : p.name;
        if(GetToolRegistry().Find("AutoHazard" + shortname) == nullptr)
        {
            continue;
        }
        std::vector<std::string> fnames = {"Run" + shortname};
        if(shortname == "Slide") fnames.push_back("RunLandslide");
        if(shortname == "Coast") fnames.push_back("RunCoastal");
        for(const std::string & fn : fnames)
        {
            static std::vector<std::unique_ptr<std::string>> s_Names;
            s_Names.push_back(std::make_unique<std::string>(shortname));
            std::string decl = "array<string>@ " + fn + "(const Region &in area, const string &in process = \"\", const string &in detail = \"\", double return_period = 0, const string &in options = \"\")";
            int r = engine->RegisterGlobalFunction(decl.c_str(),asFUNCTION(UIScriptRunHazardGeneric),asCALL_GENERIC,s_Names.back().get());
            if(r >= 0)
            {
                UIScriptDocs().push_back({decl,"Hazard",p.description.empty()? "Runs the " + shortname + " model for an area (see RunHazard)." : p.description + " Same as RunHazard(\"" + shortname + "\", ...)."});
            }
        }
    }
    reg("void Help(const string &in name = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptHelp),"Interface/Panels","Opens the help page of a function, tool, hazard (hazard:flood) or topic (topic:scripts); empty: getting started. F1 in the editor does the same for the name at the cursor.");
    reg("array<string>@ AdaptationOptions(const string &in hazard = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptAdaptationOptions),"Adaptation","The ids of the adaptation options (of a hazard: flood, landslide, wind, heat, ...).");
    reg("string AdaptationInfo(const string &in id)",FH_SCRIPT_PTR_FUNCTION(UIScriptAdaptationInfo),"Adaptation","What an adaptation option is: the model input it changes, its parameters with defaults and units, the indicative cost, maintenance and examples.");
    reg("string AdaptationCost(const string &in id, double length_m, double area_m2, int count = 1, double height_m = 0)",FH_SCRIPT_PTR_FUNCTION(UIScriptAdaptationCost),"Adaptation","The indicative cost range of a measure of a given size.");
    reg("bool AdaptationAdd(const string &in id, const array<double> &in lonlat, const string &in values = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptAdaptationAdd),"Adaptation","Adds a measure (points as longitude, latitude, ...; a line, area or point as the option is drawn), values as \"height=2; width=4\". It is used by the next runs.");
    reg("string AdaptationMeasures(const string &in hazard = \"flood\")",FH_SCRIPT_PTR_FUNCTION(UIScriptAdaptationMeasures),"Adaptation","The measure files the next run of a hazard gets (option=file, a line each).");
    reg("bool ShowHistogram(const array<double> &in values, const string &in title = \"\", int bins = 30, const string &in xlabel = \"\")",FH_SCRIPT_PTR_FUNCTIONPR(UIScriptShowHistogramA,(const CScriptArray *,const std::string &,int,const std::string &),bool),"Interface/Charts","A histogram of numbers in the Charts panel, with the count, mean and median.");
    reg("bool ShowHistogram(const Map &in map, const string &in title = \"\", int bins = 30, const string &in xlabel = \"\")",FH_SCRIPT_PTR_FUNCTIONPR(UIScriptShowHistogramM,(const GeoMapf *,const std::string &,int,const std::string &),bool),"Interface/Charts","A histogram of the cells of a map in the Charts panel.");
    reg("bool ShowScatter(const array<double> &in x, const array<double> &in y, const string &in title = \"\", const string &in xlabel = \"\", const string &in ylabel = \"\")",FH_SCRIPT_PTR_FUNCTIONPR(UIScriptShowScatterA,(const CScriptArray *,const CScriptArray *,const std::string &,const std::string &,const std::string &),bool),"Interface/Charts","Points of y against x with the straight line through them and its equation.");
    reg("bool ShowScatter(const Map &in x, const Map &in y, const string &in title = \"\", const string &in xlabel = \"\", const string &in ylabel = \"\")",FH_SCRIPT_PTR_FUNCTIONPR(UIScriptShowScatterM,(const GeoMapf *,const GeoMapf *,const std::string &,const std::string &,const std::string &),bool),"Interface/Charts","The cells of one map against another (for example rain against runoff) with the fitted line.");
    reg("array<string>@ DataSources(const string &in search = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptDataSources),"Data/Sources","The datasets of FastHazard (elevation, land use, soils, population, discharge, rainfall, climate), optionally searched.");
    reg("string DataSourceInfo(const string &in id)",FH_SCRIPT_PTR_FUNCTION(UIScriptDataSourceInfo),"Data/Sources","Title, category, unit, source and meaning of a dataset.");
    reg("string DataShow(const string &in id_or_url, int band = 0)",FH_SCRIPT_PTR_FUNCTION(UIScriptShowStreamed),"Data/Sources","Shows a dataset (or the url of a cloud geotiff, or cogdata:path) on the map at once, streamed: only what the view needs is read as the map moves. Returns the name of the layer. For the values in a script use DataFetch.");
    reg("string DataFetch(const string &in id, const Region &in area, int pixels = 1024)",FH_SCRIPT_PTR_FUNCTION(UIScriptDataFetch),"Data/Sources","Gets a dataset for an area (longitude and latitude) into the data catalog and shows it; returns its name.");
    reg("array<double>@ DataSourceValues(const string &in id, double lon, double lat)",FH_SCRIPT_PTR_FUNCTION(UIScriptDataSourceValues),"Data/Sources","The values of all bands of a dataset at a point (for example return periods, scenarios or epochs).");
    reg("bool DataSourceDownload(const string &in id, const string &in path)",FH_SCRIPT_PTR_FUNCTION(UIScriptDataSourceDownload),"Data/Sources","Downloads the whole file of a dataset (cloud optimized geotiffs) for local use.");
    reg("bool ChartShow(const string &in title, const string &in csv, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptChartShow),"Interface/Charts","Shows a chart in the Charts panel (a chart with the same title is replaced). csv: a header line, the first column x (numbers or labels), a column per series. options (separated by ;): bars, points, area, logx, logy, xlabel=.., ylabel=.., y2label=.., y2=series,series (right axis), bars=series,series, line=value:label, note=..");
    reg("bool ChartSave(const string &in title, const string &in file)",FH_SCRIPT_PTR_FUNCTION(UIScriptChartSave),"Interface/Charts","Saves a chart of the Charts panel (by its title) as an image: png, jpg or bmp by the extension.");
    reg("void ChartClear()",FH_SCRIPT_PTR_FUNCTION(UIScriptChartClear),"Interface/Charts","Removes the charts of the Charts panel.");
    reg("string ClimateStats(const string &in hazard, double lon, double lat)",FH_SCRIPT_PTR_FUNCTION(UIScriptClimateStats),"Data/Climate","The climate (monthly WorldClim normals, evaporation and aridity: hazard climate), and the extremes and climate change at a point: wind (GEV, 12 directions, CMIP6), heat, hail, discharge (with uncertainty) or rain (IDF curves).");
    reg("string CogFetch(const string &in url, const Region &in area, int pixels = 1024)",FH_SCRIPT_PTR_FUNCTION(UIScriptCogFetch),"Data/Sources","Reads any cloud optimized geotiff (an url, or cogdata:path for the FastHazard climate data) for an area into the data catalog and shows it.");
    reg("bool AddPMTilesLayer(const string &in path_or_url, const string &in name = \"\", const string &in height_attr = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptAddPMTilesLayer),"Data/Sources","Loads a local or remote PMTiles archive (vector or raster) tile-by-tile on the map, with 3D building extrusion when a height attribute is present.");
    reg("array<string>@ HazardModels()",FH_SCRIPT_PTR_FUNCTION(UIScriptHazardModels),"Hazard","The hazard models that can run.");
    reg("string HazardOptions(const string &in hazard)",FH_SCRIPT_PTR_FUNCTION(UIScriptHazardOptions),"Hazard","All options of a hazard model: of its automatic workflow and of its program.");
    reg("uint64 RunToolAsync(const string &in id, const string &in args = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptRunToolAsync),"Tools","Runs a tool in the background (args as name=value;name=value), returns the number of the run.");
    //the tools (compiled in uiscripttools.cpp)
    FHRegisterUITools();
    FHRegisterGisScripting([&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterMapBandIndex(engine);
    FHRegisterTableScripting(engine,[&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterOpenDataScripting([&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterTorchScripting([&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterMLScripting([&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterParallelScripting(engine,[&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterServiceScripting(engine,[&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    FHRegisterNetworkScripting(engine,[&reg](const char * d, const asSFuncPtr & f, const char * c, const char * t){ reg(d,f,c,t); });
    fhstats::ChartHook() = [](const std::string & t, const std::string & csv, const std::string & o){ UIScriptChartShow(t,csv,o); };
    reg("array<Map@>@ LddInfNetwork(const Map &in dem)",FH_SCRIPT_PTR_FUNCTION(UIScriptLddInfNetwork),"Hydrology","The flow network of FastFlood from an elevation model: 4 maps with the fraction of the water of each cell that goes left, right, up and down (as LddInf, as one array).");
    reg("Map@ AccufluxNetwork(const array<Map@> &in network, const Map &in material)",FH_SCRIPT_PTR_FUNCTION(UIScriptAccufluxNetwork),"Hydrology","Accumulates a material over a flow network of LddInfNetwork (the network computed once, used for several materials).");
    if(engine->RegisterFuncdef("array<Map@>@ TileAreaFunction(const Region &in tile)") >= 0)
    {
        docs.push_back({"funcdef array<Map@>@ TileAreaFunction(const Region &in tile)","Tiles","A function that computes the maps of one tile of an area (for TileArea)."});
    }
    if(engine->RegisterFuncdef("array<Map@>@ TileMapsFunction(array<Map@>@ tile)") >= 0)
    {
        docs.push_back({"funcdef array<Map@>@ TileMapsFunction(array<Map@>@ tile)","Tiles","A function that computes the maps of one tile, from the input maps cut to the tile (for TileMaps)."});
    }
    reg("array<string>@ RunTiled(const string &in tool, const string &in args = \"\", const string &in tiling = \"ab\")",FH_SCRIPT_PTR_FUNCTION(UIScriptRunTiled),"Tiles","Runs a tool on overlapping tiles and blends the results into one map per output, also written as cloud optimized geotiffs. tiling: ab (two staggered grids) or single, with size (km, 25), overlap (0.1), blend (smooth, linear, none), combine (max, mean), folder, parallel; for example \"ab; size=25; overlap=0.1\". Tools with an area (the hazard models) are tiled by area, tools with maps (DTMFilter, ...) by their maps. Returns the names of the blended maps.");
    reg("uint64 RunTiledAsync(const string &in tool, const string &in args = \"\", const string &in tiling = \"ab\")",FH_SCRIPT_PTR_FUNCTION(UIScriptRunTiledAsync),"Tiles","RunTiled in the background (shows in the runs panel), returns the number of the run.");
    reg("array<string>@ TileArea(TileAreaFunction@ f, const Region &in area, const string &in tiling = \"ab\", const string &in names = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptTileArea),"Tiles","Calls a function for every tile of an area (longitude and latitude) and blends the maps it returns: one blended map per position in the returned array, named by names (for example \"depth, velocity\").");
    reg("array<string>@ TileMaps(TileMapsFunction@ f, const array<Map@> &in maps, const string &in tiling = \"ab\", const string &in names = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptTileMaps),"Tiles","Calls a function for every tile of maps (the maps cut to the tile, on the grid of the first) and blends the maps it returns into maps on the grid of the first map.");
    reg("array<string>@ TileableTools()",FH_SCRIPT_PTR_FUNCTION(UIScriptTileableTools),"Tiles","The tools that can run tiled.");
    reg("string GpuInfo()",FH_SCRIPT_PTR_FUNCTION(UIScriptGpuInfo),"Simulation","The GPUs of this computer and the OpenGL device of the GPU flood solver (SimulationStart(\"SimulateFullFlood\", \"...; gpu=true\") runs the dynamic flood model on it).");
    reg("void RunCancel(uint64 run)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunCancel),"Tools","Cancels a run.");
    reg("double RunProgress(uint64 run)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunProgress),"Tools","The progress of a run (0 to 1).");
    reg("string RunState(uint64 run)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunState),"Tools","The state of a run: running, done, failed, cancelled (unknown when there is no such run).");
    reg("string RunStatus(uint64 run)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunStatus),"Tools","What a run is doing, or its error when it failed.");
    reg("bool RunDone(uint64 run)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunDone),"Tools","Whether a run has finished (done, failed or cancelled).");
    reg("string RunResult(uint64 run)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunResult),"Tools","The result of a finished run: its result text (for example the file it wrote) or the names of its outputs.");
    reg("string RunLog(uint64 run, int from = 0)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunLog),"Tools","The log of a run from a line on.");
    reg("bool RunWait(uint64 run, double seconds = -1)",FH_SCRIPT_PTR_FUNCTION(UIScriptRunWait),"Tools","Waits until a run has finished (at most seconds), printing its progress; true when it is done.");
    reg("bool SimulationStart(const string &in type, const string &in args = \"\")",FH_SCRIPT_PTR_FUNCTION(UIScriptSimStart),"Simulation","Starts an interactive simulation (for example SimulateFullFlood) with its parameters as name=value;name=value.");
    reg("void SimulationPlay()",FH_SCRIPT_PTR_FUNCTION(UIScriptSimPlay),"Simulation","Continues the simulation.");
    reg("void SimulationPause()",FH_SCRIPT_PTR_FUNCTION(UIScriptSimPause),"Simulation","Pauses the simulation.");
    reg("void SimulationStep()",FH_SCRIPT_PTR_FUNCTION(UIScriptSimStep),"Simulation","One step of a paused simulation.");
    reg("void SimulationStop()",FH_SCRIPT_PTR_FUNCTION(UIScriptSimStop),"Simulation","Stops the simulation, the results so far are added as data.");
    reg("void SimulationSeek(double hours)",FH_SCRIPT_PTR_FUNCTION(UIScriptSimSeek),"Simulation","Shows the results at a time (hours), a negative time follows the simulation again.");
    reg("void SimulationShow(const string &in map)",FH_SCRIPT_PTR_FUNCTION(UIScriptSimShow),"Simulation","Chooses the live map on the map view (for example Water height, Velocity).");
    reg("void TimeSeries(double lon, double lat)",FH_SCRIPT_PTR_FUNCTION(UIScriptTimeSeries),"Simulation","Shows the values over time at a location (longitude, latitude).");
    reg("void MapProfile(const string &in layer, double lon0, double lat0, double lon1, double lat1)",FH_SCRIPT_PTR_FUNCTION(UIScriptProfile),"Interface/Map","Shows the profile of a raster layer along a line (longitude and latitude of its ends); with an empty layer name the profile of the live simulation: water height, velocity and discharge along the line, and the discharge through it in time.");
    reg("bool AddTileLayer(const string &in url, const string &in name = \"Web layer\", int max_zoom = 19)",FH_SCRIPT_PTR_FUNCTION(UIScriptAddTileLayer),"Data/Sources","Adds a layer of map tiles above the background: XYZ ({z}/{x}/{y}), TMS ({-y}), a WMS with {bbox-epsg-3857} in its address (as in web maps), or Bing ({q}).");
    reg("bool MapExport(const string &in file, const string &in options = \"screen=map\")",FH_SCRIPT_PTR_FUNCTION(UIScriptMapExport),"Interface/Map","Exports the map as an image (.png, .jpg, .bmp, .tga), a PDF or an SVG drawing. Options (name=value; ...): screen=map or screen=window as on the screen; or a figure of a raster layer: layer=<name>; projection=data, view, platecarree, mollweide, robinson or eckert4; title=...; subtitle=...; label=...; caption=...; vectors=a,b; width=2000; height=0; font=1; min=..; max=..; grid, colorbar, north, scalebar, frame=false to leave them out. Vector layers are drawn in their style on the map (fills, fill patterns, dashes, outlines, icons); in a PDF or SVG as vectors.");
    reg("void MapEditLayer(const string &in layer)",FH_SCRIPT_PTR_FUNCTION(UIScriptEditLayer),"Interface/Map","Opens the editor of a layer: brushes for a raster (paint, add, subtract, smooth, blur, drag, erase), shapes and attributes for a vector.");
    reg("bool SimulationWait(double timeout_seconds = 0)",FH_SCRIPT_PTR_FUNCTION(UIScriptSimWait),"Simulation","Waits until the simulation is done, true when it finished.");
    reg("double SimulationTime()",FH_SCRIPT_PTR_FUNCTION(UIScriptSimTime),"Simulation","The time of the simulation (hours).");
}
#endif

#endif // UISCRIPTAPI_H
