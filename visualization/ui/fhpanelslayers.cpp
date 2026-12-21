// The panels of the interface: the layers and their style, and the attribute table (see fhpanelsshared.h).
#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "fhpanelsshared.h"
#include "../layers/geo/mapvectorlayer.h"
#include "../layers/geo/mappmtileslayer.h"
#include "../layers/geo/fhimagelayer.h"
#include "../fhframepacing.h"
#include "misc/cpp/imgui_stdlib.h"

// --- layers -------------------------------------------------------------------------------------------------------------

// a color gradient drawn between two corners, on a checkerboard so that transparent colors show
static void FHGradientPreview(const ColorGradient & g, ImVec2 a, ImVec2 b)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    ColorGradient gc = g;
    ImDrawList * pd = ImGui::GetWindowDrawList();
    float ch = std::max(4.0f,(b.y - a.y) * 0.5f);
    int cols = (int)(std::ceil((b.x - a.x) / ch));
    int rows = (int)(std::ceil((b.y - a.y) / ch));
    ImU32 c0 = IM_COL32(215,215,215,255), c1 = IM_COL32(250,250,250,255);
    for(int r = 0; r < rows; r++)
    {
        for(int k = 0; k < cols; k++)
        {
            float x0 = a.x + k * ch, y0 = a.y + r * ch;
            float x1 = std::min(b.x,x0 + ch), y1 = std::min(b.y,y0 + ch);
            pd->AddRectFilled(ImVec2(x0,y0),ImVec2(x1,y1),((r + k) & 1)? c0 : c1);
        }
    }
    int n = 32;
    for(int k = 0; k < n; k++)
    {
        ColorF cf = gc.ColorAt((k + 0.5f)/n);
        float x0 = a.x + (b.x - a.x) * k/n, x1 = a.x + (b.x - a.x) * (k + 1)/n;
        pd->AddRectFilled(ImVec2(x0,a.y),ImVec2(x1 + 0.5f,b.y),ImGui::ColorConvertFloat4ToU32(ImVec4(cf.r,cf.g,cf.b,cf.a)));
    }
    pd->AddRect(a,b,ImGui::ColorConvertFloat4ToU32(c.border),2.0f * s);
}

// the gradient of a layer as a bar; a click opens the list of gradients with their colors. The preset chosen, or null.
// (the same picker for rasters, vector colors by an attribute and vector tiles)
static const FHGradientPreset * FHGradientPicker(const char * id, const ColorGradient & current, float width)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    const FHGradientPreset * picked = nullptr;
    ImGui::PushID(id);
    ImVec2 pa = ImGui::GetCursorScreenPos();
    float h = ImGui::GetFrameHeight();
    if(ImGui::InvisibleButton("##grad",ImVec2(width,h)))
    {
        ImGui::OpenPopup("##gradpick");
    }
    bool hov = ImGui::IsItemHovered();
    FHGradientPreview(current,pa,ImVec2(pa.x + width,pa.y + h));
    if(hov)
    {
        ImGui::GetWindowDrawList()->AddRect(pa,ImVec2(pa.x + width,pa.y + h),ImGui::ColorConvertFloat4ToU32(c.accent),2.0f * s,0,1.5f * s);
        FHUI::Tooltip("The colors: click for the list of gradients");
    }
    FHUI::CapNextWindow();
    if(ImGui::BeginPopup("##gradpick"))
    {
        const std::vector<FHGradientPreset> & grads = FHGradients();
        for(size_t gi = 0; gi < grads.size(); gi++)
        {
            const FHGradientPreset & g = grads[gi];
            ImGui::PushID((int)(gi));
            ColorGradient cg = FHGradientOf(g);
            ImVec2 q = ImGui::GetCursorScreenPos();
            if(ImGui::Selectable("##g",false,0,ImVec2(260.0f * s,ImGui::GetFrameHeight())))
            {
                picked = &g;
            }
            FHGradientPreview(cg,ImVec2(q.x,q.y + 3.0f * s),ImVec2(q.x + 120.0f * s,q.y + ImGui::GetFrameHeight() - 3.0f * s));
            ImGui::GetWindowDrawList()->AddText(ImVec2(q.x + 130.0f * s,q.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) * 0.5f),ImGui::ColorConvertFloat4ToU32(c.text),(g.name + (g.unit.empty()? std::string() : "  (" + g.unit + ")")).c_str());
            ImGui::PopID();
        }
        //the colors of the layer as a scale of its own (added to this list, kept in the file of the scales)
        ImGui::Separator();
        static std::string new_name;
        ImGui::SetNextItemWidth(170.0f * s);
        ImGui::InputTextWithHint("##newscale","a name for these colors",&new_name);
        ImGui::SameLine();
        ImGui::BeginDisabled(new_name.empty());
        if(ImGui::Button("Save as a scale"))
        {
            FHSetGradient(FHGradientFrom(new_name,current));
            new_name.clear();
        }
        ImGui::EndDisabled();
        FHUI::TextSecondary("Edit the scales in Settings > General > Color scales");
        ImGui::EndPopup();
    }
    ImGui::PopID();
    return picked;
}

// the range of the values of a layer: its data in memory, the statistics of its file, or false
static bool FHLayerDataRange(const std::shared_ptr<UILayer> & l, double & mn, double & mx)
{
    if(!l) return false;
    std::shared_ptr<DataItem> di = GetDataCatalog().Find(l->GetName());
    GeoMapf * dm = di? di->As<GeoMapf>() : nullptr;
    if(dm == nullptr)
    {
        if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get()))
        {
            if(rl->m_RasterDataProvider && rl->m_RasterDataProvider->IsMemoryMap()) dm = rl->m_RasterDataProvider->GetMemoryMap(0);
            else if(rl->m_RasterDataProvider)
            {
                RasterBandStats bs = rl->m_RasterDataProvider->GetBandStats(0);
                if(std::isfinite(bs.min) && std::isfinite(bs.max) && bs.max > bs.min)
                {
                    mn = bs.min;
                    mx = bs.max;
                    return true;
                }
            }
        }
    }
    if(dm == nullptr) return false;
    double a0 = 1e300, a1 = -1e300;
    FOR_ROW_COL_MV(dm)
    {
        double v = dm->data[r][c];
        if(std::isfinite(v))
        {
            a0 = std::min(a0,v);
            a1 = std::max(a1,v);
        }
    }
    if(!(a1 >= a0)) return false;
    mn = a0;
    mx = a1 > a0? a1 : a0 + 1.0;
    return true;
}

// the bands of an image layer that are still in the data catalog (the data it was made of), in their order
static std::vector<GeoMapf *> FHImageSources(FHImageLayer * im)
{
    std::vector<GeoMapf *> r;
    if(im == nullptr) return r;
    for(const GeoMapf * src : im->Sources())
    {
        GeoMapf * found = nullptr;
        for(const auto & it : GetDataCatalog().Items())
        {
            if(it && it->As<GeoMapf>() == src) { found = it->As<GeoMapf>(); break; }
        }
        if(found == nullptr) return std::vector<GeoMapf *>();
        r.push_back(found);
    }
    return r;
}

// the colors of an image: how its values are stretched to colors, and brightness, contrast, gamma, saturation
void FHShell::DrawImageAdjust(const std::shared_ptr<UILayer> & l, FHImageLayer * im)
{
    if(!l || im == nullptr) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float full_w = ImGui::GetContentRegionAvail().x - 8.0f * s;
    FHImageLayer::Adjust a = im->m_Adjust;
    bool fixed = im->HasFixedRange();
    const char * stretches[] = {fixed? "Stretch: as opened (the range of the file)" : "Stretch: as opened (2 to 98 %)","Stretch: 2 to 98 %","Stretch: minimum to maximum","Stretch: 0 to 255"};
    ImGui::SetNextItemWidth(full_w);
    ImGui::Combo("##imgstretch",&a.stretch,stretches,4);
    FHUI::Tooltip("Which values of the bands become the darkest and the brightest color: the range of the file (0 to 255 for images of bytes), the 2nd to 98th percentile of every band (16 bit images, satellite images), the whole range, or 0 to 255");
    float hw = (full_w - 6.0f * s) * 0.5f;
    ImGui::SetNextItemWidth(hw);
    ImGui::SliderFloat("##imgbright",&a.brightness,-1.0f,1.0f,"Brightness %.2f");
    bool active = ImGui::IsItemActive();
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) a.brightness = 0.0f;
    ImGui::SameLine(0,6.0f * s);
    ImGui::SetNextItemWidth(hw);
    ImGui::SliderFloat("##imgcontrast",&a.contrast,0.0f,3.0f,"Contrast %.2f");
    active |= ImGui::IsItemActive();
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) a.contrast = 1.0f;
    ImGui::SetNextItemWidth(hw);
    ImGui::SliderFloat("##imggamma",&a.gamma,0.2f,5.0f,"Gamma %.2f",ImGuiSliderFlags_Logarithmic);
    active |= ImGui::IsItemActive();
    if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) a.gamma = 1.0f;
    FHUI::Tooltip("Above 1: the dark parts lighter; below 1: darker (double click: 1)");
    if(im->Sources().size() >= 3)
    {
        ImGui::SameLine(0,6.0f * s);
        ImGui::SetNextItemWidth(hw);
        ImGui::SliderFloat("##imgsat",&a.saturation,0.0f,2.0f,"Saturation %.2f");
        active |= ImGui::IsItemActive();
        if(ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) a.saturation = 1.0f;
        FHUI::Tooltip("0: grey; above 1: stronger colors (double click: 1)");
    }
    bool is_default = a == FHImageLayer::Adjust();
    if(!is_default)
    {
        if(ImGui::SmallButton(ICON_LC_ROTATE_CCW " Reset the colors")) a = FHImageLayer::Adjust();
        ImGui::SameLine();
    }
    ImGui::TextColored(c.text_disabled,"(the file is not changed)");
    if(a != im->m_Adjust)
    {
        // a large image is made again when the slider is let go
        std::vector<GeoMapf *> bands = FHImageSources(im);
        size_t px = bands.empty()? 0 : (size_t)(bands[0]->nrRows()) * bands[0]->nrCols();
        if(bands.empty())
        {
            im->m_Adjust = a;
            Message("Image","The bands of this image are no longer in the data: its colors can not be made again",2);
        }else if(!active || px < 4000000)
        {
            im->m_Adjust = a;
            im->Update(bands);
            std::string line = "// colors of the image " + l->GetName() + ": stretch " + std::to_string(a.stretch) + ", brightness " + std::to_string(a.brightness) +
                               ", contrast " + std::to_string(a.contrast) + ", gamma " + std::to_string(a.gamma) + ", saturation " + std::to_string(a.saturation);
            if(!active) GetCommandLog().Add("ui",line,1);
        }
    }
}

