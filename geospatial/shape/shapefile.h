#pragma once



#include "../../common/defines.h"
#include "../../common/object.h"

#include "shapelayer.h"
#include "../geospatial/geoobject.h"
#include <memory>
#include <iostream>
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "gdal.h"
#include "functional"
#include "feature.h"

#define MAX_LAYER_MERGING_COUNT 50

typedef struct VectorProps
{
    BoundingBox extent;
    std::vector<double> att_min;
    std::vector<double> att_max;
    std::vector<double> att_avg;
    std::vector<std::string> att_name;
    std::vector<bool> att_numeric;
    GeoProjection CRS;
    size_t LayerCount = 0;
    size_t FeatureCount = 0;
    size_t ShapeCount = 0;
    size_t VertexCount = 0;
    size_t AttributeCount = 0;
} VectorProps;


class ShapeFile : public GeoObject, public Object
{

public:

    ShapeFile()=default;

    inline ShapeFile(const ShapeFile &other)
    {
        this->CopyFrom(&other);
    }

public:
    std::vector<ShapeLayer*> m_Layers;

public:

    ShapeFile               (ShapeFile&& other)=default;
    ~ShapeFile              ()=default;
    ShapeFile&         operator=           (ShapeFile const& other)=delete;
    ShapeFile&         operator=           (ShapeFile&& other)=delete;   //(the reference count can not be moved)



    void           SetAttributeValue (std::string name, int index, std::string value);

    inline void AddLayer(ShapeLayer* l)
    {
        m_Layers.push_back(l);
    }

    inline ShapeLayer * GetLayer(int i) const
    {
        return m_Layers.at(i);
    }
    inline int GetLayerCount() const
    {
        return m_Layers.size();
    }
    template< typename F>
    inline void ForEachShape(const F &fc)
    {
        for(int i = 0;i < m_Layers.size();i++){
            for(int j = 0; j < m_Layers[i]->GetFeatureCount(); j++)
            {
                Feature *f =  m_Layers[i]->GetFeature(j);
                for(int k = 0; k < f->GetShapeCount(); k++)
                {
                    fc(m_Layers[i],f,j, f->GetShape(k));
                }
            }
        }
    }
    inline int GetVertexCount(int pcount_circle = 50)
    {
        int count = 0;
        for(int i =0;i < m_Layers.size(); i++)
        {
            count += m_Layers.at(i)->GetVertexCount(pcount_circle);
        }
        return count;
    }
    inline int GetFeatureCount()
    {
        int count = 0;
        for(int i =0;i < m_Layers.size(); i++)
        {
            count += m_Layers.at(i)->GetFeatureCount();
        }
        return count;
    }

    inline int GetShapeCount()
    {
        int count = 0;
        for(int i =0;i < m_Layers.size(); i++)
        {
            count += m_Layers.at(i)->GetShapeCount();
        }
        return count;
    }

    inline VectorProps GetProps(int pcount_circle = 50)
    {
        VectorProps ret;

        ret.extent = GetAndCalcBoundingBox();
        ret.CRS =GetProjection();
        if(GetLayerCount() == 0)
        {
            return ret;
        }
        ret.AttributeCount = this->GetLayer(0)->GetAttributeCount();
        ret.ShapeCount = this->GetShapeCount();
        ret.FeatureCount = this->GetFeatureCount();
        ret.VertexCount = this->GetVertexCount(pcount_circle);
        //attributes

        for(size_t i = 0; i < GetLayer(0)->GetAttributeCount(); i++)
        {
            ret.att_name.push_back(GetLayer(0)->GetAttributeName(i));
            if(AttributeList::IsNumeric(GetLayer(0)->GetAttributeType(i)))
            {
                LSMInterval range = GetLayer(0)->GetAttributeList(i)->GetValueInterval();
                ret.att_avg.push_back(GetLayer(0)->GetAttributeList(i)->GetValueAverage());
                ret.att_min.push_back(range.GetMin());
                ret.att_max.push_back(range.GetMax());
                ret.att_numeric.push_back(true);
            }else
            {
                LSMInterval range = GetLayer(0)->GetAttributeList(i)->GetValueInterval();
                ret.att_avg.push_back(GetLayer(0)->GetAttributeList(i)->GetValueAverage());
                ret.att_min.push_back(range.GetMin());
                ret.att_max.push_back(range.GetMax());

                ret.att_numeric.push_back(false);
            }
        }

        return ret;
    }

