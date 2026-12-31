#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "mapwidget.h"
#include "../gl/glutil.h"
#include <cmath>
#include "../external/nanogui/nanogui.h"
#include "../../util/stringutil.h"
#include <algorithm>
#include <memory>
#include "../../util/vectorutil.h"
#include "../layers/geo/mapgeolayer.h"
#include "../layers/geo/mappmtileslayer.h"
#include "../layers/geo/mapvectorlayer.h"


void MapWidget::ReplaceLayer(std::shared_ptr<UILayer> l,std::shared_ptr<UILayer> l2)
{

    m_LayersMutex.lock();

    bool found  =false;

    for(size_t i=0; i < m_Layers.size(); i++)
    {
        if(m_Layers[i] == l)
        {
            l->SetRequireRemove(true);
            if(m_LayerUIDC == 0)
            {
                m_LayerUIDC = 1;

            }
            m_LayerUIDC += 1;
            found =true;

            l2->SetUID(l->GetUID());
            l->SetUID(m_LayerUIDC);
            m_Layers[i] = l2;
            m_Layers.push_back(l);

            break;
        }
    }

    m_LayersMutex.unlock();

    if(!found)
    {
        AddLayer(l);
    }
}

size_t MapWidget::AddLayer(std::shared_ptr<UILayer> l, bool has_mutex)
{
    if(!has_mutex)
    {
        m_LayersMutex.lock();
    }
    size_t id = 0;
    if(std::find(m_Layers.begin(), m_Layers.end(), l) != m_Layers.end()) {

    } else {
        if(m_LayerUIDC == 0)
        {
            m_LayerUIDC = 1;
        }
        bool anygeo = false;
        for(int i = 0; i < m_Layers.size(); i++)
        {
            if(m_Layers[i] && m_Layers[i]->IsGeo())
            {
                anygeo = true;
                break;
            }
        }
        m_Layers.push_back(l);
        if(l->IsGeo())
        {
            std::shared_ptr<MapGeoLayer> geol = std::dynamic_pointer_cast<MapGeoLayer>(l);

            if(!anygeo)
            {
                SetProjection(geol->GetProjection());
            }
            // an empty layer, such as new measures or drawings, has no extent to show
            BoundingBox ext = geol->GetExtent();
            bool valid_ext = std::isfinite(ext.GetMinX()) && std::isfinite(ext.GetMaxX()) && std::isfinite(ext.GetMinY()) && std::isfinite(ext.GetMaxY())
                && ext.GetMaxX() >= ext.GetMinX() && ext.GetMaxY() >= ext.GetMinY() && std::fabs(ext.GetMinX()) < 1e15 && std::fabs(ext.GetMaxY()) < 1e15
                && (ext.GetSizeX() > 0.0 || ext.GetSizeY() > 0.0);
            if(valid_ext)
            {
                Set2DView(ext,geol->GetProjection());
            }
        }

        l->SetUID(m_LayerUIDC);
        id = m_LayerUIDC;
        m_LayerUIDC += 1;
    }
    if(!has_mutex)
    {
        m_LayersMutex.unlock();
    }
    return id;
}



//flags it to be removed, it might need opencl/opengl clean up first.. so wait for that
//eventual removal happens at the beginning of the frame loop
//threadsafe
void MapWidget::RemoveLayer(std::shared_ptr<UILayer> l, bool has_mutex )
{
    if(!has_mutex)
    {
        m_LayersMutex.lock();
    }
    if(std::find(m_Layers.begin(), m_Layers.end(), l) != m_Layers.end()) {
        l->SetRequireRemove(true);
    }

    if(!has_mutex)
    {
        m_LayersMutex.unlock();
    }

}

std::shared_ptr<UILayer> MapWidget::GetUILayer(size_t index)
{

    m_LayersMutex.lock();
    std::shared_ptr<UILayer> ret;
    if(index < m_Layers.size())
    {
        ret = m_Layers[index];
    }
    m_LayersMutex.unlock();
    return ret;

}
size_t MapWidget::GetLayerCount()
{
    size_t count = 0;
    m_LayersMutex.lock();
    count = m_Layers.size();
    m_LayersMutex.unlock();
    return count;
}
bool MapWidget::HasLayer(std::shared_ptr<UILayer> l)
{
    bool found = false;
    m_LayersMutex.lock();
    for(size_t i = 0;i < m_Layers.size();i++)
    {
        if(m_Layers[i] == l)
        {
            found =true;
            break;
        }
    }
    m_LayersMutex.unlock();
    return found;
}
std::shared_ptr<UILayer> MapWidget::GetFirstSelectedLayer()
{
 std::shared_ptr<UILayer> ret = nullptr;
 m_LayersMutex.lock();
 for(int i = m_SelectedLayers.size()-1; i > -1 ; i--)
 {
     std::shared_ptr<UILayer> l =  m_SelectedLayers[i].lock();

     if(l)
     {
         ret = l;
         break;
     }else
     {
         m_SelectedLayers.erase(m_SelectedLayers.begin() + i);
     }
 }
 m_LayersMutex.unlock();
 return ret;
}
std::vector<std::shared_ptr<UILayer>> MapWidget::GetSelectedLayers()
{
    std::vector<std::shared_ptr<UILayer>> ret;
    m_LayersMutex.lock();
    for(size_t i = m_SelectedLayers.size()-1; i > -1 ; i--)
    {
        std::shared_ptr<UILayer> l =  m_SelectedLayers[i].lock();

        if(l)
        {
            ret.insert(ret.begin(),l);
        }else
        {
            m_SelectedLayers.erase(m_SelectedLayers.begin() + i);
        }
    }
    m_LayersMutex.unlock();
    return ret;
}
void MapWidget::ClearSelectedLayers()
{
    m_LayersMutex.lock();
    m_SelectedLayers = {};
    m_LayersMutex.unlock();
}


void MapWidget::AddSelectedLayers(std::vector<std::shared_ptr<UILayer>> layers)
{
    m_LayersMutex.lock();
    for(size_t i = 0; i < layers.size(); i++)
    {
        std::weak_ptr<UILayer> wptr = layers[i];
        m_SelectedLayers.push_back(wptr);
    }
    m_LayersMutex.unlock();
}


GeoProjection MapWidget::GetProjection()
{
    return m_CurrentProjection;
}

void MapWidget::SetProjection(GeoProjection p)
{
    m_CurrentProjection = p;
    m_ProjectionVersion++;
    if(m_CallBackProjectionChanged)
    {
        m_CallBackProjectionChanged(p);
    }
}
void MapWidget::Set2DView(BoundingBox b, GeoProjection p, bool set_inside)
{
    GeoProjection pto = GetProjection();
    GeoProjection pfrom = p;
    std::shared_ptr<GeoCoordTransformer> tr =GeoCoordTransformer::GetCoordTransformerSP(pfrom,pto);
    if(tr !=nullptr)
    {
        b = tr->Transform(b);
    }
    if(!std::isfinite(b.GetMinX()) || !std::isfinite(b.GetMaxX()) || !std::isfinite(b.GetMinY()) || !std::isfinite(b.GetMaxY())
        || b.GetMaxX() < b.GetMinX() || b.GetMaxY() < b.GetMinY())
    {
        // not a place: keep the view
        return;
    }
    if(b.GetSizeX() < 1e-12)
    {
        b.SetSizeX(1.0);
    }
    if(b.GetSizeY() < 1e-12)
    {
        b.SetSizeY(1.0);
    }
    m_MapSpacePosition = {b.GetMinX(),b.GetMinY()};
    m_MapSpaceSize = {b.GetSizeX(),b.GetSizeY()};
    m_Animating = false;

    if(set_inside)
    {
        // the width over the height of the map, as a fraction: an integer division made it 1 for most windows
        double aspect = (double)(std::max(1,size()[0]))/(double)(std::max(1,size()[1]));
        BoundingBox b2 = b.fitInside(aspect);

        m_MapSpacePosition = {b2.GetMinX(),b2.GetMinY()};
        m_MapSpaceSize = {b2.GetSizeX(),b2.GetSizeY()};
    }

    float ratio = screen()->pixelRatio();
    nanogui::Vector2i sizesc = size();
    m_MapCursorPosition = m_MapSpacePosition + nanogui::Vector2f({m_MapSpaceSize[0] * ((double)(m_CursorScreenPos[0])/(double)sizesc[0]),m_MapSpaceSize[0] * (1.0-((double)(m_CursorScreenPos[0])/(double)sizesc[0]))});

}

void MapWidget::Set2DView(BoundingBox b)
{
    if(b.GetSizeX() < 1e-12)
    {
        b.SetSizeX(1.0);
    }
    if(b.GetSizeY() < 1e-12)
    {
        b.SetSizeY(1.0);
    }

    m_MapSpacePosition = {b.GetMinX(),b.GetMinY()};
    m_MapSpaceSize = {b.GetSizeX(),b.GetSizeY()};
    m_Animating = false;


    float ratio = screen()->pixelRatio();
    nanogui::Vector2i sizesc = size();
    m_MapCursorPosition = m_MapSpacePosition + nanogui::Vector2f({m_MapSpaceSize[0] * ((double)(m_CursorScreenPos[0])/(double)sizesc[0]),m_MapSpaceSize[0] * (1.0-((double)(m_CursorScreenPos[0])/(double)sizesc[0]))});

}



MapWidget::MapWidget(nanogui::Widget*parent,std::shared_ptr<GraphicsManager> g, bool has_basebar, bool has_layermanager) : nanogui::GLCanvas(parent)
{
    m_HasBaseBar = has_basebar;
    m_HasLayerManager = has_layermanager;

    m_GraphicsManager = g;
    mBackgroundColor = {0.85f,0.85f,0.85f,1.0f};
    mFontSize = 9;
    m_WorldTransformManager = std::shared_ptr<WorldGLTransformManager>(new WorldGLTransformManager(g->GetResourceManager()));
    m_CurrentProjection = GeoProjection::GetFromEPSG(4326);
}


int MapWidget::CreateOrResizeRenderBuffers()
{
    //never an empty render target (the widget can have no size before the first layout)
    int width = std::max(1,this->size()[0]);
    int height = std::max(1,this->size()[1]);
    if(!RenderTargetMain)
    {
        RenderTargetMain = std::shared_ptr<GLMSAARenderTarget>(new GLMSAARenderTarget());
    }
    if(!RenderTargetSecundary)
    {
        RenderTargetSecundary = std::shared_ptr<GLMSAARenderTarget>(new GLMSAARenderTarget());
    }
    if(!RenderTargetMain2D)
    {
        RenderTargetMain2D = std::shared_ptr<GLMSAARenderTarget>(new GLMSAARenderTarget());
    }

    //this function checks if it is needed, otherwise does nothing
    RenderTargetMain->Resize(width,height);
    RenderTargetSecundary->Resize(width,height);
    //the 3D view drapes this drawing over a larger area (the far side of a tilted view), so it gets more pixels
    m_Tex3DScale = 1;
    if(m_Mode == MAPWIDGET3D)
    {
        m_Tex3DScale = std::max(1,std::min(2,4096/std::max(width,height)));
    }
    RenderTargetMain2D->Resize(width * m_Tex3DScale,height * m_Tex3DScale);
    //the wide outer drawing of the 3D view: the pixels of the window (only made when it is used)
    if(m_Mode == MAPWIDGET3D && m_Terrain.wide_area)
    {
        if(!RenderTarget3DOuter)
        {
            RenderTarget3DOuter = std::shared_ptr<GLMSAARenderTarget>(new GLMSAARenderTarget());
        }
        RenderTarget3DOuter->Resize(width,height);
    }
    return 0;
}


