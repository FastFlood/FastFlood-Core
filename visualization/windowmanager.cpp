
#include "fhissues.h"
#include "../model/fullflood/fullflood_gpu/ffgpu_device.h"
#include "../common/defines.h"

#if FF_HAS_VISUAL

#include "windowmanager.h"
#include <fstream>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <filesystem>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shellapi.h>
#endif
#include "../io/extensionprovider.h"
#include "../io/datasetio.h"
#include "../io/iogdal.h"
#include "../io/iogdalshape.h"
#include "../geospatial/map/algorithms.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../algorithms/rasteralgorithms/gridresample.h"
#include "../scripting/workingdirectory.h"
#include "../util/platform/pathutils.h"
#include "../util/platform/openexternal.h"
#include "../util/platform/fhlinkforward.h"
#include "../util/platform/fhlinkhandler.h"
#include "fhunicode.h"
#include "layers/geo/mapvectorlayer.h"
#include "layers/geo/mappmtileslayer.h"
#include "../io/mbtiles.h"
#include "ui/fhshell.h"
#include "layers/geo/fhimagelayer.h"
#include "fhdatasources.h"
#include "../external/nanovg/stb_image_write.h"
#include "ui/fhrecent.h"
#include <thread>
#include <chrono>
#include "commandrunner.h"
#include "uiscripthost.h"
#include "layers/geo/fhvectorstyle.h"
#include "ui/fhgradients.h"
#include "ui/fhhistogram.h"
#include "ui/fhcrs.h"
#include "fhwebservices.h"
#include "fhservicetiles.h"
#include "fhfield3d.h"
#include "imgui.h"
#include "backends/imgui_impl_glfw.h"
#include "backends/imgui_impl_opengl3.h"
#include "../util/platform/fhclipboard.h"
#include "layers/geo/fhvectorstyle.h"
#include "../util/textnumber.h"
#include "../common/threading/background.h"
#include "../common/threading/fhprogress.h"
#include "fhframepacing.h"
#include "fhscriptcall.h"

// the char callback of glfw is chained: the interface gets the characters, then nanogui
static GLFWcharfun s_PrevCharCallback = nullptr;
static FFUIWindow * s_CharWindow = nullptr;

static void FHCharCallback(GLFWwindow * w, unsigned int c)
{
    FHNoteInput();
    if(s_CharWindow != nullptr)
    {
        s_CharWindow->OnChar(c);
    }
    if(s_PrevCharCallback != nullptr && (s_CharWindow == nullptr || s_CharWindow->m_Shell == nullptr || !s_CharWindow->m_Shell->WantKeyboard()))
    {
        s_PrevCharCallback(w,c);
    }
}

FFUIWindow::FFUIWindow(GLFWwindow * w, std::shared_ptr<GraphicsManager> g) : Screen()
{
    initNanogui(w);

    //the map is the only nanogui widget, the interface around it is drawn by FHShell
    m_Root = new nanogui::Window(this,"",true,true);
    m_Root->SetTransparantForMouseClicks(true);
    m_MapWidget = new MapWidget(m_Root,g);
    m_MapWidget->SetDecorations(false);

    UIInvokeQueue::Get().SetUIThread();

    m_Commands = std::make_unique<FHCommandRunner>();
    m_Commands->working_dir = GeneralSettingsManager::getInstance().getSetting<std::string>("WorkingDirectory",getExecutableDirectory());
    m_Commands->file_names = GeneralSettingsManager::getInstance().getSetting<std::string>("ScriptFileNames","1") == "1";
    //the folder of the runs chosen in the settings (when not given on the command line)
    {
        std::string runs = GeneralSettingsManager::getInstance().getSetting<std::string>("RunsFolder","");
        if(!runs.empty() && GetCommandLineSettings().run_dir.empty())
        {
            GetCommandLineSettings().run_dir = runs;
        }
    }

    m_Shell = std::make_unique<FHShell>(this,w,nvgContext());
    setupScriptHost();
#if FF_HAS_FULLFLOOD_GPU
    //the contexts of the GPU flood solver: glfw windows are made on the main thread, the solver uses them on its own
    FFGpuSetContextFactory([]()
    {
        FFGpuContext c;
        UIInvoke([&]()
        {
            GLFWwindow * prev = glfwGetCurrentContext();
            glfwWindowHint(GLFW_VISIBLE,GLFW_FALSE);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR,4);
            glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR,3);
            glfwWindowHint(GLFW_OPENGL_PROFILE,GLFW_OPENGL_CORE_PROFILE);
            c.window = glfwCreateWindow(16,16,"FastFlood GPU",nullptr,nullptr);
            glfwDefaultWindowHints();
            glfwMakeContextCurrent(prev);
        });
        c.destroy = [](GLFWwindow * win){ UIPost([win](){ glfwDestroyWindow(win); }); };
        return c;
    });
    GetUIScriptHost().gpu_info = [](){ return FFGpuDescribe(); };
#else
    GetUIScriptHost().gpu_info = [](){ return std::string("This build has no GPU solver (macOS has no OpenGL 4.3 compute shaders)"); };
#endif

    s_CharWindow = this;
    s_PrevCharCallback = glfwSetCharCallback(w,FHCharCallback);

    //background map
    //the background of the last session (else the default one)
    {
        std::string last = GeneralSettingsManager::getInstance().getSetting<std::string>("LastBaseMap","");
        SetBaseMap(last.empty()? GetDefaultBaseMap() : last);
        if(m_BaseMap == "none" && !last.empty() && last != "none")
        {
            SetBaseMap(GetDefaultBaseMap());
        }
    }

    //web mercator, as the tile servers: the background tiles need no reprojection
    m_MapWidget->SetProjection(GeoProjection::GetFromEPSG(3857));
    m_MapWidget->m_On3DWanted = [this](bool on){ Set3D(on,on); };
    ZoomToWorld();

    performLayout();

    //a scenario of fastflood.org to open (fh -open, or a fasthazard:// link): shown, it runs only when asked
    if(!GetStartupLink().empty() && m_Shell)
    {
        m_Shell->OpenScenarioLink(GetStartupLink(),"opened from a link");
        GetStartupLink().clear();
    }
    //the links of the website while this program is open: the fh the browser starts gives them to this one, which
    //shows them in front (fhlinkforward.h, a way of this user alone; the text is checked as any link is,
    //OpenScenarioLink); the links of a copy that was moved or removed open this one (fhlinkhandler.h)
    GetLinkReceiver() = [this](const std::string & link)
    {
        if(!m_Shell)
        {
            return;
        }
        m_Shell->OpenScenarioLink(link,"opened from a link");
        if(m_Window != nullptr)
        {
            if(glfwGetWindowAttrib(m_Window,GLFW_ICONIFIED)) glfwRestoreWindow(m_Window);
            glfwShowWindow(m_Window);
            glfwFocusWindow(m_Window);
        }
    };
    FHLinkHandlerRepair();
    FHListenForLinks([](const std::string & link) { UIOpenLink(link); });

    //the script of fh -run (see FHStartupScript): runs once the window is drawn, its output is also written to the
    //console; afterwards the program closes, with an error when the script failed, unless -noquit
    if(!GetStartupScript().path.empty())
    {
        FHStartupScript ss = GetStartupScript();
        FHRunInBackground([this, ss]()
        {
            std::this_thread::sleep_for(std::chrono::seconds(2));
            std::ifstream f(ss.path);
            std::stringstream code;
            code << f.rdbuf();
            bool ok = false;
            if(!f)
            {
                std::cout << "[run] can not read the script " << ss.path << std::endl;
            }else
            {
                size_t id = 0;
                std::string dir = std::filesystem::path(ss.path).parent_path().string();
                UIInvoke([this, &id, &code, &dir]()
                {
                    if(m_Commands && !dir.empty())
                    {
                        m_Commands->working_dir = dir;
                    }
                    id = Command(code.str(),"run");
                });
                //follow the output until the script is done
                size_t printed = 0;
                int state = id == 0? 2 : 0;
                while(state == 0)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(200));
                    for(const CommandEntry & e : GetCommandLog().Entries())
                    {
                        if(e.id != id)
                        {
                            continue;
                        }
                        for(; printed < e.output.size(); printed++)
                        {
                            std::cout << "[run] " << e.output[printed] << std::endl;
                        }
                        state = e.state;
                    }
                }
                ok = state == 1;
                std::cout << "[run] " << (ok? "done" : "failed") << ": " << ss.path << std::endl;
            }
            if(!ss.keep_open)
            {
                // a screenshot that the script asked for at its end is written first
                for(int i = 0; i < 60 && m_ScreenshotPending; i++)
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(50));
                }
                //the program ends here, as when the window is closed (fh/main.cpp): what runs in the background is
                //stopped, the settings are kept; the exit code says whether the script ended well
                GetToolRunManager().CancelAll();
                GeneralSettingsManager::getInstance().Flush();
                std::cout.flush();
                std::cerr.flush();
                std::fflush(nullptr);
                std::_Exit(ok? 0 : 1);
            }
        },"the start of the window");
    }

    // Release the OpenGL context.
    glfwMakeContextCurrent(nullptr);
}

void FFUIWindow::OnClose()
{
    //the files on the map, for "Continue where you left off" at the next start
    std::string report;
    try
    {
        SaveProject(FHSessionFile(),false,false,report,true);
    }catch(...)
    {
    }
}

FFUIWindow::~FFUIWindow()
{
    s_CharWindow = nullptr;
}

void FFUIWindow::performLayout(NVGcontext *ctx)
{
    Screen::performLayout(ctx);
    UpdateLayout();
}

void FFUIWindow::performLayout()
{
    Widget::performLayout(mNVGContext);
    UpdateLayout();
}

void FFUIWindow::initNanogui(GLFWwindow *w)
{
    m_Window = w;
    glfwMakeContextCurrent(w);
    nanogui::Screen::SetCallBacksInternal(w, true);
    nanogui::Screen::initialize(w, false);
}

// the map gets the area that the interface leaves
void FFUIWindow::UpdateLayout()
{
    if(!m_Shell || !m_MapWidget)
    {
        return;
    }
    int x,y,wd,ht;
    m_Shell->MapRect(x,y,wd,ht);
    const float ratio = InterfacePerWidgetPixel();
    m_Root->setPosition(nanogui::Vector2i(0,0));
    // a panel beside the map opened, closed or got wider: the places on the map stay where they are on the screen (not
    // when the window itself got another size: the map shows the same area then)
    const ImVec2 window = m_Shell->LayoutSize();
    const bool keep_places = window.x > 0.0f && window.x == m_MapPlacedFor[0] && window.y == m_MapPlacedFor[1];
    m_MapPlacedFor = nanogui::Vector2f(window.x,window.y);
    m_Root->setSize(size());
    const ImVec4 & bg = FHUI::Colors().background;
    setBackground(nanogui::Color(bg.x,bg.y,bg.z,1.0f));
    m_MapWidget->m_EmptyColor = FHUI::IsLight()? nanogui::Color(0.886f,0.910f,0.937f,1.0f) : nanogui::Color(0.227f,0.263f,0.290f,1.0f);
    nanogui::Vector2i pos((int)(x/ratio),(int)(y/ratio));
    nanogui::Vector2i sz(std::max(1,(int)(wd/ratio)),std::max(1,(int)(ht/ratio)));
    if(m_MapWidget->position() != pos || m_MapWidget->size() != sz)
    {
        if(keep_places) m_MapWidget->KeepPlaces(pos - m_MapWidget->position(),sz);
        m_MapWidget->setPosition(pos);
        m_MapWidget->setSize(sz);
        m_MapWidget->setFixedSize(sz);
    }
}

void FFUIWindow::SetScriptFileNames(bool on)
{
    if(m_Commands)
    {
        m_Commands->file_names = on;
    }
    GeneralSettingsManager::getInstance().setSetting<std::string>("ScriptFileNames",on? "1" : "0");
}

bool FFUIWindow::ScriptFileNames() const
{
    return m_Commands? m_Commands->file_names : true;
}

void FFUIWindow::drawAll()
{
    //the whole framebuffer: after moving to a display with another scale the sizes change, and a viewport or scissor
    //of the last frame would leave a strip that is not cleared (flickering)
    {
        int fw = 0, fh = 0, ww = 0, wh = 0;
        glfwGetFramebufferSize(m_Window,&fw,&fh);
        glfwGetWindowSize(m_Window,&ww,&wh);
        if(fw > 0 && fh > 0 && ww > 0 && wh > 0)
        {
            float r = (float)(fw)/(float)(ww);
            if(std::fabs(r - mPixelRatio) > 1e-3f || mFBSize[0] != fw || mFBSize[1] != fh)
            {
                mPixelRatio = r;
                mFBSize = nanogui::Vector2i(fw,fh);
            }
            // the size of the screen of nanogui with the same ratio: the map places its viewport from the bottom of
            //this size, and a size of the resize event with another ratio (a screen with another scale or shape) put
            //the map off by a strip at the bottom, which flickered
            if(mSize[0] != ww || mSize[1] != wh)
            {
                mSize = nanogui::Vector2i(ww,wh);
            }
            glViewport(0,0,fw,fh);
        }
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glDepthMask(GL_TRUE);
    }
    glClearColor(mBackground[0], mBackground[1], mBackground[2], mBackground[3]);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    UpdateLayout();
    // a layer that fails to draw is reported, the rest of the map and the interface go on
    try
    {
        drawContents();
        drawWidgets();
    }catch(const std::exception & e)
    {
        FHReportIssue(2,"map","Drawing the map failed: " + std::string(e.what()),"A layer could not be drawn in this frame. Hiding or removing the last added layer usually helps.");
    }catch(...)
    {
        FHReportIssue(2,"map","Drawing the map failed","A layer could not be drawn in this frame.");
    }

    // a picture of the map alone: before the interface is drawn on top
    if(m_ScreenshotPending && m_ScreenshotMapOnly)
    {
        WriteScreenshot();
    }

    //the interface on top of the map
    if(m_Shell)
    {
        m_Shell->Frame();
    }

    if(m_ScreenshotPending)
    {
        WriteScreenshot();
    }

    glfwSwapBuffers(mGLFWWindow);
}

