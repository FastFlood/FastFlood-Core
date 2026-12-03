/*
    nanogui/window.h -- Top-level window widget

    NanoGUI was developed by Wenzel Jakob <wenzel.jakob@epfl.ch>.
    The widget drawing code is based on the NanoVG demo application
    by Mikko Mononen.

    All rights reserved. Use of this source code is governed by a
    BSD-style license that can be found in the LICENSE.txt file.
*/
/** \file */

#pragma once

#include "widget.h"

NAMESPACE_BEGIN(nanogui)

/**
 * \class Window window.h nanogui/window.h
 *
 * \brief Top-level window widget.
 */
class NANOGUI_EXPORT Window : public Widget {
    friend class Popup;
public:
    Window(Widget *parent, const std::string &title = "Untitled", bool no_draw = false, bool fullscreen=false);

    /// Return the window title
    const std::string &title() const { return mTitle; }
    /// Set the window title
    void setTitle(const std::string &title) { mTitle = title; }

    void setCallbackClose(std::function<void(void)>);
    void setCloseAble(bool x);
    void setResizeAble(bool y);
    /// Is this a model dialog?
    bool modal() const { return mModal; }
    /// Set whether or not this is a modal dialog
    void setModal(bool modal) { mModal = modal; }

    /// Return the panel used to house window buttons
    Widget *buttonPanel();

    /// Dispose the window
    void dispose();

    /// Center the window in the current \ref Screen
    void center();

    void setOnTop();

    inline virtual bool isWindow() override {return true;}
    /// Draw the window
    virtual void draw(NVGcontext *ctx) override;

    virtual void performLayout()
    {
        mDoReLayout = true;
    }

    inline void resetSize()
    {
        mUserSizeSet =false;
        resizeEvent();
    }
    inline void setSize(const Vector2i &p) override
    {
        mSize = p;
        mUserSizeSet =true;
        resizeEvent();

    }
    /// Change the cursor when hovering over header (move) or corner (resize)
    bool mouseMotionEvent(const Vector2i &p, const Vector2i &rel);

    /// Handle window drag events
    virtual bool mouseDragEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) override;
    /// Handle mouse events recursively and bring the current window to the top
    virtual bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override;
    /// Accept scroll events and propagate them to the widget under the mouse cursor
    virtual bool scrollEvent(const Vector2i &p, const Vector2f &rel) override;
    /// Compute the preferred size of the widget
    virtual Vector2i preferredSize(NVGcontext *ctx) const override;

    Vector2i GetSizeForMainWidget();
    /// Invoke the associated layout generator to properly place child widgets, if any
    virtual void performLayout(NVGcontext *ctx) override;
    virtual void save(Serializer &s) const override;
    virtual bool load(Serializer &s) override;

    inline void SetCallbackUserResize(std::function<void(const Vector2i &)> cb)
    {
       mCallbackUserResize = cb;
    }
protected:
    /// Internal helper function to maintain nested window position values; overridden in \ref Popup
    virtual void refreshRelativePlacement();
protected:
    std::string mTitle;
    Widget *mButtonPanel;
    bool mModal;
    bool mDrag;
    bool mUserSizeSet =false;
    bool mDoReLayout = false;
    bool mCloseHeld = false;
    bool mResizing = false;
    bool mResizeAble = false;
    bool mCloseAble = false;
    bool mFullScreen = false;
    bool mNoDraw = false;

    std::function<void(const Vector2i &)> mCallbackUserResize;

    Vector2i mMinimumResizeSize = Vector2i(100,100);
    std::function<void(void)> mCallbackClose;
public:
    EIGEN_MAKE_ALIGNED_OPERATOR_NEW
};

NAMESPACE_END(nanogui)
