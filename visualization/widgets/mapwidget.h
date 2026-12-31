#ifndef MAPWIDGET_H
#define MAPWIDGET_H


#include "../common/defines.h"
#if FF_HAS_VISUAL

#include "../external/nanogui/nanogui.h"
#include <string>
#include <vector>
#include <memory>
#include "../layers/maplayer.h"
#include "../graphicsmanager.h"
#include "../gl/glrendertarget.h"
#include "../geospatial/map/map.h"
#include "functional"
#include "../fhterrain.h"
#include "../fhcompare.h"

#define MAPWIDGET_UI_DEFAULT_TEXT_SIZE 10.0
#define MAPWIDGET_UI_DEFAULT_BORDER_SIZE 1.0
#define MAPWIDGET_UI_DEFAULT_BORDER_MARGIN 2.0
#define MAPWIDGET_UI_DEFAULT_TICK_SIZE 2.0
#define MAPWIDGET_UI_DEFAULT_TICK_LENGTH 5.0
#define MAPWIDGET_UI_DEFAULT_TICK_COUNT 5.0
#define MAPWIDGET_UI_DEFAULT_TICK_OPACITY 0.5
#define MAPWIDGET_UI_DEFAULT_LEGEND_MARGIN 4.0
#define MAPWIDGET_UI_DEFAULT_GRIDLINE_OPACITY 0.2
#define MAPWIDGET_UI_DEFAULT_GRIDLINE_SIZE 1.0

#define MAPWIDGET_UI_RENDERSIZE_COLOR 2048
#define MAPWIDGET_UI_RENDERSIZE_ELEVATION 1024

class MapWidget : public nanogui::GLCanvas
{

friend class UILayer;
friend class GraphicsManager;

//Layer management
public:

    enum DrawMode
    {
        MAPWIDGET2D,
        MAPWIDGET3D
    };

    MapWidget::DrawMode m_Mode = MapWidget::DrawMode::MAPWIDGET2D;

    std::vector<std::weak_ptr<UILayer>> m_SelectedLayers;
    std::vector<std::shared_ptr<UILayer>> m_Layers;
    std::mutex m_LayersMutex;
    size_t m_LayerUIDC = 0;

    std::shared_ptr<GLMSAARenderTarget> RenderTargetMain2D;
    std::shared_ptr<GLMSAARenderTarget> RenderTarget3DOuter;   // the wide outer drawing of the 3D view (less detail)
    std::shared_ptr<GLMSAARenderTarget> RenderTargetMain3D;
    std::vector<std::shared_ptr<GLMSAARenderTarget>> RenderTarget3DC;
    std::vector<std::shared_ptr<GLMSAARenderTarget>> RenderTarget3DD;
    std::shared_ptr<GLMSAARenderTarget> RenderTargetMain;
    std::shared_ptr<GLMSAARenderTarget> RenderTargetSecundary;
    std::shared_ptr<GLMSAARenderTarget> RenderTargetVector;
    std::shared_ptr<GLMSAARenderTarget> RenderTargetPost;


    //add it, might need initialization before visualization
    //happens at start of the frame loop
    //threadsafe
    size_t AddLayer(std::shared_ptr<UILayer> l, bool has_mutex = false);

    //flags it to be removed, it might need opencl/opengl clean up first.. so wait for that
    //eventual removal happens at the beginning of the frame loop
    //threadsafe
    void RemoveLayer(std::shared_ptr<UILayer> l, bool has_mutex = false);
    std::shared_ptr<UILayer> GetUILayer(size_t index);
    size_t GetLayerCount();
    bool HasLayer(std::shared_ptr<UILayer> l);
    std::shared_ptr<UILayer> GetFirstSelectedLayer();

    void LockLayers(){m_LayersMutex.lock();}
    void UnLockLayers(){m_LayersMutex.unlock();}

    std::vector<std::shared_ptr<UILayer>> GetSelectedLayers();
    void ClearSelectedLayers();
    void AddSelectedLayers(std::vector<std::shared_ptr<UILayer>> layers);

    void ReplaceLayer(std::shared_ptr<UILayer> l,std::shared_ptr<UILayer> l2);


    GeoProjection  GetProjection();
    void SetProjection(GeoProjection p);
    void Set2DView(BoundingBox b);
    void Set2DView(BoundingBox b, GeoProjection p, bool set_inside = false);

    void PrepareMapLayers(NVGcontext *ctx);
    void UpdateCRSManager(NVGcontext *ctx);
    std::shared_ptr<GraphicsManager> m_GraphicsManager = nullptr;
    std::shared_ptr<WorldGLTransformManager> m_WorldTransformManager = nullptr;
public:

