#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <set>
#include "multilinetextbox.h"
#include "../external/nanovg/nanovg.h"
#include "../external/nanogui/screen.h"
#include "../external/nanogui/theme.h"
#include "../external/nanogui/opengl.h"
#include "../external/nanogui/window.h"
#include <iostream>
#include <chrono>
#include <cmath>
#include "searchreplacedialog.h"
#include "listwidget.h"
#include <unordered_map>
#include <sstream>
#include <cctype>

//------------------------------------------------------------------------------
// Function: getNextLineIndent
//
// Description:
//   Determines the indentation (whitespace string) for a new line based on the
//   previous and current line text. The function uses the following rules:
//     - The base indentation is taken from the leading whitespace of the previous line.
//     - If the last non-whitespace character of the previous line is an opening brace
//       '{' or parenthesis '(' (and is outside any quotation marks), one indent level
//       (4 spaces) is added.
//     - If the last non-whitespace character of the previous line is a closing brace
//       '}' or parenthesis ')' (outside quotes), the indent is decreased by one level.
//     - Similarly, if the first non-whitespace character of the current line is a closing
//       brace or parenthesis (and is outside quotes), the indent is decreased.
//   The function uses helper lambdas to detect if a character is outside quoted text.
//
// Parameters:
//   prevLine    - The full text of the previous line.
//   currentLine - The full text of the current line (this is checked for a leading
//                 closing token).
//
// Returns:
//   A std::string containing the appropriate amount of leading whitespace (indentation)
//   to be added to the new line.
//------------------------------------------------------------------------------
std::string getAdjustedIndent(const std::string& currentLine) {
    // Determine base indentation: count leading whitespace characters.
    size_t baseIndentCount = 0;
    while (baseIndentCount < currentLine.size() &&
           std::isspace(static_cast<unsigned char>(currentLine[baseIndentCount])))
    {
        ++baseIndentCount;
    }
    int baseIndent = static_cast<int>(baseIndentCount);
    const int indentStep = 4;  // One indent level is 4 spaces.

    // Count the net balance of non-quoted brackets.
    int balance = 0;
    bool inDoubleQuote = false;
    bool inSingleQuote = false;
    for (size_t i = 0; i < currentLine.size(); ++i) {

        char c = currentLine[i];
        // Toggle quote status if not escaped.
        if (c == '"' && !inSingleQuote) {
            if (i == 0 || currentLine[i - 1] != '\\')
                inDoubleQuote = !inDoubleQuote;
        } else if (c == '\'' && !inDoubleQuote) {
            if (i == 0 || currentLine[i - 1] != '\\')
                inSingleQuote = !inSingleQuote;
        }
        // Only count brackets if we're outside of any quotes.
        else if (!inDoubleQuote && !inSingleQuote) {
            if (c == '{' || c == '(') {
                ++balance;
            } else if (c == '}' || c == ')') {
                --balance;
            }
        }
    }

    // Adjust the base indentation based on the bracket balance.
    int newIndent = baseIndent;
    if (balance > 0)
        newIndent += indentStep;
    else if (balance < 0)
        newIndent = std::max(0, newIndent - indentStep);

    return std::string(newIndent, ' ');
}