nanogui::Vector2i MapWidget::preferredSize(NVGcontext *ctx) const
{
    return {screenconst()->size()[0],screenconst()->size()[1]};
}

void MapWidget::UpdateCRSManager(NVGcontext *ctx)
{
    //currently we do a n^2 check for all unique crs combos
    //we can make this more efficient by reference counting from layers
    //TODO: or only do this check when there is any change to the crs settings of window/layers
    std::vector<GeoProjection> projs;
    for(int i = 0; i < m_Layers.size(); i++)
    {
        if(m_Layers[i]->IsGeo())
        {
            std::shared_ptr<MapGeoLayer> geol = std::static_pointer_cast<MapGeoLayer>(m_Layers[i]);
            projs.push_back(geol->GetProjection());
        }
    }
    vector_keepuniques(projs);
    m_WorldTransformManager->Update(m_CurrentProjection, projs, BoundingBox(m_MapSpacePosition[0],m_MapSpacePosition[0] + m_MapSpaceSize[0], m_MapSpacePosition[1], m_MapSpacePosition[1] + m_MapSpaceSize[1]));
}

void MapWidget::PrepareMapLayers(NVGcontext *ctx)
{
    for(int i = 0; i < m_Layers.size(); i++)
    {
        if(!m_Layers[i]->IsPrepared())
        {
               m_Layers[i]->OnPrepare(m_WorldTransformManager,m_GraphicsManager->GetResourceManager());
        }
    }

}

void MapWidget::CorrectAspect()
{

    float map_scr_pixwidth = size()[0];
    float map_scr_pixheight = size()[1];
    float map_scr_ratio = map_scr_pixheight/std::max(1.0f,map_scr_pixwidth);

    m_MapSpaceSize[1] = m_MapSpaceSize[0] * map_scr_ratio;
}

GeoWindowState MapWidget::PrepareDrawState2D(bool correct_aspect)
{
    if(correct_aspect)
    {
        CorrectAspect();
    }
    m_CurrentWindowState.legendindex = 0;
    m_CurrentWindowState.projection = m_CurrentProjection;

    //total width and height in CRS units
    m_CurrentWindowState.map_crs_width = m_MapSpaceSize[0];
    m_CurrentWindowState.map_crs_height = m_MapSpaceSize[1];

    nanogui::Vector2f temp_MapSpaceSize = m_MapSpaceSize ;

    m_CurrentWindowState.map_scr_pixwidth = size()[0];
    m_CurrentWindowState.map_scr_pixheight = size()[1];
    m_CurrentWindowState.map_scr_ratio = m_CurrentWindowState.map_scr_pixheight/std::max(1.0f,m_CurrentWindowState.map_scr_pixwidth);

    temp_MapSpaceSize[1] = temp_MapSpaceSize[0] * m_CurrentWindowState.map_scr_ratio;
    //translation of center point of the window
    m_CurrentWindowState.map_crs_translation_x = m_MapSpacePosition[0] + 0.5* temp_MapSpaceSize[0];
    m_CurrentWindowState.map_crs_translation_y = m_MapSpacePosition[1] + 0.5* temp_MapSpaceSize[1];

    //coordinates_ of top left and bottom right corners of the display
    m_CurrentWindowState.map_crs_tlx = m_MapSpacePosition[0];
    m_CurrentWindowState.map_crs_tly = m_MapSpacePosition[1];
    m_CurrentWindowState.map_crs_brx = m_MapSpacePosition[0] + temp_MapSpaceSize[0];
    m_CurrentWindowState.map_crs_bry = m_MapSpacePosition[1] + temp_MapSpaceSize[1];

    return m_CurrentWindowState;
}

void MapWidget::drawGL(NVGcontext *ctx) {
    //nothing to draw before the widget has a size
    if(mSize[0] < 3 || mSize[1] < 3)
    {
        return;
    }
    const nanogui::Screen* screen = this->screen();
    assert(screen);
    nanogui::Vector2f screenSize = screen->size().cast<float>();
    float pixelRatio = screen->pixelRatio();
    nanogui::Vector2i positionInScreen = absolutePosition();
    nanogui::Vector2i size = (mSize.cast<float>() * pixelRatio).cast<int>(),
             imagePosition = (nanogui::Vector2f(positionInScreen[0],
                                       screenSize[1] - positionInScreen[1] -
                                       (float) mSize[1]) * pixelRatio).cast<int>();

    this->m_TargetSize = size;
    Update3D();

    //so, we have our own little domain, lets see what we can do

    glDisable(GL_SCISSOR_TEST);
    //first, our render target, potentially resize, and if needed prepare basic shaders etc..
    CreateOrResizeRenderBuffers();

    UpdateAnimation();

    //prepare layers
    m_LayersMutex.lock();
    m_GraphicsManager->GetResourceManager()->SetNVGContext(ctx);
    PrepareMapLayers(ctx);

    GLint storedViewport[4];
    glGetIntegerv(GL_VIEWPORT, storedViewport);

    RenderTargetMain2D->SetPrimaryAsTarget();
    glad_glViewport(0,0,RenderTargetMain2D->GetWidth(),RenderTargetMain2D->GetHeight());
    if(m_Decorations)
    {
        glad_glClearColor(0.961,0.963,0.966,1.0);
    }else
    {
        glad_glClearColor(m_EmptyColor.r(),m_EmptyColor.g(),m_EmptyColor.b(),1.0);
    }
    glad_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glad_glDisable(GL_DEPTH_TEST);


    //DRAW Main Layers to the render target; in 3D a larger area (the far side of a tilted view) or the whole world (globe)
    bool is3d = m_Mode == MAPWIDGET3D;
    bool globe = is3d && IsGlobe();
    nanogui::Vector2f keep_pos = m_MapSpacePosition, keep_size = m_MapSpaceSize;
    double view_cx = m_MapSpacePosition[0] + 0.5 * m_MapSpaceSize[0];
    double view_cy = m_MapSpacePosition[1] + 0.5 * m_MapSpaceSize[1];
    double view_w = m_MapSpaceSize[0];
    BoundingBox tex_extent;     // the area the mesh covers (web mercator)
    BoundingBox drawn_extent;   // the area that is drawn in the texture (it follows the shape of the window)
    double aspect_hw = (double)(std::max(1,size[1]))/(double)(std::max(1,size[0]));
    GeoWindowState s;
    if(!is3d)
    {
        s = PrepareDrawState2D();
    }else if(globe)
    {
        //the whole world in the texture: wide enough that its height (width times the shape of the window) holds it
        const double e = 20037508.342789;
        double sx = 2.0 * e * std::max(1.0,1.0/aspect_hw);
        double sy = sx * aspect_hw;
        m_MapSpacePosition = nanogui::Vector2f({(float)(-0.5 * sx),(float)(-0.5 * sy)});
        m_MapSpaceSize = nanogui::Vector2f({(float)(sx),(float)(sy)});
        s = PrepareDrawState2D(false);
        tex_extent = BoundingBox(-e,e,-e,e);
    }else
    {
        //the far side of the tilted view needs more of the map
        double f = 1.0 + 2.0 * std::sin(m_Pitch * M_PI/180.0);
        double h = std::max(m_MapSpaceSize[0],m_MapSpaceSize[1]) * f;
        double sx = h * std::max(1.0,1.0/aspect_hw);
        double sy = sx * aspect_hw;
        m_MapSpacePosition = nanogui::Vector2f({(float)(view_cx - 0.5 * sx),(float)(view_cy - 0.5 * sy)});
        m_MapSpaceSize = nanogui::Vector2f({(float)(sx),(float)(sy)});
        s = PrepareDrawState2D(false);
        tex_extent = BoundingBox(view_cx - 0.5 * h,view_cx + 0.5 * h,view_cy - 0.5 * h,view_cy + 0.5 * h);
    }
    //the wide outer drawing of the 3D view (a tilted view, not the globe): the land beyond the detailed area, three
    //times as far each way at the pixels of the window, drawn on a second mesh around the first (setting Terrain3DWide)
    bool wide = is3d && !globe && m_Terrain.wide_area && RenderTarget3DOuter;
    GeoWindowState so;
    m_Outer3D = false;
    //the transformations of the projections of the layers for the area that is drawn: in 3D that is the larger area
    //of the texture (with the area of the window, layers in another projection were stretched from its edge); with
    //the wide drawing its area, which holds the detailed one
    if(wide)
    {
        const double K = 3.0;
        nanogui::Vector2f in_pos = m_MapSpacePosition, in_size = m_MapSpaceSize;
        double osx = (double)(in_size[0]) * K, osy = (double)(in_size[1]) * K;
        m_MapSpacePosition = nanogui::Vector2f({(float)(view_cx - 0.5 * osx),(float)(view_cy - 0.5 * osy)});
        m_MapSpaceSize = nanogui::Vector2f({(float)(osx),(float)(osy)});
        so = PrepareDrawState2D(false);
        so.cascade = true;
        UpdateCRSManager(ctx);
        m_DrawnExtentOuter = BoundingBox(std::min(so.map_crs_tlx,so.map_crs_brx),std::max(so.map_crs_tlx,so.map_crs_brx),std::min(so.map_crs_tly,so.map_crs_bry),std::max(so.map_crs_tly,so.map_crs_bry));
        m_OuterMeshExt = BoundingBox(view_cx - 0.5 * K * tex_extent.GetSizeX(),view_cx + 0.5 * K * tex_extent.GetSizeX(),view_cy - 0.5 * K * tex_extent.GetSizeY(),view_cy + 0.5 * K * tex_extent.GetSizeY());
        m_MapSpacePosition = in_pos;
        m_MapSpaceSize = in_size;
        PrepareDrawState2D(false);
    }else
    {
        UpdateCRSManager(ctx);
    }
    if(is3d)
    {
        //the drawing has more pixels than the window
        s.map_scr_pixwidth *= m_Tex3DScale;
        s.map_scr_pixheight *= m_Tex3DScale;
        //what the 2D drawing really covers (its height follows the window)
        drawn_extent = BoundingBox(std::min(s.map_crs_tlx,s.map_crs_brx),std::max(s.map_crs_tlx,s.map_crs_brx),std::min(s.map_crs_tly,s.map_crs_bry),std::max(s.map_crs_tly,s.map_crs_bry));
    }
    if(wide)
    {
        // first, so the tiles of the detailed drawing are asked for first
        RenderTarget3DOuter->SetPrimaryAsTarget();
        glad_glViewport(0,0,RenderTarget3DOuter->GetWidth(),RenderTarget3DOuter->GetHeight());
        if(m_Decorations)
        {
            glad_glClearColor(0.961,0.963,0.966,1.0);
        }else
        {
            glad_glClearColor(m_EmptyColor.r(),m_EmptyColor.g(),m_EmptyColor.b(),1.0);
        }
        glad_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glad_glDisable(GL_DEPTH_TEST);
        so.map_scr_pixwidth = (float)(RenderTarget3DOuter->GetWidth());
        so.map_scr_pixheight = (float)(RenderTarget3DOuter->GetHeight());
        Draw2DToRenderTarget(ctx,so,RenderTarget3DOuter);
        RenderTargetMain2D->SetPrimaryAsTarget();
        glad_glViewport(0,0,RenderTargetMain2D->GetWidth(),RenderTargetMain2D->GetHeight());
        m_Outer3D = true;
    }
    if(CompareDrawn())
    {
        // a comparison: A and B drawn apart, or the difference of two rasters over the map
        DrawCompare2D(ctx,s);
    }else
    {
        Draw2DToRenderTarget(ctx, s);
    }
    if(is3d)
    {
        //the state of the window is the 2D view again (cursor position, zoom, drawing of areas)
        m_MapSpacePosition = keep_pos;
        m_MapSpaceSize = keep_size;
        PrepareDrawState2D();
    }

    m_LayersMutex.unlock();






    RenderTargetMain2D->SetDefaultTarget();
    if(is3d)
    {
        m_DrawnExtent3D = drawn_extent;
        Draw3DComposite(tex_extent,view_cx,view_cy,view_w,globe,imagePosition[0],imagePosition[1],size[0],size[1]);
        glViewport(storedViewport[0], storedViewport[1],storedViewport[2], storedViewport[3]);
        return;
    }
    double ratio = this->screen()->pixelRatio();
    //opengl counts from the bottom of the window
    glad_glViewport(imagePosition[0],imagePosition[1],size[0],size[1]);

    glad_glDisable(GL_DEPTH_TEST);

    if(CompareDrawn() && m_Compare.mode != FHCMP_DIFF && RenderTargetCompareB)
    {
        // A and B together: swipe, lens or side by side
        CompositeCompare(imagePosition[0],imagePosition[1],size[0],size[1]);
    }else
    {
    glad_glDisable(GL_DEPTH_TEST);
    // bind shader
    glad_glUseProgram(m_GraphicsManager->GetResourceManager()->GetCopyShader()->m_program);
    // get uniform locations
    int mat_loc = glad_glGetUniformLocation(m_GraphicsManager->GetResourceManager()->GetCopyShader()->m_program,"matrix");
    int tex_loc = glad_glGetUniformLocation(m_GraphicsManager->GetResourceManager()->GetCopyShader()->m_program,"tex");
    // bind texture
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glUniform1i(tex_loc,0);
    glad_glBindTexture(GL_TEXTURE_2D,RenderTargetMain2D->GetTexture());
    // set project matrix
    glad_glUniformMatrix4fv(mat_loc,1,GL_FALSE,g_unitmatrix);
    // now render stuff
    glad_glBindVertexArray(m_GraphicsManager->GetResourceManager()->GetUnitQuad()->m_vao);
    glad_glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);
    }

    glad_glEnable(GL_DEPTH_TEST);


    glViewport(storedViewport[0], storedViewport[1],
               storedViewport[2], storedViewport[3]);

    //potentially destroy layers
    m_LayersMutex.lock();



    //remove layers if needed

    for(size_t k = m_Layers.size(); k > 0; k--)
    {
        size_t i = k - 1;
        if(m_Layers[i] && m_Layers[i]->IsRemoveRequired())
        {
            m_Layers[i]->OnDestroy(s,m_WorldTransformManager,m_GraphicsManager->GetResourceManager());
            m_Layers.erase(m_Layers.begin()+i);
        }
    }


    m_LayersMutex.unlock();


    //DRAW UI, directly to primary buffer
    float screen_ratio = this->screen()->pixelRatio();
    DrawUI2D(ctx, size[0]/screen_ratio, size[1]/screen_ratio);

    //DRAW Post process effects, to POST Buffer

    //blit to screen




}

