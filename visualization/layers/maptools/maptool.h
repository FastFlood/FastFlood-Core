#ifndef MAPTOOL_H
#define MAPTOOL_H

#include "widgets/dialogs.h"
#include <vector>
//we have a series of icons, connected or spaced
//that are part of an editor tool
//upon clicking or hovering they can extend to have some button/slider/selector
//
class MapTool
{
    enum ITEM_TYPE
    {
        MAPITEM_STRING,
        MAPITEM_SELECT,
        MAPITEM_DOUBLE,
        MAPITEM_BOOL
    };

    typedef struct MapToolItem
    {
        int icon;
        std::string name;
        ITEM_TYPE option_type;
        double range_min;
        double range_max;
        std::vector<std::string> options;


        double DefaultValueD = "";
        std::string DefaultValueS = "";
        bool DefaultValueB = false;

        double ValueD = "";
        std::string ValueS = "";
        bool ValueB = false;
    } MapToolItem;

    std::vector<MapToolItem> m_Items;

public:

    inline MapTool()
    {

    }

    inline virtual void GetItemCount()    {   }
    inline virtual void GetTotalSize()    {   }
    inline virtual bool IsActive()    {   }
    inline virtual void Draw(nanogui::Vector2i pos, nanogui::Vector2i MapSpace )    {   }
    inline virtual void OnMouseClick()    {   }
    inline virtual void OnMouseMove()    {   }
    inline virtual void OnKeyPressed()    {   }

};

#endif
