#ifndef CRSSELECTWIDGET_H
#define CRSSELECTWIDGET_H


#include "../external/nanogui/nanogui.h"
#include "../external/nanogui/label.h"

#include "../geospatial/geoprojection.h"
#include "dialogs.h"

namespace nanogui
{

class CRSSelectWidget : public nanogui::Button
{
private:
    std::function<void(const GeoProjection &p)> m_callback;
    GeoProjection m_CurrentProjection;
public:
    inline CRSSelectWidget(nanogui::Widget * parent,GeoProjection def,std::function<void(const GeoProjection &p)> callback) : nanogui::Button(parent,def.GetName(),ENTYPO_ICON_GLOBE)
    {

        m_CurrentProjection = def;
        m_callback = callback;

        setCallback([this,def]()
        {

            new nanogui::CRSDialog(this->screen(),nanogui::CRSDialog::Type::Information,this->m_CurrentProjection,[this](GeoProjection p)
            {
                m_CurrentProjection = p;
                setCaption(p.GetName());
                m_callback(p);
            });

        });



    }

    inline void setProjection(const GeoProjection & p, bool do_cb = false)
    {
        m_CurrentProjection = p;
        setCaption(p.GetName());
        if(do_cb)
        {
            m_callback(p);
        }
    }


    virtual ~CRSSelectWidget();








};

}


#endif // CRSSELECTWIDGET_H
