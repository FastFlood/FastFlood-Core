#ifndef SHAPELAYER_H
#define SHAPELAYER_H

#include "shape.h"
#include "feature.h"
#include <iostream>
#include <algorithm>
#include <functional>
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "gdal.h"
#include "geometrybase.h"
#include "interval.h"
#include "../geospatial/geoprojection.h"
#include "vectorgeometrylist.h"

#define ATTRIBUTE_TYPE_UNKNOWN 0
#define ATTRIBUTE_TYPE_INT32 1
#define ATTRIBUTE_TYPE_INT64 2
#define ATTRIBUTE_TYPE_FLOAT64 3
#define ATTRIBUTE_TYPE_BOOL 4
#define ATTRIBUTE_TYPE_STRING 5

#define FH_FIELD_PRECISION 50

//matches the Table Type definitions
class  AttributeList
{
public:
    std::string m_Name;
    int m_type;

    static inline bool IsNumeric(int type)
    {
        if(type == ATTRIBUTE_TYPE_INT32 || type==ATTRIBUTE_TYPE_INT64 || type==ATTRIBUTE_TYPE_FLOAT64 || type == ATTRIBUTE_TYPE_BOOL)
        {
            return true;
        }
        return false;
    }


    std::vector<int64_t> m_ListInt64;
    std::vector<int32_t> m_ListInt32;
    std::vector<double> m_ListFloat64;
    std::vector<bool> m_ListBool;
    std::vector<std::string> m_ListString;

    inline void Clear()
    {
        m_ListInt64.clear();
        m_ListInt32.clear();
        m_ListFloat64.clear();
        m_ListBool.clear();
        m_ListString.clear();
    }
    std::string GetTypeAsString()
    {
        if(m_type == ATTRIBUTE_TYPE_INT32)
        {
            return "Integer (32-bit)";
        }else if(m_type == ATTRIBUTE_TYPE_INT64)
        {
           return "Integer (64-bit)";
       }else if(m_type == ATTRIBUTE_TYPE_FLOAT64)
        {
           return "Float (64-bit)";
       }else if(m_type == ATTRIBUTE_TYPE_BOOL)
        {
            return "Boolean";
        }else if(m_type == ATTRIBUTE_TYPE_STRING)
        {
           return "text";
       }else
        {
           return "Unkown (text assumed)";
        }

    }
    std::string GetValueAsString(int i)
    {
        if(m_type == ATTRIBUTE_TYPE_INT32)
        {
             if(m_ListInt32.size() > i)
             {
                 return std::to_string(m_ListInt32.at(i));
             }else {
                return "";
            }
        }else if(m_type == ATTRIBUTE_TYPE_INT64)
        {
            if(m_ListInt64.size() > i)
            {
                return std::to_string(m_ListInt64.at(i));
            }else {
               return "";
           }
       }else if(m_type == ATTRIBUTE_TYPE_FLOAT64)
        {
            if(m_ListFloat64.size() > i)
            {
                return std::to_string(m_ListFloat64.at(i));
            }else {
               return "";
           }
       }else if(m_type == ATTRIBUTE_TYPE_BOOL)
        {
            if(m_ListBool.size() > i)
            {
                return m_ListBool.at(i)? "true":  "false";
            }else {
               return "";
            }
        }else if(m_type == ATTRIBUTE_TYPE_STRING)
        {
            if(m_ListString.size() > i)
            {
                return m_ListString.at(i);
            }else {
               return "";
            }

       }else
        {
            if(m_ListString.size() > i)
            {
                return m_ListString.at(i);
            }else {
               return "";
            }
        }

    }

    inline bool isNumberType()
    {
        if(m_type == ATTRIBUTE_TYPE_INT32)
        {
                return true;
        }else if(m_type == ATTRIBUTE_TYPE_INT64)
        {
                return true;
       }else if(m_type == ATTRIBUTE_TYPE_FLOAT64)
        {
                return true;
       }else if(m_type == ATTRIBUTE_TYPE_BOOL)
        {
                return true;
        }else if(m_type == ATTRIBUTE_TYPE_STRING)
        {
                return false;
       }else
        {
                return false;
        }
    }

    LSMInterval GetValueInterval()
    {
        double min = 0.0;
        double max = 0.0;
        bool first = true;


        if(m_type == ATTRIBUTE_TYPE_INT32)
        {
            for(int i = 0; i < m_ListInt32.size(); i++)
            {
                if(first)
                {
                    first = false;
                    min = m_ListInt32.at(i);
                    max = m_ListInt32.at(i);
                }else {
                    min = std::min((double)(m_ListInt32.at(i)),min);
                    max = std::max((double)(m_ListInt32.at(i)),max);
                }
            }
        }else if(m_type == ATTRIBUTE_TYPE_INT64)
        {
            for(int i = 0; i < m_ListInt64.size(); i++)
            {
                if(first)
                {
                    first = false;
                    min = m_ListInt64.at(i);
                    max = m_ListInt64.at(i);
                }else {
                    min = std::min((double)(m_ListInt64.at(i)),min);
                    max = std::max((double)(m_ListInt64.at(i)),max);
                }
            }
       }else if(m_type == ATTRIBUTE_TYPE_FLOAT64)
        {
            for(int i = 0; i < m_ListFloat64.size(); i++)
            {
                if(first)
                {
                    first = false;
                    min = m_ListFloat64.at(i);
                    max = m_ListFloat64.at(i);
                }else {
                    min = std::min((double)(m_ListFloat64.at(i)),min);
                    max = std::max((double)(m_ListFloat64.at(i)),max);
                }
            }

       }else if(m_type == ATTRIBUTE_TYPE_BOOL)
        {
            min = 0;
            max = 1;
        }else if(m_type == ATTRIBUTE_TYPE_STRING)
        {
            for(int i = 0; i < m_ListString.size(); i++)
            {
                if(first)
                {
                    first = false;
                    min = StringToDouble(m_ListString.at(i));
                    max = StringToDouble(m_ListString.at(i));
                }else {
                    min = std::min((double)(StringToDouble(m_ListString.at(i))),min);
                    max = std::max((double)(StringToDouble(m_ListString.at(i))),max);
                }
            }

       }else
        {
            for(int i = 0; i < m_ListString.size(); i++)
            {
                if(first)
                {
                    first = false;
                    min = StringToDouble(m_ListString.at(i));
                    max = StringToDouble(m_ListString.at(i));
                }else {
                    min = std::min((double)(StringToDouble(m_ListString.at(i))),min);
                    max = std::max((double)(StringToDouble(m_ListString.at(i))),max);
                }
            }
        }

        return LSMInterval(min,max);
    }

    double GetValueAverage()
    {
        double total = 0.0;
        size_t count = 0;
        bool first = true;


        if(m_type == ATTRIBUTE_TYPE_INT32)
        {
            for(int i = 0; i < m_ListInt32.size(); i++)
            {
                total+= m_ListInt32.at(i);
                count +=1;
            }
        }else if(m_type == ATTRIBUTE_TYPE_INT64)
        {
            for(int i = 0; i < m_ListInt64.size(); i++)
            {
                total+= m_ListInt64.at(i);
                count +=1;
            }
       }else if(m_type == ATTRIBUTE_TYPE_FLOAT64)
        {
            for(int i = 0; i < m_ListFloat64.size(); i++)
            {
                total+= m_ListFloat64.at(i);
                count +=1;
            }

       }else if(m_type == ATTRIBUTE_TYPE_BOOL)
        {
            for(int i = 0; i < m_ListBool.size(); i++)
            {
                total+= m_ListBool.at(i)?1.0:0.0;
                count +=1;
            }
        }else if(m_type == ATTRIBUTE_TYPE_STRING)
        {
            for(int i = 0; i < m_ListString.size(); i++)
            {
                total+= StringToDouble(m_ListString.at(i));
                count +=1;
            }


       }else
        {
            for(int i = 0; i < m_ListString.size(); i++)
            {
                total+= StringToDouble(m_ListString.at(i));
                count +=1;
            }
        }

        return total/(std::max(1.0,(double)(count)));
    }

};


class ShapeLayer
{

private:
    std::string m_Name;
    int m_ShapeType = FH_SHAPE_UNKNOWN;     // a layer without features keeps this: it was left unset
    std::vector<Feature*> m_FeatureList;

    std::vector<AttributeList *> m_AttributeList;

    BoundingBox m_BoundingBox;

    float xmin;
    float ymin;
    float zmin;
    float xmax;
    float ymax;
    float zmax;

public:

