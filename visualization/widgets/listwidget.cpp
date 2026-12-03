#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include "listwidget.h"
#include <nanogui/nanogui.h>
#include <nanogui/opengl.h>
#include <cassert>
#include <cmath>
#include <algorithm>
#include <chrono>

namespace nanogui {

    // ----------------------
    // CONSTRUCTORS / DESTRUCTOR
    // ----------------------
    // (Note: New members for drag–drop reordering and new callbacks were added to the class declaration in listwidget.h.)
    ListWidget::ListWidget(Widget *parent,
                           const std::vector<std::string> &data,
                           const std::vector<int> &levels,
                           const std::vector<bool> &selectable,
                           int n_show)
        : Widget(parent), m_nShow(n_show), m_lastClicked(-1),
          m_hscroll(0), m_scroll(0), m_hoveringVScroll(false), m_hoveringHScroll(false),
          m_draggingVScroll(false), m_draggingHScroll(false)
    {
        m_simpleData = data;
        m_count = data.size();

        if (levels.empty())
            m_simpleLevels.assign(m_count, 0);
        else
            m_simpleLevels = levels;

        if (selectable.empty())
            m_simpleSelectable.assign(m_count, true);
        else
            m_simpleSelectable = selectable;

        m_collapsed.assign(m_count, false);

        // We still create a dummy widget template, but we will not rely on its background.
        m_widgetTemplateCreator = [this]() -> Widget* {
            Label *lbl = new Label(this, "");
            lbl->setFontSize(14);
            // Make label transparent to mouse clicks.
            lbl->SetTransparantForMouseClicks(true);
            return lbl;
        };

        m_widgetSpecifyFunction = [this](Widget* w, int index) -> bool {
            if (index < 0 || index >= (int)m_count)
                return false;
            Label *lbl = dynamic_cast<Label*>(w);
            if (!lbl) return false;
            lbl->setCaption(m_simpleData[index]);
            int indent = m_simpleLevels[index] * 10;
            lbl->setPosition(Vector2i(10 + indent, lbl->position().y()));
            // Always set text color to white.
            lbl->setColor(Color(255,255,255,255));
            return true;
        };

        m_callbackSelected = [](int index, bool selected, const std::vector<int> &all) {
            printf("Item %d %s (total %d selected)\n", index, selected ? "selected" : "deselected", (int)all.size());
        };

        if (!m_headerNames.empty()) {
            m_columnWidths.resize(m_headerNames.size());
            int defaultWidth = 80;
            std::fill(m_columnWidths.begin(), m_columnWidths.end(), defaultWidth);
        }
    }

    ListWidget::ListWidget(Widget *parent, int n_show)
        : Widget(parent), m_nShow(n_show), m_lastClicked(-1),
          m_hscroll(0), m_scroll(0), m_hoveringVScroll(false), m_hoveringHScroll(false),
          m_draggingVScroll(false), m_draggingHScroll(false)
    {
        m_count = 0;
    }

    ListWidget::~ListWidget() {
        clearItemWidgets();
    }

    void ListWidget::SetSimpleData( const std::vector<std::string> &data,
                                const std::vector<int> &levels,
                                const std::vector<bool> &selectable)
    {

        //set the data
        m_simpleData = data;
        m_count = data.size();

        if (levels.empty())
            m_simpleLevels.assign(m_count, 0);
        else
            m_simpleLevels = levels;

        if (selectable.empty())
            m_simpleSelectable.assign(m_count, true);
        else
            m_simpleSelectable = selectable;

        m_collapsed.assign(m_count, false);

        //update scroll

        //maintain sorting if it was previously set
    }



    // ----------------------
    // SETTERS
    // ----------------------
    void ListWidget::setNumberOfItems(size_t count) {
        m_count = count;
        m_collapsed.assign(m_count, false);
        updateVisibleWidgets();
    }

    void ListWidget::setAllowMultipleSelect(bool allow) {
        m_allowMultipleSelect = allow;
    }

    void ListWidget::setWidgetTemplateCreator(const std::function<Widget*(void)> &creator) {
        m_widgetTemplateCreator = creator;
    }

    void ListWidget::setWidgetSpecifyFunction(const std::function<bool(Widget*, int)> &specFunc) {
        m_widgetSpecifyFunction = specFunc;
    }

    void ListWidget::setHeaderNames(const std::vector<std::string> &names) {
        m_headerNames = names;
        if (!m_headerNames.empty()) {
            m_columnWidths.resize(m_headerNames.size());
            int defaultWidth = 80;
            std::fill(m_columnWidths.begin(), m_columnWidths.end(), defaultWidth);
        }
    }

    void ListWidget::setSortFunction(std::function<bool(int, int)> sortFunc) {
        m_sortFunction = sortFunc;
    }

    void ListWidget::setCallbackSelected(std::function<void(int, bool, const std::vector<int>&)> callback) {
        m_callbackSelected = callback;
    }

    void ListWidget::setCollapsible(bool collapsible) {
        m_collapsible = collapsible;
    }

    // NEW: Enable or disable drag–drop reordering.
    void ListWidget::setDragDropEnabled(bool enabled) {
        m_enableDragDrop = enabled;
    }

    // NEW: Sets the callback for a single-click on an item.
    void ListWidget::setCallbackSingleClicked(const std::function<void(int)> &callback) {
        m_callbackSingleClicked = callback;
    }

    // NEW: Sets the callback for a double-click on an item.
    void ListWidget::setCallbackDoubleClicked(const std::function<void(int)> &callback) {
        m_callbackDoubleClicked = callback;
    }

