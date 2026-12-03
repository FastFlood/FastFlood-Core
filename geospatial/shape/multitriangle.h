#ifndef MULTITRIANGLE_H
#define MULTITRIANGLE_H

#include "shape.h"
#include "triangle.h"

class LSMMultiTriangle: public LSMShape
{

    std::vector<SPHTriangle*> m_List;

    BoundingBox m_BoundingBox;
public:
    inline LSMMultiTriangle() : LSMShape(LISEM_SHAPE_MULTITRIANGLE)
    {
    }

    inline void Add(SPHTriangle * p)
    {
        m_List.push_back(p);
        if(m_List.size() == 0)
        {
            m_BoundingBox = p->GetBoundingBox();
        }else {
            m_BoundingBox.MergeWith(p->GetBoundingBox());
        }
    }

    inline int GetTriangleCount()
    {
        return m_List.size();
    }

    inline SPHTriangle * GetTriangle(int i)
    {
        return m_List.at(i);
    }

    inline LSMShape * Copy() override
    {

        LSMMultiTriangle *mp = new LSMMultiTriangle();

        for(int j = 0; j < GetTriangleCount(); j++)
        {
            mp->Add((SPHTriangle *)GetTriangle(j)->Copy());
        }

        return mp;
    }

    virtual LSMVector2 GetClosestEdgeLocation(LSMVector2 pos) override
    {
        LSMVector2 closest = LSMVector2(1e31,1e31);
        float mindist = 1e31;

        for(int j = 0; j < m_List.size(); j++)
        {
            LSMVector2 p = m_List.at(j)->GetClosestEdgeLocation(pos);
            float distance = LSMVector2(pos - p).size();
            if(j == 0)
            {
                mindist = distance;
            }else if(distance < mindist)
            {
                mindist = distance;
                closest = p;
            }
        }

        return closest;
    }

    virtual LSMVector2 GetClosestVertex(LSMVector2 pos) override
    {
        LSMVector2 closest = LSMVector2(1e31,1e31);
        float mindist = 1e31;

        for(int j = 0; j < m_List.size(); j++)
        {
            LSMVector2 p = m_List.at(j)->GetClosestVertex(pos);
            float distance = LSMVector2(pos - p).size();
            if(j == 0)
            {
                mindist = distance;
            }else if(distance < mindist)
            {
                mindist = distance;
                closest = p;
            }
        }

        return closest;
    }

    inline void Destroy() override
    {

        //(the triangles belong to this shape)
        for(int j = 0; j < GetTriangleCount(); j++)
        {
            m_List.at(j)->Destroy();
            delete m_List.at(j);
        }
        m_List.clear();
    }

    virtual bool Contains(LSMVector2 pos, double tolerence)
    {

        for(int i = 0; i < m_List.size(); i++)
        {
            if(m_List.at(i)->GetBoundingBox().Contains(pos.x,pos.y,tolerence))
            {
                if(m_List.at(i)->Contains(pos,tolerence))
                {
                    return true;
                }
            }
        }
        return false;
    }


    inline BoundingBox GetBoundingBox()
    {
        return m_BoundingBox;
    }

};

#endif // MULTITRIANGLE_H
