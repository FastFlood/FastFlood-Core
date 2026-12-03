#include "gradienteditor.h"
#include "../external/nanogui/colorpicker.h"
#include <nanogui/layout.h>
#include <nanogui/screen.h>
#include <nanogui/window.h>
#include <algorithm>

NAMESPACE_BEGIN(nanogui)

// -- GradientEditorPanel ---------------------------------------------------
GradientEditorPanel::GradientEditorPanel(Widget *parent,
                                       const ColorGradient &gradient)
    : Widget(parent), mGradient(gradient)
{
    mGradient.MakeValid();
    mSelectedStop = -1;
    mDraggingStop = false;
}

Vector2i GradientEditorPanel::preferredSize(NVGcontext * /*ctx*/) const {
    return Vector2i(300, 50);
}

void GradientEditorPanel::draw(NVGcontext *ctx) {
    // Background
    nvgBeginPath(ctx);
    nvgRect(ctx, mPos.x(), mPos.y(), mSize.x(), mSize.y());
    nvgFillColor(ctx, nvgRGB(230,230,230));
    nvgFill(ctx);

    const auto &stops = mGradient.m_Gradient_Stops;
    const auto &colors = mGradient.m_Gradient_Colors;
    int n = (int)stops.size();
    if (n < 2)
        return;

    // Draw segments
    for (int i = 0; i < n-1; i++) {
        float t0 = stops[i], t1 = stops[i+1];
        ColorF c0 = colors[i], c1 = colors[i+1];
        float x0 = mPos.x() + t0*mSize.x();
        float x1 = mPos.x() + t1*mSize.x();
        NVGpaint paint = nvgLinearGradient(
            ctx, x0, mPos.y(), x1, mPos.y(),
            nvgRGBA((int)(c0.r*255),(int)(c0.g*255),(int)(c0.b*255),(int)(c0.a*255)),
            nvgRGBA((int)(c1.r*255),(int)(c1.g*255),(int)(c1.b*255),(int)(c1.a*255))
        );
        nvgBeginPath(ctx);
        nvgRect(ctx, x0, mPos.y(), x1-x0, mSize.y());
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
    }

    // Draw stops
    for (int i = 0; i < n; i++) {
        float t = stops[i];
        float x = mPos.x() + t*mSize.x();
        float y = mPos.y() + mSize.y()*0.5f;
        float r = 5.0f;
        nvgBeginPath(ctx);
        nvgCircle(ctx, x, y, r);
        nvgFillColor(ctx, (i==mSelectedStop)
            ? nvgRGB(255,0,0)
            : nvgRGB(0,0,0));
        nvgFill(ctx);
        nvgStrokeWidth(ctx, 1);
        nvgStrokeColor(ctx, nvgRGB(255,255,255));
        nvgStroke(ctx);
    }
}
bool GradientEditorPanel::mouseMotionEvent(const Vector2i &p,
                                           const Vector2i &rel,
                                           int button,
                                           int modifiers) {
    // Highlight a stop under the cursor (for hover), unless we are dragging.
    if (!mDraggingStop) {
        int hover = -1;
        int n = (int)mGradient.m_Gradient_Stops.size();
        for (int i = 0; i < n; ++i) {
            float t = mGradient.m_Gradient_Stops[i];
            Vector2i sp((int)(mPos.x() + t * mSize.x()),
                        (int)(mPos.y() + mSize.y() * 0.5f));
            if ((p - sp).norm() <= 7) {
                hover = i;
                break;
            }
        }
        if (hover != mSelectedStop) {
            mSelectedStop = hover;
            window()->performLayout();
        }
    }
    // Let dragging still be handled by mouseDragEvent
    return Widget::mouseMotionEvent(p, rel, button, modifiers);
}