    MapWidget(nanogui::Widget*parent,std::shared_ptr<GraphicsManager> g, bool has_basebar =true, bool has_layermanager = true);
    nanogui::Vector2i preferredSize(NVGcontext *ctx) const override;
    virtual void drawGL(NVGcontext *ctx) override;

    int CreateOrResizeRenderBuffers();
    GeoWindowState GetCurrentGeoWindowState();
    void Draw2DToRenderTarget(NVGcontext *ctx,GeoWindowState s,std::shared_ptr<GLMSAARenderTarget> target = nullptr);
    void Draw3DToRenderTarget(NVGcontext *ctx,GeoWindowState s);
    GeoWindowState PrepareDrawState2D(bool correct_aspect = true);

    void DrawUI2D(NVGcontext *ctx, float sizex, float sizey);
    std::vector<std::pair<float,int>> GetTicks(NVGcontext *ctx,float maprange_min, float maprange_max, int screenpix_min, int screenpix_max, float tick_density );
    void DrawEdgeBackGround(NVGcontext *ctx, float sizex, float sizey, float textsize, float textmargin,float margin_bottom, float margin_top, float margin_left, float margin_right);
    void DrawBorder(NVGcontext *ctx, float size_x, float size_y, float margin_bottom, float margin_top, float margin_left, float margin_right, float thickness);
    void DrawTicks(NVGcontext *ctx,std::vector<std::pair<float,int>> ticks_x,std::vector<std::pair<float,int>> ticks_y,float size_x, float size_y,float margin_bottom, float margin_top, float margin_left, float margin_right, float thickness,float length,float text_size, float margin_text);
    void DrawGridLines(NVGcontext *ctx);
    void DrawAxesLabels(NVGcontext *ctx);
    void DrawBaseBar(NVGcontext *ctx, float bb_height,float size_x, float size_y, float textsize, float textmargin, float margin_bottom, float margin_top, float margin_left, float margin_right);
    void DrawLegend(NVGcontext *ctx);

    void DrawNorthArrow(NVGcontext *ctx);
    void DrawCRSShort(NVGcontext *ctx);

    void DrawSampleInfo(NVGcontext *ctx);

    void DrawDebugInfo(NVGcontext *ctx);

    void CorrectAspect();

    std::string SampleInfoText();

    inline void SetUIScale(float x){m_UIScale = x;}

    /// Handle a mouse motion event (default implementation: propagate to children)
    virtual bool mouseMotionEvent(const nanogui::Vector2i &p, const nanogui::Vector2i &rel, int button, int modifiers) override;

    /// Handle a mouse drag event (default implementation: do nothing)
    virtual bool mouseDragEvent(const nanogui::Vector2i &p, const nanogui::Vector2i &rel, int button, int modifiers) override;

    /// Handle a mouse enter/leave event (default implementation: record this fact, but do nothing)
    virtual bool mouseEnterEvent(const nanogui::Vector2i &p, bool enter) override;

    /// Handle a mouse scroll event (default implementation: propagate to children)
    virtual bool scrollEvent(const nanogui::Vector2i &p, const nanogui::Vector2f &rel) override;
    // moves the view as a drag of relx, rely pixels does (in 3D along the turned view)
    void PanPixels(double relx, double rely);
    // a zoom that is still easing in, done at once
    void FinishZoom();

    /// Handle a focus change event (default implementation: record the focus status, but do nothing)
    virtual bool focusEvent(bool focused) override;
    /// Handle a keyboard event (default implementation: do nothing)
    virtual bool keyboardEvent(int key, int scancode, int action, int modifiers) override;

    /// Handle text input (UTF-32 format) (default implementation: do nothing)
    virtual bool keyboardCharacterEvent(unsigned int codepoint) override;



    inline void SetCallbackCRSChanged(std::function<void(const GeoProjection &p)> x)
    {
        m_CallBackProjectionChanged = x;
    }

