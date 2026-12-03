#include "jsonmenuwidget.h"
#include "listwidget.h"
#include <nanogui/messagedialog.h>
#include <charconv>          // fast numeric conversion
#include <variant>


JsonMenuWidget::~JsonMenuWidget()
{
    if (m_own) delete m_obj;
}