    inline ShapeLayer()
    {

    }

    inline ShapeLayer(const ShapeLayer &s)
    {
        CopyFrom(&s);
    }

    inline ShapeLayer * Copy(std::string attrib_name = "", bool skipzeros = false)
    {

        ShapeLayer * layer = new ShapeLayer();

        layer->m_Name = m_Name;
        layer->m_ShapeType = m_ShapeType;

        layer->xmin = xmin;
        layer->xmax = xmax;
        layer->ymin = ymin;
        layer->ymax = ymax;
        layer->zmin = zmin;
        layer->zmax = zmax;

        if(attrib_name.size()>0)
        {
            //get
            int ati = this->GetAttributeIndex(attrib_name);
            if(ati >= 0)
            {
                std::vector<int> indices_kept = {};
                for(int i = 0; i < m_FeatureList.size(); i++)
                {
                    std::string val = this->GetAttributeValue(ati,i);
                    if(val.size() > 0 && val != "NULL")
                    {
                        if(skipzeros)
                        {
                            if(val != "0.0" && val != "0."  && val != "0")
                            {

                                indices_kept.push_back(i);
                                layer->AddFeature(m_FeatureList.at(i)->Copy());
                            }
                        }else
                        {
                            indices_kept.push_back(i);
                            layer->AddFeature(m_FeatureList.at(i)->Copy());
                        }
                    }
                }
                for(int i = 0; i < m_AttributeList.size(); i++)
                {
                    layer->AddAttributeIK(m_AttributeList.at(i),indices_kept);
                }
            }

        }else
        {

            for(int i = 0; i < m_FeatureList.size(); i++)
            {
                layer->AddFeature(m_FeatureList.at(i)->Copy());
            }
            for(int i = 0; i < m_AttributeList.size(); i++)
            {
                layer->AddAttribute(m_AttributeList.at(i));
            }
        }


        return layer;

    }


    inline void CopyFrom(const ShapeLayer *layer )
    {

        Destroy();

        m_Name = layer->m_Name;
        m_ShapeType = layer->m_ShapeType;

        xmin = layer->xmin;
        xmax = layer->xmax;
        ymin = layer->ymin;
        ymax = layer->ymax;
        zmin = layer->zmin;
        zmax = layer->zmax;

        for(int i = 0; i < layer->m_FeatureList.size(); i++)
        {
            AddFeature(layer->m_FeatureList.at(i)->Copy());
        }

        for(int i = 0; i < layer->m_AttributeList.size(); i++)
        {
            AddAttribute(layer->m_AttributeList.at(i));
        }

    }


    inline size_t GetAttributeCount(){
        return m_AttributeList.size();
    }

    inline BoundingBox GetBoundingBox()
    {
        return m_BoundingBox;
    }

    inline BoundingBox GetAndCalcBoundingBox()
    {
        BoundingBox b;
        if(m_FeatureList.size() > 0)
        {
            b = m_FeatureList.at(0)->GetBoundingBox();

            for(int i = 1; i < m_FeatureList.size(); i++)
            {
                BoundingBox b2 = m_FeatureList.at(i)->GetBoundingBox();
                if(!(b2.GetMaxX() == 0.0 && b2.GetMinX() == 0.0 && b2.GetMaxY() == 0.0 && b2.GetMinY() == 0.0))
                {
                    b.MergeWith(b2);
                }


            }
        }
        m_BoundingBox = b;

        return b;
    }

    //virtual
    inline int GetShapeCount()
    {
        int count = 0;
        for(int i =0; i < m_FeatureList.size(); i++)
        {
            count += m_FeatureList.at(i)->GetShapeCount();
        }
        return count;
    }
    inline int GetVertexCount(int pcount_circle = 50)
    {
        int count = 0;
        for(int i =0; i < m_FeatureList.size(); i++)
        {
            count += m_FeatureList.at(i)->GetVertexCount(pcount_circle);
        }
        return count;
    }
    inline void SetType(int x)
    {
        m_ShapeType = x;
    }
    inline int GetType()
    {
        return m_ShapeType;
    }
    inline std::string GetName()
    {
        return m_Name;
    }
    inline void SetName(std::string m)
    {
        m_Name = m;
    }
    inline int GetFeatureCount()
    {
        return m_FeatureList.size();
    }
    inline Feature * GetFeature(int i)
    {
        if(i > -1 && i < m_FeatureList.size())
        {
            return m_FeatureList[i];
        }else
        {
            return nullptr;
        }
    }
    inline int GetIndexOfFeature(Feature * f)
    {

        return IndexOf(m_FeatureList,f);
    }
    inline std::vector<std::string> GetAttributeValuesForFeature(int i)
    {
        std::vector<std::string> vals;
        if( i > -1 && i < m_FeatureList.size())
        {
            for(int j = 0; j < m_AttributeList.size(); j++)
            {
                vals.push_back(m_AttributeList.at(j)->GetValueAsString(i));
            }
        }else {

            for(int j = 0; j < m_AttributeList.size(); j++)
            {
                vals.push_back("");
            }
        }

        return vals;
    }

    inline void RemoveFeature(int i)
    {
        m_FeatureList.erase(m_FeatureList.begin() + i);
        for(int j = 0; j < m_AttributeList.size(); j++)
        {
            AttributeList *AL =m_AttributeList.at(j);
            int type = m_AttributeList.at(j)->m_type;
            if(type == ATTRIBUTE_TYPE_INT32)
            {
                    AL->m_ListInt32.erase(AL->m_ListInt32.begin() + i);
            }else if(type == ATTRIBUTE_TYPE_INT64)
            {
                    AL->m_ListInt64.erase(AL->m_ListInt64.begin() + i);
           }else if(type == ATTRIBUTE_TYPE_FLOAT64)
            {
                    AL->m_ListFloat64.erase(AL->m_ListFloat64.begin() + i);
           }else if(type == ATTRIBUTE_TYPE_BOOL)
            {
                    AL->m_ListBool.erase(AL->m_ListBool.begin() + i);
           }else if(type == ATTRIBUTE_TYPE_STRING)
            {
                    AL->m_ListString.erase(AL->m_ListString.begin() + i);
           }else
            {
                    AL->m_ListString.erase(AL->m_ListString.begin() + i);
            }
        }
        //GetAndCalcBoundingBox();
    }
    inline void RemoveFeature(Feature* f)
    {
        RemoveFeature(IndexOf(m_FeatureList,f));

        //GetAndCalcBoundingBox();
    }
    inline void ReplaceFeature(Feature* f,Feature* f2)
    {
        int i = IndexOf(m_FeatureList,f);
        if( i > -1)
        {
            m_FeatureList[i]=f2;
            GetBoundingBox();
        }
    }

    inline void ReplaceAttributes(int findex, std::vector<std::string> vals)
    {

    }
    inline int AddFeature(Feature* f)
    {
        m_FeatureList.push_back(f);

        for(int i = 0; i < m_AttributeList.size(); i++)
        {
            AttributeList *AL =m_AttributeList.at(i);
            int type = m_AttributeList.at(i)->m_type;
            if(type == ATTRIBUTE_TYPE_INT32)
            {
                    AL->m_ListInt32.push_back(0);
            }else if(type == ATTRIBUTE_TYPE_INT64)
            {
                    AL->m_ListInt64.push_back(0);
           }else if(type == ATTRIBUTE_TYPE_FLOAT64)
            {
                    AL->m_ListFloat64.push_back(0);
           }else if(type == ATTRIBUTE_TYPE_BOOL)
            {
                    AL->m_ListBool.push_back(0);
           }else if(type == ATTRIBUTE_TYPE_STRING)
            {
                    AL->m_ListString.push_back(std::string(" "));
           }else
            {
                    AL->m_ListString.push_back(std::string(" "));
            }
        }

        //set the type of this layer to the type of the latest added feature


        this->SetType(f->GetType());




        return m_FeatureList.size() -1;
    }

    inline int HasFeature(Feature * f)
    {
        int index =IndexOf(m_FeatureList,f);
        return index;
    }

    inline int AddAttribute(AttributeList * tocopy)
    {

        AttributeList * AL = new AttributeList();
        AL->m_ListBool = tocopy->m_ListBool;
        AL->m_ListInt32 = tocopy->m_ListInt32;
        AL->m_ListInt64 = tocopy->m_ListInt64;
        AL->m_ListFloat64 = tocopy->m_ListFloat64;
        AL->m_ListString = tocopy->m_ListString;
        AL->m_Name = tocopy->m_Name;
        AL->m_type = tocopy->m_type;

        m_AttributeList.push_back(AL);

        return m_AttributeList.size() -1;
    }