void MapWidget::DrawUI2D(NVGcontext *ctx, float sizex, float sizey)
{

    float uiscale = 0.75*m_UIScale;

    float text_size = std::max(1.0, uiscale * MAPWIDGET_UI_DEFAULT_TEXT_SIZE);
    this->setFontSize(text_size);
    float border_margin = std::max(1.0,uiscale * MAPWIDGET_UI_DEFAULT_BORDER_MARGIN);
    float tick_size = std::max(1.0,uiscale * MAPWIDGET_UI_DEFAULT_TICK_SIZE);
    float tick_margin = std::max(1.0f,uiscale * 2.0f);
    float bottom_line_thickness = std::max(1.0f,uiscale * 2.0f);
    float text_margin = std::max(1.0f,uiscale * 1.5f);
    float tick_length = std::max(1.0,uiscale  * MAPWIDGET_UI_DEFAULT_TICK_SIZE);
    float tick_density = MAPWIDGET_UI_DEFAULT_TICK_COUNT;
    float legend_margin = std::max(1.0,uiscale  * MAPWIDGET_UI_DEFAULT_LEGEND_MARGIN);
    float border_size = std::max(1.0,uiscale * MAPWIDGET_UI_DEFAULT_BORDER_SIZE);
    float gridline_opacity = MAPWIDGET_UI_DEFAULT_GRIDLINE_OPACITY;
    float gridline_size = std::max(1.0,uiscale  * MAPWIDGET_UI_DEFAULT_GRIDLINE_SIZE);

    //do we have a title?

    //do we have a legend?


    float legend_size = 0.0;

    float basebar_height = text_size + text_margin + text_margin + 4;
    float margin_bottom = tick_length + tick_margin + tick_margin + text_size + text_margin + bottom_line_thickness;
    float margin_top = tick_length + tick_margin + tick_margin + text_size + text_margin;
    float margin_left = tick_length + tick_margin + tick_margin + text_size + text_margin;
    float margin_right = tick_length + tick_margin + tick_margin + text_size + text_margin;


    if(!m_Decorations)
    {
        //the map fills the widget, the application draws the controls (scale, zoom, attribution)
        DrawLegend(ctx);
        DrawSampleInfo(ctx);
        return;
    }

    DrawEdgeBackGround(ctx, sizex,sizey, text_size, text_margin, margin_bottom, margin_top, margin_left, margin_right);
    DrawBorder(ctx, sizex,sizey, margin_bottom, margin_top, margin_left, margin_right,border_size);

    //Get Vertical and horizontal tick coordinates
    //first define map coordinates without the margins on all sides
    double sizex_nomargin = m_MapSpaceSize[0] -((margin_left + margin_right)/std::max(1.0,(double)sizex));
    double sizey_nomargin = m_MapSpaceSize[1] -((margin_bottom + margin_top)/std::max(1.0,(double)sizey));
    double posy_nomargin = m_MapSpacePosition[1] + (margin_top/std::max(1.0,(double)sizey))*m_MapSpaceSize[1];
    double posx_nomargin = m_MapSpacePosition[0] + (margin_left/std::max(1.0,(double)sizex))*m_MapSpaceSize[0];
    std::vector<std::pair<float,int>> ticks_x = GetTicks(ctx, posx_nomargin,posx_nomargin + sizex_nomargin,margin_left,sizex-margin_right - margin_left, tick_density);
    std::vector<std::pair<float,int>> ticks_y = GetTicks(ctx, posy_nomargin + sizey_nomargin,posy_nomargin,margin_top, sizey - margin_bottom -margin_top, tick_density);

    DrawTicks(ctx, ticks_x, ticks_y,sizex, sizey,margin_bottom, margin_top, margin_left, margin_right,tick_size, tick_length,text_size, text_margin);

    DrawGridLines(ctx);
    DrawAxesLabels(ctx);

    DrawBaseBar(ctx, basebar_height,sizex,sizey, text_size, text_margin, margin_bottom, margin_top, margin_left, margin_right);

    DrawLegend(ctx);

    DrawNorthArrow(ctx);
    DrawCRSShort(ctx);

    DrawSampleInfo(ctx);

    DrawDebugInfo(ctx);

}

std::vector<std::pair<float,int>> MapWidget::GetTicks(NVGcontext *ctx,float maprange_min, float maprange_max, int screenpix_min, int screenpix_max, float tick_density )
{
    std::vector<std::pair<float,int>> res;

    double dx = std::fabs(maprange_max - maprange_min);

    double rsgn = 1.0;
    if(maprange_max - maprange_min < 0.0)
    {
        rsgn = -1.0;
    }
    //see how many ticks we can fit
    float logterm = std::pow(10.0f,std::floor(log10(dx) + 0.05));
    float dxpowcorr = dx/logterm;
    float dxinterval = 0.0;

    float width = screenpix_max - screenpix_min;
    int nticksx = 0;
    if(dxpowcorr < 2.5 )
    {
        dxinterval = rsgn*0.25*logterm;
        nticksx = std::floor(4.0*dxpowcorr)+ 3;
    }else if(dxpowcorr < 7.5)
    {
        dxinterval = rsgn*0.5*logterm;
        nticksx = std::floor(2.0*dxpowcorr)+ 3;
    }else
    {
        dxinterval = rsgn*1.0*logterm;
        nticksx = std::floor(dxpowcorr) + 3;
    }

    float xtickstart = (std::floor(maprange_min/dxinterval)-1.0f) * dxinterval;
    float pix_start = screenpix_min +  (xtickstart - maprange_min)/(rsgn*std::max(0.00000000001f,std::fabs(maprange_max - maprange_min)));
    for(int i = 0; i < nticksx; i++)
    {
        float xtick = xtickstart + (float)(i) * dxinterval;
        float xpix= pix_start + width * (xtick - maprange_min)/(rsgn*std::max(0.00000000001f,std::fabs(maprange_max - maprange_min)));
        res.push_back(std::pair<float,int>(xtick,xpix));
    }


    return res;
}

void MapWidget::DrawEdgeBackGround(NVGcontext *ctx, float size_x, float size_y, float textsize, float textmargin, float margin_bottom, float margin_top, float margin_left, float margin_right)
{
    float posx = this->position()[0];
    float posy = this->position()[1];

    nvgBeginPath(ctx);
    nvgRect(ctx, posx + 0,posy + 0, size_x, margin_top);
    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,1.0f));
    nvgFill(ctx);

    nvgBeginPath(ctx);
    nvgRect(ctx, posx + 0,posy + size_y-margin_bottom, size_x, margin_bottom);
    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,1.0f));
    nvgFill(ctx);

    nvgBeginPath(ctx);
    nvgRect(ctx, posx + 0,posy + 0, margin_left, size_y);
    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,1.0f));
    nvgFill(ctx);

    nvgBeginPath(ctx);
    nvgRect(ctx, posx + size_x-margin_right,posy + 0, margin_right, size_y);
    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,1.0f));
    nvgFill(ctx);



    //cursor:

    nvgBeginPath(ctx);
    nvgRect(ctx, m_CursorScreenPos[0]-2,m_CursorScreenPos[1]-6,4,12);
    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,0.5f));
    nvgFill(ctx);

    nvgBeginPath(ctx);
    nvgRect(ctx, m_CursorScreenPos[0]-6,m_CursorScreenPos[1]-2,12,4);
    nvgFillColor(ctx, nanogui::Color(1.0f,1.0f,1.0f,0.5f));
    nvgFill(ctx);

    nvgBeginPath(ctx);
    nvgRect(ctx, m_CursorScreenPos[0]-1.5,m_CursorScreenPos[1]-6,3,12);
    nvgFillColor(ctx, nanogui::Color(0.2f,0.2f,0.2f,0.8f));
    nvgFill(ctx);

    nvgBeginPath(ctx);
    nvgRect(ctx, m_CursorScreenPos[0]-6,m_CursorScreenPos[1]-1.5,12,3);
    nvgFillColor(ctx, nanogui::Color(0.2f,0.2f,0.2f,0.8f));
    nvgFill(ctx);

}


