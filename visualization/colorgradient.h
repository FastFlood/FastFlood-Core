#ifndef COLORGRADIENT_H
#define COLORGRADIENT_H

#include "iostream"
#include "../util/ColorF.h"
#include <vector>
#include "math.h"

#include "../util/serialization.h"
#include "iostream"




#define GRADIENT_NUM 13

#define GRADIENT_WH 0
#define GRADIENT_HS 1
#define GRADIENT_UI 12 //Marianne Rainbow
#define GRADIENT_RYG 3
#define GRADIENT_ELEVATION 4
#define GRADIENT_RBGB 5
#define GRADIENT_BLUES 6
#define GRADIENT_REDS 7
#define GRADIENT_MAGMA 8
#define GRADIENT_WH_FLUIDS 9
#define GRADIENT_WH_SOLIDS 10
#define GRADIENT_VEL_WHITE 11
#define GRADIENT_UI_USER 2



#define GRADIENT_NCOLORS 10

const static float COLORGRADIENT_DEFEAULT_WH_STOPS[GRADIENT_NCOLORS] =
{0.0,0.001,0.01,0.025,0.05,0.1,0.25,0.5,0.75,1.0};

const static ColorF COLORGRADIENT_DEFEAULT_WH_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(0.9019,0.9764,1.0,0.0),
    ColorF(0.9019,0.9764,1.0,0.25),
    ColorF(0.0,1.0,1.0,0.5),
    ColorF(0.0,0.8,1.0,0.75),
    ColorF(0.0,0.6,1.0,1.0),
    ColorF(0.0,0.2,0.8,1.0),
    ColorF(0.0,0.0,0.5,1.0),
    ColorF(1.0,0.0,0.0,1.0),
    ColorF(0.5,0.0,0.5,1.0),
    ColorF(0.0,0.0,0.0,1.0)

};

const static float COLORGRADIENT_DEFEAULT_UI_STOPS[GRADIENT_NCOLORS] =
{0.0,0.1,0.2,0.3,0.4,0.5,0.6,0.725,0.85,1.0};

const static ColorF COLORGRADIENT_DEFEAULT_UI_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(53,3,355,255),
    ColorF(33,101,112,255),
    ColorF(115,238,255,255),
    ColorF(11,255,3,255),
    ColorF(171,255,3,255),
    ColorF(255,221,3,255),
    ColorF(255,150,3,255),
    ColorF(255,11,3,255),
    ColorF(255,3,255,255),
    ColorF(50,50,50,255)

};

