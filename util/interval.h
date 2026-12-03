#ifndef _INTERVAL_H
#define _INTERVAL_H

#include "stringutil.h"
#include "serialization.h"

class Interval : public Serializable<Interval>
{
public:
    double m_min = 0.0f;
    double m_max = 0.0f;


    inline Interval()
    {
    }

    inline Interval(double min, double max)
    {
        Set(min,max);

    }
    void Set(double min, double max)
    {
        if(max>min)
        {

            m_min = min;
            m_max= max;
        }else {

            m_min = max;
            m_max= min;
        }
    }
    bool Contains(double val)
    {
        if(!(val < m_min || val > m_max))
        {
            return true;
        }
        return false;
    }
    void SetMax(double x)
    {
        m_max = x;
    }
    void SetMin(double x)
    {
        m_min = x;
    }
    float GetMin()
    {
        return m_min;
    }
    float GetMax()
    {
        return m_max;
    }

    inline std::string toString()
    {
        return std::string(to_string<double>(m_min) + ";" + to_string<double>(m_max));
    }

    inline void fromString(std::string x)
    {
        std::vector<std::string> l = string_split(x,';');
        if(l.size() == 2)
        {
            m_min = StringToDouble(l[0]);
            m_max = StringToDouble(l[0]);
        }else {
            m_min =0;
            m_max = 0;
        }
    }

};

SERIALIZABLE_FIELDS_BEGIN(Interval)
// Static field registrations:
SERIALIZABLE_FIELD(Interval, "Min", m_min, double, "double", "0.0", false, "Lower bound")
SERIALIZABLE_FIELD(Interval, "Max", m_max, double, "double", "0.0", false, "Upper bound")
SERIALIZABLE_FIELDS_END()


class Interval2D
{
    float m_minx;
    float m_maxx;
    float m_miny;
    float m_maxy;

};

class Interval3D
{
    float m_minx;
    float m_maxx;
    float m_miny;
    float m_maxy;
    float m_minz;
    float m_maxz;

};
#endif // _INTERVAL_H