    inline int AddAttributeIK(AttributeList * tocopy, std::vector<int> ids)
    {

        AttributeList * AL = new AttributeList();
        for(int i = 0; i < ids.size(); i++)
        {
            int idn = ids[i];
            if(tocopy->m_ListBool.size() > idn)
            {
                AL->m_ListBool.push_back(tocopy->m_ListBool[ids[i]]);
            }
            if(tocopy->m_ListInt32.size() > idn)
            {
                AL->m_ListInt32.push_back(tocopy->m_ListInt32[ids[i]]);
            }
            if(tocopy->m_ListInt64.size() > idn)
            {
                AL->m_ListInt64.push_back(tocopy->m_ListInt64[ids[i]]);
            }
            if(tocopy->m_ListFloat64.size() > idn)
            {
                AL->m_ListFloat64.push_back(tocopy->m_ListFloat64[ids[i]]);
            }
            if(tocopy->m_ListString.size() > idn)
            {
                AL->m_ListString.push_back(tocopy->m_ListString[ids[i]]);
            }
            AL->m_Name =tocopy->m_Name;
            AL->m_type = tocopy->m_type;
        }

        m_AttributeList.push_back(AL);

        return m_AttributeList.size() -1;
    }

    inline int AddAttribute(std::string name, int type)
    {
        int count = m_FeatureList.size();

        AttributeList * AL = new AttributeList();
        AL->m_ListBool.clear();
        AL->m_ListInt32.clear();
        AL->m_ListInt64.clear();
        AL->m_ListFloat64.clear();
        AL->m_ListString.clear();
        AL->m_Name = name;
        AL->m_type = type;

        if(type == ATTRIBUTE_TYPE_INT32)
            {
                for(int i =0; i < count; i++)
                {
                    AL->m_ListInt32.push_back(0);
                }
                this->m_AttributeList.push_back(AL);
            }else
        if(type ==  ATTRIBUTE_TYPE_INT64)
            {
                for(int i =0; i < count; i++)
                {
                    AL->m_ListInt64.push_back(0);
                }
                this->m_AttributeList.push_back(AL);
            }else
        if(type == ATTRIBUTE_TYPE_FLOAT64)
            {
                for(int i =0; i < count; i++)
                {
                    AL->m_ListFloat64.push_back(0);
                }
                this->m_AttributeList.push_back(AL);
            }else
       if(type ==  ATTRIBUTE_TYPE_BOOL)
            {
                for(int i =0; i < count; i++)
                {
                    AL->m_ListBool.push_back(0);
                }
                this->m_AttributeList.push_back(AL);
            }else
       if(type == ATTRIBUTE_TYPE_STRING)
        {
            for(int i =0; i < count; i++)
            {
                AL->m_ListString.push_back(std::string(""));
            }
            this->m_AttributeList.push_back(AL);
        }else
        {
            //FH_DEBUG_MSG("Could not load attribute type for: " + name + " Loaded instead as string");
            AL->m_type = ATTRIBUTE_TYPE_STRING;
            for(int i =0; i < count; i++)
            {
                AL->m_ListString.push_back(std::string(""));
            }
            this->m_AttributeList.push_back(AL);
        }

        return m_AttributeList.size()-1;
    }

