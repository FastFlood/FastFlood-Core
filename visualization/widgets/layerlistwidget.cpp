#include "layerlistwidget.h"

nanogui::LayerListWidget::~LayerListWidget() {
    if(m_lineEdit)
        delete m_lineEdit;
}
