#ifndef MAPLAYERSTYLE_H
#define MAPLAYERSTYLE_H
#include "../../util/serialization.h"
#include "../../util/ColorF.h"
#include "../../util/interval.h"
#include "../colorgradient.h"
#include "../../util/Image.h"

enum RASTERLAYERDRAWTYPE
{
    DRAWPSEUDOCOLOR,
    DRAWHILLSHADE,
    DRAWDUALCOLOR,
    DRAWVELOCITY,
    DRAWRGB,
    DRAWLDD
};


class PatternStyle
{
    public:
    std::vector<int> m_Pattern;
};

class VectorFillStyle : public Serializable<VectorFillStyle>
{
        public:
    ColorF m_Color1 = ColorF(1.0,0.3,0.2,0.5);
    ColorF m_Color2;
    ColorGradient m_ColorGradient1;
    std::string m_AttributeName;
    Interval m_AttributeInterval;
    PatternStyle m_Pattern;
    Image m_Texture;
    bool m_IsLines = false;
    int m_PatternKind = 0;        // 0 solid, 1 hatch, 2 cross hatch, 3 dots, 4 none (only the outline); the pattern in m_Color1 over m_Color2
    float m_LineSize = 1.5;       // width of the lines (or the size of the dots) of a pattern (pixels)
    float m_LineSpacing = 8;      // distance between the lines or dots of a pattern (pixels)
    float m_LineAngle = 0.0;
    float m_Size;
    Interval m_Range;
};

SERIALIZABLE_FIELDS_BEGIN(VectorFillStyle)

SERIALIZABLE_FIELD(VectorFillStyle,
                        "PrimaryColor",
                        m_Color1,
                        ColorF,
                        "ColorF",
                        "",
                        false,
                        "Primary Color")

SERIALIZABLE_FIELD(VectorFillStyle,
                        "SecundaryColor",
                        m_Color2,
                        ColorF,
                        "ColorF",
                        "",
                        false,
                        "Secundary Color")


SERIALIZABLE_FIELDS_END()

class VectorLineStyle : public Serializable<VectorLineStyle>
{
    public:
    ColorF m_Color1 = ColorF(0.24,0.63,0.89,1.0);
    ColorF m_Color2;
    ColorGradient m_ColorGradient1;

    std::string m_AttributeName;
    Interval m_AttributeInterval;
    PatternStyle m_Pattern;       // dashes: pixels on and off (empty: solid)
    float m_Size = 2;
    Image m_Texture;
    Interval m_Range;

};


SERIALIZABLE_FIELDS_BEGIN(VectorLineStyle)

SERIALIZABLE_FIELD(VectorLineStyle,
                        "PrimaryColor",
                        m_Color1,
                        ColorF,
                        "ColorF",
                        "",
                        false,
                        "Primary Color")

SERIALIZABLE_FIELD(VectorLineStyle,
                        "SecundaryColor",
                        m_Color2,
                        ColorF,
                        "ColorF",
                        "",
                        false,
                        "Secundary Color")


SERIALIZABLE_FIELDS_END()

class MapLayerStyle : public Serializable<MapLayerStyle>
{
public:
    //–– data members ––
    bool        m_IsRasterHillshade       = false;
    bool        m_IsRasterPseudoColor     = true;
    bool        m_IsRasterDualVector      = false;
    bool        m_IsRasterLDD             = false;
    bool        m_IsRasterDualPseudoColor = false;
    bool        m_IsRasterRGBA            = false;

    Interval    m_Intervalb1;
    Interval    m_Intervalb2;
    Interval    m_Intervalb3;
    Interval    m_Intervalb4;

    ColorGradient m_ColorGradientb1;

    double      m_transparency = 0.0;
    int         m_Interpolation = 2;     // drawing of raster cells: 0 nearest (blocks), 1 linear, 2 bicubic (smooth)
    bool        m_RangeFollowView = false;
    bool        m_RangeManual = false;       // the range was set by hand (the adaptive terrain view keeps it then)   // the range of the colors follows the cells in view (percentiles below)
    double      m_RangePLow = 1.0;       // percentiles of the range when it follows the view
    double      m_RangePHigh = 99.0;

    bool        m_IsLDD = false;
    bool        m_IsRGB = false;
    bool        m_IsHS  = false;

    double      m_HSAngleHor = 315.0;   // hillshade: azimuth of the sun (degrees clockwise from the north)
    double      m_HSAngleVer = 45.0;    // hillshade: altitude of the sun (degrees above the horizon)
    double      m_ZScale     = 1.0;
    int         m_HSMode     = 0;       // hillshade: 0 one sun (grey), 1 multidirectional (tinted), 2 hybrid (colors and shade),
                                        // 3 adaptive terrain view (hybrid, colors and exaggeration follow the map view)
    double      m_HSZ        = 1.0;     // hillshade: vertical exaggeration
    double      m_HSAutoZ    = 1.0;     // adaptive terrain view: the exaggeration for the relief in view (times m_HSZ), not saved

