#ifndef RASTERLAYERBUFFER_H
#define RASTERLAYERBUFFER_H

#include "../common/defines.h"
#if FF_HAS_VISUAL

#define DEFAULT_SIZE_GPUDATABUFFER_X 2048
#define DEFAULT_SIZE_GPUDATABUFFER_Y 2048

#define RASTERGPUBUFFER_SIZE_THRESHOLD_AUTOSTREAM 2500
#define RASTERGPUBUFFER_SIZE_UPDATE 0.75f
#define RASTERGPUBUFFER_SIZE_EXTRABUFFER 1.2f

#include "../geospatial/map/map.h"
#include "../../gl/gltexture.h"
#include "../geospatial/shape/boundingbox.h"
#include "maprasterdataprovider.h"
#include "../../graphicsresourcemanager.h"
#include "../../fhissues.h"
#include <mutex>
#include <vector>
#include <algorithm>
#include <cmath>
#include "../util/interval.h"

//class that manages the opengl texture object
//and uploading the right data to it from the
//RasterDataProvider, if needed
class RasterGPUBuffer
{

    enum RasterGPUBufferMode {
      MEMORY,
      STREAM
    };

    RasterGPUBufferMode m_GPUBufferMode;

    std::shared_ptr<GeoMapf> m_BufferMap;

    int m_Band = 0;
    int m_Time = 0;
    std::mutex m_Mutex;
    std::shared_ptr<GLTexture> m_GLTexture;
    BoundingBox m_CurrentBufferExtent;
    Interval m_CurrentDataRange = Interval(0.0,1.0);
    // a raster read from its file as needed: the percentiles 0 to 100 of the values of the part that is loaded (about
    // the view), for the adaptive terrain view and a range that follows the view (empty: not known, or in memory)
    std::vector<float> m_ViewPercentiles;
    BoundingBox m_CurrentMapExtent = BoundingBox(0.0,1.0,0.0,1.0);
    int m_CurrentOriginalRows = 1;
    int m_CurrentOriginalCols = 1;
    double m_CurrentOriginalDX = 1.0;
    double m_CurrentOriginalDY = 1.0;
    float m_DataFracX = 1.0f;
    float m_DataFracY = 1.0f;
    // the window of the load that is not uploaded yet
    BoundingBox m_PendingExtent;
    int m_PendingCols = 1, m_PendingRows = 1;
    double m_PendingDX = 1.0, m_PendingDY = 1.0;

    std::atomic<bool> m_IsInitialized = false;
    bool m_IsLoading = false;
    bool m_IsDataLoadedReady= false;

    bool m_HasExtentToUpdate = false;
    BoundingBox m_BoundingBoxToUpdate; //potential future update pending

    BoundingBox m_BBLastLoading;

    std::mutex m_DataMutex;
    std::mutex m_DataSignalMutex;
    std::thread m_Thread;
public:

    inline RasterGPUBuffer()
    {
        m_GPUBufferMode = MEMORY;
    }

    inline ~RasterGPUBuffer()
    {
        //(the texture is freed by the resource manager)
        //a load that still runs uses this buffer: wait for it (destroying a running thread ends the program)
        if(m_Thread.joinable())
        {
            m_Thread.join();
        }
    }

    inline void Destroy()
    {
        if(m_IsInitialized)
        {

        }

    }
    inline BoundingBox GetCurrentBufferExtent()
    {

        return m_CurrentBufferExtent;
    }

    inline BoundingBox GetCurrentMapExtent()
    {

        return m_CurrentMapExtent;
    }