void FFUIWindow::WriteScreenshot()
{
    m_ScreenshotPending = false;
    m_ScreenshotMapOnly = false;

    int fw = 0, fh = 0;
    glfwGetFramebufferSize(m_Window,&fw,&fh);
    std::vector<unsigned char> px((size_t)fw * (size_t)fh * 4);
    glReadBuffer(GL_BACK);
    glReadPixels(0,0,fw,fh,GL_RGBA,GL_UNSIGNED_BYTE,px.data());
    GeoMapf * r = nullptr;
    (void)r;
    //png, jpg, bmp or tga by the extension (stb_image_write), else a binary ppm
    std::string sext = std::filesystem::path(m_ScreenshotFile).extension().string();
    std::transform(sext.begin(),sext.end(),sext.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    // a part of the window, for example a chart: its pixels only
    int ox = 0, oy = 0, full_w = fw;
    if(m_ScreenshotRect[2] > 0.0f && m_ScreenshotRect[3] > 0.0f)
    {
        ox = std::clamp((int)(m_ScreenshotRect[0]),0,fw - 1);
        oy = std::clamp((int)(m_ScreenshotRect[1]),0,fh - 1);
        int ow = std::clamp((int)(m_ScreenshotRect[2]),1,fw - ox);
        int oh = std::clamp((int)(m_ScreenshotRect[3]),1,fh - oy);
        fw = ow;
        fh = oh;
    }
    int total_h = 0;
    glfwGetFramebufferSize(m_Window,&full_w,&total_h);
    std::vector<unsigned char> top((size_t)fw * (size_t)fh * 3);
    for(int yy = 0; yy < fh; yy++)
    {
        for(int xx = 0; xx < fw; xx++)
        {
            const unsigned char * p = &px[((size_t)(total_h - 1 - (yy + oy)) * full_w + (xx + ox)) * 4];
            unsigned char * q = &top[((size_t)yy * fw + xx) * 3];
            q[0] = p[0]; q[1] = p[1]; q[2] = p[2];
        }
    }
    // smaller by averaging blocks of pixels, for example for an image that is sent to the agent
    if(m_ScreenshotMaxSide > 0 && std::max(fw,fh) > m_ScreenshotMaxSide)
    {
        int f = (std::max(fw,fh) + m_ScreenshotMaxSide - 1) / m_ScreenshotMaxSide;
        int nw = std::max(1,fw / f), nh = std::max(1,fh / f);
        std::vector<unsigned char> small((size_t)(nw) * nh * 3);
        for(int yy = 0; yy < nh; yy++)
        {
            for(int xx = 0; xx < nw; xx++)
            {
                for(int ch = 0; ch < 3; ch++)
                {
                    int sum = 0;
                    for(int dy = 0; dy < f; dy++)
                        for(int dx = 0; dx < f; dx++)
                            sum += top[((size_t)(yy * f + dy) * fw + (xx * f + dx)) * 3 + ch];
                    small[((size_t)(yy) * nw + xx) * 3 + ch] = (unsigned char)(sum / (f * f));
                }
            }
        }
        top.swap(small);
        fw = nw;
        fh = nh;
    }
    bool written = false;
    // ":clipboard": the image goes to the clipboard, Ctrl+C on the map
    if(m_ScreenshotFile == ":clipboard")
    {
        FHCopyImageToClipboard(fw,fh,top.data());
        written = true;
    }
    else if(sext == ".png") written = stbi_write_png(m_ScreenshotFile.c_str(),fw,fh,3,top.data(),fw * 3) != 0;
    else if(sext == ".jpg" || sext == ".jpeg") written = stbi_write_jpg(m_ScreenshotFile.c_str(),fw,fh,3,top.data(),92) != 0;
    else if(sext == ".bmp") written = stbi_write_bmp(m_ScreenshotFile.c_str(),fw,fh,3,top.data()) != 0;
    else if(sext == ".tga") written = stbi_write_tga(m_ScreenshotFile.c_str(),fw,fh,3,top.data()) != 0;
    std::ofstream f;
    if(!written) f.open(m_ScreenshotFile,std::ios::binary);
    if(!written && f.good())
    {
        f << "P6\n" << fw << " " << fh << "\n255\n";
        // the rows of top are already from the top, and only of the part asked for
        f.write((const char *)(top.data()),(std::streamsize)(top.size()));
    }
}

bool FFUIWindow::Screenshot(const std::string & file)
{
    return ScreenshotRect(file,0.0f,0.0f,0.0f,0.0f);
}

bool FFUIWindow::ScreenshotRect(const std::string & file, float x, float y, float w, float h, int max_side, bool map_only)
{
    m_ScreenshotMaxSide = max_side;
    m_ScreenshotMapOnly = map_only;
    m_ScreenshotFile = file;
    m_ScreenshotRect[0] = x;
    m_ScreenshotRect[1] = y;
    m_ScreenshotRect[2] = w;
    m_ScreenshotRect[3] = h;
    m_ScreenshotPending = true;
    return true;
}

size_t FFUIWindow::Command(const std::string & code, const std::string & source)
{
    if(!m_Commands)
    {
        return 0;
    }
    return m_Commands->Run(code,source);
}

// --- layers ---------------------------------------------------------------------------------------------------------

size_t FFUIWindow::ReplaceLayer(std::shared_ptr<UILayer> l,std::shared_ptr<UILayer> l2)
{
    m_LayerMutex.lock();
    m_ReplaceList.push_back(std::pair<std::shared_ptr<UILayer>,std::shared_ptr<UILayer>>(l,l2));
    size_t uid = l2->GetUID();
    m_LayerMutex.unlock();
    return uid;
}

// colors from the name of the data, as on the website (water, discharge, velocity, elevation)
// the style of a layer as text and back (fhproject.cpp)
std::string FHStyleText(const MapLayerStyle & st);
bool FHStyleFromText(const std::string & text, MapLayerStyle & st);

static void FHAutoStyle(std::shared_ptr<UILayer> l)
{
    // arrows have their own colors and their own range, the speed of the longest arrow
    if(!l || l->GetStyleRP() == nullptr || l->GetStyleRP()->m_IsRGB || l->GetStyleRP()->m_IsRasterDualVector)
    {
        return;
    }
    std::string n = l->GetName();
    std::transform(n.begin(),n.end(),n.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    std::string g;
    if(n.find("arrival") != std::string::npos) g = "";
    else if(n.find("veloc") != std::string::npos) g = "Velocity";
    else if(n.find("discharge") != std::string::npos || n.find("flow") != std::string::npos) g = "Discharge";
    else if(n.find("water") != std::string::npos || n.find("depth") != std::string::npos || n.find("flood") != std::string::npos || n == "wh" || n.rfind("wh_",0) == 0 || n.rfind("hmax",0) == 0) g = "Water";
    else if(n.find("dem") != std::string::npos || n.find("elevation") != std::string::npos) g = "Elevation";
    else if(n.find("wind") != std::string::npos) g = "Wind";
    else if(n.find("debris") != std::string::npos) g = "Debris";
    const FHGradientPreset * p = g.empty()? nullptr : FHFindGradient(g);
    if(p == nullptr)
    {
        return;
    }
    double mn = 0.0, mx = 0.0;
    l->GetStyleRP()->m_ColorGradientb1 = FHGradientOf(*p,&mn,&mx);
    if(p->absolute)
    {
        l->GetStyleRP()->m_Intervalb1.m_min = mn;
        l->GetStyleRP()->m_Intervalb1.m_max = mx;
    }
    //elevation: the adaptive terrain view (colors and shade following the view)
    if(g == "Elevation" && l->IsHillshadeAble())
    {
        l->GetStyleRP()->m_HSMode = 3;
        l->SetHillshade(true);
    }
}

size_t FFUIWindow::AddLayer(std::shared_ptr<UILayer> l)
{
    if(l != m_BaseLayer)
    {
        FHAutoStyle(l);
    }
    //a layer of its own (an image, web tiles, a tile archive, a large file) with the name of another layer: a name of its
    //own (photo.png (2)), as the layers are found by name (the menus, the scripts). Layers of data keep the name of their
    //data (the catalog has unique names)
    if(l && l != m_BaseLayer && !l->GetName().empty() && GetLayerByName(l->GetName()) && !GetDataCatalog().Find(l->GetName()))
    {
        std::string base = l->GetName();
        for(int k = 2; k < 1000; k++)
        {
            std::string n = base + " (" + std::to_string(k) + ")";
            if(!GetLayerByName(n))
            {
                l->SetName(n);
                break;
            }
        }
    }
    return m_MapWidget->AddLayer(l);
}

void FFUIWindow::RemoveLayer(std::shared_ptr<UILayer> l)
{
    if(l)
    {
        m_MapWidget->RemoveLayer(l);
        if(l == m_LiveLayer)
        {
            m_LiveLayer.reset();
        }
        if(l == m_BaseLayer)
        {
            m_BaseLayer.reset();
            m_BaseMap = "none";
        }
    }
}

std::vector<std::shared_ptr<UILayer>> FFUIWindow::Layers()
{
    std::vector<std::shared_ptr<UILayer>> ret;
    for(size_t i = 0; i < m_MapWidget->GetLayerCount(); i++)
    {
        std::shared_ptr<UILayer> l = m_MapWidget->GetUILayer(i);
        if(l)
        {
            ret.push_back(l);
        }
    }
    return ret;
}

void FFUIWindow::MoveLayer(std::shared_ptr<UILayer> l, int delta)
{
    if(!l || delta == 0 || l == m_BaseLayer)
    {
        return;
    }
    m_MapWidget->LockLayers();
    std::vector<std::shared_ptr<UILayer>> & v = m_MapWidget->m_Layers;
    // taken out and put back that many places further: the layers in between keep their order; not below the background
    int lowest = 0;
    for(size_t i = 0; i < v.size(); i++) if(v[i] == m_BaseLayer) lowest = (int)(i) + 1;
    for(size_t i = 0; i < v.size(); i++)
    {
        if(v[i] == l)
        {
            int j = std::max(lowest,std::min((int)(v.size()) - 1,(int)(i) + delta));
            if(j != (int)(i))
            {
                std::shared_ptr<UILayer> keep = v[i];
                v.erase(v.begin() + (long)(i));
                v.insert(v.begin() + j,keep);
            }
            break;
        }
    }
    m_MapWidget->UnLockLayers();
}

std::string FFUIWindow::RenameLayer(std::shared_ptr<UILayer> l, const std::string & new_name_in)
{
    std::string new_name = new_name_in;
    // no line breaks or spaces at the ends
    for(char & ch : new_name) if(ch == '\n' || ch == '\r' || ch == '\t') ch = ' ';
    while(!new_name.empty() && new_name.back() == ' ') new_name.pop_back();
    while(!new_name.empty() && new_name.front() == ' ') new_name.erase(new_name.begin());
    if(!l || l == m_BaseLayer || new_name.empty())
    {
        return std::string();
    }
    std::string old = l->GetName();
    if(new_name == old)
    {
        return old;
    }
    //the data in the catalog goes with the layer, unless another layer shows it too
    DataCatalog & cat = GetDataCatalog();
    bool shared = false;
    for(const std::shared_ptr<UILayer> & o : Layers()) if(o && o != l && o->GetName() == old) shared = true;
    std::string name = new_name;
    std::shared_ptr<DataItem> item = shared? nullptr : cat.Find(old);
    if(item)
    {
        // the catalog makes the name unique among the data
        if(!cat.Rename(old,new_name)) return std::string();
        name = item->Name();
    }
    // and unique among the layers
    std::string base = name;
    for(int k = 2; k < 1000; k++)
    {
        std::shared_ptr<UILayer> o = GetLayerByName(name);
        if(!o || o == l) break;
        name = base + " (" + std::to_string(k) + ")";
    }
    if(item && name != item->Name()) cat.Rename(item->Name(),name);
    l->SetName(name);
    // what knows the layer by its name
    {
        std::lock_guard<std::mutex> lock(m_CogMutex);
        auto it = m_CogLayers.find(old);
        if(it != m_CogLayers.end() && !shared)
        {
            CogLayer cl = it->second;
            m_CogLayers.erase(it);
            m_CogLayers[name] = cl;
        }
    }
    for(const std::shared_ptr<LiveSource> & ls : m_LiveSources) if(ls && ls->layer == old && !shared) ls->layer = name;
    FHTerrain & terr = m_MapWidget->Terrain();
    if(terr.source == FHTerrain::Layer && terr.layer == old && !shared) terr.layer = name;
    return name;
}

std::string FFUIWindow::LayerFile(const std::shared_ptr<UILayer> & l)
{
    if(!l) return std::string();
    if(!l->GetFileNames().empty() && !l->GetFileNames()[0].empty())
    {
        return l->GetFileNames()[0];
    }
    if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get()))
    {
        if(rl->m_RasterDataProvider && !rl->m_RasterDataProvider->GetFiles().empty()) return rl->m_RasterDataProvider->GetFiles()[0];
    }
    if(MapVectorLayer * vl = dynamic_cast<MapVectorLayer *>(l.get()))
    {
        if(vl->m_VectorDataProvider && !vl->m_VectorDataProvider->GetFiles().empty()) return vl->m_VectorDataProvider->GetFiles()[0];
    }
    auto ti = m_TileLayers.find(l->GetUID());
    if(ti != m_TileLayers.end())
    {
        std::error_code ec;
        if(std::filesystem::exists(ti->second.source,ec)) return ti->second.source;
    }
    if(std::shared_ptr<DataItem> it = GetDataCatalog().Find(l->GetName()))
    {
        if(!it->Source().empty()) return it->Source();
    }
    return std::string();
}

std::shared_ptr<UILayer> FFUIWindow::GetLayerByUID(size_t uid)
{
    for(size_t i = 0; i < m_MapWidget->GetLayerCount(); i++)
    {
        std::shared_ptr<UILayer> l = m_MapWidget->GetUILayer(i);
        if(l && l->GetUID() == uid)
        {
            return l;
        }
    }
    return nullptr;
}

std::shared_ptr<UILayer> FFUIWindow::GetLayerByName(std::string name)
{
    for(size_t i = 0; i < m_MapWidget->GetLayerCount(); i++)
    {
        std::shared_ptr<UILayer> l = m_MapWidget->GetUILayer(i);
        if(l && l->GetName() == name)
        {
            return l;
        }
    }
    return nullptr;
}

size_t FFUIWindow::GetLayerUIDByName(std::string name)
{
    std::shared_ptr<UILayer> l = GetLayerByName(name);
    return l? l->GetUID() : 0;
}

std::vector<BaseMapInfo> GetBaseMapPresets()
{
    const char * esri = "https://server.arcgisonline.com/ArcGIS/rest/services/";
    const char * esri_terms = "Esri basemaps: free for non-commercial use, commercial use needs an ArcGIS account or license (Esri terms of use).";
    const char * google_terms = "Google tiles: Google's terms do not allow direct use of the tiles outside Google products; only with a license of Google.";
    const char * carto_terms = "CARTO basemaps: free for non-commercial use up to a limit, commercial use needs a CARTO license.";
    return {
        {"satellite","Satellite (Esri)",std::string(esri) + "World_Imagery/MapServer/tile/{z}/{y}/{x}",19,"\xC2\xA9 Esri, Maxar, Earthstar Geographics",false,esri_terms},
        {"esri_streets","Streets (Esri)",std::string(esri) + "World_Street_Map/MapServer/tile/{z}/{y}/{x}",19,"\xC2\xA9 Esri",false,esri_terms},
        {"esri_topo","Topographic (Esri)",std::string(esri) + "World_Topo_Map/MapServer/tile/{z}/{y}/{x}",19,"\xC2\xA9 Esri",false,esri_terms},
        {"light","Light (Carto)","https://a.basemaps.cartocdn.com/light_all/{z}/{x}/{y}.png",19,"\xC2\xA9 OpenStreetMap contributors, \xC2\xA9 CARTO",false,carto_terms},
        {"dark","Dark (Carto)","https://a.basemaps.cartocdn.com/dark_all/{z}/{x}/{y}.png",19,"\xC2\xA9 OpenStreetMap contributors, \xC2\xA9 CARTO",false,carto_terms},
        {"google_satellite","Satellite (Google)","https://mt1.google.com/vt/lyrs=s&x={x}&y={y}&z={z}",20,"\xC2\xA9 Google",false,google_terms},
        {"google_hybrid","Satellite with labels (Google)","https://mt1.google.com/vt/lyrs=y&x={x}&y={y}&z={z}",20,"\xC2\xA9 Google",false,google_terms},
        {"google_terrain","Terrain (Google)","https://mt1.google.com/vt/lyrs=p&x={x}&y={y}&z={z}",20,"\xC2\xA9 Google",false,google_terms}
    };
}

static std::vector<std::string> FHSplit(const std::string & s, char sep)
{
    std::vector<std::string> r;
    std::stringstream ss(s);
    std::string p;
    while(std::getline(ss,p,sep))
    {
        if(!p.empty()) r.push_back(p);
    }
    return r;
}

void AddBaseMapPreset(const std::string & id)
{
    std::vector<std::string> on = FHSplit(GeneralSettingsManager::getInstance().getSetting<std::string>("BaseMapPresets",""),';');
    if(std::find(on.begin(),on.end(),id) == on.end())
    {
        on.push_back(id);
    }
    std::string v;
    for(const std::string & s : on) v += (v.empty()? "" : ";") + s;
    GeneralSettingsManager::getInstance().setSetting<std::string>("BaseMapPresets",v);
}

void RemoveBaseMap(const std::string & id)
{
    std::vector<std::string> on = FHSplit(GeneralSettingsManager::getInstance().getSetting<std::string>("BaseMapPresets",""),';');
    on.erase(std::remove(on.begin(),on.end(),id),on.end());
    std::string v;
    for(const std::string & s : on) v += (v.empty()? "" : ";") + s;
    GeneralSettingsManager::getInstance().setSetting<std::string>("BaseMapPresets",v);
    //a tile server of the user: custom<n> is the n-th line
    if(id.rfind("custom",0) == 0)
    {
        int n = 0;
        try { n = std::stoi(id.substr(6)); }catch(...){ n = 0; }
        std::vector<std::string> lines = FHSplit(GeneralSettingsManager::getInstance().getSetting<std::string>("CustomBaseMaps",""),';');
        std::string out;
        int k = 0;
        for(const std::string & l : lines)
        {
            if(l.find('|') == std::string::npos) continue;
            if(++k == n) continue;
            out += (out.empty()? "" : ";") + l;
        }
        GeneralSettingsManager::getInstance().setSetting<std::string>("CustomBaseMaps",out);
    }
    if(GetDefaultBaseMap() == id)
    {
        SetDefaultBaseMap("s2cloudless");
    }
}

std::string GetDefaultBaseMap()
{
    std::string d = GeneralSettingsManager::getInstance().getSetting<std::string>("DefaultBaseMap","s2cloudless");
    return d.empty()? std::string("s2cloudless") : d;
}

void SetDefaultBaseMap(const std::string & id)
{
    GeneralSettingsManager::getInstance().setSetting<std::string>("DefaultBaseMap",id);
}

std::vector<BaseMapInfo> GetBaseMaps()
{
    //open: data with licenses that allow this use, with the attribution
    std::vector<BaseMapInfo> m = {
        {"s2cloudless","Satellite (Sentinel-2 cloudless 2016)","https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless_3857/default/g/{z}/{y}/{x}.jpg",15,
         "Sentinel-2 cloudless - https://s2maps.eu by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016)",true,"CC BY 4.0"},
        {"streets","Streets (OpenStreetMap)","https://tile.openstreetmap.org/{z}/{x}/{y}.png",19,"\xC2\xA9 OpenStreetMap contributors",true,
         "ODbL data; the tile servers of OpenStreetMap have a fair use policy (no bulk downloads)"},
        {"topo","Topographic (OpenTopoMap)","https://a.tile.opentopomap.org/{z}/{x}/{y}.png",17,"\xC2\xA9 OpenStreetMap contributors, SRTM, OpenTopoMap (CC-BY-SA)",true,"CC BY-SA"}
    };
    //maps of other providers the user added
    std::vector<std::string> on = FHSplit(GeneralSettingsManager::getInstance().getSetting<std::string>("BaseMapPresets",""),';');
    for(const BaseMapInfo & p : GetBaseMapPresets())
    {
        if(std::find(on.begin(),on.end(),p.id) != on.end())
        {
            m.push_back(p);
        }
    }
    //added by the user: lines of title|url
    std::string custom = GeneralSettingsManager::getInstance().getSetting<std::string>("CustomBaseMaps","");
    std::stringstream ss(custom);
    std::string line;
    int n = 0;
    while(std::getline(ss,line,';'))
    {
        size_t bar = line.find('|');
        if(bar == std::string::npos)
        {
            continue;
        }
        m.push_back({"custom" + std::to_string(++n),line.substr(0,bar),line.substr(bar + 1),20,line.substr(0,bar)});
    }
    return m;
}

void AddCustomBaseMap(const std::string & title, const std::string & url)
{
    std::string custom = GeneralSettingsManager::getInstance().getSetting<std::string>("CustomBaseMaps","");
    std::string t = title;
    t.erase(std::remove_if(t.begin(),t.end(),[](char c){ return c == '|' || c == ';'; }),t.end());
    custom += (custom.empty()? "" : ";") + t + "|" + url;
    GeneralSettingsManager::getInstance().setSetting<std::string>("CustomBaseMaps",custom);
}

// a tile server in web mercator with 256 pixel tiles, levels 0 to max_zoom
static TileServerInfo FHXYZTileServer(const BaseMapInfo & b)
{
    TileServerInfo i;
    const double e = 20037508.342789;
    for(int z = 0; z <= b.max_zoom; z++)
    {
        int n = 1 << z;
        i.AddZoomLevel(z,256,256,n,n,-e,-e,e,e);
    }
    i.SetCacheSize(400);
    i.SetMinMax(0,1);
    i.SetOutOfBoundBackupLevel(2);
    i.SetIsTiff(false);
    i.SetAttribution(b.attribution);
    i.SetName(b.title);
    i.SetBoundingBox(BoundingBox(-e,e,-e,e));
    i.SetUrl(b.url);
    i.SetProjection(GeoProjection::GetFromEPSG(3857));
    return i;
}

