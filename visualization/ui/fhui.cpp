#include "fhi18n.h"
#include "../../common/defines.h"
#include "../../util/platform/fhplatform.h"

#if FF_HAS_VISUAL

#include "fhui.h"
#include "../../util/platform/generalsettingsmanager.h"
#include <filesystem>
#include <fstream>
#include <cstdlib>
#include <iterator>
#include <cstdarg>
#include <cmath>
#include <set>
#include <algorithm>
#include <map>
#include <set>
#include <vector>
#include <string>
#include "glad/glad.h"
#include "nanovg/nanovg.h"
#include "nanovg/stb_image.h"
#define NANOVG_GL3 1
#include "nanovg/nanovg_gl.h"
#include "../../util/platform/executablepath.h"
#include "../../external/nanogui/nanogui_resources.h"
#include "../fhframepacing.h"
#include <unordered_map>

namespace FHUI
{

static float s_Scale = 1.0f;
static Palette s_Palette;
static ImFont * s_Fonts[FontCount] = {nullptr};
static NVGcontext * s_ImageContext = nullptr;
static std::map<std::string,std::pair<ImTextureID,ImVec2>> s_Images;

float Scale()
{
    return s_Scale;
}

static bool s_Compact = false;
static int s_Touch = -1;          // -1: from the page of the browser (FH_TOUCH=1)
void SetCompact(bool compact) { s_Compact = compact; }
static bool s_RibbonArea = false;
void SetRibbonArea(bool in) { s_RibbonArea = in; }
bool Compact() { return s_Compact; }
bool Touch()
{
    if(s_Touch < 0) s_Touch = fhplatform::Env("FH_TOUCH") == "1"? 1 : 0;
    return s_Touch == 1;
}
void SetTouch(bool touch) { s_Touch = touch? 1 : 0; }
bool Finger() { return Touch() || ImGui::GetIO().MouseSource == ImGuiMouseSource_TouchScreen; }
float HitScale() { return Finger()? 3.0f : 1.0f; }
ImVec2 FitScreen(ImVec2 size)
{
    ImVec2 d = ImGui::GetIO().DisplaySize;
    if(d.x > 0.0f && size.x > d.x * 0.96f) size.x = std::floor(d.x * 0.96f);
    if(d.y > 0.0f && size.y > d.y * 0.92f) size.y = std::floor(d.y * 0.92f);
    return size;
}

const Palette & Colors()
{
    return s_Palette;
}

bool IsLight()
{
    return s_Palette.light;
}

ImFont * Font(FontId id)
{
    ImFont * f = s_Fonts[id] != nullptr? s_Fonts[id] : ImGui::GetIO().Fonts->Fonts[0];
    // Dear ImGui tells a font the pixels of the screen when it becomes the current one (PushFont): one that text is only
    // drawn with (ImDrawList::AddText) would be made for a screen of one pixel per unit, and look blurry on a phone
    const float density = ImGui::GetCurrentContext()->CurrentPixelDensity;
    if(density > 0.0f) f->CurrentRasterizerDensity = density;
    return f;
}

std::string DataFolder()
{
    static std::string cached;
    static bool done = false;
    if(done)
    {
        return cached;
    }
    done = true;
    std::vector<std::filesystem::path> starts = {std::filesystem::path(getExecutableDirectory()),std::filesystem::current_path()};
    std::error_code ec;
    for(const std::filesystem::path & s : starts)
    {
        std::filesystem::path p = s;
        for(int i = 0; i < 6; i++)
        {
            if(std::filesystem::exists(p / "data" / "fonts" / "Inter-Regular.ttf",ec))
            {
                cached = (p / "data").string();
                return cached;
            }
            if(!p.has_parent_path() || p.parent_path() == p)
            {
                break;
            }
            p = p.parent_path();
        }
    }
    return cached;
}

static ImVec4 Hex(unsigned int rgb, float a = 1.0f)
{
    return ImVec4(((rgb >> 16) & 0xff)/255.0f,((rgb >> 8) & 0xff)/255.0f,(rgb & 0xff)/255.0f,a);
}

static void LoadFonts(float scale)
{
    ImGuiIO & io = ImGui::GetIO();
    io.Fonts->Clear();
    std::string data = DataFolder();
    std::string inter = data.empty()? std::string() : (std::filesystem::path(data) / "fonts" / "Inter-Regular.ttf").string();
    std::string inter_bold = data.empty()? std::string() : (std::filesystem::path(data) / "fonts" / "Inter-SemiBold.ttf").string();
    std::string icons = data.empty()? std::string() : (std::filesystem::path(data) / "fonts" / "lucide.ttf").string();
    std::error_code ec;
    bool has_inter = !inter.empty() && std::filesystem::exists(inter,ec);
    bool has_bold = !inter_bold.empty() && std::filesystem::exists(inter_bold,ec);
    bool has_icons = !icons.empty() && std::filesystem::exists(icons,ec);

    static const ImWchar icon_ranges[] = {ICON_MIN_LC,ICON_MAX_LC,0};
    // all glyphs of the fonts: the atlas of Dear ImGui loads them when they are first drawn
    static const ImWchar * text_ranges = nullptr;
    //fonts of the system for the scripts that Inter has not (Chinese, Japanese, Korean, Arabic, Hebrew, Indic, Thai,
    //symbols), merged after the text fonts; read once and shared by all sizes
    static std::vector<std::vector<char>> fallback_data;
    if(fallback_data.empty())
    {
        std::vector<std::string> candidates;
#ifdef _WIN32
        const char * win = std::getenv("WINDIR");
        std::string fd = std::string(win? win : "C:\\Windows") + "\\Fonts\\";
        for(const char * f : {"segoeui.ttf","seguisym.ttf","msyh.ttc","YuGothR.ttc","meiryo.ttc","malgun.ttf","Nirmala.ttf","LeelawUI.ttf","arial.ttf"}) candidates.push_back(fd + f);
#elif defined(__APPLE__)
        for(const char * f : {"/System/Library/Fonts/Supplemental/Arial Unicode.ttf","/System/Library/Fonts/PingFang.ttc","/System/Library/Fonts/Hiragino Sans GB.ttc","/System/Library/Fonts/AppleSDGothicNeo.ttc","/System/Library/Fonts/Supplemental/Arial.ttf"}) candidates.push_back(f);
#else
        for(const char * f : {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf","/usr/share/fonts/dejavu/DejaVuSans.ttf","/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc","/usr/share/fonts/noto-cjk/NotoSansCJK-Regular.ttc",
                              "/usr/share/fonts/google-noto-cjk/NotoSansCJK-Regular.ttc","/usr/share/fonts/truetype/noto/NotoSansArabic-Regular.ttf","/usr/share/fonts/truetype/noto/NotoSansHebrew-Regular.ttf",
                              "/usr/share/fonts/truetype/noto/NotoSansDevanagari-Regular.ttf","/usr/share/fonts/truetype/noto/NotoSansThai-Regular.ttf","/usr/share/fonts/truetype/noto/NotoSansSymbols2-Regular.ttf"}) candidates.push_back(f);
#endif
        // the Chinese and Japanese of the interface, with the program (data/fonts, tools/fonts/make_cjk_subset.py): for
        // where no font of the system has them (a page, the Android app, a Linux without CJK fonts); last, the fonts of
        // the system come first
        if(!data.empty()) candidates.push_back((std::filesystem::path(data) / "fonts" / "NotoSansCJK-FastHazard.ttf").string());
        for(const std::string & c : candidates)
        {
            std::error_code fe;
            std::filesystem::path p(std::u8string(c.begin(),c.end()));       // the names are UTF-8
            if(!std::filesystem::exists(p,fe) || std::filesystem::file_size(p,fe) > 64u * 1024u * 1024u) continue;
            std::ifstream in(p,std::ios::binary);
            std::vector<char> d((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
            if(!d.empty()) fallback_data.push_back(std::move(d));
            if(fallback_data.size() >= 8) break;
        }
    }
    auto merge_fallbacks = [&](float px)
    {
        for(std::vector<char> & d : fallback_data)
        {
            ImFontConfig cfg;
            cfg.MergeMode = true;
            cfg.FontDataOwnedByAtlas = false;
            cfg.OversampleH = 1;
            cfg.OversampleV = 1;
            cfg.GlyphExcludeRanges = icon_ranges;
            io.Fonts->AddFontFromMemoryTTF(d.data(),(int)(d.size()),px,&cfg);
        }
    };

    auto text_font = [&](const std::string & path, float px, bool bold) -> ImFont *
    {
        ImFontConfig cfg;
        cfg.OversampleH = 2;
        cfg.OversampleV = 2;
        cfg.PixelSnapH = false;
        //the icons come from the icon font (Inter has glyphs in the same private range)
        cfg.GlyphExcludeRanges = icon_ranges;
        ImFont * f = nullptr;
        if(!path.empty() && std::filesystem::exists(path,ec))
        {
            f = io.Fonts->AddFontFromFileTTF(path.c_str(),px,&cfg,text_ranges);
        }else
        {
            //the fonts that come with nanogui (Roboto) when data/fonts is missing
            cfg.FontDataOwnedByAtlas = false;
            f = io.Fonts->AddFontFromMemoryTTF(bold? (void*)roboto_bold_ttf : (void*)roboto_regular_ttf,
                                               bold? (int)roboto_bold_ttf_size : (int)roboto_regular_ttf_size,px,&cfg,text_ranges);
        }
        merge_fallbacks(px);
        return f;
    };
    auto merge_icons = [&](float px)
    {
        if(!has_icons)
        {
            return;
        }
        ImFontConfig cfg;
        cfg.MergeMode = true;
        cfg.PixelSnapH = true;
        cfg.GlyphMinAdvanceX = px;
        cfg.GlyphOffset = ImVec2(0.0f,px * 0.12f);
        io.Fonts->AddFontFromFileTTF(icons.c_str(),px,&cfg,icon_ranges);
    };

    float base = 15.0f * scale;
    s_Fonts[FontRegular] = text_font(has_inter? inter : std::string(),base,false);
    merge_icons(base);
    s_Fonts[FontBold] = text_font(has_bold? inter_bold : std::string(),base,true);
    merge_icons(base);
    s_Fonts[FontSmall] = text_font(has_inter? inter : std::string(),13.0f * scale,false);
    merge_icons(13.0f * scale);
    s_Fonts[FontTitle] = text_font(has_bold? inter_bold : std::string(),18.0f * scale,true);
    merge_icons(18.0f * scale);
    if(has_icons)
    {
        ImFontConfig cfg;
        cfg.PixelSnapH = true;
        s_Fonts[FontIconLarge] = io.Fonts->AddFontFromFileTTF(icons.c_str(),22.0f * scale,&cfg,icon_ranges);
    }else
    {
        s_Fonts[FontIconLarge] = s_Fonts[FontTitle];
    }
    {
        ImFontConfig cfg;
        cfg.FontDataOwnedByAtlas = false;
        s_Fonts[FontMono] = io.Fonts->AddFontFromMemoryTTF((void*)robotomono_regular_ttf,(int)robotomono_regular_ttf_size,14.0f * scale,&cfg,text_ranges);
        merge_fallbacks(14.0f * scale);
        merge_icons(14.0f * scale);
    }
    io.FontDefault = s_Fonts[FontRegular];
}

bool SavedThemeIsLight()
{
    return GeneralSettingsManager::getInstance().getSetting<std::string>("Theme","dark") == "light";
}

ImVec4 ThemeBackground(bool light)
{
    return light? Hex(0xE9ECEE) : Hex(0x131517);
}

void SetTheme(bool light)
{
    Palette & p = s_Palette;
    p.light = light;
    p.background = ThemeBackground(light);
    if(light)
    {
        p.accent = Hex(0x1A6FAE);
        p.accent_hover = Hex(0x155D93);
        p.accent_soft = Hex(0xE1EEF8);
        p.accent_pressed = Hex(0x104B78);
        p.on_accent = Hex(0xFFFFFF);
        p.surface = Hex(0xFFFFFF);
        p.raised = Hex(0xFFFFFF);
        p.field = Hex(0xF0F2F4);
        p.surface_hover = Hex(0xE9EDF0);
        p.surface_pushed = Hex(0xDCE2E6);
        p.border = Hex(0xE1E5E8);
        p.text = Hex(0x1D2329);
        p.text_secondary = Hex(0x56616B);
        p.text_disabled = Hex(0x858F97);
    }else
    {
        p.accent = Hex(0x4FA8E0);
        p.accent_hover = Hex(0x6FBBEA);
        p.accent_soft = Hex(0x223848);
        p.accent_pressed = Hex(0x3A93CC);
        p.on_accent = Hex(0x0B1822);
        p.surface = Hex(0x1B1E21);
        p.raised = Hex(0x22262A);
        p.field = Hex(0x2C3237);
        p.surface_hover = Hex(0x343A40);
        p.surface_pushed = Hex(0x40474E);
        p.border = Hex(0x2F353A);
        p.text = Hex(0xE6E8EA);
        p.text_secondary = Hex(0xAEB5BB);
        p.text_disabled = Hex(0x7E878F);
    }
    p.success = Hex(0x22C55E);
    p.warning = Hex(0xF59E0B);
    p.error = Hex(0xEF4444);

    ImGuiStyle & st = ImGui::GetStyle();
    st = ImGuiStyle();
    st.WindowPadding = ImVec2(14,12);
    st.FramePadding = ImVec2(10,6);
    st.CellPadding = ImVec2(8,5);
    st.ItemSpacing = ImVec2(8,7);
    st.ItemInnerSpacing = ImVec2(6,4);
    st.IndentSpacing = 16;
    st.ScrollbarSize = 10;
    st.GrabMinSize = 12;
    st.WindowBorderSize = 1;
    st.ChildBorderSize = 1;
    st.PopupBorderSize = 1;
    st.FrameBorderSize = 0;
    st.TabBorderSize = 0;
    st.WindowRounding = 10;
    st.ChildRounding = 8;
    st.FrameRounding = 6;
    st.PopupRounding = 8;
    st.ScrollbarRounding = 6;
    st.GrabRounding = 6;
    st.TabRounding = 6;
    st.WindowTitleAlign = ImVec2(0.0f,0.5f);
    st.SeparatorTextBorderSize = 1;
    st.SelectableTextAlign = ImVec2(0.0f,0.5f);
    st.InputTextCursorSize = 2.0f;
    st.ScrollbarSize = 9;
    st.TabBarOverlineSize = 2;
    // tooltips sooner, as native ones: the delays of Dear ImGui are long
    st.HoverStationaryDelay = 0.10f;
    st.HoverDelayShort = 0.10f;
    st.HoverDelayNormal = 0.30f;
    // a touch screen, as the page of the browser says (FH_TOUCH=1): fingers are less precise than a mouse, the
    //scroll bars wider and the items reach a little beyond what they show
    if(Touch())
    {
        st.ScrollbarSize = 16;
        st.TouchExtraPadding = ImVec2(6.0f,6.0f);
    }
    st.ScaleAllSizes(s_Scale);
    // (scaled down, a line of one pixel became none)
    for(float * line : {&st.WindowBorderSize,&st.ChildBorderSize,&st.PopupBorderSize}) *line = std::max(1.0f,*line);

    ImVec4 * c = st.Colors;
    c[ImGuiCol_Text] = p.text;
    c[ImGuiCol_TextDisabled] = p.text_disabled;
    c[ImGuiCol_WindowBg] = p.surface;
    c[ImGuiCol_ChildBg] = ImVec4(0,0,0,0);
    c[ImGuiCol_PopupBg] = p.raised;
    c[ImGuiCol_Border] = p.border;
    // the hover of buttons and the press: a step darker each, so a click is seen
    c[ImGuiCol_BorderShadow] = ImVec4(0,0,0,0);
    c[ImGuiCol_FrameBg] = p.field;
    // fields: a clearer hover, and a tint of the accent while they are used
    c[ImGuiCol_FrameBgHovered] = Mix(p.field,p.surface_hover,0.6f);
    c[ImGuiCol_FrameBgActive] = Mix(c[ImGuiCol_FrameBg],p.accent,light? 0.08f : 0.14f);
    c[ImGuiCol_TitleBg] = p.surface;
    c[ImGuiCol_TitleBgActive] = p.surface;
    c[ImGuiCol_TitleBgCollapsed] = p.surface;
    c[ImGuiCol_MenuBarBg] = p.surface;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0,0,0,0);
    c[ImGuiCol_ScrollbarGrab] = p.surface_pushed;
    c[ImGuiCol_ScrollbarGrabHovered] = p.text_disabled;
    c[ImGuiCol_ScrollbarGrabActive] = p.accent;
    c[ImGuiCol_CheckMark] = p.accent;
    // a checked box: the soft accent with the check in the accent (the default of ImGui is a dark box in both themes)
    c[ImGuiCol_CheckboxSelectedBg] = p.accent_soft;
    c[ImGuiCol_SliderGrab] = p.accent;
    c[ImGuiCol_SliderGrabActive] = p.accent_pressed;
    c[ImGuiCol_Button] = p.field;
    c[ImGuiCol_ButtonHovered] = p.surface_hover;
    c[ImGuiCol_ButtonActive] = p.surface_pushed;
    c[ImGuiCol_Header] = p.accent_soft;
    c[ImGuiCol_HeaderHovered] = Mix(p.surface_hover,p.accent_soft,0.35f);
    c[ImGuiCol_HeaderActive] = p.accent_soft;
    c[ImGuiCol_Separator] = p.border;
    c[ImGuiCol_SeparatorHovered] = p.accent;
    c[ImGuiCol_SeparatorActive] = p.accent;
    c[ImGuiCol_ResizeGrip] = ImVec4(0,0,0,0);
    c[ImGuiCol_ResizeGripHovered] = p.accent;
    c[ImGuiCol_ResizeGripActive] = p.accent;
    c[ImGuiCol_Tab] = ImVec4(0,0,0,0);
    c[ImGuiCol_TabHovered] = p.surface_hover;
    c[ImGuiCol_TabSelected] = p.accent_soft;
    c[ImGuiCol_TabSelectedOverline] = p.accent;
    c[ImGuiCol_TabDimmed] = ImVec4(0,0,0,0);
    c[ImGuiCol_TabDimmedSelected] = p.accent_soft;
    c[ImGuiCol_PlotLines] = p.accent;
    c[ImGuiCol_PlotLinesHovered] = p.accent_hover;
    c[ImGuiCol_PlotHistogram] = p.accent;
    c[ImGuiCol_PlotHistogramHovered] = p.accent_hover;
    c[ImGuiCol_TableHeaderBg] = p.field;
    c[ImGuiCol_TableBorderStrong] = p.border;
    c[ImGuiCol_TableBorderLight] = p.border;
    c[ImGuiCol_TableRowBg] = ImVec4(0,0,0,0);
    c[ImGuiCol_TableRowBgAlt] = ImVec4(p.field.x,p.field.y,p.field.z,0.4f);
    c[ImGuiCol_TextSelectedBg] = ImVec4(p.accent.x,p.accent.y,p.accent.z,0.30f);
    c[ImGuiCol_DragDropTarget] = p.accent;
    c[ImGuiCol_NavCursor] = p.accent;
    // the caret: the defaults are white, invisible on the light theme
    c[ImGuiCol_InputTextCursor] = p.accent;
    c[ImGuiCol_ModalWindowDimBg] = Hex(0x000000,light? 0.25f : 0.45f);
}

void Init(float scale, bool light)
{
    s_Scale = std::max(0.75f,std::min(scale,4.0f));
    LoadFonts(s_Scale);
    SetTheme(light);
}

void SetImageContext(NVGcontext * ctx)
{
    s_ImageContext = ctx;
}

// --- images ----------------------------------------------------------------------------------------------------------

// the pixels of an image: red, green, blue and alpha
struct Pixels
{
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
};

// an image in another, smaller size: every pixel is the mean of what it covers. The colors count by their alpha, else
// the color of the empty pixels gives an edge around what is drawn
static Pixels Shrink(const Pixels & in, int w, int h)
{
    Pixels out{w,h,std::vector<uint8_t>((size_t)(w) * (size_t)(h) * 4)};
    const double sx = (double)(in.w) / w, sy = (double)(in.h) / h;
    for(int y = 0; y < h; y++)
    {
        const double y0 = y * sy, y1 = std::min((double)(in.h),(y + 1) * sy);
        for(int x = 0; x < w; x++)
        {
            const double x0 = x * sx, x1 = std::min((double)(in.w),(x + 1) * sx);
            double sum[4] = {0.0,0.0,0.0,0.0}, area = 0.0;
            for(int r = (int)(y0); r < in.h && r < y1; r++)
            {
                const double wy = std::min(y1,r + 1.0) - std::max(y0,(double)(r));
                for(int k = (int)(x0); k < in.w && k < x1; k++)
                {
                    const double f = wy * (std::min(x1,k + 1.0) - std::max(x0,(double)(k)));
                    const uint8_t * p = &in.rgba[((size_t)(r) * (size_t)(in.w) + (size_t)(k)) * 4];
                    for(int i = 0; i < 3; i++) sum[i] += f * p[3] * p[i];
                    sum[3] += f * p[3];
                    area += f;
                }
            }
            uint8_t * q = &out.rgba[((size_t)(y) * (size_t)(w) + (size_t)(x)) * 4];
            for(int i = 0; i < 3; i++) q[i] = sum[3] > 0.0? (uint8_t)(std::min(255.0,sum[i] / sum[3] + 0.5)) : (uint8_t)(0);
            q[3] = area > 0.0? (uint8_t)(std::min(255.0,sum[3] / area + 0.5)) : (uint8_t)(0);
        }
    }
    return out;
}

static ImTextureID Upload(const Pixels & px, int flags)
{
    const int img = nvgCreateImageRGBA(s_ImageContext,px.w,px.h,flags,px.rgba.data());
    return img > 0? (ImTextureID)(intptr_t)(nvglImageHandleGL3(s_ImageContext,img)) : (ImTextureID)(0);
}

// what DrawImage makes the copies in the size of an icon from: the image at a few hundred pixels, and the copies
struct IconSource
{
    Pixels pixels;
    std::map<std::pair<int,int>,ImTextureID> sizes;
};
static std::map<ImTextureID,IconSource> s_IconSources;

// a picture for the dark theme: black lines and letters become light, and dark colors lighter
static void ForDarkTheme(Pixels & px)
{
    for(size_t i = 0; i + 3 < px.rgba.size(); i += 4)
    {
        uint8_t * p = &px.rgba[i];
        const float light = 0.30f * p[0] + 0.59f * p[1] + 0.11f * p[2];
        const int spread = std::max({p[0],p[1],p[2]}) - std::min({p[0],p[1],p[2]});
        if(spread < 24 && light < 128.0f)
        {
            for(int k = 0; k < 3; k++) p[k] = (uint8_t)(std::min(255,250 - p[k]));
            continue;
        }
        const float mix = std::max(0.0f,(140.0f - light) / (255.0f - light)) * 0.75f;
        for(int k = 0; k < 3; k++) p[k] = (uint8_t)(p[k] + (255.0f - p[k]) * mix);
    }
}

// reads an image file as a texture, once for a key
static ImTextureID LoadImageOnce(const std::string & key, const std::string & path, ImVec2 * size, bool dark = false)
{
    auto it = s_Images.find(key);
    if(it == s_Images.end())
    {
        ImTextureID id = 0;
        ImVec2 sz(0,0);
        int w = 0, h = 0, n = 0;
        unsigned char * data = s_ImageContext != nullptr && !path.empty()? stbi_load(path.c_str(),&w,&h,&n,4) : nullptr;
        if(data != nullptr)
        {
            Pixels px{w,h,std::vector<uint8_t>(data,data + (size_t)(w) * (size_t)(h) * 4)};
            stbi_image_free(data);
            if(dark) ForDarkTheme(px);
            id = Upload(px,NVG_IMAGE_GENERATE_MIPMAPS);
            if(id != 0)
            {
                sz = ImVec2((float)(w),(float)(h));
                while(std::min(px.w,px.h) >= 512) px = Shrink(px,px.w / 2,px.h / 2);
                s_IconSources[id].pixels = std::move(px);
            }
        }
        it = s_Images.insert({key,{id,sz}}).first;
    }
    if(size != nullptr)
    {
        *size = it->second.second;
    }
    return it->second.first;
}

ImTextureID Image(const std::string & name, ImVec2 * size)
{
    const std::string data = DataFolder();
    return LoadImageOnce(name,data.empty()? std::string() : (std::filesystem::path(data) / "img" / name).string(),size);
}

ImTextureID ThemeImage(const std::string & name, ImVec2 * size)
{
    if(IsLight()) return Image(name,size);
    return LoadImageOnce("dark:" + name,(std::filesystem::path(DataFolder()) / "img" / name).string(),size,true);
}

ImTextureID ImageFile(const std::string & path, ImVec2 * size)
{
    // by the time of the file too: a picture that is written again is read again; the tick count is a 128 bit integer
    // with libc++ (macOS), for which std::to_string has no overload, and fits in 64 bits everywhere
    std::error_code tec;
    auto mt = std::filesystem::last_write_time(path,tec);
    return LoadImageOnce("file:" + path + ":" + (tec? std::string("0") : std::to_string(static_cast<long long>(mt.time_since_epoch().count()))),path,size);
}

// the pixels of the screen in one unit of the interface: more than one on a phone, in a browser and on a Retina display
static float PixelDensity()
{
    const float d = ImGui::GetCurrentContext()->CurrentPixelDensity;
    return d > 0.0f? d : 1.0f;
}

void DrawImage(ImDrawList * dl, ImTextureID img, const ImVec2 & pos, const ImVec2 & size, ImU32 tint, float rounding)
{
    const float d = PixelDensity();
    const int w = (int)(std::lround(size.x * d)), h = (int)(std::lround(size.y * d));
    if(img == 0 || w <= 0 || h <= 0) return;
    // on whole pixels of the screen
    const ImVec2 a(std::round(pos.x * d) / d,std::round(pos.y * d) / d), b(a.x + (float)(w) / d,a.y + (float)(h) / d);
    // an icon: a copy of exactly its pixels (they are drawn in a few sizes)
    auto it = std::min(w,h) <= 192? s_IconSources.find(img) : s_IconSources.end();
    if(it != s_IconSources.end() && w <= it->second.pixels.w && h <= it->second.pixels.h)
    {
        auto copy = it->second.sizes.find({w,h});
        if(copy == it->second.sizes.end()) copy = it->second.sizes.insert({{w,h},Upload(Shrink(it->second.pixels,w,h),0)}).first;
        if(copy->second != 0)
        {
            dl->AddImageRounded(copy->second,a,b,ImVec2(0,0),ImVec2(1,1),tint,rounding);
            return;
        }
    }
    // larger, a size that can follow the window: scaled by the graphics card with the mipmaps of the image, which the
    // sampler that Dear ImGui binds by itself does not use
    const ImGuiPlatformIO & pio = ImGui::GetPlatformIO();
    const bool mipmaps = pio.DrawCallback_SetSamplerFromTex != nullptr && pio.DrawCallback_SetSamplerLinear != nullptr;
    if(mipmaps) dl->AddCallback(pio.DrawCallback_SetSamplerFromTex,nullptr);
    dl->AddImageRounded(img,a,b,ImVec2(0,0),ImVec2(1,1),tint,rounding);
    if(mipmaps) dl->AddCallback(pio.DrawCallback_SetSamplerLinear,nullptr);
}

void ImageItem(ImTextureID img, const ImVec2 & size)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::Dummy(size);
    if(ImGui::IsItemVisible()) DrawImage(ImGui::GetWindowDrawList(),img,p,size);
}

void DrawIcon(ImDrawList * dl, const ImVec2 & center, float size, ImU32 col, const char * icon)
{
    // a whole size, as the font makes its glyphs for (else they are stretched a little), and on whole pixels of the
    // screen, where Dear ImGui would take whole units of the interface
    ImFont * f = Font(FontIconLarge);
    const float fs = std::max(1.0f,std::round(size)), d = PixelDensity();
    const ImVec2 is = f->CalcTextSizeA(fs,FLT_MAX,0.0f,icon);
    const ImDrawFlags flags = dl->Flags;
    dl->Flags |= ImDrawFlags_TextNoPixelSnap;
    dl->AddText(f,fs,ImVec2(std::round((center.x - is.x * 0.5f) * d) / d,std::round((center.y - is.y * 0.5f) * d) / d),col,icon);
    dl->Flags = flags;
}

ImTextureID HazardImage(const std::string & hazard, ImVec2 * size)
{
    std::string t = hazard;
    std::transform(t.begin(),t.end(),t.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
    static const std::vector<std::pair<std::string,std::string>> keys = {
        {"flood","house_flood.png"},{"slide","house_landslide.png"},{"wind","house_wind.png"},{"heat","house_heat.png"},
        {"hail","house_hail.png"},{"drought","house_drought.png"},{"tsunami","housen_coast.png"},{"coast","housen_coast.png"},{"erosion","house_erosion.png"},
        {"noise","house_noise.png"},{"risk","house_risk.png"},{"fire","house_fire.png"},{"tech","house_techrisk.png"}};
    for(const auto & k : keys)
    {
        if(t.find(k.first) != std::string::npos)
        {
            return ThemeImage(k.second,size);
        }
    }
    return 0;
}

// --- widgets --------------------------------------------------------------------------------------------------------

static ImU32 Col(const ImVec4 & c)
{
    return ImGui::ColorConvertFloat4ToU32(c);
}

ImVec4 Mix(const ImVec4 & a, const ImVec4 & b, float t)
{
    t = std::clamp(t,0.0f,1.0f);
    return ImVec4(a.x + (b.x - a.x) * t,a.y + (b.y - a.y) * t,a.z + (b.z - a.z) * t,a.w + (b.w - a.w) * t);
}

void RoundCorners(ImDrawList * dl, const ImVec2 & min, const ImVec2 & max, float radius, const ImVec4 & color)
{
    const float pi = 3.14159265f;
    const struct { ImVec2 at; float x, y, angle; } corners[] = {{min,1.0f,1.0f,pi},{ImVec2(max.x,min.y),-1.0f,1.0f,1.5f * pi},{max,-1.0f,-1.0f,0.0f},{ImVec2(min.x,max.y),1.0f,-1.0f,0.5f * pi}};
    for(const auto & c : corners)
    {
        dl->PathLineTo(c.at);
        dl->PathArcTo(ImVec2(c.at.x + c.x * radius,c.at.y + c.y * radius),radius,c.angle,c.angle + 0.5f * pi);
        dl->PathFillConvex(Col(color));          // (a fan from the corner: it sees the whole arc)
    }
}

// the values of the animations by item, with the frame they were last used (unused ones are dropped)
struct AnimValue
{
    float v = 0.0f;
    int frame = 0;
};
static std::unordered_map<ImGuiID,AnimValue> s_Anim;

float Anim(ImGuiID id, float target, float speed)
{
    int frame = ImGui::GetFrameCount();
    auto it = s_Anim.find(id);
    if(it == s_Anim.end() || frame - it->second.frame > 2)
    {
        // new, or not drawn for a while: starts where it should be; a hover fades in from 0
        AnimValue a;
        a.v = target > 0.5f && it == s_Anim.end()? 0.0f : target;
        it = s_Anim.insert_or_assign(id,a).first;
    }
    AnimValue & a = it->second;
    float dt = std::min(ImGui::GetIO().DeltaTime,0.1f);
    a.v += (target - a.v) * (1.0f - std::exp(-speed * dt));
    if(std::fabs(target - a.v) < 0.003f) a.v = target;
    else FHRequestFrames(0.15);
    a.frame = frame;
    // now and then the values of items that are gone
    if(frame % 600 == 0)
    {
        for(auto i = s_Anim.begin(); i != s_Anim.end();)
        {
            if(frame - i->second.frame > 60) i = s_Anim.erase(i); else ++i;
        }
    }
    return a.v;
}

static bool s_GroupOpen = false;
static float s_GroupStartX = 0.0f;

// the layout of the ribbon (see RibbonLayoutBegin)
struct RibbonLayoutState
{
    bool active = false;                            // between RibbonLayoutBegin and RibbonLayoutEnd
    std::string key;
    float width = 0.0f;
    RibbonPlace place = RibbonInRibbon;
    int index = 0;                                  // the group being drawn
    int first_hidden = -1;                          // groups from this one on go to the menu (-1: all fit)
    bool hidden = false;                            // the current group is not shown (drawn outside the window)
    ImVec2 resume;                                  // where the next group goes when this one is hidden
    std::vector<float> measured;                    // the widths of the groups in this frame
    std::map<std::string,std::vector<float>> widths;   // the widths of the groups of every tab, of the last frame
    bool overflow = false;
    // a group wider than the room next to "More" (the one that always stays in the ribbon): the buttons past the room
    // are not drawn in the ribbon but in the menu (group index, button index), and their widths still count
    int button = 0;                                 // the button of the current group
    float skipped_w = 0.0f;                         // the width of the buttons of this group not drawn
    std::set<std::pair<int,int>> skipped;           // this frame, in the ribbon
    std::set<std::pair<int,int>> to_menu;           // of the ribbon pass, for the menu pass
};
static RibbonLayoutState s_Layout;
static float RibbonGroupGap() { return s_Compact? 9.0f : 17.0f; }
static bool s_PageClicked = false;                  // RibbonPageClicked
static ImVec2 s_PageGroupTitle;                     // on a page: where the name of the group goes, above its rows

float RibbonMoreWidth()
{
    return (s_Compact? 40.0f : 64.0f) * s_Scale;
}

float RibbonGroupAvail()
{
    if(!s_Layout.active) return ImGui::GetContentRegionAvail().x;
    if(s_Layout.place != RibbonInRibbon) return FLT_MAX;
    // a hidden group is drawn far to the left: where it would have started
    float x = s_Layout.hidden? s_Layout.resume.x : ImGui::GetCursorScreenPos().x;
    return ImGui::GetWindowPos().x + 12.0f * s_Scale + s_Layout.width - x;
}

bool RibbonInMenuNow()
{
    return s_Layout.active && s_Layout.place == RibbonInMenu;
}

bool RibbonInPageNow()
{
    return s_Layout.active && s_Layout.place == RibbonInPage;
}

bool RibbonPageClicked()
{
    const bool r = s_PageClicked;
    s_PageClicked = false;
    return r;
}

void RibbonLayoutBegin(const std::string & key, float width, RibbonPlace place)
{
    s_Layout.active = true;
    s_Layout.key = key;
    s_Layout.width = width;
    s_Layout.place = place;
    s_Layout.index = 0;
    s_Layout.hidden = false;
    s_Layout.measured.clear();
    s_Layout.skipped.clear();
    //which groups fit, from the widths of the last frame: all when they fit in the full width, else as many as fit
    //next to the "More" button (the groups keep their order: the first one that does not fit and all after it go)
    s_Layout.first_hidden = -1;
    if(place == RibbonInPage) return;
    auto it = s_Layout.widths.find(key);
    if(it != s_Layout.widths.end())
    {
        const std::vector<float> & w = it->second;
        float gap = RibbonGroupGap() * s_Scale;
        float total = 0.0f;
        for(float x : w) total += x + gap;
        if(total > width)
        {
            float avail = width - RibbonMoreWidth() - gap;
            float cum = 0.0f;
            s_Layout.first_hidden = (int)(w.size());
            for(size_t i = 0; i < w.size(); i++)
            {
                cum += w[i] + gap;
                if(cum > avail)
                {
                    // at least one group stays in the ribbon
                    s_Layout.first_hidden = std::max(1,(int)(i));
                    break;
                }
            }
            if(s_Layout.first_hidden >= (int)(w.size())) s_Layout.first_hidden = -1;
        }
    }
}

bool RibbonLayoutEnd()
{
    s_Layout.active = false;
    // the widths of the groups for the next frame; the menu pass measures the same groups, the ribbon pass is used
    if(s_Layout.place == RibbonInRibbon)
    {
        s_Layout.widths[s_Layout.key] = s_Layout.measured;
        s_Layout.to_menu = s_Layout.skipped;
        s_Layout.overflow = s_Layout.first_hidden >= 0 || !s_Layout.skipped.empty();
    }
    return s_Layout.overflow;
}

void RibbonGroupBegin()
{
    s_Layout.hidden = false;
    if(RibbonInPageNow())
    {
        // the name comes with RibbonGroupEnd: its room here
        ImGui::Dummy(ImVec2(0.0f,6.0f * s_Scale));
        s_PageGroupTitle = ImGui::GetCursorScreenPos();
        ImGui::PushFont(Font(FontSmall));
        ImGui::Dummy(ImVec2(1.0f,ImGui::GetTextLineHeight()));
        ImGui::PopFont();
    }else if(s_Layout.active)
    {
        int i = s_Layout.index;
        bool in_menu = s_Layout.first_hidden >= 0 && i >= s_Layout.first_hidden;
        // the menu also has the buttons of a group that did not all fit in the ribbon
        bool partly = !in_menu && s_Layout.place == RibbonInMenu && s_Layout.to_menu.lower_bound({i,0}) != s_Layout.to_menu.end() &&
                      s_Layout.to_menu.lower_bound({i,0})->first == i;
        s_Layout.hidden = s_Layout.place == RibbonInRibbon? in_menu : !(in_menu || partly);
        s_Layout.button = 0;
        s_Layout.skipped_w = 0.0f;
        if(s_Layout.hidden)
        {
            // drawn far outside the window: measured, not seen and not clickable
            s_Layout.resume = ImGui::GetCursorScreenPos();
            ImGui::SetCursorScreenPos(ImVec2(-100000.0f,s_Layout.resume.y));
        }
    }
    // the buttons of a group have their own ID scope: the same label in two groups, such as a category and a button,
    //is no conflict
    static int s_GroupSerial = 0;
    ImGui::PushID(s_Layout.active? s_Layout.index : 100000 + (s_GroupSerial++ % 1000));
    ImGui::BeginGroup();
    s_GroupOpen = true;
    s_GroupStartX = ImGui::GetCursorScreenPos().x;
}

void RibbonGroupEnd(const char * name)
{
    if(!s_GroupOpen)
    {
        return;
    }
    s_GroupOpen = false;
    ImGui::EndGroup();
    ImGui::PopID();
    ImVec2 min = ImGui::GetItemRectMin();
    ImVec2 max = ImGui::GetItemRectMax();
    if(RibbonInPageNow())
    {
        s_Layout.index++;
        if(name != nullptr && name[0] != 0) ImGui::GetWindowDrawList()->AddText(Font(FontBold),Font(FontSmall)->LegacySize,s_PageGroupTitle,Col(s_Palette.text_secondary),fhi18n::Tr(name));
        return;
    }
    if(s_Layout.active)
    {
        s_Layout.measured.push_back(max.x - min.x + s_Layout.skipped_w);
        s_Layout.index++;
        if(s_Layout.hidden)
        {
            s_Layout.hidden = false;
            ImGui::SetCursorScreenPos(s_Layout.resume);
            return;
        }
        if(s_Layout.place == RibbonInMenu)
        {
            // in the menu: the name of the group below its buttons, every group on a row of its own
            if(name != nullptr && name[0] != 0)
            {
                ImGui::PushFont(Font(FontSmall));
                ImGui::TextColored(s_Palette.text_secondary,"%s",fhi18n::Tr(name));
                ImGui::PopFont();
            }
            ImGui::Dummy(ImVec2(0.0f,2.0f * s_Scale));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0.0f,2.0f * s_Scale));
            return;
        }
    }
    ImDrawList * dl = ImGui::GetWindowDrawList();
    if(s_Compact)
    {
        // small: no name under the group, a short line between groups
        float x = max.x + 4.0f * s_Scale;
        dl->AddLine(ImVec2(x,min.y + 6 * s_Scale),ImVec2(x,max.y - 6 * s_Scale),Col(s_Palette.border),1.0f);
        ImGui::SameLine(0.0f,RibbonGroupGap() * s_Scale);
        return;
    }
    std::string name_tr = name != nullptr? fhi18n::Text(name) : std::string();
    if(name != nullptr) name = name_tr.c_str();
    if(name != nullptr && name[0] != 0)
    {
        ImGui::PushFont(Font(FontSmall));
        ImVec2 ts = ImGui::CalcTextSize(name);
        float y = max.y + 1.0f * s_Scale;
        dl->AddText(ImVec2((min.x + max.x - ts.x) * 0.5f,y),Col(s_Palette.text_secondary),name);
        ImGui::PopFont();
    }
    float x = max.x + 8.0f * s_Scale;
    dl->AddLine(ImVec2(x,min.y + 4 * s_Scale),ImVec2(x,max.y + 14 * s_Scale),Col(s_Palette.border),1.0f);
    ImGui::SameLine(0.0f,17.0f * s_Scale);
}

