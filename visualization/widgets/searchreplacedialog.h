// FindReplaceDialog.h
#ifndef FIND_REPLACE_DIALOG_H
#define FIND_REPLACE_DIALOG_H

#include <nanogui/nanogui.h>
#include <string>
#include <sstream>
#include <regex>
#include "multilinetextbox.h"

namespace nanogui {

class FindReplaceDialog : public Window {
public:
    /**
     * Constructor.
     * @param parent The parent widget (e.g., a window or screen) to attach this dialog to.
     * @param textBox The MultiLineTextBox widget to operate on.
     */
    FindReplaceDialog(Widget *parent, MultiLineTextBox *textBox)
        : Window(parent, "Find and Replace"),
          m_textBox(textBox),
          m_currentSearchIndex(std::string::npos),
          m_currentMatchLength(0)
    {
        // Use a GroupLayout for vertical stacking.
        setLayout(new GroupLayout());

        // --- Top Row: Regex checkbox ---
        m_regexCheckBox = new CheckBox(this, "Regex");
        m_regexCheckBox->setChecked(false);

        // --- Search and Replace Input Fields ---
        // Search text
        new Label(this, "Search for:", "sans-bold");
        m_searchBox = new TextBox(this);
        m_searchBox->setEditable(true);
        m_searchBox->setFixedSize(Vector2i(300, 20));

        // Replace text
        new Label(this, "Replace with:", "sans-bold");
        m_replaceBox = new TextBox(this);
        m_replaceBox->setEditable(true);
        m_replaceBox->setFixedSize(Vector2i(300, 20));

        // --- Initialize search text from clipboard or selection ---
        std::string clipText = screen()->GetClipBoardText();
        if (!clipText.empty()) {
            m_searchBox->setValue(clipText);
        } else if (!m_textBox->selected_text().empty()) {
            m_searchBox->setValue(m_textBox->selected_text());
        } else {
            m_searchBox->setValue("");
        }
        // Always start with an empty replacement string.
        m_replaceBox->setValue("");

        // --- Button Row: Place buttons side by side ---
        Widget *buttonRow = new Widget(this);
        buttonRow->setLayout(new BoxLayout(Orientation::Horizontal, Alignment::Middle, 5, 5));

        Button *searchButton = new Button(buttonRow, "Search");
        searchButton->setCallback([this]() {
            doSearch(0);
        });

        Button *nextButton = new Button(buttonRow, "Goto Next");
        nextButton->setCallback([this]() {
            size_t nextStart = (m_currentSearchIndex != std::string::npos)
                                   ? m_currentSearchIndex + (m_regexCheckBox->checked() ? m_currentMatchLength : m_searchBox->value().size())
                                   : 0;
            doSearch(nextStart);
        });

        Button *replaceNextButton = new Button(buttonRow, "Replace and Next");
        replaceNextButton->setCallback([this]() {
            doReplaceAndNext();
        });

        Button *replaceAllButton = new Button(buttonRow, "Replace All");
        replaceAllButton->setCallback([this]() {
            doReplaceAll();
        });

        // --- Bottom Row: Close Button ---
        Widget *closeRow = new Widget(this);
        // Align the close button to the right.
        closeRow->setLayout(new BoxLayout(Orientation::Horizontal, nanogui::Alignment::Maximum, 0, 5));
        Button *closeButton = new Button(closeRow, "Close");
        closeButton->setBackgroundColor(Color(255, 80, 80, 255)); // red-ish background
        closeButton->setCallback([this]() {
            setVisible(false);
        });

        // Center the dialog on the screen.
        // (We assume parent->screen() returns the Screen pointer.)
        Vector2i screenSize = parent->screen()->size();
        // Let performLayout update the sizes first.
        performLayout(screen()->GetNVGContext());
        Vector2i dialogSize = this->preferredSize(parent->screen()->nvgContext());
        setPosition(Vector2i((screenSize.x() - dialogSize.x()) / 2,
                             (screenSize.y() - dialogSize.y()) / 2));
    }

    /**
     * Static helper to open the dialog.
     * @param parent The parent widget.
     * @param textBox The MultiLineTextBox to operate on.
     */
    static void OpenFindAndReplaceDialog(Widget *parent, MultiLineTextBox *textBox) {
        new FindReplaceDialog(parent, textBox);
        parent->performLayout(parent->screen()->GetNVGContext());
    }

private:
    // Pointer to the MultiLineTextBox widget (which holds the document text).
    MultiLineTextBox *m_textBox;

    // Widgets for search and replacement input.
    TextBox *m_searchBox;
    TextBox *m_replaceBox;
    CheckBox *m_regexCheckBox;

    // The current match's starting index and its length.
    size_t m_currentSearchIndex;
    size_t m_currentMatchLength;