std::string MapWidget::SampleInfoText()
{
    std::shared_ptr<UILayer> layer = GetFirstSelectedLayer();
    if(layer)
    {
        std::string name = layer->GetName();
        std::vector<std::pair<std::string,std::string>> info = layer->SampleInfo(LSMVector2(m_MapCursorPosition.x(),m_MapCursorPosition.y()));
        std::string xstr = to_string_with_precision<double>(m_MapCursorPosition.x());
        std::string ystr = to_string_with_precision<double>(m_MapCursorPosition.y());
        std::string ret = name + " ("+ xstr+","+ ystr + ")";
        for(auto p : info)
        {
            ret = ret + " "+ p.first;
            ret = ret + " : " + p.second;
        }
        return ret;
    }else
    {
        std::string xstr = to_string_with_precision<double>(m_MapCursorPosition.x());
        std::string ystr = to_string_with_precision<double>(m_MapCursorPosition.y());
        std::string ret = " ("+ xstr+","+ ystr + ")";
        return ret;
    }

    return "<shift> to sample";
}


void MapWidget::DrawBorder(NVGcontext *ctx, float size_x, float size_y, float margin_bottom, float margin_top, float margin_left, float margin_right, float thickness)
{
    float posx = this->position()[0];
    float posy = this->position()[1];

    nvgBeginPath(ctx);
    nvgStrokeWidth(ctx, thickness);
    nvgRect(ctx, posx + margin_left,posy + margin_top, size_x - margin_right-margin_left, size_y - margin_bottom - margin_top);
    nvgStrokeColor(ctx, mTheme->mBorderLight);
    nvgStroke(ctx);

}
void MapWidget::DrawTicks(NVGcontext *ctx,std::vector<std::pair<float,int>> ticks_x,std::vector<std::pair<float,int>> ticks_y,float size_x, float size_y,float margin_bottom, float margin_top, float margin_left, float margin_right, float thickness, float length, float text_size, float text_margin)
{
    float ratio = screen()->pixelRatio();

    float posx = this->position()[0];
    float posy = this->position()[1];

    nvgFontFace(ctx, "sans");
    nvgFontSize(ctx, fontSize() );

    float end_lasttick = -99999;

    for(int i = 0; i < ticks_x.size(); i++)
    {
        float txpos = posx + margin_left + ticks_x[i].second;
        float typos = posy + size_y - margin_bottom;

        if(txpos > end_lasttick + 2 &&txpos > posx + margin_left && txpos < posx + size_x - margin_right)
        {
            nvgBeginPath(ctx);
            nvgStrokeWidth(ctx, thickness);
            nvgRect(ctx, txpos , typos, thickness, length);
            nvgFillColor(ctx, mTheme->mBorderLight);
            nvgFill(ctx);
        }

        nvgFillColor(ctx, nanogui::Color(0.2f,0.2f,0.2f,1.0f));
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        std::string text =to_string_with_precision(ticks_x[i].first,2);
        float bounds[4];
        nvgTextBoxBounds(ctx, txpos, typos + length + 1, size_x,text.c_str(), nullptr, bounds);

        if(txpos > end_lasttick + 2 && bounds[0] > posx +margin_left && bounds[2] < posx + size_x - 0.25*margin_right)
        {
            nvgText(ctx,txpos - 0.5 *(bounds[2] - bounds[0]), typos + length + 1, text.c_str(), nullptr);

            end_lasttick = bounds[2];
        }


    }

    end_lasttick = -99999;
    for(int i = 0; i < ticks_x.size(); i++)
    {
        float txpos = posx + margin_left + ticks_x[i].second;
        float typos = posy + margin_top;

        if(txpos > end_lasttick + 2 &&txpos > posx + margin_left && txpos < posx + size_x - margin_right)
        {
            nvgBeginPath(ctx);
            nvgStrokeWidth(ctx, thickness);
            nvgRect(ctx, txpos , typos-length, thickness, length);
            nvgFillColor(ctx, mTheme->mBorderLight);
            nvgFill(ctx);
        }

        nvgFillColor(ctx, nanogui::Color(0.2f,0.2f,0.2f,1.0f));
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        std::string text =to_string_with_precision(ticks_x[i].first,2);
        float bounds[4];
        nvgTextBoxBounds(ctx, txpos, typos - length - 1 - text_size, size_x,text.c_str(), nullptr, bounds);

        if(txpos > end_lasttick + 2 && bounds[0] > posx +  margin_left && bounds[2] < posx + size_x - 0.25*margin_right)
        {
            nvgText(ctx,txpos - 0.5 *(bounds[2] - bounds[0]), typos - length - 1 - text_size, text.c_str(), nullptr);

            end_lasttick = bounds[2];
        }


    }

    end_lasttick = -99999;

    for(int i = 0; i < ticks_y.size(); i++)
    {
        float txpos = posx + margin_left ;
        float typos = posy + margin_top + ticks_y[i].second;

        if(typos > end_lasttick + 2 &&typos > posy + margin_top && typos < posy + size_y - margin_bottom)
        {
            nvgBeginPath(ctx);
            nvgStrokeWidth(ctx, thickness);
            nvgRect(ctx, txpos-length, typos, length,thickness);
            nvgFillColor(ctx, mTheme->mBorderLight);
            nvgFill(ctx);
        }



        nvgFillColor(ctx, nanogui::Color(0.2f,0.2f,0.2f,1.0f));
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        std::string text =to_string_with_precision(ticks_y[i].first,2);
        float bounds[4];
        nvgTextBoxBounds(ctx, (typos + length + 1),txpos, size_x,text.c_str(), nullptr, bounds);

        nvgSave(ctx);
        nvgRotate(ctx,270 * M_PI/180.0);

        if(typos > end_lasttick + 2 && bounds[0] > posy +  2.0 * margin_top && bounds[2] < posy + size_y - 0.5*margin_bottom)
        {
            nvgText(ctx, -(typos + length + 1),txpos - length - text_margin - text_size, text.c_str(), nullptr);

            end_lasttick = bounds[2];
        }

        nvgRotate(ctx,-270 * M_PI/180.0);
        nvgRestore(ctx);
    }

    end_lasttick = -99999;
    for(int i = 0; i < ticks_y.size(); i++)
    {
        float txpos = posx + size_x - margin_right ;
        float typos = posy + margin_top + ticks_y[i].second;

        if(typos > end_lasttick + 2 &&typos > posy + margin_top && typos < posy + size_y - margin_bottom)
        {
            nvgBeginPath(ctx);
            nvgStrokeWidth(ctx, thickness);
            nvgRect(ctx, txpos, typos, length,thickness);
            nvgFillColor(ctx, mTheme->mBorderLight);
            nvgFill(ctx);
        }


        nvgFillColor(ctx, nanogui::Color(0.2f,0.2f,0.2f,1.0f));
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);
        std::string text =to_string_with_precision(ticks_y[i].first,2);
        float bounds[4];

        nvgTextBoxBounds(ctx, (typos + length + 1),txpos, size_x,text.c_str(), nullptr, bounds);

        nvgSave(ctx);
        nvgRotate(ctx,270 * M_PI/180.0);


        if(typos > end_lasttick + 2 && bounds[0] > posy +  2.0 * margin_top && bounds[2] < posy + size_y - 0.5*margin_bottom)
        {
            nvgText(ctx, -(typos + length + 1 ),txpos + length + text_margin, text.c_str(), nullptr);

            end_lasttick = bounds[2];
        }

        nvgRotate(ctx,-270 * M_PI/180.0);
        nvgRestore(ctx);
    }

}

void MapWidget::DrawBaseBar(NVGcontext *ctx, float bb_h, float size_x, float size_y, float textsize, float textmargin, float margin_bottom, float margin_top, float margin_left, float margin_right)
{

    float posx = this->position()[0];
    float posy = this->position()[1];

    ///////////////////////////
    /// background
    ///////////////////////////

    //nvgBeginPath(ctx);
    //nvgRect(ctx, posx + 0,posy + size_y-(bb_h), size_x, bb_h);
    //nvgFillColor(ctx, nanogui::Color(0.1f,0.1f,0.1f,1.0f));
    //nvgFill(ctx);



}

void MapWidget::DrawGridLines(NVGcontext *ctx)
{


}
void MapWidget::DrawAxesLabels(NVGcontext *ctx)
{


}

void MapWidget::DrawLegend(NVGcontext *ctx)
{


}

void MapWidget::DrawNorthArrow(NVGcontext *ctx)
{


}
void MapWidget::DrawCRSShort(NVGcontext *ctx)
{


}

void MapWidget::DrawSampleInfo(NVGcontext *ctx)
{


}

void MapWidget::DrawDebugInfo(NVGcontext *ctx)
{


}


/// Handle a mouse motion event (default implementation: propagate to children)
bool MapWidget::mouseMotionEvent(const nanogui::Vector2i &p, const nanogui::Vector2i &rel, int button, int modifiers)
{
    m_CursorScreenPos = p;

    //calculate geo cursor position in screen

    float ratio = screen()->pixelRatio();

    nanogui::Vector2i sizesc = size();
    m_MapCursorPosition = m_MapSpacePosition + nanogui::Vector2f({m_MapSpaceSize[0] * (CompareDrawX((double)(p[0] - mPos.x()))/(double)sizesc[0]),m_MapSpaceSize[1] * (1.0-((double)(p[1]-mPos.y())/(double)sizesc[1]))});
    return true;
}

/// Handle a mouse drag event (default implementation: do nothing)
bool MapWidget::mouseDragEvent(const nanogui::Vector2i &p, const nanogui::Vector2i &rel, int button, int modifiers)
{
    if(!m_Interactive)
    {
        return true;
    }
    if(m_LeftDragBlocked && (button & (1 << GLFW_MOUSE_BUTTON_LEFT)))
    {
        return true;
    }
    FinishZoom();

    //the right mouse button (or ctrl) turns and tilts the view; the 2D map becomes the 3D view when it does: dragged up
    //or sideways (not down: it lies flat already), a little more than a hand that shakes
    if((button & (1 << GLFW_MOUSE_BUTTON_RIGHT)) || (modifiers & GLFW_MOD_CONTROL))
    {
        if(m_Mode == MAPWIDGET3D)
        {
            Turn(rel[0],rel[1]);
            return true;
        }
        if(m_TurnAllowed)
        {
            m_TurnDrag[0] += rel[0];
            m_TurnDrag[1] = std::min(0.0f,m_TurnDrag[1] + rel[1]);
            if(m_TurnDrag[1] < -6.0f || std::fabs(m_TurnDrag[0]) > 10.0f) Want3D();
            return true;
        }
    }
    PanPixels(rel[0],rel[1]);
    return true;
}