    inline ShapeFile * GetCopy()
    {
        ShapeFile * s = new ShapeFile();
        s->CopyFrom(this,false);
        return s;
    }
    inline void CopyFrom(const ShapeFile * s, bool copy_filename = true)
    {
        for(int i =0; i < s->GetLayerCount(); i++)
        {
            this->AddLayer(s->GetLayer(i)->Copy());
        }

        m_Projection = s->m_Projection;
        m_BoundingBox = s->m_BoundingBox;
    }

    inline void CopyFromWithValidAttribute(const ShapeFile * s, std::string attrib_name = "", bool skipzeros = false)
    {
        for(int i =0; i < s->GetLayerCount(); i++)
        {
            this->AddLayer(s->GetLayer(i)->Copy(attrib_name,skipzeros));
        }

        m_Projection = s->m_Projection;
        m_BoundingBox = s->m_BoundingBox;
    }

    inline void Destroy()
    {
        for(int i =0; i < m_Layers.size(); i++)
        {
            ShapeLayer * l = m_Layers.at(i);
            if(l != nullptr)
            {
                l->Destroy();
                delete l;
            }
        }
        m_Layers.clear();
    }

    inline BoundingBox GetBoundingBox()
    {
        return m_BoundingBox;
    }

    inline BoundingBox GetAndCalcBoundingBox()
    {
        BoundingBox b;
        if(m_Layers.size() > 0)
        {
            b = m_Layers.at(0)->GetAndCalcBoundingBox();

            for(int i = 1; i < m_Layers.size(); i++)
            {
                b.MergeWith(m_Layers.at(i)->GetAndCalcBoundingBox());
            }
        }
        m_BoundingBox = b;

        return b;
    }

    //presupposed that the input is in the same CRS as the native data from this layer
    //additionaly assumes that the pos vector is also in this CRS (transform before calling this function)
    inline std::vector<Feature *> GetFeaturesAt(LSMVector2 pos, double tolerence)
    {
        std::vector<Feature *> result;

        //for each layer get the features that math the location and add to list
        for(int i = 0; i < m_Layers.size(); i++)
        {
            std::vector<Feature *> layerresult = m_Layers.at(i)->GetFeaturesAt(pos, tolerence);

            for(int j = 0; j < layerresult.size(); j++)
            {
                result.push_back(layerresult[j]);
            }
        }

        return result;
    }

    /*inline MatrixTable * GetFeatureAttributes(Feature * f)
    {
        MatrixTable * t = new MatrixTable();

        //for each layer get the features that math the location and add to list
        for(int i = 0; i < m_Layers.size(); i++)
        {
            int index = m_Layers.at(i)->HasFeature(f);
            if(index > -1)
            {
                int n = m_Layers.at(i)->GetNumberOfAttributes();
                t->SetSize(n,2);

                for(int j = 0; j < m_Layers.at(i)->GetNumberOfAttributes(); j++)
                {

                    t->SetValue(j,0,m_Layers.at(i)->GetAttributeName(j));
                    t->SetValue(j,1,m_Layers.at(i)->GetAttributeList(j)->GetValueAsString(index));

                }
                return t;
            }
        }



        return t;
    }*/