    // NEW: Sets the sort function for a specific header index.
    void ListWidget::setSortFunction(int headerIndex, const std::function<bool(int, int)> &sortFunc) {
        if (headerIndex < 0)
            return;
        if ((size_t)headerIndex >= m_sortFunctions.size())
            m_sortFunctions.resize(headerIndex + 1);
        m_sortFunctions[headerIndex] = sortFunc;
    }

    // NEW: Sets the callback for drag–drop reordering.
    void ListWidget::setCallbackReorder(const std::function<void(int, int)> &callback) {
        m_callbackReorder = callback;
    }

    // ----------------------
    // DRAWING & UPDATING
    // ----------------------
    Vector2i ListWidget::preferredSize(NVGcontext *ctx) const {
        int h = headerHeight() + m_nShow * itemHeight() + SCROLLBAR_WIDTH;
        return Vector2i(200, h);
    }

    // Helper function to draw one item (using NanoVG directly).
    // absContentPos is the absolute coordinate of the content area.
    void ListWidget::drawItem(NVGcontext *ctx, const Geometry &geom, const Vector2i &absContentPos,
                              int visualIndex, int dataIndex, int row, int yOffset) {
        // Compute the absolute y position of this item row.
        int itemY = absContentPos.y() + row * itemHeight() - yOffset;
        // Determine background color.
        bool selected = (std::find(m_selected.begin(), m_selected.end(), dataIndex) != m_selected.end());
        NVGcolor bgColor;
        if (selected) {
            bgColor = nvgRGBA(0,120,215,255); // blue highlight
        } else {
            // Alternating: even rows light gray, odd rows slightly darker.
            if ((visualIndex % 2) == 0)
                bgColor = nvgRGBA(140,140,140,255);
            else
                bgColor = nvgRGBA(160,160,160,255);
        }
        // Draw the background rectangle.
        nvgBeginPath(ctx);
        nvgRect(ctx, absContentPos.x(), itemY, geom.contentSize.x(), itemHeight());
        nvgFillColor(ctx, bgColor);
        nvgFill(ctx);

        // Draw a subtle separator line at the bottom of the row.
        nvgBeginPath(ctx);
        nvgMoveTo(ctx, absContentPos.x(), itemY + itemHeight() - 0.5f);
        nvgLineTo(ctx, absContentPos.x() + geom.contentSize.x(), itemY + itemHeight() - 0.5f);
        nvgStrokeColor(ctx, nvgRGBA(180,180,180,255));
        nvgStroke(ctx);

        // Draw the text in white.
        nvgFontSize(ctx, 14.0f);
        nvgFontFace(ctx, "sans");
        nvgFillColor(ctx, nvgRGBA(255,255,255,255));
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        int indent = m_simpleLevels[dataIndex] * 10;
        int textX = absContentPos.x() + 10 + indent;
        int textY = itemY + itemHeight() / 2;
        nvgText(ctx, textX, textY, m_simpleData[dataIndex].c_str(), nullptr);
    }

