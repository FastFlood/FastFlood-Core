#ifndef UISCRIPTHOST_H
#define UISCRIPTHOST_H

// The light part of the script API of the interface, for the files of the window: the functions the window sets
// (UIScriptHost), the descriptions of the interface functions, the arguments of tools and what they need of the account.
// The script functions themselves and their registration are in uiscriptapi.h, compiled once (uiscriptapi.cpp).

#include <string>
#include <vector>
#include <sstream>
#include <algorithm>
#include <functional>
#include "../geospatial/shape/boundingbox.h"
#include "../common/registry/toolregistry.h"
#include "../scripting/extensions/scriptregistry.h"
#include "../util/session.h"

class SimulationRunner;
class asIScriptEngine;

struct UIScriptHost
{
    // map and layers
    std::function<bool(const std::string &)> show_data;                    // show a dataset of the catalog as a layer
    std::function<bool(const std::string &, const GeoMapf *)> live_map;      // a map as a layer of this name, its data replaced in place when it is there (live results)
    std::function<bool(const std::string &, const std::string &, const std::string &)> add_pmtiles;
    std::function<bool(const std::string &)> remove_layer;
    std::function<bool(const std::string &, bool)> set_layer_visible;
    std::function<bool(const std::string &, double)> set_layer_opacity;
    std::function<std::vector<std::string>()> layer_names;
    std::function<void(const BoundingBox &)> zoom_to;                        // longitude and latitude
    std::function<bool(const std::string &)> zoom_to_layer;
    std::function<void()> zoom_to_data;
    std::function<void(const std::string &, const std::string &, const std::string &, int)> track_source;   // layer, dataset, url, band
    std::function<bool(const std::string &, const std::string &)> set_layer_colors;   // layer, name of a gradient
    std::function<bool(const std::string &, const std::string &, std::string &)> set_vector_style;   // layer, style text, error
    std::function<bool(const std::string &, double, double)> set_layer_range;         // layer, min, max
    std::function<bool(const std::string &, const std::string &, double, double, double)> set_layer_hillshade;   // layer, mode, azimuth, altitude, z
    std::function<bool(const std::string &, const std::string &)> set_layer_interpolation;   // layer, nearest/linear/bicubic
    std::function<bool(const std::string &, double, double, bool)> auto_layer_range;   // layer, low and high percentile, in view only
    std::function<bool(const std::string &, int)> set_layer_band;            // layer, band (0-based) of a cloud geotiff
    std::function<bool(const std::string &, int)> move_layer;                // up (positive) or down in the drawing order
    std::function<std::string(const std::string &, const std::string &)> rename_layer;   // layer, new name: the name it got (empty: not renamed)
    std::function<bool(const std::string &, const std::string &, std::string &)> set_layer_style;   // layer, style (JSON, as layer_style), error
    std::function<std::string(const std::string &)> layer_style;            // the style of a layer as JSON
    std::function<bool(BoundingBox &)> get_view;                             // longitude and latitude
    std::function<void(bool)> set_3d;
    std::function<bool()> is_3d;
    std::function<void(const std::string &)> add_basemap;
    std::function<bool(const std::string &)> screenshot;
    std::function<bool(const std::string &, float, float, float, float)> screenshot_rect;
    std::function<bool(const std::string &, const std::string &, const std::string &)> add_vector_field;
    // interface
    std::function<void(const std::string &)> show_panel;
    std::function<void(const std::string &, const std::string &)> set_layer_click;   // layer, card kind
    std::function<bool(const std::string &, int)> show_feature_card;               // layer, feature
    std::function<bool(const std::string &)> open_tool;
    std::function<void(const std::string &, const std::string &)> message;
    std::function<void(const std::string &)> set_theme;
    std::function<void(bool)> set_ribbon;
    std::function<void(bool)> set_auto_show;
    // simulations
    std::function<bool(const std::string &, const std::string &)> sim_start;
    std::function<void(const std::string &)> sim_control;                    // play, pause, step, stop
    std::function<void(double)> sim_seek;                                     // hours, negative: live
    std::function<void(const std::string &)> sim_show;
    std::function<void(double, double)> time_series;                          // longitude, latitude
    std::function<void(const std::string &, double, double, double, double)> profile;   // layer (empty: simulation), line
    std::function<void(const std::string &)> edit_layer;                     // brushes (raster) or shapes (vector)
    std::function<bool(const std::string &, const std::string &, int)> add_tile_layer;
    std::function<bool(const std::string &, const std::string &, std::string &)> map_export;
    std::function<int()> map_export_done;
    std::function<bool(const std::string &, const std::vector<double> &, const std::string &, std::string &)> add_measure;   // option, lon lat ..., values
    std::function<std::string(const std::string &)> measure_files;            // hazard
    std::function<void(const std::string &)> open_doc;                       // the help page of a key
    std::function<bool(const std::string &)> layer_exists;
    std::function<bool(const std::string &, const std::string &, const std::string &, int, std::string &)> stream_source;  // layer, dataset id, url, band
    std::function<SimulationRunner *()> sim_runner;
    // the GPUs and the OpenGL device of the GPU solver
    std::function<std::string()> gpu_info;
    // filesystem, working dir, save as, and layer geo operations
    std::function<void(const std::string &)> set_working_dir;
    std::function<std::string()> get_working_dir;
    std::function<std::string(const std::string &)> layer_file;
    std::function<bool(const std::string &)> reveal_in_explorer;
    std::function<bool(const std::string &, const std::string &, const std::string &)> save_layer_as;
    // projects (fhproject.cpp): save (file, relative paths, save data without files) and open (file, root folder, replace)
    std::function<bool(const std::string &, bool, bool)> project_save;
    std::function<bool(const std::string &, const std::string &, bool)> project_open;
    std::function<std::string()> project_file;
    // the coordinate system of the map
    std::function<bool(const std::string &, std::string &)> set_map_crs;
    std::function<std::string()> map_crs;
    // the history of simulations (fhsimhistory.cpp)
    std::function<bool(const std::string &, std::string &)> sim_history_save;
    std::function<bool(const std::string &, std::string &)> sim_history_open;
    std::function<std::string(const std::string &)> sim_max_map;
    // the selection of features (fhselection.cpp)
    std::function<bool(const std::string &, const std::vector<int> &)> select_features;
    std::function<std::string()> selected_layer;
    std::function<std::vector<int>()> selected_features;
    std::function<std::string(const std::string &)> selection_to_layer;
    std::function<std::string(const std::string &, const std::string &, const std::string &, const std::string &)> raster_warp;
    std::function<std::string(const std::string &, double, double, double, double, const std::string &)> raster_clip;
    std::function<std::string(const std::string &, double, const std::string &, const std::string &)> raster_resample;
    std::function<std::string(const std::string &, const std::string &, const std::string &, bool, double, const std::string &)> rasterize;
    std::function<std::string(const std::string &, const std::string &, const std::string &)> vector_warp;
    std::function<std::string(const std::string &, double, double, double, double, const std::string &)> vector_clip;
};

