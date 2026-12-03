#pragma once
/**
 * Splitter.h -- A custom NanoGUI widget that arranges child widgets side-by-side
 * (either horizontally or vertically) with draggable resize handles. Each panel
 * is assigned a relative size; dragging a handle re-distributes space between the
 * two adjacent panels. When a panel’s allocated size (in pixels) falls below a given
 * threshold, it is collapsed and a small extruding text label (for the left–most panel)
 * is drawn at about 75% of the widget’s height.
 *
 * Additional modifications in this version:
 *   - Child widgets are positioned relative to (0,0) so that the parent's transform
 *     (via nvgTranslate(mPos)) is applied only once. Mouse events are converted to local
 *     coordinates.
 *   - Each draggable handle shows three light-grey dots (vertically for horizontal, horizontally
 *     for vertical) to indicate draggability.
 *   - When a drag is started, a global GLFW cursor–position callback is installed to capture
 *     mouse–motion events until the drag finishes.
 *   - If the left–most panel is collapsed (its computed size is below mMinPanelSize), a small text
 *     label (by default "widget") extrudes from its left edge (only that panel gets such a label).
 *     Clicking the label expands the panel.
 *
 * Usage:
 *   // In your NanoGUI screen/window code:
 *   nanogui::Splitter *splitter = new nanogui::Splitter(parent, nanogui::Splitter::Horizontal);
 *   splitter->setPanelTitle(0, "Left Panel");
 *   splitter->setPanelTitle(1, "Right Panel");
 *   new nanogui::SomeWidget(splitter);
 *   new nanogui::AnotherWidget(splitter);
 *
 * (Adjust orientation, minimum panel size, and handle thickness via the constructor parameters.)
 */

#include <nanogui/nanogui.h>
#include <vector>
#include <string>
#include <algorithm>
#include <cmath>
#include <GLFW/glfw3.h>

namespace nanogui {

    /// A simple helper rectangle for hit–testing, in local coordinates.
    struct Rect {
        int x, y, w, h;
        inline Rect(){};
        Rect(int x, int y, int w, int h) : x(x), y(y), w(w), h(h) { }
        bool contains(const Vector2i &p) const {
            return (p.x() >= x && p.x() <= x + w &&
                    p.y() >= y && p.y() <= y + h);
        }
    };

    class Splitter : public Widget {
    public:
        /// Orientation for panel layout.
        enum Orientation {
            Horizontal,
            Vertical
        };

    protected:
        Orientation         mOrientation;    // Layout direction.
        std::vector<float>  mSizes;          // Relative (fractional) sizes for each panel.
        int                 mDraggedHandle;  // Index of the handle being dragged; -1 if none.
        float               mDragStartPos;   // Mouse coordinate (x or y) when dragging started.
        std::vector<float>  mInitialSizes;   // Copy of mSizes at the start of a drag.
        float               mHandleSize;     // Thickness (in pixels) of the draggable handle.
        float               mMinPanelSize;   // Minimum panel size (in pixels) before collapse.

        std::function<void(void)> mCallBackChange;
        // For collapsed panel labels.
        std::vector<bool>         mCollapsedPanels;    // One flag per panel.
        std::vector<Rect>         mPanelRects;         // Computed rectangle for each panel (local coordinates).
        std::vector<std::string>  mPanelTitles;        // Title for each panel; default "widget".
        const int TAB_SIZE = 4;                        // Fixed size for a collapsed panel.

        // --- Global mouse capture via GLFW callback ---
        inline static float sActiveSplitterRatio = 1.0;
        inline static Splitter* sActiveSplitter = nullptr;
        inline static GLFWcursorposfun sOldCursorPosCallback = nullptr;