// the style of a layer, under the layer in the list: opacity, colors and range, drawing, hillshade, histogram and color
// stops (closed sections), vector colors and 3D. full: the sections start open
void FHShell::DrawLayerStyle(const std::shared_ptr<UILayer> & l, bool full)
{
    if(!l || l->GetStyleRP() == nullptr)
    {
        return;
    }
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::string name = l->GetName();
    float full_w = ImGui::GetContentRegionAvail().x - 8.0f * s;
    MapLayerStyle * st = l->GetStyleRP();
    // the history of commands gets the change when it is finished, see TrackStyles
    float op = (float)(1.0 - st->m_transparency);
    ImGui::SetNextItemWidth(full_w);
    if(ImGui::SliderFloat("##op",&op,0.0f,1.0f,"Opacity  %.2f"))
    {
        st->m_transparency = 1.0 - op;
    }
    //an image in its own colors: how they are made
    if(FHImageLayer * im = dynamic_cast<FHImageLayer *>(l.get()))
    {
        DrawImageAdjust(l,im);
        return;
    }
    std::string tn = l->GetTypeName();
    bool raster_like = !st->m_IsRGB && tn != "webrasterlayer" && tn.find("vector") == std::string::npos && tn.find("shape") == std::string::npos &&
                       dynamic_cast<MapRasterLayer *>(l.get()) != nullptr;
    //cloud optimized geotiffs (read tile by tile): colors as rasters, and the band that is shown
    FFUIWindow::CogLayer cogl;
    bool is_cog = m_Window->GetCogLayer(name,cogl);
    if(is_cog)
    {
        raster_like = true;
        if(cogl.bands > 1)
        {
            auto band_name = [&](int b){ return b < (int)(cogl.labels.size()) && !cogl.labels[b].empty()? cogl.labels[b] : "Band " + std::to_string(b + 1); };
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(c.text_secondary,"Band");
            ImGui::SameLine();
            float bw = ImGui::GetFrameHeight();
            ImGui::SetNextItemWidth(std::max(60.0f * s,full_w - ImGui::CalcTextSize("Band").x - 2.0f * bw - 3.0f * ImGui::GetStyle().ItemSpacing.x));
            std::string cur = std::to_string(cogl.band + 1) + " / " + std::to_string(cogl.bands) + "  " + band_name(cogl.band);
            if(ImGui::BeginCombo("##cogband",cur.c_str()))
            {
                for(int b = 0; b < cogl.bands; b++)
                {
                    std::string bn = std::to_string(b + 1) + "  " + band_name(b);
                    if(ImGui::Selectable(bn.c_str(),b == cogl.band))
                    {
                        m_Window->Command("MapLayerBand(" + ScriptQuote(name) + ", " + std::to_string(b + 1) + ")");
                    }
                }
                ImGui::EndCombo();
            }
            //step through the bands (months, epochs, scenarios)
            ImGui::SameLine();
            ImGui::BeginDisabled(cogl.band <= 0);
            if(FHUI::IconButton(ICON_LC_CHEVRON_LEFT,"The band before",false,bw))
            {
                m_Window->Command("MapLayerBand(" + ScriptQuote(name) + ", " + std::to_string(cogl.band) + ")");
            }
            ImGui::EndDisabled();
            ImGui::SameLine();
            ImGui::BeginDisabled(cogl.band + 1 >= cogl.bands);
            if(FHUI::IconButton(ICON_LC_CHEVRON_RIGHT,"The next band",false,bw))
            {
                m_Window->Command("MapLayerBand(" + ScriptQuote(name) + ", " + std::to_string(cogl.band + 2) + ")");
            }
            ImGui::EndDisabled();
        }
    }
    if(raster_like)
    {
        //the colors: a gradient, then switches
        if(const FHGradientPreset * g = FHGradientPicker("##rgrad",st->m_ColorGradientb1,full_w))
        {
            m_Window->Command("MapLayerColors(" + ScriptQuote(name) + ", " + ScriptQuote(g->name) + ")");
        }
        bool has_cols = !st->m_ColorGradientb1.m_Gradient_Colors.empty();
        bool min_transp = has_cols && st->m_ColorGradientb1.m_Gradient_Colors.front().a <= 0.01f;
        bool hs = l->IsHillshade();
        if(FHChip(ICON_LC_ARROW_LEFT_RIGHT " Invert",false,"The colors the other way round"))
        {
            st->m_ColorGradientb1 = st->m_ColorGradientb1.Invert();
        }
        if(has_cols)
        {
            FHChipSameLine(4.0f * s,"Hide lowest");
            if(FHChip("Hide lowest",min_transp,"The lowest values (the first color) are not drawn"))
            {
                st->m_ColorGradientb1.m_Gradient_Colors.front().a = min_transp? 1.0f : 0.0f;
            }
        }
        if(l->IsHillshadeAble())
        {
            FHChipSameLine(4.0f * s,"Hillshade");
            if(FHChip("Hillshade",hs,"Shade the slopes (for elevation)"))
            {
                l->SetHillshade(!hs);
            }
        }
        //how the cells are drawn
        {
            int interp = std::clamp(st->m_Interpolation,0,2);
            int isel = FHSegmented("##interp",{"Cells","Linear","Smooth"},interp,full_w);
            if(isel >= 0) st->m_Interpolation = isel;
            FHUI::Tooltip("How the cells are drawn: as blocks (the exact cells, for editing), linear between their centers, or smooth (bicubic, also for the hillshade)");
        }
        //the hillshade: the kind (one sun, multidirectional and tinted, or the elevation colors with the shade blended
        //in), the sun and the vertical exaggeration
        if(l->IsHillshadeAble() && l->IsHillshade())
        {
            const char * modes[] = {"Grey, one sun","Two colors (blue and orange)","Hybrid: colors and shade","Adaptive terrain view"};
            int hm = std::clamp(st->m_HSMode,0,3);
            ImGui::SetNextItemWidth(full_w);
            if(ImGui::Combo("##hsmode",&hm,modes,4))
            {
                st->m_HSMode = hm;
                // the adaptive view takes the range over again
                if(hm == 3)
                {
                    st->m_RangeManual = false;
                    st->m_Intervalb1.m_min = 0.0;
                    st->m_Intervalb1.m_max = 0.0;
                }
                //hybrid and adaptive shade the colors of the layer: grey colors would give a grey hillshade, so they get
                //the colors of elevation
                bool grey = true;
                for(const ColorF & gc : st->m_ColorGradientb1.m_Gradient_Colors)
                {
                    if(std::fabs(gc.r - gc.g) > 0.03f || std::fabs(gc.g - gc.b) > 0.03f) grey = false;
                }
                if((hm == 2 || hm == 3) && grey)
                {
                    m_Window->Command("MapLayerColors(" + ScriptQuote(name) + ", \"Elevation\")");
                }
            }
            FHUI::Tooltip("Grey: one sun. Two colors: a blue light from the sun and an orange light from 90 degrees clockwise of it, each lighting the shadows of the other, so slopes facing the sun are blue, slopes facing the second light orange and flat ground a light grey-blue (the direction of the sun turns both). Hybrid: the colors of the values with a soft shade blended in. Adaptive terrain view: as hybrid, with the colors and the shading following what is in view (the range of the elevation in view, more exaggeration where it is flat)");
            float az = (float)(st->m_HSAngleHor), alt = (float)(st->m_HSAngleVer), zf = (float)(st->m_HSZ);
            float tw = (full_w - 8.0f * s)/3.0f;
            ImGui::SetNextItemWidth(tw);
            if(ImGui::DragFloat("##hsaz",&az,1.0f,0.0f,360.0f,"Sun %.0f\xc2\xb0"))
            {
                st->m_HSAngleHor = std::fmod(az + 360.0f,360.0f);
            }
            FHUI::Tooltip("Direction of the sun (degrees clockwise from the north; 315 is the north-west)");
            ImGui::SameLine(0,4.0f * s);
            ImGui::SetNextItemWidth(tw);
            if(ImGui::DragFloat("##hsalt",&alt,0.5f,2.0f,88.0f,"Height %.0f\xc2\xb0"))
            {
                st->m_HSAngleVer = std::clamp(alt,2.0f,88.0f);
            }
            FHUI::Tooltip("Height of the sun above the horizon (degrees): low makes stronger shadows");
            ImGui::SameLine(0,4.0f * s);
            ImGui::SetNextItemWidth(tw);
            if(ImGui::DragFloat("##hsz",&zf,0.02f,0.05f,50.0f,"Z x%.2f",ImGuiSliderFlags_Logarithmic))
            {
                st->m_HSZ = std::clamp(zf,0.05f,50.0f);
            }
            FHUI::Tooltip("Vertical exaggeration: larger makes flat terrain show more relief");
        }
        //range of the colors: automatic (the range of the data, or of the view in the adaptive terrain view and when the
        //range follows the view: then the range is filled in by itself and changes with the view) or set by hand
        bool follows_view = st->m_RangeFollowView || (l->IsHillshade() && st->m_HSMode == 3);
        bool autorange = (st->m_Intervalb1.m_min == 0.0 && st->m_Intervalb1.m_max == 0.0) || (follows_view && !st->m_RangeManual);
        int rsel = FHSegmented("##range",{follows_view? "Range of the view" : "Range of the data","Set range"},autorange? 0 : 1,full_w);
        if(rsel >= 0 && (rsel == 0) != autorange)
        {
            autorange = rsel == 0;
            st->m_RangeManual = !autorange;
            if(autorange)
            {
                st->m_Intervalb1.m_min = 0.0;
                st->m_Intervalb1.m_max = 0.0;
            }else if(follows_view && st->m_Intervalb1.m_max > st->m_Intervalb1.m_min)
            {
                // the range of the view as it is now, to change from
            }else
            {
                //start from the range of the data (in memory, or the statistics of the file; a cloud geotiff: what the
                //legend shows)
                double dmn = 0.0, dmx = 1.0;
                if(!FHLayerDataRange(l,dmn,dmx))
                {
                    auto lr = m_LegendRanges.find(name);
                    if(lr != m_LegendRanges.end() && lr->second.second > lr->second.first)
                    {
                        dmn = lr->second.first;
                        dmx = lr->second.second;
                    }
                }
                st->m_Intervalb1.m_min = dmn;
                st->m_Intervalb1.m_max = dmx;
            }
        }
        if(autorange && follows_view && st->m_Intervalb1.m_max > st->m_Intervalb1.m_min)
        {
            ImGui::TextColored(c.text_secondary,"In view: %.4g to %.4g",st->m_Intervalb1.m_min,st->m_Intervalb1.m_max);
        }
        if(!autorange)
        {
            double mn = st->m_Intervalb1.m_min, mx = st->m_Intervalb1.m_max;
            float hw = (full_w - 6.0f * s) * 0.5f;
            // applied while typing: the colors change with every key, not only when the field is left
            ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar,true);
            ImGui::SetNextItemWidth(hw);
            bool ch = ImGui::InputDouble("##vmin",&mn,0.0,0.0,"%.4g");
            FHUI::Tooltip("Value of the first color");
            ImGui::SameLine(0,6.0f * s);
            ImGui::SetNextItemWidth(hw);
            ch |= ImGui::InputDouble("##vmax",&mx,0.0,0.0,"%.4g");
            FHUI::Tooltip("Value of the last color");
            ImGui::PopItemFlag();
            if(ch && mx > mn)
            {
                st->m_RangeManual = true;
                st->m_Intervalb1.m_min = mn;
                st->m_Intervalb1.m_max = mx;
            }
        }
        //the histogram of the values and the range from it (all, percentiles, or the cells in view)
        if(ImGui::TreeNodeEx("Histogram and range##hist",full? ImGuiTreeNodeFlags_DefaultOpen : 0))
        {
            bool follow = st->m_RangeFollowView;
            if(ImGui::Checkbox("Range follows the view",&follow))
            {
                st->m_RangeFollowView = follow;
            }
            FHUI::Tooltip("The range of the colors is made again from the cells in view when the map moves (the percentiles below)");
            if(st->m_RangeFollowView)
            {
                float pl = (float)(st->m_RangePLow), ph = (float)(st->m_RangePHigh);
                float hw2 = (ImGui::GetContentRegionAvail().x - 14.0f * s) * 0.5f;
                ImGui::SetNextItemWidth(hw2);
                if(ImGui::DragFloat("##pl",&pl,0.1f,0.0f,49.0f,"low %.1f %%")) st->m_RangePLow = std::clamp(pl,0.0f,49.0f);
                ImGui::SameLine(0,6.0f * s);
                ImGui::SetNextItemWidth(hw2);
                if(ImGui::DragFloat("##ph",&ph,0.1f,51.0f,100.0f,"high %.1f %%")) st->m_RangePHigh = std::clamp(ph,51.0f,100.0f);
            }
            std::shared_ptr<DataItem> hdi = GetDataCatalog().Find(name);
            GeoMapf * hm = hdi? hdi->As<GeoMapf>() : nullptr;
            if(hm == nullptr)
            {
                if(MapRasterLayer * rl = dynamic_cast<MapRasterLayer *>(l.get()))
                {
                    if(rl->m_RasterDataProvider && rl->m_RasterDataProvider->IsMemoryMap()) hm = rl->m_RasterDataProvider->GetMemoryMap(0);
                }
            }
            if(hm != nullptr)
            {
                struct HistEntry { const void * data = nullptr; FHHistogram h; bool view = false; double t = 0.0; };
                static std::map<size_t,HistEntry> hcache;
                HistEntry & he = hcache[l->GetUID()];
                // made again for other data, and every few seconds for data that changes, such as a running model
                double now = ImGui::GetTime();
                if(he.data != (const void *)(hm) || (!he.view && now - he.t > 5.0))
                {
                    he.data = hm;
                    he.h = FHHistogramOfMap(hm,64);
                    he.view = false;
                    he.t = now;
                }
                double mn = st->m_Intervalb1.m_min, mx = st->m_Intervalb1.m_max;
                bool viewc = false, hdrag = false;
                if(FHHistogramRange("##rhist",he.h,mn,mx,true,&viewc,he.view,&hdrag))
                {
                    st->m_RangeManual = true;
                    st->m_Intervalb1.m_min = mn;
                    st->m_Intervalb1.m_max = mx;
                }
                if(viewc)
                {
                    BoundingBox vb;
                    BoundingBox vm;
                    if(m_Window->GetViewRegionWGS84(vb) && FHViewInMap(hm,vb,vm))
                    {
                        FHHistogram hv = FHHistogramOfMap(hm,64,&vm);
                        if(hv.valid)
                        {
                            he.h = hv;
                            he.view = true;
                            if(FHRangeFromHistogram(hv,2.0,98.0,mn,mx))
                            {
                                st->m_RangeManual = true;
                                st->m_Intervalb1.m_min = mn;
                                st->m_Intervalb1.m_max = mx;
                            }
                        }
                    }
                }
            }else
            {
                ImGui::PushTextWrapPos(0);
                ImGui::TextColored(c.text_secondary,"%s",is_cog? "Read tile by tile: no histogram. The range follows the view when that is on, or set it above." :
                                                                  "The cells are read from the file as needed: no histogram. Set range starts from the statistics of the file.");
                ImGui::PopTextWrapPos();
            }
            ImGui::TreePop();
        }
        if(ImGui::TreeNodeEx("Color stops##stops",0))
        {
            auto & stops = st->m_ColorGradientb1.m_Gradient_Stops;
            auto & cols = st->m_ColorGradientb1.m_Gradient_Colors;
            bool has_range = !autorange && st->m_Intervalb1.m_max > st->m_Intervalb1.m_min;
            double rmn = st->m_Intervalb1.m_min, rmx = st->m_Intervalb1.m_max;
            int remove_idx = -1;
            for(size_t si = 0; si < stops.size() && si < cols.size(); si++)
            {
                ImGui::PushID((int)si);
                float col4[4] = {cols[si].r,cols[si].g,cols[si].b,cols[si].a};
                if(ImGui::ColorEdit4("##sc",col4,ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar | ImGuiColorEditFlags_AlphaPreviewHalf))
                {
                    cols[si] = ColorF(col4[0],col4[1],col4[2],col4[3]);
                }
                ImGui::SameLine(0,4.0f * s);
                if(has_range)
                {
                    double sval = rmn + stops[si] * (rmx - rmn);
                    ImGui::SetNextItemWidth(72.0f * s);
                    ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar,true);
                    bool svch = ImGui::InputDouble("##sv",&sval,0.0,0.0,"%.4g");
                    ImGui::PopItemFlag();
                    if(svch)
                    {
                        stops[si] = (float)std::clamp((sval - rmn) / std::max(1e-12,rmx - rmn),0.0,1.0);
                    }
                    FHUI::Tooltip("Value for this color stop");
                }else
                {
                    float sp = stops[si];
                    ImGui::SetNextItemWidth(60.0f * s);
                    if(ImGui::DragFloat("##sp",&sp,0.01f,0.0f,1.0f,"%.3f"))
                    {
                        stops[si] = std::clamp(sp,0.0f,1.0f);
                    }
                    FHUI::Tooltip("Relative position (0 to 1; with Set range: a value)");
                }
                ImGui::SameLine(0,4.0f * s);
                float sa = cols[si].a;
                ImGui::SetNextItemWidth(std::max(40.0f * s,ImGui::GetContentRegionAvail().x - (stops.size() > 2? 28.0f * s : 6.0f * s)));
                if(ImGui::SliderFloat("##sa",&sa,0.0f,1.0f,"a %.2f"))
                {
                    cols[si].a = sa;
                }
                FHUI::Tooltip("Stop opacity (0 = transparent, 1 = opaque)");
                if(stops.size() > 2)
                {
                    ImGui::SameLine(0,4.0f * s);
                    if(ImGui::SmallButton(ICON_LC_X "##rm"))
                    {
                        remove_idx = (int)si;
                    }
                }
                ImGui::PopID();
            }
            if(remove_idx >= 0 && stops.size() > 2)
            {
                stops.erase(stops.begin() + remove_idx);
                cols.erase(cols.begin() + remove_idx);
            }
            //keep stops ordered
            for(size_t i = 1; i < stops.size(); i++)
            {
                for(size_t j = i; j > 0 && stops[j] < stops[j - 1]; j--)
                {
                    std::swap(stops[j],stops[j - 1]);
                    std::swap(cols[j],cols[j - 1]);
                }
            }
            if((int)stops.size() < GRADIENT_NCOLORS)
            {
                if(ImGui::SmallButton(ICON_LC_PLUS " Add stop"))
                {
                    float ns = 0.5f;
                    if(stops.size() >= 2)
                    {
                        //insert at midpoint of largest gap
                        size_t best = 0;
                        float best_gap = -1.0f;
                        for(size_t i = 0; i + 1 < stops.size(); i++)
                        {
                            float gap = stops[i + 1] - stops[i];
                            if(gap > best_gap)
                            {
                                best_gap = gap;
                                best = i;
                            }
                        }
                        ns = 0.5f * (stops[best] + stops[best + 1]);
                    }
                    ColorF nc = st->m_ColorGradientb1.ColorAt(ns);
                    stops.push_back(ns);
                    cols.push_back(nc);
                    for(size_t i = stops.size() - 1; i > 0 && stops[i] < stops[i - 1]; i--)
                    {
                        std::swap(stops[i],stops[i - 1]);
                        std::swap(cols[i],cols[i - 1]);
                    }
                }
            }
            ImGui::TreePop();
        }
    }
    //vector layers: line and fill colors, widths, colors from an attribute, the attribute table
    bool vector_like = tn.find("vector") != std::string::npos;
    MapPMTilesLayer * pml = vector_like? dynamic_cast<MapPMTilesLayer *>(l.get()) : nullptr;
    if(pml != nullptr)
    {
        DrawPMTilesStyle(l,pml,full);
    }else if(vector_like)
    {
        auto color_edit = [&](const char * label, ColorF & cf)
        {
            float col[4] = {cf.r,cf.g,cf.b,cf.a};
            if(ImGui::ColorEdit4(label,col,ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar))
            {
                cf = ColorF(col[0],col[1],col[2],col[3]);
            }
        };
        color_edit("Line",st->m_LineStyle.m_Color1);
        ImGui::SameLine();
        color_edit("Fill",st->m_FillStyle.m_Color1);
        ImGui::SameLine();
        float w = st->m_LineStyle.m_Size;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
        if(ImGui::SliderFloat("##lw",&w,0.5f,12.0f,"Width %.1f px"))
        {
            st->m_LineStyle.m_Size = w;
        }
        //dashes of lines, the pattern of fills, icons of points
        {
            static const char * dashes[] = {"solid","dash","longdash","dot","dashdot"};
            float third = (ImGui::GetContentRegionAvail().x - 8.0f * s - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
            std::string dn = fhvstyle::DashName(st->m_LineStyle.m_Pattern.m_Pattern);
            ImGui::SetNextItemWidth(third);
            if(ImGui::BeginCombo("##dash",("Line: " + dn).c_str()))
            {
                for(const char * d : dashes) if(ImGui::Selectable(d,dn == d)) fhvstyle::DashOf(d,st->m_LineStyle.m_Pattern.m_Pattern);
                ImGui::EndCombo();
            }
            FHUI::Tooltip("Dashes of the lines (also MapVectorStyle(layer, \"line_dash=8,4\") in scripts)");
            ImGui::SameLine();
            const std::vector<std::string> & pats = fhvstyle::PatternNames();
            int pk = std::max(0,std::min((int)(pats.size()) - 1,st->m_FillStyle.m_PatternKind));
            ImGui::SetNextItemWidth(third);
            if(ImGui::BeginCombo("##fillpat",("Fill: " + pats[(size_t)(pk)]).c_str()))
            {
                for(size_t k = 0; k < pats.size(); k++) if(ImGui::Selectable(pats[k].c_str(),(int)(k) == pk)) st->m_FillStyle.m_PatternKind = (int)(k);
                ImGui::EndCombo();
            }
            FHUI::Tooltip("The fill of polygons: solid, hatch, cross, dots, or none (only the outline)");
            ImGui::SameLine();
            std::string ic = st->m_PointIcon.empty()? std::string("dot") : st->m_PointIcon;
            ImGui::SetNextItemWidth(third);
            if(ImGui::BeginCombo("##icon",("Points: " + ic).c_str()))
            {
                if(ImGui::Selectable("dot",st->m_PointIcon.empty())) st->m_PointIcon.clear();
                for(const std::string & n : FHIconNames()) if(ImGui::Selectable(n.c_str(),n == st->m_PointIcon)) st->m_PointIcon = n;
                ImGui::EndCombo();
            }
            FHUI::Tooltip("Points as dots or icons (an SVG file in scripts: MapVectorStyle(layer, \"icon=marker.svg\"))");
        }
        //colors from an attribute: the shapes in memory (all attributes), or a large file (attributes with numbers)
        std::shared_ptr<DataItem> di = GetDataCatalog().Find(name);
        ShapeFile * sf = di? di->As<ShapeFile>() : nullptr;
        fhvec::LargeVector * lv = sf == nullptr? FHLargeOf(l.get()) : nullptr;
        ShapeLayer * sl = (sf != nullptr && sf->GetLayerCount() > 0)? sf->GetLayer(0) : nullptr;
        std::vector<std::string> attrs;
        std::vector<bool> attr_numeric;
        if(sl != nullptr)
        {
            for(int k = 0; k < sl->GetNumberOfAttributes(); k++)
            {
                attrs.push_back(sl->GetAttributeName(k));
                attr_numeric.push_back(AttributeList::IsNumeric(sl->GetAttributeType(k)));
            }
        }else if(lv != nullptr && lv->GetSource())
        {
            for(const fhvec::Field & f : lv->GetSource()->GetInfo().fields)
            {
                if(!f.numeric) continue;
                attrs.push_back(f.name);
                attr_numeric.push_back(true);
            }
        }
        if(sl != nullptr || lv != nullptr)
        {
            std::string cur = st->m_FillStyle.m_AttributeName.empty()? std::string("One color") : st->m_FillStyle.m_AttributeName;
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(c.text_secondary,"Color by");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
            if(ImGui::BeginCombo("##colorby",cur.c_str()))
            {
                if(ImGui::Selectable("One color",st->m_FillStyle.m_AttributeName.empty()))
                {
                    st->m_FillStyle.m_AttributeName.clear();
                }
                for(size_t k = 0; k < attrs.size(); k++)
                {
                    std::string lab = attrs[k] + (attr_numeric[k]? "  (numbers)" : "  (classes)");
                    if(ImGui::Selectable(lab.c_str(),attrs[k] == st->m_FillStyle.m_AttributeName))
                    {
                        st->m_FillStyle.m_AttributeName = attrs[k];
                        st->m_FillStyle.m_Range = Interval(0.0,0.0);
                    }
                }
                if(lv != nullptr && attrs.empty()) ImGui::TextColored(c.text_secondary,"(no attributes with numbers)");
                ImGui::EndCombo();
            }
            FHUI::Tooltip(lv != nullptr? "A large file: the colors from an attribute with numbers, over a range" : "Numbers: a color gradient over a range; text: a color per class");
            if(!st->m_FillStyle.m_AttributeName.empty())
            {
                if(const FHGradientPreset * g = FHGradientPicker("##vgrad",st->m_FillStyle.m_ColorGradient1,ImGui::GetContentRegionAvail().x - 8.0f * s))
                {
                    double mn = 0.0, mx = 0.0;
                    st->m_FillStyle.m_ColorGradient1 = FHGradientOf(*g,&mn,&mx);
                    if(g->absolute)
                    {
                        st->m_FillStyle.m_Range = Interval(mn,mx);
                    }
                }
                if(sl != nullptr)
                {
                    //the histogram of the attribute and the range of the colors from it
                    struct AttrHist { const void * data = nullptr; std::string attr; FHHistogram h; };
                    static std::map<size_t,AttrHist> ahcache;
                    AttrHist & ah = ahcache[l->GetUID()];
                    if(ah.data != (const void *)(sf) || ah.attr != st->m_FillStyle.m_AttributeName)
                    {
                        ah.data = sf;
                        ah.attr = st->m_FillStyle.m_AttributeName;
                        ah.h = FHHistogramOfAttribute(sf,ah.attr,48);
                    }
                    if(ah.h.valid)
                    {
                        double mn = st->m_FillStyle.m_Range.m_min, mx = st->m_FillStyle.m_Range.m_max;
                        if(FHHistogramRange("##ahist",ah.h,mn,mx,false))
                        {
                            st->m_FillStyle.m_Range = Interval(mn,mx);
                        }
                    }else
                    {
                        ImGui::TextColored(c.text_secondary,"Not a number attribute: colors by class");
                    }
                }else
                {
                    // a large file: the range of the attribute, known after a moment, or set
                    double amn = 0.0, amx = 1.0;
                    bool known = lv->AttributeRange(st->m_FillStyle.m_AttributeName,amn,amx);
                    bool manual = st->m_FillStyle.m_Range.m_max > st->m_FillStyle.m_Range.m_min;
                    double mn = manual? st->m_FillStyle.m_Range.m_min : amn;
                    double mx = manual? st->m_FillStyle.m_Range.m_max : amx;
                    float half = (ImGui::GetContentRegionAvail().x - 8.0f * s - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
                    ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar,true);
                    ImGui::SetNextItemWidth(half);
                    bool ch = ImGui::InputDouble("##lvmin",&mn,0.0,0.0,"min %.4g");
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(half);
                    ch |= ImGui::InputDouble("##lvmax",&mx,0.0,0.0,"max %.4g");
                    ImGui::PopItemFlag();
                    if(ch && mx > mn) st->m_FillStyle.m_Range = Interval(mn,mx);
                    if(manual)
                    {
                        if(ImGui::SmallButton("Range of the data")) st->m_FillStyle.m_Range = Interval(0.0,0.0);
                    }else
                    {
                        ImGui::TextColored(c.text_secondary,known? "The range of the data (edit to set it)" : "The range of the data: being read");
                        if(!known) FHRequestFrames(0.5);
                    }
                }
            }
            //standing up in the 3D view: polygons as blocks, lines as walls, points as columns (shapes in memory)
            if(sl != nullptr)
            {
                if(ImGui::Checkbox("Stand up in 3D",&st->m_Extrude3D) && st->m_Extrude3D && !m_Window->m_Is3D)
                {
                    Message("3D view","The shapes stand up in the 3D view (Map > 3D)",0);
                }
                FHUI::Tooltip("In the 3D view polygons become blocks, lines walls and points columns, as high as an attribute or one height (scripts: MapVectorStyle(layer, \"extrude=height\"))");
                if(st->m_Extrude3D)
                {
                    ImGui::Indent(8.0f * s);
                    std::string hcur = st->m_ExtrudeAttribute.empty()? std::string("One height") : st->m_ExtrudeAttribute;
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(c.text_secondary,"Height");
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
                    if(ImGui::BeginCombo("##exattr",hcur.c_str()))
                    {
                        if(ImGui::Selectable("One height",st->m_ExtrudeAttribute.empty())) st->m_ExtrudeAttribute.clear();
                        for(size_t k = 0; k < attrs.size(); k++)
                        {
                            // attributes with numbers
                            if(!attr_numeric[k]) continue;
                            if(ImGui::Selectable(attrs[k].c_str(),attrs[k] == st->m_ExtrudeAttribute)) st->m_ExtrudeAttribute = attrs[k];
                        }
                        ImGui::EndCombo();
                    }
                    FHUI::Tooltip("The height of every shape from an attribute (made with Raster values to shapes, for example), or one height for all");
                    float half = (ImGui::GetContentRegionAvail().x - 8.0f * s - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
                    ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar,true);
                    if(st->m_ExtrudeAttribute.empty())
                    {
                        ImGui::SetNextItemWidth(half);
                        if(ImGui::InputDouble("##exh",&st->m_ExtrudeHeight,0.0,0.0,"%.4g m")) st->m_ExtrudeHeight = std::max(0.0,st->m_ExtrudeHeight);
                        FHUI::Tooltip("The height of all shapes (m)");
                    }else
                    {
                        ImGui::SetNextItemWidth(half);
                        ImGui::InputDouble("##exs",&st->m_ExtrudeScale,0.0,0.0,"x %.4g");
                        FHUI::Tooltip("The attribute times this gives meters (feet: 0.3048, floors: 3)");
                    }
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(half);
                    if(ImGui::InputDouble("##exw",&st->m_ExtrudeWidth,0.0,0.0,"points %.3g m")) st->m_ExtrudeWidth = std::max(0.01,st->m_ExtrudeWidth);
                    FHUI::Tooltip("Points: the width of the columns (m)");
                    ImGui::PopItemFlag();
                    int mode = st->m_ExtrudeAbsolute? 1 : 0;
                    if(ImGui::RadioButton("Above the ground",&mode,0)) st->m_ExtrudeAbsolute = false;
                    FHUI::Tooltip("The shapes stand on the terrain of the 3D view, this high");
                    ImGui::SameLine();
                    if(ImGui::RadioButton("Elevation (m above sea level)",&mode,1)) st->m_ExtrudeAbsolute = true;
                    FHUI::Tooltip("The value is the height of the top above sea level (for example sampled from an elevation model plus a height): the shapes reach from the ground to it");
                    ImGui::Unindent(8.0f * s);
                }
            }else
            {
                ImGui::TextColored(c.text_disabled,"(a large file: no 3D blocks; clip it to stand it up in 3D)");
            }
            if(ImGui::SmallButton(ICON_LC_TABLE " Attribute table"))
            {
                m_TableData = name;
            }
        }
    }
}

