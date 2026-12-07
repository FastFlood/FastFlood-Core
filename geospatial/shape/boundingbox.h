#ifndef BOUNDINGBOX_H
#define BOUNDINGBOX_H
#include "../common/defines.h"
#include <math.h>
#include <cmath>
#include <algorithm>
#include "../util/lsm_vector2.h"
#include "../util/lsm_vector3.h"
#include "../util/stringutil.h"





class BoundingBox3D
{
    friend class BoundingBox;

private:
    double m_MinX = 0.0;
    double m_MaxX = 0.0;
    double m_MinY = 0.0;
    double m_MaxY = 0.0;
    double m_MinZ = 0.0;
    double m_MaxZ = 0.0;
public:

    inline BoundingBox3D()
    {

    }

    inline BoundingBox3D(double xmin,double xmax, double ymin, double ymax,double zmin, double zmax)
    {
        Set(xmin,xmax,ymin,ymax,zmin,zmax);
    }

    inline void Set(LSMVector3 p)
    {
        Set(p.x,p.x,p.y,p.y,p.z,p.z);
    }
    inline void Set(double xmin,double xmax, double ymin, double ymax,double zmin, double zmax)
    {
        m_MinX = xmin < xmax? xmin : xmax;
        m_MaxX = xmin < xmax? xmax : xmin;
        m_MinY = ymin < ymax? ymin : ymax;
        m_MaxY = ymin < ymax? ymax : ymin;
        m_MinZ = zmin < zmax? zmin : zmax;
        m_MaxZ = zmin < zmax? zmax : zmin;
    }

    inline void Move(LSMVector3 p)
    {
        m_MinX += p.x;
        m_MinY += p.y;
        m_MinZ += p.z;
        m_MaxX += p.x;
        m_MaxY += p.y;
        m_MaxZ += p.z;

    }

    inline void Merge(BoundingBox3D p)
    {

        this->m_MaxX = std::max((double)p.GetMaxX(),this->m_MaxX);
        this->m_MinX = std::min((double)p.GetMinX(),this->m_MinX);
        this->m_MaxY = std::max((double)p.GetMaxY(),this->m_MaxY);
        this->m_MinY = std::min((double)p.GetMinY(),this->m_MinY);
        this->m_MaxZ = std::max((double)p.GetMaxZ(),this->m_MaxZ);
        this->m_MinZ = std::min((double)p.GetMinZ(),this->m_MinZ);

    }

    inline void Merge(LSMVector3 p)
    {

        this->m_MaxX = std::max((double)p.X(),this->m_MaxX);
        this->m_MinX = std::min((double)p.X(),this->m_MinX);
        this->m_MaxY = std::max((double)p.Y(),this->m_MaxY);
        this->m_MinY = std::min((double)p.Y(),this->m_MinY);
        this->m_MaxZ = std::max((double)p.Z(),this->m_MaxZ);
        this->m_MinZ = std::min((double)p.Z(),this->m_MinZ);

    }
    inline void And(BoundingBox3D b)
    {
        this->m_MaxX = std::min(b.m_MaxX,this->m_MaxX);
        this->m_MinX = std::max(b.m_MinX,this->m_MinX);
        this->m_MaxY = std::min(b.m_MaxY,this->m_MaxY);
        this->m_MinY = std::max(b.m_MinY,this->m_MinY);
        this->m_MaxZ = std::min(b.m_MaxZ,this->m_MaxZ);
        this->m_MinZ = std::max(b.m_MinZ,this->m_MinZ);
        this->Set(m_MinX,m_MaxX,m_MinY,m_MaxY,m_MinZ,m_MaxZ);
    }

    inline double GetVolume()
    {
        return std::fabs((m_MaxX - m_MinX)*(m_MaxY * m_MinY)*(m_MaxZ - m_MinZ));
    }

    inline double GetMinX() const
    {
        return m_MinX;
    }

