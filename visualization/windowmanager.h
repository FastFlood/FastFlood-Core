#ifndef WINDOWMANAGER_H
#define WINDOWMANAGER_H

#include "../common/defines.h"

#if FF_HAS_VISUAL

#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <map>
#include "../external/nanogui/nanogui.h"
#include "gl/gllistener.h"
#include "widgets/mapwidget.h"
#include "graphicsresourcemanager.h"
#include "layers/geo/maprasterlayer.h"
#include "layers/mapdrawstate.h"
#include "layers/geo/mapwebtilelayer.h"
#include "../io/fileinfo.h"
#include "../geospatial/geoprojectiondb.h"
#include "../scripting/scriptmanager.h"

namespace COG { class COGTiff; }
namespace PMTiles { class PMTilesArchive; class TileArchive; }

// a layer of tiles of an archive (PMTiles or MBTiles): its zoom levels and area, for the grid of its tiles
struct FHTileLayerInfo
{
    std::string kind;        // PMTiles or MBTiles
    std::string source;      // the file or the address
    int min_zoom = 0, max_zoom = 14;
    double west = -20037508.342789, south = -20037508.342789, east = 20037508.342789, north = 20037508.342789;   // EPSG:3857
    bool vector = true;
};
#include "../util/platform/executablepath.h"
#include "../util/platform/generalsettingsmanager.h"
#include "../common/registry/datacatalog.h"
#include "uicommands.h"

class FHShell;

// a background map from a tile server ({z}, {x} and {y} in the url)
struct BaseMapInfo
{
    std::string id;
    std::string title;
    std::string url;
    int max_zoom = 19;
    std::string attribution;
    bool open = true;               // open data with a license that allows use in this program (with the attribution)
    std::string terms;              // the conditions of use, shown when adding it
};

// the background maps: the open ones that come with the program, the ones of other providers the user added (their
// terms apply) and the tile servers of the user (settings)
std::vector<BaseMapInfo> GetBaseMaps();
// the maps of other providers that can be added (Esri, Google, Carto), with their terms
std::vector<BaseMapInfo> GetBaseMapPresets();
void AddBaseMapPreset(const std::string & id);
void AddCustomBaseMap(const std::string & title, const std::string & url);
// removes a map the user added (a preset or a tile server)
void RemoveBaseMap(const std::string & id);
// the background map at the start (setting DefaultBaseMap, an open map when not set)
std::string GetDefaultBaseMap();
void SetDefaultBaseMap(const std::string & id);
class FHCommandRunner;

/*
 * The window of the application: the map (a nanogui widget drawn with OpenGL) and the interface around it (FHShell,
 * drawn with Dear ImGui on top of the map). Events go to the interface first, the map gets them when the interface
 * does not use them.
 */
class FFUIWindow : public nanogui::Screen, public GLListener {

public:
    // Delete copy constructor and assignment operator.
    FFUIWindow (const FFUIWindow&) = delete;
    FFUIWindow& operator= (const FFUIWindow&) = delete;

    bool m_dolayout = false;
    bool m_lctrlpressed = false;
    bool m_lshiftpressed =false;

    nanogui::Window * m_Root = nullptr;
    Ref<MapWidget> m_MapWidget = nullptr;
    nanogui::Vector2f m_MapPlacedFor = {0.0f,0.0f};      // the size of the window the map got its place for (UpdateLayout)
    std::unique_ptr<FHShell> m_Shell;
    double m_UIScale = 1.0;

    std::mutex m_LayerMutex;
    std::vector<std::pair<std::shared_ptr<UILayer>,std::shared_ptr<UILayer>>> m_ReplaceList;

    std::shared_ptr<UILayer> m_LiveLayer;
    std::shared_ptr<UILayer> m_LiveVectorLayer;
    double m_LiveVectorRef = 0.0;       // the speed of the longest arrow, as set automatically (0: none yet)
    std::shared_ptr<UILayer> m_BaseLayer;
    std::string m_BaseMap = "satellite";
    std::string m_BaseAttribution;
    bool m_Is3D = false;

    // Constructor that sets up the UI window and all its components.
    FFUIWindow(GLFWwindow * w, std::shared_ptr<GraphicsManager> g);

    virtual void performLayout(NVGcontext *ctx) override;
    virtual void performLayout() override;
    virtual void drawAll() override;

    ~FFUIWindow();

