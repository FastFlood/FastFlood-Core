#ifndef MAPWIDGETCRSMANAGER_H
#define MAPWIDGETCRSMANAGER_H

#include "../../common/defines.h"
#include "../../common/fferror.h"
#if FF_HAS_VISUAL

#include "../gl/gltexture.h"
#include "../geospatial/geoprojection.h"
#include "../geospatial/geocoordtransform.h"
#include "../graphicsresourcemanager.h"
#include "../layers/mapdrawstate.h"
#include "../geospatial/shape/boundingbox.h"
#include <mutex>
#include <vector>
#include <cmath>
#include <limits>
#include <algorithm>
#include <thread>
#define GLWORLDTRANSFORM_SCREENSIZE_X 2048
#define GLWORLDTRANSFORM_SCREENSIZE_Y 2048
#define GLWORLDTRANFORM_TEXTURESIZE_X 100
#define GLWORLDTRANFORM_TEXTURESIZE_Y 100

class WorldGLTransform
{
    GeoProjection m_Pfrom;
    GeoProjection m_Pto;

    std::shared_ptr<GLTexture> m_TextureX = nullptr;
    std::shared_ptr<GLTexture> m_TextureY = nullptr;
    double * p_x;
    double * p_y;
    float * pf_x;
    float * pf_y;

    bool m_IsGeneric = false;
    bool m_Created = false;
    int m_Count = 0;

    int m_x;
    int m_y;
    int m_xorg;
    int m_yorg;

    std::shared_ptr<GeoCoordTransformer> transformer;

    std::shared_ptr<GeoCoordTransformer> transformerinv;
    std::mutex m_DataMutex;
    std::mutex m_DataSignalMutex;
    bool m_IsDataLoading = false;
    bool m_IsDataDone = false;

    std::thread m_DataThread;

    bool m_HasExtentToUpdate = false;
    BoundingBox m_BoundingBoxToUpdate; //potential future update pending

    BoundingBox m_BBLastDone;
    BoundingBox m_BoundingBoxScreen; //current extent in window crs
    BoundingBox m_BoundingBoxTarget; //current extent in target crs

    float m_future_xmin = 1e31;
    float m_future_xmax = -1e31;
    float m_future_ymin = 1e31;
    float m_future_ymax = -1e31;

public:

    inline ~WorldGLTransform()
    {
        if(g_doprint_debug)
        {
            FF::coutI << "Destroy OTF GeoTransform" << std::endl;
        }
        if(m_DataThread.joinable())
        {
            m_DataThread.join();
        }

        if(m_Created)
        {
            if(!m_IsGeneric)
            {
                m_TextureX = nullptr;
                m_TextureY = nullptr;

                delete[] p_x;
                delete[] p_y;
                delete[] pf_x;
                delete[] pf_y;
            }

            transformer = nullptr;
            m_Created = false;
        }

        m_TextureX = nullptr;
        m_TextureY = nullptr;

    }
    inline std::shared_ptr<GeoCoordTransformer> GetTransformerInv()
    {
        return transformerinv;
    }
    inline std::shared_ptr<GeoCoordTransformer> GetTransformer()
    {
        return transformer;
    }
    inline std::shared_ptr<GLTexture> GetTextureX()
    {
        return m_TextureX;
    }

    inline std::shared_ptr<GLTexture> GetTextureY()
    {
        return m_TextureY;
    }

    inline bool IsGeneric()
    {
        return m_IsGeneric;
    }
    inline bool IsCreated()
    {
        return m_Created;
    }
    inline GeoProjection GetProjectionFrom()
    {
        return m_Pfrom;
    }
    inline GeoProjection GetProjectionTo()
    {
        return m_Pto;
    }
    inline void Create(std::shared_ptr<GraphicsResourceManager> m, int x, int y, GeoProjection from, GeoProjection to)
    {

        if(g_doprint_debug)
        {
            FF::coutI << "Create OTF GeoTransform" << std::endl;
        }
        m_xorg =x;
        m_yorg =y;
        m_x = std::max(10,x/15);
        m_y = std::max(10,y/15);
        transformer = GeoCoordTransformer::GetCoordTransformerSP(from,to);
        transformerinv = GeoCoordTransformer::GetCoordTransformerSP(to,from);

        if(!transformer->IsGeneric())
        {
            int count = m_x * m_y;

            p_x =(double*) new double[count];
            p_y =(double*) new double[count];
            pf_x =(float*) new float[count];
            pf_y =(float*) new float[count];

            if(p_x == nullptr || p_y == nullptr)
            {
                m_IsGeneric = true;

            }else {


                m_TextureX= m->GetMCLGLLinearTexture(m_x,m_y,0.0,false);
                m_TextureY= m->GetMCLGLLinearTexture(m_x,m_y,0.0,false);
            }


        }else {
            m_IsGeneric = true;
        }


        m_Pfrom =from;
        m_Pto = to;



        m_Created = true;
        m_Count ++;


    }