    inline double GetMaxX() const
    {
        return m_MaxX;
    }
    inline double GetMinY() const
    {
        return m_MinY;
    }
    inline double GetMinZ() const
    {
        return m_MinZ;
    }
    inline double GetMaxY() const
    {
        return m_MaxY;
    }
    inline double GetMaxZ() const
    {
        return m_MaxZ;
    }

    inline double GetCenterX() const
    {
        return 0.5f*(m_MinX + m_MaxX);
    }
    inline double GetCenterY() const
    {
        return 0.5f*(m_MinY + m_MaxY);
    }
    inline double GetCenterZ() const
    {
        return 0.5f*(m_MinZ+ m_MaxZ);
    }
    inline double GetSizeX() const
    {
        return fabs((m_MaxX - m_MinX));
    }
    inline double GetSizeY() const
    {
        return fabs((m_MaxY - m_MinY));
    }
    inline double GetSizeZ() const
    {
        return fabs((m_MaxZ - m_MinZ));
    }

    inline bool Overlaps(BoundingBox3D b)
    {
        if((b.m_MinX <= m_MinX && b.m_MaxX >= m_MaxX) || (b.m_MaxX <= m_MaxX && b.m_MaxX >= m_MinX) || (b.m_MinX >= m_MinX && b.m_MinX <= m_MaxX))
        {
            if((b.m_MinY <= m_MinY && b.m_MaxY >= m_MaxY) || (b.m_MaxY <= m_MaxY && b.m_MaxY >= m_MinY) || (b.m_MinY >= m_MinY && b.m_MinY <= m_MaxY))
            {
                if((b.m_MinZ <= m_MinZ && b.m_MaxZ >= m_MaxZ) || (b.m_MaxZ <= m_MaxZ && b.m_MaxZ >= m_MinZ) || (b.m_MinZ >= m_MinZ && b.m_MinZ <= m_MaxZ))
                {
                    return true;
                }
            }
        }
        return false;
    }



};

class BoundingBox
{
    private:
    double m_MinX = 0.0;
    double m_MaxX = 0.0;
    double m_MinY = 0.0;
    double m_MaxY = 0.0;

public:
    /// Returns a new BoundingBox (centered) with the given aspect ratio (w/h)
    /// that fits entirely inside *this*.
    BoundingBox fitInside(double aspectRatio) const
    {
        double width  = m_MaxX - m_MinX;
        double height = m_MaxY - m_MinY;

        double targetW, targetH;

        // Compare the container's aspect ratio to desired:
        // if container is “too wide”, limit by height; otherwise limit by width.
        if (width / height > aspectRatio) {
            targetH = height;
            targetW = targetH * aspectRatio;
        }
        else {
            targetW = width;
            targetH = targetW / aspectRatio;
        }

        // Center the new box within the original
        double offsetX = (width  - targetW) / 2.0;
        double offsetY = (height - targetH) / 2.0;

        return BoundingBox(
            m_MinX + offsetX,
            m_MinX + offsetX + targetW,
            m_MinY + offsetY,
            m_MinY + offsetY + targetH
        );
    }

    inline float n3min(float a, float b, float c)
    {
        if(a < b)
        {
            return c <a? c: a;
        }else
        {
            return c <b? c: b;
        }
    }


    inline float n3max(float a, float b, float c)
    {
        if(a > b)
        {
            return c >a? c: a;
        }else
        {
            return c >b? c: b;
        }
    }
public:

    inline BoundingBox()
    {

    }
    inline BoundingBox(double xmin,double xmax, double ymin, double ymax)
    {
        Set(xmin,xmax,ymin,ymax);
    }
    inline BoundingBox(LSMVector3 p1, LSMVector3 p2, LSMVector3 p3)
    {

        Set(n3min(p1.x,p2.x,p3.x),n3max(p1.x,p2.x,p3.x),n3min(p1.z,p2.z,p3.z),n3max(p1.z,p2.z,p3.z));

    }

