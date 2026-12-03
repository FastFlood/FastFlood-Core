#ifndef VECTORDATAPROVIDER_H
#define VECTORDATAPROVIDER_H

/*
 * The data of a vector layer on the map, in one of two forms:
 *  - in memory: one or more ShapeFiles (a time series when there are several), for files up to some megabytes and for
 *    data made in the program,
 *  - large: a file that stays on disk (fhvec::LargeVector), drawn from a display cache of tiles. GetShapeFile gives its
 *    working set: the features around the view (or those that the user selected, edits or clicked), with which all tools
 *    that use the shapes of a layer work as they do with a small layer. GetFeatureCount is the number of features in the
 *    file.
 */

#include <memory>
#include <string>
#include <vector>
#include <cmath>
#include "../geospatial/map/map.h"
#include "../io/iogdal.h"
#include "../io/iogdalshape.h"
#include "../geospatial/shape/shapefile.h"
#include "../geospatial/shape/fhlargevector.h"

class VectorDataProvider
{
    std::vector<ShapeFile*> m_MVectors;
    bool m_IsOwned = false;
    std::vector<VectorProps> m_Props;
    BoundingBox m_BoundingBox;
    GeoProjection m_Projection;
    std::shared_ptr<fhvec::LargeVector> m_Large;
    std::vector<std::string> m_Files;

    void Destroy()
    {
        if(m_IsOwned)
        {
            for(ShapeFile * s : m_MVectors) delete s;
        }
        m_MVectors.clear();
        m_Props.clear();
    }

    void InitMemory(std::vector<ShapeFile *> maps, bool own)
    {
        Destroy();
        m_MVectors = std::move(maps);
        m_IsOwned = own;
        for(ShapeFile * s : m_MVectors)
        {
            m_Props.push_back(s != nullptr? s->GetProps() : VectorProps());
        }
        if(!m_Props.empty())
        {
            m_Projection = m_Props[0].CRS;
            m_BoundingBox = m_Props[0].extent;
        }
    }

public:
    VectorDataProvider() = default;
    VectorDataProvider(const VectorDataProvider &) = delete;
    VectorDataProvider & operator=(const VectorDataProvider &) = delete;

    // shapes in memory (own: deleted with the provider)
    explicit VectorDataProvider(std::vector<ShapeFile *> maps, bool own = false)
    {
        InitMemory(std::move(maps),own);
    }

    // a large file on disk (its preparation is started)
    explicit VectorDataProvider(std::shared_ptr<fhvec::LargeVector> large) : m_Large(std::move(large))
    {
        m_Files = {m_Large->Path()};
        m_Large->Start();
        RefreshLarge();
    }

    ~VectorDataProvider()
    {
        Destroy();
    }

    bool IsLarge() const { return m_Large != nullptr; }
    const std::shared_ptr<fhvec::LargeVector> & GetLarge() const { return m_Large; }

    // the extent and coordinate system of a large layer, once its file is open
    void RefreshLarge()
    {
        if(!m_Large) return;
        if(std::shared_ptr<fhvec::Source> s = m_Large->GetSource())
        {
            const fhvec::Info & in = s->GetInfo();
            m_Projection = GeoProjection::FromString(in.wkt);
            if(in.extent.Valid()) m_BoundingBox = BoundingBox(in.extent.minx,in.extent.maxx,in.extent.miny,in.extent.maxy);
        }
    }

    // the shapes (in memory: of time step i; large: the working set)
    ShapeFile * GetShapeFile(size_t i = 0)
    {
        if(m_Large) return i == 0? m_Large->GetWorkingSet() : nullptr;
        return i < m_MVectors.size()? m_MVectors[i] : nullptr;
    }

    // the file of a large layer (in memory: none, the layer keeps its file names itself)
    const std::vector<std::string> & GetFiles() const { return m_Files; }

    BoundingBox GetBoundingBox() const { return m_BoundingBox; }
    GeoProjection GetProjection() const { return m_Projection; }

    // all features (large: in the file)
    int64_t GetFeatureCount() const
    {
        if(m_Large)
        {
            std::shared_ptr<fhvec::Source> s = m_Large->GetSource();
            return s? s->GetInfo().features : 0;
        }
        return m_MVectors.empty() || m_MVectors[0] == nullptr? 0 : m_MVectors[0]->GetFeatureCount();
    }

    // replaces the shapes in memory (owned from now on)
    void DirectReplace(std::vector<ShapeFile*> maps)
    {
        if(m_Large) return;
        InitMemory(std::move(maps),true);
    }

    VectorProps GetProps() const
    {
        return m_Props.empty()? VectorProps() : m_Props[0];
    }

    // the geometry of the shapes in memory for drawing (time: the index of the time step)
    std::shared_ptr<GLGeometryList> GetFullGeometryList(int time)
    {
        ShapeFile * sf = GetShapeFile(time < 0? 0 : (size_t)(time));
        if(sf == nullptr || sf->GetLayerCount() == 0)
        {
            return std::make_shared<GLGeometryList>();
        }
        return std::shared_ptr<GLGeometryList>(sf->GetLayer(0)->GetGLGeometryList());
    }
};

#endif