using IconPainter = std::function<void(ImDrawList *, const ImVec2 & center, const ImVec2 & box)>;

// the first sentence of a tooltip, without its keys ("(Ctrl+O)"): what an action does, for a row that shows it
static std::string FirstSentence(const std::string & t)
{
    size_t e = t.size();
    for(const char * stop : {": ","; ",". ","\n"}) e = std::min(e,t.find(stop));
    std::string r = t.substr(0,e);
    // the keys are a short word in brackets at the end: (Home), (Ctrl+O)
    const size_t b = r.rfind(" (");
    if(b != std::string::npos && r.back() == ')' && r.size() - b < 16) r.resize(b);
    return r;
}

// a row of an action (ActionRow, and the ribbon on a page)
static bool PaintActionRow(const char * id, const IconPainter & draw_icon, const std::string & title, const std::string & detail, const char * right, bool boxed, bool active, bool enabled)
{
    const float s = s_Scale;
    ImDrawList * dl = ImGui::GetWindowDrawList();
    const float w = std::max(1.0f,ImGui::GetContentRegionAvail().x);
    const float pad_x = (boxed? 12.0f : 8.0f) * s, pad_y = (Touch()? 9.0f : 6.0f) * s, icon_w = 24.0f * s;
    ImFont * tf = Font(detail.empty()? FontRegular : FontBold), * df = Font(FontSmall);
    const float tfs = tf->LegacySize, dfs = df->LegacySize;
    const float tx = pad_x + icon_w + 10.0f * s;
    float rw = 0.0f;
    if(right != nullptr && right[0] != 0) rw = df->CalcTextSizeA(dfs,FLT_MAX,0.0f,right).x + 10.0f * s;
    const float room = std::max(20.0f * s,w - tx - pad_x - rw);
    // at most two lines of what it does
    float dh = detail.empty()? 0.0f : std::min(df->CalcTextSizeA(dfs,FLT_MAX,room,detail.c_str()).y,2.0f * dfs + 1.0f);
    const float text_h = tfs + (dh > 0.0f? 3.0f * s + dh : 0.0f);
    const float h = std::max(text_h,(boxed? 26.0f : 20.0f) * s) + 2.0f * pad_y;
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    if(!enabled) ImGui::BeginDisabled();
    const bool clicked = ImGui::InvisibleButton("##action",ImVec2(w,h));
    const bool hovered = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
    if(!enabled) ImGui::EndDisabled();
    const ImGuiID aid = ImGui::GetItemID();
    const float ah = Anim(aid,hovered && enabled? 1.0f : 0.0f), on = Anim(aid + 1,active? 1.0f : 0.0f);
    const ImVec2 q(p.x + w,p.y + h);
    const float round = (boxed? 8.0f : 6.0f) * s;
    ImVec4 hov = held? s_Palette.surface_pushed : s_Palette.surface_hover;
    ImVec4 bg = Mix(Mix(ImVec4(hov.x,hov.y,hov.z,0.0f),hov,ah),s_Palette.accent_soft,on);
    if(bg.w > 0.0f) dl->AddRectFilled(p,q,Col(bg),round);
    if(boxed) dl->AddRect(p,q,Col(Mix(s_Palette.border,s_Palette.accent,std::max(ah,on))),round);
    draw_icon(dl,ImVec2(p.x + pad_x + icon_w * 0.5f,p.y + h * 0.5f),ImVec2(20.0f * s,20.0f * s));
    const float y = p.y + (h - text_h) * 0.5f;
    dl->PushClipRect(ImVec2(p.x + tx,p.y),ImVec2(p.x + tx + room,q.y),true);
    dl->AddText(tf,tfs,ImVec2(p.x + tx,y),Col(!enabled? s_Palette.text_disabled : (active? s_Palette.accent : s_Palette.text)),title.c_str());
    if(dh > 0.0f)
    {
        const ImVec2 dp(p.x + tx,y + tfs + 3.0f * s);
        dl->PushClipRect(dp,ImVec2(dp.x + room,dp.y + dh),true);
        dl->AddText(df,dfs,dp,Col(enabled? s_Palette.text_secondary : s_Palette.text_disabled),detail.c_str(),nullptr,room);
        dl->PopClipRect();
    }
    dl->PopClipRect();
    if(rw > 0.0f) dl->AddText(df,dfs,ImVec2(q.x - pad_x - rw + 10.0f * s,p.y + (h - dfs) * 0.5f),Col(s_Palette.text_secondary),right);
    if(hovered && enabled) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::PopID();
    return clicked && enabled;
}