    void ListWidget::draw(NVGcontext *ctx) {
        // Draw full widget background (medium gray) and border.
        nvgBeginPath(ctx);
        nvgRect(ctx, mPos.x(), mPos.y(), mSize.x(), mSize.y());
        nvgFillColor(ctx, nvgRGBA(128,128,128,255));
        nvgFill(ctx);

        nvgBeginPath(ctx);
        nvgRoundedRect(ctx, mPos.x() + 0.5f, mPos.y() + 0.5f,
                       mSize.x() - 1, mSize.y() - 1, 2.5f);
        nvgStrokeColor(ctx, nvgRGBA(0,0,0,180));
        nvgStroke(ctx);

        // Compute geometry in local coordinates.
        Geometry geom = computeGeometry(this);


        // Convert local geometry to absolute coordinates.
        Vector2i absHeaderPos  = mPos + geom.headerPos;
        Vector2i absContentPos = mPos + geom.contentPos;
        Vector2i absVScrollPos = mPos + geom.vScrollBarPos;
        Vector2i absHScrollPos = mPos + geom.hScrollBarPos;
        Vector2i absCornerPos  = mPos + geom.cornerPos;

        // --- Draw header (if any) ---
        if (!m_headerNames.empty())
            drawHeader(ctx, absHeaderPos, geom.headerSize);

        // --- Draw content area ---
        nvgSave(ctx);
        nvgScissor(ctx, absContentPos.x(), absContentPos.y(),
                   geom.contentSize.x(), geom.contentSize.y());

        // Fill entire content area with a slightly lighter background for empty region.
        nvgBeginPath(ctx);
        nvgRect(ctx, absContentPos.x(), absContentPos.y(),
                geom.contentSize.x(), geom.contentSize.y());
        nvgFillColor(ctx, nvgRGBA(150,150,150,255));
        nvgFill(ctx);

        // Draw items directly.
        int availHeight = geom.contentSize.y();
        int numRows = availHeight / itemHeight() + 2;
        int firstVisualIndex = m_scroll / itemHeight();
        int yOffset = m_scroll % itemHeight();

        for (int row = 0; row < numRows; row++) {
            int visualIndex = firstVisualIndex + row;
            int dataIndex = -1;
            if (m_isSorted && !m_sortIndices.empty()) {
                if (visualIndex < (int)m_count)
                    dataIndex = m_sortIndices[visualIndex];
            } else {
                dataIndex = dataIndexFromVisualIndex(visualIndex);
            }
            if (dataIndex < 0 || dataIndex >= (int)m_count)
                continue;
            drawItem(ctx, geom, absContentPos, visualIndex, dataIndex, row, yOffset);
        }
        nvgRestore(ctx);

        // --- Draw vertical scrollbar if needed ---
        int totalContentHeight = effectiveItemCount() * itemHeight();
        if (totalContentHeight > geom.contentSize.y()) {
            float visibleRatio = (float)geom.contentSize.y() / (float)totalContentHeight;
            int vThumbHeight = std::max((int)(geom.contentSize.y() * visibleRatio), 10);
            int vMaxScroll = totalContentHeight - geom.contentSize.y();
            int vThumbPosY = (vMaxScroll > 0) ? (int)((float)m_scroll / vMaxScroll * (geom.contentSize.y() - vThumbHeight)) : 0;

            NVGcolor trackCol = m_hoveringVScroll ? nvgRGBA(32,32,32,255) : nvgRGBA(32,32,32,200);
            NVGcolor thumbCol = m_hoveringVScroll ? nvgRGBA(220,220,220,255) : nvgRGBA(100,100,100,200);
            NVGpaint vTrackPaint = nvgBoxGradient(ctx,
                absVScrollPos.x() + 1, absVScrollPos.y() + 1,
                geom.vScrollBarSize.x() - 2, geom.vScrollBarSize.y() - 2,
                3, 4, trackCol, nvgRGBA(0,0,0,255));

            nvgBeginPath(ctx);
            nvgRoundedRect(ctx, absVScrollPos.x(), absVScrollPos.y(),
                           geom.vScrollBarSize.x(), geom.vScrollBarSize.y(), 3);
            nvgFillPaint(ctx, vTrackPaint);
            nvgFill(ctx);

            NVGpaint vThumbPaint = nvgBoxGradient(ctx,
                absVScrollPos.x() + 1, absVScrollPos.y() + vThumbPosY + 1,
                geom.vScrollBarSize.x() - 2, vThumbHeight - 2,
                3, 4, thumbCol, nvgRGBA(128,100,128,255));
            nvgBeginPath(ctx);
            nvgRoundedRect(ctx, absVScrollPos.x() + 1, absVScrollPos.y() + vThumbPosY + 1,
                           geom.vScrollBarSize.x() - 2, vThumbHeight - 2, 2);
            nvgFillPaint(ctx, vThumbPaint);
            nvgFill(ctx);
        }

        // --- Draw horizontal scrollbar if needed ---
        int totalContentWidth = 0;
        if (!m_headerNames.empty()) {
            for (size_t i = 0; i < m_columnWidths.size(); i++)
                totalContentWidth += m_columnWidths[i];
        } else {
            totalContentWidth = geom.contentSize.x();
        }
        if (totalContentWidth > geom.contentSize.x()) {
            float visibleRatio = (float)geom.contentSize.x() / (float)totalContentWidth;
            int hThumbWidth = std::max((int)(geom.contentSize.x() * visibleRatio), 10);
            int hMaxScroll = totalContentWidth - geom.contentSize.x();
            int hThumbPosX = (hMaxScroll > 0) ? (int)((float)m_hscroll / hMaxScroll * (geom.contentSize.x() - hThumbWidth)) : 0;

            NVGcolor trackCol = m_hoveringHScroll ? nvgRGBA(32,32,32,255) : nvgRGBA(32,32,32,200);
            NVGcolor thumbCol = m_hoveringHScroll ? nvgRGBA(220,220,220,255) : nvgRGBA(100,100,100,200);
            NVGpaint hTrackPaint = nvgBoxGradient(ctx,
                absHScrollPos.x() + 1, absHScrollPos.y() + 1,
                geom.hScrollBarSize.x() - 2, geom.hScrollBarSize.y() - 2,
                3, 4, trackCol, nvgRGBA(0,0,0,255));
            nvgBeginPath(ctx);
            nvgRoundedRect(ctx, absHScrollPos.x(), absHScrollPos.y(),
                           geom.hScrollBarSize.x(), geom.hScrollBarSize.y(), 3);
            nvgFillPaint(ctx, hTrackPaint);
            nvgFill(ctx);

            NVGpaint hThumbPaint = nvgBoxGradient(ctx,
                absHScrollPos.x() + 1 + hThumbPosX, absHScrollPos.y() + 1,
                hThumbWidth - 2, geom.hScrollBarSize.y() - 2,
                3, 4, thumbCol, nvgRGBA(128,128,128,255));
            nvgBeginPath(ctx);
            nvgRoundedRect(ctx, absHScrollPos.x() + 1 + hThumbPosX, absHScrollPos.y() + 1,
                           hThumbWidth - 2, geom.hScrollBarSize.y() - 2, 2);
            nvgFillPaint(ctx, hThumbPaint);
            nvgFill(ctx);
        } else {
            nvgBeginPath(ctx);
            nvgRect(ctx, absHScrollPos.x(), absHScrollPos.y(),
                    geom.hScrollBarSize.x(), geom.hScrollBarSize.y());
            nvgFillColor(ctx, nvgRGBA(128,128,128,255));
            nvgFill(ctx);
        }

        // --- Draw corner rectangle ---
        nvgBeginPath(ctx);
        nvgRect(ctx, (mPos + geom.cornerPos).x(), (mPos + geom.cornerPos).y(),
                geom.cornerSize.x(), geom.cornerSize.y());
        nvgFillColor(ctx, mTheme->mWindowFillFocused);
        nvgFill(ctx);

        // --- Draw dragged item (if any) ---
        if (m_enableDragDrop && m_isItemDragging && m_dragCandidateIndex != -1) {
            // Draw a semi-transparent copy of the dragged item at the current drag position.
            int itemW = geom.contentSize.x();
            int itemH = itemHeight();
            // m_lastDragPos is in local coordinates.
            int drawX = m_lastDragPos.x() - m_draggingItemOffset.x() + mPos.x() + geom.contentPos.x();
            int drawY = m_lastDragPos.y() - m_draggingItemOffset.y() + mPos.y() + geom.contentPos.y();
            nvgSave(ctx);
            NVGcolor floatBg = nvgRGBA(0, 120, 215, 150); // semi-transparent blue
            nvgBeginPath(ctx);
            nvgRect(ctx, drawX, drawY, itemW, itemH);
            nvgFillColor(ctx, floatBg);
            nvgFill(ctx);
            // Draw the text.
            nvgFontSize(ctx, 14.0f);
            nvgFontFace(ctx, "sans");
            nvgFillColor(ctx, nvgRGBA(255,255,255,255));
            nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            int indent = m_simpleLevels.size() > 0? m_simpleLevels[m_dragCandidateIndex] * 10:0;
            nvgText(ctx, drawX + 10 + indent, drawY + itemH/2,
                    m_simpleData[m_dragCandidateIndex].c_str(), nullptr);
            nvgRestore(ctx);

            // Draw insertion indicator line.
            int indicatorY = mPos.y() + geom.contentPos.y() - m_scroll + m_dropInsertIndex * itemHeight();
            nvgBeginPath(ctx);
            nvgMoveTo(ctx, mPos.x() + geom.contentPos.x(), indicatorY);
            nvgLineTo(ctx, mPos.x() + geom.contentPos.x() + geom.contentSize.x(), indicatorY);
            nvgStrokeColor(ctx, nvgRGBA(255,255,0,255));
            nvgStroke(ctx);
        }
    }

