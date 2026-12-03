#ifndef COLORF_H
#define COLORF_H

#include "serialization.h"
#include "stringutil.h"


class ColorF  : public Serializable<ColorF>
{

public:
    float r,g,b,a = 0;

    ColorF()
    {

    }
    ColorF(double in_r, double in_g, double in_b, double in_a)
    {
        r= in_r; g = in_g; b = in_b; a = in_a;
    }
    ColorF(float in_r, float in_g, float in_b, float in_a)
    {
        r= in_r; g = in_g; b = in_b; a = in_a;
    }
    ColorF(int in_r, int in_g, int in_b, int in_a)
    {
        r = (float)(in_r)/255.0f;
        g = (float)(in_g)/255.0f;
        b = (float)(in_b)/255.0f;
        a = (float)(in_a)/255.0f;
    }

    inline bool operator == (const ColorF & c) const
    {
        return (r == c.r && g == c.g && b == c.b && a == c.a);
    }

    inline bool operator == (const ColorF & c)
    {
        return (r == c.r && g == c.g && b == c.b && a == c.a);
    }
    inline std::string toHexString() const
    {
        int R = r * 255.0;
        int G = g * 255.0;
        int B = b * 255.0;
        int A = a * 255.0;
        if ((R >= 0 && R <= 255)
                && (G >= 0 && G <= 255)
                && (B >= 0 && B <= 255)&& (A >= 0 && A <= 255))
        {

                std::string hexCode = "#";
                hexCode += decToHexa(R);
                hexCode += decToHexa(G);
                hexCode += decToHexa(B);
                hexCode += decToHexa(A);
                return hexCode;
        }

            // The hex color code doesn't exist
        else
        {
                return "#00000000";
        }
    }
    inline std::string toString() const
    {
        return std::string(to_string<float>(r) + ";" + to_string<float>(g) + ";" + to_string<float>(b)+ ";" + to_string<float>(a));
    }

    inline void fromString(std::string x)
    {

        if(x.starts_with("#"))
        {
            x.erase(0,1);

            if(x.length() == 6)
            {


                const char *str = x.c_str();
                int ri, gi, bi;
                sscanf(str, "%02x%02x%02x", &ri, &gi, &bi);
                r = ((double)ri)/255.0;
                g = ((double)gi)/255.0;
                b = ((double)bi)/255.0;
                a = 1.0;
            }else if(x.length() == 8)
            {
                const char *str = x.c_str();
                int ri, gi, bi, ai;
                sscanf(str, "%02x%02x%02x%02x", &ri, &gi, &bi, &ai);
                r = ((double)ri)/255.0;
                g = ((double)gi)/255.0;
                b = ((double)bi)/255.0;
                a = ((double)ai)/255.0;
            }else
            {
                r = 0;
                b = 0;
                g = 0;
                a = 0;
            }
        }else
        {
            std::vector<std::string> l = string_split(x,';');
            if(l.size() == 4)
            {
                r = StringToDouble(l[0]);
                g = StringToDouble(l[1]);
                b = StringToDouble(l[2]);
                a = StringToDouble(l[3]);
            }else if(l.size() == 3)
            {
                r = StringToDouble(l[0]);
                g = StringToDouble(l[1]);
                b = StringToDouble(l[2]);
                a = 1.0;
            }else{
                r = 1.0;
                g = 0.0;
                b = 0.0;
                a = 1.0;
            }
        }



    }

};



SERIALIZABLE_FIELDS_BEGIN(ColorF)
//–– static field registrations ––
SERIALIZABLE_FIELD(ColorF,
                        "r",
                        r,
                        float,
                        "float",
                        "0.0",
                        false,
                        "Red channel")

SERIALIZABLE_FIELD(ColorF,
                        "g",
                        g,
                        float,
                        "float",
                        "0.0",
                        false,
                        "Green channel")

SERIALIZABLE_FIELD(ColorF,
                        "b",
                        b,
                        float,
                        "float",
                        "0.0",
                        false,
                        "Blue channel")

SERIALIZABLE_FIELD(ColorF,
                        "a",
                        a,
                        float,
                        "float",
                        "0.0",
                        false,
                        "Alpha channel")
SERIALIZABLE_FIELDS_END()


#endif // COLORF_H
