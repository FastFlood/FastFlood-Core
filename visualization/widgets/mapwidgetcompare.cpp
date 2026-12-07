// the comparison of maps on the map widget (fhcompare.h): swipe, lens, side by side and the live difference of two
// rasters. The layers are drawn as always (MapWidget::Draw2DToRenderTarget), but in two drawings: A (all layers but
// those only in pane B) and B (all but those only in pane A); the screen gets both through FHCOMPARE_COMPOSITE_FS. For
// the difference the values of the two rasters are drawn into two float targets and FHCOMPARE_DIFF_FS colors their
// difference over the other layers.

#include "mapwidget.h"
#include "../../common/defines.h"
#if FF_HAS_VISUAL

#include "../layers/geo/maprasterlayer.h"
#include "../shaders/utilshaders.h"
#include "GLFW/glfw3.h"

int MapWidget::ComparePane(double px) const
{
    if(!m_Compare.active || m_Compare.mode != FHCMP_SIDE || m_Mode != MAPWIDGET2D)
    {
        return -1;
    }
    double w = std::max(1,size()[0]);
    return px < 0.5 * w? 0 : 1;
}

double MapWidget::CompareDrawX(double px) const
{
    int pane = ComparePane(px);
    if(pane < 0)
    {
        return px;
    }
    double w = std::max(1,size()[0]);
    //(each pane shows the middle half of its drawing: the left pane from w/4, the right pane from w/4 as well)
    return pane == 0? px + 0.25 * w : px - 0.25 * w;
}

// a render target of the size of the 2D drawing (float: the values of a raster)
static void FHCompareTarget(std::shared_ptr<GLMSAARenderTarget> & t, int w, int h, bool r32)
{
    if(!t)
    {
        t = std::shared_ptr<GLMSAARenderTarget>(new GLMSAARenderTarget());
    }
    if(!t->IsCreated())
    {
        if(r32) t->CreateR32(w,h); else t->Resize(w,h);
    }else
    {
        t->Resize(w,h);
    }
}

void MapWidget::DrawCompare2D(NVGcontext *ctx, GeoWindowState s)
{
    (void)ctx;
    std::shared_ptr<UILayer> la, lb;
    for(const std::shared_ptr<UILayer> & l : m_Layers)
    {
        if(!l) continue;
        if(!la && !m_Compare.a.empty() && l->GetName() == m_Compare.a) la = l;
        if(!lb && !m_Compare.b.empty() && l->GetName() == m_Compare.b) lb = l;
    }
    auto rm = m_GraphicsManager->GetResourceManager();
    auto drawn = [&](const std::shared_ptr<UILayer> & l){ return l && l->IsPrepared() && (l->IsActive() || l == la || l == lb); };
    //the preparation of the frame, once for every layer that is drawn in either drawing
    for(const std::shared_ptr<UILayer> & l : m_Layers)
    {
        if(drawn(l))
        {
            l->OnDraw(s,m_WorldTransformManager,rm);
        }
    }
    int W = RenderTargetMain2D->GetWidth(), H = RenderTargetMain2D->GetHeight();
    if(m_Compare.mode == FHCMP_DIFF)
    {
        //the other layers as always (the two rasters are shown as their difference)
        for(const std::shared_ptr<UILayer> & l : m_Layers)
        {
            if(drawn(l) && l->IsActive() && l != la && l != lb)
            {
                l->OnDrawGeo(RenderTargetMain2D,s,m_WorldTransformManager,rm);
            }
        }
        DrawCompareDifference(s,la,lb);
        return;
    }
    m_Compare.note.clear();
    auto pane = [&](const std::shared_ptr<UILayer> & l) -> int
    {
        if(l == la) return 1;
        if(l == lb) return 2;
        return m_Compare.PaneOf(l->GetUID());
    };
    //A
    for(const std::shared_ptr<UILayer> & l : m_Layers)
    {
        if(drawn(l) && pane(l) != 2)
        {
            l->OnDrawGeo(RenderTargetMain2D,s,m_WorldTransformManager,rm);
        }
    }
    //B
    FHCompareTarget(RenderTargetCompareB,W,H,false);
    RenderTargetCompareB->SetPrimaryAsTarget();
    glad_glViewport(0,0,W,H);
    if(m_Decorations) glad_glClearColor(0.961,0.963,0.966,1.0); else glad_glClearColor(0.886,0.910,0.937,1.0);
    glad_glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glad_glDisable(GL_DEPTH_TEST);
    for(const std::shared_ptr<UILayer> & l : m_Layers)
    {
        if(drawn(l) && pane(l) != 1)
        {
            l->OnDrawGeo(RenderTargetCompareB,s,m_WorldTransformManager,rm);
        }
    }
    RenderTargetMain2D->SetPrimaryAsTarget();
    glad_glViewport(0,0,W,H);
}