        /**
         * Our static GLFW cursor position callback. When a drag is active (sActiveSplitter != nullptr),
         * this callback is invoked (even if the mouse is outside the splitter) and forwards the event.
         */
        static void splitterCursorPosCallback(GLFWwindow* window, double xpos, double ypos) {
            if (sActiveSplitter) {
                Vector2i p((int)(xpos/sActiveSplitterRatio), (int)(ypos/sActiveSplitterRatio));
                // Convert absolute to local coordinates.
                Vector2i local_p = p - sActiveSplitter->mPos;
                sActiveSplitter->mouseMotionEvent(local_p, Vector2i(0,0), GLFW_MOUSE_BUTTON_1, 0);
            }
            if (sOldCursorPosCallback)
                sOldCursorPosCallback(window, xpos, ypos);
        }

    public:
        /**
         * Constructor.
         *
         * @param parent         Parent widget.
         * @param orientation    Horizontal or Vertical layout.
         * @param minPanelSize   Minimum size in pixels for each panel (below which it collapses).
         * @param handleSize     Thickness (in pixels) of the draggable handle.
         */
        Splitter(Widget *parent, Orientation orientation,
                 float minPanelSize = 40.0f, float handleSize = 3.0f)
            : Widget(parent),
              mOrientation(orientation),
              mDraggedHandle(-1),
              mHandleSize(handleSize),
              mMinPanelSize(minPanelSize)
        {
            // Relative sizes will be initialized later in performLayout.
        }

        virtual ~Splitter();

        /**
         * Sets the title for a given panel (used for collapsed labels).
         */
        void setPanelTitle(int index, const std::string &title) {
            if (index < 0)
                return;
            if (index >= (int)mPanelTitles.size())
                mPanelTitles.resize(index + 1, "widget");
            mPanelTitles[index] = title;
        }

        inline void CloseSplitChild(int index)
        {

        }

        inline void SetOpenButton(int index, int index2)
        {

        }

        inline void setCallbackChange(std::function<void(void)> f)
        {
            mCallBackChange = f;
        }
        /**
         * performLayout() arranges the child widgets in the splitter’s local coordinate system.
         * Each child’s position is set relative to (0,0) so that the parent's transformation is applied only once.
         * If a panel’s computed size is below mMinPanelSize, it is marked as collapsed and given a fixed size of TAB_SIZE.
         */
        virtual void performLayout(NVGcontext *ctx) override {
            int numPanels = (int)children().size();
            if (numPanels == 0)
                return;


            // Ensure mSizes has an entry for every panel.
            if (mSizes.size() != (size_t)numPanels)
                mSizes.assign(numPanels, 1.0f / numPanels);

            // Ensure a title exists for every panel.
            if (mPanelTitles.size() < (size_t)numPanels)
                mPanelTitles.resize(numPanels, "widget");

            // Clear previous layout data.
            mPanelRects.clear();
            mCollapsedPanels.clear();

            // Total available space in the splitter's local coordinate system.
            int totalSize = (mOrientation == Horizontal ? mSize.x() : mSize.y());
            int totalHandleSize = (numPanels - 1) * mHandleSize;
            int availableForPanels = totalSize - totalHandleSize;

            int offset = 0;
            for (int i = 0; i < numPanels; i++) {
                int panelSize = (int)(mSizes[i] * availableForPanels);
                bool collapsed = false;
                if (panelSize < mMinPanelSize) {
                    collapsed = true;
                    panelSize = TAB_SIZE;  // Fixed size for collapsed panel.
                }
                mCollapsedPanels.push_back(collapsed);

                Rect r(0, 0, 0, 0);
                if (mOrientation == Horizontal) {
                    r = Rect(offset, 0, panelSize, mSize.y());
                    // Set child position relative to local coordinates.
                    children()[i]->setPosition(Vector2i(offset, 0));
                    children()[i]->setSize(Vector2i(panelSize, mSize.y()));
                    // Hide child widget if collapsed.
                    children()[i]->setVisible(!collapsed);
                } else {
                    r = Rect(0, offset, mSize.x(), panelSize);
                    children()[i]->setPosition(Vector2i(0, offset));
                    children()[i]->setSize(Vector2i(mSize.x(), panelSize));
                    children()[i]->setVisible(!collapsed);
                }
                mPanelRects.push_back(r);
                offset += panelSize;
                if (i < numPanels - 1)
                    offset += mHandleSize;
            }


            for (int i = 0; i < numPanels; i++) {
                children()[i]->performLayout(ctx);
            }
        }