bool MapWidget::mouseButtonEvent(const nanogui::Vector2i &p, int button, bool down, int modifiers)
{
    m_TurnDrag = nanogui::Vector2f(0.0f,0.0f);
    if(!down) Settle3D();
    return nanogui::GLCanvas::mouseButtonEvent(p,button,down,modifiers);
}

// turns (sideways) and tilts (up and down) the 3D view by a drag; an animation of it ends, the hand leads
void MapWidget::Turn(double dx, double dy)
{
    m_PitchTarget = -1.0;
    m_Leaving3D = false;
    SetBearing(m_Bearing - dx * 0.4);
    SetPitch(m_Pitch - dy * 0.3);
}

// the 2D map is tilted or turned by hand: the 3D view, which follows the hand from there
bool MapWidget::Want3D()
{
    if(m_On3DWanted) m_On3DWanted(true);
    m_PitchTarget = -1.0;
    return m_Mode == MAPWIDGET3D;
}

void MapWidget::Start3D(double pitch, bool animate)
{
    m_Leaving3D = false;
    if(m_Mode != MAPWIDGET3D)
    {
        m_Mode = MAPWIDGET3D;
        m_CamValid = false;
        m_Last3DTime = glfwGetTime();
        m_Pitch = m_Bearing = m_Rise3D = m_Relief = 0.0;
    }
    m_PitchTarget = pitch;
    if(!animate)
    {
        SetPitch(pitch);
        m_PitchTarget = -1.0;
        m_Rise3D = m_Relief = 1.0;
    }
}

void MapWidget::End3D()
{
    m_Mode = MAPWIDGET2D;
    m_Leaving3D = false;
    m_CamValid = false;
}

// left almost flat and straight: on to the 2D map
void MapWidget::Settle3D()
{
    const double turned = std::min(m_Bearing,360.0 - m_Bearing);
    if(m_Mode == MAPWIDGET3D && m_PitchTarget < 0.0 && m_Pitch < 8.0 && turned < 12.0) Leave3D();
}

// the transitions, once a frame
void MapWidget::Update3D()
{
    const double now = glfwGetTime(), dt = std::max(0.0,std::min(0.1,now - m_Last3DTime));
    m_Last3DTime = now;
    // (the fingers do not say that they are gone)
    if(m_Touch.last > 0.0 && now - m_Touch.last > 0.25)
    {
        m_Touch = {};
        Settle3D();
    }
    if(m_Mode != MAPWIDGET3D) return;
    const double step = dt/0.35, ease = 1.0 - std::exp(-dt/0.08);
    if(m_Leaving3D)
    {
        const double b = m_Bearing > 180.0? m_Bearing - 360.0 : m_Bearing;
        SetPitch(m_Pitch * (1.0 - ease));
        SetBearing(b * (1.0 - ease));
        m_Rise3D = std::max(0.0,m_Rise3D - step);
        if(m_Pitch < 0.03 && std::fabs(b) < 0.03 && m_Rise3D <= 0.0)
        {
            if(m_On3DWanted) m_On3DWanted(false);
            else End3D();
        }
        return;
    }
    m_Rise3D = std::min(1.0,m_Rise3D + step);
    if(m_PitchTarget >= 0.0)
    {
        SetPitch(m_Pitch + (m_PitchTarget - m_Pitch) * ease);
        if(std::fabs(m_Pitch - m_PitchTarget) < 0.05) m_PitchTarget = -1.0;
    }
    if(m_Terrain.Has() && m_HeightTex != 0) m_Relief = std::min(1.0,m_Relief + step);
}

void MapWidget::FinishZoom()
{
    //a zoom that is still easing in is finished at once, not dropped: the map moves on from where the zoom goes, and
    //the zoom of every step that was still to come would otherwise be lost
    if(m_Animating)
    {
        m_MapSpacePosition = m_TargetSpacePosition;
        m_MapSpaceSize = m_TargetSpaceSize;
        m_Animating = false;
    }
}

void MapWidget::PanPixels(double relx, double rely)
{
    float ratio = screen()->pixelRatio();
    if(m_Mode == MAPWIDGET3D)
    {
        //move along the turned view
        double b = m_Bearing * M_PI/180.0;
        double sx = m_MapSpaceSize[0]/std::max(1.0,(double)m_TargetSize[0]) * ratio;
        //on the screen right is (cos b, -sin b) on the map and up is (sin b, cos b); the ground under a tilted view
        //moves more per pixel up and down
        double tilt = std::min(3.0,1.0/std::max(0.2,std::cos(m_Pitch * M_PI/180.0)));
        double dx = relx * sx, dy = -rely * sx * tilt;
        double rx = dx * std::cos(b) + dy * std::sin(b);
        double ry = -dx * std::sin(b) + dy * std::cos(b);
        if(IsGlobe())
        {
            //on the globe a pixel is more ground near the edges, keep it simple: same as the center
            rx *= 1.0;
        }
        m_MapSpacePosition = m_MapSpacePosition - nanogui::Vector2f({(float)(rx),(float)(ry)});
        const double e = 20037508.342789;
        m_MapSpacePosition[1] = (float)(std::max(-e,std::min(e - m_MapSpaceSize[1],(double)m_MapSpacePosition[1])));
        return;
    }
    //get coordinates per pixel
    double scalex = m_MapSpaceSize[0]/std::max(1.0,(double)m_TargetSize[0]);
    double scaley = m_MapSpaceSize[1]/std::max(1.0,(double)m_TargetSize[1]);

    //get coordinate relative movement
    double movx = ratio*scalex * relx;
    double movy = ratio*scaley * rely;

    //move window range
    m_MapSpacePosition = m_MapSpacePosition - nanogui::Vector2f({(float)(movx),(float)(-movy)});
}

void MapWidget::TouchGesture(double px, double py, double dx, double dy, double scale, double rotate)
{
    if(!m_Interactive || !std::isfinite(scale) || scale <= 0.0)
    {
        return;
    }
    FinishZoom();
    const double now = glfwGetTime();
    if(now - m_Touch.last > 0.25) m_Touch = {};
    m_Touch.last = now;
    if(m_Mode != MAPWIDGET3D && m_TurnAllowed)
    {
        //the 2D map: a clear twist, or both fingers going up together without spreading, turns or tilts it
        m_Touch.dx += dx;
        m_Touch.dy += dy;
        m_Touch.zoom += std::log(scale);
        m_Touch.rotate += rotate;
        const bool twist = std::fabs(m_Touch.rotate) > 15.0;
        const bool up = m_Touch.dy < -24.0 && std::fabs(m_Touch.dx) < -0.4 * m_Touch.dy && std::fabs(m_Touch.zoom) < 0.05;
        if(twist || up) Want3D();
    }
    if(m_Mode == MAPWIDGET3D)
    {
        //zoom around the center of the view, turn with the twist, and the drag of both fingers as the right button
        if(std::fabs(scale - 1.0) > 1e-6)
        {
            ZoomAt(1.0/scale,0.5 * size()[0],0.5 * size()[1],false);
        }
        Turn(dx + rotate/0.4,dy);
        return;
    }
    //a flat map: the place under the fingers stays under them, it moves with them and zooms around them
    PanPixels(dx,dy);
    if(std::fabs(scale - 1.0) > 1e-6)
    {
        ZoomAt(1.0/scale,CompareDrawX(px),py,false);
    }
}

/// Handle a mouse enter/leave event (default implementation: record this fact, but do nothing)
bool MapWidget::mouseEnterEvent(const nanogui::Vector2i &p, bool enter){

    return true;
}

/// Handle a mouse scroll event (default implementation: propagate to children)
bool MapWidget::scrollEvent(const nanogui::Vector2i &p, const nanogui::Vector2f &rel){

    if(!m_Interactive)
    {
        return true;
    }
    //zoom around the cursor, smoothly: one step of the wheel is 20 percent
    double factor = std::max(0.01,std::min(100.0,std::pow(0.8,(double)rel[1])));
    double px = CompareDrawX((double)(p[0] - mPos.x())), py = (double)(p[1] - mPos.y());
    if(Is3DView())
    {
        //the ground under the cursor, as a pixel of the flat map around the same center: zooming around it keeps it under
        //the cursor of the tilted view too (far away, near the horizon, and on the globe: around the center)
        const double w = size()[0], h = size()[1];
        double x,y;
        const bool ground = !m_CamCurved && ScreenToMapView(px,py,x,y) && MapToScreen(x,y,px,py) && std::fabs(px - 0.5 * w) < w && std::fabs(py - 0.5 * h) < w;
        if(!ground)
        {
            px = 0.5 * w;
            py = 0.5 * h;
        }
    }
    ZoomAt(factor,px,py,true);
    return true;
}

bool MapWidget::ScreenToMap(double px, double py, double & x, double & y) const
{
    double w = std::max(1,size()[0]);
    double h = std::max(1,size()[1]);
    double sy = (double)m_MapSpaceSize[0] * h/w;
    px = CompareDrawX(px);
    x = m_MapSpacePosition[0] + m_MapSpaceSize[0] * (px/w);
    y = m_MapSpacePosition[1] + sy * (1.0 - py/h);
    return true;
}

bool MapWidget::MapToScreen(double x, double y, double & px, double & py) const
{
    double w = std::max(1,size()[0]);
    double h = std::max(1,size()[1]);
    double sy = (double)m_MapSpaceSize[0] * h/w;
    if(m_MapSpaceSize[0] == 0.0f || sy == 0.0)
    {
        return false;
    }
    px = (x - m_MapSpacePosition[0])/m_MapSpaceSize[0] * w;
    py = (1.0 - (y - m_MapSpacePosition[1])/sy) * h;
    // side by side: the place in the left pane
    if(ComparePane(px) >= 0)
    {
        px -= 0.25 * w;
    }
    return true;
}

// the point of the 3D view of a point of the map (with its terrain height)
void MapWidget::CamPoint(double x, double y, double h, double * p) const
{
    const double R = 6378137.0;
    double dh = (h - m_CamHC) * m_CamExag;
    // on the flat plane: heights are meters on the ground (the map is mercator, scaled by kscale)
    p[0] = (x - m_CamCX) * m_CamK;
    p[1] = (y - m_CamCY) * m_CamK;
    p[2] = dh/R;
    if(m_CamCurved)
    {
        const double flat[3] = {p[0],p[1],p[2]};
        double lon = x/R, lat = 2.0 * std::atan(std::exp(y/R)) - M_PI * 0.5;
        double dl = lon - m_CamLon0, lat0 = m_CamLat0;
        p[0] = std::cos(lat) * std::sin(dl);
        p[1] = std::cos(lat0) * std::sin(lat) - std::sin(lat0) * std::cos(lat) * std::cos(dl);
        p[2] = std::sin(lat0) * std::sin(lat) + std::cos(lat0) * std::cos(lat) * std::cos(dl);
        for(int i = 0; i < 3; i++) p[i] *= 1.0 + dh/R;
        p[2] -= 1.0;
        for(int i = 0; i < 3; i++) p[i] = flat[i] + (p[i] - flat[i]) * m_CamRise;
    }
}