    inline Interval GetCurrentDataInterval(){
        return m_CurrentDataRange;
    }
    inline std::vector<float> GetViewPercentiles()
    {
        std::lock_guard<std::mutex> lock(m_DataSignalMutex);
        return m_ViewPercentiles;
    }
    // the percentiles of the values of a window of a map (data_rows x data_cols at the top left), from a sample
    static std::vector<float> WindowPercentiles(const GeoMapf * m, int rows, int cols)
    {
        std::vector<float> v;
        if(m == nullptr) return v;
        rows = std::min(rows,m->nrRows());
        cols = std::min(cols,m->nrCols());
        if(rows <= 0 || cols <= 0) return v;
        int step = std::max(1,(int)(std::sqrt((double)(rows) * cols/200000.0)));
        for(int r = 0; r < rows; r += step)
        {
            for(int c = 0; c < cols; c += step)
            {
                float x = m->data[r][c];
                if(!pcr::isMV(x) && std::isfinite(x)) v.push_back(x);
            }
        }
        if(v.size() < 16) return std::vector<float>();
        std::sort(v.begin(),v.end());
        std::vector<float> p(101);
        for(int k = 0; k <= 100; k++) p[k] = v[(size_t)((double)(k)/100.0 * (v.size() - 1))];
        return p;
    }

    // the cells of the data in the texture (the drawing shows these cells, or interpolates between them), and their size
    inline int GetCurrentOriginalCols() {return m_CurrentOriginalCols;}
    inline int GetCurrentOriginalRows() {return m_CurrentOriginalRows;}
    inline double GetCurrentOriginalDX() {return m_CurrentOriginalDX;}
    inline double GetCurrentOriginalDY() {return m_CurrentOriginalDY;}
    // the part of the texture with data (a streamed window at the resolution of the data fills the top left of it)
    inline float GetDataFracX() {return m_DataFracX;}
    inline float GetDataFracY() {return m_DataFracY;}