        /**
         * draw() first draws the child widgets (using the inherited Widget::draw, which applies a translation by mPos),
         * then overlays the draggable handles (with three dots), and finally, if the left–most panel is collapsed,
         * draws a small extruding text label near its left edge.
         */
        virtual void draw(NVGcontext *ctx) override {
            //performLayout(ctx);

            // Draw children. (Widget::draw(ctx) will push a transform based on mPos.)
            Widget::draw(ctx);

            // All drawing hereafter is in the splitter’s local coordinate system.
            int numPanels = (int)children().size();
            if (numPanels < 2)
                return;

            // Draw handles.
            int totalSize = (mOrientation == Horizontal ? mSize.x() : mSize.y());
            int totalHandleSize = (numPanels - 1) * mHandleSize;
            int availableForPanels = totalSize - totalHandleSize;
            int offset = 0;
            for (int i = 0; i < numPanels - 1; i++) {
                int panelSize = (int)(mSizes[i] * availableForPanels);
                if (panelSize < mMinPanelSize)
                    panelSize = TAB_SIZE;
                offset += panelSize;

                if (mOrientation == Horizontal) {
                    int handleX = offset;
                    Rect handleRect(handleX, 0, mHandleSize, mSize.y());
                    nvgBeginPath(ctx);
                    nvgRect(ctx, handleRect.x, handleRect.y, handleRect.w, handleRect.h);
                    nvgFillColor(ctx, nvgRGBA(100, 100, 100, 255));
                    nvgFill(ctx);

                    // Draw three light-grey dots vertically.
                    float dotRadius = 1.5f;
                    int dotCount = 3;
                    float centerX = handleRect.x + mHandleSize / 2.0f;
                    float spacing = mSize.y() / float(21);
                    for (int j = 9; j <= 9 + dotCount; j++) {
                        float dotY = j * spacing;
                        nvgBeginPath(ctx);
                        nvgCircle(ctx, centerX, dotY, dotRadius);
                        nvgFillColor(ctx, nvgRGBA(200, 200, 200, 255));
                        nvgFill(ctx);
                    }
                } else {
                    int handleY = offset;
                    Rect handleRect(0, handleY, mSize.x(), mHandleSize);
                    nvgBeginPath(ctx);
                    nvgRect(ctx, handleRect.x, handleRect.y, handleRect.w, handleRect.h);
                    nvgFillColor(ctx, nvgRGBA(100, 100, 100, 255));
                    nvgFill(ctx);

                    // Draw three light-grey dots horizontally.
                    float dotRadius = 1.5f;
                    int dotCount = 3;
                    float centerY = handleRect.y + mHandleSize / 2.0f;
                    float spacing = mSize.x() / float(21);
                    for (int j = 9; j <= 9+dotCount; j++) {
                        float dotX = j * spacing;
                        nvgBeginPath(ctx);
                        nvgCircle(ctx, dotX, centerY, dotRadius);
                        nvgFillColor(ctx, nvgRGBA(200, 200, 200, 255));
                        nvgFill(ctx);
                    }
                }
                offset += mHandleSize;
            }

            // Draw extruding collapsed label for the left–most panel if it is collapsed.
            // (You can modify this logic if you want collapsed labels for other panels.)
            if (mOrientation == Horizontal && numPanels > 0 && mCollapsedPanels[0]) {
                Rect r = mPanelRects[0]; // For the left panel.
                // Define a small label rectangle that extrudes to the left.
                int labelWidth = 40, labelHeight = 20;
                // Position the label so that its right edge aligns with the left edge of the collapsed panel,
                // and its vertical center is at 75% of the panel height.
                int labelX = r.x - labelWidth; // extrude to the left.
                int labelY = (int)(r.y + r.h * 0.75f - labelHeight / 2.0f);
                nvgSave(ctx);
                nvgTextAlign(ctx, NVG_ALIGN_RIGHT | NVG_ALIGN_MIDDLE);
                nvgFontSize(ctx, 12);
                nvgFillColor(ctx, nvgRGBA(255, 255, 255, 255));
                nvgText(ctx, labelX, labelY + labelHeight/2, mPanelTitles[0].c_str(), nullptr);
                nvgRestore(ctx);
            }
        }