    ~BoundingBox();

    inline BoundingBox(LSMVector3 p)
    {
        m_MinX = p.x;
        m_MaxX = p.x;
        m_MinY = p.y;
        m_MaxY = p.y;
    }

    inline void ExpandToIncludeX(double xmin, double xmax)
    {

        m_MinX = std::min(xmin,m_MinX);
        m_MaxX = std::min(xmax,m_MaxX);

    }
    inline void ExpandToIncludeY(double ymin, double ymax)
    {


        m_MinY = std::min(ymin,m_MinY);
        m_MaxY = std::min(ymax,m_MaxY);
    }
    inline LSMVector2 ULC()
    {
        return LSMVector2(m_MinX, m_MinY);
    }

    inline LSMVector2 Size()
    {
        return LSMVector2(GetSizeX(),GetSizeY());
    }
    inline void Set(double xmin,double xmax, double ymin, double ymax)
    {
        m_MinX = xmin < xmax? xmin : xmax;
        m_MaxX = xmin < xmax? xmax : xmin;
        m_MinY = ymin < ymax? ymin : ymax;
        m_MaxY = ymin < ymax? ymax : ymin;
    }

    inline void Scale(double s)
    {
        double width = GetSizeX();
        double height = GetSizeY();
        double cx = GetCenterX();
        double cy = GetCenterY();

        Set(cx - s* 0.5 * width,cx + s* 0.5 * width,cy - s* 0.5 * height,cy + s* 0.5 * height);
    }

    inline void ScaleX(double s)
    {
        double width = GetSizeX();
        double height = GetSizeY();
        double cx = GetCenterX();
        double cy = GetCenterY();

        //FF::cout << "correct_ ratio2  " << s << " " << GetSizeX() << std::endl;


        Set(cx - s* 0.5 * width,cx + s* 0.5 * width,cy -  0.5 * height,cy + 0.5 * height);
    }

    inline void ScaleY(double s)
    {
        double width = GetSizeX();
        double height = GetSizeY();
        double cx = GetCenterX();
        double cy = GetCenterY();

        Set(cx -  0.5 * width,cx +  0.5 * width,cy - s* 0.5 * height,cy + s* 0.5 * height);
    }

    inline void CorrectAspectRatio(double ratio)
    {


        double ratio_this = std::fabs(GetSizeX())/std::max(1e-12,std::fabs(GetSizeY()));

        this->ScaleX(ratio/ratio_this);
    }

    inline LSMVector2 GetCoordinateRelativeFromAbsolute(LSMVector2 absolute)
    {
        LSMVector2 ret;
        ret.x = (absolute.x - GetMinX())/(std::max(1.0e-30,GetSizeX()));
        ret.y = (absolute.y - GetMinY())/(std::max(1.0e-30,GetSizeY()));
        return ret;
    }

    inline LSMVector2 GetCoordinateAbsoluteFromRelative(LSMVector2 relative)
    {
        LSMVector2 ret;
        ret.x = GetMinX() + relative.x * GetSizeX();
        ret.y = GetMinY() + relative.y * GetSizeY();
        return ret;
    }

    inline bool AllFinite() const
    {
        return (std::isfinite(m_MinX) &&std::isfinite(m_MaxX)&&std::isfinite(m_MaxY)&&std::isfinite(m_MinY));
    }
    inline double GetMinX() const
    {
        return m_MinX;
    }

    inline double GetMaxX() const
    {
        return m_MaxX;
    }
    inline double GetMinY() const
    {
        return m_MinY;
    }
    inline double GetMaxY() const
    {
        return m_MaxY;
    }

    inline double GetCenterX() const
    {
        return 0.5f*(m_MinX + m_MaxX);
    }
    inline double GetCenterY() const
    {
        return 0.5f*(m_MinY + m_MaxY);
    }
    inline double GetSizeX() const
    {
        return fabs((m_MaxX - m_MinX));
    }
    inline double GetSizeY() const
    {
        return fabs((m_MaxY - m_MinY));
    }