bool GradientEditorPanel::mouseButtonEvent(const Vector2i &p,
                                           int button,
                                           bool down,
                                           int modifiers) {
    if (button == GLFW_MOUSE_BUTTON_1) {
        if (down) {
            // Check existing stops
            int n = (int)mGradient.m_Gradient_Stops.size();
            for (int i = 0; i < n; i++) {
                float t = mGradient.m_Gradient_Stops[i];
                Vector2i sp((int)(mPos.x()+t*mSize.x()),
                            (int)(mPos.y()+mSize.y()*0.5f));
                if ((p-sp).norm() <= 7) {
                    mSelectedStop = i;
                    mDraggingStop = true;
                    return true;
                }
            }
            // Add new stop
            float newT = (p.x()-mPos.x())/(float)mSize.x();
            newT = std::clamp(newT, 0.0f, 1.0f);
            ColorF newC = mGradient.ColorAt(newT);
            // insert sorted
            auto it = std::lower_bound(
                mGradient.m_Gradient_Stops.begin(),
                mGradient.m_Gradient_Stops.end(), newT
            );
            int idx = (int)std::distance(
                mGradient.m_Gradient_Stops.begin(), it
            );
            mGradient.m_Gradient_Stops.insert(it, newT);
            mGradient.m_Gradient_Colors.insert(
                mGradient.m_Gradient_Colors.begin()+idx, newC);
            mSelectedStop = idx;
            window()->performLayout();
            return true;
        } else {
            // release
            mDraggingStop = false;
            return true;
        }
    }
    if (button == GLFW_MOUSE_BUTTON_2 || button == GLFW_MOUSE_BUTTON_RIGHT) {
        if (down) {
            int n = (int)mGradient.m_Gradient_Stops.size();
            for (int i = 0; i < n; i++) {
                float t = mGradient.m_Gradient_Stops[i];
                Vector2i sp((int)(mPos.x()+t*mSize.x()),
                            (int)(mPos.y()+mSize.y()*0.5f));
                if ((p-sp).norm() <= 7 && n > 2) {
                    mGradient.m_Gradient_Stops.erase(
                        mGradient.m_Gradient_Stops.begin()+i);
                    mGradient.m_Gradient_Colors.erase(
                        mGradient.m_Gradient_Colors.begin()+i);
                    mSelectedStop = -1;
                    window()->performLayout();
                    return true;
                }
            }
        }
    }
    return Widget::mouseButtonEvent(p, button, down, modifiers);
}

bool GradientEditorPanel::mouseDragEvent(const Vector2i &p,
                                         const Vector2i &rel,
                                         int button,
                                         int modifiers) {
    if (button == (1<<GLFW_MOUSE_BUTTON_1) && mDraggingStop && mSelectedStop>=0) {
        float newT = (p.x()-mPos.x())/(float)mSize.x();
        newT = std::clamp(newT, 0.0f, 1.0f);
        mGradient.m_Gradient_Stops[mSelectedStop] = newT;
        // keep sorted
        int n = (int)mGradient.m_Gradient_Stops.size();
        // swap backward
        while (mSelectedStop>0 &&
               mGradient.m_Gradient_Stops[mSelectedStop] <
               mGradient.m_Gradient_Stops[mSelectedStop-1]) {
            std::swap(
                mGradient.m_Gradient_Stops[mSelectedStop],
                mGradient.m_Gradient_Stops[mSelectedStop-1]
            );
            std::swap(
                mGradient.m_Gradient_Colors[mSelectedStop],
                mGradient.m_Gradient_Colors[mSelectedStop-1]
            );
            mSelectedStop--; }
        // swap forward
        while (mSelectedStop<n-1 &&
               mGradient.m_Gradient_Stops[mSelectedStop] >
               mGradient.m_Gradient_Stops[mSelectedStop+1]) {
            std::swap(
                mGradient.m_Gradient_Stops[mSelectedStop],
                mGradient.m_Gradient_Stops[mSelectedStop+1]
            );
            std::swap(
                mGradient.m_Gradient_Colors[mSelectedStop],
                mGradient.m_Gradient_Colors[mSelectedStop+1]
            );
            mSelectedStop++; }
        window()->performLayout();
        return true;
    }
    return Widget::mouseDragEvent(p, rel, button, modifiers);
}

// -- GradientPreviewItem ---------------------------------------------------
GradientPreviewItem::GradientPreviewItem(
    Widget *parent,
    const std::string &caption,
    const ColorGradient &grad)
    : Button(parent, caption), mGradient(grad)
{
    mGradient.MakeValid();
    setFixedHeight(30);
}