    inline void UpdateFromWindowState(std::shared_ptr<GraphicsResourceManager> m, BoundingBox MapExtent)
    {
        bool can_start= true;
        m_DataSignalMutex.lock();

        //if still loading, check this latest extent later
        if(m_IsDataLoading)
        {
            m_HasExtentToUpdate = true;
            m_BoundingBoxToUpdate = MapExtent;
            m_DataSignalMutex.unlock();
            can_start=false;
        //if data is done, upload to texture now and set
        }else if(m_IsDataDone)
        {
            m_BoundingBoxTarget.Set(m_future_xmin,m_future_xmax,m_future_ymin,m_future_ymax);
            m_TextureX->FillData2DRF32(pf_x);
            m_TextureY->FillData2DRF32(pf_y);

            m_BoundingBoxScreen =m_BBLastDone;
            m_IsDataDone = false;
            m_DataSignalMutex.unlock();
            if(m_DataThread.joinable())
            {
                m_DataThread.join();
            }
        }else
        {
            m_DataSignalMutex.unlock();
        }



        //spin up a thread to do the coord transformations

        //if its done, in the next update, we can actually set the data
        if(!m_IsGeneric && can_start)
        {
            BoundingBox targetr = m_BoundingBoxToUpdate;
            bool do_startthread =false;

            bool contains =m_BoundingBoxScreen.Contains(MapExtent);
            bool toolarge = MapExtent.GetArea() > 1.5 * m_BoundingBoxScreen.GetArea();
            bool toosmall = MapExtent.GetArea() < 0.65 * m_BoundingBoxScreen.GetArea();
            //the old required update, that wasnt able to start, is useless, we have the current extent to deal with instead! see later
            if(m_HasExtentToUpdate)
            {
                if(!contains|| ( toolarge || toosmall))
                {
                    do_startthread=true;
                }else
                {
                    m_HasExtentToUpdate= false;
                }
            }
            //this will overwrite the targetr anyway
            if(!contains|| ( toolarge || toosmall))
            {
                targetr = MapExtent;
                do_startthread=true;
            }else
            {
                do_startthread=false;
            }

            if(do_startthread)
            {
                //if either this one is
                m_DataSignalMutex.lock();
                m_IsDataLoading = true;
                m_DataSignalMutex.unlock();
                if(m_DataThread.joinable())
                {
                    m_DataThread.join();
                }
                m_DataThread = std::thread([this,targetr]()
                {
                    m_DataMutex.lock();

                    BoundingBox MapExtentLarger = targetr;
                    MapExtentLarger.Scale(1.2);
                    m_BBLastDone = MapExtentLarger;

                    double brx = MapExtentLarger.GetMaxX();
                    double bry = MapExtentLarger.GetMinY();
                    double tlx = MapExtentLarger.GetMinX();
                    double tly = MapExtentLarger.GetMaxY();

                    double pix_dx = (brx-tlx)/((double)(m_x));
                    double pix_dy = (bry-tly)/((double)(m_y));

                    for(int r = 0; r < m_y; r++)
                    {
                        for(int c = 0; c < m_x; c++)
                        {
                            int i = c + r*m_x;
                            double x= c;
                            double y= r;
                            p_x[i] = tlx + (x+0.5) * pix_dx;
                            p_y[i] = bry - (y+0.5) * pix_dy;
                        }
                    }

                    transformer->Transform(m_x*m_y,p_x,p_y);

                    //where the coordinate system of the view is used far outside its area (a UTM zone for the whole
                    //world), the transformation folds over or runs off: points that do not come back to where they
                    //were (there and back again), and points where neighbours jump across far more than the usual
                    //step, get no value (NaN), so nothing is drawn there instead of smeared images
                    if(transformerinv)
                    {
                        std::vector<double> bx(p_x,p_x + m_x * m_y), by(p_y,p_y + m_x * m_y);
                        transformerinv->Transform(m_x*m_y,bx.data(),by.data());
                        double tol = 0.25 * std::max(std::fabs(pix_dx),std::fabs(pix_dy));
                        std::vector<char> bad((size_t)(m_x) * m_y,0);
                        for(int r = 0; r < m_y; r++)
                        {
                            for(int c = 0; c < m_x; c++)
                            {
                                int i = c + r*m_x;
                                double ox = tlx + (c+0.5) * pix_dx, oy = bry - (r+0.5) * pix_dy;
                                if(!std::isfinite(p_x[i]) || !std::isfinite(p_y[i]) || std::fabs(p_x[i]) > 1e30 || std::fabs(p_y[i]) > 1e30 ||
                                   !std::isfinite(bx[i]) || !std::isfinite(by[i]) || std::hypot(bx[i] - ox,by[i] - oy) > tol)
                                {
                                    bad[(size_t)(i)] = 1;
                                }
                            }
                        }
                        //(the jumps: a step between neighbours of the grid far larger than the usual step)
                        std::vector<double> steps;
                        for(int r = 0; r < m_y; r++)
                        {
                            for(int c = 0; c < m_x; c++)
                            {
                                int i = c + r*m_x;
                                if(bad[(size_t)(i)]) continue;
                                if(c + 1 < m_x && !bad[(size_t)(i + 1)]) steps.push_back(std::hypot(p_x[i + 1] - p_x[i],p_y[i + 1] - p_y[i]));
                                if(r + 1 < m_y && !bad[(size_t)(i + m_x)]) steps.push_back(std::hypot(p_x[i + m_x] - p_x[i],p_y[i + m_x] - p_y[i]));
                            }
                        }
                        if(steps.size() > 8)
                        {
                            std::nth_element(steps.begin(),steps.begin() + (long)(steps.size() / 2),steps.end());
                            double jump = 50.0 * std::max(steps[steps.size() / 2],1e-12);
                            std::vector<char> b2 = bad;
                            for(int r = 0; r < m_y; r++)
                            {
                                for(int c = 0; c < m_x; c++)
                                {
                                    int i = c + r*m_x;
                                    if(bad[(size_t)(i)]) continue;
                                    if(c + 1 < m_x && !bad[(size_t)(i + 1)] && std::hypot(p_x[i + 1] - p_x[i],p_y[i + 1] - p_y[i]) > jump) { b2[(size_t)(i)] = 1; b2[(size_t)(i + 1)] = 1; }
                                    if(r + 1 < m_y && !bad[(size_t)(i + m_x)] && std::hypot(p_x[i + m_x] - p_x[i],p_y[i + m_x] - p_y[i]) > jump) { b2[(size_t)(i)] = 1; b2[(size_t)(i + m_x)] = 1; }
                                }
                            }
                            bad.swap(b2);
                        }
                        for(size_t i = 0; i < bad.size(); i++)
                        {
                            if(bad[i])
                            {
                                p_x[i] = std::numeric_limits<double>::quiet_NaN();
                                p_y[i] = std::numeric_limits<double>::quiet_NaN();
                            }
                        }
                    }

                    m_future_xmin = 1e31;
                    m_future_xmax = -1e31;
                    m_future_ymin = 1e31;
                    m_future_ymax = -1e31;

                    for(int r = 0; r < m_y; r++)
                    {
                        for(int c = 0; c < m_x; c++)
                        {
                            int i = c + r*m_x;
                            pf_x[i] = float(p_x[i]);
                            pf_y[i] = float(p_y[i]);

                            if(std::isnormal(pf_x[i]) && std::isnormal(pf_y[i]))
                            {
                                m_future_xmin = std::min(m_future_xmin,pf_x[i]);
                                m_future_xmax = std::max(m_future_xmax,pf_x[i]);
                                m_future_ymin = std::min(m_future_ymin,pf_y[i]);
                                m_future_ymax = std::max(m_future_ymax,pf_y[i]);
                            }else
                            {
                                //std::cout << "nonnormal coords transformed from screen"<<std::endl;
                            }
                        }
                    }
                    m_DataSignalMutex.lock();
                    m_IsDataLoading = false;
                    m_IsDataDone = true;


                    m_DataSignalMutex.unlock();

                    m_DataMutex.unlock();
                });

            }

        }
    }
    inline BoundingBox GetBoundingBoxTarget()
    {
        return m_BoundingBoxTarget;
    }
    inline BoundingBox GetBoundingBox()
    {
        return m_BoundingBoxScreen;
    }
    inline void SetRef(int x)
    {
        m_Count = x;
    }
    inline int GetRefs()
    {
        return m_Count;
    }
    inline void AddRef()
    {
        m_Count ++;
    }