namespace nanogui {

//------------------------------------------------------------------------------
// Static map to hold auto–complete popup widgets per MultiLineTextBox instance.
namespace {
    std::unordered_map<MultiLineTextBox*, ListWidget*> s_autoCompletePopups;
}

//------------------------------------------------------------------------------
// setTooltip: Stores the tooltip text and (if non–empty) the tooltip position.
// (Ensure that m_tooltipText and m_tooltipPos are declared as private members in the header.)
void MultiLineTextBox::setTooltip(const std::string &tooltip) {
    std::cout << "Set ToolTip " << tooltip <<std::endl;
    m_tooltipText = tooltip;

    if (!tooltip.empty()) {
        // Set tooltip position to the current cursor screen position.
        m_tooltipPos = cursor_to_screen_position(m_cursor_pos);
    }
}

//------------------------------------------------------------------------------
// Helper: Updates the syntax highlighter with the current document lines.
void MultiLineTextBox::updateSyntaxHighlighter() {
    if (m_syntaxHighlighter) {
        size_t totalLines = m_document.lines().size();
        m_syntaxHighlighter->SetLineCount(totalLines);
        m_syntaxHighlighter->AddHighlightForLines(0, totalLines - 1, m_document.lines());
    }
}

//------------------------------------------------------------------------------
// getLineNumberMargin: Returns extra margin (in pixels) needed for line numbers.
int MultiLineTextBox::getLineNumberMargin(NVGcontext *ctx) {
    if (!m_DoLineNumbers)
        return 0;
    int numLines = m_document.lines().size();
    int digits = (numLines > 0) ? (int)std::log10(numLines) + 1 : 1;
    std::string maxLineStr(digits, '9');
    return (int)measureTextWidth(maxLineStr, ctx) + (int)fontSize();
}

//------------------------------------------------------------------------------
// Constructor: Initializes member variables and sets the text value.
MultiLineTextBox::MultiLineTextBox(Widget *parent, const std::string &value)
    : Widget(parent), m_cursor_pos(0, 0),
      m_selection_start(-1, -1), m_selection_end(-1, -1),
      m_scroll_offset(0, 0), m_max_lines(10), m_max_columns(40),
      m_selecting(false), m_editable(true), m_last_click_time(0),
      m_MarginTop(5), m_MarginLeft(5), m_DoLineNumbers(true), mAlignment(Alignment::Left)
{
    set_value(value);
    this->mTheme->mTextColor = nanogui::Color(230,230,230,255);

    //track shifted and changed lines to update the highlighter data structure

    //this one is always called first
    this->m_document.SetCallBackLineCountChange([this](size_t count)
    {
        if (m_syntaxHighlighter) {
            m_syntaxHighlighter->SetLineCount(count);
        }
    });

    //this one is allways called third
    this->m_document.SetCallBackLineChanged([this](size_t begin, size_t end, int shift, size_t shift_begin, size_t shift_end){


        if (m_syntaxHighlighter) {
            //shift the existing ones first
            m_syntaxHighlighter->ShiftForLines(shift_begin,m_document.getLineCount(),shift);

            std::pair<size_t, size_t> range_impact = std::make_pair<size_t,size_t>(0,0);
            for(size_t i = begin; i < end+1; i++)
            {
                if(i == begin)
                {
                    range_impact = m_syntaxHighlighter->SetLineChanged(i);
                }else
                {
                    std::pair<size_t, size_t> range_impacti = m_syntaxHighlighter->SetLineChanged(i);
                    size_t newmin = std::min(range_impact.first,range_impacti.first);
                    size_t newmax = std::max(range_impact.second,range_impacti.second);
                    range_impact.first = newmin;
                    range_impact.second = newmax;
                }
            }
            //already done by setLineChanged(i)
            //m_syntaxHighlighter->RemoveForLines(range_impact.first,range_impact.second);

            //start a new task to supplement the missing highlights for the changed range
            m_syntaxHighlighter->AddHighlightForLines(range_impact.first,range_impact.second,m_document.GetLines());
        }
    });


    //now deal with the angescript parser


}

//------------------------------------------------------------------------------
// measureTextWidth: Returns the pixel width of the given text using the NVG context.
float MultiLineTextBox::measureTextWidth(const std::string &text, NVGcontext* ctx) {
    if (ctx != nullptr)
        m_ctx = ctx;
    if (m_ctx != nullptr) {
        if (text.empty()) return 0.f;
        float bounds[4];
        nvgFontFace(m_ctx, "mono");
        nvgTextBounds(m_ctx, 0.f, 0.f, text.c_str(), nullptr, bounds);
        return bounds[2] - bounds[0];
    } else {
        return text.size() * ((float)(fontSize()));
    }
}

//------------------------------------------------------------------------------
// measureLineSubstringWidth: Measures width of the substring (up to colCount) of a line.
float MultiLineTextBox::measureLineSubstringWidth(const std::string &lineStr, size_t colCount, NVGcontext *ctx) {
    if (ctx != nullptr)
        m_ctx = ctx;
    if (m_ctx != nullptr) {
        if (colCount > lineStr.size())
        {
            colCount = lineStr.size();
        }
        std::string sub = lineStr.substr(0, colCount);
        float bounds[4] = { 0, 0, 0, 0 };
        nvgFontSize(m_ctx, fontSize());
        nvgFontFace(m_ctx, "mono");
        nvgTextBounds(m_ctx, 0.0f, 0.0f, sub.c_str(), nullptr, bounds);
        return bounds[2] - bounds[0];
    } else {
        return std::min(colCount, lineStr.size()) * ((float)(fontSize()));
    }
}

//------------------------------------------------------------------------------
// preferredSize: Returns a rough preferred size for the widget.
Vector2i MultiLineTextBox::preferredSize(NVGcontext *ctx) const {
    return Vector2i(m_max_columns * ((float)(fontSize())), m_max_lines * 20);
}

//------------------------------------------------------------------------------
// recomputeGeometry: Computes text and scrollbar geometry based on the current size.
ScrollGeometry MultiLineTextBox::recomputeGeometry(float sizex, float sizey) {
    ScrollGeometry geo;
    geo.lineHeight = fontSize() + 4;
    geo.totalTextHeight = (int)m_document.lines().size() * geo.lineHeight + 10;
    int maxLineWidth = 0;
    for (auto &line : m_document.lines())
        maxLineWidth = std::max<int>(maxLineWidth, (int)line.size());
    geo.totalTextWidth = maxLineWidth * ((float)(fontSize())) + 10;
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(m_ctx);
    int availableWidth  = sizex - leftMargin - lineNumMargin;
    int availableHeight = sizey - m_MarginTop;
    geo.needVScroll = (geo.totalTextHeight > availableHeight);
    geo.needHScroll = (geo.totalTextWidth > availableWidth);
    geo.scrollbarThickness = 12;
    geo.drawRegionWidth = availableWidth - (geo.needVScroll ? geo.scrollbarThickness : 0);
    geo.drawRegionHeight = availableHeight - (geo.needHScroll ? geo.scrollbarThickness : 0);
    geo.vBarX = mPos.x() + sizex - geo.scrollbarThickness;
    geo.vBarY = mPos.y() + m_MarginTop;
    geo.vBarW = ((float)(fontSize()));
    geo.vBarH = (float)geo.drawRegionHeight - ((float)(fontSize()));
    geo.vBarHeight = (float)geo.drawRegionHeight * std::min(1.0f, (float)geo.drawRegionHeight / (float)geo.totalTextHeight);
    float thumbRange = geo.vBarH - geo.vBarHeight;
    float ratio = (geo.totalTextHeight > geo.drawRegionHeight) ?
                  ((float)m_scroll_offset.y() / (float)(geo.totalTextHeight - geo.drawRegionHeight)) : 0.f;
    geo.vThumbY = geo.vBarY + thumbRange * ratio;
    if (geo.vBarHeight < 4) geo.vBarHeight = 4;
    geo.hBarX = mPos.x() + leftMargin + lineNumMargin;
    geo.hBarY = mPos.y() + m_MarginTop + geo.drawRegionHeight;
    geo.hBarW = (float)geo.drawRegionWidth - ((float)(fontSize()));
    geo.hBarH = ((float)(fontSize()));
    geo.hBarWidth = (float)geo.drawRegionWidth * std::min(1.0f, (float)geo.drawRegionWidth / (float)geo.totalTextWidth);
    float hThumbRange = geo.hBarW - geo.hBarWidth;
    ratio = (geo.totalTextWidth > geo.drawRegionWidth) ?
            ((float)m_scroll_offset.x() / (float)(geo.totalTextWidth - geo.drawRegionWidth)) : 0.f;
    geo.hThumbX = geo.hBarX + hThumbRange * ratio;
    return geo;
}

//------------------------------------------------------------------------------
// ensureCursorVisible: Adjusts scroll offsets so that the text cursor is visible.
void MultiLineTextBox::ensureCursorVisible() {
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(m_ctx);
    int textStartX = mPos.x() + leftMargin + lineNumMargin;
    int textStartY = mPos.y() + m_MarginTop;
    int availableWidth  = mSize.x() - leftMargin - lineNumMargin;
    int availableHeight = mSize.y() - m_MarginTop;
    if(mSize.x() > 1 && mSize.y() > 1) {
        Vector2i screenPos = cursor_to_screen_position(m_cursor_pos);
        if (screenPos.x() < textStartX) {
            m_scroll_offset.x() -= (textStartX - screenPos.x());
            if (m_scroll_offset.x() < 0) m_scroll_offset.x() = 0;
        } else if (screenPos.x() > textStartX + availableWidth) {
            m_scroll_offset.x() += (screenPos.x() - (textStartX + availableWidth));
        }
        if (screenPos.y() < textStartY) {
            m_scroll_offset.y() -= (textStartY - screenPos.y());
            if (m_scroll_offset.y() < 0) m_scroll_offset.y() = 0;
        } else if (screenPos.y() + fontSize() > textStartY + availableHeight) {
            m_scroll_offset.y() += (screenPos.y() + fontSize() - (textStartY + availableHeight));
        }
    }
}

//------------------------------------------------------------------------------
// draw: Renders the widget background, text (with syntax highlighting), selection,
// cursor, scrollbars, and finally (if set) the tooltip.
void MultiLineTextBox::draw(NVGcontext *ctx) {

    std::lock_guard<std::mutex> lock(m_document.getLock());

    float sizex = mSize.x();
    float sizey = mSize.y();
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(ctx);
    int textStartX = mPos.x() + leftMargin + lineNumMargin;
    int textStartY = mPos.y() + m_MarginTop;
    int availableWidth = sizex - leftMargin - lineNumMargin;
    int availableHeight = sizey - m_MarginTop;
    ScrollGeometry geo = recomputeGeometry(sizex,sizey);
    int lineHeight = geo.lineHeight;
    int totalTextHeight = geo.totalTextHeight;
    int totalTextWidth = geo.totalTextWidth;
    bool needVScroll = geo.needVScroll;
    bool needHScroll = geo.needHScroll;
    int scrollbarThickness = geo.scrollbarThickness;
    int drawRegionWidth = geo.drawRegionWidth;
    int drawRegionHeight = geo.drawRegionHeight;

    if(!needVScroll)
    {
        m_scroll_offset.y() = 0;
    }
    if(!needHScroll)
    {
        m_scroll_offset.x() = 0;
    }
    nvgSave(ctx);
    // Draw left margin (for line numbers)
    nvgBeginPath(ctx);
    nvgRect(ctx, mPos.x(), mPos.y(), leftMargin + lineNumMargin, sizey);
    nvgFillColor(ctx, Color(140, 140, 140, 255));
    nvgFill(ctx);

    float xOffset = (float)(textStartX - m_scroll_offset.x());
    float yOffset = (float)(textStartY - m_scroll_offset.y());

    // Draw widget background.
    NVGpaint bg = nvgBoxGradient(
        ctx, mPos.x() + 1, mPos.y() + 2,
        sizex - 2, sizey - 2,
        3, 4, Color(255, 32), Color(32, 32)
    );
    nvgBeginPath(ctx);
    nvgRoundedRect(ctx, mPos.x() + 1, mPos.y() + 2,
                   sizex - 2, sizey - 2, 3);
    nvgFillPaint(ctx, bg);
    nvgFill(ctx);

    // Draw widget outline.
    nvgBeginPath(ctx);
    nvgRoundedRect(ctx, mPos.x() + 0.5f, mPos.y() + 0.5f,
                   sizex - 1, sizey - 1, 2.5f);
    nvgStrokeColor(ctx, Color(0, 48));
    nvgStroke(ctx);

    // Set up font.
    nvgFontSize(ctx, fontSize());
    nvgFontFace(ctx, "mono");
    int nvgAlign = NVG_ALIGN_TOP;
    switch (mAlignment) {
        case Alignment::Left:   nvgAlign |= NVG_ALIGN_LEFT; break;
        case Alignment::Center: nvgAlign |= NVG_ALIGN_CENTER; break;
        case Alignment::Right:  nvgAlign |= NVG_ALIGN_RIGHT; break;
    }
    nvgTextAlign(ctx, nvgAlign);

    // Order selection bounds so that selStart comes before selEnd.
    TextDocument::Position selStart = m_selection_start;
    TextDocument::Position selEnd = m_selection_end;
    if (has_selection()) {
        if (selStart.x() > selEnd.x() ||
            (selStart.x() == selEnd.x() && selStart.y() > selEnd.y()))
            std::swap(selStart, selEnd);
    }

    // Draw line numbers.
    if (m_DoLineNumbers) {
        nvgFillColor(ctx, mTheme->mTextColor);
        for (size_t i = 0; i < m_document.lines().size(); ++i) {
            float lineTop = yOffset + i * lineHeight;
            if (lineTop + lineHeight < mPos.y() || lineTop > (mPos.y() + sizey))
                continue;
            std::string lineNumber = std::to_string(i + 1);
            nvgText(ctx, mPos.x() + leftMargin / 2, lineTop, lineNumber.c_str(), nullptr);
        }
    }
    // Clip to text drawing region.
    nvgScissor(ctx, textStartX, textStartY, drawRegionWidth, drawRegionHeight);

    //--------------------------------------------------------------------------
    // Merged drawing code for multiline text with syntax highlighting, selection,
    // bold/italic support, and fixed whitespace drawing via nvgTextGlyphPositions.
    for (size_t i = 0; i < m_document.lines().size(); ++i) {
        float lineTop = yOffset + i * lineHeight;
        if (lineTop + lineHeight < mPos.y() || lineTop > (mPos.y() + sizey))
            continue;

        // Compute horizontal offset based on alignment.
        float drawX = xOffset;
        if (mAlignment == Alignment::Center) {
            drawX = (float)mPos.x() + (availableWidth / 2.0f) - m_scroll_offset.x() + leftMargin + lineNumMargin;
        } else if (mAlignment == Alignment::Right) {
            drawX = (float)mPos.x() + availableWidth - m_scroll_offset.x() + leftMargin + lineNumMargin - 5;
        }
        float drawY = lineTop;
        const std::string &lineStr = m_document.lines()[i];

        // Determine selection boundaries for this line.
        int selStartCol = 0, selEndCol = 0;
        bool lineHasSelection = false;
        if (has_selection() && (int)i >= selStart.x() && (int)i <= selEnd.x()) {
            lineHasSelection = true;
            selStartCol = ((int)i == selStart.x()) ? selStart.y() : 0;
            selEndCol = ((int)i == selEnd.x()) ? selEnd.y() : (int)lineStr.size();
            selStartCol = std::max(0, std::min(selStartCol, (int)lineStr.size()));
            selEndCol = std::max(0, std::min(selEndCol, (int)lineStr.size()));
        }

        // Get syntax highlighting styles if available.
        std::vector<HighlightStyle> syntaxStyles;
        if (m_syntaxHighlighter) {
            syntaxStyles = m_syntaxHighlighter->GetHighlightsForLine(i);
            std::sort(syntaxStyles.begin(), syntaxStyles.end(), [](const HighlightStyle &a, const HighlightStyle &b) {
                return a.start.column < b.start.column;
            });
        }

        // Build a set of boundary columns from:
        //   - The beginning and end of the line.
        //   - The selection start/end (if any).
        //   - Each syntax style’s start/end.
        std::set<int> boundaries;
        boundaries.insert(0);
        boundaries.insert((int)lineStr.size());
        if (lineHasSelection) {
            boundaries.insert(selStartCol);
            boundaries.insert(selEndCol);
        }
        for (auto &style : syntaxStyles) {
            boundaries.insert(style.start.column);
            boundaries.insert(style.end.column);
        }

        // Iterate over each segment between adjacent boundaries.
        int prevBoundary = 0;
        for (int boundary : boundaries) {
            size_t segStart = prevBoundary;
            size_t segEnd = boundary;
            size_t segsz = lineStr.size();
            if (segStart >= segEnd) {
                prevBoundary = segEnd;
                continue;
            }
            if(segStart >= lineStr.size())
            {
                continue;
            }
            std::string segment = lineStr.substr(segStart, std::min(segsz,segEnd)-segStart);

            // Determine effective style for this segment.
            bool isSelectedSegment = false;
            Color effectiveTextColor = mTheme->mTextColor;
            Color effectiveBgColor; // used if hasBg is true
            bool hasBg = false;
            bool bold = false, italic = false;

            // If the segment falls entirely within the selection range, override style.
            if (lineHasSelection && segStart >= selStartCol && segEnd <= selEndCol) {
                isSelectedSegment = true;
                effectiveTextColor = mTheme->mTextColor;
                effectiveBgColor = Color(255, 255, 255, 80); // selection background
                hasBg = true;
            } else {
                // Check if a syntax highlighting style applies to this segment.
                for (auto &style : syntaxStyles) {
                    if (segStart >= style.start.column && segEnd <= style.end.column) {
                        effectiveTextColor = style.TextColor;
                        effectiveBgColor = style.BackgroundColor;
                        hasBg = true;
                        bold = style.bold;
                        italic = style.italic;
                        break; // assume non–overlapping styles
                    }
                }
            }

            // Set font based on style.
            if (!isSelectedSegment) {
                if (bold) {
                    nvgFontFace(ctx, "monobold");
                } else if (italic) {
                    nvgFontFace(ctx, "monoitalic");
                } else {
                    nvgFontFace(ctx, "mono");  // default
                }
            } else {
                nvgFontFace(ctx, "mono");
            }

            //--------------------------------------------------------------------------
            // Use nvgTextGlyphPositions to compute the x–positions for each glyph
            // in the full line (using the current font metrics).
            int maxGlyphs = (int)lineStr.size() + 1;
            std::vector<NVGglyphPosition> glyphs(maxGlyphs);
            int nGlyphs = nvgTextGlyphPositions(ctx, drawX, drawY, lineStr.c_str(), nullptr, glyphs.data(), maxGlyphs);

            // Get the segment’s starting and ending x–positions.
            float segStartX = (segStart < nGlyphs ? glyphs[segStart].x : glyphs[nGlyphs - 1].x);
            float segEndX   = (segEnd   < nGlyphs ? glyphs[segEnd].x   : glyphs[nGlyphs - 1].maxx);
            float segWidth  = segEndX - segStartX;

            // Draw background if needed.
            if (hasBg) {
                nvgBeginPath(ctx);
                nvgRect(ctx, segStartX, drawY - 1, segWidth, (float)lineHeight);
                nvgFillColor(ctx, effectiveBgColor);
                nvgFill(ctx);
            }

            //--------------------------------------------------------------------------
            // Manually detect leading whitespace in the segment using the original text,
            // then compute its width based on the glyph positions.
            /*int leadingWsCount = 0;
            for (int j = segStart; j < segEnd; j++) {
                if (std::isspace(static_cast<unsigned char>(lineStr[j])))
                    ++leadingWsCount;
                else
                    break;
            }
            float whitespaceOffset = 0.0f;
            if (segStart + leadingWsCount < nGlyphs)
                whitespaceOffset = glyphs[segStart + leadingWsCount].x - glyphs[segStart].x;*/

            // Set text color.
            nvgFillColor(ctx, effectiveTextColor);

            // Draw the text segment at the adjusted x–position.
            nvgText(ctx, segStartX, drawY, segment.c_str(), nullptr);

            prevBoundary = segEnd;
        }
    }


    // Draw text cursor.
    if (focused()) {
        int cLine = m_cursor_pos.x();
        int cCol  = m_cursor_pos.y();
        if (cLine >= 0 && cLine < (int)m_document.lines().size()) {
            const std::string &lineStr = m_document.lines()[cLine];
            float lineTop = yOffset + cLine * lineHeight;
            float cursorDrawX = xOffset;
            if (mAlignment == Alignment::Center) {
                cursorDrawX = (float)mPos.x() + (availableWidth / 2.0f) - m_scroll_offset.x() + leftMargin + lineNumMargin;
            } else if (mAlignment == Alignment::Right) {
                cursorDrawX = (float)mPos.x() + availableWidth - m_scroll_offset.x() + leftMargin + lineNumMargin - 5;
            }
            float cursorDrawY = lineTop;
            float bounds[4];
            nvgTextBounds(ctx, cursorDrawX, cursorDrawY, lineStr.c_str(), nullptr, bounds);
            const int maxGlyphs = lineStr.size();
            std::vector<NVGglyphPosition> glyphs((size_t)maxGlyphs + 1);
            int nGlyphs = nvgTextGlyphPositions(ctx, cursorDrawX, cursorDrawY, lineStr.c_str(), nullptr, glyphs.data(), maxGlyphs);
            auto cursorPos = [&](int index) -> float {
                if (nGlyphs == 0) return bounds[2];
                if (index < 0) index = 0;
                if (index == nGlyphs) return glyphs[nGlyphs-1].maxx;
                if (index >= nGlyphs) return bounds[2];
                return glyphs[index].x;
            };
            float caretX = cursorPos(cCol);
            if (cursorDrawY >= mPos.y() && cursorDrawY < (mPos.y() + sizey)) {
                nvgBeginPath(ctx);
                nvgMoveTo(ctx, caretX, cursorDrawY);
                nvgLineTo(ctx, caretX, cursorDrawY + lineHeight);
                nvgStrokeColor(ctx, Color(255, 192, 0, 255));
                nvgStrokeWidth(ctx, 1.0f);
                nvgStroke(ctx);
            }
        }
    }
    nvgRestore(ctx);

    // Draw vertical scrollbar.
    float barsize = fontSize();
    if (needVScroll) {
        float barHeight = (float)drawRegionHeight * std::min(1.0f, (float)drawRegionHeight / (float)totalTextHeight);
        if (barHeight < 4) barHeight = 4;
        float scrollTop = (mPos.y() + m_MarginTop) +
                          (drawRegionHeight - barHeight - barsize) * ((float)m_scroll_offset.y() / (float)(totalTextHeight - drawRegionHeight));
        NVGpaint paint = nvgBoxGradient(ctx,
            mPos.x() + sizex - scrollbarThickness + 1, mPos.y() + m_MarginTop,
            barsize, drawRegionHeight - barsize, 3, 4, Color(0, 32), Color(0, 92));
        nvgBeginPath(ctx);
        nvgRoundedRect(ctx,
            mPos.x() + sizex - scrollbarThickness, mPos.y() + m_MarginTop,
            barsize, drawRegionHeight - barsize, 3);
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
        paint = nvgBoxGradient(ctx,
            mPos.x() + sizex - scrollbarThickness - 1, scrollTop - 1,
            barsize, barHeight, 3, 4, Color(220, 100), Color(128, 100));
        nvgBeginPath(ctx);
        nvgRoundedRect(ctx,
            mPos.x() + sizex - scrollbarThickness + 1, scrollTop + 1,
            barsize - 2, barHeight - 2, 2);
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
    }
    // Draw horizontal scrollbar.
    if (needHScroll) {
        float barWidth = (float)drawRegionWidth * std::min(1.0f, (float)drawRegionWidth / (float)totalTextWidth);
        float scrollLeft = (mPos.x() + leftMargin + lineNumMargin) +
                           (drawRegionWidth - barWidth - 8) * ((float)m_scroll_offset.x() / (float)(totalTextWidth - drawRegionWidth));
        NVGpaint paint = nvgBoxGradient(ctx,
            mPos.x() + leftMargin + lineNumMargin, mPos.y() + m_MarginTop + drawRegionHeight + 1,
            drawRegionWidth - barsize, barsize, 3, 4, Color(0, 32), Color(0, 92));
        nvgBeginPath(ctx);
        nvgRoundedRect(ctx,
            mPos.x() + leftMargin + lineNumMargin, mPos.y() + m_MarginTop + drawRegionHeight,
            drawRegionWidth - barsize, barsize, 3);
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
        paint = nvgBoxGradient(ctx,
            scrollLeft - 1, mPos.y() + m_MarginTop + drawRegionHeight - 1,
            barWidth, barsize, 3, 4, Color(220, 100), Color(128, 100));
        nvgBeginPath(ctx);
        nvgRoundedRect(ctx,
            scrollLeft + 1, mPos.y() + m_MarginTop + drawRegionHeight + 1,
            barWidth - 2, barsize - 2, 2);
        nvgFillPaint(ctx, paint);
        nvgFill(ctx);
    }

    // --- Draw Tooltip (if set) as the very last element ---
    if (!m_tooltipText.empty()) {
        nvgSave(ctx);
        // Use a slightly smaller font for tooltips.
        nvgFontSize(ctx, fontSize() * 0.9f);
        nvgFontFace(ctx, "sans");
        float tbounds[4];
        nvgTextBounds(ctx, m_tooltipPos.x(), m_tooltipPos.y(), m_tooltipText.c_str(), nullptr, tbounds);
        float tooltipWidth = (tbounds[2] - tbounds[0]) + 8;  // add padding
        float tooltipHeight = fontSize() * 0.9f + 8;
        // Draw tooltip background.
        nvgBeginPath(ctx);
        nvgRoundedRect(ctx, m_tooltipPos.x(), m_tooltipPos.y() - tooltipHeight, tooltipWidth, tooltipHeight, 4);
        nvgFillColor(ctx, Color(0, 0, 0, 220));
        nvgFill(ctx);
        // Draw tooltip text.
        nvgFillColor(ctx, Color(255, 255, 255, 255));
        nvgText(ctx, m_tooltipPos.x() + 4, m_tooltipPos.y() - 4, m_tooltipText.c_str(), nullptr);
        nvgRestore(ctx);
    }
}

//------------------------------------------------------------------------------
// select_all: Selects the entire document.
void MultiLineTextBox::select_all() {
    m_selection_start = { 0, 0 };
    m_selection_end = { m_document.lines().size() - 1, m_document.lines().back().size() };
}

//------------------------------------------------------------------------------
// clear_selection: Clears any text selection.
void MultiLineTextBox::clear_selection() {
    m_selection_start = { 0, 0 };
    m_selection_end = { 0, 0 };
}

//------------------------------------------------------------------------------
// has_selection: Returns true if text is selected.
bool MultiLineTextBox::has_selection() const {
    bool has_start = (m_selection_start.x() >= 0) && (m_selection_end.x() >= 0);
    bool has_end = (m_selection_end.x() != m_selection_start.x()) || (m_selection_start.y() != m_selection_end.y());
    return has_start && has_end;
}

//------------------------------------------------------------------------------
// set_value: Sets the document text, clears selection, ensures cursor is visible,
// and updates syntax highlighting.
void MultiLineTextBox::set_value(const std::string &value) {
    m_document.setText(value);
    clear_selection();
    ensureCursorVisible();
    updateSyntaxHighlighter();
}

//------------------------------------------------------------------------------
// mouseButtonEvent: Handles mouse click events (selection, scrollbar dragging, context menu).
bool MultiLineTextBox::mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) {
    if (button == GLFW_MOUSE_BUTTON_1) {
        if (down) {
            auto now = std::chrono::steady_clock::now();
            double ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
            if (ms - m_last_click_time < 500 &&
                std::abs(p.x() - m_last_click_pos.x()) < 3 &&
                std::abs(p.y() - m_last_click_pos.y()) < 3) {
                select_all();
                return true;
            }
            m_last_click_time = ms;
            m_last_click_pos = p;
            ScrollGeometry geo = recomputeGeometry(mSize.x(), mSize.y());
            m_draggingVScroll = false;
            m_draggingHScroll = false;
            // Check vertical scrollbar.
            if (geo.needVScroll) {
                float vBarX = mPos.x() + mSize.x() - geo.scrollbarThickness;
                float vBarY = mPos.y() + m_MarginTop;
                float vBarW = 8.f;
                float vBarH = (float)geo.drawRegionHeight - 8.f;
                float vBarHeight = (float)geo.drawRegionHeight * std::min(1.0f, (float)geo.drawRegionHeight / (float)geo.totalTextHeight);
                float thumbRange = vBarH - vBarHeight;
                float ratio = (geo.totalTextHeight > geo.drawRegionHeight) ?
                              (float)m_scroll_offset.y() / (float)(geo.totalTextHeight - geo.drawRegionHeight) : 0.f;
                float vThumbY = vBarY + thumbRange * ratio;
                bool overVTrack = (p.x() >= (int)vBarX && p.x() <= (int)(vBarX + vBarW) &&
                                   p.y() >= (int)vBarY && p.y() <= (int)(vBarY + vBarH));
                if (overVTrack) {
                    if (p.y() >= (int)vThumbY && p.y() <= (int)(vThumbY + vBarHeight)) {
                        m_draggingVScroll = true;
                        m_scrollbarGrabY = p.y() - (int)vThumbY;
                    }
                }
            }
            // Check horizontal scrollbar.
            if (!m_draggingVScroll && geo.needHScroll) {
                int leftMargin = m_MarginLeft;
                int lineNumMargin = getLineNumberMargin(m_ctx);
                float hBarX = mPos.x() + leftMargin + lineNumMargin;
                float hBarY = mPos.y() + m_MarginTop + geo.drawRegionHeight;
                float hBarW = (float)geo.drawRegionWidth - 8.f;
                float hBarH = 8.f;
                float hBarWidth = (float)geo.drawRegionWidth * std::min(1.0f, (float)geo.drawRegionWidth / (float)geo.totalTextWidth);
                float thumbRange = hBarW - hBarWidth;
                float ratio = (geo.totalTextWidth > geo.drawRegionWidth) ?
                              (float)m_scroll_offset.x() / (float)(geo.totalTextWidth - geo.drawRegionWidth) : 0.f;
                float hThumbX = hBarX + thumbRange * ratio;
                bool overHTrack = (p.x() >= (int)hBarX && p.x() <= (int)(hBarX + hBarW) &&
                                   p.y() >= (int)hBarY && p.y() <= (int)(hBarY + hBarH));
                if (overHTrack) {
                    if (p.x() >= (int)hThumbX && p.x() <= (int)(hThumbX + hBarWidth)) {
                        m_draggingHScroll = true;
                        m_scrollbarGrabX = p.x() - (int)hThumbX;
                    }
                }
            }
            // If not clicking on a scrollbar, begin text selection.
            if (!m_draggingVScroll && !m_draggingHScroll) {
                requestFocus();
                TextDocument::Position clickedCursorPos = position_to_cursor(p);
                m_cursor_pos = clickedCursorPos;
                clear_selection();
                m_selection_start = m_cursor_pos;
                m_selection_end = m_cursor_pos;
            }
        } else {
            m_draggingVScroll = false;
            m_draggingHScroll = false;
        }
    }
    else if (button == GLFW_MOUSE_BUTTON_2) {
        Vector2i menuPos = this->absolutePosition() + p;
        this->screen()->openContextMenu(
            {"cut   ctrl+x", "copy   ctrl+c", "paste  ctrl+v"},
            menuPos,
            [this](std::string name) {
                if (name.find("cut") != std::string::npos) {
                    if (has_selection()) {
                        std::string sel = m_document.getRange(m_selection_start, m_selection_end);
                        glfwSetClipboardString(screen()->glfwWindow(), sel.c_str());
                        delete_selection();
                    }
                } else if (name.find("copy") != std::string::npos) {
                    if (has_selection()) {
                        std::string sel = m_document.getRange(m_selection_start, m_selection_end);
                        glfwSetClipboardString(screen()->glfwWindow(), sel.c_str());
                    }
                } else if (name.find("paste") != std::string::npos) {
                    const char *clipboard = glfwGetClipboardString(screen()->glfwWindow());
                    if (clipboard) {
                        if (has_selection()) {
                            delete_selection();
                        }
                        std::string clip(clipboard);
                        std::size_t oldIndex = m_document.positionToIndex(m_cursor_pos);
                        m_document.insertText(m_cursor_pos, clip);
                        std::size_t newIndex = oldIndex + clip.size();
                        m_cursor_pos = m_document.indexToPosition(newIndex);
                        m_preferred_column = static_cast<int>(m_cursor_pos.column);
                        ensureCursorVisible();
                    }
                }
            }
        );
    }
    return Widget::mouseButtonEvent(p, button, down, modifiers);
}

