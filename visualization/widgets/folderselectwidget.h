#ifndef FOLDERSELECTWIDGET_H
#define FOLDERSELECTWIDGET_H

#include <nanogui/nanogui.h>
#include <string>
#include <functional>
#include <algorithm>
#include "elidedlabel.h"
#include "../../util/platform/filedialog.h"
// If not already defined, define the folder icon.
// Replace ICON_FOLDER with the appropriate icon string for your project.
#ifndef ICON_FOLDER
#define ICON_FOLDER ENTYPO_ICON_FOLDER  // FontAwesome “folder” icon
#endif

namespace nanogui {

    /**
     * ElidedLabel is a simple subclass of nanogui::Label that
     * “elides” (shortens) its text in the middle if the string
     * is longer than a threshold number of characters or if its
     * rendered width exceeds the available widget width.
     *
     * In this implementation up to 5 characters from the beginning
     * are kept, followed by "....", and then as many trailing characters
     * as can fit.
     */
    /*class ElidedLabel : public Label {
    public:
        ElidedLabel(Widget *parent,
                    const std::string &caption = "Untitled",
                    const std::string &font = "sans")
            : Label(parent, caption, font), m_threshold(20) {}

        /// Set the maximum number of characters before elision is applied.
        void setThreshold(int threshold) { m_threshold = threshold; }
        int threshold() const { return m_threshold; }

        virtual void draw(NVGcontext *ctx) override {
            nvgSave(ctx);

            // Draw any background/border of the widget.
            Widget::draw(ctx);

            // Setup font and alignment.
            nvgFontSize(ctx, fontSize());
            nvgFontFace(ctx, font().data());
            nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);

            std::string text = mCaption;
            float availableWidth = mSize.x();
            float fullTextWidth = nvgTextBounds(ctx, 0, 0, text.c_str(), nullptr, nullptr);
            bool needElide = (text.size() > (size_t)m_threshold || fullTextWidth > availableWidth);

            if (needElide) {
                std::string ellipsis = "....";
                float ellipsisWidth = nvgTextBounds(ctx, 0, 0, ellipsis.c_str(), nullptr, nullptr);
                int leftCount = std::min(5, (int)text.size());
                while (leftCount > 0) {
                    std::string leftCandidate = text.substr(0, leftCount);
                    float leftWidth = nvgTextBounds(ctx, 0, 0, leftCandidate.c_str(), nullptr, nullptr);
                    if (leftWidth + ellipsisWidth <= availableWidth)
                        break;
                    leftCount--;
                }
                std::string leftPart = (leftCount > 0) ? text.substr(0, leftCount) : "";
                float leftWidth = nvgTextBounds(ctx, 0, 0, leftPart.c_str(), nullptr, nullptr);
                float remainingWidth = availableWidth - leftWidth - ellipsisWidth;
                int maxRight = text.size() - leftCount;
                int rightCount = 0;
                if (remainingWidth > 0 && maxRight > 0) {
                    // Use a binary search to find the maximum number of trailing characters that fit.
                    int lo = 0, hi = maxRight;
                    while (lo <= hi) {
                        int mid = (lo + hi) / 2;
                        std::string candidate = text.substr(text.size() - mid, mid);
                        float candidateWidth = nvgTextBounds(ctx, 0, 0, candidate.c_str(), nullptr, nullptr);
                        if (candidateWidth <= remainingWidth) {
                            rightCount = mid;
                            lo = mid + 1;
                        } else {
                            hi = mid - 1;
                        }
                    }
                }
                std::string rightPart = (rightCount > 0) ? text.substr(text.size() - rightCount, rightCount) : "";
                text = leftPart + ellipsis + rightPart;
            }

            nvgFillColor(ctx, mColor);
            // Draw the text; placing it at y == m_font_size provides a good approximation of baseline positioning.
            nvgText(ctx, 0, fontSize(), text.c_str(), nullptr);
            nvgRestore(ctx);
        }

    protected:
        int m_threshold;
    };*/

    /**
     * FolderSelectWidget is a composite widget that consists of a
     * button (with a folder icon) and an ElidedLabel that displays
     * the current folder.
     *
     * When the button is pressed a folder–select dialog is shown (via
     * NanoGUI’s file dialog function), starting at the current folder.
     *
     * You can set a callback to be notified when the user picks a folder.
     */
    class FolderSelectWidget : public Widget {
    public:
        using Callback = std::function<void(const std::string&)>;

        FolderSelectWidget(Widget *parent, const std::string &initialFolder = "")
            : Widget(parent), m_folder(initialFolder) {

            // Use a horizontal box layout with centered alignment.
            setLayout(new BoxLayout(Orientation::Horizontal, Alignment::Middle, 0, 5));

            // Create the button with the folder icon.
            mButton = new Button(this, "");
            mButton->setIcon(ICON_FOLDER);
            //mButton->setFixedSize(Vector2i(15, 15));
            mButton->setCallback([this]() { this->selectFolder(); });

            // Create the elided label to display the current folder.
            mLabel = new ElidedLabel(this, m_folder);
            //mLabel->setFixedHeight(30);
        }

        virtual ~FolderSelectWidget();
        /// Invoke the associated layout generator to properly place child widgets, if any
        void performLayout(NVGcontext *ctx) override
        {
            Widget::performLayout(ctx);

            mLabel->setSize(Vector2i(parent()->size().x()-mButton->size().x(),mLabel->size().y()));
        }


        /// Set a new folder path and update the label.
        void setFolder(const std::string &folder) {
            m_folder = folder;
            mLabel->setCaption(m_folder);
            if (mCallback)
                mCallback(m_folder);
        }

        /// Return the currently selected folder.
        const std::string &folder() const { return m_folder; }

        /// Set a callback that is called whenever the folder changes.
        void setCallback(Callback callback) { mCallback = callback; }

    protected:
        /// Called when the folder–select button is pressed.
        void selectFolder() {
            // Call NanoGUI’s file dialog to select a folder.
            // The dialog is expected to return the selected folder as a string.
            std::vector<std::string> selected = openFolderDialog();//file_dialog({{"", "Folders"}}, true,false);
            if (!selected.size() == 0) {
                setFolder(selected[0]);
            }
        }

    private:
        std::string m_folder;
        Button *mButton;
        ElidedLabel *mLabel;
        Callback mCallback;
    };

} // namespace nanogui

#endif // FOLDERSELECTWIDGET_H