    inline void SetFeatureAttribute(int indexf,std::string name, int64_t attribute)
    {
        bool founda = 0;

        AttributeList * AL;
        for(int i = m_AttributeList.size()-1; i > -1; i--)
        {
            AL =m_AttributeList.at(i);
            if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
            {
                founda = true;
                break;
            }
        }

        if(!founda)
        {
            return;
        }

        int type = AL->m_type;

        if(type == ATTRIBUTE_TYPE_INT32)
            {
                if(AL->m_ListInt32.size() > indexf)
                {
                    AL->m_ListInt32[indexf]=attribute;
                }
            }
        else if(type == ATTRIBUTE_TYPE_INT64)
            {
                if(AL->m_ListInt64.size() > indexf)
                {
                    AL->m_ListInt64[indexf] = attribute;
                }
            }
       else if(type == ATTRIBUTE_TYPE_FLOAT64)
        {
                if(AL->m_ListFloat64.size() > indexf)
                {
                    AL->m_ListFloat64[indexf] = attribute;
                }
        }
       else if(type == ATTRIBUTE_TYPE_BOOL)
        {
                if(AL->m_ListBool.size() > indexf)
                {
                    AL->m_ListBool[indexf] = (bool)attribute == 0;
                }
        }
        else if(type == ATTRIBUTE_TYPE_STRING)
        {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf] = std::to_string(attribute);
                }
        }else if(type == ATTRIBUTE_TYPE_UNKNOWN)
        {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf] = std::to_string(attribute);
                }
        }

    }

    inline void SetFeatureAttribute(int indexf,int attribindex, int64_t attribute)
    {
        bool founda = 0;

        AttributeList * AL =m_AttributeList.at(attribindex);

        int type = AL->m_type;

        if(type == ATTRIBUTE_TYPE_INT32)
            {
                if(AL->m_ListInt32.size() > indexf)
                {
                    AL->m_ListInt32[indexf] = attribute;
                }
            }
        else if(type == ATTRIBUTE_TYPE_INT64)
            {
                if(AL->m_ListInt64.size() > indexf)
                {
                    AL->m_ListInt64[indexf] = attribute;
                }
            }
       else if(type == ATTRIBUTE_TYPE_FLOAT64)
        {
                if(AL->m_ListFloat64.size() > indexf)
                {
                    AL->m_ListFloat64[indexf] = attribute;
                }
        }
       else if(type == ATTRIBUTE_TYPE_BOOL)
        {
                if(AL->m_ListBool.size() > indexf)
                {
                    AL->m_ListBool[indexf] = (bool)attribute == 0;
                }
        }
        else if(type == ATTRIBUTE_TYPE_STRING)
        {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf] = std::to_string(attribute);
                }
        }else if(type == ATTRIBUTE_TYPE_UNKNOWN)
        {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf] = std::to_string(attribute);
                }
        }

    }
    inline void SetFeatureAttribute(Feature*f,std::string name, int64_t attribute)
    {
        //get index of f
        //because of regular usage, it is faster to start at the end

        bool found = 0;

        int indexf;
        for(int i = m_FeatureList.size()-1; i > -1; i--)
        {
            if(f == m_FeatureList.at(i))
            {
                indexf = i;
                found = true;
                break;
            }
        }

        if(!found)
        {
            return;
        }
        SetFeatureAttribute(indexf,name,attribute);

    }

    inline void SetFeatureAttribute(int indexf,std::string name, double attribute)
    {
        bool founda = 0;

        AttributeList * AL;
        for(int i = m_AttributeList.size()-1; i > -1; i--)
        {
            AL =m_AttributeList.at(i);
            if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
            {
                founda = true;
                break;
            }
        }

        if(!founda)
        {
            return;
        }

        int type = AL->m_type;
        if(type == ATTRIBUTE_TYPE_INT32)
        {
                if(AL->m_ListInt32.size() > indexf)
                {
                    AL->m_ListInt32[indexf] = attribute;
                }
        }else if(type == ATTRIBUTE_TYPE_INT64)
        {
                if(AL->m_ListInt64.size() > indexf)
                {
                    AL->m_ListInt64[indexf] = attribute;
                }
        }else if(type == ATTRIBUTE_TYPE_FLOAT64)
        {
                if(AL->m_ListFloat64.size() > indexf)
                {
                    AL->m_ListFloat64[indexf] = attribute;
                }
        }else if(type == ATTRIBUTE_TYPE_BOOL)
        {
                if(AL->m_ListBool.size() > indexf)
                {
                    AL->m_ListBool[indexf] = (bool)attribute == 0;
                }
        }else if(type ==  ATTRIBUTE_TYPE_STRING)
        {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf] = to_string_with_precision(attribute,15);
                }
        }else if(type ==  ATTRIBUTE_TYPE_UNKNOWN)
        {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf] = to_string_with_precision(attribute,15);
                }
        }
    }


    inline void SetFeatureAttribute(int indexf,int attribindex, double attribute)
    {
        bool founda = 0;

        AttributeList * AL =m_AttributeList.at(attribindex);

        int type = AL->m_type;


        if(type == ATTRIBUTE_TYPE_INT32)
        {
            if(AL->m_ListInt32.size() > indexf)
            {
                AL->m_ListInt32[indexf] = attribute;
            }
        }else if(type == ATTRIBUTE_TYPE_INT64)
        {
            if(AL->m_ListInt64.size() > indexf)
            {
                AL->m_ListInt64[indexf] = attribute;
            }
        }else if(type == ATTRIBUTE_TYPE_FLOAT64)
        {
            if(AL->m_ListFloat64.size() > indexf)
            {
                AL->m_ListFloat64[indexf] = attribute;
            }
        }else if(type == ATTRIBUTE_TYPE_BOOL)
        {
            if(AL->m_ListBool.size() > indexf)
            {
                AL->m_ListBool[indexf] = (bool)attribute == 0;
            }
        }else if(type ==  ATTRIBUTE_TYPE_STRING)
        {
            if(AL->m_ListString.size() > indexf)
            {
                AL->m_ListString[indexf] = to_string_with_precision(attribute,15);
            }
        }else if(type ==  ATTRIBUTE_TYPE_UNKNOWN)
        {
            if(AL->m_ListString.size() > indexf)
            {
                AL->m_ListString[indexf] = to_string_with_precision(attribute,15);
            }
        }
    }

    inline void SetFeatureAttribute(Feature*f,std::string name, double attribute)
    {
        //get index of f
        //because of regular usage, it is faster to start at the end

        bool found = 0;

        int indexf;
        for(int i = m_FeatureList.size()-1; i > -1; i--)
        {
            if(f == m_FeatureList.at(i))
            {
                indexf = i;
                found = true;
                break;
            }
        }

        if(!found)
        {
            return;
        }

        SetFeatureAttribute(indexf,name,attribute);


    }

    inline void SetFeatureAttribute(int indexf,std::string name, std::string attribute)
    {
        bool founda = 0;

        AttributeList * AL;
        for(int i = m_AttributeList.size()-1; i > -1; i--)
        {
            AL =m_AttributeList.at(i);
            if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
            {
                founda = true;
                break;
            }
        }

        if(!founda)
        {
            return;
        }

        int type = AL->m_type;

            if(type == ATTRIBUTE_TYPE_INT32)
            {
                if(AL->m_ListInt32.size() > indexf)
                {
                    AL->m_ListInt32[indexf]=StringToInt(attribute);
                }
            }
            else if(type == ATTRIBUTE_TYPE_INT64)
            {
                if(AL->m_ListInt64.size() > indexf)
                {
                    AL->m_ListInt64[indexf]=StringToInt(attribute);
                }
            }
             else if(type ==  ATTRIBUTE_TYPE_FLOAT64)
            {
                if(AL->m_ListFloat64.size() > indexf)
                {
                    AL->m_ListFloat64[indexf]=StringToDouble(attribute);
                }
            }
             else if(type == ATTRIBUTE_TYPE_BOOL)
            {
                if(AL->m_ListBool.size() > indexf)
                {
                    AL->m_ListBool[indexf]=StringToInt(attribute)==1;
                }
            }
             else if(type ==  ATTRIBUTE_TYPE_STRING)
            {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf]=attribute;
                }
            }else if(type == ATTRIBUTE_TYPE_UNKNOWN)
            {
                if(AL->m_ListString.size() > indexf)
                {
                    AL->m_ListString[indexf]=attribute;
                }
            }
    }

    inline void SetFeatureAttribute(int indexf, int attribindex, std::string attribute)
    {
        if (attribindex < 0 || attribindex >= m_AttributeList.size()) return;
        AttributeList * AL = m_AttributeList.at(attribindex);
        int type = AL->m_type;
        if(type == ATTRIBUTE_TYPE_INT32)
        {
            if(AL->m_ListInt32.size() > indexf) AL->m_ListInt32[indexf] = StringToInt(attribute);
        }
        else if(type == ATTRIBUTE_TYPE_INT64)
        {
            if(AL->m_ListInt64.size() > indexf) AL->m_ListInt64[indexf] = StringToInt(attribute);
        }
        else if(type == ATTRIBUTE_TYPE_FLOAT64)
        {
            if(AL->m_ListFloat64.size() > indexf) AL->m_ListFloat64[indexf] = StringToDouble(attribute);
        }
        else if(type == ATTRIBUTE_TYPE_BOOL)
        {
            if(AL->m_ListBool.size() > indexf) AL->m_ListBool[indexf] = (StringToInt(attribute) == 1);
        }
        else if(type == ATTRIBUTE_TYPE_STRING || type == ATTRIBUTE_TYPE_UNKNOWN)
        {
            if(AL->m_ListString.size() > indexf) AL->m_ListString[indexf] = attribute;
        }
    }

    inline void CopyFeatureAttributesFrom(int from, int to)
    {
        int indexf = to;
        AttributeList * AL;
        for(int i = m_AttributeList.size()-1; i > -1; i--)
        {
            AL =m_AttributeList.at(i);
            int type = AL->m_type;

                if(type == ATTRIBUTE_TYPE_INT32)
                {
                    if(AL->m_ListInt32.size() > indexf && AL->m_ListInt32.size() >from)
                    {
                        AL->m_ListInt32[indexf] = AL->m_ListInt32.at(from);
                    }
                }
                else if(type == ATTRIBUTE_TYPE_INT64)
                {
                    if(AL->m_ListInt64.size() > indexf && AL->m_ListInt64.size() > from)
                    {
                        AL->m_ListInt64[indexf] = AL->m_ListInt64.at(from);
                    }
                }
                 else if(type ==  ATTRIBUTE_TYPE_FLOAT64)
                {
                    if(AL->m_ListFloat64.size() > indexf && AL->m_ListFloat64.size() > from)
                    {
                        AL->m_ListFloat64[indexf] = AL->m_ListFloat64.at(from);
                    }
                }
                 else if(type == ATTRIBUTE_TYPE_BOOL)
                {
                    if(AL->m_ListBool.size() > indexf && AL->m_ListBool.size() > from)
                    {
                        AL->m_ListBool[indexf] = AL->m_ListBool.at(from);
                    }
                }
                 else if(type ==  ATTRIBUTE_TYPE_STRING)
                {
                    if(AL->m_ListString.size() > indexf && AL->m_ListString.size() > from)
                    {
                        AL->m_ListString[indexf] = AL->m_ListString.at(from);
                    }
                }else if(type == ATTRIBUTE_TYPE_UNKNOWN)
                {
                    if(AL->m_ListString.size() > indexf && AL->m_ListString.size() > from)
                    {
                        AL->m_ListString[indexf] = AL->m_ListString.at(from);
                    }
                }
        }


    }

    inline void RemoveAttribute(int i) {

        if (m_AttributeList.size() > i)
        {
            m_AttributeList.erase(m_AttributeList.begin()+i);
        }
    }

    inline void SetFeatureAttribute(Feature*f,std::string name, std::string attribute)
    {
        //get index of f
        //because of regular usage, it is faster to start at the end

        bool found = 0;

        int indexf;
        for(int i = m_FeatureList.size()-1; i > -1; i--)
        {
            if(f == m_FeatureList.at(i))
            {
                indexf = i;
                found = true;
                break;
            }
        }

        if(!found)
        {
            return;
        }
        SetFeatureAttribute(indexf,name,attribute);

    }

    //attributes are done by this parent class
    inline int GetNumberOfAttributes()
    {
        return m_AttributeList.size();
    }
    inline std::string GetAttributeName(int i)
    {
        return m_AttributeList.at(i)->m_Name;
    }

    inline int GetAttributeType(int i)
    {
        return m_AttributeList.at(i)->m_type;
    }

    inline std::string GetAttributeValue(int i,int j)
    {
        if(i > -1 && j > -1 && i < m_AttributeList.size() && j < m_FeatureList.size())
        {
            return m_AttributeList.at(i)->GetValueAsString(j);
        }else {
            return "";
        }
    }

    inline std::string GetAttributeValue(int i,Feature * f)
    {
        int index = IndexOf(m_FeatureList,f);

        if(index > -1)
        {
            return GetAttributeValue(i,index);
        }
        return "";
    }

    inline AttributeList * GetAttributeList(int i)
    {
        return m_AttributeList.at(i);
    }

    inline int GetAttributeListIndex(std::string name)
    {
        AttributeList * AL;
        for(int i = m_AttributeList.size()-1; i > -1; i--)
        {
            AL =m_AttributeList.at(i);
            if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
            {
                return i;
            }
        }

        return -1;
    }




    LSMVector2 GetClosestEdgeLocation(LSMVector2 pos,Feature **f_ret,LSMShape ** s_ret = nullptr)
    {
        LSMVector2 closest = LSMVector2(1e31,1e31);
        float mindist = 1e31;
        if(s_ret != nullptr)
        {
            *s_ret = nullptr;
        }if(f_ret != nullptr)
        {
            *f_ret = nullptr;
        }


        for(int j = 0; j < m_FeatureList.size(); j++)
        {
            LSMShape ** s_retj = new (LSMShape *)();
            LSMVector2 p = m_FeatureList.at(j)->GetClosestEdgeLocation(pos,s_retj);
            float distance = LSMVector2(pos - p).length();
            if(std::isfinite(distance))
            {
                if(j == 0)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr &&  s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr)
                    {
                        *f_ret = m_FeatureList.at(j);
                    }
                }else if(distance < mindist)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr &&  s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr)
                    {
                        *f_ret = m_FeatureList.at(j);
                    }
                }
            }
            delete s_retj;
        }

        return closest;
    }

    LSMVector2 GetClosestVertex(LSMVector2 pos,Feature **f_ret,LSMShape ** s_ret = nullptr)
    {
        LSMVector2 closest = LSMVector2(1e31,1e31);
        float mindist = 1e31;
        if(s_ret != nullptr)
        {
            *s_ret = nullptr;
        }if(f_ret != nullptr)
        {
            *f_ret = nullptr;
        }


        for(int j = 0; j < m_FeatureList.size(); j++)
        {

            LSMShape ** s_retj = new (LSMShape *)();
            LSMVector2 p = m_FeatureList.at(j)->GetClosestVertex(pos,s_retj);
            float distance = LSMVector2(pos - p).length();
            if(std::isfinite(distance))
            {
                if(j == 0)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr &&  s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr)
                    {
                        *f_ret = m_FeatureList.at(j);
                    }
                }else if(distance < mindist)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr &&  s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr)
                    {
                        *f_ret = m_FeatureList.at(j);
                    }
                }
            }
            delete s_retj;
        }

        return closest;
    }
    inline void Destroy()
    {
        //create attribute fields
        for(int i = 0; i < m_AttributeList.size(); i++)
        {
            AttributeList * al = m_AttributeList.at(i);
            if(al != nullptr)
            {
                delete al;
            }
        }
        m_AttributeList.clear();

        for(int i =0; i < m_FeatureList.size(); i++)
        {
            Feature* f = m_FeatureList.at(i);
            if(f!= nullptr)
            {
                f->Destroy();
                delete f;
            }
        }
        m_FeatureList.clear();

    }

    inline std::vector<Feature *> GetFeaturesAt(LSMVector2 pos, double tolerence)
    {
        std::vector<Feature *> result;

        for(int i = 0; i < m_FeatureList.size(); i++)
        {
            Feature *f = m_FeatureList.at(i);

            if(f->GetBoundingBox().Contains(pos.x,pos.y,tolerence))
            {
                if(f->Contains(pos, tolerence))
                {
                    result.push_back(f);
                }
            }

        }

        return result;

    }

    inline void Flatten()
    {

        for(int i =0; i < GetFeatureCount(); i++)
        {

            Feature *f = GetFeature(i);

            for(int j = f->GetShapeCount()-1; j >0; j--)
            {
                LSMShape * s = f->GetShape(j);
                f->RemoveShape(s);
                Feature* fnew = new Feature();
                fnew->AddShape(s);
                int index = this->AddFeature(fnew);
                this->CopyFeatureAttributesFrom(i, index);
            }
        }


    }

    inline int GetAttributeIndex(std::string attb_name)
    {
        int index = -1;

        if(attb_name.size() == 0)
        {
            return index;
        }
        int h = GetNumberOfAttributes();
        for(int i = 0; i < h; i++)
        {
            if(GetAttributeList(i)->m_Name.compare(attb_name)==0)
            {
                index = i;
                break;
            }
        }

        return index;
    }


    inline LSMInterval GetAttributeInterval(std::string attb_name)
    {
        int index = GetAttributeIndex(attb_name);

        if(index < 0)
        {
            return LSMInterval(0.0,0.0);
        }
        AttributeList * l = GetAttributeList(index);
        return l->GetValueInterval();

    }


    inline GLGeometryList * GetGLGeometryList()
    {
        struct GLGeometryList * gl_list = new GLGeometryList();
        //we will fil this struct with the geometry used by the display code for drawing with opengl
        //this means creating triangulations of points with a radius and polygons
        //borders of points and polygons and lines are given as line geometry

        for(int i =0; i < GetFeatureCount(); i++)
        {
            Feature *f = GetFeature(i);
            f->AddToGlGeometryList(gl_list,i);
        }

        return gl_list;
    }

    inline void SetGeometryLayerAttributes(GLGeometryList * geom, std::string attb_name_pf,std::string attb_name_pl,std::string attb_name_ll,std::string attb_name_pof,std::string attb_name_pol)
    {
        //find attribute


        int index_pf = GetAttributeIndex(attb_name_pf);
        int index_pl = GetAttributeIndex(attb_name_pl);
        int index_ll = GetAttributeIndex(attb_name_ll);
        int index_pof = GetAttributeIndex(attb_name_pof);
        int index_pol = GetAttributeIndex(attb_name_pol);



        if(index_pf > -1)
        {
            for(int i = 0; i <geom->Vertex_Point_attr.size(); i++)
            {
                int findex = geom->Vertex_Point_index.at(i);
                std::string val =GetAttributeValue(index_pf,findex);
                double vald = std::stod(val);
                geom->Vertex_Point_attr[i] = vald;
            }
        }

        for(int i = 0; i <geom->Polygon_Lines_attr.size(); i++)
        {
            int findex = geom->Polygon_Lines_index.at(i);
            std::string val =GetAttributeValue(index_pol,findex);
            double vald = std::stod(val);
            geom->Polygon_Lines_attr[i] = vald;
        }

        for(int i = 0; i <geom->Polygon_Triangles_attr.size(); i++)
        {
            int findex = geom->Polygon_Triangles_index.at(i);
            std::string val =GetAttributeValue(index_pof,findex);
            double vald = std::stod(val);
            geom->Polygon_Triangles_attr[i] = vald;
        }

        for(int i = 0; i <geom->Line_Lines_attr.size(); i++)
        {
            int findex = geom->Line_Lines_index.at(i);
            std::string val =GetAttributeValue(index_ll,findex);
            double vald = std::stod(val);
            geom->Line_Lines_attr[i] = vald;
        }

        for(int i = 0; i <geom->Point_Lines_attr.size(); i++)
        {
            int findex = geom->Point_Lines_index.at(i);
            std::string val =GetAttributeValue(index_pl,findex);
            double vald = std::stod(val);
            geom->Point_Lines_attr[i] = vald;
        }

        for(int i = 0; i <geom->Point_Triangles_attr.size(); i++)
        {
            int findex = geom->Point_Triangles_index.at(i);
            std::string val =GetAttributeValue(index_pf,findex);
            double vald = std::stod(val);
            geom->Point_Triangles_attr[i] = vald;
        }


    }

    inline bool Overlaps(std::vector<double> & x,std::vector<double> & y)
    {

        for(int i = 0; i < m_FeatureList.size(); i++)
        {
            if(m_FeatureList.at(i)->Overlaps(x,y))
            {
                return true;
            }
        }

        return false;
    }

    inline std::vector<Feature*> GetOverlappingFeatures(std::vector<double> & x,std::vector<double> & y)
    {
        std::vector<Feature*> l;
        for(int i = 0; i < m_FeatureList.size(); i++)
        {
            if(m_FeatureList.at(i)->Overlaps(x,y))
            {

             l.push_back(m_FeatureList.at(i));
            }

        }
        return l;
    }

    inline std::vector<std::pair<LSMShape*,Feature*>> GetOverlappingShapes(std::vector<double> & x,std::vector<double> & y)
    {
        std::vector<std::pair<LSMShape*,Feature*>> l;
        for(int i = 0; i < m_FeatureList.size(); i++)
        {
            std::vector<std::pair<LSMShape*,Feature*>> l2 = m_FeatureList.at(i)->GetOverlappingShapes(x,y);
            for(int j = 0; j < l2.size(); j++)
            {
                l.push_back(l2[j]);
            }

        }
        return l;
    }
    inline std::vector<std::tuple<double*,double*,LSMShape*,Feature*>> GetOverlappingVertices(std::vector<double> & x,std::vector<double> & y)
    {
        std::vector<std::tuple<double*,double*,LSMShape*,Feature*>> l;
        for(int i = 0; i < m_FeatureList.size(); i++)
        {
            std::vector<std::tuple<double*,double*,LSMShape*,Feature*>> l2 = m_FeatureList.at(i)->GetOverlappingVertices(x,y);
            for(int j = 0; j < l2.size(); j++)
            {
                l.push_back(l2[j]);
            }

        }
        return l;
    }





    //Angelscript related functions
    public:

        int            AS_refcount          = 1;
        void           AS_AddRef            ();
        void           AS_ReleaseRef        ();
        ShapeLayer* AS_Assign            (ShapeLayer*);


        //feature stuff

        Feature * AS_GetFeature(int index);
        int AS_GetFeatureCount();
        int AS_GetShapeCount();
        int AS_GetAtrributeCount();

        void AS_AddFeature(Feature *f);
        void AS_RemoveFeature(int);
        std::string AS_GetAttributeName(int i);
        bool AS_IsAttributeNumber(int i);
        bool AS_IsAttributeText(int i);
        void AS_SetAttributeAsNumber(int i);
        void AS_SetAttributeAsText(int i);

        void AS_SetFeatureAttribute(int i,std::string name, std::string val);
        void AS_SetFeatureAttribute(int i,std::string name, double val);
        void AS_AddAttributeNumber(std::string name, double default_val);
        void AS_AddAttributeString(std::string name, std::string default_val);

        LSMVector2 AS_GetCentroid();
        bool AS_Contains(LSMVector2 v);
        double AS_GetLength();
        double AS_GetArea();
        void AS_Move(LSMVector2 m);
        LSMVector2 AS_GetClosestVertex(LSMVector2 v);
        LSMVector2 AS_GetClosestEdgePoint(LSMVector2 v);
        BoundingBox AS_GetBoundingBox();
        std::string AS_GetAttributeValueAt( std::string name, LSMVector2 v);


};

