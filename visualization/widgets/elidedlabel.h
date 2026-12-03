#ifndef ELIDEDLABEL_H
#define ELIDEDLABEL_H

#include <nanogui/nanogui.h>
#include <string>
#include <algorithm>
namespace nanogui
{

class ElidedLabel : public nanogui::Label {
public:
    /// \brief Construct an elided label.
    ///
    /// \param parent  The parent widget.
    /// \param caption The text to display.
    /// \param font    The font to use.
    ElidedLabel(nanogui::Widget *parent,
                const std::string &caption = "Untitled",
                const std::string &font = "sans")
        : nanogui::Label(parent, caption, font),
          m_threshold(100) {}  // threshold in characters

    virtual ~ElidedLabel();

    /// Set the threshold (in characters) beyond which we force elision.
    void setThreshold(int threshold) { m_threshold = threshold; }
    int threshold() const { return m_threshold; }

    /// Draw the widget.
    virtual void draw(NVGcontext *ctx) override {
        nvgSave(ctx);

        // Let the base widget draw its background/border.
        nanogui::Widget::draw(ctx);

        // Set the font properties.
        nvgFontSize(ctx, mFontSize);
        nvgFontFace(ctx, mFont.c_str());
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);

        // Our candidate text is the widget’s caption.
        std::string text = mCaption;
        // Use the widget’s current width as available width.
        float availableWidth = mSize.x();

        // First, measure the full text width.
        float fullTextWidth = nvgTextBounds(ctx, 0, 0, text.c_str(), nullptr, nullptr);

        // If the text is short (and fits) we can display it without eliding.
        if (text.size() <= (size_t)m_threshold && fullTextWidth <= availableWidth) {
            nvgFillColor(ctx, mColor);
            nvgText(ctx, mPos.x() + 2, mPos.y() + 2, text.c_str(), nullptr);
            nvgRestore(ctx);
            return;
        }

        // Otherwise, we need to elide.
        // Our elision marker (you can change this if you prefer a different ellipsis).
        std::string ellipsis = "....";
        float ellipsisWidth = nvgTextBounds(ctx, 0, 0, ellipsis.c_str(), nullptr, nullptr);
        // Reserve space for the ellipsis.
        float allowedWidth = availableWidth - ellipsisWidth;

        if (allowedWidth <= 0) {
            // Not enough room for any characters.
            text = ellipsis;
        } else {
            // We wish to display at most m_threshold characters (even if more might fit)
            // and only if necessary (i.e. text.size() > m_threshold).
            int maxChars = std::min((int)m_threshold, (int)text.size());
            int bestTotalChars = 0, bestLeftCount = 0, bestRightCount = 0;
            // Try from maxChars down to 0 to find the maximum number of characters that fit.
            // We split them evenly between the beginning and the end.
            for (int total = maxChars; total >= 0; total--) {
                int leftCount = (total + 1) / 2;  // round up
                int rightCount = total - leftCount;
                std::string leftCandidate = text.substr(0, leftCount);
                std::string rightCandidate = (rightCount > 0) ? text.substr(text.size() - rightCount, rightCount) : "";
                float candidateWidth = nvgTextBounds(ctx, 0, 0, leftCandidate.c_str(), nullptr, nullptr) +
                                       nvgTextBounds(ctx, 0, 0, rightCandidate.c_str(), nullptr, nullptr);
                if (candidateWidth <= allowedWidth) {
                    bestTotalChars = total;
                    bestLeftCount = leftCount;
                    bestRightCount = rightCount;
                    break;  // Found the largest total that fits.
                }
            }
            if (bestTotalChars <= 0) {
                text = ellipsis;  // Fallback if even one character doesn't fit.
            } else {
                std::string leftPart = text.substr(0, bestLeftCount);
                std::string rightPart = (bestRightCount > 0) ? text.substr(text.size() - bestRightCount, bestRightCount) : "";
                text = leftPart + ellipsis + rightPart;
            }
        }

        // Draw the (possibly elided) text.
        nvgFillColor(ctx, mColor);
        // Draw at (mPos.x()+2, mPos.y()+2) so that the text is slightly inset.
        nvgText(ctx, mPos.x() + 2, mPos.y() + 2, text.c_str(), nullptr);

        nvgRestore(ctx);
    }

protected:
    int m_threshold;
};

}
#endif // ELIDEDLABEL_H