    LSMVector2 GetClosestEdgeLocation(LSMVector2 pos, ShapeLayer ** l_ret = nullptr, Feature ** f_ret = nullptr, LSMShape ** s_ret = nullptr)
    {
        LSMVector2 closest = LSMVector2(1e31,1e31);
        float mindist = 1e31;
        if(s_ret != nullptr)
        {
            *s_ret = nullptr;
        }if(f_ret != nullptr)
        {
            *f_ret = nullptr;
        }if(l_ret != nullptr)
        {
            *l_ret = nullptr;
        }

        for(int j = 0; j < m_Layers.size(); j++)
        {
            Feature ** f_retj = new (Feature *)();
            LSMShape ** s_retj  = new (LSMShape *)();
            LSMVector2 p = m_Layers.at(j)->GetClosestEdgeLocation(pos,f_retj,s_retj);
            float distance = LSMVector2(pos - p).length();
            if(std::isfinite(distance))
            {
                if(j == 0)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr && s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr && f_retj != nullptr)
                    {
                        *f_ret = *f_retj;
                    }if(l_ret != nullptr)
                    {
                        *l_ret =m_Layers.at(j);
                    }
                }else if(distance < mindist)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr && s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr && f_retj != nullptr)
                    {
                        *f_ret =  *f_retj;
                    }if(l_ret != nullptr)
                    {
                        *l_ret =m_Layers.at(j);
                    }
                }
            }
            delete f_retj;
            delete s_retj;
        }

        return closest;
    }

    LSMVector2 GetClosestVertex(LSMVector2 pos, ShapeLayer ** l_ret = nullptr, Feature ** f_ret = nullptr, LSMShape ** s_ret = nullptr)
    {
        LSMVector2 closest = LSMVector2(1e31,1e31);
        float mindist = 1e31;
        if(s_ret != nullptr)
        {
            *s_ret = nullptr;
        }if(f_ret != nullptr)
        {
            *f_ret = nullptr;
        }if(l_ret != nullptr)
        {
            *l_ret = nullptr;
        }

        for(int j = 0; j < m_Layers.size(); j++)
        {
            Feature ** f_retj = new (Feature *)();
            LSMShape ** s_retj  = new (LSMShape *)();
            LSMVector2 p = m_Layers.at(j)->GetClosestVertex(pos,f_retj,s_retj);
            float distance = LSMVector2(pos - p).length();
            if(std::isfinite(distance))
            {
                if(j == 0)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr && s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr && f_retj != nullptr)
                    {
                        *f_ret = *f_retj;
                    }if(l_ret != nullptr)
                    {
                        *l_ret =m_Layers.at(j);
                    }
                }else if(distance < mindist)
                {
                    mindist = distance;
                    closest = p;
                    if(s_ret != nullptr && s_retj != nullptr)
                    {
                        *s_ret = *s_retj;
                    }if(f_ret != nullptr && f_retj != nullptr)
                    {
                        *f_ret =  *f_retj;
                    }if(l_ret != nullptr)
                    {
                        *l_ret =m_Layers.at(j);
                    }
                }
            }
            delete f_retj;
            delete s_retj;
        }

        return closest;
    }


    inline std::vector<Feature*> LoadNVectorFeaturesWithinRegion(BoundingBox window, size_t max_points,size_t start_index, size_t &last_shape_index, bool &done)
    {
        std::vector<Feature*> ret;

        done=false;

        size_t index=0;
        size_t n_points = 0;
        for(size_t i = 0; i < m_Layers.size(); i++)
        {
            if(n_points > max_points){
                done=false;
                break;
            }
            ShapeLayer * l = m_Layers[i];
            if(start_index > index+l->GetFeatureCount())
            {
                index+= l->GetFeatureCount();
                continue;
            }
            for(size_t j = 0; i < l->GetFeatureCount(); j++)
            {
                Feature*f = l->GetFeature(j);
                index++;
                if(index >= start_index)
                {
                    bool ol =false;
                    for(size_t k = 0; k < f->GetShapeCount(); k++)
                    {
                        if(f->GetShape(k)->GetBoundingBox().Overlaps(window))
                        {
                            ol = true;
                            break;
                        }
                        n_points += f->GetShape(k)->GetVertexCount();
                    }

                    last_shape_index = index;
                    ret.push_back(f);
                    if(n_points > max_points){
                        done=false;
                        break;
                    }
                }
            }
        }

        return ret;

    }



    inline bool Overlaps(std::vector<double> & x,std::vector<double> & y)
    {

        for(int i = 0; i < m_Layers.size(); i++)
        {
            if(m_Layers.at(i)->Overlaps(x,y))
            {
                return true;
            }
        }

        return false;
    }

    inline std::vector<Feature*> GetOverlappingFeatures(std::vector<double> & x,std::vector<double> & y)
    {
        std::vector<Feature*> l;
        for(int i = 0; i < m_Layers.size(); i++)
        {
            std::vector<Feature*> l2= m_Layers.at(i)->GetOverlappingFeatures(x,y);
            for(int j =0; j < l2.size(); j++)
            {

             l.push_back(l2[j]);
            }

        }
        return l;
    }

    inline std::vector<std::pair<LSMShape*,Feature*>> GetOverlappingShapes(std::vector<double> & x,std::vector<double> & y)
    {
        std::vector<std::pair<LSMShape*,Feature*>> l;
        for(int i = 0; i < m_Layers.size(); i++)
        {
            std::vector<std::pair<LSMShape*,Feature*>> l2= m_Layers.at(i)->GetOverlappingShapes(x,y);
            for(int j =0; j < l2.size(); j++)
            {

             l.push_back(l2[j]);
            }

        }
        return l;
    }
    inline std::vector<std::tuple<double*,double*,LSMShape*,Feature*>> GetOverlappingVertices(std::vector<double> & x,std::vector<double> & y)
    {
        std::vector<std::tuple<double*,double*,LSMShape*,Feature*>> l;
        for(int i = 0; i < m_Layers.size(); i++)
        {
            std::vector<std::tuple<double*,double*,LSMShape*,Feature*>> l2= m_Layers.at(i)->GetOverlappingVertices(x,y);
            for(int j =0; j < l2.size(); j++)
            {

             l.push_back(l2[j]);
            }
        }
        return l;
    }

    inline virtual ShapeFile* Assign(ShapeFile* sh)
    {
        Destroy();
        CopyFrom(sh);
        return this;
    }
};