bool MapWidget::MapToScreenView(double x, double y, double & px, double & py) const
{
    if(!Is3DView())
    {
        return MapToScreen(x,y,px,py);
    }
    float h = m_Terrain.HeightAt(x,y);
    double p[3];
    CamPoint(x,y,std::isfinite(h)? h : m_CamHC,p);
    const float * m = m_CamMVP;
    double cxp = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
    double cyp = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
    double cwp = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
    if(cwp <= 1e-12)
    {
        return false;
    }
    // the far side of the globe is not on the screen
    if(m_CamCurved && m_CamRise > 0.5 && p[2] + 1.0 < 0.0)
    {
        return false;
    }
    double w = std::max(1,size()[0]), hgt = std::max(1,size()[1]);
    px = (cxp/cwp * 0.5 + 0.5) * w;
    py = (1.0 - (cyp/cwp * 0.5 + 0.5)) * hgt;
    return true;
}

// the inverse of a 4 x 4 matrix (column major), false when it has none
static bool FHMat4Inverse(const float * a, double * inv)
{
    double m[4][8];
    for(int r = 0; r < 4; r++)
    {
        for(int c = 0; c < 4; c++) m[r][c] = a[c * 4 + r];
        for(int c = 0; c < 4; c++) m[r][4 + c] = r == c? 1.0 : 0.0;
    }
    for(int c = 0; c < 4; c++)
    {
        int piv = c;
        for(int r = c + 1; r < 4; r++) if(std::fabs(m[r][c]) > std::fabs(m[piv][c])) piv = r;
        if(std::fabs(m[piv][c]) < 1e-300) return false;
        for(int k = 0; k < 8; k++) std::swap(m[c][k],m[piv][k]);
        double d = m[c][c];
        for(int k = 0; k < 8; k++) m[c][k] /= d;
        for(int r = 0; r < 4; r++)
        {
            if(r == c) continue;
            double f = m[r][c];
            for(int k = 0; k < 8; k++) m[r][k] -= f * m[c][k];
        }
    }
    for(int r = 0; r < 4; r++) for(int c = 0; c < 4; c++) inv[c * 4 + r] = m[r][4 + c];
    return true;
}

bool MapWidget::ScreenToMapView(double px, double py, double & x, double & y) const
{
    // (while the view rises out of the 2D map or sinks back, for a moment, the nearest of the two)
    if(!Is3DView() || m_CamRise < (m_CamCurved? 0.5 : 0.02))
    {
        return ScreenToMap(px,py,x,y);
    }
    double inv[16];
    if(!FHMat4Inverse(m_CamMVP,inv))
    {
        return false;
    }
    double w = std::max(1,size()[0]), hgt = std::max(1,size()[1]);
    double nx = px/w * 2.0 - 1.0, ny = (1.0 - py/hgt) * 2.0 - 1.0;
    auto unproject = [&](double nz, double * o)
    {
        double v[4] = {nx,ny,nz,1.0};
        double r[4];
        for(int i = 0; i < 4; i++) r[i] = inv[i] * v[0] + inv[4 + i] * v[1] + inv[8 + i] * v[2] + inv[12 + i] * v[3];
        for(int i = 0; i < 3; i++) o[i] = r[i]/r[3];
    };
    double a[3], b[3];
    unproject(-1.0,a);
    unproject(1.0,b);
    double d[3] = {b[0] - a[0],b[1] - a[1],b[2] - a[2]};
    const double R = 6378137.0;
    if(m_CamCurved)
    {
        //the globe: the unit sphere around (0,0,-1)
        double o[3] = {a[0],a[1],a[2] + 1.0};
        double A = d[0] * d[0] + d[1] * d[1] + d[2] * d[2], B = 2.0 * (o[0] * d[0] + o[1] * d[1] + o[2] * d[2]), C = o[0] * o[0] + o[1] * o[1] + o[2] * o[2] - 1.0;
        double disc = B * B - 4.0 * A * C;
        if(disc < 0.0) return false;
        double t = (-B - std::sqrt(disc))/(2.0 * A);
        double q[3] = {o[0] + t * d[0],o[1] + t * d[1],o[2] + t * d[2]};
        double lat0 = m_CamLat0;
        double slat = q[1] * std::cos(lat0) + q[2] * std::sin(lat0);
        double lat = std::asin(std::max(-1.0,std::min(1.0,slat)));
        double dl = std::atan2(q[0],q[2] * std::cos(lat0) - q[1] * std::sin(lat0));
        x = (m_CamLon0 + dl) * R;
        y = R * std::log(std::tan(M_PI * 0.25 + 0.5 * std::max(-1.55,std::min(1.55,lat))));
        return true;
    }
    //flat: the ray to the ground, then again with the terrain height there (a few times)
    double zg = 0.0;
    for(int it = 0; it < 6; it++)
    {
        if(std::fabs(d[2]) < 1e-15) return false;
        double t = (zg - a[2])/d[2];
        if(t < 0.0) return false;
        double gx = a[0] + t * d[0], gy = a[1] + t * d[1];
        x = m_CamCX + gx/m_CamK;
        y = m_CamCY + gy/m_CamK;
        float h = m_Terrain.HeightAt(x,y);
        double zn = std::isfinite(h)? (h - m_CamHC) * m_CamExag/6378137.0 : 0.0;
        if(std::fabs(zn - zg) < 1e-9) break;
        zg = zn;
    }
    return true;
}

BoundingBox MapWidget::ViewExtent() const
{
    double w = std::max(1,size()[0]);
    double h = std::max(1,size()[1]);
    double sy = (double)m_MapSpaceSize[0] * h/w;
    return BoundingBox(m_MapSpacePosition[0],m_MapSpacePosition[0] + m_MapSpaceSize[0],m_MapSpacePosition[1],m_MapSpacePosition[1] + sy);
}

double MapWidget::UnitsPerPixel() const
{
    return (double)m_MapSpaceSize[0]/std::max(1,size()[0]);
}

void MapWidget::KeepPlaces(const nanogui::Vector2i & move, const nanogui::Vector2i & new_size)
{
    // (the first layout of the window: there is no map on the screen yet)
    if(size()[0] < 3 || size()[1] < 3) return;
    const double width = size()[0], ratio = (double)(new_size[1])/std::max(1,new_size[0]);
    auto keep = [&](nanogui::Vector2f & pos, nanogui::Vector2f & sz)
    {
        // the position is the lower left corner of the view
        const double unit = sz[0]/width;
        pos[0] += (float)(unit * move[0]);
        pos[1] -= (float)(unit * (move[1] + new_size[1] - size()[1]));
        sz[0] = (float)(unit * new_size[0]);
        sz[1] = (float)(sz[0] * ratio);
    };
    keep(m_MapSpacePosition,m_MapSpaceSize);
    if(m_Animating) keep(m_TargetSpacePosition,m_TargetSpaceSize);
}

void MapWidget::ZoomAt(double factor, double px, double py, bool animate)
{
    //start from the target of an animation that is going on, so quick scrolling adds up
    nanogui::Vector2f pos = m_Animating? m_TargetSpacePosition : m_MapSpacePosition;
    nanogui::Vector2f sz = m_Animating? m_TargetSpaceSize : m_MapSpaceSize;
    double w = std::max(1,size()[0]);
    double h = std::max(1,size()[1]);
    double sy = (double)sz[0] * h/w;
    //not further out than a bit more than the whole world (web mercator), and not closer than a few centimeters
    if(m_CurrentProjection.IsEqualTo(GeoProjection::GetFromEPSG(3857)))
    {
        double maxw = 2.0 * 20037508.342789 * 1.6;
        factor = std::min(factor,maxw/std::max(1e-6,(double)sz[0]));
    }
    factor = std::max(factor,0.05/std::max(1e-9,(double)sz[0]));
    double cx = pos[0] + sz[0] * (px/w);
    double cy = pos[1] + sy * (1.0 - py/h);
    nanogui::Vector2f npos = {(float)(cx + factor * (pos[0] - cx)),(float)(cy + factor * (pos[1] - cy))};
    nanogui::Vector2f nsz = {(float)(sz[0] * factor),(float)(sy * factor)};
    if(!animate)
    {
        m_MapSpacePosition = npos;
        m_MapSpaceSize = nsz;
        m_Animating = false;
        return;
    }
    m_TargetSpacePosition = npos;
    m_TargetSpaceSize = nsz;
    if(!m_Animating)
    {
        m_LastFrameTime = glfwGetTime();
    }
    m_Animating = true;
}

void MapWidget::UpdateAnimation()
{
    if(!m_Animating)
    {
        return;
    }
    double t = glfwGetTime();
    double dt = std::max(0.0,std::min(0.1,t - m_LastFrameTime));
    m_LastFrameTime = t;
    //exponential approach: about 90 percent of the way in 0.15 seconds, the same speed at any frame rate
    double a = 1.0 - std::exp(-dt/0.065);
    //interpolate the size in log space (zooming feels even), and the position so that the zoom center stays fixed
    double s0 = m_MapSpaceSize[0], s1 = m_TargetSpaceSize[0];
    double sn = std::exp(std::log(std::max(1e-30,s0)) + a * (std::log(std::max(1e-30,s1)) - std::log(std::max(1e-30,s0))));
    double f = (std::fabs(s1 - s0) > 1e-30)? (sn - s0)/(s1 - s0) : 1.0;
    f = std::max(0.0,std::min(1.0,f));
    if(std::fabs(s1 - s0) <= 1e-30)
    {
        f = a;
    }
    m_MapSpacePosition = m_MapSpacePosition + (m_TargetSpacePosition - m_MapSpacePosition) * (float)f;
    m_MapSpaceSize = m_MapSpaceSize + (m_TargetSpaceSize - m_MapSpaceSize) * (float)f;
    if(std::fabs(sn - s1) <= std::fabs(s1) * 1e-4)
    {
        m_MapSpacePosition = m_TargetSpacePosition;
        m_MapSpaceSize = m_TargetSpaceSize;
        m_Animating = false;
    }
}

/// Handle a focus change event (default implementation: record the focus status, but do nothing)
bool MapWidget::focusEvent(bool focused){

    return true;
}
/// Handle a keyboard event (default implementation: do nothing)
bool MapWidget::keyboardEvent(int key, int scancode, int action, int modifiers){

    return true;
}

/// Handle text input (UTF-32 format) (default implementation: do nothing)
bool MapWidget::keyboardCharacterEvent(unsigned int codepoint){

    return true;
}

#endif

// --- 3D view ------------------------------------------------------------------------------------------------------------

