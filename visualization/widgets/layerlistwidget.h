#ifndef LAYERLISTWIDGET_H
#define LAYERLISTWIDGET_H

#include <nanogui/nanogui.h>
#include "listwidget.h"
#include <memory>
#include <unordered_map>
#include <string>
#include <cstdio>   // for std::snprintf
#include "../layers/maplayer.h"
#include <functional>
#include <algorithm>
#include <vector>
#include <iostream>  // For debug printing

namespace nanogui {

// Enum for hit detection results.
enum class HitArea {
    None,
    ActiveCheckbox,
    HillshadeCheckbox,
    TextArea
};

// Structure holding computed geometry for an item.
struct ItemGeometry {
    int itemY;        // Top y coordinate of the item.
    int col0;         // Start of column 0.
    int col1;         // End of column 0 / start of column 1.
    int col2;         // End of column 1 / start of column 2.
    int margin;       // Margin used for spacing.
    int iconSize;     // Size of the icon.
    int checkboxSize; // Size of checkboxes.
    int textX;        // X coordinate for text start.
    int textEndX;     // X coordinate for text end.
    int activeX;      // X coordinate for the active (visible) checkbox.
    int checkboxY;    // Y coordinate for checkboxes.
    int hillshadeX;   // X coordinate for the hillshade checkbox.
};

/**
 * @brief A ListWidget subclass for displaying and editing map layers.
 *
 * Each layer item shows an icon (based on the layer type), an editable layer name,
 * a checkbox indicating if the layer should be drawn (visible), and a hillshade checkbox.
 *
 * The layer name is fetched (and later updated) using UILayer::GetName and SetName.
 * The visible checkbox is tied to UILayer::IsActive and SetActive, and the hillshade
 * checkbox uses IsHillshadeAble, IsHillshade, and SetHillshade. When the layer is not
 * hillshadeable, a disabled version of the hillshade checkbox is drawn.
 *
 * Custom callbacks for left- and right-click events can be registered.
 */
class LayerListWidget : public ListWidget {
public:
    /**
     * @brief Constructs a LayerListWidget.
     *
     * @param parent The parent widget.
     * @param n_show The number of visible items.
     */
    LayerListWidget(Widget *parent, int n_show = 10)
        : ListWidget(parent, n_show), m_editingIndex(-1), m_lineEdit(nullptr) {
        setHeaderNames({ "Layer", "Visible", "Hillshade" });
        m_columnWidths = { 250, 60, 60 };
        setupContextMenu();
    }

    virtual ~LayerListWidget();

    /**
     * @brief Adds a layer to the list.
     *
     * @param layer A shared pointer to a UILayer.
     */
    std::shared_ptr<UILayer> GetLayer(size_t index) {
        return m_layers[index];
    }


    /**
     * @brief Adds a layer to the list.
     *
     * @param layer A shared pointer to a UILayer.
     */
    void addLayer(const std::shared_ptr<UILayer>& layer) {
        m_layers.push_back(layer);
        m_simpleData.push_back(layer->GetName());
        m_count = m_layers.size();
        updateVisibleWidgets();
    }
    /**
     * @brief Removes a layer from the list.
     *
     * @param layer A shared pointer to a UILayer.
     */
    void RemoveLayer(const std::shared_ptr<UILayer>& layer) {
        for(size_t i = 0; i < m_layers.size(); i++)
        {
            if(m_layers[i] == layer)
            {
                m_layers.erase(m_layers.begin() + i);
                m_simpleData.erase(m_simpleData.begin() + i);
                break;
            }
        }
        m_count = m_layers.size();
        updateVisibleWidgets();
    }
    /**
     * @brief Sets a custom mapping from layer type strings to entypo icon codes.
     *
     * @param mapping An unordered_map from layer type to entypo icon.
     */
    void setLayerTypeIconMapping(const std::unordered_map<std::string, int>& mapping) {
        m_layerTypeIconMapping = mapping;
        updateVisibleWidgets();
    }

    /**
     * @brief Sets the left-click callback.
     *
     * The callback receives the data index of the clicked layer and the mouse position.
     */
    void setLeftClickCallback(const std::function<void(int, const Vector2i&)>& callback) {
        m_leftClickCallback = callback;
    }

    /**
     * @brief Sets the right-click callback.
     *
     * The callback receives the data index of the clicked layer and the mouse position.
     */
    void setRightClickCallback(const std::function<void(int, const Vector2i&)>& callback) {
        m_rightClickCallback = callback;
    }

    /**
     * @brief Sets up the context menu
     *
     * The callback receives the data index of the clicked layer and the mouse position.
     */
    inline void setupContextMenu() {

       setCallbackContextMenuCreate([this](std::vector<size_t>& list)
        {
            return m_CMOptions;//;
        });

        setCallbackContextMenu([this](std::vector<size_t>&list, std::string option)
        {
            if( m_CMCB)
            {
                m_CMCB(list, option);
            }
        });
    }