    double      m_PointSize = 6;

    VectorLineStyle m_LineStyle;
    VectorFillStyle m_FillStyle;
    VectorLineStyle m_OutlineStyle;     // the outline of polygons, when m_OwnOutline (else the line style)
    bool        m_OwnOutline = false;
    std::string m_PointIcon;            // points as an icon: a built-in name or an SVG file (empty: dots)
    std::string m_IconColor;            // the main color of a built-in icon (empty: its own)
    double      m_IconSize = 0.0;       // pixels (0: from the point size)

    // vector layers in the 3D view: polygons as blocks, lines as walls, points as columns (FHExtrusion)
    bool        m_Extrude3D = false;
    std::string m_ExtrudeAttribute;     // the height from this attribute (empty: m_ExtrudeHeight for all)
    double      m_ExtrudeHeight = 10.0; // meters
    double      m_ExtrudeScale = 1.0;   // the attribute times this (feet to meters: 0.3048, floors: 3)
    bool        m_ExtrudeAbsolute = false;  // the height is an elevation above sea level (else above the ground)
    double      m_ExtrudeWidth = 5.0;   // points: the width of the columns (m)

    // empty ctor
    MapLayerStyle();

    //–– static field registrations ––

};


SERIALIZABLE_FIELDS_BEGIN(MapLayerStyle)

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRasterHillshade",
                        m_IsRasterHillshade,
                        bool,
                        "bool",
                        "false",
                        false,
                        "Render as hillshade?")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRasterPseudoColor",
                        m_IsRasterPseudoColor,
                        bool,
                        "bool",
                        "true",
                        false,
                        "Use pseudocolor?")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRasterDualVector",
                        m_IsRasterDualVector,
                        bool,
                        "bool",
                        "false",
                        false,
                        "Dual-vector rendering?")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRasterLDD",
                        m_IsRasterLDD,
                        bool,
                        "bool",
                        "false",
                        false,
                        "Line density display?")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRasterDualPseudoColor",
                        m_IsRasterDualPseudoColor,
                        bool,
                        "bool",
                        "false",
                        false,
                        "Dual pseuodcolor?")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRasterRGBA",
                        m_IsRasterRGBA,
                        bool,
                        "bool",
                        "false",
                        false,
                        "RGBA rendering?")

SERIALIZABLE_FIELD_COMPOUND(MapLayerStyle,
                        "RangeB1",
                        m_Intervalb1,
                        Interval,
                        "Interval",
                        "{}",
                        false,
                        "Range for band 1")

SERIALIZABLE_FIELD_COMPOUND(MapLayerStyle,
                        "RangeB2",
                        m_Intervalb2,
                        Interval,
                        "Interval",
                        "{}",
                        false,
                        "Range for band 2")

SERIALIZABLE_FIELD_COMPOUND(MapLayerStyle,
                        "RangeB3",
                        m_Intervalb3,
                        Interval,
                        "Interval",
                        "{}",
                        false,
                        "Range for band 3")

SERIALIZABLE_FIELD_COMPOUND(MapLayerStyle,
                        "RangeB4",
                        m_Intervalb4,
                        Interval,
                        "Interval",
                        "{}",
                        false,
                        "Range for band 4")

SERIALIZABLE_FIELD_COMPOUND(MapLayerStyle,
                        "ColorGradientB1",
                        m_ColorGradientb1,
                        ColorGradient,
                        "ColorGradient",
                        "{}",
                        false,
                        "Gradient for band 1")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "Transparency",
                        m_transparency,
                        double,
                        "double",
                        "0.0",
                        false,
                        "Overall transparency")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsLDD",
                        m_IsLDD,
                        bool,
                        "bool",
                        "false",
                        false,
                        "Line density display")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsRGB",
                        m_IsRGB,
                        bool,
                        "bool",
                        "false",
                        false,
                        "RGB mode")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "IsHS",
                        m_IsHS,
                        bool,
                        "bool",
                        "false",
                        false,
                        "Hillshade mode")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "HillShadeAngleHorizontal",
                        m_HSAngleHor,
                        double,
                        "double",
                        "315.0",
                        false,
                        "HS horizontal angle")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "HillShadeAngleVertical",
                        m_HSAngleVer,
                        double,
                        "double",
                        "45.0",
                        false,
                        "HS vertical angle")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "ZScale",
                        m_ZScale,
                        double,
                        "double",
                        "1.0",
                        false,
                        "Vertical exaggeration")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "HillShadeMode",
                        m_HSMode,
                        int,
                        "int",
                        "0",
                        false,
                        "Hillshade: 0 one sun, 1 multidirectional, 2 hybrid, 3 adaptive terrain view")

SERIALIZABLE_FIELD(MapLayerStyle,
                        "HillShadeZ",
                        m_HSZ,
                        double,
                        "double",
                        "1.0",
                        false,
                        "Hillshade vertical exaggeration")

SERIALIZABLE_FIELDS_END()

#endif