    inline bool RemoveRef()
    {
        m_Count --;

        if(m_Count == 0)
        {
            return true;
        }else {
            return false;
        }
    }
};

//two responsibilities for this class
//1: Track the layer CRS's, and the visualization of the widget itself
//2: Provide, for full rendertarget, on-the-fly crs transform solution for rendering when required

class WorldGLTransformManager
{

private:


    std::shared_ptr<GraphicsResourceManager> m_OpenGLCLManager;

    std::vector<std::shared_ptr<WorldGLTransform>> m_TransformList;

public:

    inline WorldGLTransformManager(std::shared_ptr<GraphicsResourceManager> m)
    {
        m_OpenGLCLManager =m;
    }


    inline void RemoveAll()
    {
        m_TransformList.clear();
    }

    inline void ResetRefsZero()
    {
        for(int i = 0; i < m_TransformList.size(); i++)
        {
             std::shared_ptr<WorldGLTransform>t = m_TransformList[i];
             t->SetRef(0);
        }
    }

    inline void RemoveWithRefsZero()
    {
        for(int i = m_TransformList.size()-1; i >-1; i--)
        {
             std::shared_ptr<WorldGLTransform>t = m_TransformList[i];
             if(t->GetRefs() == 0)
             {
                m_TransformList.erase(m_TransformList.begin() + i);
             }
        }
    }