//simply copy and add all of the features to a single new shapefile
inline void AddShapeFileInTo(ShapeFile * sf1, ShapeFile * sf2, bool keep_other_attributes =false)
{
    if(sf1 == nullptr || sf2 == nullptr)
    {
        return;
    }

    BoundingBox Extent1 = sf1->GetAndCalcBoundingBox();
    BoundingBox Extent2 = sf2->GetAndCalcBoundingBox();



    for(int l = 0; l < sf2->GetLayerCount(); l++)
    {
        ShapeFile * ret_sf = sf1;
        ShapeLayer * ret_layer = nullptr;
        if(sf1->GetLayerCount() > 0)
        {
            for(int i = 0; i < sf1->GetLayerCount(); i++)
            {
                if(sf1->GetLayer(i)->GetName() == sf2->GetLayer(l)->GetName())
                {
                    ret_layer = sf1->GetLayer(i);
                }
            }
            if(ret_layer == nullptr)
            {
                if(sf1->GetLayerCount() < MAX_LAYER_MERGING_COUNT)
                {
                    ret_layer =new ShapeLayer();
                    ret_layer->SetName(sf2->GetLayer(l)->GetName());
                    ret_sf->AddLayer(ret_layer);
                }else
                {

                    ret_layer = sf1->GetLayer(0);
                }
            }

        }else
        {
            ret_layer =new ShapeLayer();
            ret_layer->SetName(sf2->GetLayer(l)->GetName());
            ret_sf->AddLayer(ret_layer);
        }



        std::map<std::string, std::string> AttribRenames;

        ShapeLayer * lay2 = sf2->GetLayer(l);
        for(int i = 0; i < lay2->GetFeatureCount(); i++)
        {
            Feature * fnew = lay2->GetFeature(i)->Copy();
            int index_feat = ret_layer->AddFeature(fnew);

            //now set the attributes where we can
            for(size_t j = 0; j < lay2->GetNumberOfAttributes(); j++)
            {
                bool dont_add = false;
                std::string atname = lay2->GetAttributeName(j);
                int id = ret_layer->GetAttributeIndex(atname);
                if(AttribRenames.contains(atname))
                {
                    atname = AttribRenames[atname];
                    id = ret_layer->GetAttributeIndex(atname);
                    if(id < 0)
                    {
                        dont_add = true;
                    }
                }
                if(id >= 0)
                {

                }else if(!dont_add && keep_other_attributes)
                {
                    int name_add = 0;
                    while(ret_layer->GetAttributeIndex(atname + "_" +to_string<int>(name_add)) >= 0)
                    {
                        name_add ++;
                        if(name_add > 25)
                        {
                            break;
                        }
                    }
                    std::string tempname = atname + "_" +to_string<int>(name_add);
                    AttribRenames[atname] = tempname;
                    atname = tempname;
                    ret_layer->AddAttribute(atname,lay2->GetAttributeType(j));
                }

                ret_layer->SetFeatureAttribute(index_feat,atname,lay2->GetAttributeValue(j,i));
            }
        }

    }

    return;
}