// the style of vector tiles (PMTiles): colors (those of the archive, one color or by an attribute), the width of lines,
// the fill, standing up in 3D, and under Advanced the size of points and the inspection of the tiles
void FHShell::DrawPMTilesStyle(const std::shared_ptr<UILayer> & l, MapPMTilesLayer * pml, bool full)
{
    MapLayerStyle * st = l->GetStyleRP();
    if(st == nullptr || pml == nullptr) return;
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::vector<std::pair<std::string,bool>> attrs = pml->AttributeNames();

    ImGui::Checkbox("Colors of the archive",&pml->m_SourceLayerColors);
    FHUI::Tooltip("The colors of the layers of the archive by their names (roads, water, buildings ...), as a basemap; off: the colors below");
    auto color_edit = [&](const char * label, ColorF & cf)
    {
        float col[4] = {cf.r,cf.g,cf.b,cf.a};
        if(ImGui::ColorEdit4(label,col,ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar))
        {
            cf = ColorF(col[0],col[1],col[2],col[3]);
            // a color chosen: the colors of the style
            pml->m_SourceLayerColors = false;
        }
    };
    color_edit("Line",st->m_LineStyle.m_Color1);
    ImGui::SameLine();
    color_edit("Fill",st->m_FillStyle.m_Color1);
    ImGui::SameLine();
    float w = st->m_LineStyle.m_Size;
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
    if(ImGui::SliderFloat("##pmlw",&w,0.5f,12.0f,"%.1f px"))
    {
        st->m_LineStyle.m_Size = w;
    }
    bool fill_on = st->m_FillStyle.m_PatternKind != 4;
    if(ImGui::Checkbox("Fill polygons",&fill_on))
    {
        st->m_FillStyle.m_PatternKind = fill_on? 0 : 4;
    }
    FHUI::Tooltip("Off: only the outlines of polygons");

    //colors from an attribute (the attributes of the features in the tiles loaded)
    std::string cur = st->m_FillStyle.m_AttributeName.empty()? std::string("One color") : st->m_FillStyle.m_AttributeName;
    ImGui::TextColored(c.text_secondary,"Color by");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
    if(ImGui::BeginCombo("##pmcolorby",cur.c_str()))
    {
        if(ImGui::Selectable("One color",st->m_FillStyle.m_AttributeName.empty()))
        {
            st->m_FillStyle.m_AttributeName.clear();
        }
        for(const auto & a : attrs)
        {
            std::string lab = a.first + (a.second? "  (numbers)" : "  (classes)");
            if(ImGui::Selectable(lab.c_str(),a.first == st->m_FillStyle.m_AttributeName))
            {
                st->m_FillStyle.m_AttributeName = a.first;
                st->m_FillStyle.m_Range = Interval(0.0,0.0);
            }
        }
        if(attrs.empty()) ImGui::TextColored(c.text_secondary,"(no features loaded yet)");
        ImGui::EndCombo();
    }
    FHUI::Tooltip("Numbers: a color gradient over a range; text: a color per class. The attributes of the features in the tiles loaded");
    if(!st->m_FillStyle.m_AttributeName.empty())
    {
        double amn = 0.0, amx = 1.0;
        bool numeric = true;
        bool known = pml->AutoRange(amn,amx,numeric);
        bool manual = st->m_FillStyle.m_Range.m_max > st->m_FillStyle.m_Range.m_min;
        if(numeric || manual)
        {
            if(const FHGradientPreset * g = FHGradientPicker("##pmgrad",st->m_FillStyle.m_ColorGradient1,ImGui::GetContentRegionAvail().x - 8.0f * s))
            {
                double mn = 0.0, mx = 0.0;
                st->m_FillStyle.m_ColorGradient1 = FHGradientOf(*g,&mn,&mx);
                if(g->absolute)
                {
                    st->m_FillStyle.m_Range = Interval(mn,mx);
                }
            }
        }
        if(numeric || manual)
        {
            double mn = manual? st->m_FillStyle.m_Range.m_min : amn;
            double mx = manual? st->m_FillStyle.m_Range.m_max : amx;
            float half = (ImGui::GetContentRegionAvail().x - 8.0f * s - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
            ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar,true);
            ImGui::SetNextItemWidth(half);
            bool ch = ImGui::InputDouble("##pmmin",&mn,0.0,0.0,"min %.4g");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(half);
            ch |= ImGui::InputDouble("##pmmax",&mx,0.0,0.0,"max %.4g");
            ImGui::PopItemFlag();
            if(ch && mx > mn) st->m_FillStyle.m_Range = Interval(mn,mx);
            if(manual)
            {
                if(ImGui::SmallButton("Auto range")) st->m_FillStyle.m_Range = Interval(0.0,0.0);
                FHUI::Tooltip("The range from the values in the tiles loaded when the attribute was chosen");
            }else
            {
                ImGui::TextColored(c.text_secondary,known? "Range from the tiles loaded (edit to fix it)" : "Range: waiting for tiles");
            }
        }else
        {
            ImGui::TextColored(c.text_secondary,"Text attribute: a color per class");
        }
    }

    //standing up in the 3D view (the heights of the style; off: heights found in the data, as buildings)
    if(ImGui::Checkbox("Stand up in 3D",&st->m_Extrude3D) && st->m_Extrude3D && !m_Window->m_Is3D)
    {
        Message("3D view","The shapes stand up in the 3D view (Map > 3D)",0);
    }
    FHUI::Tooltip("In the 3D view polygons become blocks, as high as an attribute or one height. Off: the heights in the data (render_height, height, levels), if any");
    if(st->m_Extrude3D)
    {
        ImGui::Indent(8.0f * s);
        std::string hcur = st->m_ExtrudeAttribute.empty()? std::string("One height") : st->m_ExtrudeAttribute;
        ImGui::TextColored(c.text_secondary,"Height");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
        if(ImGui::BeginCombo("##pmexattr",hcur.c_str()))
        {
            if(ImGui::Selectable("One height",st->m_ExtrudeAttribute.empty())) st->m_ExtrudeAttribute.clear();
            for(const auto & a : attrs)
            {
                if(!a.second) continue;
                if(ImGui::Selectable(a.first.c_str(),a.first == st->m_ExtrudeAttribute)) st->m_ExtrudeAttribute = a.first;
            }
            ImGui::EndCombo();
        }
        float half = (ImGui::GetContentRegionAvail().x - 8.0f * s - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        ImGui::PushItemFlag(ImGuiItemFlags_LiveEditOnInputScalar,true);
        ImGui::SetNextItemWidth(half);
        if(st->m_ExtrudeAttribute.empty())
        {
            if(ImGui::InputDouble("##pmexh",&st->m_ExtrudeHeight,0.0,0.0,"%.4g m")) st->m_ExtrudeHeight = std::max(0.0,st->m_ExtrudeHeight);
            FHUI::Tooltip("The height of all shapes (m)");
        }else
        {
            ImGui::InputDouble("##pmexs",&st->m_ExtrudeScale,0.0,0.0,"x %.4g");
            FHUI::Tooltip("The attribute times this gives meters (feet: 0.3048, floors: 3)");
        }
        ImGui::PopItemFlag();
        ImGui::Unindent(8.0f * s);
    }

    //advanced: the size of points, the inspection of the tiles
    if(ImGui::TreeNodeEx("Advanced##pmadv",full? ImGuiTreeNodeFlags_DefaultOpen : 0))
    {
        float ps = pml->m_PointSize;
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 8.0f * s);
        if(ImGui::SliderFloat("##pmps",&ps,4.0f,40.0f,"Points %.0f px")) pml->m_PointSize = ps;
        bool grid = m_TileGridLayers.count(l->GetUID()) > 0;
        if(ImGui::Checkbox("Tile inspect (bounds and z/x/y)",&grid))
        {
            if(grid) m_TileGridLayers.insert(l->GetUID()); else m_TileGridLayers.erase(l->GetUID());
        }
        FHUI::Tooltip("The borders of the tiles drawn now, with their zoom/column/row (XYZ, rows from the north) in the corner of each tile");
        ImGui::TreePop();
    }
}