    inline void Remove(GeoProjection from, GeoProjection to)
    {
        std::shared_ptr<WorldGLTransform> r = Get(from, to);
        for(int i = 0; i < m_TransformList.size(); i++)
        {
            std::shared_ptr<WorldGLTransform>t = m_TransformList[i];
            if(t == r)
            {
                if(t->RemoveRef())
                {
                    m_TransformList.erase(m_TransformList.begin() + i);
                    break;
                }
            }
        }
    }

    inline bool Add(GeoProjection from, GeoProjection to, int x = GLWORLDTRANSFORM_SCREENSIZE_X, int y = GLWORLDTRANSFORM_SCREENSIZE_Y)
    {
        std::shared_ptr<WorldGLTransform> t =Get(from,to);

        if(!t)
        {

            WorldGLTransform * t = new WorldGLTransform();
            t->Create(m_OpenGLCLManager,x,y,from,to);
            m_TransformList.push_back(std::shared_ptr<WorldGLTransform>(t));


            return true;
        }else {
            t->AddRef();
            return false;
        }
    }

    inline std::shared_ptr<WorldGLTransform> Get(GeoProjection from, GeoProjection to)
    {
        for(int i = 0; i < m_TransformList.size(); i++)
        {
            std::shared_ptr<WorldGLTransform>t = m_TransformList[i];
            if(t->GetProjectionTo().IsEqualTo(to) && t->GetProjectionFrom().IsEqualTo(from))
            {
                return t;
            }

        }

        return nullptr;


    }


    inline void Update(GeoProjection windowproj, std::vector<GeoProjection> LayerProjs, BoundingBox MapExtent)
    {

        std::vector<bool> TransformNeeded = {};
        for(size_t i = 0; i < m_TransformList.size(); i++){
            TransformNeeded.push_back(false);
        }

        //check with all of the transforms, do we still need them
        for(size_t i = 0; i < LayerProjs.size(); i++){

            bool found = false;
            for(size_t j = 0; j < m_TransformList.size(); j++)
            {
                if(m_TransformList[j]->GetProjectionTo() == LayerProjs[i]&& m_TransformList[j]->GetProjectionFrom() == windowproj )
                {
                    TransformNeeded[j] = true;
                    found = true;
                    break;
                }
            }
            if(!found)
            {
                Add(windowproj,LayerProjs[i]);
                TransformNeeded.push_back(true);
            }
        }


        //for all those that we need, udpate their extent if needed
        for(int i = m_TransformList.size()-1; i > -1; i--){
            if(TransformNeeded[i] == false)
            {
                m_TransformList.erase(m_TransformList.begin() +i);
            }
        }

        for(int i = m_TransformList.size()-1; i > -1; i--){
            m_TransformList[i]->UpdateFromWindowState(m_OpenGLCLManager,MapExtent);
        }

    }

};

#endif
#endif // MAPWIDGETCRSMANAGER_H
