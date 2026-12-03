#ifndef NANOGUI_LISTWIDGET_H
#define NANOGUI_LISTWIDGET_H

#include "../../common/defines.h"

#if FF_HAS_VISUAL

#include <nanogui/widget.h>
#include <string>
#include <vector>
#include <functional>
#include <algorithm>
#include "splitterlayout.h"

namespace nanogui {

// A helper structure to compute various regions (in local coordinates):
// header, content, vertical scrollbar, horizontal scrollbar, and the corner.
typedef struct Geometry {
    nanogui::Vector2i headerPos;
    nanogui::Vector2i headerSize;
    nanogui::Vector2i contentPos;
    nanogui::Vector2i contentSize;
    nanogui::Vector2i vScrollBarPos;
    nanogui::Vector2i vScrollBarSize;
    nanogui::Vector2i hScrollBarPos;
    nanogui::Vector2i hScrollBarSize;
    nanogui::Vector2i cornerPos;
    nanogui::Vector2i cornerSize;
} Geometry;


/**
 * ListWidget is a scrollable tree/list widget that displays a (possibly hierarchical)
 * list of items. It supports an optional header (with clickable column names for sorting),
 * drag‐resizable column widths, customizable item “templates” (via a widget creator and
 * initialization callback), selection (with a callback), and even collapsible items.
 *
 * In “simple mode” the widget is constructed with a vector of strings plus optional vectors
 * of levels and selectable flags. (If levels or selectable are empty then all items are assumed
 * to be at level 0 and selectable.) Otherwise, you must set a widget template creator and an
 * item “specify” callback so that the widget itself need not know anything about your data.
 */
class ListWidget : public Widget {
public:
    /// Constructor for “simple mode”: data is provided as strings.
    ListWidget(Widget *parent,
               const std::vector<std::string> &data,
               const std::vector<int> &levels = std::vector<int>(),
               const std::vector<bool> &selectable = std::vector<bool>(),
               int n_show = 10);

    /// Constructor for “custom mode”: no default data.
    ListWidget(Widget *parent, int n_show = 10);

    virtual ~ListWidget();
    /// set the size of the widget
    virtual void setSize(const Vector2i &size) override
    {
        mSize = size;
    }

    // --- Configuration functions ---

    void SetSimpleData( const std::vector<std::string> &data,
                        const std::vector<int> &levels= std::vector<int>(),
                        const std::vector<bool> &selectable = std::vector<bool>());

    /// Sets the total number of items in the list (for custom mode).
    void setNumberOfItems(size_t count);

    /// Enables (or disables) multiple-selection.
    void setAllowMultipleSelect(bool allow);

    /// Sets the widget “template” creator: a function that returns a pointer to a new widget.
    void setWidgetTemplateCreator(const std::function<Widget*(void)> &creator);

    /// Sets the widget “specify” function that is called for each item widget to initialize it.
    /// The function is passed a pointer to the widget and the item index. Return true on success.
    void setWidgetSpecifyFunction(const std::function<bool(Widget*, int)> &specFunc);

    /// Sets header names (one per column). If empty, no header is drawn.
    void setHeaderNames(const std::vector<std::string> &names);

    /// Sets the default sort function. When a header is clicked, if no per–header sort function is set,
    /// this sort function is used to compare two items (by index) and sort them.
    void setSortFunction(std::function<bool(int, int)> sortFunc);

    /// Sets the selection callback. The function is called whenever an item’s selection changes.
    /// Parameters are: changed item index, new selection state (true/false), and the list of all selected indices.
    void setCallbackSelected(std::function<void(int, bool, const std::vector<int>&)> callback);

    /// Sets whether non-selectable items (if any) should be treated as “collapsible”. When enabled,
    /// clicking on such an item will toggle a collapsed state – hiding (or revealing) all children.
    void setCollapsible(bool collapsible);

    // Sets the callback for a single-click on an item.
    void setCallbackSingleClicked(const std::function<void(int)> &callback);

    // Sets the callback for a double-click on an item.
    void setCallbackDoubleClicked(const std::function<void(int)> &callback);

    // Sets the sort function for a specific header index.
    void setSortFunction(int headerIndex, const std::function<bool(int, int)> &sortFunc);