    // Draw the header row with column names and vertical separators.
    // The drawing is clipped to the header’s horizontal region.
    void ListWidget::drawHeader(NVGcontext *ctx, const Vector2i &absHeaderPos, const Vector2i &headerSize) {
        nvgSave(ctx);
        nvgScissor(ctx, absHeaderPos.x(), absHeaderPos.y(), headerSize.x(), headerSize.y());
        nvgBeginPath(ctx);
        nvgRect(ctx, absHeaderPos.x(), absHeaderPos.y(), headerSize.x(), headerSize.y());
        NVGpaint headerBg = nvgBoxGradient(ctx,
            absHeaderPos.x(), absHeaderPos.y(),
            headerSize.x(), headerSize.y(), 3, 4,
            nvgRGBA(130,130,130,255), nvgRGBA(90,90,90,255));
        nvgFillPaint(ctx, headerBg);
        nvgFill(ctx);

        int x = absHeaderPos.x();
        for (size_t i = 0; i < m_headerNames.size(); i++) {
            int colWidth = (i < m_columnWidths.size() ? m_columnWidths[i] : 80);
            nvgFontSize(ctx, 14.0f);
            nvgFillColor(ctx, nvgRGBA(0,0,0,255));
            nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            nvgText(ctx, x + 5, absHeaderPos.y() + headerSize.y() / 2, m_headerNames[i].c_str(), nullptr);

            // NEW: If this is the sorted header, draw a triangle indicating sort order.
            if ((int)i == m_sortedHeaderIndex) {
                float triangleSize = 8.0f;
                float triX = x + colWidth - 15; // near the right edge of the column
                float centerY = absHeaderPos.y() + headerSize.y() / 2;
                nvgBeginPath(ctx);
                if (m_sortAscending) {
                    // Triangle pointing up
                    nvgMoveTo(ctx, triX, centerY + triangleSize/2);
                    nvgLineTo(ctx, triX + triangleSize, centerY + triangleSize/2);
                    nvgLineTo(ctx, triX + triangleSize/2, centerY - triangleSize/2);
                } else {
                    // Triangle pointing down
                    nvgMoveTo(ctx, triX, centerY - triangleSize/2);
                    nvgLineTo(ctx, triX + triangleSize, centerY - triangleSize/2);
                    nvgLineTo(ctx, triX + triangleSize/2, centerY + triangleSize/2);
                }
                nvgClosePath(ctx);
                nvgFillColor(ctx, nvgRGBA(0,0,0,255));
                nvgFill(ctx);
            }

            // Draw vertical separator.
            nvgBeginPath(ctx);
            nvgMoveTo(ctx, x + colWidth, absHeaderPos.y());
            nvgLineTo(ctx, x + colWidth, absHeaderPos.y() + headerSize.y());
            nvgStrokeColor(ctx, mTheme->mWindowFillFocused);
            nvgStroke(ctx);
            x += colWidth;
        }
        nvgRestore(ctx);
    }

    // Update (or create) the pool of visible item widgets and draw each item.
    // (Since items are drawn directly, this function is a no–op.)
    void ListWidget::updateVisibleDrawWidgets(NVGcontext *ctx) {
        Geometry geom = computeGeometry(this);
        int availHeight = geom.contentSize.y();
        int numRows = availHeight / itemHeight() + 2;
        int firstVisualIndex = m_scroll / itemHeight();
        int yOffset = m_scroll % itemHeight();

        Vector2i absContentPos = mPos + geom.contentPos;
        for (int row = 0; row < numRows; row++) {
            int visualIndex = firstVisualIndex + row;
            int dataIndex = -1;
            if (m_isSorted && !m_sortIndices.empty()) {
                if (visualIndex < (int)m_count)
                    dataIndex = m_sortIndices[visualIndex];
            } else {
                dataIndex = dataIndexFromVisualIndex(visualIndex);
            }
            if (dataIndex < 0 || dataIndex >= (int)m_count)
                continue;
            drawItem(ctx, geom, absContentPos, visualIndex, dataIndex, row, yOffset);
        }
    }

    // (No longer managing a pool of child widgets.)
    void ListWidget::updateVisibleWidgets() {
        // No–op since items are drawn directly.
    }

    // Returns the effective number of items (taking collapsing into account).
    size_t ListWidget::effectiveItemCount() const {
        if (!m_collapsible || m_simpleLevels.empty())
            return m_count;
        size_t count = 0;
        int collapseLevel = -1;
        for (size_t i = 0; i < m_count; i++) {
            int level = m_simpleLevels[i];
            if (collapseLevel != -1 && level > collapseLevel)
                continue;
            collapseLevel = -1;
            count++;
            if (m_collapsible && !m_simpleSelectable[i] && m_collapsed[i])
                collapseLevel = level;
        }
        return count;
    }