// "Style..." of a menu (and the actions that open the style): the layer opens in the list, with its style under it
void FHShell::DrawLayerStyleWindow()
{
    if(!m_StyleWindowLayer.empty())
    {
        m_ShowLayers = true;
    }
}

// removes a layer from the map, so that it can come back (the bar at the top of the list, or Ctrl+Z)
void FHShell::RemoveLayerUndoable(const std::shared_ptr<UILayer> & l)
{
    if(!l || l == m_Window->m_BaseLayer) return;
    std::vector<std::shared_ptr<UILayer>> all = m_Window->Layers();
    int index = 0;
    for(size_t i = 0; i < all.size(); i++) if(all[i] == l) index = (int)(i);
    size_t id = GetCommandLog().Add("ui","MapRemoveLayer(" + ScriptQuote(l->GetName()) + ")");
    GetCommandLog().Finish(id,true);
    m_Window->RemoveLayer(l);
    m_RemovedLayers.push_back({l,index,ImGui::GetTime()});
    if(m_RemovedLayers.size() > 10) m_RemovedLayers.erase(m_RemovedLayers.begin());
    if(m_SelectedLayerUID == l->GetUID()) m_SelectedLayerUID = 0;
}

bool FHShell::RestoreRemovedLayer()
{
    while(!m_RemovedLayers.empty())
    {
        RemovedLayer r = m_RemovedLayers.back();
        m_RemovedLayers.pop_back();
        if(!r.layer) continue;
        // back at its place in the drawing order
        m_Window->AddLayer(r.layer);
        std::vector<std::shared_ptr<UILayer>> all = m_Window->Layers();
        int now = (int)(all.size()) - 1;
        for(size_t i = 0; i < all.size(); i++) if(all[i] == r.layer) now = (int)(i);
        if(now != r.index) m_Window->MoveLayer(r.layer,r.index - now);
        m_SelectedLayerUID = r.layer->GetUID();
        m_ScrollToLayer = r.layer->GetUID();
        size_t id = GetCommandLog().Add("ui","MapShow(" + ScriptQuote(r.layer->GetName()) + ")   // removing it undone");
        GetCommandLog().Finish(id,true);
        Message("Layer back",r.layer->GetName(),1);
        return true;
    }
    return false;
}