    // --- view of the map ---
    // draw the axes, ticks and frame around the map (off: the map fills the widget, the application draws its own
    // controls on top)
    inline void SetDecorations(bool x) { m_Decorations = x; }
    inline bool Decorations() const { return m_Decorations; }
    // off: nothing moves the map (while something drawn over it is dragged, the divider of a comparison)
    inline void SetInteractive(bool x) { m_Interactive = x; }
    // a tool of the interface uses the left mouse button (brush, drawing): dragging with it does not move the map,
    // the other buttons and the wheel still do
    inline void SetLeftDragBlocked(bool x) { m_LeftDragBlocked = x; }
    // the map coordinates (projection of the map) of a pixel of the widget (0,0 is the top left corner)
    bool ScreenToMap(double px, double py, double & x, double & y) const;
    // the pixel of the widget for map coordinates
    bool MapToScreen(double x, double y, double & px, double & py) const;
    // zooms by a factor (smaller than 1 zooms in) around a pixel of the widget, animated when asked
    void ZoomAt(double factor, double px, double py, bool animate = true);
    // the widget gets another place (moved by move) and size: the places on the map stay where they are on the screen
    void KeepPlaces(const nanogui::Vector2i & move, const nanogui::Vector2i & new_size);
    // where the map has no layer (yet)
    nanogui::Color m_EmptyColor = nanogui::Color(0.886f,0.910f,0.937f,1.0f);
    // two fingers on the map (wasm/app/touch.js): around their midpoint px, py (a pixel of the widget), moved by dx, dy
    // pixels, spread by scale (larger than 1: apart, zooms in) and twisted by rotate degrees (clockwise). On a flat map
    // they pan and zoom together; in 3D they zoom, the twist turns the view, and dragging them turns (sideways) and
    // tilts (up and down) it, as the right mouse button does
    void TouchGesture(double px, double py, double dx, double dy, double scale, double rotate);
    /// The end of a drag: a 3D view that was laid flat again becomes the 2D map
    virtual bool mouseButtonEvent(const nanogui::Vector2i &p, int button, bool down, int modifiers) override;

    // --- from the 2D map to the 3D view and back ---
    // both have a drawing of their own; looking straight down with the north up, without relief and curvature, they show
    // the same picture, and there one takes over from the other. A drag with the right mouse button (or ctrl), or two
    // fingers that turn or go up, tilts and turns the map: the 2D map asks for the 3D view, which rises out of it. Laid
    // (almost) flat and straight again it settles, and the 2D map comes back
    std::function<void(bool)> m_On3DWanted;         // the window switches (its projection, its state), see FFUIWindow::Set3D
    // off: the right button moves the map as the others do (a tool uses the left one, or a comparison is drawn)
    inline void SetTurnAllowed(bool x) { m_TurnAllowed = x; }
    // the 3D view begins: animated from the 2D map to pitch degrees, or at once
    void Start3D(double pitch, bool animate);
    // back to the 2D map, animated (then m_On3DWanted(false)), and at once
    void Leave3D() { if(m_Mode == MAPWIDGET3D) { m_Leaving3D = true; m_PitchTarget = -1.0; } }
    void End3D();
    // the visible area (projection of the map)
    BoundingBox ViewExtent() const;
    // map coordinates under the cursor
    inline nanogui::Vector2f CursorMapPosition() const { return m_MapCursorPosition; }
    // width of the view in map units per pixel
    double UnitsPerPixel() const;

    // --- comparison of maps (fhcompare.h, widgets/mapwidgetcompare.cpp) ---
    // swipe, lens, side by side and the live difference of two rasters; set by the interface, used by the drawing (2D)
    FHCompareState m_Compare;
    // is a comparison drawn now (not in the 3D view)
    bool CompareDrawn() const { return m_Compare.active && m_Mode == MAPWIDGET2D; }
    // side by side: the pixel of the drawing (x) for a pixel of the widget (both panes show the middle of their drawing)
    double CompareDrawX(double px) const;
    // side by side: the pane (0 left, 1 right) of a pixel of the widget, -1 when not side by side
    int ComparePane(double px) const;
private:
    std::shared_ptr<GLMSAARenderTarget> RenderTargetCompareB;   // the drawing of B (swipe, lens, side by side)
    std::shared_ptr<GLMSAARenderTarget> RenderTargetRawA;       // the values of A and B (difference): float
    std::shared_ptr<GLMSAARenderTarget> RenderTargetRawB;
    std::unique_ptr<FHExpr> m_CompareExpr;
    std::string m_CompareExprText;
    std::string m_CompareExprShader;
    size_t m_CompareStatsVersion = (size_t)(-1);
    double m_CompareStatsView[4] = {0,0,0,0};
    void DrawCompare2D(NVGcontext *ctx, GeoWindowState s);
    void DrawCompareDifference(GeoWindowState s, const std::shared_ptr<UILayer> & la, const std::shared_ptr<UILayer> & lb);
    void CompositeCompare(int vx, int vy, int vw, int vh);
public:
private:

    std::function<void(const GeoProjection &p)> m_CallBackProjectionChanged;
    GeoWindowState m_CurrentWindowState;

    bool m_HasBaseBar = false;
    bool m_HasLayerManager = false;
    float m_BaseLayerFractionalView = false;
    float m_LayerManagerFractionalView = false;

    GeoProjection m_CurrentProjection;
    size_t m_ProjectionVersion = 0;    // changes with every SetProjection (cached transformations are made again)
public:
    size_t ProjectionVersion() const { return m_ProjectionVersion; }
private:
    nanogui::Vector2i m_TargetSize = {1,1};
    bool m_Decorations = true;
    bool m_Interactive = true;
    bool m_LeftDragBlocked = false;

