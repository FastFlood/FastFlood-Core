#pragma once

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <nanogui/widget.h>
#include <string>
#include <vector>
#include <stack>
#include "tuple"
#include "textdocument.h"
#include <utility>
#include "syntaxhighlighter.h"
#include <memory>  // for std::shared_ptr
#include "../../scripting/scriptparser.h"
#include "autocompleter.h"


/// A small struct to hold your computed geometry so we do it once.
typedef struct ScrollGeometry {
    int lineHeight;
    int totalTextHeight;
    int totalTextWidth;
    bool needVScroll;
    bool needHScroll;
    int scrollbarThickness;
    int drawRegionWidth;
    int drawRegionHeight;
    float vBarX, vBarY, vBarW, vBarH;
    float hBarX, hBarY, hBarW, hBarH;
    float vThumbY, vBarHeight; // for vertical scrolling
    float hThumbX, hBarWidth;  // for horizontal scrolling
} ScrollGeometry;

namespace nanogui
{


class MultiLineTextBox : public Widget {
public:
    /// How to align the text in the text box.
    enum class Alignment {
        Left,
        Center,
        Right
    };

    MultiLineTextBox(Widget *parent, const std::string &value = "");

    void set_value(const std::string &value);
    Vector2i preferredSize(NVGcontext *ctx) const override;
    void draw(NVGcontext *ctx) override;
    bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override;
    bool keyboardEvent(int key, int scancode, int action, int modifiers) override;
    bool scrollEvent(const Vector2i &p, const Vector2f &rel) override;
    bool mouseDragEvent(const Vector2i &p,
                                const Vector2i &rel,
                                int button,
                                int modifiers) override;
    bool keyboardCharacterEvent(unsigned int code) override;

    void IndentSelection();
    void UnIndentSelection();
    void OpenSearchAndReplace();

    int getLineNumberMargin(NVGcontext *ctx);
    void select_all();
    void clear_selection();
    bool has_selection() const;
    std::string selected_text() const;
    void delete_selection();
    void move_cursor(int x, int y);
    void set_cursor_position(const TextDocument::Position &pos);
    void set_selection_start(const TextDocument::Position &pos);
    void set_selection_end(const TextDocument::Position &pos);
    TextDocument::Position cursor_position() const;
    TextDocument::Position position_to_cursor(const Vector2i &p);
    nanogui::Vector2i cursor_to_screen_position(const TextDocument::Position &cursor);
    ScrollGeometry recomputeGeometry(float sizex, float sizey);
    float measureTextWidth(const std::string &text, NVGcontext* ctx = nullptr);
    float measureLineSubstringWidth(const std::string &lineStr, size_t colCount, NVGcontext *ctx = nullptr);
    void ensureCursorVisible();
    void updateSyntaxHighlighter();
    /// set the size of the widget
    void setSize(const Vector2i &size) override {
        mSize = size;
    }

    std::function<void(void)> m_CBC;
    void setCallback(std::function<void(void)> f) {
        m_CBC = f;
    }

    // Create the output log box (read–only, no line numbers).
    void setEditable(bool x) {
        m_CanEdit = x;
    }
    void setShowLineNumbers(bool x) {
        m_DoLineNumbers = x;
    }
    /**
     * Returns the full text content as a single string.
     * Newlines are inserted between individual lines.
     */
    inline std::string value() const {
        return m_document.getText();
    }

    void replace_range(const TextDocument::Position &start,
                       const TextDocument::Position &end,
                       const std::string &newText) {
        m_document.replaceRange(start, end, newText);
        // Optionally update the cursor position and ensure visibility.
        set_cursor_position(end);
        ensureCursorVisible();
    }
    TextDocument::Position GetEndOfTextPosition();
    void AddText(std::string t);
    void AddLine(std::string line);
    bool GetIsScrollToBottom();
    void SetScrollToBottom();

    //--------------------------------------------------------------------------
    // New functions to set syntax highlighter, auto-completer, and tooltipper.
    // These functions store the provided components as member variables.
    inline void setSyntaxHighlighter(std::shared_ptr<SyntaxHighlighter> highlighter)
    {
        m_syntaxHighlighter = highlighter;
    }
    inline void setAutoCompleter(std::shared_ptr<AutocompleterI> autocompleter)
    {
        m_autocompleter = autocompleter;
    }
    inline void setToolTipper(std::shared_ptr<TextToolTipperI> tooltipper)
    {
        m_toolTipper = tooltipper;
    }
    inline std::shared_ptr<AutocompleterI>getAutoCompleter()
    {
        return m_autocompleter;
    }
    inline std::shared_ptr<TextToolTipperI> getToolTipper(){
        return m_toolTipper;
    }

    bool mouseMotionEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) override;

    //we override the regular tooltip functionality to improve placement within the widget
    void setTooltip(const std::string &tooltip) override;

    inline std::string GetText()
    {
        return m_document.getText();
    }
    void SetParserActive(bool x){m_Parse = x;}
private:


    bool m_Parse = false;
    NVGcontext* m_ctx = nullptr;

    TextDocument m_document;

    std::string m_tooltipText = "";
    Vector2i m_tooltipPos;
    bool m_CanEdit = true;
    float m_MarginTop = 0.0;
    float m_MarginLeft = 0.0;
    bool m_DoLineNumbers = true;
    Alignment mAlignment;
    TextDocument::Position m_cursor_pos;
    Vector2i mMouseDownPos;
    Vector2i m_last_click_pos;
    TextDocument::Position m_selection_start;
    TextDocument::Position m_selection_end;
    Vector2i m_scroll_offset;
    bool m_draggingVScroll = false;
    bool m_draggingHScroll = false;
    float m_scrollbarGrabX = 0;
    float m_scrollbarGrabY = 0;
    int m_max_lines;
    int m_max_columns;
    bool m_selecting;
    bool m_editable;
    double m_last_click_time;
    int m_preferred_column = -1;
    // for stable up/down movement
    TextDocument::Position m_cursor_pos_before_move;     // track cursor before arrow move
    void move_cursor_up(bool shiftHeld);
    void move_cursor_down(bool shiftHeld);

    //--------------------------------------------------------------------------
    // Member variables to hold the syntax highlighter, auto-completer, and tooltipper.
    std::shared_ptr<SyntaxHighlighter> m_syntaxHighlighter;
    std::shared_ptr<AutocompleterI> m_autocompleter;
    std::shared_ptr<TextToolTipperI> m_toolTipper;
};

} // namespace nanogui

#endif