    // Sets the callback for drag–drop reordering. Parameters are: original index, new index.
    void setCallbackReorder(const std::function<void(int, int)> &callback);

    void setCallbackContextMenuCreate(std::function<std::vector<std::string>(std::vector<size_t>&)> cb)
    {
        m_CallBackCreateContextMenu = cb;
    }

    void setCallbackContextMenu(std::function<void(std::vector<size_t>&, std::string &)> cb)
    {
        m_CallBackContextMenu = cb;
    }

    // --- Overridden functions from Widget ---

    virtual Vector2i preferredSize(NVGcontext *ctx) const override;
    virtual void draw(NVGcontext *ctx) override;
    virtual void drawItem(NVGcontext *ctx, const Geometry &geom, const Vector2i &absContentPos,
                              int visualIndex, int dataIndex, int row, int yOffset);
    virtual bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override;
    virtual bool mouseDragEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) override;
    virtual bool scrollEvent(const Vector2i &p, const Vector2f &rel) override;
    virtual bool keyboardEvent(int key, int scancode, int action, int modifiers) override;
    virtual bool keyboardCharacterEvent(unsigned int code) override;

    /// Returns the fixed height (in pixels) of each item row.
    int itemHeight() const { return 20; }

    /// Returns the header height (if a header is drawn).
    int headerHeight() const { return m_headerNames.empty() ? 0 : 30; }

    inline std::vector<size_t> GetSelected(){ return m_selected; }
protected:
    // --- Internal helper functions ---

    /// Updates (or creates) the pool of visible item widgets based on the current scroll offset.
    void updateVisibleWidgets();
    void updateVisibleDrawWidgets(NVGcontext *ctx);
    /// Returns the “effective” number of items to be drawn (taking into account collapsing).
    size_t effectiveItemCount() const;

    /// Given a visual index (i.e. the Nth item in the current visible list),
    /// returns the corresponding “data” index. Returns -1 if not found.
    int dataIndexFromVisualIndex(size_t visualIndex) const;

    /// Called when a header column is clicked (and if a sort function was provided).
    void sortData();

    /// Clears (and deletes) the current pool of item widgets.
    void clearItemWidgets();

    /// Determines whether the given point (in widget coordinates) hits the header region.
    /// If so, and if the point is near a column separator then the column index is stored in *column,
    /// and the resizing mode is activated.
    bool headerHitTest(const Vector2i &p, int &column);

    /// Draws the header row.
    void drawHeader(NVGcontext *ctx, const Vector2i &absHeaderPos, const Vector2i &headerSize);

protected:
    // --- Data members ---

    // Data for “simple mode”
    std::vector<std::string> m_simpleData;
    std::vector<int>   m_simpleLevels;      // hierarchical level (indentation)
    std::vector<bool>  m_simpleSelectable;  // whether each item is selectable

    std::function<std::vector<std::string>(std::vector<size_t>&)> m_CallBackCreateContextMenu;
    std::function<void(std::vector<size_t>&, std::string &)> m_CallBackContextMenu;

    // Sorting support
    std::vector<size_t> m_sortIndices; // if sorted, this maps visual order to data indices
    bool m_isSorted = false;

    // Current selection (data indices)
    std::vector<size_t> m_selected;

    // Total number of items. (For “simple mode”, m_count = m_simpleData.size().)
    size_t m_count = 0;

    // The maximum number of visible item widgets to keep active (pool size).
    int m_nShow = 10;

    // Multiple-selection allowed?
    bool m_allowMultipleSelect = true;

    // Collapsible behavior: if true, clicking on non-selectable items collapses children.
    bool m_collapsible = false;
    std::vector<bool> m_collapsed;  // one bool per data item

    // Header configuration
    std::vector<std::string> m_headerNames;
    std::vector<int>         m_columnWidths;  // in pixels, one per column
    int m_resizingColumn = -1;  // index of header column currently being resized (-1 if none)
    int m_resizeStartX = 0;     // mouse x coordinate when resizing started
    int m_initialColumnWidth = 0; // original width of the column when resizing started

    // Scroll offset (in pixels)
    int m_scroll = 0;

    // Callback functions provided by the user:
    std::function<Widget*(void)> m_widgetTemplateCreator;   // create a new item widget
    std::function<bool(Widget*, int)> m_widgetSpecifyFunction; // initialize a widget with the data at a given index
    std::function<bool(int, int)> m_sortFunction;             // default comparison function for sorting (indices)
    std::function<void(int, bool, const std::vector<int>&)> m_callbackSelected;  // selection callback