inline std::string ShapeLayer::AS_GetAttributeValueAt(std::string name, LSMVector2 v)
{
    int  j = GetAttributeIndex(name);

    if(j < 0)
    {
        //FH_WARNING_MSG("Attribute not found");
        return "";
    }

    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        if(m_FeatureList.at(i)->Contains(v,0.0))
        {

            return GetAttributeValue(j,i);
        }
    }
    return "";
}

inline LSMVector2 ShapeLayer::AS_GetClosestEdgePoint(LSMVector2 v)
{
    Feature ** f_retj = new (Feature *)();
    LSMShape ** s_retj  = new (LSMShape *)();

    LSMVector2 closest =  GetClosestEdgeLocation(v,f_retj,s_retj);
    delete f_retj;
    delete s_retj;
    return closest;
}

inline LSMVector2 ShapeLayer::AS_GetClosestVertex(LSMVector2 v)
{
    Feature ** f_retj = new (Feature *)();
    LSMShape ** s_retj  = new (LSMShape *)();

    LSMVector2 closest =  GetClosestVertex(v,f_retj,s_retj);
    delete f_retj;
    delete s_retj;
    return closest;
}
inline BoundingBox ShapeLayer::AS_GetBoundingBox()
{
    return this->GetBoundingBox();
}
inline void ShapeLayer::AS_Move(LSMVector2 m)
{
    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        m_FeatureList.at(i)->Move(m);
    }
}