const static float COLORGRADIENT_DEFEAULT_GRAYSCALE_STOPS[GRADIENT_NCOLORS] =
{0.0,1.0,2.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_GRAYSCALE_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(0.0,0.0,0.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};

const static float COLORGRADIENT_DEFEAULT_RYG_STOPS[GRADIENT_NCOLORS] =
{0.0,0.5,1.0,2.0,0.0,0.0,0.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_RYG_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(1.0,0.0,0.0,1.0),
    ColorF(1.0,1.0,0.0,1.0),
    ColorF(0.0,1.0,0.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};



const static float COLORGRADIENT_DEFEAULT_ELEVATION_STOPS[GRADIENT_NCOLORS] =
{0.0,0.499999,0.50001,0.505,0.65,0.75,1.0,2.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_ELEVATION_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(0.01, 0.02, 0.08, 1.0),
    ColorF(0.11, 0.28, 0.51, 1.0),
    ColorF(0.08, 0.14, 0.03, 1.0),
    ColorF(0.18, 0.26, 0.08, 1.0),
    ColorF(0.52, 0.39, 0.26, 1.0),
    ColorF(0.32, 0.3, 0.2, 1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};



const static float COLORGRADIENT_DEFEAULT_RBGB_STOPS[GRADIENT_NCOLORS] =
{0.0,0.33,0.66,1.0,2.0,0.0,0.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_RBGB_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(1.0,0.0,0.0,1.0),
    ColorF(0.8,0.2,0.2,1.0),
    ColorF(0.0,1.0,0.0,1.0),
    ColorF(0.0,0.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};



const static float COLORGRADIENT_DEFEAULT_BLUES_STOPS[GRADIENT_NCOLORS] =
{0.0,1.0,2.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_BLUES_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,0.0,0.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};



const static float COLORGRADIENT_DEFEAULT_REDS_STOPS[GRADIENT_NCOLORS] =
{0.0,1.0,2.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_REDS_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(0.0,0.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};



const static float COLORGRADIENT_DEFEAULT_MAGMA_STOPS[GRADIENT_NCOLORS] =
{0.0,0.2,0.4,0.6,0.8,1.0,2.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_MAGMA_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(0.0,0.0,0.0,1.0),
    ColorF(0.2,0.1,0.4,1.0),
    ColorF(0.65,0.12,0.3,1.0),
    ColorF(0.95,0.4,0.12,1.0),
    ColorF(0.96,0.97,0.75,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};

const static float COLORGRADIENT_DEFEAULT_FLUIDS_STOPS[GRADIENT_NCOLORS] =
{0.0,0.001,0.05,0.15,0.3,0.6,1.0,2.0,2.0,2.0};

const static ColorF COLORGRADIENT_DEFEAULT_FLUIDS_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(0.9019,0.9764,1.0,0.0),
    ColorF(0.9019,0.9764,1.0,0.25),
    ColorF(0.0,1.0,1.0,0.5),
    ColorF(0.0,0.8,1.0,0.75),
    ColorF(0.0,0.6,1.0,1.0),
    ColorF(0.0,0.2,0.8,1.0),
    ColorF(0.0,0.0,0.5,1.0),
    ColorF(0.0,0.0,0.5,1.0),
    ColorF(0.0,0.0,0.5,1.0),
    ColorF(0.0,0.0,0.5,1.0)

};


const static float COLORGRADIENT_DEFEAULT_SOLIDS_STOPS[GRADIENT_NCOLORS] =
{0.0,0.1,0.3,0.5,0.75,1.0,2.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_SOLIDS_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(1.0,1.0,1.0,0.0),
    ColorF(1.0,1.0,0.0,1.0),
    ColorF(1.0,0.6,0.0,1.0),
    ColorF(0.65,0.4,0.0,1.0),
    ColorF(1.0,0.0,0.0,1.0),
    ColorF(0.0,0.0,0.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};


const static float COLORGRADIENT_DEFEAULT_VEL_WHITE_STOPS[GRADIENT_NCOLORS] =
{0.0,1.0,2.0,0.6,0.8,1.0,2.0,0.0,0.0,0.0};

const static ColorF COLORGRADIENT_DEFEAULT_VEL_WHITE_COLORS[GRADIENT_NCOLORS] =
{
    ColorF(1.0,1.0,1.0,0.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0),
    ColorF(1.0,1.0,1.0,1.0)

};



class ColorGradient : public Serializable<ColorGradient>
{
public:

    //–– data members ––
    std::vector<float>  m_Gradient_Stops;
    std::vector<ColorF> m_Gradient_Colors;

    //–– ctors ––
    ColorGradient()
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_UI_STOPS[i]);
            m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_UI_COLORS[i]);
        }
    }
    ColorGradient(std::vector<float> stops,
                  std::vector<ColorF> colors)
      : m_Gradient_Stops(std::move(stops))
      , m_Gradient_Colors(std::move(colors))
    {}


    inline void MakeValid()
    {

        if(m_Gradient_Stops.size() < 2)
        {

            m_Gradient_Stops.clear();
            m_Gradient_Colors.clear();
            m_Gradient_Stops.push_back(0.0);
            m_Gradient_Stops.push_back(1.0);
            m_Gradient_Colors.push_back(ColorF(0.0,0.0,0.0,1.0));
            m_Gradient_Colors.push_back(ColorF(1.0,1.0,1.0,1.0));
        }

        if(m_Gradient_Colors.size() < m_Gradient_Stops.size())
        {

        }
    }
    inline bool operator == (const ColorGradient & cg)
    {

        return (m_Gradient_Stops == cg.m_Gradient_Stops && m_Gradient_Colors == cg.m_Gradient_Colors);
    }

    inline ColorF MixColors(ColorF c1, ColorF c2, float fac)
    {
        ColorF ret;
        ret.r = fac * c2.r + (1.0-fac) * c1.r;
        ret.g = fac * c2.g + (1.0-fac) * c1.g;
        ret.b = fac * c2.b + (1.0-fac) * c1.b;
        ret.a = fac * c2.a + (1.0-fac) * c1.a;

                return ret;
    }

    inline ColorF ColorAt(float stop)
    {
        if(m_Gradient_Stops.size() > 0)
        {
            for(int i = 0; i < m_Gradient_Stops.size(); i++)
            {
                if(m_Gradient_Stops.at(i) > stop)
                {
                    if(i == 0)
                    {
                        return m_Gradient_Colors.at(0);
                    }else {
                        return MixColors(m_Gradient_Colors.at(i-1),m_Gradient_Colors.at(i),(stop -m_Gradient_Stops.at(i-1))/std::max(0.000001f,m_Gradient_Stops.at(i)-m_Gradient_Stops.at(i-1)));
                    }
                }
            }

            return m_Gradient_Colors.at(m_Gradient_Colors.size()-1);
        }
        return ColorF(0,0,0,1);

    }

    inline ColorGradient Invert()
    {

        ColorGradient gradient;
        gradient.m_Gradient_Stops = m_Gradient_Stops;
        gradient.m_Gradient_Colors = m_Gradient_Colors;


        int length = m_Gradient_Colors.size();
        for(int i = 0; i < m_Gradient_Colors.size(); i++)
        {
            if(m_Gradient_Stops.at(i) > 1.0)
            {
                length = i;
                break;
            }
        }

        for(int k = 0; k < (length/2); k++)
        {
            ColorF temp =  gradient.m_Gradient_Colors[k];
            gradient.m_Gradient_Colors[k] = gradient.m_Gradient_Colors[length-(1+k)];
            gradient.m_Gradient_Colors[length-(1+k)]= temp;
        }

        return gradient;

    }

    inline ColorGradient ApplyLog()
    {
        ColorGradient gradient;

        gradient.m_Gradient_Stops = m_Gradient_Stops;
        gradient.m_Gradient_Colors = m_Gradient_Colors;

        for(int i = 0; i < gradient.m_Gradient_Colors.size(); i++)
        {
            if(gradient.m_Gradient_Stops.at(i) < 1.0 && gradient.m_Gradient_Stops.at(i) > 0.0)
            {
                float stop_new = std::pow(gradient.m_Gradient_Stops.at(i),4);
                gradient.m_Gradient_Stops[i] = stop_new;
            }
        }

        return gradient;

    }
    inline ColorGradient ApplyInvLog()
    {
        ColorGradient gradient;


        gradient.m_Gradient_Stops = m_Gradient_Stops;
        gradient.m_Gradient_Colors = m_Gradient_Colors;

        for(int i = 0; i < gradient.m_Gradient_Colors.size(); i++)
        {
            if(gradient.m_Gradient_Stops.at(i) < 1.0 && gradient.m_Gradient_Stops.at(i) > 0.0)
            {
                float stop_new = std::pow(gradient.m_Gradient_Stops.at(i),0.25);
                gradient.m_Gradient_Stops[i] = stop_new;
            }
        }

        return gradient;

    }

    inline ColorGradient ToggleTransparancy()
    {
        ColorGradient gradient;
        gradient.m_Gradient_Stops = m_Gradient_Stops;
        gradient.m_Gradient_Colors = m_Gradient_Colors;


        if(m_Gradient_Stops.size() < 2)
        {
            gradient.m_Gradient_Stops.clear();
            gradient.m_Gradient_Colors.clear();
            gradient.m_Gradient_Stops.push_back(0.0);
            gradient.m_Gradient_Stops.push_back(1.0);
            gradient.m_Gradient_Colors.push_back(ColorF(0.0,0.0,0.0,1.0));
            gradient.m_Gradient_Colors.push_back(ColorF(1.0,1.0,1.0,1.0));

        }else {

            ColorF c1 = gradient.m_Gradient_Colors.at(0);
            if(c1.a < 0.99)
            {
                //remove transparancy
                for(int i = 0; i < m_Gradient_Stops.size(); i++)
                {
                    ColorF c = gradient.m_Gradient_Colors.at(i);
                    c.a = 1.0;
                    gradient.m_Gradient_Colors[i] = c;

                }
            }else {

                //add transparancy
                float threshold = std::sqrt(((float)(m_Gradient_Stops.size())));
                float visibility = 0.0;
                for(int i = 0; i < std::min(threshold,(float)m_Gradient_Stops.size()); i++)
                {
                    ColorF c = gradient.m_Gradient_Colors.at(i);
                    c.a = visibility;
                    gradient.m_Gradient_Colors[i] =c;
                    if(i == 0)
                    {
                        visibility = 0.5;
                    }else {
                        visibility = 1.0-((1.0-visibility) * 0.5);
                    }
                }
            }

        }

        return gradient;
    }

};



SERIALIZABLE_FIELDS_BEGIN(ColorGradient)
//–– static field registrations ––
SERIALIZABLE_FIELD(ColorGradient,
                        "GradientStops",
                        m_Gradient_Stops,
                        std::vector<float>,
                        "vector<float>",
                        "[]",
                        false,
                        "Normalized stop positions (0.0–1.0)")

SERIALIZABLE_FIELD(ColorGradient,
                        "GradientColors",
                        m_Gradient_Colors,
                        std::vector<ColorF>,
                        "vector<ColorF>",
                        "[]",
                        false,
                        "Colors corresponding to each stop")
SERIALIZABLE_FIELDS_END()


//#include "generalsettingsmanager.h"


inline static ColorGradient GetDefaultGradient(int g)
{

    ColorGradient grad;

    if(g == GRADIENT_WH)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_WH_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_WH_COLORS[i]);
        }
    }else if(g == GRADIENT_HS)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_GRAYSCALE_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_GRAYSCALE_COLORS[i]);
        }
    }else if(g == GRADIENT_UI)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_UI_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_UI_COLORS[i]);
        }
    }else if(g == GRADIENT_RYG)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_RYG_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_RYG_COLORS[i]);
        }
    }else if(g == GRADIENT_ELEVATION)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_ELEVATION_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_ELEVATION_COLORS[i]);
        }
    }else if(g == GRADIENT_RBGB)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_RBGB_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_RBGB_COLORS[i]);
        }
    }else if(g == GRADIENT_BLUES)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_BLUES_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_BLUES_COLORS[i]);
        }
    }else if(g == GRADIENT_REDS)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_REDS_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_REDS_COLORS[i]);
        }
    }else if(g == GRADIENT_MAGMA)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_MAGMA_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_MAGMA_COLORS[i]);
        }

    }else if(g == GRADIENT_WH_FLUIDS)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_FLUIDS_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_FLUIDS_COLORS[i]);
        }

    }else if(g == GRADIENT_WH_SOLIDS)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_SOLIDS_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_SOLIDS_COLORS[i]);
        }

    }else if(g == GRADIENT_VEL_WHITE)
    {
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_VEL_WHITE_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_VEL_WHITE_COLORS[i]);
        }

    }else if(g == GRADIENT_UI_USER)
    {

        //get gradient from general setting manager
        //bool ok;
        //QString data = GetSettingsManager()->GetSetting("USERGRADIENT",&ok); // assume this holds the json string

        //if(!ok )
        {
            for(int i = 0; i < GRADIENT_NCOLORS; i++)
            {
                grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_UI_STOPS[i]);
                grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_UI_COLORS[i]);
            }
        }/*else
        {
            QJsonDocument doc = QJsonDocument::fromJson(data.toUtf8());
            QJsonObject obj;
            if(!doc.isNull())
            {
                if(doc.isObject())
                {
                    obj = doc.object();
                    grad.Restore(&obj);
                }
                else
                {
                    for(int i = 0; i < GRADIENT_NCOLORS; i++)
                    {
                        grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_UI_STOPS[i]);
                        grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_UI_COLORS[i]);
                    }
                }
            }
            else
            {
                for(int i = 0; i < GRADIENT_NCOLORS; i++)
                {
                    grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_UI_STOPS[i]);
                    grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_UI_COLORS[i]);
                }
            }
        }*/


    }else {//default grayscale
        for(int i = 0; i < GRADIENT_NCOLORS; i++)
        {
            grad.m_Gradient_Stops.push_back(COLORGRADIENT_DEFEAULT_UI_STOPS[i]);
            grad.m_Gradient_Colors.push_back(COLORGRADIENT_DEFEAULT_UI_COLORS[i]);
        }
    }

    return grad;

}