        /**
         * mouseButtonEvent() handles two things:
         * 1. If a collapsed label (for the left–most panel) is clicked, the panel is expanded.
         * 2. If a handle is clicked, a drag is started and our global GLFW cursor callback is installed
         *    to capture subsequent mouse–motion events.
         *
         * Note: The event coordinates are converted from absolute to local by subtracting mPos.
         */
        virtual bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override {
            // Convert absolute coordinates p to local coordinates.
            Vector2i local_p = p;
            if (button == GLFW_MOUSE_BUTTON_1) {
                if (down) {
                    int numPanels = (int)children().size();
                    if (numPanels < 2)
                        return Widget::mouseButtonEvent(p, button, down, modifiers);

                    // First, check if the click is on the collapsed label of the left–most panel.
                    if (mOrientation == Horizontal && numPanels > 0 && mCollapsedPanels[0]) {
                        // Define the label rectangle as in draw().
                        int labelWidth = 40, labelHeight = 20;
                        int labelX = mPanelRects[0].x - labelWidth;
                        int labelY = (int)(mPanelRects[0].y + mPanelRects[0].h * 0.75f - labelHeight / 2.0f);
                        Rect labelRect(labelX, labelY, labelWidth, labelHeight);
                        if (labelRect.contains(local_p)) {
                            // Expand this panel: give it 50% of available space, shrink others.
                            float totalOther = 0.0f;
                            for (int j = 0; j < numPanels; j++) {
                                if (j != 0)
                                    totalOther += mSizes[j];
                            }
                            mSizes[0] = 0.5f;
                            for (int j = 1; j < numPanels; j++) {
                                if (totalOther > 0)
                                    mSizes[j] = mSizes[j] / totalOther * 0.5f;
                            }
                            performLayout(screen()->nvgContext());
                            children()[0]->setVisible(true);
                            return true;
                        }
                    }

                    // Next, check if the click is on a handle.
                    int totalSize = (mOrientation == Horizontal ? mSize.x() : mSize.y());
                    int totalHandleSize = (numPanels - 1) * mHandleSize;
                    int availableForPanels = totalSize - totalHandleSize;
                    int offset = 0;
                    for (int i = 0; i < numPanels - 1; i++) {
                        int panelSize = (int)(mSizes[i] * availableForPanels);
                        if (panelSize < mMinPanelSize)
                            panelSize = TAB_SIZE;
                        offset += panelSize;
                        Rect handleRect(0, 0, 0, 0);
                        if (mOrientation == Horizontal) {
                            handleRect = Rect(offset, 0, mHandleSize, mSize.y());
                        } else {
                            handleRect = Rect(0, offset, mSize.x(), mHandleSize);
                        }
                        if (handleRect.contains(local_p)) {
                            mDraggedHandle = i;
                            mDragStartPos = (mOrientation == Horizontal ? local_p.x() : local_p.y());
                            mInitialSizes = mSizes; // Save initial proportions.
                            Screen *s = screen();
                            if (s && s->glfwWindow()) {
                                sActiveSplitter = this;
                                sOldCursorPosCallback = glfwSetCursorPosCallback(s->glfwWindow(), splitterCursorPosCallback);
                            }
                            return true;
                        }
                        offset += mHandleSize;
                    }
                } else {
                    // Mouse button released.
                    if (mDraggedHandle != -1) {
                        mDraggedHandle = -1;
                        Screen *s = screen();
                        if (s && s->glfwWindow()) {
                            glfwSetCursorPosCallback(s->glfwWindow(), sOldCursorPosCallback);
                            sOldCursorPosCallback = nullptr;
                        }
                        sActiveSplitter = nullptr;
                        return true;
                    }
                }
            }
            return Widget::mouseButtonEvent(p, button, down, modifiers);
        }