//------------------------------------------------------------------------------
// mouseDragEvent: Handles drag events (selection and scrollbar dragging).
bool MultiLineTextBox::mouseDragEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) {
    ScrollGeometry geo = recomputeGeometry(mSize.x(), mSize.y());
    int lineHeight = fontSize() + 4;
    int textAreaTop = mPos.y() + m_MarginTop;
    int availableHeight = geo.drawRegionHeight;
    if (p.y() < textAreaTop) {
        m_scroll_offset.y() = std::max(0, m_scroll_offset.y() - (3 * lineHeight) / 10);
    } else if (p.y() > textAreaTop + availableHeight) {
        m_scroll_offset.y() = std::min((int)(geo.totalTextHeight - geo.drawRegionHeight),
                                       m_scroll_offset.y() + (3 * lineHeight) / 10);
    }
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(m_ctx);
    int textAreaLeft = mPos.x() + leftMargin + lineNumMargin;
    int availableWidth = geo.drawRegionWidth;
    float horzScrollStep = 5 * 8.0f / 60.0f;
    if (p.x() < textAreaLeft) {
        m_scroll_offset.x() = std::max(0, m_scroll_offset.x() - (int)horzScrollStep);
    }
    else if (p.x() > textAreaLeft + availableWidth) {
        m_scroll_offset.x() = std::min(m_scroll_offset.x() + (int)horzScrollStep,
                                       (int)(geo.totalTextWidth - geo.drawRegionWidth));
    }
    if (m_draggingVScroll) {
        float vBarY = mPos.y() + m_MarginTop;
        float vBarH = (float)geo.drawRegionHeight - 8.f;
        float vThumbHeight = (float)geo.drawRegionHeight * std::min(1.0f, (float)geo.drawRegionHeight / (float)geo.totalTextHeight);
        float thumbRange = vBarH - vThumbHeight;
        if (thumbRange < 1e-6f)
            return true;
        float yOnTrack = static_cast<float>(p.y()) - vBarY - m_scrollbarGrabY;
        yOnTrack = std::max(0.0f, std::min(yOnTrack, thumbRange));
        float ratio = yOnTrack / thumbRange;
        m_scroll_offset.y() = static_cast<int>(ratio * (geo.totalTextHeight - geo.drawRegionHeight));
        m_scroll_offset.y() = std::max(m_scroll_offset.y(), 0);
    } else if (m_draggingHScroll) {
        int leftMargin = m_MarginLeft;
        int lineNumMargin = getLineNumberMargin(m_ctx);
        float hBarX = mPos.x() + leftMargin + lineNumMargin;
        float hBarW = static_cast<float>(geo.drawRegionWidth) - 8.f;
        float hThumbWidth = (float)geo.drawRegionWidth * std::min(1.0f, (float)geo.drawRegionWidth / (float)geo.totalTextWidth);
        float thumbRange = hBarW - hThumbWidth;
        if (thumbRange < 1e-6f)
            return true;
        float xOnTrack = static_cast<float>(p.x()) - hBarX - m_scrollbarGrabX;
        xOnTrack = std::max(0.0f, std::min(xOnTrack, thumbRange));
        float ratio = xOnTrack / thumbRange;
        m_scroll_offset.x() = static_cast<int>(ratio * (geo.totalTextWidth - geo.drawRegionWidth));
        m_scroll_offset.x() = std::max(m_scroll_offset.x(), 0);
    } else {
        if (focused()) {
            m_selection_end = position_to_cursor(p);
        }
    }
    return Widget::mouseDragEvent(p, rel, button, modifiers);
}