    inline void SetSizeX(double s)
    {
        double xmid = GetCenterX();
        Set(xmid - 0.5*s,xmid+0.5*s,GetMinY(),GetMaxY());
    }
    inline void SetSizeY(double s)
    {
        double ymid = GetCenterY();
        Set(GetMinX(),GetMaxX(),ymid - 0.5*s,ymid+0.5*s);
    }


    inline bool Contains(const BoundingBox & b) const
    {
        if(b.GetMinX() >= GetMinX() && b.GetMinX() <= GetMaxX() && b.GetMaxX() >= GetMinX() && b.GetMaxX() <= GetMaxX())
        {
            if(b.GetMinY() >= GetMinY() && b.GetMinY() <= GetMaxY() && b.GetMaxY() >= GetMinY() && b.GetMaxY() <= GetMaxY())
            {
                return true;
            }
        }
        return false;
    }

    inline bool Contains(double x, double y, double tolerence = 0.0) const
    {
        if((x >= m_MinX - tolerence) && (x <= m_MaxX + tolerence) && (y >= m_MinY - tolerence) && (y <= m_MaxY + tolerence))
        {
            return true;
        }
        return false;
    }

    inline bool Overlaps(BoundingBox b)
    {
        if((b.m_MinX <= m_MinX && b.m_MaxX >= m_MaxX) || (b.m_MaxX <= m_MaxX && b.m_MaxX >= m_MinX) || (b.m_MinX >= m_MinX && b.m_MinX <= m_MaxX))
        {
            if((b.m_MinY <= m_MinY && b.m_MaxY >= m_MaxY) || (b.m_MaxY <= m_MaxY && b.m_MaxY >= m_MinY) || (b.m_MinY >= m_MinY && b.m_MinY <= m_MaxY))
            {
                return true;
            }
        }
        return false;
    }

    inline bool Overlaps(BoundingBox3D b)
    {
        if((b.m_MinX <= m_MinX && b.m_MaxX >= m_MaxX) || (b.m_MaxX <= m_MaxX && b.m_MaxX >= m_MinX) || (b.m_MinX >= m_MinX && b.m_MinX <= m_MaxX))
        {
            if((b.m_MinZ <= m_MinY && b.m_MaxZ >= m_MaxY) || (b.m_MaxZ <= m_MaxY && b.m_MaxZ >= m_MinY) || (b.m_MinZ >= m_MinY && b.m_MinZ <= m_MaxY))
            {
                return true;
            }
        }
        return false;
    }

    inline void MoveInto(BoundingBox b)
    {

        double difminx = m_MinX - b.m_MinX;
        if(difminx < 0)
        {
            m_MinX -= difminx;
            m_MaxX -= difminx;
        }
        double difmaxx = m_MaxX - b.m_MaxX;
        if(difmaxx > 0)
        {
            m_MinX -= difmaxx;
            m_MaxX -= difmaxx;
        }

        double difminy = m_MinY - b.m_MinY;
        if(difminy < 0)
        {
            m_MinY -= difminy;
            m_MaxY -= difminy;
        }
        double difmaxy = m_MaxY - b.m_MaxY;
        if(difmaxy > 0)
        {
            m_MinY -= difmaxy;
            m_MaxY -= difmaxy;
        }

    }
    inline float GetArea()
    {
        return (m_MaxX-m_MinX) *(m_MaxY-m_MinY);
    }

    inline void And(BoundingBox b)
    {
        this->m_MaxX = std::min(b.m_MaxX,this->m_MaxX);
        this->m_MinX = std::max(b.m_MinX,this->m_MinX);
        this->m_MaxY = std::min(b.m_MaxY,this->m_MaxY);
        this->m_MinY = std::max(b.m_MinY,this->m_MinY);
        if(m_MaxX < m_MinX)
        {
            m_MaxX = 0.0;
            m_MinX = 0.0;
        }
        if(m_MaxY < m_MinY)
        {
            m_MaxY = 0.0;
            m_MinY = 0.0;
        }
    }