std::string FHShell::RenameLayerUI(const std::shared_ptr<UILayer> & l, const std::string & new_name)
{
    if(!l) return std::string();
    std::string old = l->GetName();
    std::string got = m_Window->RenameLayer(l,new_name);
    if(got.empty() || got == old) return got;
    size_t id = GetCommandLog().Add("ui","MapLayerRename(" + ScriptQuote(old) + ", " + ScriptQuote(new_name) + ")");
    GetCommandLog().Finish(id,true);
    // what the interface knows by the name of the layer
    if(m_TableData == old) m_TableData = got;
    auto ck = m_ClickLayers.find(old);
    if(ck != m_ClickLayers.end()) { std::string k = ck->second; m_ClickLayers.erase(ck); m_ClickLayers[got] = k; }
    auto sl = m_StyleLast.find(old);
    if(sl != m_StyleLast.end()) { std::string k = sl->second; m_StyleLast.erase(sl); m_StyleLast[got] = k; }
    for(auto & u : m_StyleUndo) if(u.first == old) u.first = got;
    for(auto & u : m_StyleRedo) if(u.first == old) u.first = got;
    auto lr = m_LegendRanges.find(old);
    if(lr != m_LegendRanges.end()) { auto k = lr->second; m_LegendRanges.erase(lr); m_LegendRanges[got] = k; }
    LayerToolsRenamed(old,got);
    return got;
}