static bool RibbonButtonImpl(const char * id, const IconPainter & draw_icon, const char * label_en, bool active, const char * tooltip_en, bool enabled)
{
    // the words in the language of the interface; the id stays the English label
    std::string lab = fhi18n::Text(label_en), tip = tooltip_en != nullptr? std::string(fhi18n::Tr(tooltip_en)) : std::string();
    const char * label = lab.c_str();
    const char * tooltip = tooltip_en != nullptr? tip.c_str() : nullptr;
    float s = s_Scale;
    if(RibbonInPageNow())
    {
        const bool r = PaintActionRow(id,draw_icon,lab,FirstSentence(tip),nullptr,false,active,enabled);
        s_PageClicked = s_PageClicked || r;
        return r;
    }
    ImGui::PushFont(Font(FontSmall));
    ImVec2 ls = ImGui::CalcTextSize(label);
    ImGui::PopFont();
    // small: the icon only, the label in the tooltip
    // (in the ribbon only: in panels and in the "More" menu the buttons keep their names, which a finger can not hover)
    bool small = s_Compact && s_RibbonArea && !(s_Layout.active && s_Layout.place == RibbonInMenu);
    ImVec2 size = small? ImVec2(34.0f * s,32.0f * s) : ImVec2(std::max(56.0f * s,ls.x + 16.0f * s),52.0f * s);
    std::string small_tip;
    if(small)
    {
        small_tip = lab + (tooltip != nullptr && tooltip[0] != 0? std::string("\n") + tooltip : std::string());
        tooltip = small_tip.c_str();
    }
    if(s_Layout.active && !s_Layout.hidden)
    {
        int gi = s_Layout.index, bi = s_Layout.button++;
        if(s_Layout.place == RibbonInRibbon && s_Layout.first_hidden >= 0)
        {
            // no button under the "More" button: past the room next to it, it goes to the menu
            float room = ImGui::GetWindowPos().x + 12.0f * s + s_Layout.width - RibbonMoreWidth() - RibbonGroupGap() * s;
            if(ImGui::GetCursorScreenPos().x + size.x > room)
            {
                s_Layout.skipped.insert({gi,bi});
                s_Layout.skipped_w += size.x + 2.0f * s;
                return false;
            }
        }
        if(s_Layout.place == RibbonInMenu)
        {
            bool partly = s_Layout.first_hidden < 0 || gi < s_Layout.first_hidden;
            if(partly && s_Layout.to_menu.count({gi,bi}) == 0) return false;
            // the menu is at most as wide as the window: the buttons go on to the next line
            float right = ImGui::GetWindowPos().x + s_Layout.width;
            if(ImGui::GetCursorScreenPos().x + size.x > right && ImGui::GetCursorPosX() > ImGui::GetStyle().WindowPadding.x + 1.0f) ImGui::NewLine();
        }
    }
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    if(!enabled)
    {
        ImGui::BeginDisabled();
    }
    bool clicked = ImGui::InvisibleButton("##rb",size);
    bool hovered = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();
    if(!enabled)
    {
        ImGui::EndDisabled();
    }
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImGuiID aid = ImGui::GetItemID();
    float h = Anim(aid,hovered && enabled? 1.0f : 0.0f), on = Anim(aid + 1,active? 1.0f : 0.0f);
    if(h > 0.0f || on > 0.0f)
    {
        ImVec4 hov = held? s_Palette.surface_pushed : s_Palette.surface_hover;
        ImVec4 bg = Mix(ImVec4(hov.x,hov.y,hov.z,0.0f),hov,h);
        bg = Mix(bg,held? Mix(s_Palette.accent_soft,s_Palette.accent,0.12f) : s_Palette.accent_soft,on);
        dl->AddRectFilled(pos,ImVec2(pos.x + size.x,pos.y + size.y),Col(bg),6.0f * s);
    }
    // pressed: the icon and the label move down a little, as a pushed key
    if(held && enabled) pos.y += 1.0f * s;
    if(small)
    {
        draw_icon(dl,ImVec2(pos.x + size.x * 0.5f,pos.y + size.y * 0.5f),ImVec2(18.0f * s,18.0f * s));
    }else
    {
        ImVec2 icon_c(pos.x + size.x * 0.5f,pos.y + 18.0f * s);
        draw_icon(dl,icon_c,ImVec2(24.0f * s,24.0f * s));
        ImGui::PushFont(Font(FontSmall));
        ImVec4 tc = !enabled? s_Palette.text_disabled : (active? s_Palette.accent : s_Palette.text);
        dl->AddText(ImVec2(pos.x + (size.x - ls.x) * 0.5f,pos.y + size.y - ls.y - 5.0f * s),Col(tc),label);
        ImGui::PopFont();
    }
    if(tooltip != nullptr && hovered)
    {
        Tooltip(tooltip);
    }
    ImGui::PopID();
    ImGui::SameLine(0.0f,2.0f * s);
    return clicked && enabled;
}