inline static ColorGradient GetDefaultGradientFromName(std::string name)
{
    if(iequals(name,"Default"))
    {
        return GetDefaultGradient(GRADIENT_UI);
    }
    if(iequals(name,"Spectral"))
    {
        return GetDefaultGradient(GRADIENT_UI);
    }
    if(iequals(name,"Rainbow"))
    {
        return GetDefaultGradient(GRADIENT_UI);
    }
    if(iequals(name,"Water"))
    {
        return GetDefaultGradient(GRADIENT_WH);
    }
    if(iequals(name,"Hillshade"))
    {
        return GetDefaultGradient(GRADIENT_HS);
    }
    if(iequals(name,"Marianne"))
    {
        return GetDefaultGradient(GRADIENT_UI);
    }
    if(iequals(name,"RYG"))
    {
        return GetDefaultGradient(GRADIENT_RYG);
    }
    if(iequals(name,"Elevation"))
    {
        return GetDefaultGradient(GRADIENT_ELEVATION);
    }
    if(iequals(name,"RBGB"))
    {
        return GetDefaultGradient(GRADIENT_RBGB);
    }
    if(iequals(name,"Blues"))
    {
        return GetDefaultGradient(GRADIENT_BLUES);
    }
    if(iequals(name,"Reds"))
    {
        return GetDefaultGradient(GRADIENT_REDS);
    }
    if(iequals(name,"Magma"))
    {
        return GetDefaultGradient(GRADIENT_MAGMA);
    }
    if(iequals(name,"Fluids"))
    {
        return GetDefaultGradient(GRADIENT_WH_FLUIDS);
    }
    if(iequals(name,"Solids"))
    {
        return GetDefaultGradient(GRADIENT_WH_SOLIDS);
    }
    if(iequals(name,"White"))
    {
        return GetDefaultGradient(GRADIENT_VEL_WHITE);
    }
    if(iequals(name,"User"))
    {
        return GetDefaultGradient(GRADIENT_UI_USER);
    }

    return GetDefaultGradient(GRADIENT_UI);

}


#endif // COLORGRADIENT_H