    inline void MergeWith(BoundingBox b)
    {
        this->m_MaxX = std::max(b.m_MaxX,this->m_MaxX);
        this->m_MinX = std::min(b.m_MinX,this->m_MinX);
        this->m_MaxY = std::max(b.m_MaxY,this->m_MaxY);
        this->m_MinY = std::min(b.m_MinY,this->m_MinY);
    }

    inline void SetAs(LSMVector2 p)
    {
        this->m_MaxX = (double)p.X();
        this->m_MinX = (double)p.X();
        this->m_MaxY = (double)p.Y();
        this->m_MinY = (double)p.Y();
    }

    inline void MergeWith(LSMVector2 p)
    {
        this->m_MaxX = std::max((double)p.X(),this->m_MaxX);
        this->m_MinX = std::min((double)p.X(),this->m_MinX);
        this->m_MaxY = std::max((double)p.Y(),this->m_MaxY);
        this->m_MinY = std::min((double)p.Y(),this->m_MinY);
    }

    inline double OverlapArea(BoundingBox b)
    {
        BoundingBox temp = *this;
        temp.And(b);
        return temp.GetArea();
    }


    static inline BoundingBox Merge(BoundingBox b1, BoundingBox b2)
    {
        b1.MergeWith(b2);
        return b1;
    }


    inline void Move(LSMVector2 d)
    {

        m_MaxX += d.x;
        m_MinX += d.x;
        m_MinY += d.y;
        m_MaxY += d.y;
    }

    inline std::string toString() const
    {
        return std::string(std::to_string(m_MinX) + ";" + std::to_string(m_MaxX) + ";" + std::to_string(m_MinY)+ ";" + std::to_string(m_MaxY));
    }

    inline void fromString(std::string x)
    {
        std::vector<std::string> l = string_split(x,';');
        if(l.size() == 4)
        {
            m_MinX = StringToDouble(l[0]);
            m_MaxX = StringToDouble(l[0]);
            m_MinY = StringToDouble(l[0]);
            m_MaxY = StringToDouble(l[0]);
        }else {
            m_MinX = 0.0;
            m_MaxX = 0.0;
            m_MinY = 0.0;
            m_MaxY = 0.0;
        }
    }

    inline LSMVector3 LimitWithin(LSMVector3 v)
    {
        if(v.x > m_MaxX)
        {
            v.x = m_MaxX;
        }else if(v.x < m_MinX)
        {
            v.x = m_MinX;
        }

        if(v.y > m_MaxY)
        {
            v.y = m_MaxY;
        }else if(v.x < m_MinY)
        {
            v.y = m_MinY;
        }

        return v;
    }

};


/*
SERIALIZABLE_FIELDS_BEGIN(BoundingBox)

SERIALIZABLE_FIELD(BoundingBox,
                        "MinX",
                        m_MinX,
                        double,
                        "double",
                        "0.0",
                        false,
                        "Minimum X coordinate")

SERIALIZABLE_FIELD(BoundingBox,
                        "MaxX",
                        m_MinX,
                        double,
                        "double",
                        "0.0",
                        false,
                        "Maximum X coordinate")

SERIALIZABLE_FIELD(BoundingBox,
                        "MinY",
                        m_MinY,
                        double,
                        "double",
                        "0.0",
                        false,
                        "Minimum Y coordinate")

SERIALIZABLE_FIELD(BoundingBox,
                        "MaxY",
                        m_MaxY,
                        double,
                        "double",
                        "0.0",
                        false,
                        "Maximum Y coordinate")

SERIALIZABLE_FIELDS_END()*/

#endif // BOUNDINGBOX_H