void GradientPreviewItem::draw(NVGcontext *ctx) {
    Button::draw(ctx);
    // preview
    const int margin = 4;
    int pw = mSize.x()/2 - margin;
    int ph = mSize.y() - 2*margin;
    int px = mPos.x() + mSize.x() - pw - margin;
    int py = mPos.y() + margin;
    const auto &stops = mGradient.m_Gradient_Stops;
    const auto &cols  = mGradient.m_Gradient_Colors;
    int n = (int)stops.size();
    if (n<2) return;
    for (int i=0; i<n-1; i++) {
        float t0 = stops[i], t1=stops[i+1];
        ColorF c0=cols[i], c1=cols[i+1];
        float x0 = px + t0*pw;
        float x1 = px + t1*pw;
        NVGpaint paint = nvgLinearGradient(
            ctx, x0, py, x1, py,
            nvgRGBA((int)(c0.r*255),(int)(c0.g*255),(int)(c0.b*255),(int)(c0.a*255)),
            nvgRGBA((int)(c1.r*255),(int)(c1.g*255),(int)(c1.b*255),(int)(c1.a*255))
        );
        nvgBeginPath(ctx);
        nvgRect(ctx, x0, py, x1-x0, ph);
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
    }
    nvgBeginPath(ctx);
    nvgRect(ctx, px, py, pw, ph);
    nvgStrokeColor(ctx, nvgRGB(180,180,180));
    nvgStroke(ctx);
}

// -- ColorGradientEditor ---------------------------------------------------
ColorGradientEditor::ColorGradientEditor(Widget *parent,
                                         const ColorGradient &grad)
    : Widget(parent), mGradient(grad)
{
    mGradient.MakeValid();
    setLayout(new GroupLayout());

    // toolbar
    Widget *toolbar = new Widget(this);
    toolbar->setLayout(new BoxLayout(
        Orientation::Horizontal, Alignment::Middle, 5, 5
    ));
    toolbar->setFixedHeight(35);

    // Defaults popup
    mDefaultsButton = new PopupButton(toolbar, "Defaults");
    mDefaultsButton->setFixedWidth(100);
    {
        Widget *popup = mDefaultsButton->popup();
        popup->setLayout(new BoxLayout(
            Orientation::Vertical, Alignment::Middle, 2, 2
        ));
        struct Opt { const char *name; int id; } opts[] = {
            {"Water", GRADIENT_WH},
            {"Hillshade", GRADIENT_HS},
            {"Default", GRADIENT_UI},
            {"RYG", GRADIENT_RYG},
            {"Elevation", GRADIENT_ELEVATION},
            {"RBGB", GRADIENT_RBGB},
            {"Blues", GRADIENT_BLUES},
            {"Reds", GRADIENT_REDS},
            {"Magma", GRADIENT_MAGMA},
            {"Fluids", GRADIENT_WH_FLUIDS},
            {"Solids", GRADIENT_WH_SOLIDS},
            {"White", GRADIENT_VEL_WHITE},
            {"User", GRADIENT_UI_USER}
        };
        for (auto &o : opts) {
            ColorGradient dg = GetDefaultGradient(o.id);
            auto *item = new GradientPreviewItem(popup, o.name, dg);
            item->setCallback([this, dg](){
                mGradient = dg;
                mEditorPanel->mGradient = dg;
                window()->performLayout();
                mDefaultsButton->popup()->setVisible(false);
            });
        }
    }

    mInvertButton = new Button(toolbar, "Invert");
    mInvertButton->setFixedWidth(60);
    mInvertButton->setCallback([this](){
        mGradient = mGradient.Invert();
        mEditorPanel->mGradient = mGradient;
        window()->performLayout();
    });

    mToggleTransparencyButton = new Button(toolbar, "Toggle Transp.");
    mToggleTransparencyButton->setFixedWidth(100);
    mToggleTransparencyButton->setCallback([this](){
        mGradient = mGradient.ToggleTransparancy();
        mEditorPanel->mGradient = mGradient;
        window()->performLayout();
    });

    mLogButton = new Button(toolbar, "Log");
    mLogButton->setFixedWidth(40);
    mLogButton->setCallback([this](){
        mGradient = mGradient.ApplyLog();
        mEditorPanel->mGradient = mGradient;
        window()->performLayout();
    });

    mInvLogButton = new Button(toolbar, "Inv Log");
    mInvLogButton->setFixedWidth(60);
    mInvLogButton->setCallback([this](){
        mGradient = mGradient.ApplyInvLog();
        mEditorPanel->mGradient = mGradient;
        window()->performLayout();
    });

    // editor panel
    mEditorPanel = new GradientEditorPanel(this, mGradient);
    mEditorPanel->setFixedHeight(60);
}