void MapWidget::DrawCompareDifference(GeoWindowState s, const std::shared_ptr<UILayer> & la, const std::shared_ptr<UILayer> & lb)
{
    auto rm = m_GraphicsManager->GetResourceManager();
    MapRasterLayer * ra = dynamic_cast<MapRasterLayer *>(la.get());
    MapRasterLayer * rb = dynamic_cast<MapRasterLayer *>(lb.get());
    int W = RenderTargetMain2D->GetWidth(), H = RenderTargetMain2D->GetHeight();
    if(ra == nullptr || rb == nullptr)
    {
        m_Compare.note = (!la || !lb)? "Choose two layers" : "The difference needs two raster layers";
        RenderTargetMain2D->SetPrimaryAsTarget();
        glad_glViewport(0,0,W,H);
        return;
    }
    //the expression (its shader is made again when it changes)
    if(m_Compare.diff == FHCMPD_EXPR && (!m_CompareExpr || m_CompareExprText != m_Compare.expr))
    {
        m_CompareExpr.reset(new FHExpr());
        m_CompareExprText = m_Compare.expr;
        std::string err;
        if(!m_CompareExpr->Parse(m_Compare.expr,err))
        {
            m_Compare.expr_err = err;
            m_CompareExpr.reset();
        }else
        {
            m_Compare.expr_err.clear();
        }
        m_Compare.stats_dirty = true;
    }
    if(m_Compare.diff == FHCMPD_EXPR && !m_CompareExpr)
    {
        m_Compare.note = "The expression is not valid: " + m_Compare.expr_err;
        RenderTargetMain2D->SetPrimaryAsTarget();
        glad_glViewport(0,0,W,H);
        return;
    }
    //the values of A and B for the view
    bool ok = true;
    for(int k = 0; k < 2; k++)
    {
        std::shared_ptr<GLMSAARenderTarget> & t = k == 0? RenderTargetRawA : RenderTargetRawB;
        FHCompareTarget(t,W,H,true);
        t->SetPrimaryAsTarget();
        glad_glViewport(0,0,W,H);
        glad_glClearColor(-1e30f,-1e30f,-1e30f,0.0f);
        glad_glClear(GL_COLOR_BUFFER_BIT);
        glad_glDisable(GL_DEPTH_TEST);
        ok = (k == 0? ra : rb)->DrawRaw(t,s,m_WorldTransformManager,rm) && ok;
        glad_glBindTexture(GL_TEXTURE_2D,t->GetTexture());
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glad_glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glad_glBindTexture(GL_TEXTURE_2D,0);
    }
    m_Compare.note = ok? std::string() : std::string("Loading the data of the layers...");
    //the difference over the map
    RenderTargetMain2D->SetPrimaryAsTarget();
    glad_glViewport(0,0,W,H);
    const FHExpr * ex = m_Compare.diff == FHCMPD_EXPR? m_CompareExpr.get() : nullptr;
    std::string fs = FHCompareDiffShader(ex);
    std::string name = "FHCOMPARE_DIFF_" + std::to_string(std::hash<std::string>()(fs));
    std::shared_ptr<GLShader> prog = rm->GetShaderFromStrings(fs,UIDRAW_COPY_VS,true,name);
    if(!prog || prog->m_program == 0)
    {
        m_Compare.note = "The difference could not be drawn (shader)";
        return;
    }
    unsigned int p = prog->m_program;
    glad_glUseProgram(p);
    glad_glUniformMatrix4fv(glad_glGetUniformLocation(p,"matrix"),1,GL_FALSE,g_unitmatrix);
    glad_glUniform1i(glad_glGetUniformLocation(p,"mode"),m_Compare.diff);
    glad_glUniform1f(glad_glGetUniformLocation(p,"range"),std::max(1e-9f,m_Compare.range));
    glad_glUniform1f(glad_glGetUniformLocation(p,"hide"),std::max(0.0f,m_Compare.hide));
    glad_glUniform1f(glad_glGetUniformLocation(p,"wet"),m_Compare.wet);
    glad_glUniform1i(glad_glGetUniformLocation(p,"nodata_zero"),m_Compare.nodata_zero? 1 : 0);
    glad_glUniform1f(glad_glGetUniformLocation(p,"opacity"),std::clamp(m_Compare.opacity,0.0f,1.0f));
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,RenderTargetRawA->GetTexture());
    glad_glUniform1i(glad_glGetUniformLocation(p,"rawA"),0);
    glad_glActiveTexture(GL_TEXTURE1);
    glad_glBindTexture(GL_TEXTURE_2D,RenderTargetRawB->GetTexture());
    glad_glUniform1i(glad_glGetUniformLocation(p,"rawB"),1);
    glad_glEnable(GL_BLEND);
    glad_glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glad_glBindVertexArray(rm->GetUnitQuad()->m_vao);
    glad_glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);
    glad_glActiveTexture(GL_TEXTURE1);
    glad_glBindTexture(GL_TEXTURE_2D,0);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,0);

    //the statistics of the view: when the view or the settings changed, and once a second (a simulation that runs)
    double now = glfwGetTime();
    double view[4] = {s.map_crs_tlx,s.map_crs_tly,s.map_crs_brx,s.map_crs_bry};
    bool moved = false;
    for(int i = 0; i < 4; i++) moved = moved || view[i] != m_CompareStatsView[i];
    bool changed = m_Compare.stats_dirty || moved || m_Compare.version != m_CompareStatsVersion;
    if((changed && now - m_Compare.stats_time > 0.15) || now - m_Compare.stats_time > 1.0)
    {
        size_t n = (size_t)(W) * (size_t)(H);
        std::vector<float> va(n), vb(n);
        glad_glPixelStorei(GL_PACK_ALIGNMENT,1);
        glad_glBindTexture(GL_TEXTURE_2D,RenderTargetRawA->GetTexture());
        glad_glGetTexImage(GL_TEXTURE_2D,0,GL_RED,GL_FLOAT,va.data());
        glad_glBindTexture(GL_TEXTURE_2D,RenderTargetRawB->GetTexture());
        glad_glGetTexImage(GL_TEXTURE_2D,0,GL_RED,GL_FLOAT,vb.data());
        glad_glBindTexture(GL_TEXTURE_2D,0);
        FHCompareComputeStats(va.data(),vb.data(),n,m_Compare,ex);
        m_Compare.stats_time = now;
        m_Compare.stats_dirty = false;
        m_CompareStatsVersion = m_Compare.version;
        for(int i = 0; i < 4; i++) m_CompareStatsView[i] = view[i];
    }
}