size_t FFUIWindow::AddTileLayer(const std::string & url, const std::string & name, int max_zoom)
{
    //a service in another coordinate system: its tiles are made by reprojecting (fhservicetiles.h)
    if(url.rfind("fhservice:",0) == 0)
    {
        FHServiceTileSource src;
        if(!FHServiceTileSource::FromJson(url.substr(10),src))
        {
            GetCommandLog().Message("system","Not a service layer: " + url.substr(0,200));
            return 0;
        }
        const double e = 20037508.342789;
        TileServerInfo i;
        for(int z = 0; z <= std::max(1,std::min(20,max_zoom)); z++)
        {
            int n = 1 << z;
            i.AddZoomLevel(z,256,256,n,n,-e,-e,e,e);
        }
        i.SetCacheSize(400);
        i.SetMinMax(0,1);
        i.SetOutOfBoundBackupLevel(2);
        i.SetIsTiff(false);
        i.SetName(name.empty()? std::string("Service layer") : name);
        i.SetBoundingBox(BoundingBox(-e,e,-e,e));
        i.SetUrl(url);
        i.SetProjection(GeoProjection::GetFromEPSG(3857));
        i.SetCustomImageFetcher([src](int z, int x, int y){ return FHServiceMercatorTile(src,z,x,y); });
        std::shared_ptr<UILayer> l = std::make_shared<MapWebTileLayer>(i);
        l->SetName(name.empty()? std::string("Service layer") : name);
        l->SetFileNames({url});
        return AddLayer(l);
    }
    //vector tiles: the tile address of a PMTiles archive (.../x.pmtiles/{z}/{x}/{y}.mvt) opens the archive itself, which
    //is drawn as vectors; other vector tile addresses can not be drawn as an image
    {
        std::string low = url;
        std::transform(low.begin(),low.end(),low.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
        size_t pm = low.find(".pmtiles");
        if(pm != std::string::npos)
        {
            return AddPMTilesLayer(url.substr(0,pm + 8),name)? 1 : 0;
        }
        size_t mb = low.find(".mbtiles");
        if(mb != std::string::npos)
        {
            return AddPMTilesLayer(url.substr(0,mb + 8),name)? 1 : 0;
        }
        std::string path = low.substr(0,low.find('?'));
        auto ends = [&path](const char * e){ size_t n = std::strlen(e); return path.size() >= n && path.compare(path.size() - n,n,e) == 0; };
        if(ends(".mvt") || ends(".pbf") || ends(".geojson"))
        {
            std::string msg = "This address gives vector tiles, which are drawn from a PMTiles archive: add the .pmtiles file (or its url) under Layers > web layers > PMTiles.";
            GetCommandLog().Message("system",msg + " " + url);
            if(m_Shell) m_Shell->Message("Vector tiles",msg,2);
            return 0;
        }
    }
    bool ok = url.find("{bbox-epsg-3857}") != std::string::npos || url.find("{q}") != std::string::npos ||
              (url.find("{z}") != std::string::npos && url.find("{x}") != std::string::npos && (url.find("{y}") != std::string::npos || url.find("{-y}") != std::string::npos));
    if(!ok)
    {
        GetCommandLog().Message("system","Not a tile address (needs {z}, {x} and {y}, or {bbox-epsg-3857} for a WMS): " + url);
        return 0;
    }
    BaseMapInfo info = {name,name.empty()? std::string("Web layer") : name,url,std::max(1,std::min(22,max_zoom)),""};
    std::shared_ptr<UILayer> l = std::make_shared<MapWebTileLayer>(FHXYZTileServer(info));
    l->SetName(info.title);
    l->SetFileNames({url});
    return AddLayer(l);
}

void FFUIWindow::SetBaseMap(const std::string & name_in)
{
    std::string name = name_in == "osm"? std::string("streets") : name_in;
    if(m_BaseLayer)
    {
        m_MapWidget->RemoveLayer(m_BaseLayer);
        m_BaseLayer.reset();
    }
    m_BaseMap = name;
    m_BaseAttribution.clear();
    if(name == "none")
    {
        return;
    }
    BaseMapInfo info;
    bool found = false;
    for(const BaseMapInfo & b : GetBaseMaps())
    {
        if(b.id == name || b.title == name)
        {
            info = b;
            found = true;
        }
    }
    //a map of another provider by its name (MapBasemap("satellite")): added to the list of the user
    if(!found)
    {
        for(const BaseMapInfo & b : GetBaseMapPresets())
        {
            if(b.id == name || b.title == name)
            {
                AddBaseMapPreset(b.id);
                info = b;
                found = true;
            }
        }
    }
    if(!found)
    {
        //a url of a tile server
        if(name.find("{z}") == std::string::npos)
        {
            GetCommandLog().Message("system","No background map " + name);
            m_BaseMap = "none";
            return;
        }
        info = {name,"Custom tiles",name,20,""};
    }
    m_BaseAttribution = info.attribution;
    m_BaseMap = info.id;
    GeneralSettingsManager::getInstance().setSetting<std::string>("LastBaseMap",info.id.rfind("custom",0) == 0? info.title : info.id);
    m_BaseLayer = std::make_shared<MapWebTileLayer>(FHXYZTileServer(info));
    m_BaseLayer->SetName(info.title);
    m_MapWidget->AddLayer(m_BaseLayer);
    //the background goes below the data
    m_MapWidget->LockLayers();
    std::vector<std::shared_ptr<UILayer>> & v = m_MapWidget->m_Layers;
    for(size_t i = 0; i < v.size(); i++)
    {
        if(v[i] == m_BaseLayer && i > 0)
        {
            std::shared_ptr<UILayer> b = v[i];
            v.erase(v.begin() + i);
            v.insert(v.begin(),b);
            break;
        }
    }
    m_MapWidget->UnLockLayers();
}

void FFUIWindow::Set3D(bool on, bool animate)
{
    if(!on && m_Is3D && animate)
    {
        // it sinks back first, then calls this again (m_On3DWanted)
        m_MapWidget->Leave3D();
        return;
    }
    //the 3D view (with the globe when far away) is in pseudo mercator, which covers the whole world; another system
    //of the 2D map comes back when the 3D view ends
    GeoProjection merc = GeoProjection::GetFromEPSG(3857);
    if(on && !m_Is3D && !m_MapWidget->GetProjection().IsEqualTo(merc))
    {
        m_MapCrs2D = m_MapCrs.empty()? std::string("EPSG:3857") : m_MapCrs;
        m_MapProjection2D = m_MapWidget->GetProjection();
        SetMapProjection(merc);
        m_MapCrs = "EPSG:3857";
    }else if(!on && m_Is3D && !m_MapCrs2D.empty())
    {
        if(SetMapProjection(m_MapProjection2D))
        {
            m_MapCrs = m_MapCrs2D;
        }
        m_MapCrs2D.clear();
    }
    m_Is3D = on;
    if(on) m_MapWidget->Start3D(50.0,animate);
    else m_MapWidget->End3D();
}

// an image file as a color image: its bands (red, green, blue and alpha; a palette or grey expanded to them) in the
// data catalog as maps of one image (meta image and band, for the tools that work on all bands), and the image on the
// map in its colors (0 to 255 for images of bytes, else stretched). 0: not an image (a raster of values)
size_t FFUIWindow::OpenImage(const std::string & path)
{
    static const char * image_ext[] = {".png",".jpg",".jpeg",".bmp",".webp",".gif",".jxl",".tga"};
    bool by_ext = false;
    for(const char * e : image_ext) if(FFEndsWithNoCase(path,e)) by_ext = true;
    GDALDataset * ds = (GDALDataset *)(GDALOpen(path.c_str(),GA_ReadOnly));
    if(ds == nullptr)
    {
        return 0;
    }
    int nb = ds->GetRasterCount();
    bool bytes = nb > 0;
    for(int b = 1; b <= nb; b++) if(ds->GetRasterBand(b)->GetRasterDataType() != GDT_Byte) bytes = false;
    GDALColorTable * ct = nb == 1? ds->GetRasterBand(1)->GetColorTable() : nullptr;
    std::vector<GDALColorEntry> palette;
    if(ct != nullptr)
    {
        for(int i = 0; i < ct->GetColorEntryCount(); i++)
        {
            GDALColorEntry e;
            ct->GetColorEntryAsRGB(i,&e);
            palette.push_back(e);
        }
    }
    bool rgb_interp = nb >= 3 && ds->GetRasterBand(1)->GetColorInterpretation() == GCI_RedBand;
    double gt[6];
    bool georef = ds->GetGeoTransform(gt) == CE_None;
    GDALClose(ds);
    // an image: by its extension, or bytes in three or four bands, or colors of red, green and blue
    if(!(by_ext || (bytes && (nb == 3 || nb == 4)) || rgb_interp) || nb == 0)
    {
        return 0;
    }
    std::vector<GeoMapf *> bands = readRasterList(path);
    if(bands.empty())
    {
        return 0;
    }
    std::vector<GeoMapf *> rgba;
    auto copy_of = [](GeoMapf * m) { return m->GetCopy(); };
    if(!palette.empty())
    {
        // a palette: every index to its color
        GeoMapf * idx = bands[0];
        for(int k = 0; k < 4; k++)
        {
            GeoMapf * m = idx->GetCopy0();
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++)
            {
                float v = idx->data[r][c];
                int i = pcr::isMV(v)? -1 : (int)(v);
                if(i < 0 || i >= (int)(palette.size())) { pcr::setMV(m->data[r][c]); continue; }
                const GDALColorEntry & e = palette[(size_t)(i)];
                m->data[r][c] = (float)(k == 0? e.c1 : k == 1? e.c2 : k == 2? e.c3 : e.c4);
            }
            rgba.push_back(m);
        }
        for(GeoMapf * b : bands) delete b;
        bands.clear();
    }else if(bands.size() <= 2)
    {
        // grey, with alpha
        rgba = {bands[0],copy_of(bands[0]),copy_of(bands[0])};
        if(bands.size() == 2) rgba.push_back(bands[1]);
        bands.clear();
    }else
    {
        rgba.assign(bands.begin(),bands.begin() + std::min<size_t>(bands.size(),4));
        for(size_t b = rgba.size(); b < bands.size(); b++) delete bands[b];
        bands.clear();
    }
    // an image without a place: in pixels, the first row at the top
    if(!georef)
    {
        for(GeoMapf *& m : rgba)
        {
            GeoMapf * u = new GeoMapf(MaskedRaster<float>(m->nrRows(),m->nrCols(),(double)(m->nrRows()),0.0,1.0,-1.0),"","");
            for(int r = 0; r < m->nrRows(); r++) for(int c = 0; c < m->nrCols(); c++) u->data[r][c] = m->data[r][c];
            delete m;
            m = u;
        }
    }
    std::string base = PathUtils::GetFileName(path);
    static const char * names[] = {"red","green","blue","alpha"};
    bool fixed = bytes || !palette.empty();
    std::vector<GeoMapf *> shown;
    for(size_t b = 0; b < rgba.size(); b++)
    {
        std::string n = GetDataCatalog().UniqueName(base + " " + names[b]);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(rgba[b],n,base,std::string("The ") + names[b] + " of the image " + base,path);
        if(it)
        {
            it->SetMeta("image",base);
            it->SetMeta("band",std::to_string(b + 1));
            if(fixed) it->SetMeta("range","0 255");
            shown.push_back(rgba[b]);
        }
    }
    if(shown.size() < 3)
    {
        return 0;
    }
    std::shared_ptr<UILayer> il = std::make_shared<FHImageLayer>(shown,bytes || !palette.empty()? 0.0 : std::nan(""),bytes || !palette.empty()? 255.0 : std::nan(""));
    il->SetName(base);
    size_t uid = AddLayer(il);
    ZoomToLayer(il);
    return uid;
}

size_t FFUIWindow::ShowImage(const std::vector<std::shared_ptr<DataItem>> & bands, const std::string & name, bool zoom)
{
    std::vector<GeoMapf *> m;
    for(const auto & b : bands) if(b && b->As<GeoMapf>()) m.push_back(b->As<GeoMapf>());
    if(m.size() < 3) return 0;
    for(GeoMapf * x : m) if(x->nrRows() != m[0]->nrRows() || x->nrCols() != m[0]->nrCols()) return 0;
    bool fixed = bands[0]->GetMeta("range","") == "0 255";
    std::shared_ptr<UILayer> il = std::make_shared<FHImageLayer>(std::vector<GeoMapf *>(m.begin(),m.begin() + std::min<size_t>(4,m.size())),fixed? 0.0 : std::nan(""),fixed? 255.0 : std::nan(""));
    il->SetName(name);
    size_t uid = AddLayer(il);
    if(zoom) ZoomToLayer(il);
    return uid;
}

void FFUIWindow::OpenDataInBackground(const std::string & path, std::shared_ptr<std::atomic<bool>> added)
{
    std::string name = PathUtils::GetFileName(path);
    std::shared_ptr<FHProgressTask> task = FHProgressStart("Opening " + name);
    task->Say("Reading the features");
    bool started = FHRunInBackground([this, path, name, task, added]()
    {
        std::function<void(double)> progress = [task](double p){ task->Set(p); };
        g_ff_vector_read_progress = &progress;
        std::shared_ptr<DataItem> item;
        try
        {
            item = DataCatalog::Read(path);
        }catch(...)
        {
            item = nullptr;
        }
        g_ff_vector_read_progress = nullptr;
        // a large file: opened here as well, so its extent, coordinate system and attributes are known on the map at once
        if(item)
        {
            if(fhvec::LargeShapes * lg = item->As<fhvec::LargeShapes>())
            {
                std::string err;
                lg->data->OpenNow(err);
            }
        }
        UIPost([this, item, path, name, task, added]()
        {
            if(!item)
            {
                task->Finish();
                if(added) *added = true;
                if(m_Shell) m_Shell->Message("Could not open",path,2);
                return;
            }
            std::shared_ptr<DataItem> it = GetDataCatalog().Add(item);
            if(it && it->Kind() == DataKind::Vector)
            {
                ShowData(it,true);
            }else if(it && m_Shell)
            {
                m_Shell->Message("Added to the data catalog",it->Name(),1);
            }
            if(added) *added = true;
            // a large file: the card follows its display cache until it is made
            fhvec::LargeShapes * lg = it? it->As<fhvec::LargeShapes>() : nullptr;
            if(lg != nullptr && lg->data->GetStatus().state == fhvec::Status::Preparing)
            {
                std::shared_ptr<fhvec::LargeVector> lv = lg->data;
                task->Restart("Display cache of " + name);
                task->Say("Large file: read from disk as needed; zoomed in, the features show meanwhile");
                task->poll = [lv](FHProgressTask & t)
                {
                    fhvec::Status st = lv->GetStatus();
                    t.Set(st.progress);
                    if(!st.message.empty()) t.Say(st.message);
                    if(st.state != fhvec::Status::Preparing) t.Finish();
                };
            }else
            {
                task->Finish();
            }
        });
    },"opening a file");
    if(!started)
    {
        task->Finish();
        if(added) *added = true;
    }
}

size_t FFUIWindow::OpenFile(std::string path, bool wait, std::shared_ptr<std::atomic<bool>> added)
{
    // there on return, unless it is read in the background below
    if(added) *added = true;
    {
        std::string low = path;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        // tile archives, PMTiles and MBTiles of any size: read tile by tile where the map is
        bool tiles = low.size() >= 8 && (low.substr(low.size() - 8) == ".pmtiles" || low.substr(low.size() - 8) == ".mbtiles");
        if(tiles || low.rfind("pmtiles://", 0) == 0 || low.rfind("mbtiles://", 0) == 0)
        {
            return AddPMTilesLayer(path) ? 1 : 0;
        }
    }
    FF_FILE_TYPE type = GetFileTypeFromExtension(path);
    // a recent file for the start window, unless it is an output of a run
    if(type == FF_FILE_TYPE::MAP || type == FF_FILE_TYPE::VECTOR)
    {
        FHRecentFileOpened(path);
    }
    switch(type)
    {
        case FF_FILE_TYPE::SCRIPT:
        case FF_FILE_TYPE::UNKNOWN:
        {
            if(m_Shell)
            {
                m_Shell->OpenScript(path);
            }
            return 0;
        }
        case FF_FILE_TYPE::MAP:
        {
            float mb = GetFileSizeMB(path);
            //rasters with more bands: every band in the data catalog, and a color composite of the first three
            int nbands = 1;
            {
                GDALDataset * ds = (GDALDataset *)(GDALOpen(path.c_str(),GA_ReadOnly));
                if(ds != nullptr)
                {
                    nbands = ds->GetRasterCount();
                    GDALClose(ds);
                }
            }
            //images (photos, scans, screenshots: png, jpg, webp, ...): in their real colors on the map
            if(mb < 400.0)
            {
                size_t uid = OpenImage(path);
                if(uid > 0)
                {
                    return uid;
                }
            }
            if(nbands > 1 && mb < 400.0)
            {
                std::vector<GeoMapf *> bands = readRasterList(path);
                std::string base = PathUtils::GetFileName(path);
                size_t first = 0;
                for(size_t b = 0; b < bands.size(); b++)
                {
                    std::string n = GetDataCatalog().UniqueName(base + " band " + std::to_string(b + 1));
                    std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(bands[b],n,base,"Band " + std::to_string(b + 1) + " of " + base,path);
                    if(b == 0 && it)
                    {
                        first = ShowData(it,true);
                    }
                }
                if(bands.size() >= 3)
                {
                    std::vector<GeoMapf *> rgb(bands.begin(),bands.begin() + (bands.size() >= 4 && nbands == 4? 4 : 3));
                    std::shared_ptr<UILayer> il = std::make_shared<FHImageLayer>(rgb);
                    il->SetName(base + " (colors)");
                    first = AddLayer(il);
                }
                return first;
            }
            if(mb < 400.0)
            {
                //files are added to the data catalog, so tools and scripts can use them
                std::shared_ptr<DataItem> item = GetDataCatalog().Load(path);
                if(!item)
                {
                    if(m_Shell) m_Shell->Message("Could not open",path,2);
                    return 0;
                }
                return ShowData(item,true);
            }
            //large rasters are read in parts while drawing
            std::shared_ptr<UILayer> rl = std::make_shared<MapRasterLayer>(new RasterDataProvider({path}));
            rl->SetName(PathUtils::GetFileName(path));
            size_t uid = AddLayer(rl);
            ZoomToLayer(rl);
            return uid;
        }
        case FF_FILE_TYPE::VECTOR:
        case FF_FILE_TYPE::TABLE:
        {
            // read in the background: the window goes on drawing, a card shows the progress
            if(!wait)
            {
                if(added) *added = false;
                OpenDataInBackground(path,added);
                return 0;
            }
            std::shared_ptr<DataItem> item = GetDataCatalog().Load(path);
            if(!item)
            {
                if(m_Shell) m_Shell->Message("Could not open",path,2);
                return 0;
            }
            if(item->Kind() == DataKind::Vector)
            {
                return ShowData(item,true);
            }
            if(m_Shell) m_Shell->Message("Added to the data catalog",item->Name(),1);
            return 0;
        }
        default:
        {
            std::shared_ptr<DataItem> item = GetDataCatalog().Load(path);
            if(item && m_Shell)
            {
                m_Shell->Message("Added to the data catalog",item->Name(),1);
            }
            return 0;
        }
    }
    return 0;
}

void FFUIWindow::SetProjection(GeoProjection p)
{
    m_MapWidget->SetProjection(p);
}

void FFUIWindow::RescaleUI(double rescale)
{
    m_UIScale *= rescale;
    m_UIScale = std::max(0.1,std::min(m_UIScale,10.0));
}

// --- data on the map ----------------------------------------------------------------------------------------------

void FFUIWindow::ZoomToLayer(std::shared_ptr<UILayer> l)
{
    if(!l || !l->IsGeo())
    {
        return;
    }
    std::shared_ptr<MapGeoLayer> geol = std::dynamic_pointer_cast<MapGeoLayer>(l);
    if(!geol)
    {
        return;
    }
    BoundingBox b = geol->GetExtent();
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(geol->GetProjection(),m_MapWidget->GetProjection());
    if(tr != nullptr)
    {
        b = tr->Transform(b);
    }
    if(b.GetSizeX() < 1e-12)
    {
        b.SetSizeX(1.0);
    }
    if(b.GetSizeY() < 1e-12)
    {
        b.SetSizeY(1.0);
    }
    //a little room around the data
    b.Scale(1.1);
    m_MapWidget->Set2DView(b,m_MapWidget->GetProjection(),true);
}

void FFUIWindow::ZoomToWGS84(const BoundingBox & b)
{
    BoundingBox bb = b;
    m_MapWidget->Set2DView(bb,GeoProjection::GetFromEPSG(4326),true);
}

// the whole Earth, from 60 S to 78 N (the land; web mercator grows without bound towards the poles). In web mercator
// directly: without the database of PROJ (proj.db not found) a box in degrees would be taken as metres, a few metres
// around 0,0 in the ocean
void FFUIWindow::ZoomToWorld()
{
    if(m_MapWidget->GetProjection().GetEPSG() == 3857)
    {
        const double R = 6378137.0, pi = 3.14159265358979323846;
        auto y = [&](double lat){ return R * std::log(std::tan(pi / 4.0 + lat * pi / 360.0)); };
        m_MapWidget->Set2DView(BoundingBox(-pi * R,pi * R,y(-60.0),y(78.0)),m_MapWidget->GetProjection(),true);
        return;
    }
    ZoomToWGS84(BoundingBox(-180,180,-60,78));
}

void FFUIWindow::ZoomToData()
{
    bool first = true;
    BoundingBox all;
    for(std::shared_ptr<UILayer> l : Layers())
    {
        if(l == m_BaseLayer || !l->IsGeo())
        {
            continue;
        }
        std::shared_ptr<MapGeoLayer> geol = std::dynamic_pointer_cast<MapGeoLayer>(l);
        if(!geol)
        {
            continue;
        }
        BoundingBox b = geol->GetExtent();
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(geol->GetProjection(),m_MapWidget->GetProjection());
        if(tr != nullptr)
        {
            b = tr->Transform(b);
        }
        if(first)
        {
            all = b;
            first = false;
        }else
        {
            all.MergeWith(b);
        }
    }
    if(!first)
    {
        all.Scale(1.1);
        m_MapWidget->Set2DView(all,m_MapWidget->GetProjection(),true);
    }
}