    int m_lastClicked = -1;

    // Pool of item widgets that are currently “active” (one per visible row).
    std::vector<Widget*> m_itemWidgets;

public:
    // New helper functions:
    void selectRange(int start, int end);
    void addSelect(int i);
    int itemIndexAt(const Vector2i &p) const;
    inline void moveSelection(int i) {

        if(m_selected.size() > 0)
        {

        }
    }
    inline std::string selectedItem(){return "";}

    // Override mouse motion event to update hover state.
    virtual bool mouseMotionEvent(const Vector2i &p, const Vector2i &rel, int button, int modifiers) override;
    void setDragDropEnabled(bool enabled);

protected:
    // Drag & drop reordering (optional)
    bool    m_enableDragDrop = true;
    bool    m_isItemDragging = false;
    int     m_dragCandidateIndex = -1;
    Vector2i m_lastDragPos;
    Vector2i m_dragStartPos;          // mouse position when candidate was clicked
    Vector2i m_draggingItemOffset;    // offset of click point within the item
    int     m_dropInsertIndex = -1;    // computed drop insertion index
    double  m_lastAutoScrollTime = 0.0;

    int m_hscroll = 0;                // horizontal scroll offset
    bool m_hoveringVScroll = false;   // is mouse over vertical scrollbar?
    bool m_hoveringHScroll = false;   // is mouse over horizontal scrollbar?
    // m_lastClicked already declared (defaulted to -1).
    bool m_draggingVScroll = false;
    bool m_draggingHScroll = false;
    float m_vScrollDragOffset;
    float m_hScrollDragOffset;

    // NEW: Additional callbacks and sort info
    std::function<void(int)> m_callbackSingleClicked;  // single-click callback (item index)
    std::function<void(int)> m_callbackDoubleClicked;  // double-click callback (item index)
    std::function<void(int, int)> m_callbackReorder;     // reorder callback (original index, new index)
    std::vector<std::function<bool(int, int)>> m_sortFunctions; // per–header sort functions
    int m_sortedHeaderIndex = -1;  // currently sorted header column (-1 if none)
    bool m_sortAscending = true;   // sort order flag

    double m_lastClickTime = 0.0;  // for double-click detection
    const double m_doubleClickThreshold = 0.3; // seconds
};

} // namespace nanogui

namespace {

// Increase the scrollbar thickness and scroll speed.
static const int SCROLLBAR_WIDTH = 12;
static const float SCROLL_SPEED = 10.0f; // Multiplier for scroll delta

// Compute geometry in local coordinates (origin = (0,0)).
// We reserve SCROLLBAR_WIDTH pixels on the right and bottom.
inline nanogui::Geometry computeGeometry(const nanogui::ListWidget *widget) {
    nanogui::Geometry geom;
    nanogui::Vector2i widgetSize = widget->size();
    int headerH = widget->headerHeight();

    int contentWidth  = widgetSize.x() - SCROLLBAR_WIDTH;
    int contentHeight = widgetSize.y() - headerH - SCROLLBAR_WIDTH;

    geom.headerPos  = nanogui::Vector2i(0, 0);
    geom.headerSize = nanogui::Vector2i(contentWidth, headerH);

    geom.contentPos  = nanogui::Vector2i(0, headerH);
    geom.contentSize = nanogui::Vector2i(contentWidth, contentHeight);

    geom.vScrollBarPos = nanogui::Vector2i(contentWidth, headerH);
    geom.vScrollBarSize = nanogui::Vector2i(SCROLLBAR_WIDTH, contentHeight);

    geom.hScrollBarPos = nanogui::Vector2i(0, headerH + contentHeight);
    geom.hScrollBarSize = nanogui::Vector2i(contentWidth, SCROLLBAR_WIDTH);

    geom.cornerPos  = nanogui::Vector2i(contentWidth, headerH + contentHeight);
    geom.cornerSize = nanogui::Vector2i(SCROLLBAR_WIDTH, SCROLLBAR_WIDTH);

    return geom;
}

} // anonymous namespace

#endif
#endif // NANOGUI_LISTWIDGET_H