void FHShell::DrawLayers()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    float h = m_MapMax.y - m_MapMin.y;
    // a page over the screen on a phone or a small window (out of the way while a map tool waits for the map), else at
    // the left side of the map
    const bool page = m_FullPage;
    if(PageHidden()) return;
    // (on a small screen it leaves some of the map)
    if(m_Small && !page) m_LayersWidth = std::min(m_LayersWidth,std::max(220.0f * s,(m_MapMax.x - m_MapMin.x) * 0.85f));
    const float lw = page? ImGui::GetIO().DisplaySize.x : m_LayersWidth;
    if(page) h = ImGui::GetIO().DisplaySize.y;
    ImGui::SetNextWindowPos(page? ImVec2(0,0) : m_MapMin);
    ImGui::SetNextWindowSize(ImVec2(lw,h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(12.0f * s,12.0f * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding,0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize,0.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg,c.surface);
    ImGui::Begin("##layers",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
    ImVec2 wp = ImGui::GetWindowPos();
    if(!page) ImGui::GetWindowDrawList()->AddLine(ImVec2(wp.x + lw - 1,wp.y),ImVec2(wp.x + lw - 1,wp.y + h),ImGui::ColorConvertFloat4ToU32(c.border));
    else if(ImGui::IsWindowAppearing()) ImGui::SetWindowFocus();
    bool panel_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows);

    // (a page: the arrow back to the map instead of the icon, and no close button)
    if(page)
    {
        if(FHUI::IconButton(ICON_LC_ARROW_LEFT,"Back to the map",false,ImGui::GetFrameHeight()) || PageSwipedBack()) m_ShowLayers = false;
    }else
    {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(c.accent,"%s",ICON_LC_LAYERS);
    }
    ImGui::SameLine(0,10.0f * s);
    ImGui::PushFont(FHUI::Font(FHUI::FontTitle));
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Layers");
    ImGui::PopFont();
    float bs = ImGui::GetFrameHeight();
    ImGui::SameLine(lw - (page? 3.0f : 4.0f) * bs - (page? 20.0f : 26.0f) * s);
    // the legend is of the map, not of a layer: here, not in the style of every layer
    if(FHUI::IconButton(ICON_LC_LIST,m_ShowLegend? "Hide the legend (the colors and the value at the cursor, on the map)" : "Show the legend (the colors and the value at the cursor, on the map)",m_ShowLegend,bs))
    {
        m_ShowLegend = !m_ShowLegend;
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_GLOBE,"Add a web layer: map tiles, WMS, vector tiles (PMTiles)",false,bs))
    {
        ImGui::OpenPopup("##weblayer");
    }
    FHUI::CapNextWindow();
    if(ImGui::BeginPopup("##weblayer"))
    {
        DrawWebLayerAdd();
        ImGui::EndPopup();
    }
    ImGui::SameLine(0,4.0f * s);
    if(FHUI::IconButton(ICON_LC_PLUS,"Add data to the map",ImGui::IsPopupOpen("##adddata"),bs))
    {
        ImGui::OpenPopup("##adddata");
    }
    FHUI::CapNextWindow();
    if(ImGui::BeginPopup("##adddata"))
    {
        // files on the map, data of the session, data of the web
        if(ImGui::MenuItem(ICON_LC_FOLDER_OPEN "  Open files..."))
        {
            ImGui::CloseCurrentPopup();
            std::vector<std::string> files = FHOpenDataFiles();
            for(const std::string & f : files)
            {
                m_Window->Command("OpenFile(" + ScriptQuote(f) + ")");
            }
        }
        if(ImGui::MenuItem(ICON_LC_DATABASE "  Data of this session...",nullptr,m_Drawer == Drawer::Catalog))
        {
            ShowDrawer(Drawer::Catalog);
        }
        ImGui::Separator();
        if(FHGetAppConfig().datasets && ImGui::MenuItem(ICON_LC_CLOUD_DOWNLOAD "  FastHazard datasets (elevation, land use, ...)"))
        {
            ShowDrawer(Drawer::Sources);
        }
        if(ImGui::MenuItem(ICON_LC_SATELLITE "  Satellites and catalogs (STAC)"))
        {
            OpenOpenData(0);
        }
        if(ImGui::MenuItem(ICON_LC_SERVER "  Web services (WMS, WMTS, WFS, ArcGIS)"))
        {
            m_ServicesOpen = true;
        }
        if(ImGui::MenuItem(ICON_LC_GLOBE "  Web layer (tiles, PMTiles)..."))
        {
            m_OpenWebLayer = true;
        }
        ImGui::EndPopup();
    }
    if(m_OpenWebLayer)
    {
        m_OpenWebLayer = false;
        ImGui::OpenPopup("##weblayer");
    }
    if(!page)
    {
        ImGui::SameLine(0,4.0f * s);
        if(FHUI::IconButton(ICON_LC_X,"Close (Ctrl+L)",false,bs))
        {
            m_ShowLayers = false;
        }
    }
    ImGui::Spacing();

    std::vector<std::shared_ptr<UILayer>> layers = m_Window->Layers();
    //"Style..." of a menu or an action: that layer selected and open in the list
    if(!m_StyleWindowLayer.empty())
    {
        for(const auto & l : layers)
        {
            if(l && l->GetName() == m_StyleWindowLayer)
            {
                m_SelectedLayerUID = l->GetUID();
                m_ExpandedLayers.insert(l->GetUID());
                m_ScrollToLayer = l->GetUID();
                break;
            }
        }
        m_StyleWindowLayer.clear();
    }
    m_LayerMenuStyle.clear();

    //a layer that was removed can come back (for a while)
    while(!m_RemovedLayers.empty() && ImGui::GetTime() - m_RemovedLayers.back().time > 20.0) m_RemovedLayers.pop_back();
    if(!m_RemovedLayers.empty() && ImGui::GetTime() - m_RemovedLayers.back().time < 12.0)
    {
        ImVec2 bp = ImGui::GetCursorScreenPos();
        float bw = ImGui::GetContentRegionAvail().x;
        float bh = ImGui::GetFrameHeight() + 6.0f * s;
        ImGui::GetWindowDrawList()->AddRectFilled(bp,ImVec2(bp.x + bw,bp.y + bh),ImGui::ColorConvertFloat4ToU32(c.accent_soft),6.0f * s);
        ImGui::SetCursorScreenPos(ImVec2(bp.x + 8.0f * s,bp.y + 3.0f * s));
        ImGui::AlignTextToFramePadding();
        std::string removed = m_RemovedLayers.back().layer? m_RemovedLayers.back().layer->GetName() : std::string();
        ImGui::PushClipRect(bp,ImVec2(bp.x + bw - 80.0f * s,bp.y + bh),true);
        ImGui::TextColored(c.text_secondary,"Removed: %s",removed.c_str());
        ImGui::PopClipRect();
        ImGui::SameLine(bw - 72.0f * s);
        if(ImGui::SmallButton(ICON_LC_UNDO_2 " Undo"))
        {
            RestoreRemovedLayer();
        }
        FHUI::Tooltip("The layer back on the map, at its place (also Ctrl+Z)");
        ImGui::SetCursorScreenPos(ImVec2(bp.x,bp.y + bh + 4.0f * s));
        ImGui::Dummy(ImVec2(0,0));
        FHRequestFrames(0.5);
    }

    //the part under the list (background, vector tiles) takes the height it had in the last frame
    static float s_BottomHeight = 0.0f;
    float base_h = std::max(ImGui::GetFrameHeightWithSpacing() * 3.0f + 24.0f * s,s_BottomHeight);
    base_h = std::min(base_h,h * 0.6f);
    ImGui::BeginChild("##layerlist",ImVec2(0,-base_h));
    int shown = 0;
    std::shared_ptr<UILayer> remove_after;
    std::shared_ptr<UILayer> selected_layer;
    //a layer dropped on another: its place in the drawing order (after the list)
    std::shared_ptr<UILayer> move_layer;
    int move_delta = 0;
    // the band of an image that is edited is not a layer of its own for the user
    std::shared_ptr<UILayer> helper = EditHelperLayer();
    auto done = [](const std::string & line){ size_t id = GetCommandLog().Add("ui",line); GetCommandLog().Finish(id,true); };
    auto index_of = [&](const std::shared_ptr<UILayer> & x){ for(size_t k = 0; k < layers.size(); k++) if(layers[k] == x) return (int)(k); return -1; };
    for(int i = (int)(layers.size()) - 1; i >= 0; i--)
    {
        std::shared_ptr<UILayer> l = layers[i];
        if(!l || l == m_Window->m_BaseLayer || l == helper)
        {
            continue;
        }
        shown++;
        std::string name = l->GetName();
        ImGui::PushID((int)(l->GetUID()));
        bool sel = m_SelectedLayerUID == l->GetUID();
        if(sel) selected_layer = l;
        bool expanded = m_ExpandedLayers.count(l->GetUID()) > 0;
        if(m_ScrollToLayer == l->GetUID())
        {
            ImGui::SetScrollHereY(0.2f);
            m_ScrollToLayer = 0;
        }
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = ImGui::GetContentRegionAvail().x;
        float fh = ImGui::GetFrameHeight();
        float rh = fh + 6.0f * s;
        ImDrawList * dl = ImGui::GetWindowDrawList();
        bool hov = ImGui::IsMouseHoveringRect(p,ImVec2(p.x + w,p.y + rh)) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        if(sel || hov)
        {
            dl->AddRectFilled(p,ImVec2(p.x + w,p.y + rh),ImGui::ColorConvertFloat4ToU32(sel? c.accent_soft : c.surface_hover),6.0f * s);
        }
        if(sel)
        {
            dl->AddRectFilled(p,ImVec2(p.x + 3.0f * s,p.y + rh),ImGui::ColorConvertFloat4ToU32(c.accent),2.0f * s);
        }
        //open or closed: the style and the actions under it
        ImGui::SetCursorScreenPos(ImVec2(p.x + 3.0f * s,p.y + 3.0f * s));
        if(FHUI::IconButton(expanded? ICON_LC_CHEVRON_DOWN : ICON_LC_CHEVRON_RIGHT,expanded? "Close the style" : "The style and what can be done with it",false,fh * 0.8f))
        {
            if(expanded) m_ExpandedLayers.erase(l->GetUID()); else m_ExpandedLayers.insert(l->GetUID());
            m_SelectedLayerUID = l->GetUID();
            expanded = !expanded;
        }
        //visibility
        bool vis = l->IsActive();
        ImGui::SameLine(0,0);
        if(FHUI::IconButton(vis? ICON_LC_EYE : ICON_LC_EYE_OFF,vis? "Hide" : "Show",false,fh))
        {
            l->SetActive(!vis);
            done("MapLayerVisible(" + ScriptQuote(name) + ", " + (vis? "false" : "true") + ")");
        }
        // comparing: in which pane the layer is shown
        DrawCompareLayerChip(l,fh);
        //the heights of the 3D view: a toggle of its own, apart from the visibility (a hidden raster still gives the
        //heights); on the right with the other buttons, shown when this raster is the terrain, and on hovering over the
        //other rasters
        FHTerrain & terr = m_Window->GetMapWidget()->Terrain();
        bool terrain = terr.source == FHTerrain::Layer && terr.layer == name;
        bool is_raster = dynamic_cast<MapRasterLayer *>(l.get()) != nullptr && !l->GetStyleRP()->m_IsRasterDualVector && l != m_Window->m_LiveLayer;
        bool terrain_btn = terrain || ((hov || sel) && is_raster);
        bool row_btns = hov || sel;
        // the buttons on the right: always the menu; zoom and remove on hover or for the selected layer; the space is
        //the same with or without them, so nothing moves under the mouse
        int right_n = 1 + 2 + (is_raster || terrain? 1 : 0);
        ImGui::SameLine(0,6.0f * s);
        float name_w = w - (ImGui::GetCursorScreenPos().x - p.x) - fh * right_n - 4.0f * s * right_n - 8.0f * s;
        ImVec2 np = ImGui::GetCursorScreenPos();
        bool open_menu = false;
        if(m_RenameLayerUID == l->GetUID())
        {
            //renamed in place: Enter keeps the name, Escape or a click elsewhere does not
            ImGui::SetNextItemWidth(std::max(40.0f * s,name_w));
            // the field gets the keys in the first frames; after that, a click elsewhere ends the renaming
            bool starting = m_RenameFrames > 0;
            if(m_RenameFrames == 3) ImGui::SetKeyboardFocusHere();
            if(m_RenameFrames > 0) m_RenameFrames--;
            bool enter = ImGui::InputText("##rename",m_RenameBuf,sizeof(m_RenameBuf),ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
            bool cancel = ImGui::IsKeyPressed(ImGuiKey_Escape,false);
            FHUI::Tooltip("Enter: the new name. Escape: as it was");
            if(enter)
            {
                std::string got = RenameLayerUI(l,m_RenameBuf);
                if(got.empty()) Message("Not renamed","A layer needs a name",2);
                m_RenameLayerUID = 0;
            }else if(cancel || (!starting && !ImGui::IsItemActive()))
            {
                m_RenameLayerUID = 0;
            }
        }else
        {
            if(ImGui::InvisibleButton("##name",ImVec2(std::max(10.0f,name_w),fh)))
            {
                m_SelectedLayerUID = l->GetUID();
            }
            bool name_hov = ImGui::IsItemHovered();
            //the order: drag a layer onto another (above or below it, after where the mouse is)
            if(ImGui::BeginDragDropSource())
            {
                size_t uid = l->GetUID();
                ImGui::SetDragDropPayload("FH_LAYER",&uid,sizeof(uid));
                ImGui::Text("%s  %s",ICON_LC_GRIP_VERTICAL,name.c_str());
                ImGui::EndDragDropSource();
            }
            if(ImGui::BeginDragDropTarget())
            {
                const ImGuiPayload * pl = ImGui::AcceptDragDropPayload("FH_LAYER",ImGuiDragDropFlags_AcceptBeforeDelivery | ImGuiDragDropFlags_AcceptNoDrawDefaultRect);
                if(pl != nullptr && pl->DataSize == (int)(sizeof(size_t)))
                {
                    size_t uid = *(const size_t *)(pl->Data);
                    bool above = ImGui::GetIO().MousePos.y < p.y + rh * 0.5f;
                    // where it goes: a line above or below this row
                    float ly = above? p.y : p.y + rh;
                    dl->AddLine(ImVec2(p.x,ly),ImVec2(p.x + w,ly),ImGui::ColorConvertFloat4ToU32(c.accent),2.5f * s);
                    if(pl->IsDelivery() && uid != l->GetUID())
                    {
                        std::shared_ptr<UILayer> src = m_Window->GetLayerByUID(uid);
                        int si = index_of(src), ti = i;
                        if(si >= 0)
                        {
                            // index 0 is drawn first, at the bottom; the list shows the top first
                            int final_i = above? (si < ti? ti : ti + 1) : (si < ti? ti - 1 : ti);
                            move_layer = src;
                            move_delta = final_i - si;
                        }
                    }
                }
                ImGui::EndDragDropTarget();
            }
            //the file of the layer dragged out of the window: to a folder or another program (Windows)
            {
                static bool s_DraggedOut = false;
                ImGuiIO & dio = ImGui::GetIO();
                bool outside = dio.MousePos.x < 0.0f || dio.MousePos.y < 0.0f || dio.MousePos.x >= dio.DisplaySize.x || dio.MousePos.y >= dio.DisplaySize.y;
                if(ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left) && outside && !s_DraggedOut)
                {
                    s_DraggedOut = true;
                    std::string file = m_Window->LayerFile(l);
                    std::error_code ec;
                    if(!file.empty() && std::filesystem::exists(file,ec))
                    {
                        FHDragFilesOut({file});
                    }
                }
                if(!ImGui::IsMouseDown(ImGuiMouseButton_Left))
                {
                    s_DraggedOut = false;
                }
            }
            //the menu of the layer: right click, or the dots
            if(ImGui::IsItemClicked(ImGuiMouseButton_Right))
            {
                m_SelectedLayerUID = l->GetUID();
                open_menu = true;
            }
            if(name_hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
            {
                m_Window->ZoomToLayer(l);
                done("MapZoomToLayer(" + ScriptQuote(name) + ")");
            }
            if(name_hov)
            {
                FHUI::Tooltip((name + "\nClick: select (F2 rename, Delete remove, Ctrl+Up/Down move). Double click: zoom to it. Drag: another place in the order. Right click: the menu").c_str());
            }
            const char * icon = l == m_Window->m_LiveLayer? ICON_LC_ACTIVITY : (dynamic_cast<FHImageLayer *>(l.get()) != nullptr? ICON_LC_IMAGE : ICON_LC_GRID_3X3);
            dl->PushClipRect(np,ImVec2(np.x + name_w,np.y + fh),true);
            float ty = np.y + (fh - ImGui::GetFontSize()) * 0.5f;
            dl->AddText(ImVec2(np.x,ty),ImGui::ColorConvertFloat4ToU32(c.text_disabled),icon);
            dl->AddText(ImVec2(np.x + ImGui::GetFontSize() * 1.5f,ty),ImGui::ColorConvertFloat4ToU32(vis? c.text : c.text_disabled),name.c_str());
            dl->PopClipRect();
        }
        //the buttons on the right, from the right edge: menu, remove, zoom, heights of the 3D view
        float bx = p.x + w - 4.0f * s - fh;
        ImGui::SetCursorScreenPos(ImVec2(bx,p.y + 3.0f * s));
        if(FHUI::IconButton(ICON_LC_ELLIPSIS,"More: style, rename, information, profile, edit, export (also a right click)",false,fh))
        {
            m_SelectedLayerUID = l->GetUID();
            open_menu = true;
        }
        if(row_btns)
        {
            bx -= fh + 4.0f * s;
            ImGui::SetCursorScreenPos(ImVec2(bx,p.y + 3.0f * s));
            if(FHUI::IconButton(ICON_LC_TRASH_2,"Remove from the map (it can come back: Undo, or Ctrl+Z)",false,fh))
            {
                // after the list: the layer is still drawn in this frame
                remove_after = l;
            }
            bx -= fh + 4.0f * s;
            ImGui::SetCursorScreenPos(ImVec2(bx,p.y + 3.0f * s));
            if(FHUI::IconButton(ICON_LC_SCAN,"Zoom to layer (also a double click on its name)",false,fh))
            {
                m_Window->ZoomToLayer(l);
                done("MapZoomToLayer(" + ScriptQuote(name) + ")");
            }
        }else
        {
            bx -= 2.0f * (fh + 4.0f * s);
        }
        if(terrain_btn)
        {
            bx -= fh + 4.0f * s;
            ImGui::SetCursorScreenPos(ImVec2(bx,p.y + 3.0f * s));
            if(FHUI::IconButton(ICON_LC_MOUNTAIN,terrain? "The heights of the 3D view (click: back to the terrain of the settings)" : "Use as the heights of the 3D view",terrain,fh))
            {
                UseLayerAsTerrain(terrain? std::string() : name);
            }
        }
        if(open_menu)
        {
            ImGui::OpenPopup("##layermenu");
        }
        FHUI::CapNextWindow();
        if(ImGui::BeginPopup("##layermenu"))
        {
            DrawLayerMenu(l);
            ImGui::EndPopup();
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x,p.y + rh + 2.0f * s));
        ImGui::Dummy(ImVec2(0,0));
        //the style of an open layer, and what can be done with its data
        if(expanded)
        {
            ImGui::Indent(10.0f * s);
            ImGui::PushFont(FHUI::Font(FHUI::FontSmall));
            DrawLayerStyle(l,false);
            ImGui::Spacing();
            DrawLayerActions(l);
            ImGui::PopFont();
            ImGui::Unindent(10.0f * s);
            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
        }
        ImGui::PopID();
    }
    if(shown == 0)
    {
        DrawEmptyLayers();
    }
    //keys for the selected layer (not while a field is typed in)
    ImGuiIO & kio = ImGui::GetIO();
    if(selected_layer && panel_hovered && !kio.WantTextInput && m_RenameLayerUID == 0)
    {
        if(ImGui::IsKeyPressed(ImGuiKey_F2,false))
        {
            m_RenameLayerUID = selected_layer->GetUID();
            std::snprintf(m_RenameBuf,sizeof(m_RenameBuf),"%s",selected_layer->GetName().c_str());
            m_RenameFrames = 3;
        }else if(ImGui::IsKeyPressed(ImGuiKey_Delete,false))
        {
            remove_after = selected_layer;
        }else if(kio.KeyCtrl && (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)))
        {
            move_layer = selected_layer;
            move_delta = ImGui::IsKeyPressed(ImGuiKey_UpArrow)? 1 : -1;
        }else if(ImGui::IsKeyPressed(ImGuiKey_Enter,false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter,false))
        {
            size_t uid = selected_layer->GetUID();
            if(m_ExpandedLayers.count(uid)) m_ExpandedLayers.erase(uid); else m_ExpandedLayers.insert(uid);
        }
    }
    ImGui::EndChild();
    if(move_layer && move_delta != 0)
    {
        m_Window->MoveLayer(move_layer,move_delta);
        done("MapLayerMove(" + ScriptQuote(move_layer->GetName()) + ", " + std::to_string(move_delta) + ")");
        m_SelectedLayerUID = move_layer->GetUID();
    }
    if(remove_after)
    {
        RemoveLayerUndoable(remove_after);
        remove_after.reset();
    }
    // layers that are gone are not open
    for(auto it = m_ExpandedLayers.begin(); it != m_ExpandedLayers.end();)
    {
        if(!m_Window->GetLayerByUID(*it)) it = m_ExpandedLayers.erase(it); else ++it;
    }

    //the background: a choice, and the one at the start (other web layers: the globe button at the top)
    ImGui::BeginChild("##layerbottom",ImVec2(0,0));
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::PushFont(FHUI::Font(FHUI::FontBold));
    ImGui::TextUnformatted("Background");
    ImGui::PopFont();
    std::vector<BaseMapInfo> maps = GetBaseMaps();
    std::string def = GetDefaultBaseMap();
    std::string cur = "None";
    for(const BaseMapInfo & bm : maps)
    {
        if(bm.id == m_Window->m_BaseMap)
        {
            cur = bm.title;
        }
    }
    float sb = ImGui::GetFrameHeight();
    ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - sb - 6.0f * s);
    if(ImGui::BeginCombo("##basemap",cur.c_str()))
    {
        for(const BaseMapInfo & bm : maps)
        {
            std::string label = bm.title + (bm.id == def? "   " ICON_LC_STAR : "");
            if(ImGui::Selectable(label.c_str(),bm.id == m_Window->m_BaseMap))
            {
                m_Window->Command("MapBasemap(" + ScriptQuote(bm.id) + ")");
            }
            if(!bm.terms.empty())
            {
                FHUI::Tooltip(bm.terms.c_str());
            }
        }
        if(ImGui::Selectable("None",m_Window->m_BaseMap == "none"))
        {
            m_Window->Command("MapBasemap(\"none\")");
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine(0,6.0f * s);
    bool is_def = m_Window->m_BaseMap == def;
    if(FHUI::IconButton(ICON_LC_STAR,is_def? "This is the default background" : "Make this the default background (used when the last one is not available)",is_def,sb) && !is_def && m_Window->m_BaseMap != "none")
    {
        SetDefaultBaseMap(m_Window->m_BaseMap);
        Message("Background","Default: " + cur,0);
    }
    s_BottomHeight = ImGui::GetCursorPosY() + 12.0f * s;
    ImGui::EndChild();
    ImGui::End();
}


// --- attribute table of vector data -------------------------------------------------------------------------------------

void FHShell::DrawAttributeTable()
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    // a large layer: its table is read from its file
    if(fhvec::LargeVector * lv = FHLargeOf(m_Window->GetLayerByName(m_TableData).get()))
    {
        DrawLargeAttributeTable(lv);
        return;
    }
    m_TablePager.reset();
    m_TablePagerFor = nullptr;
    std::shared_ptr<DataItem> di = GetDataCatalog().Find(m_TableData);
    ShapeFile * sf = di? di->As<ShapeFile>() : nullptr;
    if(sf == nullptr || sf->GetLayerCount() == 0)
    {
        m_TableData.clear();
        return;
    }
    ShapeLayer * sl = sf->GetLayer(0);
    ImVec2 center((m_MapMin.x + m_MapMax.x) * 0.5f,(m_MapMin.y + m_MapMax.y) * 0.5f);
    ImGui::SetNextWindowPos(center,ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    FHUI::CapNextWindow();
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(820.0f * s,480.0f * s)),ImGuiCond_Appearing);
    bool open = true;
    std::string title = std::string(ICON_LC_TABLE) + "  " + m_TableData + "###attrtable";
    if(ImGui::Begin(title.c_str(),&open,ImGuiWindowFlags_NoCollapse))
    {
        int nf = sl->GetFeatureCount(), na = sl->GetNumberOfAttributes();
        ImGui::TextColored(c.text_secondary,"%d features, %d attributes",nf,na);
        ImGui::SameLine(ImGui::GetWindowWidth() - 280.0f * s);
        FHUI::SearchField("##tfilter",m_TableFilter,"Filter rows",260.0f * s);
        ImGui::Spacing();
        //the rows that match the filter
        std::vector<int> rows;
        for(int r = 0; r < nf; r++)
        {
            if(m_TableFilter.empty())
            {
                rows.push_back(r);
                continue;
            }
            std::string all;
            for(int a = 0; a < na; a++)
            {
                all += sl->GetAttributeValue(a,r) + " ";
            }
            std::string l = all, q = m_TableFilter;
            std::transform(l.begin(),l.end(),l.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            std::transform(q.begin(),q.end(),q.begin(),[](unsigned char ch){ return (char)(std::tolower(ch)); });
            if(l.find(q) != std::string::npos)
            {
                rows.push_back(r);
            }
        }
        ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_Resizable;
        if(na > 0 && ImGui::BeginTable("##attr",std::min(na + 1,511),flags))
        {
            ImGui::TableSetupScrollFreeze(1,1);
            ImGui::TableSetupColumn("#",ImGuiTableColumnFlags_WidthFixed,50.0f * s);
            for(int a = 0; a < na && a < 510; a++)
            {
                ImGui::TableSetupColumn(sl->GetAttributeName(a).c_str());
            }
            ImGui::TableHeadersRow();
            ImGuiListClipper clip;
            clip.Begin((int)(rows.size()));
            while(clip.Step())
            {
                for(int i = clip.DisplayStart; i < clip.DisplayEnd; i++)
                {
                    int r = rows[i];
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextColored(c.text_disabled,"%d",r);
                    for(int a = 0; a < na && a < 510; a++)
                    {
                        ImGui::TableNextColumn();
                        ImGui::TextUnformatted(sl->GetAttributeValue(a,r).c_str());
                    }
                }
            }
            ImGui::EndTable();
        }
    }
    ImGui::End();
    if(!open)
    {
        m_TableData.clear();
    }
}