// an icon of the font in the middle of a box: the large one in the ribbon, smaller in a small ribbon and in rows
static IconPainter FontIcon(const char * icon, bool active, bool enabled)
{
    return [icon, active, enabled](ImDrawList * dl, const ImVec2 & c, const ImVec2 & box)
    {
        const ImVec4 col = !enabled? s_Palette.text_disabled : (active? s_Palette.accent : s_Palette.text);
        DrawIcon(dl,c,Font(FontIconLarge)->LegacySize * std::min(1.0f,box.y / (24.0f * s_Scale)),Col(col),icon);
    };
}

static IconPainter ImageIcon(ImTextureID img)
{
    return [img](ImDrawList * dl, const ImVec2 & c, const ImVec2 & sz)
    {
        const float h = sz.y * 1.2f;
        DrawImage(dl,img,ImVec2(c.x - h * 0.5f,c.y - h * 0.5f),ImVec2(h,h));
    };
}

bool RibbonButton(const char * icon, const char * label, bool active, const char * tooltip, bool enabled)
{
    return RibbonButtonImpl(label,FontIcon(icon,active,enabled),label,active,tooltip,enabled);
}

bool RibbonImageButton(ImTextureID img, const char * label, bool active, const char * tooltip)
{
    return RibbonButtonImpl(label,ImageIcon(img),label,active,tooltip,true);
}