void MapWidget::CompositeCompare(int vx, int vy, int vw, int vh)
{
    auto rm = m_GraphicsManager->GetResourceManager();
    std::shared_ptr<GLShader> prog = rm->GetShaderFromStrings(FHCOMPARE_COMPOSITE_FS,UIDRAW_COPY_VS,true,"FHCOMPARE_COMPOSITE");
    if(!prog || prog->m_program == 0)
    {
        return;
    }
    unsigned int p = prog->m_program;
    float ratio = screen()? screen()->pixelRatio() : 1.0f;
    glad_glUseProgram(p);
    glad_glUniformMatrix4fv(glad_glGetUniformLocation(p,"matrix"),1,GL_FALSE,g_unitmatrix);
    glad_glUniform1i(glad_glGetUniformLocation(p,"mode"),m_Compare.mode);
    glad_glUniform4f(glad_glGetUniformLocation(p,"vp"),(float)(vx),(float)(vy),(float)(vw),(float)(vh));
    float frac = std::clamp(m_Compare.split,0.0f,1.0f);
    glad_glUniform1f(glad_glGetUniformLocation(p,"split"),frac * (float)(m_Compare.vertical? vw : vh));
    glad_glUniform1i(glad_glGetUniformLocation(p,"vertical"),m_Compare.vertical? 1 : 0);
    float lx = m_Compare.lens_x >= 0.0f? m_Compare.lens_x : (float)(m_CursorScreenPos[0] - mPos.x());
    float ly = m_Compare.lens_y >= 0.0f? m_Compare.lens_y : (float)(m_CursorScreenPos[1] - mPos.y());
    glad_glUniform2f(glad_glGetUniformLocation(p,"lens"),lx * ratio,ly * ratio);
    glad_glUniform1f(glad_glGetUniformLocation(p,"lens_r"),m_Compare.lens_r * ratio);
    glad_glUniform1f(glad_glGetUniformLocation(p,"px"),ratio);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,RenderTargetMain2D->GetTexture());
    glad_glUniform1i(glad_glGetUniformLocation(p,"texA"),0);
    glad_glActiveTexture(GL_TEXTURE1);
    glad_glBindTexture(GL_TEXTURE_2D,RenderTargetCompareB->GetTexture());
    glad_glUniform1i(glad_glGetUniformLocation(p,"texB"),1);
    glad_glDisable(GL_BLEND);
    glad_glBindVertexArray(rm->GetUnitQuad()->m_vao);
    glad_glDrawElements(GL_TRIANGLES,6,GL_UNSIGNED_INT,0);
    glad_glBindVertexArray(0);
    glad_glActiveTexture(GL_TEXTURE1);
    glad_glBindTexture(GL_TEXTURE_2D,0);
    glad_glActiveTexture(GL_TEXTURE0);
    glad_glBindTexture(GL_TEXTURE_2D,0);
}

#endif
