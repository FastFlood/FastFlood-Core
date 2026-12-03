#ifndef FILE_SELECT_WIDGET_HPP
#define FILE_SELECT_WIDGET_HPP

#include <nanogui/nanogui.h>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include "../../util/platform/filedialog.h"
#ifndef ICON_FILE
#define ICON_FILE ENTYPO_ICON_FOLDER  // FontAwesome “folder” icon
#endif
#include "elidedlabel.h"
namespace nanogui {

    /**
     * ElidedLabel is a simple subclass of nanogui::Label that
     * “elides” (shortens) its text in the middle if the text’s
     * character count exceeds a threshold or its rendered width is
     * larger than the available widget width.
     *
     * In this implementation up to 5 characters from the beginning are
     * kept, then "...." is inserted, and finally as many trailing characters
     * as will fit.
     */
    /*class ElidedLabel : public Label {
    public:
        /// Construct an elided label with the given caption and font.
        ElidedLabel(Widget *parent,
                    const std::string &caption = "Untitled",
                    const std::string &font = "sans")
            : Label(parent, caption, font), m_threshold(20) {}

        /// Set the maximum character count before elision is applied.
        void setThreshold(int threshold) { m_threshold = threshold; }
        int threshold() const { return m_threshold; }

        virtual void draw(NVGcontext *ctx) override {
            nvgSave(ctx);

            // Let the base widget draw any background/border.
            Widget::draw(ctx);

            // Set font parameters.
            nvgFontSize(ctx, m_font_size);
            nvgFontFace(ctx, m_font.c_str());
            nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_TOP);

            std::string text = m_caption;
            float availableWidth = m_size.x;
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
                    // Use binary search to compute the maximum number of trailing characters that fit.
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

            nvgFillColor(ctx, m_color);
            // Drawing at y == m_font_size approximates proper baseline positioning.
            nvgText(ctx, 0, m_font_size, text.c_str(), nullptr);

            nvgRestore(ctx);
        }

    protected:
        int m_threshold;
    };*/

    /**
     * FileSelectWidget is a composite widget consisting of a button (with an icon)
     * on the left and an ElidedLabel on the right that shows the currently selected file.
     *
     * You can specify:
     *  - an initial file (default is empty, meaning no file is set),
     *  - a file extension filter (with wildcards, default is "*.*"),
     *  - an icon for the button (default is a generic file icon).
     *
     * When the button is pressed, a file–select dialog is shown (via NanoGUI’s file_dialog)
     * starting at the current file.
     */
    class FileSelectWidget : public Widget {
    public:
        using Callback = std::function<void(const std::string&)>;

        /**
         * Construct a FileSelectWidget.
         *
         * @param parent       The parent widget.
         * @param initialFile  The starting file path (default is empty).
         * @param filter       The file extension hint (with wildcards, default is "*.*").
         * @param icon         The icon for the select button (default is a generic file icon).
         */
        FileSelectWidget(Widget *parent,
                         const std::string &initialFile = "",
                         const std::string &filter = "*.*",
                         const int &icon = ICON_FILE)
            : Widget(parent), m_file(initialFile), m_filter(filter) {

            // Use a horizontal box layout with centered alignment.
            setLayout(new BoxLayout(Orientation::Horizontal, Alignment::Middle, 0, 5));

            // Create the button with the specified icon.
            mButton = new Button(this, "");
            mButton->setIcon(icon);
            //mButton->setFixedSize(Vector2i(30, 30));
            mButton->setCallback([this]() { this->selectFile(); });

            // Create the elided label.
            // If no file is set, display a placeholder such as "No file selected".
            std::string labelText = m_file.empty() ? "No file selected" : m_file;
            mLabel = new ElidedLabel(this, labelText);
            //mLabel->setFixedHeight(30);
        }

        virtual ~FileSelectWidget();

        /// Set a new file path and update the label.
        void setFile(const std::string &file) {
            m_file = file;
            mLabel->setCaption(m_file.empty() ? "No file selected" : m_file);
            if (mCallback)
                mCallback(m_file);
        }

        /// Return the currently selected file.
        const std::string &file() const { return m_file; }

        /// Set the file extension filter string (with wildcards).
        void setFilter(const std::string &filter) { m_filter = filter; }
        const std::string &filter() const { return m_filter; }

        /// Set a callback to be notified whenever the file changes.
        void setCallback(Callback callback) { mCallback = callback; }

    protected:
        /// Called when the file–select button is pressed.
        void selectFile() {
            // Prepare a vector of file type filters.
            // The file_dialog takes a vector of pairs where the first element is the wildcard
            // (e.g., "*.txt") and the second element is a human–readable description.
            std::vector<std::pair<std::string, std::string>> filetypes;
            filetypes.push_back(std::make_pair(m_filter, "Files"));

            // Call NanoGUI’s file_dialog. The second parameter (false) indicates that
            // we are selecting a file (not saving).
            std::vector<std::string> selectedall = file_dialog(filetypes, false,false);
            if(selectedall.size()>0)
            {
                if (!selectedall[0].empty()) {
                setFile(selectedall[0]);
                }
            }
        }

    private:
        std::string m_file;     // Currently selected file (empty if unset)
        std::string m_filter;   // File extension filter (with wildcards)
        Button *mButton;
        ElidedLabel *mLabel;
        Callback mCallback;
    };

} // namespace nanogui

#endif // FILE_SELECT_WIDGET_HPP