bool ActionRow(const char * icon, const char * title, const char * detail, const char * right, bool boxed, ImTextureID image, bool active, bool enabled)
{
    return PaintActionRow(title,image != 0? ImageIcon(image) : FontIcon(icon,active,enabled),fhi18n::Text(title),detail != nullptr? fhi18n::Text(detail) : std::string(),right,boxed,active,enabled);
}

bool IconButton(const char * icon, const char * tooltip, bool active, float size)
{
    float s = s_Scale;
    float sz = size > 0.0f? size : ImGui::GetFrameHeight();
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushID(icon);
    ImGui::PushID(tooltip != nullptr? tooltip : "");
    bool clicked = ImGui::InvisibleButton("##ib",ImVec2(sz,sz));
    bool hovered = ImGui::IsItemHovered();
    bool held = ImGui::IsItemActive();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImGuiID aid = ImGui::GetItemID();
    float h = Anim(aid,hovered? 1.0f : 0.0f), on = Anim(aid + 1,active? 1.0f : 0.0f);
    if(h > 0.0f || on > 0.0f)
    {
        ImVec4 hov = held? s_Palette.surface_pushed : s_Palette.surface_hover;
        ImVec4 bg = Mix(ImVec4(hov.x,hov.y,hov.z,0.0f),hov,h);
        bg = Mix(bg,s_Palette.accent_soft,on);
        dl->AddRectFilled(pos,ImVec2(pos.x + sz,pos.y + sz),Col(bg),6.0f * s);
    }
    ImFont * f = ImGui::GetFont();
    ImVec2 is = ImGui::CalcTextSize(icon);
    ImVec4 col = Mix(Mix(s_Palette.text_secondary,s_Palette.text,h),s_Palette.accent,on);
    dl->AddText(f,ImGui::GetFontSize(),ImVec2(pos.x + (sz - is.x) * 0.5f,pos.y + (sz - is.y) * 0.5f),Col(col),icon);
    if(tooltip != nullptr && hovered)
    {
        Tooltip(tooltip);
    }
    ImGui::PopID();
    ImGui::PopID();
    return clicked;
}