    void SetProjection(GeoProjection p);
    // opens a file: data into the catalog and on the map, scripts in the editor. Vector data and tables are read in the
    // background (a card with a bar and the time left; the layer comes when they are read) unless wait is set (projects:
    // the layer is there on return); added is set when the layer is there
    size_t OpenFile(std::string path, bool wait = false, std::shared_ptr<std::atomic<bool>> added = nullptr);
    void OpenDataInBackground(const std::string & path, std::shared_ptr<std::atomic<bool>> added);
    // an image file (png, jpg, webp, ...) in its colors, its bands as maps (0: it is not an image)
    size_t OpenImage(const std::string & path);
    // maps of the data catalog (red, green, blue and alpha) as one color image on the map
    size_t ShowImage(const std::vector<std::shared_ptr<DataItem>> & bands, const std::string & name, bool zoom);
    size_t AddLayer(std::shared_ptr<UILayer> l);
    size_t ReplaceLayer(std::shared_ptr<UILayer> l,std::shared_ptr<UILayer> l2);
    std::shared_ptr<UILayer> GetLayerByName(std::string name);
    std::shared_ptr<UILayer> GetLayerByUID(size_t uid);
    size_t GetLayerUIDByName(std::string name);
    void RemoveLayer(std::shared_ptr<UILayer> l);
    std::vector<std::shared_ptr<UILayer>> Layers();
    // moves a layer up (positive) or down in the drawing order by that many places, the others keep their order (it
    // stays above the background map)
    void MoveLayer(std::shared_ptr<UILayer> l, int delta);
    // renames a layer, with its data in the catalog when no other layer shows that data, and everything that knows the
    // layer by its name (a cloud geotiff, a source that follows the view); returns the name it got (unique), empty when
    // it could not be renamed
    std::string RenameLayer(std::shared_ptr<UILayer> l, const std::string & new_name);
    // the file of a layer (empty: in memory)
    std::string LayerFile(const std::shared_ptr<UILayer> & l);

    void LockLayers(){m_MapWidget->LockLayers();}
    void UnLockLayers(){m_MapWidget->UnLockLayers();}

    void UpdateLayout();
    void RescaleUI(double rescale);
    void OnMouseScroll(double x, double y) override;
    void OnFrame() override;
    void OnMouseInOut(bool) override;
    void OnMouseMove(double x, double y) override;
    void OnMouseKey(int key, int action, int mods) override;
    void OnFrameBufferSize(int x, int y) override;
    void OnKey(int key, int action, int mods) override;
    void OnFileDrop(std::string s) override;
    void OnChar(unsigned int c);

    bool AddLeftMenu(std::string name, std::string templ);

    inline Ref<MapWidget> GetMapWidget()     {        return m_MapWidget;  }

    // runs a line of script as a command (shown in the console), the actions of the interface go through this
    size_t Command(const std::string & code, const std::string & source = "ui");

    // data on the map
    size_t ShowData(std::shared_ptr<DataItem> item, bool zoom = false);
    bool GetViewRegionWGS84(BoundingBox & b);
    // the adaptive terrain view of the layers that have it (called every frame)
    void UpdateAdaptiveTerrain();
    void ZoomToLayer(std::shared_ptr<UILayer> l);
    void ZoomToWGS84(const BoundingBox & b);
    // the whole Earth (the start view and the World button)
    void ZoomToWorld();
    void ZoomToData();
    void ShowLiveMap(GeoMapf * map, const std::string & name, bool new_layer);
    void ShowLiveVectorField(GeoMapf * vx, GeoMapf * vy, const std::string & name, bool new_layer);
    void RemoveLiveVectorField();
    void RemoveLiveMap();
    void AddVectorFieldLayer(const std::string & vx_file, const std::string & vy_file, const std::string & name);
    void AddVectorFieldLayer(GeoMapf * vx, GeoMapf * vy, const std::string & name);
    bool AddPMTilesLayer(const std::string & path_or_url, const std::string & name = "", const std::string & height_attr = "");
    // a layer of map tiles (XYZ, TMS with {-y}, WMS with {bbox-epsg-3857}, Bing with {q}) above the background
    size_t AddTileLayer(const std::string & url, const std::string & name, int max_zoom = 19);
    void AddPMTilesArchive(std::shared_ptr<PMTiles::TileArchive> archive, const std::string & src, const std::string & name, const std::string & height_attr);
    // the layers of tile archives, by the id of the layer (UILayer::GetUID)
    std::map<size_t,FHTileLayerInfo> m_TileLayers;
    void SetBaseMap(const std::string & name);
    // the 3D view or the 2D map: at once (scripts, projects), or one rising out of the other (animate)
    void Set3D(bool on, bool animate = false);
    bool Screenshot(const std::string & file);
    // a part of the window as an image (window pixels; w or h 0: the whole window)
    bool ScreenshotRect(const std::string & file, float x, float y, float w, float h, int max_side = 0, bool map_only = false);
    // the window is closing (on the thread of the frames, with the context current): the session is kept
    void OnClose();
    bool ScreenshotPending() const { return m_ScreenshotPending; }
    // the coordinate system of the map (EPSG:3857 by default; any system: EPSG code, PROJ string or WKT); the layers,
    // background maps and web layers are reprojected to it
    bool SetMapCrs(const std::string & crs, std::string & err);
    std::string m_MapCrs = "EPSG:3857";
    // the coordinate system of the 2D map while the 3D view shows pseudo mercator (empty: none to restore)
    std::string m_MapCrs2D;
    GeoProjection m_MapProjection2D;
    bool SetMapProjection(const GeoProjection & p);
    // a layer of a dataset that is read again for the view when the map moves (DataFetch, CogFetch)
    void TrackSource(const std::string & layer, const std::string & source_id, const std::string & url, int band);
    // a layer of a cloud optimized geotiff, read tile by tile: its file, its bands and the band that is shown
    struct CogLayer
    {
        std::string url;
        std::string source_id;
        int band = 0;                         // 0-based
        int bands = 1;
        std::vector<std::string> labels;      // names of the bands (empty: Band 1, Band 2, ...)
        std::shared_ptr<COG::COGTiff> cog;
    };
    bool GetCogLayer(const std::string & layer, CogLayer & out);
    // shows another band of a cloud optimized geotiff layer (the colors stay)
    bool SetCogBand(const std::string & layer, int band);
    // the value of a cloud optimized geotiff layer at a point (reads from the file: call it from a thread)
    bool CogValueAt(const std::string & layer, double lon, double lat, double & v);
    // transforms between the projection of the map and longitude/latitude
    bool MapToWGS84(double x, double y, double & lon, double & lat);
    bool WGS84ToMap(double lon, double lat, double & x, double & y);
    // the pixels of the interface (ImGui: the rectangle of the map, the mouse) in one pixel of the widgets (the map
    // widget): the ratio of the framebuffer to the window on a desktop; in a page (and the Android app) both count in
    // pixels of the page, the framebuffer has devicePixelRatio times more
    float InterfacePerWidgetPixel() const
    {
#if defined(__EMSCRIPTEN__)
        return 1.0f;
#else
        return std::max(0.1f,pixelRatio());
#endif
    }
    GLFWwindow * GLFW() { return m_Window; }

private:
    GLFWwindow * m_Window = nullptr;
    std::unique_ptr<FHCommandRunner> m_Commands;
public:
    // file names in scripts as values (dem.tif * 2.0), setting ScriptFileNames
    void SetScriptFileNames(bool on);
    bool ScriptFileNames() const;
private:
    bool m_ScreenshotPending = false;
    std::string m_ScreenshotFile;
    float m_ScreenshotRect[4] = {0.0f,0.0f,0.0f,0.0f};
    int m_ScreenshotMaxSide = 0;       // the longest side of the image (smaller by averaging), 0: as on the screen
    bool m_ScreenshotMapOnly = false;  // the map without the interface on top (the pictures of projects)
    void WriteScreenshot();