static const char * s_MapVS3D = R"(#version 330 core
layout(location = 0) in vec2 uv;
uniform mat4 mvp;
uniform vec4 ext;        // extent of the mesh (web mercator): minx, miny, maxx, maxy
uniform vec4 texext;     // extent drawn in the texture
uniform vec2 center_m;   // center of the view (web mercator)
uniform vec2 center_ll;  // longitude and latitude of the center (radians)
uniform float kscale;    // web mercator meters to ground at the center (radians on the unit sphere)
uniform float curved;    // 1: on the globe, 0: on a flat plane (close by), between them: on the way
uniform float worldtex;  // the texture is the whole world
uniform sampler2D htex;  // terrain heights (m) over hext
uniform vec4 hext;
uniform float hon;       // with terrain
uniform float hexag;     // exaggeration of the heights
uniform float hc;        // the height at the center of the view (the view looks at it)
uniform float hclamp;    // the wide outer mesh: beyond the heights their edge (no step where the detailed mesh ends)
out vec2 tuv;
out vec3 wpos;
out vec2 huv;
out vec2 mrel;           // place relative to the center of the view (web mercator)
const float R = 6378137.0;
void main()
{
    float mx = mix(ext.x,ext.z,uv.x);
    float my = mix(ext.y,ext.w,uv.y);
    vec3 p;
    huv = vec2((mx - hext.x)/(hext.z - hext.x),(hext.w - my)/(hext.w - hext.y));
    float h = 0.0;
    mrel = vec2(mx - center_m.x,my - center_m.y);
    if(hon > 0.5 && hclamp > 0.5)
    {
        h = (texture(htex,clamp(huv,0.0,1.0)).r - hc) * hexag;
    }else if(hon > 0.5 && huv.x >= 0.0 && huv.x <= 1.0 && huv.y >= 0.0 && huv.y <= 1.0)
    {
        h = (texture(htex,huv).r - hc) * hexag;
    }
    tuv = vec2((mx - texext.x)/(texext.z - texext.x),(my - texext.y)/(texext.w - texext.y));
    if(curved > 0.0)
    {
        float lon = mx/R;
        float lat = 2.0 * atan(exp(my/R)) - 1.5707963;
        if(worldtex > 0.5)
        {
            //the grid in latitude, so it closes at the poles (beyond the map the edge of the map is used)
            lat = mix(-1.5707963,1.5707963,uv.y);
            float myl = R * log(tan(0.78539816 + 0.5 * clamp(lat,-1.5533430,1.5533430)));
            my = myl;
            tuv = vec2((mx - texext.x)/(texext.z - texext.x),clamp((myl - texext.y)/(texext.w - texext.y),0.0,1.0));
            //beyond the poles of the map: the edge of the map
            float ylo = (-20037508.34 - texext.y)/(texext.w - texext.y), yhi = (20037508.34 - texext.y)/(texext.w - texext.y);
            tuv.y = clamp(tuv.y,ylo + 0.002,yhi - 0.002);
        }
        float dl = lon - center_ll.x;
        float lat0 = center_ll.y;
        //the unit sphere turned so the center of the view is at (0,0,1), then moved to the origin
        p = vec3(cos(lat) * sin(dl),
                 cos(lat0) * sin(lat) - sin(lat0) * cos(lat) * cos(dl),
                 sin(lat0) * sin(lat) + cos(lat0) * cos(lat) * cos(dl) - 1.0);
        p += normalize(p + vec3(0.0,0.0,1.0)) * (h/R);
        //flat, curved or between them (from the 2D map to the globe)
        p = mix(vec3((mx - center_m.x) * kscale,(my - center_m.y) * kscale,h/R),p,curved);
    }else
    {
        p = vec3((mx - center_m.x) * kscale,(my - center_m.y) * kscale,h/R);
    }
    wpos = p;
    gl_Position = mvp * vec4(p,1.0);
}
)";

static const char * s_MapFS3D = R"(#version 330 core
in vec2 tuv;
in vec3 wpos;
in vec2 huv;
in vec2 mrel;
uniform vec4 hole;       // the wide outer mesh: not where the detailed mesh is (relative to the center; none: zero size)
uniform sampler2D tex;
uniform sampler2D htex;
uniform vec4 hext;
uniform float hon;
uniform float hexag;
uniform vec2 htexel;     // size of a height cell (m)
uniform vec3 eye;
uniform vec3 fogcolor;
uniform vec2 fog;        // start and end distance (0: none)
uniform float globe;     // 0: flat, 1: the globe
uniform float worldtex;
uniform float shade;     // the light on the slopes: 0 none (as the 2D map), 1 all
out vec4 color;
void main()
{
    if(hole.z > hole.x && mrel.x > hole.x && mrel.x < hole.z && mrel.y > hole.y && mrel.y < hole.w)
    {
        discard;
    }
    vec4 c = texture(tex,tuv);
    //beyond the drawing (the far edge of a tilted view): the color of the horizon, not the edge of the drawing stretched
    if(worldtex < 0.5)
    {
        vec2 o = max(vec2(0.0),max(-tuv,tuv - 1.0));
        c.rgb = mix(c.rgb,fogcolor,clamp(max(o.x,o.y) * 40.0,0.0,1.0));
    }
    //light on the slopes of the terrain (from the north west)
    if(hon > 0.5 && huv.x > 0.0 && huv.x < 1.0 && huv.y > 0.0 && huv.y < 1.0)
    {
        vec2 ts = 1.0/vec2(textureSize(htex,0));
        float hx = (texture(htex,huv + vec2(ts.x,0.0)).r - texture(htex,huv - vec2(ts.x,0.0)).r)/(2.0 * htexel.x);
        float hy = (texture(htex,huv - vec2(0.0,ts.y)).r - texture(htex,huv + vec2(0.0,ts.y)).r)/(2.0 * htexel.y);
        vec3 n = normalize(vec3(-hx * hexag,-hy * hexag,1.0));
        float l = dot(n,normalize(vec3(-0.6,0.6,0.9)));
        c.rgb *= mix(1.0,clamp(0.62 + 0.45 * l,0.45,1.15),shade);
    }
    if(globe > 0.0)
    {
        //darker toward the edge of the globe
        vec3 n = normalize(wpos + vec3(0.0,0.0,1.0));
        vec3 v = normalize(eye - wpos);
        float l = clamp(dot(n,v),0.0,1.0);
        c.rgb *= mix(1.0,0.55 + 0.45 * pow(l,0.35),globe);
    }
    if(fog.y > 0.0)
    {
        float d = length(eye - wpos);
        c.rgb = mix(c.rgb,fogcolor,smoothstep(fog.x,fog.y,d));
    }
    color = vec4(c.rgb,1.0);
}
)";

// column major 4x4 matrices
static void FHMat4Mul(const float * a, const float * b, float * r)
{
    for(int c = 0; c < 4; c++)
    {
        for(int rr = 0; rr < 4; rr++)
        {
            r[c * 4 + rr] = a[0 * 4 + rr] * b[c * 4 + 0] + a[1 * 4 + rr] * b[c * 4 + 1] + a[2 * 4 + rr] * b[c * 4 + 2] + a[3 * 4 + rr] * b[c * 4 + 3];
        }
    }
}

static void FHPerspective(float fovy, float aspect, float n, float f, float * m)
{
    float t = 1.0f/std::tan(fovy * 0.5f);
    for(int i = 0; i < 16; i++) m[i] = 0.0f;
    m[0] = t/aspect;
    m[5] = t;
    m[10] = (f + n)/(n - f);
    m[11] = -1.0f;
    m[14] = 2.0f * f * n/(n - f);
}

static void FHLookAt(const double * eye, const double * at, const double * up, float * m)
{
    double f[3] = {at[0] - eye[0],at[1] - eye[1],at[2] - eye[2]};
    double fl = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    for(double & x : f) x /= fl;
    double sv[3] = {f[1] * up[2] - f[2] * up[1],f[2] * up[0] - f[0] * up[2],f[0] * up[1] - f[1] * up[0]};
    double sl = std::sqrt(sv[0] * sv[0] + sv[1] * sv[1] + sv[2] * sv[2]);
    for(double & x : sv) x /= std::max(1e-12,sl);
    double u[3] = {sv[1] * f[2] - sv[2] * f[1],sv[2] * f[0] - sv[0] * f[2],sv[0] * f[1] - sv[1] * f[0]};
    float r[16] = {(float)sv[0],(float)u[0],(float)-f[0],0,
                   (float)sv[1],(float)u[1],(float)-f[1],0,
                   (float)sv[2],(float)u[2],(float)-f[2],0,
                   (float)-(sv[0] * eye[0] + sv[1] * eye[1] + sv[2] * eye[2]),
                   (float)-(u[0] * eye[0] + u[1] * eye[1] + u[2] * eye[2]),
                   (float)(f[0] * eye[0] + f[1] * eye[1] + f[2] * eye[2]),1};
    for(int i = 0; i < 16; i++) m[i] = r[i];
}