        /**
         * mouseMotionEvent() handles drag motion when a handle is being dragged.
         * Otherwise, it updates the mouse cursor when hovering over a handle.
         * Event coordinates are assumed to be in local coordinates.
         */
        virtual bool mouseMotionEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) override {

            sActiveSplitterRatio = screen()->pixelRatio();
            if (mDraggedHandle != -1) {

                int currentPos = (mOrientation == Horizontal ? p.x() : p.y());
                int delta = currentPos - (int)mDragStartPos;

                int numPanels = (int)children().size();
                int totalSize = (mOrientation == Horizontal ? mSize.x() : mSize.y());
                int totalHandleSize = (numPanels - 1) * mHandleSize;
                int availableForPanels = totalSize - totalHandleSize;
                float deltaFraction = (float)delta / (float)availableForPanels;

                // Compute new relative sizes for the two panels adjacent to the dragged handle.
                float newSize1 = mInitialSizes[mDraggedHandle] + deltaFraction;
                float newSize2 = mInitialSizes[mDraggedHandle + 1] - deltaFraction;
                float minFraction = mMinPanelSize / (float)availableForPanels;

                if (newSize1 < minFraction) {
                    newSize1 = 0;
                    newSize2 = mInitialSizes[mDraggedHandle] + mInitialSizes[mDraggedHandle + 1];
                } else if (newSize2 < minFraction) {
                    newSize2 = 0;
                    newSize1 = mInitialSizes[mDraggedHandle] + mInitialSizes[mDraggedHandle + 1];
                }

                mSizes[mDraggedHandle] = newSize1;
                mSizes[mDraggedHandle + 1] = newSize2;

                // Normalize sizes.
                float total = 0;
                for (float s : mSizes)
                    total += s;
                for (float &s : mSizes)
                    s /= total;

                performLayout(screen()->nvgContext());

                if(mCallBackChange)
                {
                    mCallBackChange();
                }
                return true;
            } else {
                // Update the cursor if not dragging.
                int numPanels = (int)children().size();
                bool overHandle = false;
                if (numPanels >= 2) {
                    int totalSize = (mOrientation == Horizontal ? mSize.x() : mSize.y());
                    int totalHandleSize = (numPanels - 1) * mHandleSize;
                    int availableForPanels = totalSize - totalHandleSize;
                    int offset = 0;
                    for (int i = 0; i < numPanels - 1; i++) {
                        int panelSize = (int)(mSizes[i] * availableForPanels);
                        if (panelSize < mMinPanelSize)
                            panelSize = TAB_SIZE;
                        offset += panelSize;
                        Rect handleRect(0,0,0,0);
                        if (mOrientation == Horizontal) {
                            handleRect = Rect(offset, 0, mHandleSize, mSize.y());
                       } else {
                            handleRect = Rect(0, offset, mSize.x(), mHandleSize);
                        }
                        if (handleRect.contains(p)) {
                            setCursor(mOrientation == Horizontal ? Cursor::HResize : Cursor::VResize);
                            overHandle = true;
                            break;
                        }
                        offset += mHandleSize;
                    }
                }
                if (!overHandle)
                    setCursor(Cursor::Arrow);
            }
            return Widget::mouseMotionEvent(p, rel, button, modifiers);
        }

        /**
         * When the mouse leaves the widget, reset the cursor.
         */
        virtual bool mouseEnterEvent(const Vector2i &p, bool enter) override {
            if (!enter)
                setCursor(Cursor::Arrow);
            return Widget::mouseEnterEvent(p, enter);
        }
    };

} // namespace nanogui