    // 3D view: the 2D map is drawn into a texture and then on a tilted plane (zoomed in) or on a globe (zoomed out)
    double m_Pitch = 50.0;              // degrees from looking straight down
    double m_Bearing = 0.0;             // degrees, rotation of the view around the vertical
    // the transition (Start3D, Leave3D): how much of the relief, the buildings and the curvature is there (0: as the 2D
    // map, 1: all), the pitch it goes to (none: below 0), and the relief, which rises when its heights are there
    double m_Rise3D = 0.0;
    double m_PitchTarget = -1.0;
    double m_Relief = 1.0;
    bool m_Leaving3D = false;
    double m_Last3DTime = 0.0;
    bool m_TurnAllowed = true;
    nanogui::Vector2f m_TurnDrag = {0.0f,0.0f};         // the drag that may become a turn, on the 2D map
    struct { double last = 0.0, dx = 0.0, dy = 0.0, zoom = 0.0, rotate = 0.0; } m_Touch;     // the gesture of two fingers
    double Rise3D() const { return m_Rise3D * m_Rise3D * (3.0 - 2.0 * m_Rise3D); }
    void Turn(double dx, double dy);
    bool Want3D();
    void Settle3D();
    void Update3D();
    unsigned int m_Prog3D = 0;
    unsigned int m_VAO3D = 0;
    unsigned int m_VBO3D = 0;
    unsigned int m_EBO3D = 0;
    int m_Count3D = 0;
    int m_Tex3DScale = 1;               // pixels of the 2D drawing per window pixel in the 3D view
    BoundingBox m_DrawnExtent3D;
    // the wide outer drawing of the 3D view: three times the detailed area each way, on a second mesh around the first
    bool m_Outer3D = false;
    BoundingBox m_OuterMeshExt;
    BoundingBox m_DrawnExtentOuter;
    void Draw3DComposite(const BoundingBox & texture_extent, double cx, double cy, double view_width, bool globe, int vx, int vy, int vw, int vh);
    // terrain heights of the 3D view, and the camera of the last 3D frame (to place points on the screen and back)
    FHTerrain m_Terrain;
    unsigned int m_HeightTex = 0;
    size_t m_TerrainSeen = 0;
    BoundingBox m_HeightExt;
    int m_HeightW = 0, m_HeightH = 0;
    bool m_CamValid = false;
    float m_CamMVP[16] = {};
    double m_CamCX = 0.0, m_CamCY = 0.0, m_CamK = 1.0, m_CamHC = 0.0, m_CamLon0 = 0.0, m_CamLat0 = 0.0;
    bool m_CamCurved = false;
    float m_CamExag = 1.0f;
    double m_CamRise = 1.0;             // of the curvature (the heights: in the matrix)
    void CamPoint(double x, double y, double h, double * p) const;
public:
    FHTerrain & Terrain() { return m_Terrain; }
    // a point of the map on the screen and back, through the camera and the terrain of the 3D view (as the 2D functions
    // in 2D)
    bool MapToScreenView(double x, double y, double & px, double & py) const;
    bool ScreenToMapView(double px, double py, double & x, double & y) const;
    bool Is3DView() const { return m_Mode == MapWidget::DrawMode::MAPWIDGET3D && m_CamValid; }
    // the 3D view shows a globe when this much (meters of web mercator) is in view
    double m_GlobeWidth = 6.0e6;
    inline void SetPitch(double p) { m_Pitch = std::max(0.0,std::min(75.0,p)); }
    inline void SetBearing(double b) { m_Bearing = std::fmod(b + 360.0,360.0); }
    inline double GetPitch() const { return m_Pitch; }
    inline double GetBearing() const { return m_Bearing; }
    inline bool IsGlobe() const { return m_Mode == MapWidget::DrawMode::MAPWIDGET3D && m_MapSpaceSize[0] > m_GlobeWidth && m_CurrentProjection.IsEqualTo(GeoProjection::GetFromEPSG(3857)); }
private:
    // animated zoom: the view moves towards the target view
    bool m_Animating = false;
    nanogui::Vector2f m_TargetSpacePosition = {0.0,0.0};
    nanogui::Vector2f m_TargetSpaceSize = {1.0,1.0};
    double m_LastFrameTime = 0.0;
    void UpdateAnimation();
    float m_UIScale = 1.0;
    nanogui::Vector2f m_MapCursorPosition = {0.0,0.0};
    nanogui::Vector2f m_MapSpacePosition = {0.0,0.0};
    nanogui::Vector2f m_MapSpaceSize = {1.0,1.0};
    nanogui::Vector2i m_CursorScreenPos = {0,0};

public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};

#endif
#endif