    struct LiveSource
    {
        std::string layer;
        std::string source_id;    // a dataset of the list, or empty: url
        std::string url;
        int band = 0;
        BoundingBox extent;       // what is loaded (web mercator)
        BoundingBox last_view;
        double changed = 0.0;     // time of the last change of the view
        bool busy = false;
        bool has_extent = false;
    };
    std::vector<std::shared_ptr<LiveSource>> m_LiveSources;
    void UpdateLiveSources();
    std::mutex m_CogMutex;
    std::map<std::string,CogLayer> m_CogLayers;

    void initNanogui(GLFWwindow *w);
    void setupScriptHost();
    std::mutex m_MapTrMutex;
    size_t m_MapTrVersion = (size_t)(-1);
    std::shared_ptr<GeoCoordTransformer> m_MapToWgs, m_WgsToMap;
    void UpdateMapTransformers();

public:
    // --- projects (fhproject.cpp) ---
    // a project file (.fhproj, JSON): the layers (files, web layers), their order, visibility and styles, the view, the
    // background map, the working folder and the open scripts. Paths are stored relative to the root folder of the project
    // (by default the folder of the project file) when relative is true, else absolute; data without a file is saved in a
    // folder next to the project (<name>_data) when save_data is true.
    // session: the files on the map for the next start (not the outputs of runs, not data without a file); not the
    // project of the window, not in the recent projects (false when there is no such file on the map)
    bool SaveProject(const std::string & file, bool relative, bool save_data, std::string & report, bool session = false);
    // opens a project: the layers are added to the map (replace: the layers that are there are removed first). A path is
    // looked for relative to root (empty: the folder of the project file), then as stored, then by its file name in the root
    // folder and its subfolders, so a project keeps working when its folder is moved or copied to another computer.
    // missing: the files that were not found
    bool OpenProject(const std::string & file, const std::string & root, bool replace, std::vector<std::string> & missing, std::string & report, bool session = false);
    std::string m_ProjectFile;          // the project that was opened or saved last
    size_t m_ProjectSerial = 0;         // counts the projects opened and saved (the start window makes their pictures)
    std::string m_ProjectRoot;          // its root folder
    std::vector<std::string> m_ProjectMissing;   // the files of the project opened last that were not found
private:
    // styles and settings of the layers of an opened project, applied once the layers are on the map
    struct ProjectPending
    {
        size_t uid = 0;
        std::string settings;           // the JSON of the layer
        int frames = 0;
    };
    std::vector<ProjectPending> m_ProjectPending;
    bool m_ProjectViewPending = false;  // the view of the project, set when its layers are on the map (they zoom to themselves)
    BoundingBox m_ProjectView;
    void ApplyProjectPending();
};


#endif
#endif