inline double ShapeLayer::AS_GetArea()
{
    double area_t = 0.0;
    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        area_t += m_FeatureList.at(i)->Area();
    }
    return area_t;
}

inline double ShapeLayer::AS_GetLength()
{
    double area_t = 0.0;
    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        area_t += m_FeatureList.at(i)->Length();
    }
    return area_t;
}

inline int ShapeLayer::AS_GetAtrributeCount()
{
    return m_AttributeList.size();

}
inline bool ShapeLayer::AS_Contains(LSMVector2 pos)
{
    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        if(m_FeatureList.at(i)->Contains(pos,0.0))
        {
            return true;
        }
    }
    return false;
}

inline LSMVector2 ShapeLayer::AS_GetCentroid()
{
    double area_t = 0.0;
    LSMVector2 c_t = LSMVector2(0.0,0.0);
    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        LSMVector2 c = m_FeatureList.at(i)->GetCentroid();
        double area = m_FeatureList.at(i)->Area();
        c_t = c_t + c* area;
        area_t += area;
    }

    if(area_t > 0.0)
    {
        c_t = c_t/area_t;
    }
    return c_t;
}

inline void ShapeLayer::AS_SetFeatureAttribute(int i,std::string name, std::string val)
{
    bool founda = false;
    AttributeList * AL;
    for(int i = m_AttributeList.size()-1; i > -1; i--)
    {
        AL =m_AttributeList.at(i);
        if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
        {
            founda = true;
            break;
        }
    }

    if(!founda)
    {
        //FH_WARNING_MSG("Can not alter attribute, name not found");
    }

    if(i > -1 && i < m_FeatureList.size())
    {
        this->SetFeatureAttribute(i,name,val);
    }else {
        //FH_WARNING_MSG("Can not alter attribute, index out of bounds");
    }
}
inline void ShapeLayer::AS_SetFeatureAttribute(int i,std::string name, double val)
{
    bool founda = false;
    AttributeList * AL;
    for(int i = m_AttributeList.size()-1; i > -1; i--)
    {
        AL =m_AttributeList.at(i);
        if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
        {
            founda = true;
            break;
        }
    }

    if(!founda)
    {
        //FH_WARNING_MSG("Can not alter attribute, name not found");
    }

    if(i > -1 && i < m_FeatureList.size())
    {
        this->SetFeatureAttribute(i,name,val);
    }else {
        //FH_WARNING_MSG("Can not alter attribute, index out of bounds");
    }
}
inline void ShapeLayer::AS_AddAttributeNumber(std::string name, double default_val)
{
    bool founda = false;
    AttributeList * AL;
    for(int i = m_AttributeList.size()-1; i > -1; i--)
    {
        AL =m_AttributeList.at(i);
        if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
        {
            founda = true;
            break;
        }
    }

    if(founda)
    {
        //FH_WARNING_MSG("Can not add attribute, name already found");
    }


    this->AddAttribute(name,ATTRIBUTE_TYPE_FLOAT64);

    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        SetFeatureAttribute(i,name,default_val);
    }
}
inline void ShapeLayer::AS_AddAttributeString(std::string name, std::string default_val)
{
    bool founda = false;
    AttributeList * AL;
    for(int i = m_AttributeList.size()-1; i > -1; i--)
    {
        AL =m_AttributeList.at(i);
        if(name.compare(m_AttributeList.at(i)->m_Name) == 0)
        {
            founda = true;
            break;
        }
    }

    if(founda)
    {
        //FH_WARNING_MSG("Can not add attribute, name already found");
    }

    this->AddAttribute(name,ATTRIBUTE_TYPE_STRING);
    for(int i = 0; i < m_FeatureList.size(); i++)
    {
        SetFeatureAttribute(i,name,default_val);
    }
}


inline void ShapeLayer::AS_SetAttributeAsText(int i)
{
    if(i > -1 && i < m_AttributeList.size())
    {
        if(!m_AttributeList.at(i)->isNumberType())
        {
            AttributeList * l = m_AttributeList.at(i);
            std::vector<std::string> vals;
            for(int k = 0; k < m_FeatureList.size(); k++)
            {
                vals.push_back(l->GetValueAsString(k));
            }

            l->Clear();
            l->m_type = ATTRIBUTE_TYPE_STRING;
            for(int k = 0; k < m_FeatureList.size(); k++)
            {
                l->m_ListString.push_back(vals.at(k));
            }
        }
    }else {
        //FH_WARNING_MSG("Can not get attribute table from shape layer, index out of bounds");
    }
    return;

}


inline void ShapeLayer::AS_SetAttributeAsNumber(int i)
{
    if(i > -1 && i < m_AttributeList.size())
    {
        if(!m_AttributeList.at(i)->isNumberType())
        {
            AttributeList * l = m_AttributeList.at(i);
            std::vector<std::string> vals;
            for(int k = 0; k < m_FeatureList.size(); k++)
            {
                vals.push_back(l->GetValueAsString(k));
            }

            l->Clear();
            l->m_type = ATTRIBUTE_TYPE_FLOAT64;
            for(int k = 0; k < m_FeatureList.size(); k++)
            {
                l->m_ListFloat64.push_back(StringToDouble(vals.at(k)));
            }
        }
    }else {
        //FH_WARNING_MSG("Can not get attribute table from shape layer, index out of bounds");
    }
    return;

}