//------------------------------------------------------------------------------
// GetEndOfTextPosition: Returns a Position at the very end of the document.
TextDocument::Position MultiLineTextBox::GetEndOfTextPosition() {
    size_t lc = m_document.getLineCount();
    size_t cc = m_document.getLine(std::max((size_t)0, lc - 1)).size();
    return TextDocument::Position(std::max((size_t)0, lc - 1), cc);
}

//------------------------------------------------------------------------------
// AddText: Inserts text at the end of the document.
void MultiLineTextBox::AddText(std::string t) {
    replace_range(GetEndOfTextPosition(), GetEndOfTextPosition(), t);
    //updateSyntaxHighlighter();
}

//------------------------------------------------------------------------------
// AddLine: Appends a new line.
void MultiLineTextBox::AddLine(std::string line) {
    replace_range(GetEndOfTextPosition(), GetEndOfTextPosition(), "\n" + line);
    //updateSyntaxHighlighter();
}

//------------------------------------------------------------------------------
// GetIsScrollToBottom: Returns true if horizontal scroll is at the bottom.
bool MultiLineTextBox::GetIsScrollToBottom() {
    ScrollGeometry geo = recomputeGeometry(mSize.x(), mSize.y());
    float maxs = (float)(geo.totalTextWidth - geo.drawRegionWidth);
    return m_scroll_offset.x() > maxs - 1e-6;
}