    inline void SetContextMenuOptionsAndCallBack(std::vector<std::string> options,std::function<void(std::vector<size_t>&list, std::string option)> cb)
    {
        m_CMOptions = options;
        m_CMCB = cb;
    }


protected:
    /**
     * @brief Computes the geometry of an item (text area, checkboxes) for a given row.
     *
     * @param geom The widget geometry.
     * @param row The row number.
     * @return The computed ItemGeometry.
     */
    ItemGeometry computeItemGeometry(const Geometry &geom, int row) {
        ItemGeometry ig;
        ig.margin       = 5;
        ig.iconSize     = 14;
        ig.checkboxSize = 16;
        ig.col0         = geom.contentPos.x();
        ig.col1         = ig.col0 + m_columnWidths[0];
        ig.col2         = ig.col1 + m_columnWidths[1];
        ig.itemY        = geom.contentPos.y() + row * itemHeight() - m_scroll;
        ig.textX        = ig.col0 + ig.margin + ig.iconSize + ig.margin;
        ig.textEndX     = ig.col1 - ig.margin;
        ig.activeX      = ig.col1 + (m_columnWidths[1] - ig.checkboxSize) / 2;
        ig.checkboxY    = ig.itemY + (itemHeight() - ig.checkboxSize) / 2;
        ig.hillshadeX   = ig.col2 + (m_columnWidths[2] - ig.checkboxSize) / 2;
        return ig;
    }

    /**
     * @brief Determines which area of an item (if any) is hit by a mouse event.
     *
     * @param p The mouse position.
     * @param ig The computed geometry for the item.
     * @return The hit area as a HitArea enum value.
     */
    HitArea hitTest(const Vector2i &p, const ItemGeometry &ig) {
        // Check active (visible) checkbox.
        if (p.x() >= ig.activeX && p.x() <= ig.activeX + ig.checkboxSize &&
            p.y() >=mPos.y() +  ig.checkboxY && p.y() <=mPos.y() +  ig.checkboxY + ig.checkboxSize)
            return HitArea::ActiveCheckbox;

        // Check hillshade checkbox.
        if (p.x() >= ig.hillshadeX && p.x() <= ig.hillshadeX + ig.checkboxSize &&
            p.y() >=mPos.y() +  ig.checkboxY && p.y() <=mPos.y() +  ig.checkboxY + ig.checkboxSize)
            return HitArea::HillshadeCheckbox;

        // Check text area.
        if (p.x() >= ig.textX && p.x() <= ig.textEndX &&
            p.y() >= ig.itemY && p.y() <= ig.itemY + itemHeight())
            return HitArea::TextArea;

        return HitArea::None;
    }