inline bool ShapeLayer::AS_IsAttributeText(int i)
{
    if(i > -1 && i < m_AttributeList.size())
    {
        return !m_AttributeList.at(i)->isNumberType();

    }else {
        ///FH_WARNING_MSG("Can not get attribute table from shape layer, index out of bounds");
    }
    return false;
}


inline bool ShapeLayer::AS_IsAttributeNumber(int i)
{
    if(i > -1 && i < m_AttributeList.size())
    {
        return m_AttributeList.at(i)->isNumberType();

    }else {
        //FH_WARNING_MSG("Can not get attribute table from shape layer, index out of bounds");
    }
    return false;
}


inline std::string ShapeLayer::AS_GetAttributeName(int i)
{
    if(i > -1 && i < m_AttributeList.size())
    {
        return m_AttributeList.at(i)->m_Name;

    }else {
        //FH_WARNING_MSG("Can not get attribute table from shape layer, index out of bounds");
    }
    return "";
}

inline void ShapeLayer::AS_AddFeature(Feature * f)
{
    AddFeature(f);
}
inline void ShapeLayer::AS_RemoveFeature(int i)
{
    if(i > -1 && i < m_FeatureList.size())
    {
        RemoveFeature(i);
    }else {
        //FH_WARNING_MSG("Can not remove object from shape layer, index out of bounds");
    }


}


inline Feature * ShapeLayer::AS_GetFeature(int index)
{
    if(index < 0 || index >= m_FeatureList.size())
    {
        //FH_ERROR_MSG("ShapeLayer::GetFeature(int) out of bounds, index does not represent a valid layer");
        throw 1;
    }
    return m_FeatureList.at(index);
}
inline int ShapeLayer::AS_GetFeatureCount()
{

    return m_FeatureList.size();

}
inline int ShapeLayer::AS_GetShapeCount()
{
    return GetShapeCount();
}

//Angelscript related functionality

inline void ShapeLayer::AS_AddRef()
{
    AS_refcount = AS_refcount + 1;

}

inline void ShapeLayer::AS_ReleaseRef()
{
    AS_refcount = AS_refcount - 1;
    if(AS_refcount == 0)
    {
        Destroy();
        delete this;
    }

}

inline ShapeLayer* ShapeLayer::AS_Assign(ShapeLayer* sh)
{
    this->CopyFrom(sh);

    return this;
}

inline ShapeLayer* AS_ShapeLayerFactory()
{
    return new ShapeLayer();

}

// the progress of reading the features of a layer on this thread (0 to 1), for the bar of the interface while a file is
// opened in the background (nullptr: none)
inline thread_local std::function<void(double)> * g_ff_vector_read_progress = nullptr;

// OGR field and layer definitions are sealed since GDAL 3.9 (they can only be changed after Unseal); before 3.9
// there is no sealing, and nothing to do
inline void FHUnsealOGR(OGRFeatureDefn * d)
{
#if GDAL_VERSION_NUM >= GDAL_COMPUTE_VERSION(3,9,0)
    d->Unseal(true);
#else
    (void)(d);
#endif
}
inline void FHUnsealOGR(OGRFieldDefn * f)
{
#if GDAL_VERSION_NUM >= GDAL_COMPUTE_VERSION(3,9,0)
    f->Unseal();
#else
    (void)(f);
#endif
}

inline ShapeLayer* FromGDALLayer(OGRLayer * d)
{
    ShapeLayer * l = new ShapeLayer();
    const char * name = d->GetName();l->SetName(d->GetName());
    if(name != NULL)
    {
        l->SetName(name);
    }

    OGRwkbGeometryType layertype = wkbFlatten(d->GetGeomType());

    FF::cout << "Layertype " <<  layertype << std::endl;

    if(layertype == wkbUnknown)
    {
        l->SetType(FH_SHAPE_UNKNOWN);
    }else if(layertype == wkbPoint)
    {
        l->SetType(FH_SHAPE_POINT);
    }else if(layertype == wkbLineString)
    {
        l->SetType(FH_SHAPE_LINE);
    }else if(layertype == wkbPolygon)
    {
        l->SetType(FH_SHAPE_POLYGON);
    }else if(layertype == wkbMultiPoint)
    {
        l->SetType(FH_SHAPE_MULTIPOINT);
    }else if(layertype == wkbMultiLineString)
    {
        l->SetType(FH_SHAPE_MULTILINE);
    }else if(layertype == wkbMultiPolygon)
    {
        l->SetType(FH_SHAPE_MULTIPOLYGON);
    }else {
        FFLastError() = ("Unsupported layer type (shape not implemented, can not be loaded)");
        return l;
    }

    OGREnvelope Envelope;
    int error = d->GetExtent(&Envelope,true);

    OGRFeatureDefn *poFDefn = d->GetLayerDefn();
    FHUnsealOGR(poFDefn);

    FF::cout << "field count " << poFDefn->GetFieldCount() << std::endl;

    //get attribute names and types
    for( int iField = 0; iField < poFDefn->GetFieldCount(); iField++ )
    {
        OGRFieldDefn *poFieldDefn = poFDefn->GetFieldDefn( iField );
        FHUnsealOGR(poFieldDefn);

        if(!(std::string(poFieldDefn->GetNameRef()).rfind("OBJECTID",0) == 0))
        {
            switch( poFieldDefn->GetType() )
            {
                case OFTInteger:
                    l->AddAttribute(poFieldDefn->GetNameRef(),ATTRIBUTE_TYPE_INT32);
                    break;
                case OFTInteger64:
                    l->AddAttribute(poFieldDefn->GetNameRef(),ATTRIBUTE_TYPE_INT64);
                    break;
                case OFTReal:
                    l->AddAttribute(poFieldDefn->GetNameRef(),ATTRIBUTE_TYPE_FLOAT64);
                    break;
                case OFTString:
                    l->AddAttribute(poFieldDefn->GetNameRef(),ATTRIBUTE_TYPE_STRING);
                    break;
                default:
                    l->AddAttribute(poFieldDefn->GetNameRef(),ATTRIBUTE_TYPE_UNKNOWN);
                    break;
            }
        }
    }

    int count = d->GetFeatureCount(true);

    FF::cout << "feature count " << count << std::endl;
    d->ResetReading();
    OGRFeature *poFeature;
    for(int j = 0; j < count; j++)
    {
        if(g_ff_vector_read_progress != nullptr && (j & 1023) == 0)
        {
            (*g_ff_vector_read_progress)((double)(j) / (double)(std::max(1,count)));
        }
        poFeature = d->GetNextFeature();

        if(poFeature == nullptr)
        {
            continue;
        }

        Feature *f = FromGDALFeature(poFeature);
        int indexf = l->AddFeature(f);

        //for each feature we must also get the attributes
        for( int iField = 0; iField < poFDefn->GetFieldCount(); iField++ )
        {
            OGRFieldDefn *poFieldDefn = poFDefn->GetFieldDefn( iField );

            if(!(std::string(poFieldDefn->GetNameRef()).rfind("OBJECTID",0)==0))
            {
                switch( poFieldDefn->GetType() )
                {
                    case OFTInteger:
                        l->SetFeatureAttribute(indexf, poFieldDefn->GetNameRef(), (int64_t) poFeature->GetFieldAsInteger( iField ) );
                        break;
                    case OFTInteger64:
                        l->SetFeatureAttribute(indexf, poFieldDefn->GetNameRef(), (int64_t) poFeature->GetFieldAsInteger64( iField ) );
                        break;
                    case OFTReal:
                        l->SetFeatureAttribute(indexf, poFieldDefn->GetNameRef(), (double) poFeature->GetFieldAsDouble(iField) );
                        break;
                    case OFTString:
                        l->SetFeatureAttribute(indexf, poFieldDefn->GetNameRef(), std::string(poFeature->GetFieldAsString(iField)) );
                        break;
                    default:
                        l->SetFeatureAttribute(indexf, poFieldDefn->GetNameRef(), std::string(poFeature->GetFieldAsString(iField) ));
                        break;
                }
            }
        }
        // the feature of GDAL is ours: it was left behind for every feature read
        OGRFeature::DestroyFeature(poFeature);
    }

    return l;
}