//------------------------------------------------------------------------------
// SetScrollToBottom: Adjusts horizontal scroll offset to bottom.
void MultiLineTextBox::SetScrollToBottom() {
    ScrollGeometry geo = recomputeGeometry(mSize.x(), mSize.y());
    float maxs = (float)(geo.totalTextWidth - geo.drawRegionWidth);
    m_scroll_offset.x() = maxs;
}

//------------------------------------------------------------------------------
// keyboardCharacterEvent: Processes printable character input and auto–completion.
bool MultiLineTextBox::keyboardCharacterEvent(unsigned int codepoint) {
    // Clear any tooltip when typing.
    setTooltip("");
    if (!m_CanEdit || !m_editable || !focused())
        return false;
    if (has_selection()) {
        delete_selection();
        if (m_CBC) { m_CBC(); }
    }
    if (codepoint >= 32 && codepoint != 127) {
        char ch = static_cast<char>(codepoint);
        std::string text(1, ch);

        m_document.insertText(m_cursor_pos, text);
        m_cursor_pos.column++;

        if(text == "}")
        {
            //reduce indentation before this char, only if there is only whitespace/tab before it
            std::string line = m_document.getLineSafe(m_cursor_pos.line);
            const std::size_t col = static_cast<std::size_t>(m_cursor_pos.column);

            if (!(col == 0 || col > line.size()))      // caret not inside the line → nothing to do
            {
                // view over the text that is *before* the caret
                std::string_view prefix{line.data(), col};

                const auto only_ws = std::all_of(prefix.begin(), prefix.end(),
                    [](unsigned char c) { return c == ' ' || c == '\t'; });

                if (!(!only_ws || line.empty()))
                {

                    if (line.front() == '\t') {              // leading TAB: erase it
                        line.erase(line.begin());
                        --m_cursor_pos.column;
                    } else {                                 // otherwise convert one “tab stop” of spaces
                        constexpr int kTabSize = 4;
                        int removed = 0;
                        while (removed < kTabSize && !line.empty() && line.front() == ' ') {
                            line.erase(line.begin());
                            --m_cursor_pos.column;
                            ++removed;
                        }
                    }
                    m_document.setLine(m_cursor_pos.line, std::move(line));
                }
            }

        }

        ensureCursorVisible();
        if (m_CBC) { m_CBC(); }
        //updateSyntaxHighlighter();

        // --- Auto–completion logic ---
        if (m_autocompleter) {
            TextDocument::Position pos = m_cursor_pos;
            const auto &lines = m_document.lines();
            if (pos.line < lines.size()) {
                const std::string &currentLine = lines[pos.line];
                int start = pos.column, end = pos.column;
                while (start > 0 && !std::isspace(currentLine[start - 1])) start--;
                while (end < currentLine.size() && !std::isspace(currentLine[end])) end++;
                std::string word = currentLine.substr(start, end - start);


                if (word.size() >= 2) {
                    std::cout << "start search for word: " << word  << std::endl;
                    m_autocompleter->setResultsCallback([this,word](const std::vector<std::pair<std::string,std::string>>& res)
                    {


                        float width = measureLineSubstringWidth(word,1000);

                        std::cout << "result is " << res.size() << std::endl;
                        auto suggestions = res;
                        if (!suggestions.empty()) {
                            if (s_autoCompletePopups.find(this) == s_autoCompletePopups.end()) {
                                std::vector<std::string> suggestions_names = GetFirstOfPairList<std::string>(res);
                                s_autoCompletePopups[this] = new ListWidget(screen(), suggestions_names);
                                s_autoCompletePopups[this]->setPosition(this->absolutePosition() + Vector2i(-width,fontSize() + 5) + cursor_to_screen_position(m_cursor_pos));
                                s_autoCompletePopups[this]->setVisible(true);
                                screen()->performLayout();
                            } else {
                                ListWidget* popup = s_autoCompletePopups[this];
                                popup->SetSimpleData(GetFirstOfPairList<std::string>(res));
                                popup->setPosition(this->absolutePosition() + Vector2i(-width,fontSize() + 5) + cursor_to_screen_position(m_cursor_pos));
                                popup->setVisible(true);
                            }
                        } else {
                            if (s_autoCompletePopups.find(this) != s_autoCompletePopups.end())
                                s_autoCompletePopups[this]->setVisible(false);
                        }


                    });
                    m_autocompleter->searchAsync(word);


                } else {
                    if (s_autoCompletePopups.find(this) != s_autoCompletePopups.end())
                        s_autoCompletePopups[this]->setVisible(false);
                }
            }
        }
        return true;
    }
    return false;
}

