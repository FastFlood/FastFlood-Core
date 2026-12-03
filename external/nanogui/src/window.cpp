/*
    src/window.cpp -- Top-level window widget
    Extended to support optional close buttons, resize grips,
    cursor feedback, correct coordinate handling, and live relayout.
*/

#include <nanogui/window.h>
#include <nanogui/theme.h>
#include <nanogui/opengl.h>
#include <nanogui/screen.h>
#include <nanogui/layout.h>
#include <nanogui/serializer/core.h>
#include <functional>

NAMESPACE_BEGIN(nanogui)

Window::Window(Widget *parent, const std::string &title,
               bool no_draw, bool fullscreen)
    : Widget(parent),
      mTitle(title),
      mButtonPanel(nullptr),
      mModal(false),
      mDrag(false),
      mResizing(false),
      mResizeAble(false),
      mCloseAble(false),
      mNoDraw(no_draw),
      mFullScreen(fullscreen),
      mMinimumResizeSize(100, 100),
      mCloseHeld(false)
{
    if (mFullScreen)
        screen()->centerWindow(this);
}

void Window::setCallbackClose(std::function<void(void)> cb) {
    mCallbackClose = std::move(cb);
}

void Window::setCloseAble(bool x) {
    mCloseAble = x;
}

void Window::setResizeAble(bool y) {
    mResizeAble = y;
}

Vector2i Window::preferredSize(NVGcontext *ctx) const {
    if (mFullScreen)
        return screenconst()->size();

    if(mUserSizeSet)
    {
        return mSize;
    }

    if (mButtonPanel) mButtonPanel->setVisible(false);
    Vector2i result = Widget::preferredSize(ctx);
    if (mButtonPanel) mButtonPanel->setVisible(true);

    nvgFontSize(ctx, 18.0f);
    nvgFontFace(ctx, "sans-bold");
    float b[4];
    nvgTextBounds(ctx, 0, 0, mTitle.c_str(), nullptr, b);

    result = result.cwiseMax(Vector2i(
        int(b[2] - b[0]) + 20,
        int(b[3] - b[1])
    ));
    return result;
}

Vector2i Window::GetSizeForMainWidget()
{
    Vector2i CurrentSize = mSize;

    if (mFullScreen)
        CurrentSize =  screenconst()->size();

    return CurrentSize - Vector2i(0.0,50.0);
}

Widget *Window::buttonPanel() {
    if (!mButtonPanel) {
        mButtonPanel = new Widget(this);
        mButtonPanel->setLayout(
            new BoxLayout(Orientation::Horizontal, Alignment::Middle, 0, 4)
        );
    }
    return mButtonPanel;
}

void Window::performLayout(NVGcontext *ctx) {
    if (!mButtonPanel) {
        Widget::performLayout(ctx);
    } else {
        mButtonPanel->setVisible(false);
        Widget::performLayout(ctx);
        for (auto w : mButtonPanel->children()) {
            w->setFixedSize(Vector2i(22, 22));
            w->setFontSize(15);
        }
        mButtonPanel->setVisible(true);
        mButtonPanel->setSize(Vector2i(width(), 22));
        mButtonPanel->setPosition(Vector2i(
            width() - (mButtonPanel->preferredSize(ctx).x() + 5), 3
        ));
        mButtonPanel->performLayout(ctx);
    }
}