static void ApplyDefaultRasterGradient(std::shared_ptr<UILayer> l, const std::string & name)
{
    if(!l || !l->GetStyleRP())
    {
        return;
    }
    std::string low = name;
    std::transform(low.begin(),low.end(),low.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    if(low.find("water") != std::string::npos || low.find("depth") != std::string::npos || low.find("flood") != std::string::npos || low == "wh")
    {
        l->GetStyleRP()->m_ColorGradientb1 = GetDefaultGradient(GRADIENT_WH);
    }else if(low.find("velocity") != std::string::npos || low.find("speed") != std::string::npos)
    {
        if(const FHGradientPreset * p = FHFindGradient("Velocity"))
        {
            ColorGradient cg = FHGradientOf(*p);
            if(!cg.m_Gradient_Colors.empty())
            {
                cg.m_Gradient_Colors.front().a = 0.0f;
            }
            l->GetStyleRP()->m_ColorGradientb1 = cg;
        }
    }else if(low.find("discharge") != std::string::npos)
    {
        if(const FHGradientPreset * p = FHFindGradient("Discharge"))
        {
            l->GetStyleRP()->m_ColorGradientb1 = FHGradientOf(*p);
        }
    }
}

size_t FFUIWindow::ShowData(std::shared_ptr<DataItem> item, bool zoom)
{
    if(!item)
    {
        return 0;
    }
    std::shared_ptr<UILayer> rl;
    if(GeoMapf * m = item->As<GeoMapf>())
    {
        rl = std::make_shared<MapRasterLayer>(*m);
    }else if(ShapeFile * s = item->As<ShapeFile>())
    {
        rl = std::make_shared<MapVectorLayer>(ShapeFile(*s));
    }else if(fhvec::LargeShapes * lg = item->As<fhvec::LargeShapes>())
    {
        // a large file: drawn from its display cache, read from disk as needed
        rl = std::make_shared<MapVectorLayer>(lg->data);
    }else
    {
        return 0;
    }
    rl->SetName(item->Name());
    if(!item->Source().empty())
    {
        rl->SetFileNames(std::vector<std::string>{item->Source()});
    }
    if(item->As<GeoMapf>() != nullptr)
    {
        ApplyDefaultRasterGradient(rl,item->Name());
    }
    //the first data on the map: zoom to it
    bool first_data = true;
    for(std::shared_ptr<UILayer> l : Layers())
    {
        if(l != m_BaseLayer)
        {
            first_data = false;
        }
    }
    size_t uid = AddLayer(rl);
    if(first_data || zoom)
    {
        ZoomToLayer(rl);
    }
    return uid;
}

// the transformations between the map and longitude/latitude, made again only when the system of the map changes
// (making one takes milliseconds, and the tools on the map transform many points every frame)
void FFUIWindow::UpdateMapTransformers()
{
    std::lock_guard<std::mutex> lock(m_MapTrMutex);
    if(m_MapTrVersion == m_MapWidget->ProjectionVersion() && m_MapToWgs && m_WgsToMap)
    {
        return;
    }
    GeoProjection mp = m_MapWidget->GetProjection();
    GeoProjection wgs = GeoProjection::GetFromEPSG(4326);
    m_MapToWgs = GeoCoordTransformer::GetCoordTransformerSP(mp,wgs);
    m_WgsToMap = GeoCoordTransformer::GetCoordTransformerSP(wgs,mp);
    m_MapTrVersion = m_MapWidget->ProjectionVersion();
}

bool FFUIWindow::MapToWGS84(double x, double y, double & lon, double & lat)
{
    UpdateMapTransformers();
    lon = x;
    lat = y;
    std::lock_guard<std::mutex> lock(m_MapTrMutex);
    if(m_MapToWgs) m_MapToWgs->Transform(1,&lon,&lat);
    return std::isfinite(lon) && std::isfinite(lat) && std::fabs(lon) < 1e30;
}

bool FFUIWindow::WGS84ToMap(double lon, double lat, double & x, double & y)
{
    UpdateMapTransformers();
    x = lon;
    y = lat;
    std::lock_guard<std::mutex> lock(m_MapTrMutex);
    if(m_WgsToMap) m_WgsToMap->Transform(1,&x,&y);
    return std::isfinite(x) && std::isfinite(y) && std::fabs(x) < 1e30;
}

// the coordinate system of the map: the view stays where it is
bool FFUIWindow::SetMapCrs(const std::string & crs, std::string & err)
{
    std::string c = crs.empty()? std::string("EPSG:3857") : crs;
    GeoProjection p = GeoProjection::FromUserInput(c);
    if(!p.IsValid() || p.IsGeneric())
    {
        err = "Not a coordinate system: " + crs;
        return false;
    }
    // in the 3D view the map stays in pseudo mercator: the system is for the 2D map, set when the 3D view ends
    if(m_Is3D && !m_MapCrs2D.empty())
    {
        m_MapCrs2D = c;
        m_MapProjection2D = p;
        return true;
    }
    SetMapProjection(p);
    m_MapCrs = c;
    return true;
}

// the projection of the map; the view keeps its center and its width (the old view in the new system)
bool FFUIWindow::SetMapProjection(const GeoProjection & p)
{
    BoundingBox old = m_MapWidget->ViewExtent();
    GeoProjection from = m_MapWidget->GetProjection();
    m_MapWidget->SetProjection(p);
    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(from,p);
    if(tr != nullptr)
    {
        BoundingBox nb = tr->Transform(old);
        double cx = 0.5 * (nb.GetMinX() + nb.GetMaxX()), cy = 0.5 * (nb.GetMinY() + nb.GetMaxY());
        double w = nb.GetSizeX();
        double h = w * (double)(std::max(1,m_MapWidget->size()[1])) / (double)(std::max(1,m_MapWidget->size()[0]));
        if(std::isfinite(cx) && std::isfinite(cy) && w > 0.0 && std::isfinite(w))
        {
            m_MapWidget->Set2DView(BoundingBox(cx - 0.5 * w,cx + 0.5 * w,cy - 0.5 * h,cy + 0.5 * h),p,false);
        }
    }
    return true;
}

bool FFUIWindow::GetViewRegionWGS84(BoundingBox & b)
{
    BoundingBox v = m_MapWidget->ViewExtent();
    UpdateMapTransformers();
    {
        std::lock_guard<std::mutex> lock(m_MapTrMutex);
        if(m_MapToWgs != nullptr)
        {
            v = m_MapToWgs->Transform(v);
        }
    }
    double minx = std::max(-180.0,v.GetMinX());
    double maxx = std::min(180.0,v.GetMaxX());
    double miny = std::max(-90.0,v.GetMinY());
    double maxy = std::min(90.0,v.GetMaxY());
    if(!(maxx > minx) || !(maxy > miny))
    {
        return false;
    }
    b = BoundingBox(minx,maxx,miny,maxy);
    return true;
}

void FFUIWindow::ShowLiveMap(GeoMapf * map, const std::string & name, bool new_layer)
{
    if(map == nullptr)
    {
        return;
    }
    if(!new_layer && m_LiveLayer)
    {
        MapRasterLayer * mrl = dynamic_cast<MapRasterLayer*>(m_LiveLayer.get());
        if(mrl != nullptr)
        {
            LockLayers();
            bool ok = mrl->DirectReplace({map});
            UnLockLayers();
            if(ok)
            {
                return;
            }
        }
    }
    bool first = !m_LiveLayer || new_layer;
    RemoveLiveMap();
    m_LiveLayer = std::make_shared<MapRasterLayer>(*map);
    m_LiveLayer->SetName(name);
    ApplyDefaultRasterGradient(m_LiveLayer,name);
    // the water height of a live simulation on a fixed scale of 0 to 15 m, not stretched over the first small depths
    if(name.rfind("Water height",0) == 0)
    {
        m_LiveLayer->GetStyleRP()->m_Intervalb1.m_min = 0.0;
        m_LiveLayer->GetStyleRP()->m_Intervalb1.m_max = 15.0;
    }
    AddLayer(m_LiveLayer);
    if(first)
    {
        ZoomToLayer(m_LiveLayer);
    }
}

//the speed of the longest and reddest arrow: a high percentile of the flowing cells, so a few extreme cells
//(edges, steep drops) do not make all other arrows the same small stub
static double FHVectorReference(GeoMapf * vx, GeoMapf * vy)
{
    std::vector<float> m;
    m.reserve(4096);
    int step = std::max(1,(int)(std::sqrt((double)(vx->nrRows()) * vx->nrCols()/250000.0)));
    for(int r = 0; r < vx->nrRows() && r < vy->nrRows(); r += step)
    {
        for(int c = 0; c < vx->nrCols() && c < vy->nrCols(); c += step)
        {
            float a = vx->data[r][c], b = vy->data[r][c];
            if(pcr::isMV(a) || pcr::isMV(b) || !std::isfinite(a) || !std::isfinite(b))
            {
                continue;
            }
            float v = std::sqrt(a * a + b * b);
            if(v > 0.005f && v < 100.0f)
            {
                m.push_back(v);
            }
        }
    }
    if(m.size() < 10)
    {
        return 0.0;
    }
    size_t k = (size_t)(0.95 * (m.size() - 1));
    std::nth_element(m.begin(),m.begin() + k,m.end());
    return std::max(0.05,std::min(20.0,(double)(m[k])));
}

void FFUIWindow::ShowLiveVectorField(GeoMapf * vx, GeoMapf * vy, const std::string & name, bool new_layer)
{
    if(vx == nullptr || vy == nullptr)
    {
        return;
    }
    double ref = FHVectorReference(vx,vy);
    //the range of the arrows follows the flow, unless it was set by hand (then it differs from the last automatic one)
    auto set_ref = [this, ref](UILayer * l)
    {
        if(l == nullptr || !(ref > 0.0))
        {
            return;
        }
        MapLayerStyle * st = l->GetStyleRP();
        bool automatic = (st->m_Intervalb1.m_min == 0.0 && st->m_Intervalb1.m_max == 0.0) ||
                         (st->m_Intervalb1.m_min == 0.0 && std::fabs(st->m_Intervalb1.m_max - m_LiveVectorRef) < 1e-9);
        if(!automatic)
        {
            return;
        }
        //only larger steps, so the arrows do not flicker from step to step
        if(m_LiveVectorRef > 0.0 && std::fabs(ref - m_LiveVectorRef) < 0.2 * m_LiveVectorRef)
        {
            return;
        }
        m_LiveVectorRef = ref;
        st->m_Intervalb1.m_min = 0.0;
        st->m_Intervalb1.m_max = ref;
    };
    if(!new_layer && m_LiveVectorLayer)
    {
        MapRasterLayer * mrl = dynamic_cast<MapRasterLayer*>(m_LiveVectorLayer.get());
        if(mrl != nullptr)
        {
            LockLayers();
            bool ok = mrl->DirectReplace({vx,vy});
            if(ok)
            {
                set_ref(mrl);
            }
            UnLockLayers();
            if(ok)
            {
                return;
            }
        }
    }
    RemoveLiveVectorField();
    m_LiveVectorRef = 0.0;
    m_LiveVectorLayer = std::make_shared<MapRasterLayer>(*vx,*vy);
    m_LiveVectorLayer->SetName(name);
    set_ref(m_LiveVectorLayer.get());
    AddLayer(m_LiveVectorLayer);
}

void FFUIWindow::RemoveLiveVectorField()
{
    if(m_LiveVectorLayer)
    {
        m_MapWidget->RemoveLayer(m_LiveVectorLayer);
        m_LiveVectorLayer.reset();
    }
}

void FFUIWindow::RemoveLiveMap()
{
    if(m_LiveLayer)
    {
        m_MapWidget->RemoveLayer(m_LiveLayer);
        m_LiveLayer.reset();
    }
    RemoveLiveVectorField();
}

void FFUIWindow::AddVectorFieldLayer(const std::string & vx_file, const std::string & vy_file, const std::string & name)
{
    std::shared_ptr<MapRasterLayer> l = std::make_shared<MapRasterLayer>(vx_file,vy_file);
    l->SetName(name.empty()? "Vector field" : name);
    AddLayer(l);
}

void FFUIWindow::AddVectorFieldLayer(GeoMapf * vx, GeoMapf * vy, const std::string & name)
{
    if(vx == nullptr || vy == nullptr) return;
    std::shared_ptr<MapRasterLayer> l = std::make_shared<MapRasterLayer>(*vx,*vy);
    l->SetName(name.empty()? "Vector field" : name);
    double ref = FHVectorReference(vx,vy);
    if(ref > 0.0)
    {
        l->GetStyleRP()->m_Intervalb1.m_min = 0.0;
        l->GetStyleRP()->m_Intervalb1.m_max = ref;
    }
    AddLayer(l);
}

bool FFUIWindow::AddPMTilesLayer(const std::string & path_or_url, const std::string & name, const std::string & height_attr)
{
    std::string src = path_or_url;
    if(src.rfind("pmtiles://", 0) == 0 || src.rfind("mbtiles://", 0) == 0)
    {
        src = src.substr(10);
    }
    //the archive is opened in the background (a remote one reads its header and directory first), then added; its
    //tiles are read when the map shows them, so archives of any size open at once
    FHRunInBackground([this, src, name, height_attr]()
    {
        std::shared_ptr<PMTiles::TileArchive> archive = PMTiles::OpenTileArchive(src);
        bool ok = archive->Initialize();
        std::string err = archive->Error();
        UIPost([this, archive, ok, err, src, name, height_attr]()
        {
            if(!ok)
            {
                std::string msg = "Tiles not added: " + src + (err.empty()? std::string() : " (" + err + ")");
                GetCommandLog().Message("system",msg);
                if(m_Shell) m_Shell->Message("Tiles not added",src + (err.empty()? std::string() : "\n" + err),2);
                return;
            }
            AddPMTilesArchive(archive,src,name,height_attr);
        });
    },"opening the tiles");
    return true;
}

// a raster tile (PNG, JPEG, WebP) as an image; what stb can not read (WebP) through the drivers of GDAL
static std::shared_ptr<::Image> FHTileImage(const std::vector<uint8_t> & bytes)
{
    if(bytes.empty())
    {
        return nullptr;
    }
    auto img = std::make_shared<::Image>(bytes);
    if(img->GetWidth() > 0 && img->GetHeight() > 0 && img->GetDataPtr() != nullptr)
    {
        return img;
    }
    static std::atomic<uint64_t> counter{0};
    std::string vsi = "/vsimem/fhtile_" + std::to_string(counter.fetch_add(1)) + ".img";
    VSIFCloseL(VSIFileFromMemBuffer(vsi.c_str(),const_cast<GByte *>(bytes.data()),(vsi_l_offset)(bytes.size()),FALSE));
    std::shared_ptr<::Image> out;
    if(GDALDatasetH ds = GDALOpenEx(vsi.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr))
    {
        int w = GDALGetRasterXSize(ds), h = GDALGetRasterYSize(ds), nb = std::min(4,GDALGetRasterCount(ds));
        if(w > 0 && h > 0 && nb > 0 && w <= 4096 && h <= 4096)
        {
            unsigned char * px = (unsigned char *)(std::malloc((size_t)(w) * (size_t)(h) * (size_t)(nb)));
            int bands[4] = {1,2,3,4};
            if(px != nullptr && GDALDatasetRasterIO(ds,GF_Read,0,0,w,h,px,w,h,GDT_Byte,nb,bands,nb,nb * w,1) == CE_None)
            {
                out = std::make_shared<::Image>(px,(unsigned int)(nb),(unsigned int)(w),(unsigned int)(h));
            }else
            {
                std::free(px);
            }
        }
        GDALClose(ds);
    }
    VSIUnlink(vsi.c_str());
    return out;
}

void FFUIWindow::AddPMTilesArchive(std::shared_ptr<PMTiles::TileArchive> archive, const std::string & src, const std::string & name, const std::string & height_attr)
{
    std::string layer_name = name;
    if(layer_name.empty())
    {
        size_t pos = src.find_last_of("/\\");
        layer_name = pos == std::string::npos ? src : src.substr(pos + 1);
    }
    std::shared_ptr<UILayer> layer;
    if(archive->IsVector())
    {
        auto pl = std::make_shared<MapPMTilesLayer>(archive, height_attr);
        // the features of thematic archives are kept for a click on them: not those of detailed basemaps, too large
        pl->m_KeepFeatures = archive->MaxZoom() <= 12;
        layer = pl;
    }else
    {
        //raster tiles (PNG, JPEG, WebP): drawn in their colors, as the tiles of a web map, read from the archive
        const double e = 20037508.342789;
        TileServerInfo info;
        for(int z = 0; z <= std::max(0,std::min(22,archive->MaxZoom())); z++)
        {
            int n = 1 << z;
            info.AddZoomLevel(z,256,256,n,n,-e,-e,e,e);
        }
        info.SetCacheSize(400);
        info.SetMinMax(0,1);
        info.SetOutOfBoundBackupLevel(2);
        info.SetIsTiff(false);
        info.SetName(layer_name);
        info.SetBoundingBox(archive->GetBoundingBox3857());
        info.SetUrl(src);
        info.SetProjection(GeoProjection::GetFromEPSG(3857));
        int minz = archive->MinZoom();
        info.SetCustomImageFetcher([archive, minz](int z, int x, int y) -> std::shared_ptr<::Image>
        {
            std::vector<uint8_t> bytes;
            if(z < minz || !archive->GetTile(z, x, y, bytes) || bytes.empty()) return nullptr;
            return FHTileImage(bytes);
        });
        layer = std::make_shared<MapWebTileLayer>(info);
    }
    layer->SetName(layer_name);
    layer->SetFileNames({src});
    AddLayer(layer);
    {
        // its zoom levels and area: for the grid of its tiles, see FHShell::DrawTileGrids
        FHTileLayerInfo ti;
        ti.kind = archive->Kind();
        ti.source = src;
        ti.min_zoom = archive->MinZoom();
        ti.max_zoom = archive->MaxZoom();
        BoundingBox b = archive->GetBoundingBox3857();
        ti.west = b.GetMinX(); ti.east = b.GetMaxX(); ti.south = b.GetMinY(); ti.north = b.GetMaxY();
        ti.vector = archive->IsVector();
        m_TileLayers[layer->GetUID()] = ti;
    }
    //a layer of a part of the world: shown; one of the whole world keeps the view
    if(archive->GetBoundingBox3857().GetSizeX() < 1.0e7)
    {
        ZoomToLayer(layer);
    }
}

bool FFUIWindow::AddLeftMenu(std::string name, std::string templ)
{
    if(m_Shell)
    {
        m_Shell->Message("Menus from scripts","Menus made by scripts are not available in this version, use the tools and the ribbon",0);
    }
    return false;
}

// --- events ---------------------------------------------------------------------------------------------------------

void FFUIWindow::OnFrame()
{
    if(m_dolayout)
    {
        m_dolayout = false;
        performLayout();
    }
    m_LayerMutex.lock();
    for(size_t i = 0; i < m_ReplaceList.size(); i++)
    {
        m_MapWidget->ReplaceLayer(m_ReplaceList[i].first,m_ReplaceList[i].second);
    }
    m_ReplaceList.clear();
    m_LayerMutex.unlock();

    //functions of scripts that change the interface
    UIInvokeQueue::Get().Process();

    UpdateLiveSources();
    UpdateAdaptiveTerrain();
    ApplyProjectPending();
}

// the adaptive terrain view (hillshade mode 3): the range of the colors from the elevation in view (1 to 99 %), and an
// exaggeration of the shade for the relief in view (flat areas get more); made again when the view changed, at most a
// few times a second
void FFUIWindow::UpdateAdaptiveTerrain()
{
    struct ViewState { BoundingBox view; double t = -1.0; const void * data = nullptr; };
    static std::map<size_t,ViewState> states;
    BoundingBox vb;
    bool have_view = false;
    double now = glfwGetTime();
    for(std::shared_ptr<UILayer> l : Layers())
    {
        if(!l || l == m_BaseLayer || !l->IsActive() || l->GetStyleRP() == nullptr)
        {
            continue;
        }
        // a range set by hand stays: only the exaggeration of the adaptive view follows the view then
        bool adaptive = l->IsHillshade() && l->GetStyleRP()->m_HSMode == 3;
        bool keep_range = l->GetStyleRP()->m_RangeManual && !l->GetStyleRP()->m_RangeFollowView;
        if(!adaptive && !l->GetStyleRP()->m_RangeFollowView)
        {
            continue;
        }
        std::shared_ptr<DataItem> di = GetDataCatalog().Find(l->GetName());
        GeoMapf * m = di? di->As<GeoMapf>() : nullptr;
        if(m == nullptr)
        {
            // not in memory: the exaggeration is made from the cells that are drawn, see DrawRasterBufferToScreen
            if(adaptive) l->GetStyleRP()->m_HSAutoZ = -1.0;
            continue;
        }
        if(!have_view)
        {
            if(!GetViewRegionWGS84(vb)) return;
            have_view = true;
        }
        ViewState & vs = states[l->GetUID()];
        bool same = vs.data == (const void *)(m) && std::fabs(vs.view.GetMinX() - vb.GetMinX()) < 1e-9 && std::fabs(vs.view.GetMaxX() - vb.GetMaxX()) < 1e-9 &&
                    std::fabs(vs.view.GetMinY() - vb.GetMinY()) < 1e-9 && std::fabs(vs.view.GetMaxY() - vb.GetMaxY()) < 1e-9;
        if(same || now - vs.t < 0.15)
        {
            continue;
        }
        BoundingBox vm;
        if(!FHViewInMap(m,vb,vm))
        {
            continue;
        }
        FHHistogram h = FHHistogramOfMap(m,32,&vm);
        double mn = 0.0, mx = 0.0;
        double plo = l->GetStyleRP()->m_RangeFollowView? l->GetStyleRP()->m_RangePLow : 1.0;
        double phi = l->GetStyleRP()->m_RangeFollowView? l->GetStyleRP()->m_RangePHigh : 99.0;
        if(!FHRangeFromHistogram(h,plo,phi,mn,mx))
        {
            continue;
        }
        vs.view = vb;
        vs.t = now;
        vs.data = m;
        MapLayerStyle * st = l->GetStyleRP();
        if(!keep_range)
        {
            st->m_Intervalb1.m_min = mn;
            st->m_Intervalb1.m_max = mx;
        }
        // the width of the view in meters against the relief in it: a relief of 5 % of the width shows as it is, less
        //relief gets more exaggeration, so flat land and hills both show their forms
        double lat = 0.5 * (vb.GetMinY() + vb.GetMaxY());
        double width_m = std::fabs(vb.GetMaxX() - vb.GetMinX()) * 111320.0 * std::max(0.05,std::cos(lat * 3.14159265358979/180.0));
        double relief = std::max(0.25,mx - mn);
        st->m_HSAutoZ = std::clamp(0.05 * width_m/relief,1.0,12.0);
    }
}

void FFUIWindow::TrackSource(const std::string & layer, const std::string & source_id, const std::string & url, int band)
{
    std::string cog_url = url;
    if(cog_url.empty() && !source_id.empty())
    {
        if(const FHDataSource * found = FHFindDataSource(source_id))
        {
            if(found->kind == "cog")
            {
                cog_url = found->source;
            }
        }
    }
    if(!cog_url.empty())
    {
        std::string err;
        std::shared_ptr<COG::COGTiff> cog = FHOpenCog(cog_url, err);
        if(cog)
        {
            int cog_band = std::max(1, band + 1);
            TileServerInfo info = TileServerInfo::GetCogTileServer(layer, [cog, cog_band](int z, int x, int y) -> std::vector<std::shared_ptr<GeoMapf>>
            {
                //the web mercator tile, read from the file in its own coordinates and resampled cell by cell (rows of
                //a mercator tile are not evenly spaced in latitude: reading the corner box alone stretches the tile)
                const int N = 256;
                double world_min = -20037508.342789;
                double world_size = 40075016.685578;
                double tile_size = world_size / (double)(1 << z);
                double x0 = world_min + x * tile_size;
                double y1 = -world_min - y * tile_size;
                double cell = tile_size / N;
                std::vector<double> px((size_t)(N) * N), py((size_t)(N) * N);
                for(int r = 0; r < N; r++)
                {
                    for(int c = 0; c < N; c++)
                    {
                        px[(size_t)(r) * N + c] = x0 + (c + 0.5) * cell;
                        py[(size_t)(r) * N + c] = y1 - (r + 0.5) * cell;
                    }
                }
                //to the coordinates of the file: the transformation made once per thread and file, applied to a coarse
                //grid of 17 x 17 points of the tile and interpolated between them (the projections are smooth within a
                //tile; transforming all 65536 cells took most of the time of a tile)
                std::string wkt = cog->GetProjection();
                bool same = wkt.empty();
                if(!same)
                {
                    struct CachedCT
                    {
                        std::string wkt;
                        std::unique_ptr<OGRCoordinateTransformation> ct;
                        bool identity = false;
                    };
                    thread_local CachedCT cache;
                    if(cache.wkt != wkt || (!cache.ct && !cache.identity))
                    {
                        cache.wkt = wkt;
                        cache.ct.reset();
                        cache.identity = false;
                        OGRSpatialReference from, to;
                        from.importFromEPSG(3857);
                        from.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                        if(to.importFromWkt(wkt.c_str()) != OGRERR_NONE) return {};
                        to.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                        if(from.IsSame(&to))
                        {
                            cache.identity = true;
                        }else
                        {
                            cache.ct.reset(OGRCreateCoordinateTransformation(&from, &to));
                            if(!cache.ct) return {};
                        }
                    }
                    if(!cache.identity)
                    {
                        const int G = 17;
                        std::vector<double> gx((size_t)(G) * G), gy((size_t)(G) * G);
                        for(int r = 0; r < G; r++)
                        {
                            for(int c = 0; c < G; c++)
                            {
                                gx[(size_t)(r) * G + c] = x0 + (c * (double)(N)/(G - 1)) * cell;
                                gy[(size_t)(r) * G + c] = y1 - (r * (double)(N)/(G - 1)) * cell;
                            }
                        }
                        std::vector<int> okg((size_t)(G) * G, 1);
                        bool all = cache.ct->Transform((int)(gx.size()), gx.data(), gy.data(), nullptr, okg.data());
                        for(size_t k = 0; k < okg.size() && all; k++) all = okg[k] != 0 && std::isfinite(gx[k]) && std::isfinite(gy[k]);
                        if(!all)
                        {
                            // some points outside the projection: every cell on its own
                            cache.ct->Transform((int)(px.size()), px.data(), py.data());
                        }else
                        {
                            double step = (double)(N)/(G - 1);
                            for(int r = 0; r < N; r++)
                            {
                                double fr = (r + 0.5)/step;
                                int r0 = std::min(G - 2, (int)(fr));
                                double tr = fr - r0;
                                for(int c = 0; c < N; c++)
                                {
                                    double fc = (c + 0.5)/step;
                                    int c0 = std::min(G - 2, (int)(fc));
                                    double tcc = fc - c0;
                                    size_t a = (size_t)(r0) * G + c0, b = a + 1, d = a + G, e = d + 1;
                                    size_t i = (size_t)(r) * N + c;
                                    px[i] = (gx[a] * (1 - tcc) + gx[b] * tcc) * (1 - tr) + (gx[d] * (1 - tcc) + gx[e] * tcc) * tr;
                                    py[i] = (gy[a] * (1 - tcc) + gy[b] * tcc) * (1 - tr) + (gy[d] * (1 - tcc) + gy[e] * tcc) * tr;
                                }
                            }
                        }
                    }
                }
                double mnx = 1e300, mxx = -1e300, mny = 1e300, mxy = -1e300;
                for(size_t i = 0; i < px.size(); i++)
                {
                    if(!std::isfinite(px[i]) || !std::isfinite(py[i]) || std::fabs(px[i]) > 1e15) continue;
                    mnx = std::min(mnx, px[i]); mxx = std::max(mxx, px[i]);
                    mny = std::min(mny, py[i]); mxy = std::max(mxy, py[i]);
                }
                if(!(mxx > mnx) || !(mxy > mny)) return {};
                // a little larger than the tile, at the resolution of the tile
                double ex = (mxx - mnx) / N, ey = (mxy - mny) / N;
                mnx -= ex; mxx += ex; mny -= ey; mxy += ey;
                std::shared_ptr<GeoMapf> src = cog->GetRegion(mnx, mxy, mxx, mny, N + 2, N + 2, -1, cog_band);
                if(!src) return {};
                int sr = src->nrRows(), sc = src->nrCols();
                double sdx = (mxx - mnx) / sc, sdy = (mxy - mny) / sr;
                MaskedRaster<float> out(N, N, y1, x0, cell, -cell);
                bool any = false;
                for(int r = 0; r < N; r++)
                {
                    for(int c = 0; c < N; c++)
                    {
                        size_t i = (size_t)(r) * N + c;
                        pcr::setMV(out[r][c]);
                        if(!std::isfinite(px[i]) || !std::isfinite(py[i])) continue;
                        int ci = (int)((px[i] - mnx) / sdx);
                        int ri = (int)((mxy - py[i]) / sdy);
                        if(ci < 0 || ri < 0 || ci >= sc || ri >= sr) continue;
                        float v = src->data[ri][ci];
                        if(!pcr::isMV(v))
                        {
                            out[r][c] = v;
                            any = true;
                        }
                    }
                }
                // a tile without data is still a tile: drawn empty, not replaced by a coarser one
                (void)(any);
                return {std::make_shared<GeoMapf>(std::move(out), GeoProjection::GetFromEPSG(3857).GetWKT(), "COGTile")};
            });
            {
                //remembered for the band picker, the legend and the value at the cursor
                CogLayer cl;
                cl.url = cog_url;
                cl.source_id = source_id;
                cl.bands = std::max(1,cog->GetBands());
                cl.band = std::min(std::max(0,band),cl.bands - 1);
                cl.cog = cog;
                if(const FHDataSource * found = FHFindDataSource(source_id))
                {
                    cl.labels = found->band_labels;
                }
                std::lock_guard<std::mutex> lock(m_CogMutex);
                m_CogLayers[layer] = cl;
            }
            std::shared_ptr<UILayer> old = GetLayerByName(layer);
            auto tl = std::make_shared<MapWebTileLayer>(info);
            tl->SetName(layer);
            if(old)
            {
                *(tl->GetStyleRP()) = *(old->GetStyleRP());
                tl->SetActive(old->IsActive());
                tl->SetHillshade(old->IsHillshade());
                ReplaceLayer(old, tl);
            }else
            {
                ApplyDefaultRasterGradient(tl, layer);
                AddLayer(tl);
            }
            return;
        }
    }

    auto ls = std::make_shared<LiveSource>();
    ls->layer = layer;
    ls->source_id = source_id;
    ls->url = url;
    ls->band = band;
    //what was loaded: the view at that moment
    ls->extent = m_MapWidget->ViewExtent();
    ls->has_extent = true;
    ls->last_view = ls->extent;
    m_LiveSources.push_back(ls);
}

bool FFUIWindow::GetCogLayer(const std::string & layer, CogLayer & out)
{
    std::lock_guard<std::mutex> lock(m_CogMutex);
    auto it = m_CogLayers.find(layer);
    if(it == m_CogLayers.end())
    {
        return false;
    }
    out = it->second;
    return true;
}

bool FFUIWindow::SetCogBand(const std::string & layer, int band)
{
    CogLayer cl;
    if(!GetCogLayer(layer,cl) || band < 0 || band >= cl.bands)
    {
        return false;
    }
    if(band == cl.band)
    {
        return true;
    }
    //the same layer with the other band (TrackSource keeps the colors of the old layer); the range of the colors is
    //found again for the values of the other band
    std::shared_ptr<UILayer> old = GetLayerByName(layer);
    if(old && old->GetStyleRP() != nullptr)
    {
        old->GetStyleRP()->m_Intervalb1 = Interval(0.0,0.0);
    }
    TrackSource(layer,cl.source_id,cl.url,band);
    return true;
}

bool FFUIWindow::CogValueAt(const std::string & layer, double lon, double lat, double & v)
{
    CogLayer cl;
    if(!GetCogLayer(layer,cl) || !cl.cog)
    {
        return false;
    }
    double x = lon, y = lat;
    FHToCogCrs(cl.cog->GetProjection(),4326,x,y);
    std::shared_ptr<GeoMapf> m = cl.cog->GetPixel(x,y,cl.band + 1);
    if(!m || m->nrRows() < 1 || m->nrCols() < 1 || pcr::isMV(m->data[0][0]) || !std::isfinite(m->data[0][0]))
    {
        return false;
    }
    v = m->data[0][0];
    return true;
}

void FFUIWindow::UpdateLiveSources()
{
    double now = glfwGetTime();
    for(size_t i = 0; i < m_LiveSources.size(); i++)
    {
        std::shared_ptr<LiveSource> ls = m_LiveSources[i];
        std::shared_ptr<UILayer> layer = GetLayerByName(ls->layer);
        if(!layer)
        {
            //the layer was removed
            m_LiveSources.erase(m_LiveSources.begin() + i);
            i--;
            continue;
        }
        if(ls->busy || !layer->IsActive())
        {
            continue;
        }
        BoundingBox view = m_MapWidget->ViewExtent();
        if(view.GetMinX() != ls->last_view.GetMinX() || view.GetMaxX() != ls->last_view.GetMaxX() || view.GetMinY() != ls->last_view.GetMinY() || view.GetMaxY() != ls->last_view.GetMaxY())
        {
            ls->last_view = view;
            ls->changed = now;
            continue;
        }
        //the view is still for a moment: read again when it is outside what is loaded, or much smaller or larger
        if(now - ls->changed < 0.4)
        {
            continue;
        }
        bool outside = !ls->has_extent || view.GetMinX() < ls->extent.GetMinX() || view.GetMaxX() > ls->extent.GetMaxX() || view.GetMinY() < ls->extent.GetMinY() || view.GetMaxY() > ls->extent.GetMaxY();
        bool zoomed = ls->has_extent && view.GetSizeX() * 4.0 < ls->extent.GetSizeX();
        if(!outside && !zoomed)
        {
            continue;
        }
        FHDataSource src;
        const FHDataSource * found = ls->source_id.empty()? nullptr : FHFindDataSource(ls->source_id);
        if(found != nullptr)
        {
            src = *found;
        }else
        {
            src.id = ls->url;
            src.title = ls->layer;
            src.kind = "cog";
            src.source = ls->url;
        }
        //a margin around the view, so small moves need no reading
        BoundingBox area = view;
        area.Scale(1.6);
        int pixels = std::min(2048,std::max(256,(int)(m_MapWidget->size()[0] * pixelRatio() * 1.6)));
        ls->busy = true;
        std::weak_ptr<LiveSource> weak = ls;
        FHRunInBackground([this, weak, src, area, pixels]()
        {
            std::string err;
            std::vector<GeoMapf *> bands = FHFetchDataSource(src,area,pixels,err);
            UIPost([this, weak, bands, area]()
            {
                std::shared_ptr<LiveSource> l = weak.lock();
                if(!l)
                {
                    for(GeoMapf * m : bands) delete m;
                    return;
                }
                l->busy = false;
                if((int)(bands.size()) <= l->band)
                {
                    for(GeoMapf * m : bands) delete m;
                    return;
                }
                std::shared_ptr<UILayer> old = GetLayerByName(l->layer);
                if(!old)
                {
                    for(GeoMapf * m : bands) delete m;
                    return;
                }
                GeoMapf * m = bands[l->band];
                for(size_t b = 0; b < bands.size(); b++)
                {
                    if((int)(b) != l->band) delete bands[b];
                }
                //the new layer keeps the name, the colors, the range and the opacity
                std::shared_ptr<UILayer> nl = std::make_shared<MapRasterLayer>(*m);
                nl->SetName(l->layer);
                *(nl->GetStyleRP()) = *(old->GetStyleRP());
                nl->SetActive(old->IsActive());
                nl->SetHillshade(old->IsHillshade());
                std::shared_ptr<DataItem> item = GetDataCatalog().Find(l->layer);
                GetDataCatalog().Set<GeoMapf>(m,l->layer,item? item->Category() : std::string());
                ReplaceLayer(old,nl);
                l->extent = area;
                l->has_extent = true;
            });
        },"the heights of the 3D view");
    }
}

void FFUIWindow::OnMouseScroll(double x,double y)
{
    if(m_Shell)
    {
        m_Shell->OnScroll(x,y);
        if(m_Shell->WantMouse())
        {
            return;
        }
    }
    scrollCallbackEvent(x, y);
}

void FFUIWindow::OnMouseMove(double x,double y)
{
    if(m_Shell)
    {
        m_Shell->OnMouseMove(x,y);
    }
    //nanogui keeps the cursor position (the map needs it also under the interface, for drags that leave the map)
    cursorPosCallbackEvent(x,y);
}

void FFUIWindow::OnMouseKey(int key,int action,int mods)
{
    if(m_Shell)
    {
        m_Shell->OnMouseButton(key,action,mods);
        //releases always go to the map, so a drag ends
        if((m_Shell->WantMouse() || m_Shell->MapToolActive()) && action == GLFW_PRESS)
        {
            return;
        }
    }
    mouseButtonCallbackEvent(key,action,mods);
}

void FFUIWindow::OnFrameBufferSize(int x,int y)
{
    resizeCallbackEvent(x,y);
    performLayout();
    m_dolayout = true;
}

void FFUIWindow::OnKey(int key,int action,int mods)
{
    if(key == GLFW_KEY_LEFT_CONTROL)
    {
        m_lctrlpressed = action != GLFW_RELEASE;
    }
    if(key == GLFW_KEY_LEFT_SHIFT)
    {
        m_lshiftpressed = action != GLFW_RELEASE;
    }
    if(m_Shell)
    {
        m_Shell->OnKey(key,action,mods);
        if(m_Shell->WantKeyboard())
        {
            return;
        }
    }
    keyCallbackEvent(key, 0, action, mods);
}

void FFUIWindow::OnChar(unsigned int c)
{
    if(m_Shell)
    {
        m_Shell->OnChar(c);
    }
}

void FFUIWindow::OnMouseInOut(bool)
{
}

void FFUIWindow::OnFileDrop(std::string s)
{
    Command("OpenFile(" + ScriptQuote(s) + ")");
}

// --- the interface in the scripting language -------------------------------------------------------------------------

static void UIScriptOpenFile(const std::string & path);
static CScriptArray * UIScriptCrsSearch(const std::string & text, int max);
static CScriptArray * UIScriptServiceLayers(const std::string & url);
static bool UIScriptField3DShow(CScriptArray * maps, CScriptArray * heights, const std::string & ground, const std::string & name, bool terrain_following);
static bool UIScriptField3DView(const std::string & settings);
static bool UIScriptWeatherView(const std::string & settings);
static bool UIScriptField3DShowField(const FHScriptField3D * field, const std::string & name);
static bool UIScriptField3DShowVectors(CScriptArray * u, CScriptArray * v, CScriptArray * w, CScriptArray * heights, const std::string & ground, const std::string & name, bool terrain_following);
static bool UIScriptMapCompare(const std::string & a, const std::string & b, const std::string & mode);
static void UIScriptMapCompareOff();
static bool UIScriptMapCompareSet(const std::string & settings);
static std::string UIScriptMapCompareSave();
static std::string UIScriptLayerExpression(const std::string & expr, const std::string & a, const std::string & b, const std::string & name);
static bool UIScriptServiceAdd(const std::string & url, const std::string & layer);
static std::string UIScriptServiceDownload(const std::string & url, const std::string & layer, const std::string & file);

void FFUIWindow::setupScriptHost()
{
    UIScriptHost & h = GetUIScriptHost();
    h.show_data = [this](const std::string & name)
    {
        std::shared_ptr<DataItem> item = GetDataCatalog().Find(name);
        if(!item)
        {
            return false;
        }
        ShowData(item);
        return true;
    };
    //a map of a script as a layer: the data of a raster layer of the same name and size is replaced in place (its colors
    //and range stay), otherwise the layer is made (again); for live results of a script that loops
    h.live_map = [this](const std::string & name, const GeoMapf * m)
    {
        if(m == nullptr)
        {
            return false;
        }
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(l)
        {
            MapRasterLayer * mrl = dynamic_cast<MapRasterLayer*>(l.get());
            if(mrl != nullptr)
            {
                LockLayers();
                bool ok = mrl->DirectReplace({const_cast<GeoMapf*>(m)});
                UnLockLayers();
                if(ok)
                {
                    return true;
                }
            }
            RemoveLayer(l);
        }
        bool first_data = true;
        for(std::shared_ptr<UILayer> o : Layers())
        {
            if(o != m_BaseLayer)
            {
                first_data = false;
            }
        }
        std::shared_ptr<UILayer> rl = std::make_shared<MapRasterLayer>(*m);
        rl->SetName(name);
        ApplyDefaultRasterGradient(rl,name);
        AddLayer(rl);
        if(first_data)
        {
            ZoomToLayer(rl);
        }
        return true;
    };
    h.remove_layer = [this](const std::string & name)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        RemoveLayer(l);
        return (bool)l;
    };
    h.set_layer_visible = [this](const std::string & name, bool v)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(l) l->SetActive(v);
        return (bool)l;
    };
    h.set_layer_opacity = [this](const std::string & name, double v)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(l) l->GetStyleRP()->m_transparency = 1.0 - std::max(0.0,std::min(1.0,v));
        return (bool)l;
    };
    h.layer_names = [this]()
    {
        std::vector<std::string> n;
        for(std::shared_ptr<UILayer> l : Layers())
        {
            n.push_back(l->GetName());
        }
        return n;
    };
    h.zoom_to = [this](const BoundingBox & b){ ZoomToWGS84(b); };
    h.zoom_to_layer = [this](const std::string & name)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        ZoomToLayer(l);
        return (bool)l;
    };
    h.zoom_to_data = [this](){ ZoomToData(); };
    h.track_source = [this](const std::string & layer, const std::string & id, const std::string & url, int band){ TrackSource(layer,id,url,band); };
    h.add_pmtiles = [this](const std::string & p, const std::string & n, const std::string & ha){ return AddPMTilesLayer(p, n, ha); };
    h.set_layer_band = [this](const std::string & name, int band){ return SetCogBand(name,band); };
    //terrain of the 3D view: the setting, and the Copernicus elevation of FastHazard as a source
    if(m_MapWidget)
    {
        FHTerrain & terr = m_MapWidget->Terrain();
        {
            // not chosen yet: the Copernicus heights when signed in, see FHShell::Draw; settings that are not numbers
            //keep the defaults
            std::string ts = GeneralSettingsManager::getInstance().getSetting<std::string>("Terrain3D","");
            terr.source_auto = ts.empty();
            terr.source = ts.empty()? (int)(FHTerrain::Open) : NumberOr<int>(ts,FHTerrain::Open);
            terr.exaggeration = NumberOr<float>(GeneralSettingsManager::getInstance().getSetting<std::string>("TerrainExaggeration","1.0"),1.0f);
            terr.wide_area = GeneralSettingsManager::getInstance().getSetting<std::string>("Terrain3DWide","1") != "0";
        }
        //a raster of the data as the heights (an elevation model of the user, also while it is edited): resampled to a
        //grid over the area in web mercator, bilinear; beyond the raster its edge, missing cells the mean
        terr.from_layer = [](const std::string & name, const BoundingBox & ext, int pixels, FHTerrainGrid & g) -> bool
        {
            std::shared_ptr<DataItem> di = GetDataCatalog().Find(name);
            GeoMapf * m = di? di->As<GeoMapf>() : nullptr;
            if(m == nullptr || m->nrRows() < 2 || m->nrCols() < 2 || ext.GetSizeX() <= 0.0 || ext.GetSizeY() <= 0.0)
            {
                return false;
            }
            int R = m->nrRows(), C = m->nrCols();
            // the mean of the cells, from a sample: for missing cells
            double sum = 0.0;
            size_t n = 0;
            size_t step = std::max<size_t>(1,(size_t)(R) * (size_t)(C)/20000);
            for(size_t i = 0; i < (size_t)(R) * (size_t)(C); i += step)
            {
                float v = m->data[(int)(i/(size_t)(C))][(int)(i % (size_t)(C))];
                if(!pcr::isMV(v) && std::isfinite(v)) { sum += v; n++; }
            }
            if(n == 0)
            {
                return false;
            }
            float fill = (float)(sum/(double)(n));
            int w = std::max(2,pixels), h = std::max(2,pixels);
            std::vector<double> xs((size_t)(w) * h), ys((size_t)(w) * h);
            for(int r = 0; r < h; r++)
            {
                for(int c = 0; c < w; c++)
                {
                    xs[(size_t)(r) * w + c] = ext.GetMinX() + (c + 0.5) * ext.GetSizeX()/w;
                    ys[(size_t)(r) * w + c] = ext.GetMaxY() - (r + 0.5) * ext.GetSizeY()/h;
                }
            }
            std::string wkt = m->projectionstring();
            if(!wkt.empty())
            {
                GeoProjection mp = GeoProjection::GetFromWKT(wkt);
                GeoProjection merc = GeoProjection::GetFromEPSG(3857);
                if(mp.IsValid() && !mp.IsGeneric() && !mp.IsEqualTo(merc))
                {
                    std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(merc,mp);
                    if(tr) tr->Transform((int)(xs.size()),xs.data(),ys.data());
                }
            }
            auto cell = [&](int r, int c) -> float
            {
                r = std::max(0,std::min(R - 1,r));
                c = std::max(0,std::min(C - 1,c));
                float v = m->data[r][c];
                return (pcr::isMV(v) || !std::isfinite(v))? fill : v;
            };
            g.w = w;
            g.h = h;
            g.ext = ext;
            g.z.assign((size_t)(w) * h,fill);
            double x0 = m->west(), y0 = m->north(), dx = m->cellSizeX(), dy = m->cellSizeY();
            for(size_t i = 0; i < xs.size(); i++)
            {
                double fc = (xs[i] - x0)/dx - 0.5, fr = (ys[i] - y0)/dy - 0.5;
                if(!std::isfinite(fc) || !std::isfinite(fr)) continue;
                int c0 = (int)(std::floor(fc)), r0 = (int)(std::floor(fr));
                double tx = std::clamp(fc - c0,0.0,1.0), ty = std::clamp(fr - r0,0.0,1.0);
                double a = cell(r0,c0), b = cell(r0,c0 + 1), cc = cell(r0 + 1,c0), d = cell(r0 + 1,c0 + 1);
                g.z[i] = (float)((a * (1 - tx) + b * tx) * (1 - ty) + (cc * (1 - tx) + d * tx) * ty);
            }
            return true;
        };
        terr.copernicus = [](const BoundingBox & ext, int pixels, FHTerrainGrid & g) -> bool
        {
            const FHDataSource * d = FHFindDataSource("elevation");
            if(d == nullptr)
            {
                return false;
            }
            std::string err;
            std::vector<GeoMapf *> maps = FHFetchDataSource(*d,ext,pixels,err);
            if(maps.empty())
            {
                return false;
            }
            GeoMapf * m = maps[0];
            g.w = m->nrCols();
            g.h = m->nrRows();
            double x0 = m->west(), y0 = m->north();
            double x1 = x0 + m->cellSizeX() * g.w, y1 = y0 + m->cellSizeY() * g.h;
            g.ext = BoundingBox(std::min(x0,x1),std::max(x0,x1),std::min(y0,y1),std::max(y0,y1));
            g.z.assign((size_t)(g.w) * g.h,0.0f);
            bool flip = m->cellSizeY() > 0.0;
            for(int r = 0; r < g.h; r++)
            {
                for(int c = 0; c < g.w; c++)
                {
                    float v = m->data[flip? g.h - 1 - r : r][c];
                    g.z[(size_t)(r) * g.w + c] = (pcr::isMV(v) || !std::isfinite(v))? 0.0f : v;
                }
            }
            for(GeoMapf * mm : maps) delete mm;
            return true;
        };
    }
    h.set_layer_colors = [this](const std::string & name, const std::string & gradient)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        const FHGradientPreset * g = FHFindGradient(gradient);
        if(!l || g == nullptr || l->GetStyleRP() == nullptr)
        {
            return false;
        }
        double mn = 0.0, mx = 0.0;
        l->GetStyleRP()->m_ColorGradientb1 = FHGradientOf(*g,&mn,&mx);
        if(g->absolute)
        {
            l->GetStyleRP()->m_Intervalb1.m_min = mn;
            l->GetStyleRP()->m_Intervalb1.m_max = mx;
        }
        return true;
    };
    h.set_vector_style = [this](const std::string & name, const std::string & style, std::string & err)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(!l || l->GetStyleRP() == nullptr)
        {
            err = "no layer " + name;
            return false;
        }
        return fhvstyle::Apply(*l->GetStyleRP(),style,err);
    };
    h.set_layer_range = [this](const std::string & name, double mn, double mx)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(!l || l->GetStyleRP() == nullptr || !(mx > mn))
        {
            return false;
        }
        l->GetStyleRP()->m_Intervalb1.m_min = mn;
        l->GetStyleRP()->m_Intervalb1.m_max = mx;
        return true;
    };
    h.set_layer_hillshade = [this](const std::string & name, const std::string & mode, double az, double alt, double z)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(!l || l->GetStyleRP() == nullptr || !l->IsHillshadeAble())
        {
            return false;
        }
        MapLayerStyle * st = l->GetStyleRP();
        if(mode == "none" || mode == "off")
        {
            l->SetHillshade(false);
            return true;
        }
        st->m_HSMode = mode == "multi" || mode == "multidirectional"? 1 : (mode == "hybrid"? 2 : (mode == "adaptive"? 3 : 0));
        st->m_HSAngleHor = std::fmod(std::fmod(az,360.0) + 360.0,360.0);
        st->m_HSAngleVer = std::clamp(alt,2.0,88.0);
        st->m_HSZ = std::clamp(z,0.05,50.0);
        l->SetHillshade(true);
        return true;
    };
    h.set_layer_interpolation = [this](const std::string & name, const std::string & mode)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(!l || l->GetStyleRP() == nullptr)
        {
            return false;
        }
        std::string m = mode;
        std::transform(m.begin(),m.end(),m.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
        int v = m == "nearest" || m == "cells"? 0 : (m == "linear" || m == "bilinear"? 1 : (m == "bicubic" || m == "cubic"? 2 : -1));
        if(v < 0)
        {
            return false;
        }
        l->GetStyleRP()->m_Interpolation = v;
        return true;
    };
    h.auto_layer_range = [this](const std::string & name, double plow, double phigh, bool view)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        std::shared_ptr<DataItem> di = GetDataCatalog().Find(name);
        GeoMapf * m = di? di->As<GeoMapf>() : nullptr;
        if(!l || l->GetStyleRP() == nullptr || m == nullptr)
        {
            return false;
        }
        BoundingBox vb, vm;
        bool use_view = view && GetViewRegionWGS84(vb) && FHViewInMap(m,vb,vm);
        FHHistogram hg = FHHistogramOfMap(m,64,use_view? &vm : nullptr);
        double mn = 0.0, mx = 0.0;
        if(!FHRangeFromHistogram(hg,plow,phigh,mn,mx))
        {
            return false;
        }
        l->GetStyleRP()->m_Intervalb1.m_min = mn;
        l->GetStyleRP()->m_Intervalb1.m_max = mx;
        return true;
    };
    h.move_layer = [this](const std::string & name, int delta)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(l)
        {
            MoveLayer(l,delta);
        }
        return (bool)l;
    };
    h.rename_layer = [this](const std::string & name, const std::string & new_name)
    {
        return RenameLayer(GetLayerByName(name),new_name);
    };
    h.set_layer_style = [this](const std::string & name, const std::string & style, std::string & err)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        if(!l || l->GetStyleRP() == nullptr) { err = "no layer " + name; return false; }
        if(!FHStyleFromText(style,*l->GetStyleRP())) { err = "the style is not JSON as MapLayerStyleOf gives it"; return false; }
        if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get())) rl->m_DoDirectReplaceBufferUpdate = true;
        if(MapVectorLayer * vl = dynamic_cast<MapVectorLayer *>(l.get())) vl->m_DoDirectReplaceBufferUpdate = true;
        return true;
    };
    h.layer_style = [this](const std::string & name)
    {
        std::shared_ptr<UILayer> l = GetLayerByName(name);
        return (l && l->GetStyleRP() != nullptr)? FHStyleText(*l->GetStyleRP()) : std::string();
    };
    h.get_view = [this](BoundingBox & b){ return GetViewRegionWGS84(b); };
    h.set_3d = [this](bool v){ Set3D(v); };
    h.is_3d = [this](){ return m_Is3D; };
    h.add_basemap = [this](const std::string & name){ SetBaseMap(name); };
    h.add_vector_field = [this](const std::string & vx_file, const std::string & vy_file, const std::string & name)
    {
        if(vx_file.empty() || vy_file.empty()) return false;
        AddVectorFieldLayer(vx_file,vy_file,name);
        return true;
    };
    h.screenshot = [this](const std::string & file){ return Screenshot(file); };
    h.screenshot_rect = [this](const std::string & file, float x, float y, float w, float h){ return ScreenshotRect(file,x,y,w,h); };
    h.show_panel = [this](const std::string & name){ if(m_Shell) m_Shell->ShowPanel(name); };
    h.set_layer_click = [this](const std::string & layer, const std::string & kind){ if(m_Shell) m_Shell->SetLayerClick(layer,kind); };
    h.show_feature_card = [this](const std::string & layer, int feature){ return m_Shell? m_Shell->ShowFeatureCard(layer,feature) : false; };
    h.open_tool = [this](const std::string & id){ return m_Shell && m_Shell->OpenTool(id); };
    h.message = [this](const std::string & t, const std::string & m){ if(m_Shell) m_Shell->Message(t,m,0); };
    h.set_ribbon = [this](bool always_open){ if(m_Shell) m_Shell->SetRibbonPinned(always_open); };
    h.set_theme = [this](const std::string & name){ if(m_Shell) m_Shell->SetLightTheme(name != "dark"); };
    h.set_auto_show = [this](bool v){ if(m_Shell) m_Shell->m_AutoShow = v; };
    h.sim_start = [this](const std::string & type, const std::string & args)
    {
        const SimulationType * t = FindSimulationType(type);
        if(t == nullptr || !m_Shell)
        {
            return false;
        }
        auto ctx = std::make_shared<ToolContext>();
        std::string err;
        if(!UIParseToolArgs(t->tool,args,ctx->args,err))
        {
            m_Shell->Message("Simulation not started",err,2);
            return false;
        }
        return m_Shell->StartSimulation(type,ctx);
    };
    h.sim_control = [this](const std::string & what){ if(m_Shell) m_Shell->SimulationControl(what); };
    h.sim_seek = [this](double hours){ if(m_Shell) m_Shell->SimulationSeek(hours); };
    h.sim_show = [this](const std::string & name){ if(m_Shell) m_Shell->SimulationShow(name); };
    h.time_series = [this](double lon, double lat){ if(m_Shell) m_Shell->ShowTimeSeries(lon,lat); };
    h.profile = [this](const std::string & layer, double lon0, double lat0, double lon1, double lat1){ if(m_Shell) m_Shell->ShowProfile(layer,lon0,lat0,lon1,lat1); };
    h.edit_layer = [this](const std::string & layer){ if(m_Shell) m_Shell->EditLayer(layer); };
    h.map_export = [this](const std::string & path, const std::string & opts, std::string & err){ return m_Shell? m_Shell->ExportFromScript(path,opts,err) : false; };
    h.map_export_done = [this](){ return m_Shell? m_Shell->ExportDone() : -1; };
    h.add_measure = [this](const std::string & id, const std::vector<double> & c, const std::string & values, std::string & err){ return m_Shell? m_Shell->AddMeasureFromScript(id,c,values,err) : false; };
    h.open_doc = [this](const std::string & key){ if(m_Shell) m_Shell->OpenDoc(key); };
    h.layer_exists = [this](const std::string & name){ return GetLayerByName(name) != nullptr; };
    h.stream_source = [this](const std::string & layer, const std::string & sid, const std::string & url, int band, std::string & err)
    {
        TrackSource(layer,sid,url,band);
        CogLayer cl;
        if(!GetCogLayer(layer,cl))
        {
            err = "Could not open the cloud geotiff for " + layer;
            return false;
        }
        return true;
    };
    h.measure_files = [this](const std::string & hazard)
    {
        std::string r;
        if(m_Shell)
        {
            for(const auto & kv : m_Shell->MeasureFilesPublic(hazard)) r += kv.first + "=" + kv.second + "\n";
        }
        return r;
    };
    h.add_tile_layer = [this](const std::string & url, const std::string & name, int mz){ return AddTileLayer(url,name,mz) != 0; };
    h.sim_runner = [this]() -> SimulationRunner * { return m_Shell? m_Shell->Runner() : nullptr; };

    auto resolvePath = [this](const std::string & p) -> std::string
    {
        if(p.empty()) return p;
        std::filesystem::path fp(p);
        if(fp.is_absolute()) return p;
        std::string wd = m_Commands ? m_Commands->working_dir : GetWorkingDir();
        if(wd.empty()) return p;
        return (std::filesystem::path(wd) / fp).string();
    };

    auto getLayerFile = [this](const std::string & name) -> std::string
    {
        return LayerFile(GetLayerByName(name));
    };

    auto extractRaster = [this](std::shared_ptr<UILayer> l, bool & need_delete) -> GeoMapf *
    {
        need_delete = false;
        if(!l) return nullptr;
        if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get()))
        {
            if(rl->m_RasterDataProvider)
            {
                std::vector<GeoMapf *> maps = rl->m_RasterDataProvider->CopyMapListAtTime(0);
                if(!maps.empty() && maps[0] != nullptr)
                {
                    for(size_t i = 1; i < maps.size(); i++) delete maps[i];
                    need_delete = true;
                    return maps[0];
                }
            }
        }
        if(std::shared_ptr<DataItem> it = GetDataCatalog().Find(l->GetName()))
        {
            if(GeoMapf * m = it->As<GeoMapf>()) return m;
        }
        return nullptr;
    };

    auto extractVector = [this](std::shared_ptr<UILayer> l, bool & need_delete) -> ShapeFile *
    {
        need_delete = false;
        if(!l) return nullptr;
        if(MapVectorLayer * vl = dynamic_cast<MapVectorLayer *>(l.get()))
        {
            // a large layer: the tools take all its features, read from its file while that fits in memory
            if(vl->IsLarge())
            {
                std::shared_ptr<fhvec::Source> src = vl->m_VectorDataProvider->GetLarge()->GetSource();
                if(!src) return nullptr;
                const int64_t most = 2000000;
                if(src->GetInfo().features > most)
                {
                    if(m_Shell) m_Shell->Message(l->GetName(),"Too large to process in memory (" + std::to_string(src->GetInfo().features) + " features, at most " + std::to_string(most) + "); scripts can process it in parts (LoadVectorChunk, LoadVectorRegion)",2);
                    return nullptr;
                }
                bool complete = false;
                std::unique_ptr<ShapeFile> all = src->ReadRegion(src->GetInfo().extent,(size_t)(most),complete);
                if(!all) return nullptr;
                need_delete = true;
                return all.release();
            }
            if(vl->m_VectorDataProvider)
            {
                if(ShapeFile * sf = vl->m_VectorDataProvider->GetShapeFile(0)) return sf;
                if(!vl->m_VectorDataProvider->GetFiles().empty())
                {
                    ShapeFile * loaded = LoadVector(vl->m_VectorDataProvider->GetFiles()[0]);
                    if(loaded) { need_delete = true; return loaded; }
                }
            }
        }
        if(std::shared_ptr<DataItem> it = GetDataCatalog().Find(l->GetName()))
        {
            if(ShapeFile * sf = it->As<ShapeFile>()) return sf;
        }
        return nullptr;
    };

    auto parseCRS = [this](const std::string & crs_str) -> GeoProjection
    {
        if(crs_str.empty()) return GeoProjection();
        if(std::shared_ptr<UILayer> ref = GetLayerByName(crs_str))
        {
            if(MapGeoLayer * gl = dynamic_cast<MapGeoLayer *>(ref.get()))
            {
                return gl->GetProjection();
            }
        }
        std::string low = crs_str;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        if(low.rfind("epsg:", 0) == 0)
        {
            int code = std::atoi(low.c_str() + 5);
            if(code > 0) return GeoProjection::GetFromEPSG(code);
        }
        int code = std::atoi(crs_str.c_str());
        if(code > 0 && std::to_string(code) == crs_str)
        {
            return GeoProjection::GetFromEPSG(code);
        }
        return GeoProjection::FromString(crs_str);
    };

    h.set_working_dir = [this](const std::string & dir)
    {
        std::string clean = dir;
        if(clean.empty())
        {
            std::string def = getExecutableDirectory();
            if(m_Commands) m_Commands->working_dir = def;
            GeneralSettingsManager::getInstance().setSetting<std::string>("WorkingDirectory", "");
            RestoreWorkingDir();
        }
        else
        {
            std::replace(clean.begin(), clean.end(), '\\', '/');
            if(clean.back() != '/') clean.push_back('/');
            if(m_Commands) m_Commands->working_dir = clean;
            GeneralSettingsManager::getInstance().setSetting<std::string>("WorkingDirectory", clean);
            SetDefaultWorkingDir(clean);
            SetWorkingDir(clean);
        }
    };
    h.get_working_dir = [this]() -> std::string
    {
        return m_Commands ? m_Commands->working_dir : GetWorkingDir();
    };
    h.layer_file = getLayerFile;
    h.reveal_in_explorer = [this, getLayerFile, resolvePath](const std::string & target) -> bool
    {
        std::string p = getLayerFile(target);
        if(p.empty()) p = resolvePath(target);
        if(p.empty()) return false;
        // shown in the file manager without a shell: a file selected in its folder, a folder opened; nothing is run
        std::error_code ec;
        std::filesystem::path fp = fhutf8::U8Path(p);
        if(std::filesystem::exists(fp, ec))
        {
            return FHRevealFile(fhutf8::PathText(fp));
        }
        std::filesystem::path parent = fp.parent_path();
        if(!parent.empty() && std::filesystem::is_directory(parent, ec))
        {
            return FHRevealFile(fhutf8::PathText(parent));
        }
        return false;
    };
    h.project_save = [this, resolvePath](const std::string & file, bool relative, bool save_data)
    {
        std::string report;
        bool ok = SaveProject(resolvePath(file),relative,save_data,report);
        GetCommandLog().Message("system","Project: " + report);
        return ok;
    };
    h.project_open = [this, resolvePath](const std::string & file, const std::string & root, bool replace)
    {
        std::string report;
        std::vector<std::string> missing;
        bool ok = OpenProject(resolvePath(file),root.empty()? root : resolvePath(root),replace,missing,report);
        GetCommandLog().Message("system","Project: " + report);
        for(const std::string & m : missing)
        {
            GetCommandLog().Message("system","  not found: " + m);
        }
        return ok;
    };
    h.project_file = [this](){ return m_ProjectFile; };
    h.set_map_crs = [this](const std::string & crs, std::string & err){ return SetMapCrs(crs,err); };
    h.map_crs = [this](){ return m_MapCrs; };
    h.sim_history_save = [this, resolvePath](const std::string & dir, std::string & report)
    {
        bool ok = m_Shell && m_Shell->SaveSimHistory(resolvePath(dir),report);
        GetCommandLog().Message("system","History: " + report);
        return ok;
    };
    h.sim_history_open = [this, resolvePath](const std::string & path, std::string & report)
    {
        bool ok = m_Shell && m_Shell->OpenSimHistory(resolvePath(path),report);
        GetCommandLog().Message("system","History: " + report);
        return ok;
    };
    h.sim_max_map = [this](const std::string & name){ return m_Shell? m_Shell->SimulationMaxMap(name) : std::string(); };
    h.select_features = [this](const std::string & layer, const std::vector<int> & f)
    {
        if(!m_Shell || (!f.empty() && !GetLayerByName(layer))) return false;
        m_Shell->SetSelection(layer,std::set<int>(f.begin(),f.end()));
        return true;
    };
    h.selected_layer = [this](){ return m_Shell && !m_Shell->SelectedFeatures().empty()? m_Shell->SelectedLayer() : std::string(); };
    h.selected_features = [this](){ return m_Shell? std::vector<int>(m_Shell->SelectedFeatures().begin(),m_Shell->SelectedFeatures().end()) : std::vector<int>(); };
    h.selection_to_layer = [this](const std::string & name){ return m_Shell? m_Shell->SelectionToLayer(name) : std::string(); };
    h.save_layer_as = [this, resolvePath, extractRaster, extractVector](const std::string & layer_name, const std::string & out_path_raw, const std::string & fmt_in) -> bool
    {
        //after a save: the layer and its data are named after the new file, and the data points to it (so the name on
        //the map, in the legend and in the data panel is the file it is now)
        auto renamed = [this](const std::shared_ptr<UILayer> & l, const std::string & old_name, const std::string & path)
        {
            l->SetFileNames({path});
            std::string stem = std::filesystem::path(path).stem().string();
            if(stem.empty() || stem == old_name) return;
            DataCatalog & cat = GetDataCatalog();
            std::string name = stem;
            if(std::shared_ptr<DataItem> item = cat.Find(old_name))
            {
                cat.Update(item,[&path](DataItem & d){ d.SetSource(path); });
                if(cat.Rename(old_name,stem)) name = item->Name();
            }else
            {
                // a name no other layer has
                for(int i = 2; GetLayerByName(name) && GetLayerByName(name) != l; i++) name = stem + "_" + std::to_string(i);
            }
            l->SetName(name);
        };
        std::shared_ptr<UILayer> l = GetLayerByName(layer_name);
        if(!l || out_path_raw.empty()) return false;
        std::string out_path = resolvePath(out_path_raw);
        std::string ext = std::filesystem::path(out_path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);

        bool del_r = false;
        if(GeoMapf * m = extractRaster(l, del_r))
        {
            std::string drv = fmt_in;
            if(drv.empty())
            {
                if(ext == ".img") drv = "HFA";
                else if(ext == ".asc") drv = "AAIGrid";
                else if(ext == ".map") drv = "PCRaster";
                else if(ext == ".sdat") drv = "SAGA";
                else if(ext == ".vrt") drv = "VRT";
                else if(ext == ".rst") drv = "RST";
                else if(ext == ".png") drv = "PNG";
                else if(ext == ".jpg" || ext == ".jpeg") drv = "JPEG";
                else if(ext == ".gpkg") drv = "GPKG";
                else drv = "GTiff";
            }
            int rc = writeRaster(*m, out_path, drv, 0, true);
            if(del_r) delete m;
            if(rc == 0 || std::filesystem::exists(out_path))
            {
                renamed(l,layer_name,out_path);
                return true;
            }
            return false;
        }

        // a large layer: a copy of its file, feature by feature, without reading it into memory; the layer stays on its
        //own file
        if(fhvec::LargeVector * lv = FHLargeOf(l.get()))
        {
            std::shared_ptr<fhvec::Source> src = lv->GetSource();
            std::string err;
            if(src && src->CopyTo(out_path,fmt_in,nullptr,err))
            {
                if(m_Shell) m_Shell->Message("Saved a copy",out_path,1);
                return true;
            }
            if(m_Shell) m_Shell->Message("Not saved",err.empty()? std::string("The file is not open yet") : err,2);
            return false;
        }
        bool del_v = false;
        if(ShapeFile * sf = extractVector(l, del_v))
        {
            std::string drv = fmt_in;
            if(drv.empty())
            {
                if(ext == ".shp") drv = "ESRI Shapefile";
                else if(ext == ".geojson" || ext == ".json") drv = "GeoJSON";
                else if(ext == ".kml") drv = "KML";
                else if(ext == ".gml") drv = "GML";
                else if(ext == ".pmtiles") drv = "PMTILES";
                else drv = "GPKG";
            }
            SaveVector(sf, out_path, drv);
            if(del_v) delete sf;
            if(std::filesystem::exists(out_path))
            {
                renamed(l,layer_name,out_path);
                return true;
            }
            return false;
        }
        return false;
    };
    h.raster_warp = [this, extractRaster, parseCRS](const std::string & layer_name, const std::string & target_str, const std::string & interp, const std::string & out_name) -> std::string
    {
        bool del_s = false;
        std::shared_ptr<UILayer> l = GetLayerByName(layer_name);
        GeoMapf * src = extractRaster(l, del_s);
        if(!src) return "";
        GeoMapf * out = nullptr;
        bool del_t = false;
        if(std::shared_ptr<UILayer> tl = GetLayerByName(target_str))
        {
            if(GeoMapf * tm = extractRaster(tl, del_t))
            {
                out = RasterWarpGetCopy(tm, src, interp.empty() ? "bilinear" : interp);
                if(del_t) delete tm;
            }
        }
        if(!out)
        {
            GeoProjection dst_crs = parseCRS(target_str);
            if(!dst_crs.IsValid()) { if(del_s) delete src; return ""; }
            GeoProjection src_crs = GeoProjection::FromString(src->projectionstring());
            BoundingBox sb(src->west(), src->west() + (double)src->nrCols() * src->cellSizeX(), src->north(), src->north() + (double)src->nrRows() * src->cellSizeY());
            std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(src_crs, dst_crs);
            BoundingBox db = tr ? tr->Transform(sb) : sb;
            double dx = (db.GetMaxX() - db.GetMinX()) / std::max(1, src->nrCols());
            double dy = -(db.GetMaxY() - db.GetMinY()) / std::max(1, src->nrRows());
            GeoMapf grid(nullptr, src->nrCols(), src->nrRows(), (float)db.GetMaxY(), (float)db.GetMinX(), (float)dx, (float)dy, dst_crs.GetWKT());
            out = RasterWarpGetCopy(&grid, src, interp.empty() ? "bilinear" : interp);
        }
        if(del_s) delete src;
        if(!out) return "";
        std::string nm = GetDataCatalog().UniqueName(out_name.empty() ? (layer_name + "_warped") : out_name);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(out, nm, "Processing", "Warped from " + layer_name);
        ShowData(it, false);
        return nm;
    };
    h.raster_clip = [this, extractRaster](const std::string & layer_name, double west, double south, double east, double north, const std::string & out_name) -> std::string
    {
        bool del_s = false;
        std::shared_ptr<UILayer> l = GetLayerByName(layer_name);
        GeoMapf * src = extractRaster(l, del_s);
        if(!src) return "";
        GeoProjection src_crs = GeoProjection::FromString(src->projectionstring());
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326), src_crs);
        BoundingBox wgs(std::min(west, east), std::max(west, east), std::min(south, north), std::max(south, north));
        BoundingBox cb = tr ? tr->Transform(wgs) : wgs;
        double dx = src->cellSizeX();
        double dy = src->cellSizeY();
        int cols = std::max(1, (int)std::round(std::abs(cb.GetMaxX() - cb.GetMinX()) / std::abs(dx)));
        int rows = std::max(1, (int)std::round(std::abs(cb.GetMaxY() - cb.GetMinY()) / std::abs(dy)));
        GeoMapf grid(nullptr, cols, rows, (float)cb.GetMaxY(), (float)cb.GetMinX(), (float)dx, (float)dy, src->projectionstring());
        GeoMapf * out = RasterWarpGetCopy(&grid, src, "nearest");
        if(del_s) delete src;
        if(!out) return "";
        std::string nm = GetDataCatalog().UniqueName(out_name.empty() ? (layer_name + "_clipped") : out_name);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(out, nm, "Processing", "Clipped from " + layer_name);
        ShowData(it, false);
        return nm;
    };
    h.raster_resample = [this, extractRaster](const std::string & layer_name, double scale, const std::string & method, const std::string & out_name) -> std::string
    {
        if(!(scale > 0.0)) return "";
        bool del_s = false;
        std::shared_ptr<UILayer> l = GetLayerByName(layer_name);
        GeoMapf * src = extractRaster(l, del_s);
        if(!src) return "";
        std::string m = method;
        std::transform(m.begin(), m.end(), m.begin(), ::tolower);
        GeoMapf * out = nullptr;
        if(m == "nearest") out = ReSampleNearest(src, (float)scale);
        else if(m == "cubic") out = ReSampleCubic(src, (float)scale);
        else out = ReSampleLinear(src, (float)scale);
        if(del_s) delete src;
        if(!out) return "";
        std::string nm = GetDataCatalog().UniqueName(out_name.empty() ? (layer_name + "_resampled") : out_name);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(out, nm, "Processing", "Resampled from " + layer_name);
        ShowData(it, false);
        return nm;
    };
    h.rasterize = [this, extractRaster, extractVector](const std::string & vlayer, const std::string & rlayer, const std::string & attr, bool burn, double burn_val, const std::string & out_name) -> std::string
    {
        bool del_v = false, del_r = false;
        ShapeFile * sf = extractVector(GetLayerByName(vlayer), del_v);
        GeoMapf * grid = extractRaster(GetLayerByName(rlayer), del_r);
        if(!sf || !grid)
        {
            if(del_v) delete sf;
            if(del_r) delete grid;
            return "";
        }
        GeoMapf * out = RasterizeGetCopy(grid, sf, attr, burn, (float)burn_val, false, false, false);
        if(del_v) delete sf;
        if(del_r) delete grid;
        if(!out) return "";
        std::string nm = GetDataCatalog().UniqueName(out_name.empty() ? (vlayer + "_rasterized") : out_name);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<GeoMapf>(out, nm, "Processing", "Rasterized from " + vlayer);
        ShowData(it, false);
        return nm;
    };
    h.vector_warp = [this, extractVector, parseCRS](const std::string & layer_name, const std::string & target_str, const std::string & out_name) -> std::string
    {
        bool del_s = false;
        ShapeFile * sf = extractVector(GetLayerByName(layer_name), del_s);
        if(!sf) return "";
        GeoProjection dst = parseCRS(target_str);
        if(!dst.IsValid()) { if(del_s) delete sf; return ""; }
        ShapeFile * out = VectorWarp(sf, dst);
        if(del_s) delete sf;
        if(!out) return "";
        std::string nm = GetDataCatalog().UniqueName(out_name.empty() ? (layer_name + "_warped") : out_name);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<ShapeFile>(out, nm, "Processing", "Warped from " + layer_name);
        ShowData(it, false);
        return nm;
    };
    h.vector_clip = [this, extractVector](const std::string & layer_name, double west, double south, double east, double north, const std::string & out_name) -> std::string
    {
        bool del_s = false;
        ShapeFile * sf = extractVector(GetLayerByName(layer_name), del_s);
        if(!sf) return "";
        std::shared_ptr<GeoCoordTransformer> tr = GeoCoordTransformer::GetCoordTransformerSP(GeoProjection::GetFromEPSG(4326), sf->GetProjection());
        BoundingBox wgs(std::min(west, east), std::max(west, east), std::min(south, north), std::max(south, north));
        BoundingBox cb = tr ? tr->Transform(wgs) : wgs;
        ShapeFile * out = new ShapeFile();
        out->SetProjection(sf->GetProjection());
        for(int li = 0; li < sf->GetLayerCount(); li++)
        {
            ShapeLayer * sl = sf->GetLayer(li);
            if(!sl) continue;
            ShapeLayer * nl = new ShapeLayer();
            nl->SetName(sl->GetName());
            nl->SetType(sl->GetType());
            std::vector<int> indices_kept;
            for(int fi = 0; fi < sl->GetFeatureCount(); fi++)
            {
                Feature * f = sl->GetFeature(fi);
                if(!f) continue;
                BoundingBox fb = f->GetBoundingBox();
                if(fb.Overlaps(cb))
                {
                    indices_kept.push_back(fi);
                    nl->AddFeature(f->Copy());
                }
            }
            for(int ai = 0; ai < sl->GetAttributeCount(); ai++)
            {
                AttributeList * src_al = sl->GetAttributeList(ai);
                if(src_al) nl->AddAttributeIK(src_al, indices_kept);
            }
            out->AddLayer(nl);
        }
        if(del_s) delete sf;
        std::string nm = GetDataCatalog().UniqueName(out_name.empty() ? (layer_name + "_clipped") : out_name);
        std::shared_ptr<DataItem> it = GetDataCatalog().Add<ShapeFile>(out, nm, "Processing", "Clipped from " + layer_name);
        ShowData(it, false);
        return nm;
    };

    //functions only the window has
    std::shared_ptr<ScriptEngine> e = GetorInitGlobalScriptEngine();
    e->RegisterGlobalFunction("void OpenFile(const string &in path)",FH_SCRIPT_FUNCTION(UIScriptOpenFile));
    UIScriptDocs().push_back({"void OpenFile(const string &in path)","Interface/Data","Opens a file: data is added to the catalog and shown on the map, scripts open in the editor."});
    e->RegisterGlobalFunction("array<string>@ CrsSearch(const string &in text, int max = 50)",FH_SCRIPT_FUNCTION(UIScriptCrsSearch));
    e->RegisterGlobalFunction("bool Field3DShow(const array<string> &in maps, const array<double> &in heights, const string &in ground = \"\", const string &in name = \"Field\", bool terrain_following = true)",FH_SCRIPT_FUNCTION(UIScriptField3DShow));
    UIScriptDocs().push_back({"bool Field3DShow(const array<string> &in maps, const array<double> &in heights, const string &in ground = \"\", const string &in name = \"Field\", bool terrain_following = true)","Interface/Map","Shows a three-dimensional field in the 3D field window: one map (name or file) for every level from the lowest, with its height in meters (above the ground when terrain_following, as the layers of FastWind, else above sea level), and the elevation as the ground. The window has horizontal slices, vertical transects and volume rendering."});
    e->RegisterGlobalFunction("bool Field3DShow(const Field3D &in field, const string &in name = \"\")",FH_SCRIPT_FUNCTION(UIScriptField3DShowField));
    UIScriptDocs().push_back({"bool Field3DShow(const Field3D &in field, const string &in name = \"\")","Interface/Map","Shows a Field3D in the 3D field window (slices, transects, volume rendering); with a ground (SetGround) the levels are drawn above it."});
    e->RegisterGlobalFunction("bool Field3DShowVectors(const array<string> &in u, const array<string> &in v, const array<string> &in w, const array<double> &in heights, const string &in ground = \"\", const string &in name = \"Vector field\", bool terrain_following = true)",FH_SCRIPT_FUNCTION(UIScriptField3DShowVectors));
    e->RegisterGlobalFunction("bool MapCompare(const string &in a, const string &in b, const string &in mode = \"swipe\")",FH_SCRIPT_FUNCTION(UIScriptMapCompare));
    UIScriptDocs().push_back({"bool MapCompare(const string &in a, const string &in b, const string &in mode = \"swipe\")","Interface/Map","Compares two layers on the map: mode swipe (a divider, A on one side and B on the other), lens (B in a circle around the cursor), side (two panes that move together) or difference (the difference of two rasters, computed live on the GPU: also while a simulation runs). The settings with MapCompareSet; MapCompareOff stops."});
    e->RegisterGlobalFunction("void MapCompareOff()",FH_SCRIPT_FUNCTION(UIScriptMapCompareOff));
    UIScriptDocs().push_back({"void MapCompareOff()","Interface/Map","Stops comparing layers on the map (MapCompare)."});
    e->RegisterGlobalFunction("bool MapCompareSet(const string &in settings)",FH_SCRIPT_FUNCTION(UIScriptMapCompareSet));
    UIScriptDocs().push_back({"bool MapCompareSet(const string &in settings)","Interface/Map","The settings of the comparison on the map, as key=value; ...: mode (swipe, lens, side, difference), diff (difference, percent, ratio, categories, expression), expr (an expression of A and B, such as A > 0.3 && B < 0.3), hide (smaller changes are not shown), range (auto or a number), wet (categories: wet from), nodata0 (on: no data counts as 0), opacity, split (the divider, 0 to 1), vertical (on/off), lens (radius in pixels), preset (flood, wind, landslide, heat, risk, climate)."});
    e->RegisterGlobalFunction("string MapCompareSave()",FH_SCRIPT_FUNCTION(UIScriptMapCompareSave));
    UIScriptDocs().push_back({"string MapCompareSave()","Interface/Map","Saves the difference of the comparison on the map (MapCompare with mode difference and its settings) for the whole raster on the grid of A as a new layer; returns its name (it is made in the background)."});
    e->RegisterGlobalFunction("string LayerExpression(const string &in expr, const string &in a, const string &in b, const string &in name = \"\")",FH_SCRIPT_FUNCTION(UIScriptLayerExpression));
    UIScriptDocs().push_back({"string LayerExpression(const string &in expr, const string &in a, const string &in b, const string &in name = \"\")","Interface/Map","Map algebra of two rasters A and B (data names) on the grid of A: the expression of A and B (numbers, + - * / ^, < > <= >= == !=, && || !, c ? x : y, abs sqrt log log10 exp floor ceil round sign min max pow clamp), the same as the expression of the live difference on the map. Returns the name of the new raster in the data (shown on the map)."});
    UIScriptDocs().push_back({"bool Field3DShowVectors(const array<string> &in u, const array<string> &in v, const array<string> &in w, const array<double> &in heights, const string &in ground = \"\", const string &in name = \"Vector field\", bool terrain_following = true)","Interface/Map","Shows a three-dimensional vector field (such as the wind of FastWind) in the 3D field window: for every level from the lowest a map of the component towards the east (u), the north (v) and up (w; the array may be empty), the heights of the levels, the elevation as the ground. The values shown are the speed; the window adds arrows and streamlines (Field3DView(\"mode=streamlines\"), \"arrows=on\", \"streamlines=all\", ...) to the slices, transects and volume rendering."});
    e->RegisterGlobalFunction("bool Field3DView(const string &in settings)",FH_SCRIPT_FUNCTION(UIScriptField3DView));
    e->RegisterGlobalFunction("bool WeatherView(const string &in settings)",FH_SCRIPT_FUNCTION(UIScriptWeatherView));
    UIScriptDocs().push_back({"bool WeatherView(const string &in settings)","Interface/Map","The weather view: our forecasts (the ECMWF runs of FastDataProcessing) of the coming days on the map with a timeline, the wind as moving particles, and the forecast of a place. settings: wind, rain, temperature (shows it) or off; and name=value;...: particles (on/off), play (on/off), speed (hours of forecast per second), hour (after the run, or now), place (lon,lat: the charts of that place). Wind and temperature need the data token (sign in); the rain is also public."});
    UIScriptDocs().push_back({"bool Field3DView(const string &in settings)","Interface/Map","Settings of the 3D field window as name=value;...: slice (a level index, or off), transect (x:0.5, y:0.3, angle:0.5 or off), angle (degrees), volume (on/off), opacity, threshold (0 to 1), exaggeration, min, max, colors (Turbo, Viridis, Inferno, Blue to red, Greys), box, ground, yaw, pitch (degrees), distance; for vector fields arrows (on, slice, all, off), arrow_spacing (cells), arrow_size, streamlines (on, slice, all, off), stream_spacing (cells); mode (slice, volume, arrows, streamlines) sets them together."});
    e->RegisterGlobalFunction("array<string>@ ServiceLayers(const string &in url)",FH_SCRIPT_FUNCTION(UIScriptServiceLayers));
    UIScriptDocs().push_back({"array<string>@ ServiceLayers(const string &in url)","Data/Sources","The layers of a web service (WMS, WMTS, WFS, OGC API Features, ArcGIS REST MapServer, ImageServer, FeatureServer or services directory), as \"kind | title | name | address\" lines; kind is tiles (an image layer), features (vector data) or service (a service or folder of a directory)."});
    e->RegisterGlobalFunction("bool ServiceAddLayer(const string &in url, const string &in layer)",FH_SCRIPT_FUNCTION(UIScriptServiceAdd));
    UIScriptDocs().push_back({"bool ServiceAddLayer(const string &in url, const string &in layer)","Data/Sources","Adds an image layer of a web service (by its name or title) to the map, drawn as tiles."});
    e->RegisterGlobalFunction("string ServiceDownload(const string &in url, const string &in layer, const string &in file = \"\")",FH_SCRIPT_FUNCTION(UIScriptServiceDownload));
    UIScriptDocs().push_back({"string ServiceDownload(const string &in url, const string &in layer, const string &in file = \"\")","Data/Sources","Downloads the features of a layer of a web service (WFS, OGC API Features, ArcGIS) in the area in view to a GeoPackage (a temporary file when file is empty), opens it and returns its path; at most 50000 features."});
    UIScriptDocs().push_back({"array<string>@ CrsSearch(const string &in text, int max = 50)","Interface/Data","Searches the coordinate systems of the PROJ database (EPSG, ESRI, IGNF) by code, name or area (every word must match); returns \"EPSG:32631  WGS 84 / UTM zone 31N\" lines, the best first."});
}