//------------------------------------------------------------------------------
// keyboardEvent: Processes key events (cursor movement, deletion, clipboard, auto–completion navigation, etc.).
bool MultiLineTextBox::keyboardEvent(int key, int scancode, int action, int modifiers) {
    // --- Auto–completion navigation ---
    if (s_autoCompletePopups.find(this) != s_autoCompletePopups.end() && s_autoCompletePopups[this]->visible()) {
        ListWidget* popup = s_autoCompletePopups[this];
        if (key == GLFW_KEY_UP) {
            // Assume ListWidget provides a moveSelection method.
            popup->moveSelection(-1); // rotates selection upward
            return true;
        } else if (key == GLFW_KEY_DOWN) {
            popup->moveSelection(1);
            return true;
        } else if (key == GLFW_KEY_ENTER) {
            // Complete the suggestion.
            std::string suggestion = popup->selectedItem(); // assumed method
            if (!suggestion.empty()) {
                TextDocument::Position pos = m_cursor_pos;
                const auto &lines = m_document.lines();
                if (pos.line < lines.size()) {
                    const std::string &currentLine = lines[pos.line];
                    int start = pos.column, end = pos.column;
                    while (start > 0 && !std::isspace(currentLine[start - 1])) start--;
                    while (end < currentLine.size() && !std::isspace(currentLine[end])) end++;
                    replace_range(TextDocument::Position(pos.line, start),
                                  TextDocument::Position(pos.line, end),
                                  suggestion);
                }
            }
            popup->setVisible(false);
            return true;
        }
    }
    if (!m_editable || action == GLFW_RELEASE)
        return false;
    if ((modifiers & SYSTEM_COMMAND_MOD) && key == GLFW_KEY_H) {
        FindReplaceDialog::OpenFindAndReplaceDialog(screen(), this);
        return true;
    }
    if ((modifiers & SYSTEM_COMMAND_MOD) && key == GLFW_KEY_F) {
        FindReplaceDialog::OpenFindAndReplaceDialog(screen(), this);
        return true;
    }
    if (key == GLFW_KEY_C && (modifiers & SYSTEM_COMMAND_MOD)) {
        if (has_selection()) {
            std::string sel = m_document.getRange(m_selection_start, m_selection_end);
            glfwSetClipboardString(screen()->glfwWindow(), sel.c_str());
        }
        return true;
    }
    if (!m_CanEdit)
        return false;
    if ((modifiers & SYSTEM_COMMAND_MOD) && key == GLFW_KEY_Z) {
        m_document.undo();
        ensureCursorVisible();
    } else if ((modifiers & SYSTEM_COMMAND_MOD) && key == GLFW_KEY_Y) {
        m_document.redo();
        ensureCursorVisible();
        return true;
    }
    m_cursor_pos_before_move = m_cursor_pos;
    if (key == GLFW_KEY_X && (modifiers & SYSTEM_COMMAND_MOD)) {
        if (has_selection()) {
            std::string sel = m_document.getRange(m_selection_start, m_selection_end);
            glfwSetClipboardString(screen()->glfwWindow(), sel.c_str());
            delete_selection();
            if (m_CBC) { m_CBC(); }
        }
        return true;
    } else if (key == GLFW_KEY_V && (modifiers & SYSTEM_COMMAND_MOD)) {
        const char *clipboard = glfwGetClipboardString(screen()->glfwWindow());
        if (clipboard) {
            if (has_selection()) {
                delete_selection();
            }
            std::string clip(clipboard);
            std::size_t oldIndex = m_document.positionToIndex(m_cursor_pos);
            m_document.insertText(m_cursor_pos, clip);
            std::size_t newIndex = oldIndex + clip.size();
            m_cursor_pos = m_document.indexToPosition(newIndex);
            m_preferred_column = static_cast<int>(m_cursor_pos.column);
            if (m_CBC) { m_CBC(); }
        }
        ensureCursorVisible();
        return true;
    } else if (key == GLFW_KEY_A && (modifiers & SYSTEM_COMMAND_MOD)) {
        m_selection_start = TextDocument::Position(0, 0);
        std::size_t lastLine = m_document.getLineCount() - 1;
        m_selection_end = TextDocument::Position(lastLine, m_document.getLine(lastLine).size());
        ensureCursorVisible();
        return true;
    } else if (key == GLFW_KEY_BACKSPACE) {
        if (has_selection()) {
            delete_selection();
        } else if (m_cursor_pos.column > 0) {
            TextDocument::Position start = m_cursor_pos;
            start.column -= 1;
            m_document.deleteRange(start, m_cursor_pos);
            m_cursor_pos = start;
        } else if (m_cursor_pos.line > 0) {
            std::size_t prevLine = m_cursor_pos.line - 1;
            std::size_t prevLen = m_document.getLine(prevLine).size();
            TextDocument::Position pos1(prevLine, prevLen);
            TextDocument::Position pos2(m_cursor_pos.line, 0);
            m_document.deleteRange(pos1, pos2);
            m_cursor_pos.line = prevLine;
            m_cursor_pos.column = prevLen;
            if (m_CBC) { m_CBC(); }
        }
        m_preferred_column = static_cast<int>(m_cursor_pos.column);
        ensureCursorVisible();
        //updateSyntaxHighlighter();
        return true;
    } else if (key == GLFW_KEY_DELETE) {
        if (has_selection()) {
            delete_selection();
            if (m_CBC) { m_CBC(); }
        } else {
            std::string currentLine = m_document.getLine(m_cursor_pos.line);
            if (m_cursor_pos.column < currentLine.size()) {
                TextDocument::Position endPos = m_cursor_pos;
                endPos.column += 1;
                m_document.deleteRange(m_cursor_pos, endPos);
                if (m_CBC) { m_CBC(); }
            } else {
                if (m_cursor_pos.line < m_document.getLineCount() - 1) {
                    TextDocument::Position pos1(m_cursor_pos.line, currentLine.size());
                    TextDocument::Position pos2(m_cursor_pos.line + 1, 0);
                    m_document.deleteRange(pos1, pos2);
                    if (m_CBC) { m_CBC(); }
                }
            }
        }
        m_preferred_column = static_cast<int>(m_cursor_pos.column);
        ensureCursorVisible();
        //updateSyntaxHighlighter();
        return true;
    } else if (key == GLFW_KEY_ENTER) {
        if (has_selection()) {
            delete_selection();
        }
        std::size_t oldIndex = m_document.positionToIndex(m_cursor_pos);

        //figure out how many tabs to do
        //either do local approximation based on text and previous lines
        //or use the parser analysis to get all scopes, but this is not timely enough

        std::string line_prev = m_document.getLineSafe(m_cursor_pos.line-1);
        std::string line = m_document.getLineSafe(m_cursor_pos.line);

        std::string indent = getAdjustedIndent(line);

        m_document.insertText(m_cursor_pos, "\n" + indent);
        m_cursor_pos = m_document.indexToPosition(oldIndex + 1 + indent.size());
        ensureCursorVisible();
        if (m_CBC) { m_CBC(); }


        //updateSyntaxHighlighter();
        return true;
    } else if (key == GLFW_KEY_LEFT) {
        if (modifiers & GLFW_MOD_SHIFT) {
            if (!has_selection()) {
                m_selection_start = m_cursor_pos_before_move;
                m_selection_end = m_cursor_pos;
            }
        } else {
            clear_selection();
        }
        if (m_cursor_pos.column > 0) {
            m_cursor_pos.column -= 1;
        } else if (m_cursor_pos.line > 0) {
            m_cursor_pos.line -= 1;
            m_cursor_pos.column = m_document.getLine(m_cursor_pos.line).size();
        }
        m_preferred_column = -1;
        if (modifiers & GLFW_MOD_SHIFT) {
            m_selection_end = m_cursor_pos;
        }
        ensureCursorVisible();
        return true;
    } else if (key == GLFW_KEY_RIGHT) {
        if (modifiers & GLFW_MOD_SHIFT) {
            if (!has_selection()) {
                m_selection_start = m_cursor_pos_before_move;
                m_selection_end = m_cursor_pos;
            }
        } else {
            clear_selection();
        }
        std::string currentLine = m_document.getLine(m_cursor_pos.line);
        if (m_cursor_pos.column < currentLine.size()) {
            m_cursor_pos.column += 1;
        } else if (m_cursor_pos.line < m_document.getLineCount() - 1) {
            m_cursor_pos.line += 1;
            m_cursor_pos.column = 0;
        }
        m_preferred_column = -1;
        if (modifiers & GLFW_MOD_SHIFT) {
            m_selection_end = m_cursor_pos;
        }
        ensureCursorVisible();
        return true;
    } else if (key == GLFW_KEY_UP) {
        bool shiftHeld = ((modifiers & GLFW_MOD_SHIFT) != 0);
        move_cursor_up(shiftHeld);
        ensureCursorVisible();
        return true;
    } else if (key == GLFW_KEY_DOWN) {
        bool shiftHeld = ((modifiers & GLFW_MOD_SHIFT) != 0);
        move_cursor_down(shiftHeld);
        ensureCursorVisible();
        return true;
    } else if (key == GLFW_KEY_ESCAPE) {
        clear_selection();
        return true;
    } else if (key == GLFW_KEY_TAB) {
        //if(has_selection())
        {
            if (modifiers & GLFW_MOD_SHIFT)
            {
                this->UnIndentSelection();
            }else
            {

                this->IndentSelection();
            }
        }
    }
    return false;
}

