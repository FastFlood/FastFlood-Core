#ifndef FHSHORTCUTS_H
#define FHSHORTCUTS_H

/*
 * The keyboard shortcuts of the application, in one list.
 * The list is what the shortcuts window shows (the keyboard button in the top bar, or F1 / Ctrl+/ on the map), and the
 * tooltips of buttons take their keys from it (FHTip), so the keys shown in the interface are always the keys that work.
 * The keys themselves are handled where they act: FHShell::MapInput (map and application) and the script editor.
 */

#include <string>
#include <vector>
#include <cstring>

// a shortcut: its id (used by the tooltips), its keys as shown, the group of the window, and what it does
struct FHShortcut
{
    const char * id;
    const char * keys;
    const char * group;
    const char * what;
};

// all shortcuts, in the order of the shortcuts window
inline const std::vector<FHShortcut> & FHShortcuts()
{
    static const std::vector<FHShortcut> list =
    {
        {"shortcuts",   "F1 or Ctrl+/",      "Application", "This list of shortcuts (F1 in the script editor: help of the word at the cursor)"},
        {"open",        "Ctrl+O",            "Application", "Open rasters, vectors and tables"},
        {"openproject", "Ctrl+Shift+O",      "Application", "Open a project"},
        {"saveproject", "Ctrl+S",            "Application", "Save the project (outside the script editor; Ctrl+Shift+S: save as)"},
        {"search",      "Ctrl+K",            "Application", "Search everything: actions, tools, layers, data, functions, help (the command palette)"},
        {"undostyle",   "Ctrl+Z / Ctrl+Y",   "Application", "Undo / redo the last change of the style of a layer (outside the editors)"},
        {"layers",      "Ctrl+L",            "Application", "Show or hide the list of layers"},
        {"ribbon",      "Ctrl+F1",           "Application", "Keep the ribbon open, or open it only when a tab is clicked"},
        {"catalog",     "Ctrl+D",            "Application", "Show or hide the data catalog"},
        {"console",     "Ctrl+`",            "Application", "Show or hide the console"},
        {"export",      "Ctrl+E",            "Application", "Export the map as an image or PDF"},
        {"agent",       "Ctrl+J",            "Application", "Show or hide the agent (a language model of your own account that works with scripts)"},
        {"escape",      "Esc",               "Application", "Stop the tool on the map, else close the open panel"},
        {"fullscreen",  "F11 / F12",         "Application", "Full screen (F12: on the whole display)"},
        {"drop",        "Drag and drop",     "Application", "Drop files on the window to open them; drag a layer out of the list of layers to copy its file"},

        {"copy",        "Ctrl+C",            "Map",         "Copy the map as an image (Windows), else the coordinates under the cursor"},
        {"copycoord",   "Ctrl+Shift+C",      "Map",         "Copy the coordinates under the cursor (latitude, longitude)"},
        {"paste",       "Ctrl+V",            "Map",         "Paste files (open them), GeoJSON (a new layer) or coordinates (go there)"},
        {"zoomdata",    "Home",              "Map",         "Zoom to all data"},
        {"view3d",      "3",                 "Map",         "Tilt the map to the 3D view, or lay it flat again. By hand: drag with the right mouse button (or Ctrl), or up with two fingers"},
        {"select",      "S",                 "Map",         "Select features: click, Shift+click adds, drag a box; Esc clears"},
        {"measure",     "M",                 "Map",         "Measure a distance; Shift+M an area"},
        {"profile",     "P",                 "Map",         "A profile along a line"},
        {"drawarea",    "A",                 "Map",         "Draw an area (used by the models)"},
        {"finish",      "Enter / double click", "Map",      "End the line of the measure or profile tool"},
        {"undo_point",  "Backspace",         "Map",         "Remove the last point of the measure tool"},

        {"run",         "F5",                "Script editor", "Run the script (Shift+F5 stops it)"},
        {"save",        "Ctrl+S",            "Script editor", "Save the script (Ctrl+Shift+S: save as)"},
        {"format",      "Ctrl+Shift+F",      "Script editor", "Indent the script"},
        {"find",        "Ctrl+F",            "Script editor", "Find and replace"},
        {"complete",    "Ctrl+Space",        "Script editor", "Complete the word"},
        {"breakpoint",  "F9",                "Script editor", "Breakpoint at the line of the cursor"},
        {"step",        "F10 / F11",         "Script editor", "Step over / into (Shift+F11: out), when paused"},
        {"undo",        "Ctrl+Z / Ctrl+Y",   "Script editor", "Undo / redo"},
    };
    return list;
}

// the keys of a shortcut ("" when there is none)
inline const char * FHShortcutKeys(const char * id)
{
    for(const FHShortcut & s : FHShortcuts())
    {
        if(std::strcmp(s.id,id) == 0)
        {
            return s.keys;
        }
    }
    return "";
}

// a tooltip with the keys of its shortcut: "Open rasters (Ctrl+O)"
inline std::string FHTip(const char * text, const char * id)
{
    const char * k = FHShortcutKeys(id);
    if(k[0] == '\0')
    {
        return std::string(text);
    }
    return std::string(text) + " (" + k + ")";
}

#endif // FHSHORTCUTS_H