inline std::shared_ptr<ShapeFile> GetValidFeaturesWithAttribute(ShapeFile * sin,std::string attrib_name, bool skipzeros = false)
{
    ShapeFile * s = new ShapeFile();
    s->CopyFromWithValidAttribute(sin,attrib_name,skipzeros);
    return std::shared_ptr<ShapeFile>(s);
}


//Angelscript related functionality


inline ShapeFile* FromGDALDataset(GDALDataset * d)
{
    ShapeFile * ret = new ShapeFile();

    int nlayers = d->GetLayerCount();
    for(int i = 0; i < nlayers; i++)
    {
        ShapeLayer * l = FromGDALLayer(d->GetLayer(i));
        ret->AddLayer(l);
    }

    return ret;
}

inline GDALDataset * ToGDALDataset(GDALDataset * to, ShapeFile* shapefile)
{
    //return new ShapeFile();

    int nlayers = shapefile->GetLayerCount();

    for(int i = 0; i < nlayers;i++)
    {
        int count_pre = shapefile->GetLayer(i)->GetFeatureCount();
        OGRLayer *poLayer = ToGDALLayer(to,shapefile->GetLayer(i),shapefile->GetProjection());
        if(poLayer)
        {
            int count_post = poLayer->GetFeatureCount();
        }

    }

    return to;
}

inline void ShapeFile::SetAttributeValue (std::string name, int index, std::string value)
{
    if(m_Layers.size() > 0)
    {
        m_Layers.at(0)->AS_SetFeatureAttribute(index,name,value);
    }

}
/*
inline MatrixTable *  ShapeFile::AS_GetTable()
{
    if(AS_writeonassign)
    {
        ShapeFile*target;
        target = AS_readfunc(AS_FileName);
        this->CopyFrom(target,false);
        target->Destroy();
        delete target;
    }

    if(m_Layers.size() > 0)
    {
        MatrixTable * ret = m_Layers.at(0)->GetAttributeTable();
        ret->MTParent = this;
        ret->HasParent = true;
        ret->Parent_sr = 0;
        ret->Parent_sc = 0;
        ret->Parent_scname = "";
        return ret;
    }else {
        return new MatrixTable();
    }
}

inline void ShapeFile::AS_SetTable(MatrixTable * T)
{
    if(GetLayerCount() > 0)
    {
        this->GetLayer(0)->SetAttributeTable(T);
    }

}

inline MatrixTable *  ShapeFile::AS_GetTable(std::string name)
{
    if(AS_writeonassign)
    {
        ShapeFile*target;
        target = AS_readfunc(AS_FileName);
        this->CopyFrom(target,false);
        target->Destroy();
        delete target;
    }

    if(m_Layers.size() > 0)
    {
        int index = m_Layers.at(0)->GetAttributeListIndex(name);

        MatrixTable * ret = m_Layers.at(0)->GetAttributeTable(name);
        ret->MTParent = this;
        ret->HasParent = true;
        ret->Parent_sr = 0;
        ret->Parent_sc = 0;
        ret->Parent_scname = name;
        return ret;
    }
    return new MatrixTable();
}*/