    /**
     * Converts an absolute index in the text (with '\n' as line breaks)
     * to a (line, column) position using a simple line-by-line scan.
     */
    TextDocument::Position indexToPosition(const std::string &text, size_t index) {
        size_t line = 0, col = 0;
        size_t currentIndex = 0;
        std::istringstream iss(text);
        std::string lineStr;
        while (std::getline(iss, lineStr)) {
            if (currentIndex + lineStr.size() >= index) {
                col = index - currentIndex;
                break;
            }
            currentIndex += lineStr.size() + 1; // +1 for newline character
            ++line;
        }
        return TextDocument::Position(line, col);
    }

    /**
     * Highlights the found match by updating the selection and cursor position
     * of the MultiLineTextBox.
     */
    void highlightMatch(size_t index, size_t length) {
        std::string text = m_textBox->value();
        TextDocument::Position posStart = indexToPosition(text, index);
        TextDocument::Position posEnd = indexToPosition(text, index + length);
        m_textBox->set_selection_start(posStart);
        m_textBox->set_selection_end(posEnd);
        m_textBox->set_cursor_position(posEnd);
        m_textBox->ensureCursorVisible();
    }

    /**
     * Searches for the search term (or regex pattern) starting from startPos.
     * If found, highlights the match.
     */
    void doSearch(size_t startPos) {
        std::string searchTerm = m_searchBox->value();
        std::string text = m_textBox->value();
        if (searchTerm.empty())
            return;
        if (m_regexCheckBox->checked()) {
            try {
                std::regex rx(searchTerm);
                std::smatch match;
                std::string searchArea = text.substr(startPos);
                if (std::regex_search(searchArea, match, rx)) {
                    m_currentSearchIndex = startPos + match.position();
                    m_currentMatchLength = match.length();
                    highlightMatch(m_currentSearchIndex, m_currentMatchLength);
                } else {
                    m_currentSearchIndex = std::string::npos;
                }
            } catch (std::regex_error &) {
                // Optionally handle regex errors.
            }
        } else {
            size_t pos = text.find(searchTerm, startPos);
            if (pos != std::string::npos) {
                m_currentSearchIndex = pos;
                m_currentMatchLength = searchTerm.size();
                highlightMatch(pos, m_currentMatchLength);
            } else {
                m_currentSearchIndex = std::string::npos;
            }
        }
    }

    /**
     * Replaces the currently highlighted match with the replacement text using a granular edit,
     * then searches for the next occurrence.
     */
    void doReplaceAndNext() {
        if (m_currentSearchIndex == std::string::npos)
            return;
        std::string text = m_textBox->value();
        std::string replaceTerm = m_replaceBox->value();
        TextDocument::Position posStart = indexToPosition(text, m_currentSearchIndex);
        TextDocument::Position posEnd = indexToPosition(text, m_currentSearchIndex + m_currentMatchLength);
        m_textBox->replace_range(posStart, posEnd, replaceTerm);
        size_t newStart = m_currentSearchIndex + replaceTerm.size();
        doSearch(newStart);
    }

    /**
     * Replaces all occurrences of the search term (or regex pattern) with the replacement text using granular edits.
     */
    void doReplaceAll() {
        std::string searchTerm = m_searchBox->value();
        std::string replaceTerm = m_replaceBox->value();
        if (searchTerm.empty())
            return;
        size_t pos = 0;
        while (true) {
            std::string text = m_textBox->value();
            if (m_regexCheckBox->checked()) {
                try {
                    std::regex rx(searchTerm);
                    std::smatch match;
                    std::string searchArea = text.substr(pos);
                    if (!std::regex_search(searchArea, match, rx))
                        break;
                    size_t matchPos = pos + match.position();
                    size_t matchLen = match.length();
                    TextDocument::Position posStart = indexToPosition(text, matchPos);
                    TextDocument::Position posEnd = indexToPosition(text, matchPos + matchLen);
                    m_textBox->replace_range(posStart, posEnd, replaceTerm);
                    pos = matchPos + replaceTerm.size();
                } catch (std::regex_error &) {
                    break;
                }
            } else {
                size_t matchPos = text.find(searchTerm, pos);
                if (matchPos == std::string::npos)
                    break;
                TextDocument::Position posStart = indexToPosition(text, matchPos);
                TextDocument::Position posEnd = indexToPosition(text, matchPos + searchTerm.size());
                m_textBox->replace_range(posStart, posEnd, replaceTerm);
                pos = matchPos + replaceTerm.size();
            }
        }
        m_currentSearchIndex = std::string::npos;
    }
};

} // namespace nanogui

#endif // FIND_REPLACE_DIALOG_H