//------------------------------------------------------------------------------
// move_cursor_up: Moves the cursor one line up.
void MultiLineTextBox::move_cursor_up(bool shiftHeld) {
    if (m_preferred_column < 0)
        m_preferred_column = m_cursor_pos.y();
    if (m_cursor_pos.x() > 0) {
        m_cursor_pos.x()--;
        int lineLen = (int)m_document.getLineSize(m_cursor_pos.x());
        m_cursor_pos.y() = std::min(m_preferred_column, lineLen);
    } else {
        m_cursor_pos.x() = 0;
        int lineLen = (int)m_document.getLineSize(m_cursor_pos.x());
        m_cursor_pos.y() = std::min(m_preferred_column, lineLen);
    }
    if (shiftHeld) {
        if (!has_selection()) {
            m_selection_start = m_cursor_pos_before_move;
            m_selection_end = m_cursor_pos;
        } else {
            m_selection_end = m_cursor_pos;
        }
    } else {
        clear_selection();
    }
}

//------------------------------------------------------------------------------
// move_cursor_down: Moves the cursor one line down.
void MultiLineTextBox::move_cursor_down(bool shiftHeld) {
    if (m_preferred_column < 0)
        m_preferred_column = m_cursor_pos.y();
    if (m_cursor_pos.x() < (int)m_document.lines().size() - 1) {
        m_cursor_pos.x()++;
        int lineLen = (int)m_document.getLineSize(m_cursor_pos.x());
        m_cursor_pos.y() = std::min(m_preferred_column, lineLen);
    } else {
        m_cursor_pos.x() = (int)m_document.lines().size() - 1;
        int lineLen = (int)m_document.getLineSize(m_cursor_pos.x());
        m_cursor_pos.y() = std::min(m_preferred_column, lineLen);
    }
    if (shiftHeld) {
        if (!has_selection()) {
            m_selection_start = m_cursor_pos_before_move;
            m_selection_end = m_cursor_pos;
        } else {
            m_selection_end = m_cursor_pos;
        }
    } else {
        clear_selection();
    }
}

//------------------------------------------------------------------------------
// selected_text: Returns the currently selected text.
std::string MultiLineTextBox::selected_text() const {
    if (!has_selection())
        return "";
    TextDocument::Position start = m_selection_start;
    TextDocument::Position end = m_selection_end;
    if ((start.line > end.line) || (start.line == end.line && start.column > end.column))
        std::swap(start, end);
    return m_document.getRange(start, end);
}