    // Given a visual (row) index, return the corresponding data index.
    int ListWidget::dataIndexFromVisualIndex(size_t visualIndex) const {
        if (!m_collapsible || m_simpleLevels.empty()) {
            return visualIndex < m_count ? (int)visualIndex : -1;
        }
        size_t count = 0;
        int collapseLevel = -1;
        for (size_t i = 0; i < m_count; i++) {
            int level = m_simpleLevels[i];
            if (collapseLevel != -1 && level > collapseLevel)
                continue;
            collapseLevel = -1;
            if (count == visualIndex)
                return (int)i;
            count++;
            if (m_collapsible && !m_simpleSelectable[i] && m_collapsed[i])
                collapseLevel = level;
        }
        return -1;
    }

    // If a sort function is provided, sort the items.
    void ListWidget::sortData() {
        // If no specific header is set for sorting, fall back to the default sort function.
        if (m_sortedHeaderIndex < 0) {
            if (!m_sortFunction)
                return;
            m_sortIndices.resize(m_count);
            for (size_t i = 0; i < m_count; i++)
                m_sortIndices[i] = i;
            std::sort(m_sortIndices.begin(), m_sortIndices.end(), [this](int a, int b) {
                return m_sortFunction(a, b);
            });
            m_isSorted = true;
            return;
        }
        // Use the sort function for the sorted header column if available.
        if (m_sortedHeaderIndex < (int)m_sortFunctions.size() && m_sortFunctions[m_sortedHeaderIndex]) {
            auto sortFunc = m_sortFunctions[m_sortedHeaderIndex];
            m_sortIndices.resize(m_count);
            for (size_t i = 0; i < m_count; i++)
                m_sortIndices[i] = i;
            if (m_sortAscending) {
                std::sort(m_sortIndices.begin(), m_sortIndices.end(), [this, sortFunc](int a, int b) {
                    return sortFunc(a, b);
                });
            } else {
                std::sort(m_sortIndices.begin(), m_sortIndices.end(), [this, sortFunc](int a, int b) {
                    return !sortFunc(a, b);
                });
            }
            m_isSorted = true;
        }
    }

    // Delete all the item widgets.
    void ListWidget::clearItemWidgets() {
        // No widget pool is used since items are drawn directly.
    }