    /**
         * @brief Overridden drawing function to render each layer item.
         *
         * Draws the background (highlighting if selected), the layer icon, the editable
         * layer name, the visible checkbox, and (if applicable) the hillshade checkbox.
         *
         * @param ctx The NanoVG context.
         * @param geom The widget geometry.
         * @param absContentPos The absolute content position.
         * @param visualIndex The visual index in the list.
         * @param dataIndex The corresponding data index.
         * @param row The row number (used for vertical positioning).
         * @param yOffset The current vertical scroll offset.
         */
    void drawItem(NVGcontext *ctx, const Geometry &geom, const Vector2i &absContentPos,
                          int visualIndex, int dataIndex, int row, int yOffset) override {
        if (dataIndex < 0 || dataIndex >= (int)m_layers.size())
            return;
        auto layer = m_layers[dataIndex];

        // Compute the Y position of the row.
        int itemY = absContentPos.y() + row * itemHeight() - yOffset;

        Vector2i abspos = absolutePosition();
        bool selected = (std::find(m_selected.begin(), m_selected.end(), dataIndex) != m_selected.end());
        NVGcolor bgColor = selected ? nvgRGBA(0, 120, 215, 255) :
                           ((visualIndex % 2) == 0 ? nvgRGBA(140, 140, 140, 255) : nvgRGBA(160, 160, 160, 255));

        // Draw row background.
        nvgBeginPath(ctx);
        nvgRect(ctx, absContentPos.x(), itemY, geom.contentSize.x(), itemHeight());
        nvgFillColor(ctx, bgColor);
        nvgFill(ctx);

        // Draw separator line.
        nvgBeginPath(ctx);
        nvgMoveTo(ctx, absContentPos.x(), itemY + itemHeight() - 0.5f);
        nvgLineTo(ctx, absContentPos.x() + geom.contentSize.x(), itemY + itemHeight() - 0.5f);
        nvgStrokeColor(ctx, nvgRGBA(180, 180, 180, 255));
        nvgStroke(ctx);

        // Compute geometry for this item.
        ItemGeometry ig = computeItemGeometry(geom, row);

        // Draw layer icon in column 0.
        int iconX = ig.col0 + ig.margin;
        nvgSave(ctx);
        nvgFontFace(ctx, "icons");
        nvgFontSize(ctx, ig.iconSize);
        nvgFillColor(ctx, nvgRGBA(255, 255, 255, 255));
        int icon = ENTYPO_ICON_DOCUMENT; // default icon
        std::string layerType = layer->GetLayerType();
        auto it = m_layerTypeIconMapping.find(layerType);
        if (it != m_layerTypeIconMapping.end())
            icon = it->second;
        auto icond = utf8(icon);
        nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
        nvgText(ctx, iconX, itemY + itemHeight() / 2, icond.data(), nullptr);
        nvgRestore(ctx);

        // Draw the layer name in column 0.
        if (m_editingIndex != dataIndex) {
            nvgFontFace(ctx, "sans");
            nvgFontSize(ctx, 14.0f);
            nvgFillColor(ctx, nvgRGBA(255, 255, 255, 255));
            nvgTextAlign(ctx, NVG_ALIGN_LEFT | NVG_ALIGN_MIDDLE);
            nvgSave(ctx);
            // Clip text within its column using scissoring.
            nvgScissor(ctx, ig.textX, itemY, ig.textEndX - ig.textX, itemHeight());
            nvgText(ctx, ig.textX, itemY + itemHeight() / 2, layer->GetName().c_str(), nullptr);
            nvgRestore(ctx);
        }

        // Draw active (visible) checkbox in column 1.
        nvgBeginPath(ctx);
        nvgRect(ctx, absContentPos.x() + ig.activeX,mPos.y() +  ig.checkboxY, ig.checkboxSize, ig.checkboxSize);
        nvgStrokeColor(ctx, nvgRGBA(255, 255, 255, 255));
        nvgStroke(ctx);
        if (layer->IsActive()) {
            nvgBeginPath(ctx);
            nvgMoveTo(ctx, absContentPos.x() + ig.activeX + 3,mPos.y() +  ig.checkboxY + ig.checkboxSize / 2);
            nvgLineTo(ctx, absContentPos.x() + ig.activeX + ig.checkboxSize / 2,mPos.y() +  ig.checkboxY + ig.checkboxSize - 3);
            nvgLineTo(ctx, absContentPos.x() + ig.activeX + ig.checkboxSize - 3,mPos.y() +  ig.checkboxY + 3);
            nvgStrokeColor(ctx, nvgRGBA(0, 255, 0, 255));
            nvgStroke(ctx);
        }

        // Draw hillshade checkbox in column 2 (always drawn).
        nvgBeginPath(ctx);
        nvgRect(ctx, absContentPos.x()+ig.hillshadeX,mPos.y() + ig.checkboxY, ig.checkboxSize, ig.checkboxSize);
        // If the layer is hillshadeable, use a white stroke; otherwise a disabled gray.
        if (layer->IsHillshadeAble())
            nvgStrokeColor(ctx, nvgRGBA(255, 255, 255, 255));
        else
            nvgStrokeColor(ctx, nvgRGBA(150, 150, 150, 255));
        nvgStroke(ctx);
        if (layer->IsHillshadeAble() && layer->IsHillshade()) {
            nvgBeginPath(ctx);
            nvgMoveTo(ctx,absContentPos.x()+ ig.hillshadeX + 3,mPos.y() + ig.checkboxY + ig.checkboxSize / 2);
            nvgLineTo(ctx,absContentPos.x()+ ig.hillshadeX + ig.checkboxSize / 2,mPos.y() + ig.checkboxY + ig.checkboxSize - 3);
            nvgLineTo(ctx,absContentPos.x()+ ig.hillshadeX + ig.checkboxSize - 3,mPos.y() + ig.checkboxY + 3);
            nvgStrokeColor(ctx, nvgRGBA(0, 255, 0, 255));
            nvgStroke(ctx);
        }
    }