bool PrimaryButton(const char * label, const ImVec2 & size)
{
    ImGui::PushStyleColor(ImGuiCol_Button,s_Palette.accent);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,s_Palette.accent_hover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,s_Palette.accent_pressed);
    ImGui::PushStyleColor(ImGuiCol_Text,s_Palette.on_accent);
    ImGui::PushFont(Font(FontBold));
    bool r = ImGui::Button(fhi18n::Label(label).c_str(),size);
    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    return r;
}

bool SecondaryButton(const char * label, const ImVec2 & size)
{
    return ImGui::Button(fhi18n::Label(label).c_str(),size);
}

void SectionHeader(const char * text)
{
    // the title of a part of a panel or form: bold, with a hairline to the right edge (the labels of the fields are not
    //bold, so a title reads as the start of a part)
    ImGui::Dummy(ImVec2(0.0f,8.0f * s_Scale));
    ImGui::PushFont(Font(FontBold));
    std::string t = fhi18n::Text(text);
    ImGui::TextUnformatted(t.c_str());
    ImGui::PopFont();
    ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    float right = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    float y = std::floor((a.y + b.y) * 0.5f) + 0.5f;
    if(right > b.x + 16.0f * s_Scale)
    {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(b.x + 10.0f * s_Scale,y),ImVec2(right,y),Col(s_Palette.border),1.0f);
    }
    ImGui::Dummy(ImVec2(0.0f,1.0f * s_Scale));
}