    inline bool IsOrGoingToBeApplicableForRegion(BoundingBox b)
    {
        if(m_HasExtentToUpdate)
        {
            BoundingBox temp = m_BBLastLoading;
            if(!temp.Contains(b) || b.GetArea() < 0.75 * temp.GetArea())
            {
                return false;
            }
            return true;
        }
        if(!m_CurrentBufferExtent.Contains(b) || b.GetArea() < 0.75 * m_CurrentBufferExtent.GetArea())
        {
            return false;
        }
        return true;
    }
    inline std::shared_ptr<GLTexture> GetGLTexture()
    {
        return m_GLTexture;

    }
    inline void InitializeTexture(BoundingBox screen, std::shared_ptr<RasterDataProvider> rasterdataprovider, std::shared_ptr<GraphicsResourceManager> rm, int band, int time, bool can_async)
    {
        //if already initialized, we first want to clear up things
        if(m_IsInitialized)
        {
            Destroy();
        }

        //decide what type of buffer to be
        GeoMapProps props = rasterdataprovider->GetBandProps(band);

        if(props.sizex <1 || props.sizey < 1)
        {
            return;
        }
        if(props.sizex < RASTERGPUBUFFER_SIZE_THRESHOLD_AUTOSTREAM && props.sizey < RASTERGPUBUFFER_SIZE_THRESHOLD_AUTOSTREAM && rasterdataprovider->IsMemoryMap())
        {
            m_GPUBufferMode = RasterGPUBufferMode::MEMORY;
        }else
        {
            m_GPUBufferMode = RasterGPUBufferMode::STREAM;
        }
        FF::cout << "Initialize raster gpu buffer "<< std::endl;
        //do we have a a Memory map? if so, we could do direct GPU texture
        if(m_GPUBufferMode == RasterGPUBufferMode::MEMORY)
        {
            GeoMapf * raster = (rasterdataprovider->GetMemoryMap(band,time));
            m_GLTexture = rm->GetTextureR32FromMap(raster);
            m_Band = band;
            m_Time = time;
            RasterBandStats s = rasterdataprovider->GetBandStats(band,time);
            GeoMapProps p = rasterdataprovider->GetBandProps();

            m_CurrentBufferExtent = BoundingBox(p.ulx,p.ulx + p.sizex * p.cellsizex,p.uly,p.uly + p.sizey * p.cellsizey);
            m_CurrentDataRange = Interval(s.min,s.max);
            m_CurrentMapExtent = BoundingBox(p.ulx,p.ulx + p.sizex * p.cellsizex,p.uly,p.uly + p.sizey * p.cellsizey);
            m_CurrentOriginalRows = raster->nrRows();
            m_CurrentOriginalCols = raster->nrCols();
            m_CurrentOriginalDX = raster->cellSizeX();
            m_CurrentOriginalDY = raster->cellSizeY();
        }else
        {
            m_GLTexture = rm->GetTextureR32FromSize(DEFAULT_SIZE_GPUDATABUFFER_X,DEFAULT_SIZE_GPUDATABUFFER_Y);
            m_BufferMap = std::shared_ptr<GeoMapf>(new GeoMapf(nullptr,DEFAULT_SIZE_GPUDATABUFFER_X,DEFAULT_SIZE_GPUDATABUFFER_Y,0,0,1,1,""));
            m_CurrentOriginalRows = 1;
            m_CurrentOriginalCols = 1;
            m_CurrentOriginalDX = 1.0;
            m_CurrentOriginalDY = 1.0;

        }
        //Initialize it, and we wont ever have to reset the gl texture

        //Otherwise, initialize the texture
        m_IsInitialized = true;

    }
    inline void UpdateTexture(BoundingBox screen, std::shared_ptr<RasterDataProvider> rasterdataprovider, std::shared_ptr<GraphicsResourceManager> rm, int band, int time = 0,bool can_async = true, bool forceupdate = false)
    {
        if(!rasterdataprovider->HasTime())
        {
            time = 0;
        }else
        {
            std::vector<int> ts = rasterdataprovider->GetTimes();
            time = std::max(0,std::min((int)(ts.size()-1),time));
        }
        //if not initialized
        if(!m_IsInitialized){
            InitializeTexture(screen,rasterdataprovider,rm,band,time,can_async);
        }

        //if not Direct GPU texture
        if(m_GPUBufferMode == RasterGPUBufferMode::STREAM)
        {

            //get bounding box of screen in this layer crs
            m_DataSignalMutex.lock();

            //if still loading, check this latest extent later
            if(m_IsLoading)
            {
                m_HasExtentToUpdate = true;
                m_BoundingBoxToUpdate = screen;

            //if data is done, upload to texture now and set
            }else if(m_IsDataLoadedReady)
            {
                //actually upload data to texture: the window of whole cells that was read, its cells and the part of
                //the texture they fill
                m_CurrentBufferExtent = m_PendingExtent;
                m_CurrentOriginalCols = m_PendingCols;
                m_CurrentOriginalRows = m_PendingRows;
                m_CurrentOriginalDX = m_PendingDX;
                m_CurrentOriginalDY = m_PendingDY;
                m_DataFracX = (float)(m_PendingCols)/(float)(std::max(1,m_BufferMap->nrCols()));
                m_DataFracY = (float)(m_PendingRows)/(float)(std::max(1,m_BufferMap->nrRows()));

                m_GLTexture->Update2DFromMap(&(m_BufferMap->data));

                m_IsDataLoadedReady = false;
                if(m_Thread.joinable())
                {
                    m_Thread.join();
                }
            }else
            {
            }


            BoundingBox targetr = m_BoundingBoxToUpdate;
            bool do_startthread =false;

            //if(m_HasExtentToUpdate)
            //{
            //    do_startthread=true;
            //    m_HasExtentToUpdate = false;
            //}

            if(!do_startthread && !m_IsLoading && !m_IsDataLoadedReady)
            {
                if(forceupdate || (!m_CurrentBufferExtent.Contains(screen) || (screen.GetArea() > 1.25 * m_CurrentBufferExtent.GetArea() || screen.GetArea() < 0.75 * m_CurrentBufferExtent.GetArea())))
                {
                    targetr = screen;
                    do_startthread=true;
                }
            }


            m_DataSignalMutex.unlock();


            if(do_startthread)
            {

                m_DataSignalMutex.lock();

                m_IsLoading = true;

                targetr.Scale(RASTERGPUBUFFER_SIZE_EXTRABUFFER);
                m_BBLastLoading = targetr;

                m_DataSignalMutex.unlock();

                //(a finished load that was not joined yet)
                if(m_Thread.joinable())
                {
                    m_Thread.join();
                }
                m_Thread = std::thread([this,targetr,band,time,rasterdataprovider](){

                    m_DataMutex.lock();

                    //reading can fail (a file or server that is gone): reported, the layer keeps what it shows
                    RasterBandStats s;
                    GeoMapProps p;
                    RasterDataProvider::BufferWindow win;
                    try
                    {
                        win = rasterdataprovider->FillWindowToRaster(targetr,m_BufferMap,band,time);
                        s = rasterdataprovider->GetBandStats(band,time);
                        p = rasterdataprovider->GetBandProps();
                    }catch(const std::exception & e)
                    {
                        FHReportIssue(2,"data","A raster layer could not be read",e.what());
                        m_DataSignalMutex.lock();
                        m_IsLoading = false;
                        m_IsDataLoadedReady = false;
                        m_DataSignalMutex.unlock();
                        m_DataMutex.unlock();
                        return;
                    }catch(...)
                    {
                        FHReportIssue(2,"data","A raster layer could not be read","");
                        m_DataSignalMutex.lock();
                        m_IsLoading = false;
                        m_IsDataLoadedReady = false;
                        m_DataSignalMutex.unlock();
                        m_DataMutex.unlock();
                        return;
                    }

                    m_DataSignalMutex.lock();

                    //(nothing of the data in the area: the texture keeps what it shows)
                    if(!win.ok)
                    {
                        m_IsLoading = false;
                        m_IsDataLoadedReady = false;
                        m_DataSignalMutex.unlock();
                        m_DataMutex.unlock();
                        return;
                    }
                    m_BBLastLoading = targetr;
                    m_PendingExtent = win.extent;
                    m_PendingCols = win.data_cols;
                    m_PendingRows = win.data_rows;
                    m_PendingDX = win.dx;
                    m_PendingDY = win.dy;

                    m_IsLoading = false;
                    m_IsDataLoadedReady = true;

                    m_CurrentDataRange = Interval(s.min,s.max);
                    m_ViewPercentiles = WindowPercentiles(m_BufferMap.get(),win.data_rows,win.data_cols);

                    m_CurrentMapExtent = BoundingBox(p.ulx,p.ulx + p.sizex * p.cellsizex,p.uly,p.uly + p.sizey * p.cellsizey);
                    m_Band = band;
                    m_Time = time;

                    m_DataSignalMutex.unlock();
                    m_DataMutex.unlock();

                });

                if(!can_async)
                {
                    if(m_Thread.joinable())
                    {
                        m_Thread.join();
                    }
                }
            }
        }else
        {
            if(forceupdate || (band != m_Band || time != m_Time))
            {
                m_GLTexture->Update2DFromMap(&(rasterdataprovider->GetMemoryMap(band,time)->data));
            }
        }
    }

};



inline std::shared_ptr<RasterGPUBuffer> GetBestBuffer(const std::vector<std::shared_ptr<RasterGPUBuffer>> & buffers, BoundingBox target)
{
    double overlap = 0.0;
    std::shared_ptr<RasterGPUBuffer> ret = nullptr;

    //FF::cout << "buffers " << buffers.size() << std::endl;
    for(int i = 0; i < buffers.size(); i++)
    {
        //FF::cout << "target: " << target.GetMinX() << " " << target.GetMaxX() << " " << target.GetMinY() << " " << target.GetMaxY() << std::endl;
        //FF::cout << "buffer: " << buffers[i]->GetCurrentBufferExtent().GetMinX() << " " << buffers[i]->GetCurrentBufferExtent().GetMaxX() << " " << buffers[i]->GetCurrentBufferExtent().GetMinY() << " " << buffers[i]->GetCurrentBufferExtent().GetMaxY() << std::endl;

        double area = target.OverlapArea(buffers[i]->GetCurrentBufferExtent());
        if(area > overlap)
        {
            overlap = area;
            ret = buffers[i];
        }
    }

    return ret;

}

#endif

#endif // RASTERLAYERBUFFER_H