//------------------------------------------------------------------------------
// delete_selection: Deletes the currently selected text.
void MultiLineTextBox::delete_selection() {
    if (!has_selection())
        return;
    TextDocument::Position start = m_selection_start;
    TextDocument::Position end = m_selection_end;
    if ((start.line > end.line) || (start.line == end.line && start.column > end.column))
        std::swap(start, end);
    m_document.deleteRange(start, end);
    m_cursor_pos = start;
    clear_selection();
    ensureCursorVisible();
    //updateSyntaxHighlighter();
}

//------------------------------------------------------------------------------
// IndentSelection: Adds a tab to the beginning of each selected line.
void MultiLineTextBox::IndentSelection() {
    if (!has_selection())
    {
        m_document.insertText(m_cursor_pos, "    ");
        m_cursor_pos.column += 4;
        return;
    }
    TextDocument::Position start = m_selection_start;
    TextDocument::Position end = m_selection_end;
    for (size_t i = std::min(m_document.lines().size(), std::max((size_t)0, start.line));
         i < std::min(m_document.lines().size(), std::max((size_t)0, end.line));
         i++) {
        m_document.setLine(i, "\t" + m_document.lines()[i]);
    }
    //updateSyntaxHighlighter();
}
void MultiLineTextBox::OpenSearchAndReplace()
{
    FindReplaceDialog::OpenFindAndReplaceDialog(screen(), this);
}
//------------------------------------------------------------------------------
// UnIndentSelection: Removes a tab or up to 4 leading spaces from each selected line.
void MultiLineTextBox::UnIndentSelection() {
    if (!has_selection())
    {

        return;
    }
    TextDocument::Position start = m_selection_start;
    TextDocument::Position end = m_selection_end;
    for (size_t i = std::min(m_document.lines().size(), std::max((size_t)0, start.line));
         i < std::min(m_document.lines().size(), std::max((size_t)0, end.line));
         i++) {
        std::string l = m_document.lines()[i];
        if (!l.empty()) {
            if (l.rfind("\t", 0) == 0) {
                l = l.substr(1);
            } else {
                int k = 0;
                while (k < 4 && !l.empty() && l[0] == ' ') {
                    l = l.substr(1);
                    k++;
                }
            }
        }
        m_document.setLine(i, l);
    }
    //updateSyntaxHighlighter();
}

//------------------------------------------------------------------------------
// set_cursor_position: Sets the text cursor position (with clamping) and ensures it is visible.
void MultiLineTextBox::set_cursor_position(const TextDocument::Position &pos) {
    m_cursor_pos.x() = std::max((size_t)0, std::min(pos.x(), m_document.lines().size() - 1));
    m_cursor_pos.y() = std::max((size_t)0, std::min(pos.y(), m_document.getLineSize(m_cursor_pos.x())));
    ensureCursorVisible();
}

//------------------------------------------------------------------------------
// set_selection_start: Sets the beginning of a selection.
void MultiLineTextBox::set_selection_start(const TextDocument::Position &pos) {
    m_selection_start.x() = std::max((size_t)0, std::min(pos.x(), m_document.lines().size() - 1));
    m_selection_start.y() = std::max((size_t)0, std::min(pos.y(), m_document.getLineSize(m_cursor_pos.x())));
    ensureCursorVisible();
}

//------------------------------------------------------------------------------
// set_selection_end: Sets the end of a selection.
void MultiLineTextBox::set_selection_end(const TextDocument::Position &pos) {
    m_selection_end.x() = std::max((size_t)0, std::min(pos.x(), m_document.lines().size() - 1));
    m_selection_end.y() = std::max((size_t)0, std::min(pos.y(), m_document.getLineSize(m_cursor_pos.x())));
    ensureCursorVisible();
}

//------------------------------------------------------------------------------
// cursor_position: Returns the current cursor position.
TextDocument::Position MultiLineTextBox::cursor_position() const {
    return m_cursor_pos;
}

//------------------------------------------------------------------------------
// position_to_cursor: Converts a mouse position (in widget coordinates) to a document cursor position.
TextDocument::Position MultiLineTextBox::position_to_cursor(const Vector2i &p) {
    int lineHeight = fontSize() + 4;
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(m_ctx);
    int textAreaTop = mPos.y() + m_MarginTop;
    int textAreaLeft = mPos.x() + leftMargin + lineNumMargin;
    int line = (p.y() - textAreaTop + m_scroll_offset.y()) / lineHeight;
    line = std::max(0, std::min(line, (int)m_document.lines().size() - 1));
    float localX = (float)(p.x() - textAreaLeft + m_scroll_offset.x());
    const std::string &lineStr = m_document.getLine(line);
    int bestCol = 0;
    float bestDiff = 1e9f;
    for (int c = 0; c <= (int)lineStr.size(); ++c) {
        float w = measureLineSubstringWidth(lineStr, c, nullptr);
        float diff = std::fabs(w - localX);
        if (diff < bestDiff) {
            bestDiff = diff;
            bestCol = c;
        }
    }
    bestCol = std::max(0, std::min(bestCol, (int)lineStr.size()));
    return { static_cast<std::size_t>(std::max(0, line)), static_cast<std::size_t>(bestCol) };
}

//------------------------------------------------------------------------------
// cursor_to_screen_position: Converts a document cursor position to screen coordinates.
Vector2i MultiLineTextBox::cursor_to_screen_position(const TextDocument::Position &cursor) {
    int line = cursor.x();
    int col = cursor.y();
    float textWidth = 0.0f;
    if (line >= 0 && line < (int)m_document.lines().size()) {
        textWidth = measureLineSubstringWidth(m_document.getLine(line), (size_t)col, nullptr);
    }
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(m_ctx);
    int textAreaLeft = mPos.x() + leftMargin + lineNumMargin;
    int x = textAreaLeft - m_scroll_offset.x() + (int)textWidth;
    int y = mPos.y() + m_MarginTop - m_scroll_offset.y() + line * (fontSize() + 4);
    return { x, y };
}

//------------------------------------------------------------------------------
// scrollEvent: Handles scroll wheel events to adjust scroll offsets.
bool MultiLineTextBox::scrollEvent(const Vector2i &p, const Vector2f &rel) {
    ScrollGeometry geo = recomputeGeometry(mSize.x(), mSize.y());
    m_scroll_offset.x() = std::max(0.f, std::min((float)(geo.totalTextWidth - geo.drawRegionWidth),
                                                 m_scroll_offset.x() - 5.0f * rel.x()));
    m_scroll_offset.y() = std::max(0.f, std::min((float)(geo.totalTextHeight - geo.drawRegionHeight),
                                                 m_scroll_offset.y() - 5.0f * rel.y()));
    return true;
}

//------------------------------------------------------------------------------
// mouseMotionEvent: If the mouse rests above text, determines the word under the cursor,
// queries the tooltip provider for matching options, and displays the tooltip.
bool MultiLineTextBox::mouseMotionEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) {
    bool result = Widget::mouseMotionEvent(p, rel, button, modifiers);
    int leftMargin = m_MarginLeft;
    int lineNumMargin = getLineNumberMargin(m_ctx);
    int textAreaLeft = mPos.x() + leftMargin + lineNumMargin;
    int textAreaTop = mPos.y() + m_MarginTop;
    int textAreaRight = mPos.x() + mSize.x();
    int textAreaBottom = mPos.y() + mSize.y();
    if (p.x() >= textAreaLeft && p.x() <= textAreaRight && p.y() >= textAreaTop && p.y() <= textAreaBottom) {
        TextDocument::Position pos = position_to_cursor(p);
        const std::string &line = m_document.getLine(pos.line);
        std::cout << "line: " << line <<std::endl;

        int start = pos.column, end = pos.column;
        while (start > 0 && !std::isspace(line[start - 1])) start--;
        while (end < line.size() && !std::isspace(line[end])) end++;
        if(start > -1 && end < line.size())
        {
            std::string word = line.substr(start, end - start);
            std::cout << "mouse hover on word: " << word <<std::endl;
            if (!word.empty() && m_toolTipper) {

                m_toolTipper->setTooltipCallback([this](const std::string& res)
                {
                    auto options = res;
                    if (!options.empty()) {
                        setTooltip(res);
                    } else {
                        setTooltip("");
                    }

                });

                m_toolTipper->searchAsync(word);

            } else {
                setTooltip("");
            }
        }


    } else {
        setTooltip("");
    }
    return result;
}

} // namespace nanogui

#endif