struct SectionFrame { float x, y0, indent; int level; };
static std::vector<SectionFrame> s_Sections;

bool SectionRow(const char * id, const char * icon, const char * title, const char * note, bool open, const char * tip, int level)
{
    float s = s_Scale;
    ImDrawList * dl = ImGui::GetWindowDrawList();
    float w = std::max(1.0f,ImGui::GetContentRegionAvail().x);
    float sp = ImGui::GetStyle().ItemSpacing.y;
    // (compact rows; fingers get the room of the former ones)
    if(level == 0 && Touch()) ImGui::Dummy(ImVec2(0.0f,2.0f * s));
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float h = level == 0? ImGui::GetFrameHeight() + (Touch()? 8.0f : 3.0f) * s : ImGui::GetFrameHeight();
    // the line above: half way between this row and the item before it, so rows next to each other share one line
    if(level == 0) dl->AddLine(ImVec2(pos.x,pos.y - sp * 0.5f),ImVec2(pos.x + w,pos.y - sp * 0.5f),Col(s_Palette.border),1.0f);
    ImGui::PushID(id);
    bool clicked = ImGui::InvisibleButton("##section",ImVec2(w,h));
    bool hovered = ImGui::IsItemHovered();
    ImGuiID aid = ImGui::GetItemID();
    ImGui::PopID();
    if(tip != nullptr && tip[0] != 0) Tooltip(tip);
    if(clicked) open = !open;
    float a = Anim(aid,hovered? 1.0f : 0.0f);
    if(a > 0.0f)
    {
        ImVec4 hov = s_Palette.surface_hover;
        dl->AddRectFilled(ImVec2(pos.x - 4.0f * s,pos.y + 1.0f * s),ImVec2(pos.x + w + 4.0f * s,pos.y + h - 1.0f * s),Col(ImVec4(hov.x,hov.y,hov.z,hov.w * a)),6.0f * s);
    }
    ImFont * f = Font(level == 0? FontBold : FontRegular);
    float fs = f->LegacySize;
    float cy = pos.y + h * 0.5f;
    float x = pos.x + 2.0f * s;
    std::string t = fhi18n::Text(title);
    if(icon != nullptr && icon[0] != 0)
    {
        ImVec2 is = f->CalcTextSizeA(fs,FLT_MAX,0.0f,icon);
        dl->AddText(f,fs,ImVec2(x,cy - is.y * 0.5f),Col(s_Palette.text_secondary),icon);
        x += is.x + 10.0f * s;
    }
    // the chevron at the right, the note before it
    const char * chev = open? ICON_LC_CHEVRON_UP : ICON_LC_CHEVRON_DOWN;
    ImFont * rf = Font(FontRegular);
    float rfs = rf->LegacySize;
    ImVec2 cs = rf->CalcTextSizeA(rfs,FLT_MAX,0.0f,chev);
    float right = pos.x + w - 4.0f * s;
    dl->AddText(rf,rfs,ImVec2(right - cs.x,cy - cs.y * 0.5f),Col(s_Palette.text_secondary),chev);
    right -= cs.x + 10.0f * s;
    if(note != nullptr && note[0] != 0)
    {
        ImFont * sf = Font(FontSmall);
        float sfs = sf->LegacySize;
        std::string n = fhi18n::Text(note);
        ImVec2 ns = sf->CalcTextSizeA(sfs,FLT_MAX,0.0f,n.c_str());
        // a pill of the soft accent
        ImVec2 b0(right - ns.x - 12.0f * s,cy - ns.y * 0.5f - 3.0f * s), b1(right,cy + ns.y * 0.5f + 3.0f * s);
        dl->AddRectFilled(b0,b1,Col(s_Palette.accent_soft),(b1.y - b0.y) * 0.5f);
        dl->AddText(sf,sfs,ImVec2(b0.x + 6.0f * s,cy - ns.y * 0.5f),Col(s_Palette.accent),n.c_str());
        right = b0.x - 8.0f * s;
    }
    // the title, cut to the room before the note
    ImVec2 ts = f->CalcTextSizeA(fs,FLT_MAX,0.0f,t.c_str());
    ImVec4 tc = level == 0? s_Palette.text : s_Palette.text_secondary;
    ImVec4 clip(x,pos.y,std::max(x,right),pos.y + h);
    dl->AddText(f,fs,ImVec2(x,cy - ts.y * 0.5f),Col(tc),t.c_str(),nullptr,0.0f,&clip);
    return clicked;
}

