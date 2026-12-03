#include "closeableTabWidget.h"


bool nanogui::ClosableTabWidget::mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers){
    if (button == GLFW_MOUSE_BUTTON_1 && down && m_header) {
        // Determine the header’s position and size.
        Vector2i headerPos = m_header->absolutePosition();
        Vector2i headerSize = m_header->size();

        int tabCount = m_header->tabCount();
        if (tabCount > 0) {
            // For simplicity, assume the header’s width is divided equally among the tabs.
            int fixedTabWidth = headerSize.x() / tabCount;
            int closeButtonWidth = 20; // pixels (adjust as needed)
            for (int i = 0; i < tabCount; i++) {
                int tabX = headerPos.x() + i * fixedTabWidth;
                // Define the close–icon area as the rightmost closeButtonWidth pixels of the tab.
                nanogui::Rect closeRect(tabX + fixedTabWidth - closeButtonWidth,
                               headerPos.y(), closeButtonWidth, headerSize.y());
                if (closeRect.contains(p)) {
                    if (closeCallback)
                        closeCallback(i);
                    return true;
                }
            }
        }
    }
    // Otherwise, let the base TabWidget handle the event.
    return TabWidget::mouseButtonEvent(p, button, down, modifiers);
}
