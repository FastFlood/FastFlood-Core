#pragma once

#include <nanogui/nanogui.h>
#include "../colorgradient.h"

NAMESPACE_BEGIN(nanogui)

/**
 * A widget for interactive editing of a ColorGradient:
 *  - Draws the gradient bar.
 *  - Shows draggable stop markers.
 *  - Left‐click empty area to add a stop.
 *  - Right‐click a stop to remove it (if >2).
 */
class GradientEditorPanel : public Widget {
public:
    ColorGradient            mGradient;
    int                      mSelectedStop = -1;
    bool                     mDraggingStop = false;

    GradientEditorPanel(Widget *parent, const ColorGradient &gradient);

    Vector2i preferredSize(NVGcontext *ctx) const override;
    void     draw(NVGcontext *ctx) override;

    bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override;
    bool mouseMotionEvent(const Vector2i &p, const Vector2i &rel,
                          int button, int modifiers) override;
    bool mouseDragEvent(const Vector2i &p, const Vector2i &rel,
                        int button, int modifiers) override;
};

/**
 * A menu item that shows a miniature preview of a gradient next to a caption.
 * Used in “Defaults” popup lists.
 */
class GradientPreviewItem : public Button {
public:
    ColorGradient mGradient;

    GradientPreviewItem(Widget *parent,
                        const std::string &caption,
                        const ColorGradient &grad);

    void draw(NVGcontext *ctx) override;
};

/**
 * A composite widget: toolbar (Defaults, Invert, Toggle Transp., Log, InvLog)
 * plus a GradientEditorPanel below.
 */
class ColorGradientEditor : public Widget {
public:
    ColorGradientEditor(Widget *parent, const ColorGradient &grad);

    ColorGradient          mGradient;
    GradientEditorPanel   *mEditorPanel;
    PopupButton           *mDefaultsButton;
    Button                *mInvertButton,
                          *mToggleTransparencyButton,
                          *mLogButton,
                          *mInvLogButton;
};

/**
 * A PopupButton that (a) shows a preview of the current gradient, and
 * (b) on click opens a popup listing “Edit…” plus default gradients.
 */
class GradientComboBox : public PopupButton {
public:
    GradientComboBox(Widget *parent,
                     const ColorGradient &grad,
                     const std::string &caption = "Gradient");

    /// Called when the user picks or edits a gradient
    void setCallback(const std::function<void(const ColorGradient &)> &cb);
    const ColorGradient &gradient() const;
    void setGradient(const ColorGradient &grad);

    void draw(NVGcontext *ctx) override;

protected:
    void constructPopup();

    ColorGradient                                 mGradient;
    std::function<void(const ColorGradient &)>    mCallback;
};

NAMESPACE_END(nanogui)