// --- 3D fields (fhfield3d.h, ui/fhfield3dview.cpp) ---

static bool UIScriptField3DShow(CScriptArray * maps, CScriptArray * heights, const std::string & ground, const std::string & name, bool terrain_following)
{
    std::vector<std::string> names;
    std::vector<double> hs;
    for(asUINT i = 0; maps && i < maps->GetSize(); i++) names.push_back(*static_cast<std::string*>(maps->At(i)));
    for(asUINT i = 0; heights && i < heights->GetSize(); i++) hs.push_back(*static_cast<double*>(heights->At(i)));
    std::string err;
    bool ok = false;
    UIInvoke([&]()
    {
        std::vector<std::shared_ptr<DataItem>> keep;
        std::vector<const GeoMapf *> ms;
        for(const std::string & n : names)
        {
            std::shared_ptr<DataItem> it = GetDataCatalog().Find(n);
            if(!it) it = GetDataCatalog().Load(n);
            GeoMapf * m = it? it->As<GeoMapf>() : nullptr;
            if(m == nullptr)
            {
                err = "No map '" + n + "'";
                return;
            }
            keep.push_back(it);
            ms.push_back(m);
        }
        const GeoMapf * g = nullptr;
        if(!ground.empty())
        {
            std::shared_ptr<DataItem> it = GetDataCatalog().Find(ground);
            if(!it) it = GetDataCatalog().Load(ground);
            g = it? it->As<GeoMapf>() : nullptr;
            if(g == nullptr)
            {
                err = "No ground map '" + ground + "'";
                return;
            }
            keep.push_back(it);
        }
        auto f = std::make_shared<FHField3D>();
        f->name = name;
        if(!FHField3DFromMaps(ms,hs,g,terrain_following,*f,err)) return;
        if(s_CharWindow && s_CharWindow->m_Shell)
        {
            s_CharWindow->m_Shell->ShowField3D(f);
            ok = true;
        }
    });
    if(!ok) ScriptSetException(err.empty()? std::string("The field could not be shown") : err);
    return ok;
}