// the attribute table of a large layer: pages of rows read in the background (a row that is not there yet is drawn
// empty), sorted by a click on a column and filtered by the file itself
void FHShell::DrawLargeAttributeTable(fhvec::LargeVector * lv)
{
    const FHUI::Palette & c = FHUI::Colors();
    float s = FHUI::Scale();
    std::shared_ptr<fhvec::Source> src = lv->GetSource();
    if(!src)
    {
        return;
    }
    if(!m_TablePager || m_TablePagerFor != (const void *)(src.get()))
    {
        m_TablePager = std::make_shared<fhvec::AttributePager>(src);
        m_TablePagerFor = src.get();
        m_TablePagerQuery.clear();
    }
    fhvec::AttributePager & pg = *m_TablePager;
    const fhvec::Info & in = pg.GetInfo();
    ImVec2 center((m_MapMin.x + m_MapMax.x) * 0.5f,(m_MapMin.y + m_MapMax.y) * 0.5f);
    ImGui::SetNextWindowPos(center,ImGuiCond_Appearing,ImVec2(0.5f,0.5f));
    FHUI::CapNextWindow();
    ImGui::SetNextWindowSize(FHUI::FitScreen(ImVec2(820.0f * s,480.0f * s)),ImGuiCond_Appearing);
    bool open = true;
    std::string title = std::string(ICON_LC_TABLE) + "  " + m_TableData + "###attrtable";
    if(ImGui::Begin(title.c_str(),&open,ImGuiWindowFlags_NoCollapse))
    {
        int na = (int)(std::min<size_t>(in.fields.size(),510));
        int64_t n = pg.Count();
        if(n < 0) ImGui::TextColored(c.text_secondary,"counting the rows, %d attributes (large file: read as needed)",na);
        else ImGui::TextColored(c.text_secondary,"%lld features, %d attributes (large file: read as needed)",(long long)(n),na);
        ImGui::SameLine(ImGui::GetWindowWidth() - 280.0f * s);
        FHUI::SearchField("##tfilter",m_TableFilter,"Filter rows",260.0f * s);
        std::string err = pg.Error();
        if(!err.empty()) ImGui::TextColored(c.warning,"%s",err.c_str());
        ImGui::Spacing();
        ImGuiTableFlags flags = ImGuiTableFlags_ScrollX | ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                                ImGuiTableFlags_Resizable | ImGuiTableFlags_Sortable;
        std::string order;
        bool desc = false;
        if(na > 0 && ImGui::BeginTable("##attr",na + 1,flags))
        {
            ImGui::TableSetupScrollFreeze(1,1);
            ImGui::TableSetupColumn("id",ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort,70.0f * s);
            for(int a = 0; a < na; a++)
            {
                ImGui::TableSetupColumn(in.fields[(size_t)(a)].name.c_str());
            }
            ImGui::TableHeadersRow();
            // the order: a field, or the feature id for the first column
            if(ImGuiTableSortSpecs * ss = ImGui::TableGetSortSpecs())
            {
                if(ss->SpecsCount > 0)
                {
                    int col = ss->Specs[0].ColumnIndex;
                    order = col >= 1 && col <= na? in.fields[(size_t)(col - 1)].name : std::string();
                    desc = ss->Specs[0].SortDirection == ImGuiSortDirection_Descending;
                }
            }
            std::string query = m_TableFilter + "\n" + order + (desc? "\n1" : "\n0");
            if(query != m_TablePagerQuery)
            {
                pg.SetQuery(m_TableFilter,order,desc);
                m_TablePagerQuery = query;
                n = pg.Count();
            }
            int64_t rows = n < 0? 0 : n;
            ImGuiListClipper clip;
            clip.Begin((int)(std::min<int64_t>(rows,INT_MAX)));
            int64_t fid = -1;
            std::vector<std::string> vals;
            while(clip.Step())
            {
                for(int i = clip.DisplayStart; i < clip.DisplayEnd; i++)
                {
                    bool got = pg.Row(i,fid,vals);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    if(got) ImGui::TextColored(c.text_disabled,"%lld",(long long)(fid));
                    else ImGui::TextColored(c.text_disabled,"...");
                    for(int a = 0; a < na; a++)
                    {
                        ImGui::TableNextColumn();
                        if(got && (size_t)(a) < vals.size()) ImGui::TextUnformatted(vals[(size_t)(a)].c_str());
                    }
                }
            }
            ImGui::EndTable();
        }
        // rows on their way: the window is drawn again soon
        if(pg.Busy() || pg.Count() < 0) FHRequestFrames(0.25);
    }
    ImGui::End();
    if(!open)
    {
        m_TableData.clear();
        m_TablePager.reset();
        m_TablePagerFor = nullptr;
    }
}

#endif