void Window::draw(NVGcontext *ctx) {

    if(mDoReLayout)
    {
        performLayout(ctx);
        mDoReLayout = false;
    }
    int ds = mTheme->mWindowDropShadowSize,
        cr = mTheme->mWindowCornerRadius,
        hh = mTheme->mWindowHeaderHeight;

    if (!mNoDraw) {
        nvgSave(ctx);
        nvgBeginPath(ctx);
        nvgRoundedRect(ctx,
            mPos.x(), mPos.y(),
            mSize.x(), mSize.y(), cr
        );
        nvgFillColor(ctx, mMouseFocus
            ? mTheme->mWindowFillFocused
            : mTheme->mWindowFillUnfocused);
        nvgFill(ctx);

        NVGpaint sh = nvgBoxGradient(
            ctx, mPos.x(), mPos.y(),
            mSize.x(), mSize.y(),
            cr*2, ds*2,
            mTheme->mDropShadow, mTheme->mTransparent
        );
        nvgBeginPath(ctx);
        nvgRect(ctx,
            mPos.x()-ds, mPos.y()-ds,
            mSize.x()+2*ds, mSize.y()+2*ds
        );
        nvgRoundedRect(ctx,
            mPos.x(), mPos.y(),
            mSize.x(), mSize.y(), cr
        );
        nvgPathWinding(ctx, NVG_HOLE);
        nvgFillPaint(ctx, sh);
        nvgFill(ctx);
        nvgRestore(ctx);

        if (mTheme->mFlat) {
            //flat style: a thin border around the window
            nvgBeginPath(ctx);
            nvgRoundedRect(ctx, mPos.x() + 0.5f, mPos.y() + 0.5f, mSize.x() - 1, mSize.y() - 1, cr);
            nvgStrokeColor(ctx, mTheme->mBorderSubtle);
            nvgStrokeWidth(ctx, 1.0f);
            nvgStroke(ctx);
        }

        // Header
        if (!mTitle.empty()) {
            NVGpaint hp = nvgLinearGradient(
                ctx, mPos.x(), mPos.y(),
                mPos.x(), mPos.y()+hh,
                mTheme->mWindowHeaderGradientTop,
                mTheme->mWindowHeaderGradientBot
            );
            nvgBeginPath(ctx);
            nvgRoundedRect(ctx,
                mPos.x(), mPos.y(),
                mSize.x(), hh, cr
            );
            nvgFillPaint(ctx, hp);
            nvgFill(ctx);

            // Seps
            nvgStrokeWidth(ctx, 1);
            nvgStrokeColor(ctx, mTheme->mWindowHeaderSepTop);
            nvgBeginPath(ctx);
            nvgMoveTo(ctx, mPos.x(), mPos.y()+hh-0.5f);
            nvgLineTo(ctx, mPos.x()+mSize.x(), mPos.y()+hh-0.5f);
            nvgStroke(ctx);

            nvgStrokeColor(ctx, mTheme->mWindowHeaderSepBot);
            nvgBeginPath(ctx);
            nvgMoveTo(ctx, mPos.x(), mPos.y()+hh+0.5f);
            nvgLineTo(ctx, mPos.x()+mSize.x(), mPos.y()+hh+0.5f);
            nvgStroke(ctx);

            // Title text
            if (mTheme->mFlat) {
                //flat style: left aligned title without shadow
                nvgFontSize(ctx, std::max(14.0f, hh * 0.55f));
                nvgFontFace(ctx, "sans-bold");
                nvgTextAlign(ctx, NVG_ALIGN_LEFT|NVG_ALIGN_MIDDLE);
                nvgFillColor(ctx, mTheme->mWindowTitleFocused);
                nvgText(ctx, mPos.x() + 14, mPos.y() + hh*0.5f, mTitle.c_str(), nullptr);
            } else {
            nvgFontSize(ctx, 18.0f);
            nvgFontFace(ctx, "sans-bold");
            nvgTextAlign(ctx, NVG_ALIGN_CENTER|NVG_ALIGN_MIDDLE);

            nvgFontBlur(ctx, 2);
            nvgFillColor(ctx, mTheme->mDropShadow);
            nvgText(ctx,
                mPos.x()+mSize.x()*0.5f,
                mPos.y()+hh*0.5f,
                mTitle.c_str(), nullptr
            );

            nvgFontBlur(ctx, 0);
            nvgFillColor(ctx,
                mFocused
                  ? mTheme->mWindowTitleFocused
                  : mTheme->mWindowTitleUnfocused
            );
            nvgText(ctx,
                mPos.x()+mSize.x()*0.5f,
                mPos.y()+hh*0.5f-1,
                mTitle.c_str(), nullptr
            );
            }
        }

        // Close button
        const int CSZ = 20;
        if (mCloseAble) {
            float bx = mPos.x() + mSize.x() - CSZ - 5;
            float by = mPos.y() + (hh - CSZ)*0.5f;
            if (!mTheme->mFlat) {
            nvgBeginPath(ctx);
            nvgRect(ctx, bx, by, CSZ, CSZ);
            nvgFillColor(ctx, nvgRGBA(255,50,50,255));
            nvgFill(ctx);
            }

            nvgStrokeColor(ctx, mTheme->mFlat ? NVGcolor(mTheme->mTextSecondary) : nvgRGBA(255,255,255,200));
            nvgStrokeWidth(ctx, 2);
            nvgBeginPath(ctx);
            nvgMoveTo(ctx, bx+4, by+4);
            nvgLineTo(ctx, bx+CSZ-4, by+CSZ-4);
            nvgMoveTo(ctx, bx+CSZ-4, by+4);
            nvgLineTo(ctx, bx+4, by+CSZ-4);
            nvgStroke(ctx);
        }

        // Resize grip
        const int GR = 16;
        if (mResizeAble) {
            float gx = mPos.x()+mSize.x()-GR-4;
            float gy = mPos.y()+mSize.y()-GR-4;
            nvgStrokeColor(ctx, mTheme->mWindowHeaderSepTop);
            nvgStrokeWidth(ctx, 1.5f);
            for (int i = 0; i < 3; i++) {
                nvgBeginPath(ctx);
                nvgMoveTo(ctx,
                    gx + i*5 + 2,
                    gy + GR - 2
                );
                nvgLineTo(ctx,
                    gx + GR - 2,
                    gy + i*5 + 2
                );
                nvgStroke(ctx);
            }
        }

        nvgRestore(ctx);
    }

    Widget::draw(ctx);
}

