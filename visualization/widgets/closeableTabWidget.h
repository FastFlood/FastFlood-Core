#ifndef CLOSEABLETABWIDGET_H
#define CLOSEABLETABWIDGET_H

#include <nanogui/tabwidget.h>
#include <nanogui/tabheader.h>
#include <nanogui/opengl.h>  // For NVGcontext
#include <functional>
#include "splitterlayout.h"

namespace nanogui {

class ClosableTabWidget : public TabWidget {
public:
    /// The callback is invoked with the index of the tab whose close icon was clicked.
    std::function<void(int)> closeCallback;

    ClosableTabWidget(Widget *parent)
        : TabWidget(parent) {
        // After construction, try to locate the TabHeader among our children.
        for (Widget *child : children()) {
            if (TabHeader *th = dynamic_cast<TabHeader*>(child)) {
                m_header = th;
                break;
            }
        }
    }

    // Override mouseButtonEvent to intercept clicks in the close–icon region.
    virtual bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override;

    // Override draw() to overlay a close–icon on each tab.
    void draw(NVGcontext *ctx) override {
        // Let the normal TabWidget draw first.
        TabWidget::draw(ctx);
        if (!m_header) return;

        Vector2i headerPos = m_header->absolutePosition();
        Vector2i headerSize = m_header->size();
        int tabCount = m_header->tabCount();
        if (tabCount == 0) return;
        int fixedTabWidth = headerSize.x() / tabCount;
        int closeButtonWidth = 20;
        for (int i = 0; i < tabCount; i++) {
            int tabX = headerPos.x() + i * fixedTabWidth;
            int closeButtonX = tabX + fixedTabWidth - closeButtonWidth;
            int closeButtonY = headerPos.y();
            int closeButtonHeight = headerSize.y();

            // Draw a semi–transparent background for the close button.
            nvgBeginPath(ctx);
            nvgRect(ctx, closeButtonX, closeButtonY, closeButtonWidth, closeButtonHeight);
            nvgFillColor(ctx, Color(200, 50));  // adjust color/alpha as needed
            nvgFill(ctx);

            // Draw an “X” (using the Unicode multiplication sign) centered in the area.
            nvgFillColor(ctx, Color(255, 255));
            nvgFontSize(ctx, 16);
            nvgTextAlign(ctx, NVG_ALIGN_CENTER | NVG_ALIGN_MIDDLE);
            nvgText(ctx, closeButtonX + closeButtonWidth / 2, closeButtonY + closeButtonHeight / 2, "×", nullptr);
        }
    }

private:
    TabHeader *m_header = nullptr;
};

} // namespace nanogui


#endif // CLOSEABLETABWIDGET_H