static bool UIScriptField3DShowField(const FHScriptField3D * field, const std::string & name)
{
    auto f = std::make_shared<FHField3D>();
    std::string err;
    if(field == nullptr || !FHField3DFromScript(*field,*f,err))
    {
        ScriptSetException("Field3DShow: " + err);
        return false;
    }
    if(!name.empty()) f->name = name;
    bool ok = false;
    UIInvoke([&](){ if(s_CharWindow && s_CharWindow->m_Shell) { s_CharWindow->m_Shell->ShowField3D(f); ok = true; } });
    return ok;
}

static bool UIScriptField3DShowVectors(CScriptArray * u, CScriptArray * v, CScriptArray * w, CScriptArray * heights, const std::string & ground, const std::string & name, bool terrain_following)
{
    auto names = [](CScriptArray * a){ std::vector<std::string> r; for(asUINT i = 0; a && i < a->GetSize(); i++) r.push_back(*static_cast<std::string*>(a->At(i))); return r; };
    std::vector<std::string> un = names(u), vn = names(v), wn = names(w);
    std::vector<double> hs;
    for(asUINT i = 0; heights && i < heights->GetSize(); i++) hs.push_back(*static_cast<double*>(heights->At(i)));
    std::string err;
    bool ok = false;
    UIInvoke([&]()
    {
        std::vector<std::shared_ptr<DataItem>> keep;
        auto maps = [&](const std::vector<std::string> & ns, std::vector<const GeoMapf *> & out) -> bool
        {
            for(const std::string & n : ns)
            {
                std::shared_ptr<DataItem> it = GetDataCatalog().Find(n);
                if(!it) it = GetDataCatalog().Load(n);
                GeoMapf * m = it? it->As<GeoMapf>() : nullptr;
                if(m == nullptr) { err = "No map '" + n + "'"; return false; }
                keep.push_back(it);
                out.push_back(m);
            }
            return true;
        };
        std::vector<const GeoMapf *> um, vm, wm;
        if(!maps(un,um) || !maps(vn,vm) || !maps(wn,wm)) return;
        const GeoMapf * g = nullptr;
        if(!ground.empty())
        {
            std::vector<const GeoMapf *> gm;
            if(!maps({ground},gm)) return;
            g = gm[0];
        }
        auto f = std::make_shared<FHField3D>();
        f->name = name;
        if(!FHField3DFromVectorMaps(um,vm,wm,{},hs,g,terrain_following,*f,err)) return;
        if(s_CharWindow && s_CharWindow->m_Shell)
        {
            s_CharWindow->m_Shell->ShowField3D(f);
            ok = true;
        }
    });
    if(!ok) ScriptSetException(err.empty()? std::string("The field could not be shown") : err);
    return ok;
}