/// Change cursor based on hover
bool Window::mouseMotionEvent(const Vector2i &p, const Vector2i & /* rel */) {
    Vector2i winPos = position();
    Vector2i rel = p - winPos;
    int hh = mTheme->mWindowHeaderHeight;
    const int GR = 16;

    if (mResizeAble
        && rel.x() >= int(mSize.x()) - GR - 4
        && rel.y() >= int(mSize.y()) - GR - 4) {
        setCursor(Cursor::HResize);
    } else if (rel.y() < hh) {
        setCursor(Cursor::Arrow);
    } else {
        setCursor(Cursor::Arrow);
    }
    return false;
}

bool Window::mouseButtonEvent(const Vector2i &p, int button,
                              bool down, int /* modifiers */) {

    if (Widget::mouseButtonEvent(p, button, down, 0))
        return true;
    Vector2i winPos = position();
    Vector2i rel = p - winPos;
    if (button == GLFW_MOUSE_BUTTON_1) {


        int hh = mTheme->mWindowHeaderHeight;
        const int CSZ = 20, GR = 16;

        if (down) {


            // close box press
            if (mCloseAble
                && rel.x() >= int(mSize.x()) - CSZ - 5
                && rel.x() <= int(mSize.x()) - 5
                && rel.y() >= (hh - CSZ)/2
                && rel.y() <= (hh - CSZ)/2 + CSZ) {
                mCloseHeld = true;
                return true;
            }
            // resize grip press
            if (mResizeAble
                && rel.x() >= int(mSize.x()) - GR - 4
                && rel.y() >= int(mSize.y()) - GR - 4) {
                mResizing = true;
                return true;
            }
            // header drag
            if (rel.y() < hh) {
                mDrag = true;
                return true;
            }
        } else {
            // release: stop all modes
            mDrag = mResizing = false;
            if (mCloseHeld) {
                if (mCallbackClose)
                {
                    mCallbackClose();
                    dispose();
                }
                else
                {
                    dispose();
                }
            }
            mCloseHeld = false;
            return true;
        }
    }
    return false;
}

bool Window::mouseDragEvent(const Vector2i & /* p */,
                            const Vector2i &rel,
                            int button, int /* modifiers */) {
    if ((button & (1 << GLFW_MOUSE_BUTTON_1)) == 0)
        return false;

    if (mResizing) {
        Vector2i newSize = mSize + rel;
        newSize = newSize.cwiseMax(mMinimumResizeSize);
        Vector2i maxS = parent()->size() - position();
        newSize = newSize.cwiseMin(maxS);
        setSize(newSize);
        // immediately relayout
         if(mCallbackUserResize)
         {
              mCallbackUserResize(newSize);
              this->performLayout();
         }


        return true;
    } else if (mDrag) {
        mPos += rel;
        mPos = mPos.cwiseMax(Vector2i::Zero());
        mPos = mPos.cwiseMin(parent()->size() - mSize);
        return true;
    }
    return false;
}

bool Window::scrollEvent(const Vector2i &p, const Vector2f &rel) {
    Widget::scrollEvent(p, rel);
    return true;
}

void Window::refreshRelativePlacement() {
    /* Overridden in Popup */
}

void Window::dispose() {
    Widget *w = this;
    while (w->parent()) w = w->parent();
    static_cast<Screen *>(w)->disposeWindow(this);
}

void Window::setOnTop() {
    screen()->moveWindowToFront(this);
}

void Window::center() {
    Widget *w = this;
    while (w->parent()) w = w->parent();
    static_cast<Screen *>(w)->centerWindow(this);
}

void Window::save(Serializer &s) const {
    Widget::save(s);
    s.set("title", mTitle);
    s.set("modal", mModal);
}

bool Window::load(Serializer &s) {
    if (!Widget::load(s)) return false;
    if (!s.get("title", mTitle)) return false;
    if (!s.get("modal", mModal)) return false;
    mDrag = mResizing = mCloseHeld = false;
    return true;
}

NAMESPACE_END(nanogui)