void MapWidget::Draw3DComposite(const BoundingBox & ext, double cx, double cy, double view_width, bool globe, int vx, int vy, int vw, int vh)
{
    //shader and grid (once)
    if(m_Prog3D == 0)
    {
        m_Prog3D = initShadersFromStrings(s_MapVS3D,s_MapFS3D);
        const int n = 256;
        std::vector<float> v;
        std::vector<unsigned int> idx;
        for(int j = 0; j <= n; j++)
        {
            for(int i = 0; i <= n; i++)
            {
                v.push_back((float)i/n);
                v.push_back((float)j/n);
            }
        }
        for(int j = 0; j < n; j++)
        {
            for(int i = 0; i < n; i++)
            {
                unsigned int a = j * (n + 1) + i, b = a + 1, c = a + n + 1, d = c + 1;
                idx.insert(idx.end(),{a,b,d,a,d,c});
            }
        }
        m_Count3D = (int)(idx.size());
        glad_glGenVertexArrays(1,&m_VAO3D);
        glad_glGenBuffers(1,&m_VBO3D);
        glad_glGenBuffers(1,&m_EBO3D);
        glad_glBindVertexArray(m_VAO3D);
        glad_glBindBuffer(GL_ARRAY_BUFFER,m_VBO3D);
        glad_glBufferData(GL_ARRAY_BUFFER,v.size() * sizeof(float),v.data(),GL_STATIC_DRAW);
        glad_glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,m_EBO3D);
        glad_glBufferData(GL_ELEMENT_ARRAY_BUFFER,idx.size() * sizeof(unsigned int),idx.data(),GL_STATIC_DRAW);
        glad_glEnableVertexAttribArray(0);
        glad_glVertexAttribPointer(0,2,GL_FLOAT,GL_FALSE,2 * sizeof(float),(void*)0);
        glad_glBindVertexArray(0);
    }

    //camera: looks at the center of the view (the origin), tilted by the pitch and turned by the bearing
    //the same camera close by (flat ground) and far away (globe), so zooming out to the globe is seamless
    const double R = 6378137.0;
    float fovy = 36.0f * (float)(M_PI/180.0);
    float aspect = (float)(vw)/(float)(std::max(1,vh));
    double lon0 = cx/R, lat0 = 2.0 * std::atan(std::exp(cy/R)) - M_PI * 0.5;
    double kscale = std::cos(lat0)/R;
    double ang = std::min(14.0,view_width * kscale);
    double dist = std::max(1e-9,0.5 * ang/(aspect * std::tan(fovy * 0.5)));
    bool curved = view_width > 2.0e5;
    double target[3] = {0.0,0.0,0.0};
    double p = m_Pitch * M_PI/180.0, b = m_Bearing * M_PI/180.0;
    //less tilt as more of the globe is in view
    p *= std::max(0.0,std::min(1.0,1.0 - (view_width - 2.0e6)/8.0e6));
    double oy = -dist * std::sin(p), oz = dist * std::cos(p);
    double uy = std::cos(p), uz = std::sin(p);
    double eye[3] = {oy * std::sin(b),oy * std::cos(b),oz};
    double up[3] = {uy * std::sin(b),uy * std::cos(b),uz};
    float proj[16], viewm[16], mvp[16];
    double near_d = dist * 0.02, far_d = curved? dist + 3.0 : dist * 12.0;
    FHPerspective(fovy,aspect,(float)(near_d),(float)(far_d),proj);
    FHLookAt(eye,target,up,viewm);
    FHMat4Mul(proj,viewm,mvp);
    //all that stands up (relief, buildings, fields) rises with the view out of the 2D map (never quite flat: the matrix
    //has an inverse); looking straight down at a flat plane this camera shows exactly the area of the 2D map
    const double rise = Rise3D();
    for(int i = 8; i < 12; i++) mvp[i] *= (float)(std::max(0.01,rise));

    //terrain: heights for the area of the mesh (fetched on a thread, used when they are there)
    bool hon = false;
    double hc = 0.0;
    if(m_Terrain.source != FHTerrain::Off && view_width < 4.0e6)
    {
        m_Terrain.Request(ext);
        FHTerrainGrid g;
        if(m_Terrain.Take(g,m_TerrainSeen))
        {
            if(m_HeightTex == 0) glad_glGenTextures(1,&m_HeightTex);
            glad_glBindTexture(GL_TEXTURE_2D,m_HeightTex);
            glad_glPixelStorei(GL_UNPACK_ALIGNMENT,4);
            glad_glTexImage2D(GL_TEXTURE_2D,0,GL_R32F,g.w,g.h,0,GL_RED,GL_FLOAT,g.z.data());
            glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
            glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
            glad_glBindTexture(GL_TEXTURE_2D,0);
            m_HeightExt = g.ext;
            m_HeightW = g.w;
            m_HeightH = g.h;
        }
        hon = m_HeightTex != 0 && m_Terrain.Has();
        if(hon)
        {
            float hcv = m_Terrain.HeightAt(cx,cy);
            hc = std::isfinite(hcv)? hcv : 0.0;
        }
    }
    float exag = m_Terrain.exaggeration * (float)(m_Relief);
    //the camera of this frame, for points on the screen
    for(int i = 0; i < 16; i++) m_CamMVP[i] = mvp[i];
    m_CamCX = cx; m_CamCY = cy; m_CamK = kscale; m_CamHC = hon? hc : 0.0;
    m_CamLon0 = lon0; m_CamLat0 = lat0; m_CamCurved = curved;
    m_CamExag = hon? exag : 0.0f;
    m_CamRise = rise;
    m_CamValid = true;

    //background: sky close by, space when the globe is in view
    float sky[3] = {0.886f,0.910f,0.937f};
    float space[3] = {0.067f,0.090f,0.137f};
    float t = (float)(std::max(0.0,std::min(1.0,(view_width - 1.0e6)/4.0e6)));
    float bg[3];
    for(int i = 0; i < 3; i++)
    {
        const float far_color = sky[i] + (space[i] - sky[i]) * t;
        bg[i] = m_EmptyColor[i] + (far_color - m_EmptyColor[i]) * (float)(rise);
    }
    glad_glViewport(vx,vy,vw,vh);
    glad_glEnable(GL_SCISSOR_TEST);
    glad_glScissor(vx,vy,vw,vh);
    glad_glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glad_glDepthMask(GL_TRUE);
    glad_glDisable(GL_CULL_FACE);
    glad_glDisable(GL_STENCIL_TEST);
    glad_glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);
    glad_glClearColor(bg[0],bg[1],bg[2],1.0f);
    glad_glClearDepth(1.0);
    glad_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glad_glEnable(GL_DEPTH_TEST);
    glad_glDepthFunc(GL_LESS);
    glad_glDisable(GL_BLEND);

    glad_glUseProgram(m_Prog3D);
    glad_glUniformMatrix4fv(glad_glGetUniformLocation(m_Prog3D,"mvp"),1,GL_FALSE,mvp);
    glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"ext"),(float)ext.GetMinX(),(float)ext.GetMinY(),(float)ext.GetMaxX(),(float)ext.GetMaxY());
    glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"texext"),(float)m_DrawnExtent3D.GetMinX(),(float)m_DrawnExtent3D.GetMinY(),(float)m_DrawnExtent3D.GetMaxX(),(float)m_DrawnExtent3D.GetMaxY());
    glad_glUniform2f(glad_glGetUniformLocation(m_Prog3D,"center_m"),(float)cx,(float)cy);
    glad_glUniform2f(glad_glGetUniformLocation(m_Prog3D,"center_ll"),(float)lon0,(float)lat0);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"kscale"),(float)kscale);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"curved"),curved? (float)(rise) : 0.0f);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"shade"),(float)(rise * m_Relief));
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"worldtex"),globe? 1.0f : 0.0f);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"globe"),curved? (float)(rise) : 0.0f);
    glad_glUniform3f(glad_glGetUniformLocation(m_Prog3D,"eye"),(float)eye[0],(float)eye[1],(float)eye[2]);
    glad_glUniform3f(glad_glGetUniformLocation(m_Prog3D,"fogcolor"),bg[0],bg[1],bg[2]);
    if(p > 0.05 && view_width < 3.0e6)
    {
        glad_glUniform2f(glad_glGetUniformLocation(m_Prog3D,"fog"),(float)(dist * 1.6),(float)(dist * 3.2));
    }else
    {
        glad_glUniform2f(glad_glGetUniformLocation(m_Prog3D,"fog"),0.0f,0.0f);
    }
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glUniform1i(glad_glGetUniformLocation(m_Prog3D,"tex"),0);
    glad_glUniform1i(glad_glGetUniformLocation(m_Prog3D,"htex"),1);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"hon"),hon? 1.0f : 0.0f);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"hexag"),exag);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"hc"),(float)(hc));
    glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"hext"),(float)m_HeightExt.GetMinX(),(float)m_HeightExt.GetMinY(),(float)m_HeightExt.GetMaxX(),(float)m_HeightExt.GetMaxY());
    glad_glUniform2f(glad_glGetUniformLocation(m_Prog3D,"htexel"),(float)(std::cos(lat0) * m_HeightExt.GetSizeX()/std::max(1,m_HeightW)),(float)(std::cos(lat0) * m_HeightExt.GetSizeY()/std::max(1,m_HeightH)));
    glad_glActiveTexture(GL_TEXTURE1);
    glad_glBindTexture(GL_TEXTURE_2D,hon? m_HeightTex : 0);
    glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"hole"),0.0f,0.0f,0.0f,0.0f);
    glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"hclamp"),0.0f);
    //the wide outer drawing on a larger mesh, not where the detailed one is (a little under it, so no gap between them)
    if(m_Outer3D && !globe && RenderTarget3DOuter)
    {
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"ext"),(float)m_OuterMeshExt.GetMinX(),(float)m_OuterMeshExt.GetMinY(),(float)m_OuterMeshExt.GetMaxX(),(float)m_OuterMeshExt.GetMaxY());
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"texext"),(float)m_DrawnExtentOuter.GetMinX(),(float)m_DrawnExtentOuter.GetMinY(),(float)m_DrawnExtentOuter.GetMaxX(),(float)m_DrawnExtentOuter.GetMaxY());
        double hx = 0.49 * ext.GetSizeX(), hy = 0.49 * ext.GetSizeY();
        double ox = ext.GetCenterX() - cx, oy = ext.GetCenterY() - cy;
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"hole"),(float)(ox - hx),(float)(oy - hy),(float)(ox + hx),(float)(oy + hy));
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"hclamp"),1.0f);
        glad_glActiveTexture(GL_TEXTURE0);
        glad_glBindTexture(GL_TEXTURE_2D,RenderTarget3DOuter->GetTexture());
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glad_glEnable(GL_POLYGON_OFFSET_FILL);
        glad_glPolygonOffset(2.0f,8.0f);
        glad_glBindVertexArray(m_VAO3D);
        glad_glDrawElements(GL_TRIANGLES,m_Count3D,GL_UNSIGNED_INT,0);
        glad_glBindVertexArray(0);
        glad_glDisable(GL_POLYGON_OFFSET_FILL);
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"ext"),(float)ext.GetMinX(),(float)ext.GetMinY(),(float)ext.GetMaxX(),(float)ext.GetMaxY());
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"texext"),(float)m_DrawnExtent3D.GetMinX(),(float)m_DrawnExtent3D.GetMinY(),(float)m_DrawnExtent3D.GetMaxX(),(float)m_DrawnExtent3D.GetMaxY());
        glad_glUniform4f(glad_glGetUniformLocation(m_Prog3D,"hole"),0.0f,0.0f,0.0f,0.0f);
        glad_glUniform1f(glad_glGetUniformLocation(m_Prog3D,"hclamp"),0.0f);
    }
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,RenderTargetMain2D->GetTexture());
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
    glad_glBindVertexArray(m_VAO3D);
    glad_glDrawElements(GL_TRIANGLES,m_Count3D,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);
    glad_glUseProgram(0);
    {
        std::vector<std::shared_ptr<UILayer>> layers_copy;
        {
            std::lock_guard<std::mutex> lock(m_LayersMutex);
            layers_copy = m_Layers;
        }
        for(const auto & l : layers_copy)
        {
            if(auto * pmt = dynamic_cast<MapPMTilesLayer *>(l.get()))
            {
                //the buildings (extruded shapes) stand on the terrain
                MapPMTilesLayer::Terrain3D terr;
                if(hon)
                {
                    terr.tex = m_HeightTex;
                    terr.ext[0] = (float)(m_HeightExt.GetMinX()); terr.ext[1] = (float)(m_HeightExt.GetMinY());
                    terr.ext[2] = (float)(m_HeightExt.GetMaxX()); terr.ext[3] = (float)(m_HeightExt.GetMaxY());
                    terr.exaggeration = exag;
                    terr.center_height = (float)(hc);
                }
                pmt->Draw3DExtrusions(mvp, cx, cy, kscale, curved, view_width, terr);
            }else if(auto * vl = dynamic_cast<MapVectorLayer *>(l.get()))
            {
                //vector layers of the user standing up (the style: Extrude3D)
                FHTerrain3DRef terr;
                if(hon)
                {
                    terr.tex = m_HeightTex;
                    terr.ext[0] = m_HeightExt.GetMinX(); terr.ext[1] = m_HeightExt.GetMinY();
                    terr.ext[2] = m_HeightExt.GetMaxX(); terr.ext[3] = m_HeightExt.GetMaxY();
                    terr.exaggeration = exag;
                    terr.center_height = (float)(hc);
                }
                vl->Draw3DExtrusion(mvp, cx, cy, kscale, curved, view_width, terr);
            }
        }
    }
    glad_glDisable(GL_DEPTH_TEST);
    glad_glDisable(GL_SCISSOR_TEST);
}