GeoMapf * FHCompareComputeMap(const std::shared_ptr<GeoMapf> & ca, const std::shared_ptr<GeoMapf> & cb, const FHCompareState & st, const FHExpr * ex,
                             size_t * cat, size_t & n, double & sum, double & mx);

static int UIScriptCompareMode(const std::string & m)
{
    std::string s = m;
    std::transform(s.begin(),s.end(),s.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    if(s == "lens") return FHCMP_LENS;
    if(s == "side" || s == "sidebyside" || s == "side by side") return FHCMP_SIDE;
    if(s == "difference" || s == "diff") return FHCMP_DIFF;
    return FHCMP_SWIPE;
}

static bool UIScriptMapCompare(const std::string & a, const std::string & b, const std::string & mode)
{
    bool ok = false;
    UIInvoke([&]()
    {
        if(!s_CharWindow || !s_CharWindow->m_Shell) return;
        for(const std::string & n : {a,b})
        {
            if(!s_CharWindow->GetLayerByName(n))
            {
                if(std::shared_ptr<DataItem> d = GetDataCatalog().Find(n)) s_CharWindow->ShowData(d,false);
            }
        }
        if(!s_CharWindow->GetLayerByName(a) || !s_CharWindow->GetLayerByName(b)) return;
        s_CharWindow->m_Shell->StartCompare(a,b,UIScriptCompareMode(mode),b);
        ok = true;
    });
    if(!ok) ScriptSetException("MapCompare: no layers or data named '" + a + "' and '" + b + "'");
    return ok;
}

static void UIScriptMapCompareOff()
{
    UIInvoke([&](){ if(s_CharWindow && s_CharWindow->m_Shell) s_CharWindow->m_Shell->StopCompare(); });
}

static bool UIScriptMapCompareSet(const std::string & settings)
{
    bool ok = true;
    std::string err;
    UIInvoke([&]()
    {
        if(!s_CharWindow || !s_CharWindow->GetMapWidget()) { ok = false; return; }
        FHCompareState & st = s_CharWindow->GetMapWidget()->m_Compare;
        auto trim = [](std::string x){ size_t a = x.find_first_not_of(" \t"), b = x.find_last_not_of(" \t"); return a == std::string::npos? std::string() : x.substr(a,b - a + 1); };
        auto on = [](const std::string & v){ return v == "on" || v == "true" || v == "1" || v == "yes"; };
        size_t pos = 0;
        while(pos <= settings.size())
        {
            size_t end = settings.find(';',pos);
            if(end == std::string::npos) end = settings.size();
            std::string kv = settings.substr(pos,end - pos);
            pos = end + 1;
            size_t eq = kv.find('=');
            if(eq == std::string::npos) { if(!trim(kv).empty()) err = "no value in '" + trim(kv) + "'"; continue; }
            std::string k = trim(kv.substr(0,eq)), v = trim(kv.substr(eq + 1));
            try
            {
                if(k == "mode") st.mode = UIScriptCompareMode(v);
                else if(k == "diff")
                {
                    static const char * names[] = {"difference","percent","ratio","categories","expression"};
                    int d = -1;
                    for(int i = 0; i < 5; i++) if(v == names[i]) d = i;
                    if(v == "diff") d = 0;
                    if(d < 0) err = "unknown diff '" + v + "'"; else st.diff = d;
                }
                else if(k == "expr") { st.expr = v; st.diff = FHCMPD_EXPR; FHExpr x; std::string e2; if(!x.Parse(v,e2)) err = "expression: " + e2; }
                else if(k == "hide") st.hide = std::stof(v);
                else if(k == "range") { if(v == "auto") st.auto_range = true; else { st.auto_range = false; st.range = std::stof(v); } }
                else if(k == "wet") st.wet = std::stof(v);
                else if(k == "nodata0") st.nodata_zero = on(v);
                else if(k == "opacity") st.opacity = std::stof(v);
                else if(k == "split") st.split = std::clamp(std::stof(v),0.0f,1.0f);
                else if(k == "vertical") st.vertical = on(v);
                else if(k == "lens") st.lens_r = std::max(10.0f,std::stof(v));
                else if(k == "preset") { if(s_CharWindow->m_Shell) s_CharWindow->m_Shell->ComparePreset(v); }
                else err = "unknown setting '" + k + "'";
            }catch(...)
            {
                err = "not a number for " + k + ": '" + v + "'";
            }
        }
        st.stats_dirty = true;
        st.version++;
    });
    if(!err.empty()) { ScriptSetException("MapCompareSet: " + err); return false; }
    return ok;
}

static std::string UIScriptMapCompareSave()
{
    std::string name, err;
    bool ok = false;
    UIInvoke([&](){ if(s_CharWindow && s_CharWindow->m_Shell) ok = s_CharWindow->m_Shell->CompareSaveLayer(err,&name); });
    if(!ok) ScriptSetException("MapCompareSave: " + (err.empty()? std::string("nothing is compared") : err));
    return name;
}

static std::string UIScriptLayerExpression(const std::string & expr, const std::string & a, const std::string & b, const std::string & name)
{
    FHExpr ex;
    std::string err;
    if(!ex.Parse(expr,err)) { ScriptSetException("LayerExpression: " + err); return ""; }
    std::string made;
    UIInvoke([&]()
    {
        std::shared_ptr<DataItem> da = GetDataCatalog().Find(a), db = GetDataCatalog().Find(b.empty()? a : b);
        if(!da) da = GetDataCatalog().Load(a);
        if(!db) db = GetDataCatalog().Load(b.empty()? a : b);
        GeoMapf * ma = da? da->As<GeoMapf>() : nullptr;
        GeoMapf * mb = db? db->As<GeoMapf>() : nullptr;
        if(ma == nullptr || mb == nullptr) { err = "no raster '" + (ma == nullptr? a : b) + "'"; return; }
        FHCompareState st;
        st.diff = FHCMPD_EXPR;
        st.expr = expr;
        size_t cat[5];
        size_t n = 0;
        double sum = 0.0, mx = 0.0;
        std::shared_ptr<GeoMapf> ca(ma->GetCopy()), cb(mb->GetCopy());
        GeoMapf * out = FHCompareComputeMap(ca,cb,st,&ex,cat,n,sum,mx);
        std::string base = name.empty()? std::string("Expression ") + expr : name;
        made = base;
        for(int k = 2; GetDataCatalog().Find(made); k++) made = base + " " + std::to_string(k);
        std::shared_ptr<DataItem> d = GetDataCatalog().Add(out,made,"Results","LayerExpression: " + expr + " (A " + a + ", B " + b + ")");
        if(d && s_CharWindow) s_CharWindow->ShowData(d,false);
    });
    if(made.empty()) ScriptSetException("LayerExpression: " + err);
    return made;
}

static bool UIScriptWeatherView(const std::string & settings)
{
    bool ok = false;
    UIInvoke([&](){ if(s_CharWindow && s_CharWindow->m_Shell) ok = s_CharWindow->m_Shell->WeatherSettings(settings); });
    return ok;
}

static bool UIScriptField3DView(const std::string & settings)
{
    bool ok = false;
    UIInvoke([&](){ if(s_CharWindow && s_CharWindow->m_Shell) ok = s_CharWindow->m_Shell->Field3DSettings(settings); });
    return ok;
}

// --- web services (fhwebservices.h) ---

static CScriptArray * UIScriptServiceLayers(const std::string & url)
{
    std::vector<FHServiceLayer> layers;
    std::string err;
    if(!FHDiscoverService(url,layers,err))
    {
        ScriptSetException(err);
        return ScriptStringArray({});
    }
    std::vector<std::string> r;
    for(const FHServiceLayer & l : layers)
    {
        r.push_back(l.kind + " | " + l.title + " | " + l.name + " | " + l.url);
    }
    return ScriptStringArray(r);
}

// the layer of a service by its name or title (empty kind when not found)
static FHServiceLayer FHServiceFind(const std::string & url, const std::string & layer, std::string & err)
{
    std::vector<FHServiceLayer> layers;
    FHDiscoverService(url,layers,err);
    for(const FHServiceLayer & l : layers)
    {
        if(l.name == layer || l.title == layer) return l;
    }
    if(err.empty()) err = "No layer '" + layer + "' in " + url;
    return FHServiceLayer();
}

static bool UIScriptServiceAdd(const std::string & url, const std::string & layer)
{
    std::string err;
    FHServiceLayer l = FHServiceFind(url,layer,err);
    if(l.kind != "tiles")
    {
        ScriptSetException(l.kind.empty()? err : "'" + layer + "' is not an image layer: download its features with ServiceDownload");
        return false;
    }
    bool ok = false;
    UIInvoke([&](){ if(s_CharWindow) ok = s_CharWindow->AddTileLayer(l.url,l.title,22) != 0; });
    return ok;
}

static std::string UIScriptServiceDownload(const std::string & url, const std::string & layer, const std::string & file_in)
{
    std::string err;
    FHServiceLayer l = FHServiceFind(url,layer,err);
    if(l.kind != "features")
    {
        ScriptSetException(l.kind.empty()? err : "'" + layer + "' has no features: add it as a layer with ServiceAddLayer");
        return "";
    }
    BoundingBox view(-180.0,180.0,-85.0,85.0);
    UIInvoke([&](){ if(s_CharWindow) s_CharWindow->GetViewRegionWGS84(view); });
    std::string file = file_in;
    if(file.empty())
    {
        std::error_code ec;
        std::filesystem::path dir = std::filesystem::temp_directory_path(ec) / "fasthazard";
        std::filesystem::create_directories(dir,ec);
        std::string safe;
        for(char ch : l.title) safe.push_back(std::isalnum((unsigned char)(ch))? ch : '_');
        file = (dir / (safe + "_" + std::to_string((long long)(std::chrono::system_clock::now().time_since_epoch().count() % 1000000000LL)) + ".gpkg")).string();
    }
    if(!FHDownloadFeatures(l,view,file,err))
    {
        ScriptSetException(err);
        return "";
    }
    UIInvoke([&](){ if(s_CharWindow) s_CharWindow->OpenFile(file); });
    return file;
}

static CScriptArray * UIScriptCrsSearch(const std::string & text, int max)
{
    std::vector<std::string> r;
    for(const FHCrsInfo * c : FHCrsSearch(text,(size_t)(std::max(1,max))))
    {
        r.push_back(c->id + "  " + c->name);
    }
    return ScriptStringArray(r);
}

static void UIScriptOpenFile(const std::string & path)
{
    // a script goes on when the data is there: vector data is read in the background, the script waits for it on its own
    //thread while the window goes on
    auto added = std::make_shared<std::atomic<bool>>(false);
    bool waits = !UIInvokeQueue::Get().IsUIThread();
    UIInvoke([&]()
    {
        if(s_CharWindow != nullptr)
        {
            s_CharWindow->OpenFile(path,!waits,added);
        }
    });
    if(waits)
    {
        for(int i = 0; i < 6000 && !added->load(); i++)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
}

#endif
