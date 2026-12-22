#ifndef FHMODULE_H
#define FHMODULE_H

/*
 * Configuration and modules of the FastHazard shell
 *
 * The shell (ribbon, map, layers, data catalog, tools, script editor, console) is the same for every program made with
 * it. A program chooses which of the built-in parts it shows (FHAppConfig) and adds its own parts as modules (FHModule):
 *  - ribbon tabs (a name and a function that draws the buttons of the tab),
 *  - buttons in a group of the Home tab,
 *  - panels (drawers on the side of the map, opened with FHShowPanel(id), the script function UIPanel(id), or a
 *    ribbon button),
 *  - items of the menu of the map (right click, with the longitude and latitude of the click),
 *  - a function that runs when the shell starts (to register tools, data types or script functions), and one every frame.
 *
 * The FastHazard app enables everything; fh_minimal only has the map, data, tools and scripts. A new program:
 *
 *   FHAppConfig & cfg = FHGetAppConfig();
 *   cfg.name = "My GIS";
 *   cfg.hazards = cfg.simulation = cfg.climate = cfg.account = false;
 *   FHModule m;
 *   m.id = "measure";
 *   m.tabs.push_back({"Measure",[](){ FHUI::RibbonGroupBegin(); if(FHUI::RibbonButton(ICON_LC_RULER,"Distance")) FHShowPanel("measure"); FHUI::RibbonGroupEnd("Measure"); }});
 *   m.panels.push_back({"measure","Measure",ICON_LC_RULER,[](){ ImGui::Text("..."); }});
 *   FHRegisterModule(m);
 *
 * Modules are registered before the shell is made (before InitializeApp).
 */

#include <string>
#include <vector>
#include <functional>

struct FHAppConfig
{
    std::string name = "FastHazard";         // shown in the ribbon when there is no logo, and in the window title
    std::string logo = "fasthazard.png";     // image of data/img in the ribbon (empty: the name)
    bool hazards = true;                     // the Models tab and the hazard buttons
    bool simulation = true;                  // the live flood simulation
    bool climate = true;                     // the climate and extremes panel
    bool datasets = true;                    // the FastHazard datasets (cloud data of the account)
    bool account = true;                     // signing in, sharing runs to the website
    bool runs = true;                        // the runs panel
    bool scripting = true;                   // the Script tab, the editor and the console
    bool reference = true;                   // the reference (functions and types of the scripting language), in the Script tab
    bool start_page = true;                  // the start page ("what do you want to do")
};

inline FHAppConfig & FHGetAppConfig()
{
    static FHAppConfig c;
    return c;
}

struct FHRibbonTab
{
    std::string name;
    std::function<void()> draw;              // draws the buttons (FHUI::RibbonGroupBegin, RibbonButton, RibbonGroupEnd)
};

struct FHPanel
{
    std::string id;                          // name for FHShowPanel and UIPanel
    std::string title;
    std::string icon;                        // an ICON_LC_.. glyph
    std::function<void()> draw;              // draws the body of the panel (Dear ImGui)
};

struct FHContextItem
{
    std::string label;
    std::function<void(double lon, double lat)> run;
};

struct FHModule
{
    std::string id;
    std::string description;
    std::vector<FHRibbonTab> tabs;
    std::function<void()> home;              // buttons in a group of the Home tab (empty: none)
    std::string home_group;                  // name of that group
    std::vector<FHPanel> panels;
    std::vector<FHContextItem> context;
    std::function<void()> on_start;          // when the shell starts (the window and the script engine exist)
    std::function<void()> on_frame;          // every frame, before the interface is drawn (windows of its own)
};

inline std::vector<FHModule> & FHModules()
{
    static std::vector<FHModule> m;
    return m;
}

inline void FHRegisterModule(const FHModule & m)
{
    for(FHModule & e : FHModules())
    {
        if(e.id == m.id)
        {
            e = m;
            return;
        }
    }
    FHModules().push_back(m);
}

// the panel of a module (nullptr when there is none with this id)
inline const FHPanel * FHFindPanel(const std::string & id)
{
    for(const FHModule & m : FHModules())
    {
        for(const FHPanel & p : m.panels)
        {
            if(p.id == id)
            {
                return &p;
            }
        }
    }
    return nullptr;
}

// opens a panel, built in (layers, data, tools, runs, ...) or of a module (set by the shell)
inline std::function<bool(const std::string &)> & FHShowPanelFunction()
{
    static std::function<bool(const std::string &)> f;
    return f;
}

inline bool FHShowPanel(const std::string & id)
{
    if(FHShowPanelFunction())
    {
        return FHShowPanelFunction()(id);
    }
    return false;
}

#endif // FHMODULE_H
