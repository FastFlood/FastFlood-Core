#ifndef MAPDRAWSTATE_H
#define MAPDRAWSTATE_H

#include "../geospatial/geoprojection.h"
#include "../util/lsm_vector3.h"

typedef struct GeoWindowState
{

    int UUID_FocusLayer =-1;
    GeoProjection projection;
    bool MouseHit = false;
    float MouseGeoPosX = 0;
    float MouseGeoPosY = 0;
    float MouseGeoPosZ = 0;
    float MousePosX = 0;
    float MousePosY = 0;
    bool MouseLeftButton = false;
    bool MouseRightButton = false;

    //scale (the total WIDTH of the display in CRS units is (1.0f/scale) * 1.0
    float scale = 1.0f;

    //total width and height in CRS units
    float map_crs_width = 1.0f;
    float map_crs_height = 1.0f;

    //translation of center point of the window
    float map_crs_translation_x = 0.0f;
    float map_crs_translation_y = 0.0f;

    //coordinates_ of top left and bottom right corners of the display
    float map_crs_tlx = -0.5f;
    float map_crs_tly = -0.5f;
    float map_crs_brx = 0.5f;
    float map_crs_bry = 0.5f;

    //some screen properties
    float map_scr_pixwidth = 1.0f;
    float map_scr_pixheight = 1.0f;
    float map_scr_ratio = 1.0f;

    //this indicates wether no asynchronous operations may take place
    //examples are network requests
    //if this is true, the object must wait for the downloads to finish and draw before returning
    bool no_async = false;

    //the wide outer drawing of the 3D view (the land beyond the detailed area, at less detail): layers draw what they
    //have, without loading data for it (MapWidget::drawGL)
    bool cascade = false;

    LSMVector3 m_SunDir = LSMVector3(0.0,0.4,1.0);
    float m_time = 0.0;

    int legendindex = 0;
    int legendtotal = 1;

    float ui_scale = 1.0;

    float ui_framewidth = 0.0;
    float ui_textscale = 0.0;
    float ui_legendwidth = 0.0;
    float ui_legendspacing = 0.0;



} GeoWindowState;

#endif // MAPDRAWSTATE_H
