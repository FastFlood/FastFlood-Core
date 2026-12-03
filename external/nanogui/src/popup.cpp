/*
    src/popup.cpp -- Simple popup widget which is attached to another given
    window (can be nested)

    NanoGUI was developed by Wenzel Jakob <wenzel.jakob@epfl.ch>.
    The widget drawing code is based on the NanoVG demo application
    by Mikko Mononen.

    All rights reserved. Use of this source code is governed by a
    BSD-style license that can be found in the LICENSE.txt file.
*/

#include <nanogui/popup.h>
#include <nanogui/theme.h>
#include <nanogui/opengl.h>
#include <nanogui/serializer/core.h>
#include "iostream"

NAMESPACE_BEGIN(nanogui)

Popup::Popup(Widget *parent, Window *parentWindow)
    : Window(parent, ""), mParentWindow(parentWindow),
      mAnchorPos(Vector2i::Zero()), mAnchorHeight(30), mSide(Side::Right) {


}

void Popup::performLayout(NVGcontext *ctx) {
    if (mLayout || mChildren.size() != 1) {
        Widget::performLayout(ctx);
    } else {
        mChildren[0]->setPosition(Vector2i::Zero());
        mChildren[0]->setSize(mSize);
        mChildren[0]->performLayout(ctx);
    }
    if (mSide == Side::Left)
        mAnchorPos[0] -= size()[0];

    if (mSide == Side::Top)
        mAnchorPos[1] -= size()[1];

    if (mSide == Side::Bottom)
    {
        if(mAnchorWidget != nullptr)
        {
            mAnchorPos[1] += mAnchorWidget->position()[1] + 0.5*mAnchorWidget->size()[1];
        }else
        {
            mAnchorPos[1] -= parent()->size()[1];
        }
    }

    if (mSide == Side::Bottom || mSide == Side::Top)
    {
        if(mAnchorWidget != nullptr)
        {
            mAnchorPos[0] += mAnchorWidget->position()[0] + 0.5* mAnchorWidget->size()[0];
        }else
        {
            mAnchorPos[0] -= 0.5* parent()->size()[0];
        }
    }

}

void Popup::refreshRelativePlacement() {
    if(mDoActivePlacement)
    {
        mParentWindow->refreshRelativePlacement();
        mVisible &= mParentWindow->visibleRecursive();
        //if(mSide == Side::Right || mSide == Side::Left)
        {
            mPos = mParentWindow->position() + mAnchorPos - Vector2i(0, mAnchorHeight);
        }
    }

}

bool Popup::mouseButtonEventOutside(const Vector2i &p, int button, bool down, int modifiers) {

    //if clicked down outside of the current pupup, just remove the visibility, but do it in a callback, because
    //the parent widget might actrively be setting the visibility, so they should manage
    if(mCallBackClickedOutsideSet && down)
    {
        mCallBackClickedOutside();
    }

    for (auto it = mChildren.rbegin(); it != mChildren.rend(); ++it) {
        Widget *child = *it;
        child->mouseButtonEventOutside(p,button,down,modifiers);
    }


    return false;
}


void Popup::draw(NVGcontext* ctx) {
    refreshRelativePlacement();

    if (!mVisible)
        return;

    int ds = mTheme->mWindowDropShadowSize, cr = mTheme->mWindowCornerRadius;
    if ((mSide == Side::Bottom || mSide == Side::Top))
    {
        ds = ds/2.0;
    }
    nvgSave(ctx);
    nvgResetScissor(ctx);

    /* Draw a drop shadow */
    NVGpaint shadowPaint = nvgBoxGradient(
        ctx, mPos.x(), mPos.y(), mSize.x(), mSize.y(), cr*2, ds*2,
        mTheme->mDropShadow, mTheme->mTransparent);

    nvgBeginPath(ctx);
    nvgRect(ctx, mPos.x()-ds,mPos.y()-ds, mSize.x()+2*ds, mSize.y()+2*ds);
    nvgRoundedRect(ctx, mPos.x(), mPos.y(), mSize.x(), mSize.y(), cr);
    nvgPathWinding(ctx, NVG_HOLE);
    nvgFillPaint(ctx, shadowPaint);
    nvgFill(ctx);

    /* Draw window */
    nvgBeginPath(ctx);
    nvgRoundedRect(ctx, mPos.x(), mPos.y(), mSize.x(), mSize.y(), cr);

    Vector2i base = mPos + Vector2i(0, mAnchorHeight);
    int sign = -1;
    if (mSide == Side::Left) {
        base.x() += mSize.x();
        sign = 1;
    }
    if(mDoActivePlacement)
    {
        if (!(mSide == Side::Bottom || mSide == Side::Top) && mAnchorHeight != 0)
        {
            nvgMoveTo(ctx, base.x() + 15*sign, base.y());
            nvgLineTo(ctx, base.x() - 1*sign, base.y() - 15);
            nvgLineTo(ctx, base.x() - 1*sign, base.y() + 15);
        }
    }

    nvgFillColor(ctx, mTheme->mWindowPopup);
    nvgFill(ctx);
    nvgRestore(ctx);

    Widget::draw(ctx);
}

void Popup::save(Serializer &s) const {
    Window::save(s);
    s.set("anchorPos", mAnchorPos);
    s.set("anchorHeight", mAnchorHeight);
    s.set("side", mSide);
}

bool Popup::load(Serializer &s) {
    if (!Window::load(s)) return false;
    if (!s.get("anchorPos", mAnchorPos)) return false;
    if (!s.get("anchorHeight", mAnchorHeight)) return false;
    if (!s.get("side", mSide)) return false;
    return true;
}

NAMESPACE_END(nanogui)