bool BeginSection(const char * id, const char * icon, const char * title, const char * note, bool default_open, const char * tip, int level, bool force_open)
{
    float s = s_Scale;
    ImGuiStorage * st = ImGui::GetStateStorage();
    ImGuiID sid = ImGui::GetID(id);
    int kept = st->GetInt(sid,-1);
    bool open = force_open || (kept < 0? default_open : kept == 1);
    const float x = ImGui::GetCursorScreenPos().x;
    if(SectionRow(id,icon,title,note,open,tip,level))
    {
        open = !open;
        st->SetInt(sid,open? 1 : 0);
        if(force_open) open = true;
    }
    if(!open) return false;
    float indent = (level == 0? 14.0f : 12.0f) * s;
    s_Sections.push_back({x + 3.0f * s,ImGui::GetCursorScreenPos().y,indent,level});
    ImGui::Indent(indent);
    return true;
}

void EndSection()
{
    if(s_Sections.empty()) return;
    SectionFrame fr = s_Sections.back();
    s_Sections.pop_back();
    float s = s_Scale;
    float y1 = ImGui::GetCursorScreenPos().y - ImGui::GetStyle().ItemSpacing.y;
    if(y1 > fr.y0)
    {
        // the line at the left of the open contents
        ImGui::GetWindowDrawList()->AddLine(ImVec2(fr.x,fr.y0),ImVec2(fr.x,y1),Col(fr.level == 0? s_Palette.accent_soft : s_Palette.border),2.0f * s);
    }
    ImGui::Unindent(fr.indent);
    ImGui::Dummy(ImVec2(0.0f,(fr.level == 0? 6.0f : 2.0f) * s));
}

void SectionListEnd()
{
    float sp = ImGui::GetStyle().ItemSpacing.y;
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(pos.x,pos.y - sp * 0.5f),ImVec2(pos.x + w,pos.y - sp * 0.5f),Col(s_Palette.border),1.0f);
    ImGui::Dummy(ImVec2(0.0f,4.0f * s_Scale));
}

void TextSecondary(const char * fmt, ...)
{
    ImGui::PushStyleColor(ImGuiCol_Text,s_Palette.text_secondary);
    va_list args;
    va_start(args,fmt);
    ImGui::TextWrappedV(fhi18n::Tr(fmt),args);
    va_end(args);
    ImGui::PopStyleColor();
}

void Badge(const char * text, const ImVec4 & color)
{
    ImGui::PushFont(Font(FontSmall));
    ImVec2 ts = ImGui::CalcTextSize(text);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float pad = 6.0f * s_Scale;
    ImVec2 size(ts.x + pad * 2.0f,ts.y + 2.0f * s_Scale);
    ImDrawList * dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(pos,ImVec2(pos.x + size.x,pos.y + size.y),Col(ImVec4(color.x,color.y,color.z,0.15f)),size.y * 0.5f);
    dl->AddText(ImVec2(pos.x + pad,pos.y + 1.0f * s_Scale),Col(color),text);
    ImGui::Dummy(size);
    ImGui::PopFont();
}

static int SearchCallback(ImGuiInputTextCallbackData * data)
{
    if(data->EventFlag == ImGuiInputTextFlags_CallbackResize)
    {
        std::string * str = (std::string *)data->UserData;
        str->resize(data->BufTextLen);
        data->Buf = (char *)str->c_str();
    }
    return 0;
}

bool SearchField(const char * id, std::string & value, const char * hint, float width)
{
    float s = s_Scale;
    if(width != 0.0f)
    {
        ImGui::SetNextItemWidth(width);
    }
    ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,ImVec2(30.0f * s,ImGui::GetStyle().FramePadding.y));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding,ImGui::GetFrameHeight() * 0.5f);
    bool changed = ImGui::InputTextWithHint(id,hint,(char *)value.c_str(),value.capacity() + 1,ImGuiInputTextFlags_CallbackResize,SearchCallback,&value);
    ImGui::PopStyleVar(2);
    ImGui::GetWindowDrawList()->AddText(ImVec2(pos.x + 10.0f * s,pos.y + ImGui::GetStyle().FramePadding.y),Col(s_Palette.text_disabled),ICON_LC_SEARCH);
    return changed;
}

float TooltipWidth()
{
    float pad = 10.0f * s_Scale;
    return std::max(80.0f * s_Scale,std::min(ImGui::GetFontSize() * 26.0f,ImGui::GetIO().DisplaySize.x - 2.0f * pad - 24.0f * s_Scale));
}

void ShowTooltip(const std::string & text)
{
    if(text.empty()) return;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(10.0f * s_Scale,7.0f * s_Scale));
    ImGui::BeginTooltip();
    ImGui::PushTextWrapPos(TooltipWidth());
    std::string t = fhi18n::Tr(text.c_str());
    size_t nl = t.find('\n');
    // a short first line (the name of a button) is the title, in bold
    if(nl != std::string::npos && nl > 0 && nl < 40)
    {
        ImGui::PushFont(Font(FontBold));
        ImGui::TextUnformatted(t.substr(0,nl).c_str());
        ImGui::PopFont();
        ImGui::TextUnformatted(t.substr(nl + 1).c_str());
    }else
    {
        ImGui::TextUnformatted(t.c_str());
    }
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
    ImGui::PopStyleVar();
}

void Tooltip(const char * text)
{
    if(ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_AllowWhenDisabled) && text != nullptr && text[0] != 0)
    {
        ShowTooltip(text);
    }
}

bool ListRow(const char * icon, const char * title, const char * right, bool selected)
{
    float s = s_Scale;
    ImGui::PushID(title);
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight() + 2.0f * s;
    float w = ImGui::GetContentRegionAvail().x;
    bool clicked = ImGui::InvisibleButton("##row",ImVec2(std::max(1.0f,w),h));
    bool hovered = ImGui::IsItemHovered();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImGuiID aid = ImGui::GetItemID();
    float ah = Anim(aid,hovered? 1.0f : 0.0f), on = Anim(aid + 1,selected? 1.0f : 0.0f);
    if(ah > 0.0f || on > 0.0f)
    {
        ImVec4 hov = ImGui::IsItemActive()? s_Palette.surface_pushed : s_Palette.surface_hover;
        ImVec4 bg = Mix(ImVec4(hov.x,hov.y,hov.z,0.0f),hov,ah);
        bg = Mix(bg,s_Palette.accent_soft,on);
        dl->AddRectFilled(pos,ImVec2(pos.x + w,pos.y + h),Col(bg),6.0f * s);
    }
    float x = pos.x + 8.0f * s;
    float ty = pos.y + (h - ImGui::GetFontSize()) * 0.5f;
    if(icon != nullptr && icon[0] != 0)
    {
        dl->AddText(ImVec2(x,ty),Col(selected? s_Palette.accent : s_Palette.text_secondary),icon);
        x += ImGui::GetFontSize() * 1.6f;
    }
    float right_w = 0.0f;
    if(right != nullptr && right[0] != 0)
    {
        ImGui::PushFont(Font(FontSmall));
        ImVec2 rs = ImGui::CalcTextSize(right);
        right_w = rs.x + 12.0f * s;
        dl->AddText(ImVec2(pos.x + w - rs.x - 8.0f * s,pos.y + (h - rs.y) * 0.5f),Col(s_Palette.text_disabled),right);
        ImGui::PopFont();
    }
    dl->PushClipRect(ImVec2(x,pos.y),ImVec2(pos.x + w - right_w,pos.y + h),true);
    dl->AddText(ImVec2(x,ty),Col(selected? s_Palette.accent : s_Palette.text),title);
    dl->PopClipRect();
    ImGui::PopID();
    return clicked;
}

void BeginCard(const char * id, const ImVec2 & size)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg,s_Palette.surface);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding,8.0f * s_Scale);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12.0f * s_Scale,10.0f * s_Scale));
    ImGui::BeginChild(id,size,ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding);
}

void EndCard()
{
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void Spinner(float radius)
{
    ImVec2 pos = ImGui::GetCursorScreenPos();
    float t = (float)ImGui::GetTime();
    ImDrawList * dl = ImGui::GetWindowDrawList();
    ImVec2 c(pos.x + radius,pos.y + radius);
    int n = 24;
    float start = t * 6.0f;
    dl->PathClear();
    for(int i = 0; i < n; i++)
    {
        float a = start + (float)i / (float)n * 4.5f;
        dl->PathLineTo(ImVec2(c.x + std::cos(a) * radius,c.y + std::sin(a) * radius));
    }
    dl->PathStroke(Col(s_Palette.accent),0,2.0f * s_Scale);
    ImGui::Dummy(ImVec2(radius * 2.0f,radius * 2.0f));
}

}

#endif