    // ----------------------
    // EVENT HANDLING
    // ----------------------
    // Selection and (optional) drag–drop reordering:
    bool ListWidget::mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) {
        // Compute local mouse coordinates.
        Vector2i local = p - mPos;
        Geometry geom = computeGeometry(this);

        // --- Header hit test (for resizing/sorting) ---
        int headerCol = -1;
        if (local.y() < headerHeight()) {
            if (headerHitTest(local, headerCol)) {
                if (down && headerCol != -1) {
                    m_resizingColumn = headerCol;
                    m_resizeStartX = local.x();
                    m_initialColumnWidth = (headerCol < (int)m_columnWidths.size() ? m_columnWidths[headerCol] : 80);
                    return true;
                } else if (!down && m_resizingColumn != -1) {
                    m_resizingColumn = -1;
                    return true;
                }
            }
            // NEW: Header click for sorting.
            if (down) {
                int col = -1;
                int x = 0;
                for (size_t i = 0; i < m_headerNames.size(); i++) {
                    int colWidth = (i < m_columnWidths.size() ? m_columnWidths[i] : 80);
                    if (local.x() >= x && local.x() < x + colWidth) {
                        col = i;
                        break;
                    }
                    x += colWidth;
                }
                if (col != -1) {
                    if (m_sortedHeaderIndex == col)
                        m_sortAscending = !m_sortAscending;
                    else {
                        m_sortedHeaderIndex = col;
                        m_sortAscending = true;
                    }
                    sortData();
                    updateVisibleWidgets();
                }
                return true;
            }
        }

        // --- Scrollbar hit testing (unchanged) ---
        if (local.x() >= geom.vScrollBarPos.x() &&
            local.x() < geom.vScrollBarPos.x() + geom.vScrollBarSize.x() &&
            local.y() >= geom.vScrollBarPos.y() &&
            local.y() < geom.vScrollBarPos.y() + geom.vScrollBarSize.y())
        {
            int totalContentHeight = effectiveItemCount() * itemHeight();
            if (totalContentHeight > geom.contentSize.y()) {
                float visibleRatio = (float)geom.contentSize.y() / (float)totalContentHeight;
                int vThumbHeight = std::max((int)(geom.contentSize.y() * visibleRatio), 10);
                int vMaxScroll = totalContentHeight - geom.contentSize.y();
                int vThumbPosY = (vMaxScroll > 0) ? (int)((float)m_scroll / vMaxScroll * (geom.contentSize.y() - vThumbHeight)) : 0;
                if (local.y() >= geom.vScrollBarPos.y() + vThumbPosY &&
                    local.y() < geom.vScrollBarPos.y() + vThumbPosY + vThumbHeight)
                {
                    if (down) {
                        m_draggingVScroll = true;
                        m_vScrollDragOffset = local.y() - (geom.vScrollBarPos.y() + vThumbPosY);
                    } else {
                        m_draggingVScroll = false;
                    }
                    return true;
                } else {
                    if (down) {
                        int thumbCenter = vThumbHeight / 2;
                        int newThumbPosY = local.y() - thumbCenter;
                        newThumbPosY = std::max(0, std::min(newThumbPosY, geom.contentSize.y() - vThumbHeight));
                        m_scroll = (int)((float)newThumbPosY / (geom.contentSize.y() - vThumbHeight) * vMaxScroll);
                        updateVisibleWidgets();
                    }
                    return true;
                }
            }
        }
        if (local.y() >= geom.hScrollBarPos.y() &&
            local.y() < geom.hScrollBarPos.y() + geom.hScrollBarSize.y() &&
            local.x() >= geom.hScrollBarPos.x() &&
            local.x() < geom.hScrollBarPos.x() + geom.hScrollBarSize.x())
        {
            int totalContentWidth = 0;
            if (!m_headerNames.empty()) {
                for (size_t i = 0; i < m_columnWidths.size(); i++)
                    totalContentWidth += m_columnWidths[i];
            } else {
                totalContentWidth = geom.contentSize.x();
            }
            if (totalContentWidth > geom.contentSize.x()) {
                float visibleRatio = (float)geom.contentSize.x() / (float)totalContentWidth;
                int hThumbWidth = std::max((int)(geom.contentSize.x() * visibleRatio), 10);
                int hMaxScroll = totalContentWidth - geom.contentSize.x();
                int hThumbPosX = (hMaxScroll > 0) ? (int)((float)m_hscroll / hMaxScroll * (geom.contentSize.x() - hThumbWidth)) : 0;
                if (local.x() >= geom.hScrollBarPos.x() + hThumbPosX &&
                    local.x() < geom.hScrollBarPos.x() + hThumbPosX + hThumbWidth)
                {
                    if (down) {
                        m_draggingHScroll = true;
                        m_hScrollDragOffset = local.x() - (geom.hScrollBarPos.x() + hThumbPosX);
                    } else {
                        m_draggingHScroll = false;
                    }
                    return true;
                } else {
                    if (down) {
                        int thumbCenter = hThumbWidth / 2;
                        int newThumbPosX = local.x() - thumbCenter;
                        newThumbPosX = std::max(0, std::min(newThumbPosX, geom.contentSize.x() - hThumbWidth));
                        m_hscroll = (int)((float)newThumbPosX / (geom.contentSize.x() - hThumbWidth) * hMaxScroll);
                        updateVisibleWidgets();
                    }
                    return true;
                }
            }
        }

        // --- Process clicks in the content area ---
        if (local.y() >= geom.contentPos.y() && local.y() < geom.contentPos.y() + geom.contentSize.y()) {
            int localY = local.y() - geom.contentPos.y();
            int visualIndex = (localY + m_scroll) / itemHeight();
            int dataIndex = -1;
            if (m_isSorted && !m_sortIndices.empty()) {
                if (visualIndex < (int)m_count)
                    dataIndex = m_sortIndices[visualIndex];
            } else {
                dataIndex = dataIndexFromVisualIndex(visualIndex);
            }
            if (dataIndex < 0 || dataIndex >= (int)m_count)
                return false;

            if (m_enableDragDrop) {
                if (down) {
                    m_dragCandidateIndex = dataIndex;
                    m_dragStartPos = local;
                    m_lastDragPos = local;
                    m_isItemDragging = false; // not dragging yet
                    mTooltip = "";
                    return true;
                } else { // mouse button release
                    if (m_isItemDragging) {
                        // Finalize drag–drop: determine drop index and reorder.
                        if (m_dropInsertIndex < 0) m_dropInsertIndex = 0;
                        if (m_dropInsertIndex > (int)m_count) m_dropInsertIndex = m_count;
                        if (m_dragCandidateIndex != m_dropInsertIndex && m_dragCandidateIndex != -1) {
                            int fromIndex = m_dragCandidateIndex;
                            int toIndex = m_dropInsertIndex;
                            if (toIndex > fromIndex) toIndex--; // account for removal shift

                            int originalIndex = fromIndex;
                            auto moveItem = [fromIndex, toIndex](auto &vec) {
                                auto item = vec[fromIndex];
                                vec.erase(vec.begin() + fromIndex);
                                vec.insert(vec.begin() + toIndex, item);
                            };
                            moveItem(m_simpleData);
                            moveItem(m_simpleLevels);
                            moveItem(m_simpleSelectable);
                            moveItem(m_collapsed);
                            // NEW: Call reordering callback if set.
                            if (m_callbackReorder)
                                m_callbackReorder(originalIndex, toIndex);
                        }
                        m_isItemDragging = false;
                        m_dragCandidateIndex = -1;
                        mTooltip = "";
                        updateVisibleWidgets();
                        return true;
                    } else {
                        // It was a simple click (no drag) so process selection normally.
                        m_selected.clear();
                        m_selected.push_back(dataIndex);
                        m_lastClicked = dataIndex;
                        if (m_callbackSelected)
                            m_callbackSelected(dataIndex, true, std::vector<int>(m_selected.begin(), m_selected.end()));

                        // NEW: Double-click detection.
                        if(button == GLFW_MOUSE_BUTTON_1){
                            double currentTime = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                            if (currentTime - m_lastClickTime < m_doubleClickThreshold && m_lastClicked == dataIndex) {
                                if (m_callbackDoubleClicked)
                                    m_callbackDoubleClicked(dataIndex);
                            } else {
                                if (m_callbackSingleClicked)
                                    m_callbackSingleClicked(dataIndex);
                            }
                            m_lastClickTime = currentTime;
                        }

                        if(m_CallBackCreateContextMenu && !down && button == GLFW_MOUSE_BUTTON_2)
                        {
                            screen()->openContextMenu(m_CallBackCreateContextMenu(m_selected), p, [&,this](std::string x) {
                               if(m_CallBackContextMenu)
                               {
                                   m_CallBackContextMenu(m_selected,x);
                               }
                            });
                        }

                        m_dragCandidateIndex = -1;
                        updateVisibleWidgets();
                        return true;
                    }
                }
            } else {
                if (m_allowMultipleSelect) {
                    if ((modifiers & GLFW_MOD_SHIFT) && m_lastClicked != -1) {
                        selectRange(m_lastClicked, dataIndex);
                    } else if ((modifiers & GLFW_MOD_CONTROL) && down) {
                        auto it = std::find(m_selected.begin(), m_selected.end(), dataIndex);
                        if (it != m_selected.end())
                            m_selected.erase(it);
                        else
                            m_selected.push_back(dataIndex);
                        m_lastClicked = dataIndex;
                    } else if(down && !(modifiers & GLFW_MOD_CONTROL)){
                        m_selected.clear();
                        m_selected.push_back(dataIndex);
                        m_lastClicked = dataIndex;
                    }
                } else {
                    m_selected.clear();
                    m_selected.push_back(dataIndex);
                    m_lastClicked = dataIndex;
                }
                if (m_callbackSelected)
                    m_callbackSelected(dataIndex, true, std::vector<int>(m_selected.begin(), m_selected.end()));

                // NEW: Double-click detection.
                if (!down && (button == GLFW_MOUSE_BUTTON_1)) {
                    double currentTime = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
                    if (currentTime - m_lastClickTime < m_doubleClickThreshold && m_lastClicked == dataIndex) {
                        if (m_callbackDoubleClicked)
                            m_callbackDoubleClicked(dataIndex);
                    } else {
                        if (m_callbackSingleClicked)
                            m_callbackSingleClicked(dataIndex);
                    }
                    m_lastClickTime = currentTime;
                }
                if(m_CallBackCreateContextMenu && !down && button == GLFW_MOUSE_BUTTON_2)
                {
                    screen()->openContextMenu(m_CallBackCreateContextMenu(m_selected), p, [&,this](std::string x) {
                       if(m_CallBackContextMenu)
                       {
                           m_CallBackContextMenu(m_selected,x);
                       }
                    });
                }


                updateVisibleWidgets();
                return true;
            }
        }

        // On mouse button release, clear any drag–drop candidate.
        if (!down) {
            m_dragCandidateIndex = -1;
            m_isItemDragging = false;
        }
        return Widget::mouseButtonEvent(p, button, down, modifiers);
    }

    bool ListWidget::mouseDragEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) {
        Geometry geom = computeGeometry(this);
        Vector2i local = p - mPos;
        // Handle column resizing.
        if (m_resizingColumn != -1) {
            int newWidth = m_initialColumnWidth + (local.x() - m_resizeStartX);
            newWidth = std::max(20, newWidth);
            if (m_resizingColumn < (int)m_columnWidths.size())
                m_columnWidths[m_resizingColumn] = newWidth;
            return true;
        }
        // Handle scrollbar dragging.
        if (m_draggingVScroll) {
            int totalContentHeight = effectiveItemCount() * itemHeight();
            int contentHeight = geom.contentSize.y();
            if(totalContentHeight > contentHeight) {
                float visibleRatio = (float)contentHeight / totalContentHeight;
                int vThumbHeight = std::max((int)(contentHeight * visibleRatio), 10);
                int vMaxScroll = totalContentHeight - contentHeight;
                int newThumbPosY = local.y() - m_vScrollDragOffset - geom.vScrollBarPos.y();
                newThumbPosY = std::max(0, std::min(newThumbPosY, contentHeight - vThumbHeight));
                m_scroll = (int)((float)newThumbPosY / (contentHeight - vThumbHeight) * vMaxScroll);
                updateVisibleWidgets();
            }
            return true;
        }
        if (m_draggingHScroll) {
            int totalContentWidth = 0;
            if (!m_headerNames.empty()) {
                for (size_t i = 0; i < m_columnWidths.size(); i++)
                    totalContentWidth += m_columnWidths[i];
            } else {
                totalContentWidth = geom.contentSize.x();
            }
            int contentWidth = geom.contentSize.x();
            if(totalContentWidth > contentWidth) {
                float visibleRatio = (float)contentWidth / totalContentWidth;
                int hThumbWidth = std::max((int)(contentWidth * visibleRatio), 10);
                int hMaxScroll = totalContentWidth - contentWidth;
                int newThumbPosX = local.x() - m_hScrollDragOffset - geom.hScrollBarPos.x();
                newThumbPosX = std::max(0, std::min(newThumbPosX, contentWidth - hThumbWidth));
                m_hscroll = (int)((float)newThumbPosX / (contentWidth - hThumbWidth) * hMaxScroll);
                updateVisibleWidgets();
            }
            return true;
        }
        // --- Handle drag–drop reordering if enabled ---
        if (m_enableDragDrop && m_dragCandidateIndex != -1) {
            if (!m_isItemDragging) {
                if ((local - m_dragStartPos).squaredNorm() > 9) { // threshold ~3 pixels
                    m_isItemDragging = true;
                    int row = (m_dragStartPos.y() - geom.contentPos.y() + m_scroll) / itemHeight();
                    int itemTop = geom.contentPos.y() + row * itemHeight() - m_scroll;
                    m_draggingItemOffset = m_dragStartPos - Vector2i(0, itemTop);
                    mTooltip = "Dragging: " + m_simpleData[m_dragCandidateIndex];
                    m_lastAutoScrollTime = std::chrono::duration<double>(
                        std::chrono::steady_clock::now().time_since_epoch()).count();
                }
            }
            if (m_isItemDragging) {
                m_lastDragPos = local;
                int localContentY = local.y() - geom.contentPos.y();
                int newIndex = (localContentY + m_scroll) / itemHeight();
                newIndex = std::max(0, std::min(newIndex, (int)effectiveItemCount()));
                m_dropInsertIndex = newIndex;

                double currentTime = std::chrono::duration<double>(
                    std::chrono::steady_clock::now().time_since_epoch()).count();
                double dt = currentTime - m_lastAutoScrollTime;
                m_lastAutoScrollTime = currentTime;
                const int autoScrollSpeed = 5 * itemHeight();
                if (local.y() < geom.contentPos.y()) {
                    m_scroll = std::max(0, m_scroll - (int)(autoScrollSpeed * dt));
                    updateVisibleWidgets();
                } else if (local.y() > geom.contentPos.y() + geom.contentSize.y()) {
                    int totalHeight = effectiveItemCount() * itemHeight();
                    int contentHeight = geom.contentSize.y();
                    m_scroll = std::min(totalHeight - contentHeight, m_scroll + (int)(autoScrollSpeed * dt));
                    updateVisibleWidgets();
                }
                return true;
            }
        }
        return Widget::mouseDragEvent(p, rel, button, modifiers);
    }

    bool ListWidget::scrollEvent(const Vector2i &p, const Vector2f &rel) {
        // Vertical scrolling.
        int totalHeight = effectiveItemCount() * itemHeight();
        m_scroll -= (int)(rel.y() * SCROLL_SPEED);
        int contentHeight = computeGeometry(this).contentSize.y();
        m_scroll = std::max(0, std::min(m_scroll, totalHeight - contentHeight));

        // Horizontal scrolling.
        Geometry geom = computeGeometry(this);
        int totalWidth = 0;
        if (!m_headerNames.empty()) {
            for (size_t i = 0; i < m_columnWidths.size(); i++)
                totalWidth += m_columnWidths[i];
        } else {
            totalWidth = geom.contentSize.x();
        }
        m_hscroll -= (int)(rel.x() * SCROLL_SPEED);
        int maxHScroll = std::max(0, totalWidth - geom.contentSize.x());
        m_hscroll = std::max(0, std::min(m_hscroll, maxHScroll));

        updateVisibleWidgets();
        return true;
    }

    bool ListWidget::keyboardEvent(int key, int scancode, int action, int modifiers) {
        return Widget::keyboardEvent(key, scancode, action, modifiers);
    }

    bool ListWidget::keyboardCharacterEvent(unsigned int code) {
        return Widget::keyboardCharacterEvent(code);
    }

    bool ListWidget::mouseMotionEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) {
        Geometry geom = computeGeometry(this);
        Vector2i local = p - mPos;
        // Update header cursor: if in header area and near a split line, change cursor.
        if (local.y() < headerHeight()) {
            int headerCol = -1;
            if (headerHitTest(local, headerCol))
                setCursor(Cursor::HResize);
            else
                setCursor(Cursor::Arrow);
        } else {
            setCursor(Cursor::Arrow);
        }
        // Update vertical scrollbar hover state.
        if (local.x() >= geom.vScrollBarPos.x() && local.x() < geom.vScrollBarPos.x() + geom.vScrollBarSize.x() &&
            local.y() >= geom.vScrollBarPos.y() && local.y() < geom.vScrollBarPos.y() + geom.vScrollBarSize.y())
            m_hoveringVScroll = true;
        else
            m_hoveringVScroll = false;
        // Update horizontal scrollbar hover state.
        if (local.x() >= geom.hScrollBarPos.x() && local.x() < geom.hScrollBarPos.x() + geom.hScrollBarSize.x() &&
            local.y() >= geom.hScrollBarPos.y() && local.y() < geom.hScrollBarPos.y() + geom.hScrollBarSize.y())
            m_hoveringHScroll = true;
        else
            m_hoveringHScroll = false;

        // If dragging an item, update the tooltip.
        if (m_enableDragDrop && m_isItemDragging)
            mTooltip = "Dragging: " + m_simpleData[m_dragCandidateIndex];

        return Widget::mouseMotionEvent(p, rel, button, modifiers);
    }

    // ----------------------
    // HEADER HIT-TEST (in local coordinates)
    // ----------------------
    bool ListWidget::headerHitTest(const Vector2i &p, int &column) {
        if (p.y() >= headerHeight())
            return false;
        int x = 0; // header is at top–left in local coordinates.
        for (size_t i = 0; i < m_headerNames.size(); i++) {
            int colWidth = (i < m_columnWidths.size() ? m_columnWidths[i] : 80);
            if (std::abs(p.x() - (x + colWidth)) < 5) {
                column = (int)i;
                return true;
            }
            x += colWidth;
        }
        column = -1;
        return true;
    }

    // ----------------------
    // HELPER FUNCTIONS
    // ----------------------
    void ListWidget::selectRange(int start, int end) {
        m_selected.clear();
        int s = std::min(start, end);
        int e = std::max(start, end);
        for (int i = s; i <= e; i++) {
            m_selected.push_back(i);
        }
    }

    void ListWidget::addSelect(int i) {
        if (std::find(m_selected.begin(), m_selected.end(), i) == m_selected.end())
            m_selected.push_back(i);
    }

    int ListWidget::itemIndexAt(const Vector2i &p) const {
        Geometry geom = computeGeometry(this);
        Vector2i local = p - mPos;
        if (local.y() < geom.contentPos.y() || local.y() >= geom.contentPos.y() + geom.contentSize.y())
            return -1;
        int localY = local.y() - geom.contentPos.y();
        int visualIndex = (localY + m_scroll) / itemHeight();
        int dataIndex = -1;
        if (m_isSorted && !m_sortIndices.empty()) {
            if (visualIndex < (int)m_count)
                dataIndex = m_sortIndices[visualIndex];
        } else {
            dataIndex = dataIndexFromVisualIndex(visualIndex);
        }
        return dataIndex;
    }
} // namespace nanogui

#endif