    /**
     * @brief Overridden mouse button event handler.
     *
     * Handles left-clicks for toggling checkboxes or initiating text editing and
     * right-clicks for custom callback invocation. Also prints debug information about
     * the click location and item geometry.
     */
    bool mouseButtonEvent(const Vector2i &p, int button, bool down, int modifiers) override {
        Geometry geom = computeGeometry(this);
        int row = ((float)(p.y() - geom.contentPos.y() - mPos.y() + m_scroll))/ ((float)(itemHeight()));
        int dataIndex = dataIndexFromVisualIndex(row);
        if (dataIndex < 0 || dataIndex >= (int)m_layers.size())
            return ListWidget::mouseButtonEvent(p, button, down, modifiers);

        // Compute geometry for hit testing and for printing.
        ItemGeometry ig = computeItemGeometry(geom, row);

        Vector2i pos = mPos;
        // Print debug information for every click.
        /*if (down) {
            FF::cout << "Local click at: (" << p.x() << ", " << p.y() << ")" << std::endl;
            FF::cout << "Clicked layer index: " << dataIndex << " " <<  ((float)(p.y() - geom.contentPos.y() - pos.y() + m_scroll))/ ((float)(itemHeight())) << std::endl;
            FF::cout << "Text area: from (" << ig.textX << ", " << ig.itemY
                      << ") to (" << ig.textEndX << ", " << (ig.itemY + itemHeight()) << ")" << std::endl;
            FF::cout << "Active checkbox: (" << ig.activeX << ", " <<mPos.y() +  ig.checkboxY
                      << "), size: " << ig.checkboxSize << std::endl;
            FF::cout << "Hillshade checkbox: (" << ig.hillshadeX << ", " <<mPos.y() +  ig.checkboxY
                      << "), size: " << ig.checkboxSize << std::endl;
        }*/

        auto layer = m_layers[dataIndex];
        HitArea hit = hitTest(p, ig);

        // Handle left-click events.
        if (button == GLFW_MOUSE_BUTTON_LEFT && down) {
            if (hit == HitArea::ActiveCheckbox) {
                layer->SetActive(!layer->IsActive());
                updateVisibleWidgets();
                if (m_leftClickCallback)
                    m_leftClickCallback(dataIndex, p);
                return true;
            } else if (hit == HitArea::HillshadeCheckbox) {
                // Only toggle if hillshade is applicable.
                if (layer->IsHillshadeAble()) {
                    layer->SetHillshade(!layer->IsHillshade());
                    updateVisibleWidgets();
                    if (m_leftClickCallback)
                        m_leftClickCallback(dataIndex, p);
                    return true;
                }
            } else if (hit == HitArea::TextArea) {
                // Begin inline editing: create and position the TextBox.
                m_editingIndex = dataIndex;
                if (!m_lineEdit) {
                    m_lineEdit = new TextBox(this);
                    m_lineEdit->setEditable(true);
                    m_lineEdit->setAlignment(TextBox::Alignment::Left);
                    m_lineEdit->setCallback([this, dataIndex](const std::string &newText) -> bool {
                        auto layer = m_layers[dataIndex];
                        layer->SetName(newText);
                        m_simpleData[dataIndex] = newText;
                        m_lineEdit->setVisible(false);
                        m_editingIndex = -1;
                        updateVisibleWidgets();
                        return true;
                    });
                    m_lineEdit->setFocusLostCallback([this, dataIndex]() {
                        auto layer = m_layers[dataIndex];
                        std::string newText = m_lineEdit->value();
                        layer->SetName(newText);
                        m_simpleData[dataIndex] = newText;
                        m_lineEdit->setVisible(false);
                        m_editingIndex = -1;
                        updateVisibleWidgets();
                    });
                }
                m_lineEdit->setBounds(Vector2i(ig.textX, ig.itemY),
                                      Vector2i(ig.textEndX - ig.textX, itemHeight()));
                m_lineEdit->setValue(layer->GetName());
                m_lineEdit->setVisible(true);
                m_lineEdit->requestFocus();
                return true;
            } else {
                // Allow multi-selection using a modifier key (e.g. CTRL).
                if (modifiers & GLFW_MOD_CONTROL) {
                    auto it = std::find(m_selected.begin(), m_selected.end(), dataIndex);
                    if (it != m_selected.end())
                        m_selected.erase(it);
                    else
                        m_selected.push_back(dataIndex);
                    if (m_leftClickCallback)
                        m_leftClickCallback(dataIndex, p);
                    updateVisibleWidgets();
                    return true;
                }
            }
        }

        // Handle right-click events.
        if (button == GLFW_MOUSE_BUTTON_RIGHT && down) {
            if (m_rightClickCallback)
                m_rightClickCallback(dataIndex, p);
            return true;
        }

        return ListWidget::mouseButtonEvent(p, button, down, modifiers);
    }

protected:
    // List of layers managed by this widget.
    std::vector<std::shared_ptr<UILayer>> m_layers;
    // Mapping from layer type string to entypo icon code.
    std::unordered_map<std::string, int> m_layerTypeIconMapping;
    // Index of the layer currently being edited (-1 if none).
    int m_editingIndex;
    // Inline TextBox widget for editing the layer name.
    TextBox *m_lineEdit;
    // Callback for left-click events.
    std::function<void(int, const Vector2i&)> m_leftClickCallback;
    // Callback for right-click events.
    std::function<void(int, const Vector2i&)> m_rightClickCallback;
    std::vector<std::string> m_CMOptions;
    std::function<void(std::vector<size_t>&list, std::string option)> m_CMCB;
};

} // namespace nanogui

#endif // LAYERLISTWIDGET_H