inline OGRLayer * ToGDALLayer(GDALDataset * to, ShapeLayer* layer, GeoProjection p)
{
    //wkbUnknown = 0          /** unknown non-standard */
    //wkbPoint = 1,           /**< 0-dimensional geometric object, standard WKB */
    //wkbLineString = 2,      /**< 1-dimensional geometric object with linear
    //                         *   interpolation between Points, standard WKB */
    //wkbPolygon = 3,         /**< planar 2-dimensional geometric object defined
    //                         *   by 1 exterior boundary and 0 or more interior
    //                         *   boundaries, standard WKB */
    //wkbMultiPoint = 4,      /**< GeometryCollection of Points, standard WKB */
    //wkbMultiLineString = 5, /**< GeometryCollection of LineStrings, standard WKB */
    //wkbMultiPolygon = 6,    /**< GeometryCollection of Polygons, standard WKB */

    int layertype = layer->GetType();
    OGRwkbGeometryType ogrtype;

    if(layertype == FH_SHAPE_UNKNOWN)
    {
        ogrtype = wkbUnknown;
    }else if(layertype == FH_SHAPE_POINT)
    {
        ogrtype = wkbPoint;
    }else if(layertype ==FH_SHAPE_LINE )
    {
        ogrtype =wkbLineString;
    }else if(layertype == FH_SHAPE_POLYGON)
    {
        ogrtype = wkbPolygon;
    }else if(layertype == FH_SHAPE_MULTIPOINT)
    {
        ogrtype = wkbMultiPoint;
    }else if(layertype == FH_SHAPE_MULTILINE)
    {
        ogrtype = wkbMultiLineString;
    }else if(layertype == FH_SHAPE_MULTIPOLYGON)
    {
        ogrtype = wkbMultiPolygon;
    }else if(layertype == FH_SHAPE_TRIANGLE)
    {
        ogrtype = wkbPolygon;
    }else if(layertype == FH_SHAPE_MULTITRIANGLE)
    {
        ogrtype = wkbMultiPolygon;
    }else
    {
        // any other: a layer of any geometry; this is not an error, the features have their own types
        ogrtype = wkbUnknown;
    }

    std::string name = layer->GetName();
    if(name.size()==0)
    {
        name = std::to_string(to->GetLayerCount());
    }

    OGRLayer * poLayer;

    if(p.IsGeneric())
    {
        poLayer = to->CreateLayer( name.data(),nullptr, ogrtype, NULL );
    }else
    {
        OGRSpatialReference * ref = new OGRSpatialReference(p.ToGDALRef());
        poLayer = to->CreateLayer( name.data(),ref, ogrtype, NULL );
    }



    if( poLayer == NULL )
    {
        FFLastError() = ("Could not create layer in gdal dataset");
        return nullptr;
    }


    bool is_shapefile = false;
    if (to && to->GetDriver())
    {
        std::string dname = to->GetDriver()->GetDescription();
        if (dname.find("Shapefile") != std::string::npos || dname.find("ESRI") != std::string::npos)
        {
            is_shapefile = true;
        }
    }

    //create attribute fields
    for(int i = 0; i < layer->GetNumberOfAttributes(); i++)
    {
        AttributeList * al = layer->GetAttributeList(i);
        std::string alname = al->m_Name;

        if(is_shapefile && alname.size() > 10)
        {
            // a warning, not an error: the file is written
            FF::cout << "Attribute " << alname << " has a name longer than 10 characters, shortened for the shapefile" << std::endl;
            alname=alname.substr(0,10);
        }

        if(al->m_type == ATTRIBUTE_TYPE_STRING)
        {
            OGRFieldDefn oField( alname.data(), OFTString );
            FHUnsealOGR(&oField);
            oField.SetWidth(FH_FIELD_PRECISION*2);
            if( poLayer->CreateField( &oField ) != OGRERR_NONE )
            {
                FFLastError() = ("Could not add attribute of to gdal layer: " + alname);
            }
        }else if(al->m_type == ATTRIBUTE_TYPE_BOOL)
        {
            OGRFieldDefn oField( alname.data(), OFTInteger);
            FHUnsealOGR(&oField);
            oField.SetWidth(FH_FIELD_PRECISION);
            oField.SetPrecision(FH_FIELD_PRECISION);
            if( poLayer->CreateField( &oField ) != OGRERR_NONE )
            {
                FFLastError() = ("Could not add attribute of to gdal layer: " + alname);
            }
        }else if(al->m_type == ATTRIBUTE_TYPE_INT32)
        {
            OGRFieldDefn oField( alname.data(), OFTInteger);
            FHUnsealOGR(&oField);
            oField.SetWidth(FH_FIELD_PRECISION);
            oField.SetPrecision(FH_FIELD_PRECISION);
            if( poLayer->CreateField( &oField ) != OGRERR_NONE )
            {
                FFLastError() = ("Could not add attribute of to gdal layer: " + alname);
            }
        }else if(al->m_type == ATTRIBUTE_TYPE_INT64)
        {
            OGRFieldDefn oField( alname.data(), OFTInteger64 );
            FHUnsealOGR(&oField);
            oField.SetWidth(FH_FIELD_PRECISION);
            oField.SetPrecision(FH_FIELD_PRECISION);
            if( poLayer->CreateField( &oField ) != OGRERR_NONE )
            {
                FFLastError() = ("Could not add attribute of to gdal layer: " + alname);
            }
        }else if(al->m_type == ATTRIBUTE_TYPE_FLOAT64)
        {
            OGRFieldDefn oField( alname.data(), OFTReal );
            FHUnsealOGR(&oField);
            oField.SetWidth(FH_FIELD_PRECISION);
            oField.SetPrecision(FH_FIELD_PRECISION);
            if( poLayer->CreateField( &oField ) != OGRERR_NONE )
            {
                FFLastError() = ("Could not add attribute of to gdal layer: " + alname);
            }
        }else if(al->m_type == ATTRIBUTE_TYPE_UNKNOWN)
        {
            OGRFieldDefn oField( alname.data(), OFTString );
            FHUnsealOGR(&oField);
            oField.SetWidth(FH_FIELD_PRECISION*2);
            if( poLayer->CreateField( &oField ) != OGRERR_NONE )
            {
                FFLastError() = ("Could not add attribute of unknown type to gdal layer");
            }
        }
    }

    for(int i =0; i < layer->GetFeatureCount(); i++)
    {
        //add feature
        OGRFeature *poFeature;
        poFeature = OGRFeature::CreateFeature( poLayer->GetLayerDefn() );

        for(int j = 0; j < layer->GetNumberOfAttributes(); j++)
        {
            AttributeList * al = layer->GetAttributeList(j);
            std::string alname = al->m_Name;
            if(is_shapefile && alname.size() > 10)
            {
                alname = alname.substr(0,10);
            }

            //set feature attribute values
            if(al->m_type == ATTRIBUTE_TYPE_STRING)
            {
                if(al->m_ListString.size() > i)
                {
                    poFeature->SetField( alname.data(),al->m_ListString.at(i).data());
                }
            }else if(al->m_type == ATTRIBUTE_TYPE_BOOL)
            {
                if(al->m_ListBool.size() > i)
                {
                    poFeature->SetField( alname.data(),al->m_ListBool.at(i)? 1:0);
                }
            }else if(al->m_type == ATTRIBUTE_TYPE_INT32)
            {
                if(al->m_ListInt32.size() > i)
                {
                    poFeature->SetField( alname.data(),al->m_ListInt32.at(i));
                }
            }else if(al->m_type == ATTRIBUTE_TYPE_INT64)
            {
                if(al->m_ListInt64.size() > i)
                {
                    poFeature->SetField( alname.data(),(int32_t)al->m_ListInt64.at(i));
                }
            }else if(al->m_type == ATTRIBUTE_TYPE_FLOAT64)
            {
                if(al->m_ListFloat64.size() > i)
                {
                    poFeature->SetField( alname.data(),(double)al->m_ListFloat64.at(i));
                }
            }else if(al->m_type == ATTRIBUTE_TYPE_UNKNOWN)
            {
                if(al->m_ListString.size() > i)
                {
                    poFeature->SetField( alname.data(),al->m_ListString.at(i).data());
                }
            }
        }

        ToGDALFeature(poFeature,layer->GetFeature(i));


        if(poLayer->CreateFeature(poFeature)!= OGRERR_NONE)
        {
            FFLastError() = ("Could not add feature");
        };

        OGRFeature::DestroyFeature( poFeature );
    }

    return poLayer;


}

#endif // SHAPELAYER_H