// -- GradientComboBox ------------------------------------------------------
GradientComboBox::GradientComboBox(Widget *parent,
                                   const ColorGradient &grad,
                                   const std::string &caption)
    : PopupButton(parent, caption), mGradient(grad) {
    mGradient.MakeValid();
    setFixedHeight(30);

    Widget *pop = popup();
    pop->setLayout(new BoxLayout(
        Orientation::Vertical, Alignment::Fill, 5, 5
    ));

    // Edit button
    Button *edit = new Button(pop, "Edit...");
    edit->setCallback([this](){
        Screen *sc = screen();
        if (!sc) return;
        Window *dlg = new Window(sc, "Edit Gradient");
        dlg->setLayout(new GroupLayout());
        dlg->center();

        auto *editor = new ColorGradientEditor(dlg, mGradient);
        editor->setFixedHeight(120);

        Widget *bp = new Widget(dlg);
        bp->setLayout(new BoxLayout(
            Orientation::Horizontal, Alignment::Middle, 10, 10
        ));
        Button *ok = new Button(bp, "OK");
        ok->setCallback([this, dlg, editor](){
            mGradient = editor->mGradient;
            mGradient.MakeValid();
            if (mCallback) mCallback(mGradient);
            dlg->dispose();
        });
        Button *cancel = new Button(bp, "Cancel");
        cancel->setCallback([dlg](){ dlg->dispose(); });

        dlg->setFixedSize(Vector2i(350, 200));
        sc->performLayout();
    });

    // Defaults
    struct Opt { const char *name; int id; } opts[] = {
        {"Water", GRADIENT_WH},
        {"Hillshade", GRADIENT_HS},
        {"Default", GRADIENT_UI},
        {"RYG", GRADIENT_RYG},
        {"Elevation", GRADIENT_ELEVATION},
        {"RBGB", GRADIENT_RBGB},
        {"Blues", GRADIENT_BLUES},
        {"Reds", GRADIENT_REDS},
        {"Magma", GRADIENT_MAGMA},
        {"Fluids", GRADIENT_WH_FLUIDS},
        {"Solids", GRADIENT_WH_SOLIDS},
        {"White", GRADIENT_VEL_WHITE},
        {"User", GRADIENT_UI_USER}
    };
    for (auto &o : opts) {
        ColorGradient dg = GetDefaultGradient(o.id);
        auto *item = new GradientPreviewItem(pop, o.name, dg);
        item->setCallback([this, dg](){
            mGradient = dg;
            mGradient.MakeValid();
            if (mCallback) mCallback(mGradient);
            popup()->setVisible(false);
        });
    }
}

void GradientComboBox::setCallback(
    const std::function<void(const ColorGradient &)> &cb) {
    mCallback = cb;
}

const ColorGradient &GradientComboBox::gradient() const {
    return mGradient;
}

void GradientComboBox::setGradient(const ColorGradient &grad) {
    mGradient = grad;
    mGradient.MakeValid();
    if (mCallback) mCallback(mGradient);
}

void GradientComboBox::draw(NVGcontext *ctx) {
    PopupButton::draw(ctx);
    // preview on left
    const int margin = 4;
    const int pw = 50;
    int px = mPos.x() + margin;
    int py = mPos.y() + margin;
    int ph = mSize.y() - 2*margin;
    const auto &stops = mGradient.m_Gradient_Stops;
    const auto &cols  = mGradient.m_Gradient_Colors;
    int n = (int)stops.size();
    if (n<2) return;
    for (int i=0; i<n-1; i++) {
        float t0=stops[i], t1=stops[i+1];
        ColorF c0=cols[i], c1=cols[i+1];
        float x0 = px + t0*pw;
        float x1 = px + t1*pw;
        NVGpaint paint = nvgLinearGradient(
            ctx, x0, py, x1, py,
            nvgRGBA((int)(c0.r*255),(int)(c0.g*255),(int)(c0.b*255),(int)(c0.a*255)),
            nvgRGBA((int)(c1.r*255),(int)(c1.g*255),(int)(c1.b*255),(int)(c1.a*255))
        );
        nvgBeginPath(ctx);
        nvgRect(ctx, x0, py, x1-x0, ph);
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
    }
    nvgBeginPath(ctx);
    nvgRect(ctx, px, py, pw, ph);
    nvgStrokeColor(ctx, nvgRGB(0,0,0));
    nvgStroke(ctx);
}

NAMESPACE_END(nanogui)