inline UIScriptHost & GetUIScriptHost()
{
    static UIScriptHost host;
    return host;
}

// what a tool needs of the account (the hazard models a key, tools that download FastHazard data the account or a key)
inline bool FHToolNeedsAccess(const ToolInfo & t, FHAccessNeed & need)
{
    if(t.origin == "Hazard model" && t.id != "SetHazardSettings")
    {
        need = FHAccessNeed::Key;
        return true;
    }
    if(t.id == "DTMFilter")
    {
        need = FHAccessNeed::Data;
        return true;
    }
    return false;
}

struct UIScriptFunctionDoc
{
    std::string decl;
    std::string category;
    std::string description;
};

// the descriptions of the interface functions, also used by the reference panel
inline std::vector<UIScriptFunctionDoc> & UIScriptDocs()
{
    static std::vector<UIScriptFunctionDoc> docs;
    return docs;
}

inline const UIScriptFunctionDoc * UIScriptDocFor(const std::string & name)
{    for(const UIScriptFunctionDoc & d : UIScriptDocs())
    {
        size_t p = d.decl.find('(');
        size_t s = d.decl.rfind(' ',p);
        std::string n = d.decl.substr(s == std::string::npos? 0 : s + 1,p - (s == std::string::npos? 0 : s + 1));
        if(n == name)
        {
            return &d;
        }
    }
    return nullptr;
}

// the arguments of a tool from a text (name=value;name=value): areas as four numbers (west south east north), checked
inline bool UIParseToolArgs(const ToolInfo & info, const std::string & text, ToolArgs & args, std::string & err)
{
    ScriptParseToolArgs(text,args);
    for(const ToolParam & p : info.params)
    {
        if(p.type == ParamType::Region && args.Has(p.name))
        {
            std::string t = args.GetText(p.name,"");
            for(char & c : t)
            {
                if(c == ',')
                {
                    c = ' ';
                }
            }
            std::istringstream is(t);
            double w,s,e,n;
            if(is >> w >> s >> e >> n)
            {
                args.Set(p.name,BoundingBox(std::min(w,e),std::max(w,e),std::min(s,n),std::max(s,n)));
            }
        }
    }
    info.ApplyDefaults(args);
    err = info.Validate(args);
    return err.empty();
}

// registers the script functions of the interface (uiscriptapi.cpp)
void RegisterUIScriptAPI(asIScriptEngine * engine);
// the tools of the interface in the tool registry (uiscripttools.cpp; called by RegisterUIScriptAPI)
void FHRegisterUITools();
// projects: save and open (uiscriptapi.cpp; also used by fhopendataapi.h)
bool UIScriptProjectSave(const std::string & file, bool relative, bool save_data);
bool UIScriptProjectOpen(const std::string & file, const std::string & root, bool replace);

#endif // UISCRIPTHOST_H
