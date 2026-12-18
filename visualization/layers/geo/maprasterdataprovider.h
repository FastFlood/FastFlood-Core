#ifndef RASTERDATAPROVIDER_H
#define RASTERDATAPROVIDER_H


#include "../math/triangleintersect.h"
#include "vector"
#include "../geospatial/map/map.h"
#include "../io/iogdal.h"
#include <iostream>
#include <thread>
#include <set>
#include <mutex>
#include <memory>
#include "math.h"

////
/// \brief The RasterDataProvider class
///
/// This class acts as an interface for a variety of raster data providers.
/// Implementations are included in this file
/// Memory-raster data provider
/// Disk-raster data provider
/// Timeseries-Raster data provider
/// Web-raster data provider
///
/// @see UILayer
///

#define MAX_BAND_HISTORY 4
#define RASTERDATAPROVIDER_SIZE_THRESHOLD_AUTOSTREAM 2500



enum RasterDataMode {
  MEMORY,
  STREAM
};

#define FH_RASTER_SAMPLE_NEAREST 0
#define FH_RASTER_SAMPLE_LINEAR 1

class RasterDataProvider
{
private:

    std::vector<std::string> m_FilesOrg;
    std::vector<std::string> m_Files;
    std::vector<std::string> m_Files2;
    GeoMapProps m_Props;
    RasterBandStats m_Stats;
    bool m_HasTime = false;
    int m_MinTime = 0;
    int m_MaxTime = 0;
    std::vector<int> m_Times;
    bool m_IsNative = false;
    bool m_IsOwned = false;
    bool m_IsFile = false;
    bool m_HasFile = false;
    bool m_HasData = false;
    bool m_IsDuo = false;
    bool m_IsMemoryMap = false;
    bool m_IsSaveAble = false;
    // the files whose pixels could not be read: said once, and not read again for every frame that draws them (the
    // same error would come back many times a second); shared by the copies of the provider
    struct FailedReads
    {
        std::mutex mutex;
        std::set<std::string> paths;
    };
    std::shared_ptr<FailedReads> m_FailedReads = std::make_shared<FailedReads>();
    inline bool ReadFailedBefore(const std::string & path) const
    {
        std::lock_guard<std::mutex> lock(m_FailedReads->mutex);
        return m_FailedReads->paths.count(path) > 0;
    }
    inline void ReadFailed(const std::string & path) const
    {
        std::lock_guard<std::mutex> lock(m_FailedReads->mutex);
        if(m_FailedReads->paths.insert(path).second)
        {
            FF_ERROR("Error while reading pixels from " + path +  " to update visualization: it is not drawn");
        }
    }


    std::vector<std::vector<GeoMapf *>> m_MMaps;

    std::vector<std::vector<RasterBandStats>> m_MBandStats;
    std::vector<std::vector<GeoMapProps>> m_MBandProps;

    std::vector<RasterBandStats> m_BandStats;
    std::vector<GeoMapProps> m_BandProps;

    std::vector<RasterBandStats> m_TBandStats;

private:

    inline bool SetAsDuo()
    {
        if(m_Props.bands == 1 && m_Files.size() > 1 && (m_Files.size() % 2 == 0))
        {
            //split files into two lists, so we have n/2 duos
            int lhalf =m_Files.size()/2;

            for(int i = lhalf; i < lhalf*2; i++)
            {
                m_Files2.push_back(m_Files[i]);
            }

            for(int i = m_Files.size() - 1; i > lhalf - 1; i--)
            {
                m_Files.erase(m_Files.begin() + i);
            }

            m_IsDuo = true;
            return true;
        }

        return false;
    }

    inline void RasterDataProviderInitFromMemList(std::vector<std::vector<GeoMapf *>> Maps, bool duo = false, bool own = false)
    {
        m_IsFile = false;
        m_IsOwned = own;
        m_IsNative = false;
        m_IsMemoryMap = true;


        //initiate the raster data source


        //check if we have any bands, and if it is a timeseries if they are consistent
        m_HasData = true;
        int n_bands = 0;

        for(int i = 0; i < Maps.size(); i++)
        {
            if(i == 0)
            {
                n_bands = Maps[i].size();
                if(n_bands == 0)
                {
                    FF_ERROR("error in adding maps: Zero bands in map add request!");
                    m_HasData = false;
                    break;
                }
                if(duo)
                {
                    if(n_bands != 2)
                    {
                        FF_ERROR("error in adding maps: Duo map does not have 2 bands!");
                        m_HasData = false;
                        break;
                    }
                }

                for(int j = 0; j < Maps[i].size(); j++)
                {
                    GeoMapProps p = Maps[i][j]->GetRasterProps();
                    p.band = 0;
                    p.bands = n_bands;
                    if(i == 0 && j == 0)
                    {
                        m_Props = p;
                    }else if(!(m_Props.equals(p)))
                    {
                        FF_ERROR("error in adding maps: Timeseries are not all of equal raster size!");
                        m_HasData = false;
                        break;
                    }
                }

            }else {
                if(!(n_bands == Maps[i].size()))
                {
                    FF_ERROR("error in adding maps: Timeseries are not all of equal band count!");
                    m_HasData = false;
                    break;
                }
            }
        }

        if(Maps.size() > 1)
        {
            m_HasTime = true;
            for(int i = 0; i < Maps.size(); i++)
            {
                m_Times.push_back(i);
            }
            m_MinTime = 0;
            m_MaxTime = Maps.size()-1;
        }else
        {
            m_HasTime = false;
        }

        if(m_HasData == false)
        {
            return;
        }

        if(duo)
        {
            m_IsDuo = true;
        }
        if(Maps.size() > 1)
        {
            m_HasTime = true;
        }

        m_MMaps = Maps;

        CalcMemBandProps();

    }

    inline void CalcMemBandProps()
    {
        m_MBandStats.clear();
        m_MBandProps.clear();
        m_TBandStats.clear();

        std::vector<std::vector<GeoMapf *>> Maps = m_MMaps;

        if(m_IsDuo)
        {
            double b1_tmin = 1e31;
            double b1_tmax = -1e31;
            double b1_mean = 0.0;
            double b1_stdev = 0.0;
            double n = Maps.size();


            double b2_tmin = 1e31;
            double b2_tmax = -1e31;
            double b2_mean = 0.0;
            double b2_stdev = 0.0;
            for(int i = 0; i < Maps.size(); i++)
            {
                RasterBandStats stats = Maps[i].at(0)->GetRasterBandStats();
                RasterBandStats stats2 = Maps[i].at(1)->GetRasterBandStats();
                std::vector<RasterBandStats> statsl;
                stats.band = 1;
                stats.band = 2;
                statsl.push_back(stats);
                statsl.push_back(stats2);
                m_MBandStats.push_back(statsl);

                std::vector<GeoMapProps> propsl;
                GeoMapProps props1 = Maps[i].at(0)->GetRasterProps();
                props1.band = 0;
                props1.bands = 2;
                GeoMapProps props2 = Maps[i].at(0)->GetRasterProps();
                props2.band = 1;
                props2.bands = 2;
                propsl.push_back(props1);
                propsl.push_back(props2);
                m_MBandProps.push_back(propsl);

                b1_tmax = std::max(b1_tmax,stats.max);
                b1_tmin = std::min(b1_tmin,stats.min);
                b2_tmax = std::max(b2_tmax,stats2.max);
                b2_tmin = std::min(b2_tmin,stats2.min);

                b1_mean += stats.mean;
                b1_stdev += stats.stdev;
                b2_mean += stats2.mean;
                b2_stdev += stats2.stdev;
            }

            b1_mean = b1_mean/n;
            b1_stdev = b1_stdev/n;

            b2_mean = b2_mean/n;
            b2_stdev = b2_stdev/n;

            RasterBandStats Tstats1;
            RasterBandStats Tstats2;

            Tstats1.max = b1_tmax;
            Tstats1.min = b1_tmin;
            Tstats1.mean = b1_mean;
            Tstats1.stdev = b1_stdev;

            Tstats2.max = b2_tmax;
            Tstats2.min = b2_tmin;
            Tstats2.mean = b2_mean;
            Tstats2.stdev = b2_stdev;

            m_TBandStats.push_back(Tstats1);
            m_TBandStats.push_back(Tstats2);

        }else
        {

            for(int i = 0; i < Maps.size(); i++)
            {
                std::vector<GeoMapProps> propsl;
                std::vector<RasterBandStats> statsl;
                for(int j = 0; j < m_Props.bands; j++)
                {
                    RasterBandStats stats = Maps[i].at(j)->GetRasterBandStats();
                    stats.band = j;
                    statsl.push_back(stats);

                    GeoMapProps props = Maps[i].at(j)->GetRasterProps();
                    props.band = j;
                    props.bands = m_Props.bands;
                    propsl.push_back(props);
                }
                m_MBandStats.push_back(statsl);
                m_MBandProps.push_back(propsl);
            }

            for(int j = 0; j < m_Props.bands; j++)
            {
                double b1_tmin = 1e31;
                double b1_tmax = -1e31;
                double b1_mean = 0.0;
                double b1_stdev = 0.0;
                double n = Maps.size();

                for(int i = 0; i < Maps.size(); i++)
                {
                    RasterBandStats stats = m_MBandStats[i].at(j);

                    b1_tmax = std::max(b1_tmax,stats.max);
                    b1_tmin = std::min(b1_tmin,stats.min);
                    b1_mean += stats.mean;
                    b1_stdev += stats.stdev;
                }

                b1_mean = b1_mean/n;
                b1_stdev = b1_stdev/n;
                RasterBandStats Tstats1;

                Tstats1.max = b1_tmax;
                Tstats1.min = b1_tmin;
                Tstats1.mean = b1_mean;
                Tstats1.stdev = b1_stdev;

                m_TBandStats.push_back(Tstats1);
            }
        }

        m_Stats = m_MBandStats.at(0).at(0);
    }

    inline void RasterDataProviderInitFromFileList(std::vector<std::string> file_paths, bool duo = false)
    {

        m_IsFile = true;
        m_IsOwned = true;
        m_IsNative = false;

        //initiate the raster data source

        if(file_paths.size() > 0)
        {
            GeoMapProps p = readRasterProps(file_paths.at(0));
            if(p.can_be_read)
            {
                m_HasData = true;

                m_Props = p;
                m_Stats = readRasterStats(file_paths.at(0));
                m_BandProps.push_back(p);
                m_BandStats.push_back(m_Stats);

                for(int i = 0; i < file_paths.size(); i++)
                {
                    GeoMapProps p_i = readRasterProps(file_paths[i]);

                    //if this map can not be read, or the dimensions are not identical, then remove from list
                    if(!(p_i.can_be_read) || !(p_i.equals(p)))
                    {
                        file_paths.erase(file_paths.begin() + i);
                        i--;
                    }

                }

                m_IsSaveAble = true;
                m_FilesOrg = file_paths;
                m_Files = file_paths;

                if(duo)
                {
                    SetAsDuo();
                }

                {//construct the time values
                    if(file_paths.size() > 1)
                    {
                        m_HasTime = true;
                        int t_max = -2147483647;
                        int t_min = 2147483647;

                        for(int i = 0; i < file_paths.size(); i++)
                        {
                                std::string suffix = GetFileNameSuffix(file_paths[i]);
                                std::string name = GetFileNameBase(file_paths[i]);

                                //detect time as integer at end of file name
                                bool ok = false;
                                int t = StringToInt(suffix,&ok);
                                if(ok)
                                {
                                    for(int j= name.size()-1; j > -1; j--)
                                    {
                                        if(IsDigit(name[j]))
                                        {
                                            suffix.insert(suffix.begin(),name.at(j));
                                        }
                                    }
                                    bool ok2 = false;
                                    t = StringToInt(suffix,&ok2);
                                    if(!ok2)
                                    {
                                        t = i;
                                    }

                                //else simply set is as the index in the list
                                }else {
                                    t = i;
                                }
                                t_max = std::max(t,t_max);
                                t_min = std::min(t,t_min);

                                m_Times.push_back(t);
                        }
                        m_MaxTime = t_max;
                        m_MinTime = t_min;


                        //construct time-series stats
                        if(m_IsDuo)
                        {
                            double b1_tmin = 1e31;
                            double b1_tmax = -1e31;
                            double b1_mean = 0.0;
                            double b1_stdev = 0.0;
                            double n = m_Files.size();


                            double b2_tmin = 1e31;
                            double b2_tmax = -1e31;
                            double b2_mean = 0.0;
                            double b2_stdev = 0.0;
                            for(int i = 0; i < m_Files.size(); i++)
                            {
                                RasterBandStats stats = readRasterStats(m_Files[i]);
                                RasterBandStats stats2 = readRasterStats(m_Files2[i]);
                                b1_tmax = std::max(b1_tmax,stats.max);
                                b1_tmin = std::min(b1_tmin,stats.min);
                                b2_tmax = std::max(b2_tmax,stats2.max);
                                b2_tmin = std::min(b2_tmin,stats2.min);

                                b1_mean += stats.mean;
                                b1_stdev += stats.stdev;
                                b2_mean += stats2.mean;
                                b2_stdev += stats2.stdev;
                            }

                            b1_mean = b1_mean/n;
                            b1_stdev = b1_stdev/n;

                            b2_mean = b2_mean/n;
                            b2_stdev = b2_stdev/n;

                            RasterBandStats Tstats1;
                            RasterBandStats Tstats2;

                            Tstats1.max = b1_tmax;
                            Tstats1.min = b1_tmin;
                            Tstats1.mean = b1_mean;
                            Tstats1.stdev = b1_stdev;

                            Tstats2.max = b2_tmax;
                            Tstats2.min = b2_tmin;
                            Tstats2.mean = b2_mean;
                            Tstats2.stdev = b2_stdev;

                            m_TBandStats.push_back(Tstats1);
                            m_TBandStats.push_back(Tstats2);

                        }else
                        {

                            for(int j = 0; j < m_Props.bands; j++)
                            {
                                double b1_tmin = 1e31;
                                double b1_tmax = -1e31;
                                double b1_mean = 0.0;
                                double b1_stdev = 0.0;
                                double n = file_paths.size();

                                for(int i = 0; i < file_paths.size(); i++)
                                {
                                    RasterBandStats stats = readRasterStats(m_Files[i],j);
                                    b1_tmax = std::max(b1_tmax,stats.max);
                                    b1_tmin = std::min(b1_tmin,stats.min);

                                    b1_mean += stats.mean;
                                    b1_stdev += stats.stdev;
                                }

                                b1_mean = b1_mean/n;
                                b1_stdev = b1_stdev/n;
                                RasterBandStats Tstats1;

                                Tstats1.max = b1_tmax;
                                Tstats1.min = b1_tmin;
                                Tstats1.mean = b1_mean;
                                Tstats1.stdev = b1_stdev;

                                m_TBandStats.push_back(Tstats1);
                            }
                        }
                    }
                }
            }
        }

        //m_Stats = m_MBandStats.at(0).at(0);
    }

public:
    inline RasterDataProvider()
    {


    }

    inline RasterDataProvider(std::vector<std::string> file_paths, bool duo = false)
    {
       RasterDataProviderInitFromFileList(file_paths,duo);

    }

    inline RasterDataProvider(std::vector<std::vector<GeoMapf *>> Maps, bool duo = false, bool own = false)
    {
        RasterDataProviderInitFromMemList(Maps,duo,own);

    }

    inline bool SetInMemory()
    {
        if(!m_IsMemoryMap)
        {
            if(m_Files.size() > 0)
            {
                if(m_IsDuo)
                {
                    for(int i = 0; i < m_Files.size(); i++)
                    {
                        std::vector<GeoMapf *> Maps = readRasterList(m_Files[i]);
                        std::vector<GeoMapf *> Maps2 = readRasterList(m_Files2[i]);
                        for(int j = 0; j < Maps2.size(); j++)
                        {
                            Maps.push_back(Maps2[j]);
                        }
                        if(Maps.size() > 0)
                        {
                            if(Maps.at(0) != nullptr)
                            {
                                m_MMaps.push_back(Maps);
                                std::vector<GeoMapProps> props = readRasterListProps(m_Files[i]);
                                std::vector<GeoMapProps> props2=readRasterListProps(m_Files2[i]);
                                for(int j = 0; j < props2.size(); j++)
                                {
                                    props.push_back(props2[j]);
                                }

                                m_MBandProps.push_back(props);
                                std::vector<RasterBandStats> stats = readRasterListStats(m_Files[i]);
                                std::vector<RasterBandStats> stats2 = readRasterListStats(m_Files2[i]);
                                for(int j = 0; j < stats2.size(); j++)
                                {
                                    stats.push_back(stats2[j]);
                                }
                                m_MBandStats.push_back(stats);

                                m_IsMemoryMap = true;

                            }else {
                                break;
                            }
                        }else {
                            break;
                        }
                    }

                }else {

                    FF::cout << "set file in memory" << std::endl;
                    for(int i = 0; i < m_Files.size(); i++)
                    {
                        std::vector<GeoMapf *> Maps = readRasterList(m_Files[i]);
                        m_IsMemoryMap = false;

                        FF::cout << "file: "<< i << std::endl;
                        FF::cout << "bands: " << Maps.size() << std::endl;
                        if(Maps.size() > 0)
                        {
                            if(Maps.at(0) != nullptr)
                            {
                                m_MMaps.push_back(Maps);

                                FF::cout << "band props length: " << readRasterListProps(m_Files[i]).size() << std::endl;
                                FF::cout << "band stats length: " << readRasterListStats(m_Files[i]).size() << std::endl;
                                m_MBandProps.push_back(readRasterListProps(m_Files[i]));
                                m_MBandStats.push_back(readRasterListStats(m_Files[i]));

                                m_IsMemoryMap = true;

                            }else {
                                break;
                            }
                        }else {
                            break;
                        }
                    }

                }

            }

            if(!m_IsMemoryMap)
            {
                for(int i = 0; i < m_MMaps.size(); i++)
                {

                    for(int j = 0; j < m_MMaps[i].size(); j++)
                    {
                        if(m_MMaps[i].at(j) != nullptr)
                        {
                            delete m_MMaps[i].at(j);
                        }
                    }
                }
                m_MMaps.clear();

                m_MBandProps.clear();
                m_MBandStats.clear();

            }
        }
        return m_IsMemoryMap;
    }

    inline void DirectReplace(std::vector<std::vector<GeoMapf *>> data)
    {
        //we assume the map data is a perfect match for memory layout

        //copy data
        if(m_IsMemoryMap)
        {
            for(int i = 0; i < m_MMaps.size(); i++)
            {
                for(int j = 0; j < m_MMaps[i].size(); j++)
                {
                    if(i < data.size())
                    {
                        if(j < data[i].size())
                        {
                            //copy map properties
                            m_MMaps[i].at(j)->setcellSizeX(data[i].at(j)->cellSizeX());
                            m_MMaps[i].at(j)->setcellSizeY(data[i].at(j)->cellSizeY());
                            m_MMaps[i].at(j)->setnorth(data[i].at(j)->north());
                            m_MMaps[i].at(j)->setwest(data[i].at(j)->west());

                            //for now assume projection is the same
                            //m_MMaps[i].at(j)->setProjection(data[i].at(j)->projection());
                            m_MMaps[i].at(j)->setprojectionstring(data[i].at(j)->projectionstring());

                            for(int r = 0; r < m_MMaps[i].at(j)->nrRows(); r++)
                            {
                                for(int c = 0; c < m_MMaps[i].at(j)->nrCols(); c++)
                                {

                                    if(r < data[i].at(j)->nrRows())
                                    {
                                        if(c < data[i].at(j)->nrCols())
                                        {
                                            m_MMaps[i].at(j)->data[r][c] = data[i].at(j)->data[r][c];
                                        }
                                    }
                                }
                            }
                        }
                    }

                }
            }
        }
        //set coordinate system, band props, band stats

        CalcMemBandProps();
    }
    inline bool Exists()
    {
        return m_HasData;
    }

    inline bool IsFile()
    {
        return m_HasFile;
    }

    inline bool IsNative()
    {
        return m_IsNative;
    }
    inline bool IsSaveAble()
    {

        return m_IsSaveAble;
    }

    inline bool IsOwned()
    {

        return m_IsOwned;
    }

    inline bool IsMemoryMap()
    {
        return m_IsMemoryMap;
    }
    inline bool IsDuoMap()
    {
        return m_IsDuo;
    }

    inline bool IsEditable()
    {
        FF::cout << m_IsDuo << " " << m_HasTime << " " << m_IsMemoryMap << std::endl;
        if(!m_IsDuo && !m_HasTime && m_IsMemoryMap)
        {
            return true;
        }

        return false;
    }

    inline void Destroy()
    {
        if(m_IsMemoryMap && m_IsOwned)
        {
            for(int i = 0; i < m_MMaps.size(); i++)
            {

                for(int j = 0; j < m_MMaps[i].size(); j++)
                {
                    if(m_MMaps[i].at(j) != nullptr)
                    {
                        delete m_MMaps[i].at(j);
                    }
                }
            }
            m_MMaps.clear();
        }
    }

    inline int GetBandCount()
    {
        if(m_IsDuo)
        {
            return 2;
        }
        return m_Props.bands;
    }

    inline bool HasTime()
    {
        return m_HasTime;
    }
    inline std::vector<int> GetTimes()
    {
        return m_Times;
    }

    inline int GetMaxTime()
    {
        return m_MaxTime;
    }

    inline int GetMinTime()
    {
        return m_MinTime;
    }

    inline int GetClosestTimeIndex(float time)
    {
        if(!m_HasTime)
        {
            return 0;
        }

        int index = 0;
        float min_distance = 1e31;
        for(int i = 0; i < m_Times.size(); i++)
        {
            if(std::fabs(time - m_Times[i]) < min_distance)
            {
                min_distance = std::fabs(time - m_Times[i]);
                index = i;
            }
        }

        return index;

    }

    inline RasterBandStats GetTimeTotalBandStats(int band = 0)
    {
        return m_TBandStats.at(band);
    }

    inline void UpdateBandStats()
    {
        if(m_IsNative)
        {
            m_MBandStats.clear();
            m_TBandStats.clear();

            if(m_IsDuo)
            {
                double b1_tmin = 1e31;
                double b1_tmax = -1e31;
                double b1_mean = 0.0;
                double b1_stdev = 0.0;
                double n = m_MMaps.size();


                double b2_tmin = 1e31;
                double b2_tmax = -1e31;
                double b2_mean = 0.0;
                double b2_stdev = 0.0;
                for(int i = 0; i < m_MMaps.size(); i++)
                {
                    RasterBandStats stats = m_MMaps[i].at(0)->GetRasterBandStats();
                    RasterBandStats stats2 = m_MMaps[i].at(1)->GetRasterBandStats();
                    std::vector<RasterBandStats> statsl;
                    stats.band = 1;
                    stats.band = 2;
                    statsl.push_back(stats);
                    statsl.push_back(stats2);
                    m_MBandStats.push_back(statsl);
                    b1_tmax = std::max(b1_tmax,stats.max);
                    b1_tmin = std::min(b1_tmin,stats.min);
                    b2_tmax = std::max(b2_tmax,stats2.max);
                    b2_tmin = std::min(b2_tmin,stats2.min);

                    b1_mean += stats.mean;
                    b1_stdev += stats.stdev;
                    b2_mean += stats2.mean;
                    b2_stdev += stats2.stdev;
                }

                b1_mean = b1_mean/n;
                b1_stdev = b1_stdev/n;

                b2_mean = b2_mean/n;
                b2_stdev = b2_stdev/n;

                RasterBandStats Tstats1;
                RasterBandStats Tstats2;

                Tstats1.max = b1_tmax;
                Tstats1.min = b1_tmin;
                Tstats1.mean = b1_mean;
                Tstats1.stdev = b1_stdev;

                Tstats2.max = b2_tmax;
                Tstats2.min = b2_tmin;
                Tstats2.mean = b2_mean;
                Tstats2.stdev = b2_stdev;

                m_TBandStats.push_back(Tstats1);
                m_TBandStats.push_back(Tstats2);

            }else
            {

                for(int i = 0; i < m_MMaps.size(); i++)
                {
                    std::vector<RasterBandStats> statsl;
                    for(int j = 0; j < m_Props.bands; j++)
                    {
                        RasterBandStats stats = m_MMaps[i].at(j)->GetRasterBandStats();
                        stats.band = j;
                        statsl.push_back(stats);
                    }
                    m_MBandStats.push_back(statsl);
                }

                for(int j = 0; j < m_Props.bands; j++)
                {
                    double b1_tmin = 1e31;
                    double b1_tmax = -1e31;
                    double b1_mean = 0.0;
                    double b1_stdev = 0.0;
                    double n = m_MMaps.size();

                    for(int i = 0; i < m_MMaps.size(); i++)
                    {
                        RasterBandStats stats = m_MBandStats[i].at(j);

                        b1_tmax = std::max(b1_tmax,stats.max);
                        b1_tmin = std::min(b1_tmin,stats.min);
                        b1_mean += stats.mean;
                        b1_stdev += stats.stdev;
                    }

                    b1_mean = b1_mean/n;
                    b1_stdev = b1_stdev/n;
                    RasterBandStats Tstats1;

                    Tstats1.max = b1_tmax;
                    Tstats1.min = b1_tmin;
                    Tstats1.mean = b1_mean;
                    Tstats1.stdev = b1_stdev;

                    m_TBandStats.push_back(Tstats1);
                }
            }
        }

        m_Stats = m_MBandStats.at(0).at(0);
    }

    inline RasterBandStats GetBandStats(int band = 0, bool all_time = true)
    {
        if(m_HasTime && all_time)
        {
            return m_TBandStats.at(band);
        }
        if(band == 0)
        {
            return m_Stats;
        }else if(m_IsMemoryMap)
        {
            return m_MBandStats.at(0).at(band);

        }else {

            for(int i = 0; i < m_BandStats.size(); i++)
            {
                if(m_BandStats[i].band == band)
                {
                    return m_BandStats[i];
                }
            }
            RasterBandStats stats;

            if(m_IsDuo && band == 1)
            {
                stats = readRasterStats(m_Files2.at(0),0);
                stats.band = 1;
            }else {
                stats = readRasterStats(m_Files.at(0),band);
            }
            m_BandStats.insert(m_BandStats.begin(),stats);
            if(m_BandStats.size() > MAX_BAND_HISTORY)
            {
                m_BandStats.pop_back();
            }
            return stats;
        }
    }

    inline GeoMapProps GetBandProps(int band = 0)
    {
        if(band == 0)
        {
            return m_Props;
        }else if(m_IsMemoryMap)
        {
            return m_MBandProps.at(0).at(band);

        }else{

            for(int i = 0; i < m_BandStats.size(); i++)
            {
                if(m_BandProps[i].band == band)
                {
                    return m_BandProps[i];
                }
            }

            GeoMapProps props;

            if(m_IsDuo && band == 1)
            {
                props = readRasterProps(m_Files2.at(0),0);
                props.band = 1;
            }else {
                props = readRasterProps(m_Files.at(0),band);
            }

            m_BandProps.insert(m_BandProps.begin(),props);
            if(m_BandProps.size() > MAX_BAND_HISTORY)
            {
                m_BandProps.pop_back();
            }
            return props;
        }
    }

    inline std::vector<GeoMapf *> CopyMapListAtTime(int timeindex = 0)
    {
        std::vector<GeoMapf *> ret;
        if(m_IsMemoryMap)
        {
            for(int i = 0; i < m_MMaps.at(timeindex).size(); i++)
            {
                ret.push_back(m_MMaps.at(timeindex)[i]->GetCopy());
            }
            return ret;
        }else if(m_IsDuo)
        {
            GeoMapf * m1;
            GeoMapf * m2;

            if(rasterCanBeOpenedForReading(m_Files2.at(timeindex)) && rasterCanBeOpenedForReading(m_Files.at(timeindex)))
            {
                m1 = new GeoMapf(std::move(*readRaster(m_Files.at(timeindex))));
                m2 = new GeoMapf(std::move(*readRaster(m_Files2.at(timeindex))));
            }

            return {m1,m2};
        }else{

            if(rasterCanBeOpenedForReading(m_Files.at(timeindex)))
            {

                return readRasterList(m_Files.at(timeindex));
            }else {
                return {};
            }
        }
        return {};
    }

    inline GeoMapf * GetMemoryMap(int band = 0, int timeindex = 0)
    {
        return m_MMaps.at(timeindex).at(band);
    }

    inline double GetCellSizeX(int band = 0)
    {
        return GetBandProps(band).cellsizex;
    }

    inline double GetCellSizeY(int band = 0)
    {
        return GetBandProps(band).cellsizey;

    }
    inline int GetTotalSizeX(int band = 0)
    {
        return GetBandProps(band).sizex;
    }
    inline int GetTotalSizeY(int band = 0)
    {
        return GetBandProps(band).sizey;
    }

    inline int GetLineWithinRasterExtent(LSMVector2 pos1, LSMVector2 pos2, LSMVector2 &pos1fix, LSMVector2 &pos2fix, int band = 0)
    {
        double tsx = GetTotalSizeX(band);
        double tsy = GetTotalSizeY(band);
        double csx = GetCellSizeX(band);
        double csy = GetCellSizeY(band);

        float rx = m_Props.ulx;
        float ry = m_Props.uly;
        float rw = (tsx * csx);
        float rh = (tsy * csy);

        LSMVector2 p1;
        LSMVector2 p2;
        lineRectUnion(pos1.x,pos1.y,pos2.x,pos2.y, rx, ry, rw, rh, p1, p2);

        pos1fix = p1;
        pos2fix = p2;

        FF::cout << "csx: " << csx << " csy " << csy  << " p1: " << p1.x << ", " << p1.y << " p2: " << p2.x << ", "<< p2.y << std::endl;
        return std::max(1,(int)((std::fabs(((p1.x - p2.x)/csx)) +std::fabs((p1.y - p2.y)/csy))));

    }

    inline double GetValueAtLocation(LSMVector2 pos, int mode = FH_RASTER_SAMPLE_NEAREST, int band = 0, int timeindex = 0)
    {
        double tsx = GetTotalSizeX(band);
        double tsy = GetTotalSizeY(band);
        double csx = GetCellSizeX(band);
        double csy = GetCellSizeY(band);

        float rel_fracx = (pos.x - m_Props.ulx)/(tsx * csx);
        float rel_frac2y = (pos.y - m_Props.uly)/(tsy * csy);

        int px0 =  std::max(0,std::min(m_Props.sizex - 1,(int)(rel_fracx * float(m_Props.sizex))));
        int py0 =  std::max(0,std::min(m_Props.sizey - 1,(int)(rel_frac2y * float(m_Props.sizey))));

        float pixelx_relpos = std::max(0.0,std::min(1.0,std::fabs(((pos.x - m_Props.ulx) - (float)(px0) * m_Props.cellsizex)/m_Props.cellsizex)));
        float pixely_relpos = std::max(0.0,std::min(1.0,std::fabs(((pos.y - m_Props.uly) - (float)(py0) * m_Props.cellsizey)/m_Props.cellsizey)));

        double val = 0.0;

        //if outside of range, just return 0
        if(!(px0 > -1 && py0 > -1 && px0 < m_Props.sizex && py0 < m_Props.sizey))
        {
            return 0.0;
        }

        //if we are in the last row or column, we can not get a square of 4 cells for linear interpolation
        if((px0 == m_Props.sizex-1) || (py0 == m_Props.sizey-1))
        {
            mode =FH_RASTER_SAMPLE_NEAREST;
        }

        if(mode == FH_RASTER_SAMPLE_NEAREST)
        {
            if(m_IsMemoryMap)
            {
                val = m_MMaps.at(timeindex).at(band)->data[py0][px0];
            }else {

                std::string path;
                if(m_IsDuo && band > 0)
                {
                    path = m_Files2.at(timeindex);
                    band = 0;
                }else {
                    path = m_Files.at(timeindex);
                }

                MaskedRaster<float> raster_data(1, 1,0.0,0.0,1.0);
                std::shared_ptr<GeoMapf> temp = std::shared_ptr<GeoMapf>(new GeoMapf(std::move(raster_data),"",""));

                readRasterPixels(path,temp,px0,py0,1,1,band);
                val = temp->data[0][0];

            }
        }else if(mode == FH_RASTER_SAMPLE_LINEAR)
        {
            std::string path;
            if(m_IsDuo && band > 0)
            {
                path = m_Files2.at(timeindex);
                band = 0;
            }else {
                path = m_Files.at(timeindex);
            }
            MaskedRaster<float> raster_data(2,2,0.0,0.0,1.0);
            std::shared_ptr<GeoMapf> temp = std::shared_ptr<GeoMapf>(new GeoMapf(std::move(raster_data),"",""));


            readRasterPixels(path,temp,px0,py0,2,2,band);

            double val_avg = 0.0;
            double nval = 0.0;
            val_avg += pcr::isMV(temp->data[0][0])?0.0:temp->data[0][0];
            nval += pcr::isMV(temp->data[0][0])?0.0:1.0;
            val_avg += pcr::isMV(temp->data[0][1])?0.0:temp->data[0][1];
            nval += pcr::isMV(temp->data[0][1])?0.0:1.0;
            val_avg += pcr::isMV(temp->data[1][0])?0.0:temp->data[1][0];
            nval += pcr::isMV(temp->data[1][0])?0.0:1.0;
            val_avg += pcr::isMV(temp->data[1][1])?0.0:temp->data[1][1];
            nval += pcr::isMV(temp->data[1][1])?0.0:1.0;

            if(nval > 0)
            {
                for(int r= 0; r < 2; r++)
                {
                    for(int c= 0; c < 2; c++)
                    {
                        if(pcr::isMV(temp->data[r][c]))
                        {
                            temp->data[r][c] = val_avg/nval;
                        }

                    }
                }

                val = (1.0- pixely_relpos) * ((pixelx_relpos * temp->data[0][1]) + (1.0 - pixelx_relpos)*temp->data[0][0]) + pixely_relpos * ((pixelx_relpos * temp->data[1][1]) + (1.0 - pixelx_relpos)*temp->data[1][0]);

            }else {

                val = temp->data[0][0];
            }

        }

        return val;
    }

    // the window of whole cells of the data that covers an area: filled into the buffer raster at the resolution of the
    // data (the top-left data_cols x data_rows of the buffer, the exact cells, so the drawing can show the cells or
    // interpolate between them) or, when the window has more cells than the buffer, sampled into the whole buffer
    // (the nearest cell). Returns the extent of the window in the coordinates of the data (as the extent of a memory
    // map: west, east, north, south) and the size of the data in the buffer.
    struct BufferWindow
    {
        BoundingBox extent;
        int data_cols = 0;
        int data_rows = 0;
        double dx = 1.0;
        double dy = 1.0;
        bool ok = false;
    };

    inline BufferWindow FillWindowToRaster(BoundingBox b, std::shared_ptr<GeoMapf> raster, int band = 0, int timeindex = 0)
    {
        BufferWindow w;
        double csx = GetCellSizeX(band);
        double csy = GetCellSizeY(band);
        int nx = m_Props.sizex, ny = m_Props.sizey;
        if(nx < 1 || ny < 1 || csx == 0.0 || csy == 0.0 || !raster)
        {
            return w;
        }
        //the cells of the area (columns and rows of the data, partly covered cells included)
        double ca = (b.GetMinX() - m_Props.ulx)/csx, cb = (b.GetMaxX() - m_Props.ulx)/csx;
        double ra = (b.GetMinY() - m_Props.uly)/csy, rb = (b.GetMaxY() - m_Props.uly)/csy;
        int c0 = std::max(0,(int)(std::floor(std::min(ca,cb))));
        int c1 = std::min(nx,(int)(std::ceil(std::max(ca,cb))));
        int r0 = std::max(0,(int)(std::floor(std::min(ra,rb))));
        int r1 = std::min(ny,(int)(std::ceil(std::max(ra,rb))));
        if(c1 <= c0 || r1 <= r0)
        {
            return w;
        }
        int wc = c1 - c0, wr = r1 - r0;
        int bc = raster->nrCols(), br = raster->nrRows();
        bool native = wc <= bc && wr <= br;
        w.data_cols = native? wc : bc;
        w.data_rows = native? wr : br;
        w.dx = csx * (double)(wc)/(double)(w.data_cols);
        w.dy = csy * (double)(wr)/(double)(w.data_rows);
        w.extent = BoundingBox(m_Props.ulx + c0 * csx,m_Props.ulx + c1 * csx,m_Props.uly + r0 * csy,m_Props.uly + r1 * csy);
        if(IsMemoryMap())
        {
            GeoMapf * m = GetMemoryMap(band,timeindex);
            if(m == nullptr)
            {
                return w;
            }
            //the nearest cell of the data for every cell of the buffer (the cells themselves when not zoomed out)
            for(int r = 0; r < w.data_rows; r++)
            {
                int sr = std::min(ny - 1,r0 + (int)(((double)(r) + 0.5) * wr/w.data_rows));
                for(int c = 0; c < w.data_cols; c++)
                {
                    int sc = std::min(nx - 1,c0 + (int)(((double)(c) + 0.5) * wc/w.data_cols));
                    raster->data[r][c] = m->data[sr][sc];
                }
            }
        }else
        {
            if(m_Files.size() <= (size_t)(timeindex))
            {
                return w;
            }
            std::string path;
            int fband = band;
            if(m_IsDuo && band > 0)
            {
                path = m_Files2.at(timeindex);
                fband = 0;
            }else
            {
                path = m_Files.at(timeindex);
            }
            //read into a raster of the size of the data in the buffer (GDAL takes the nearest cell), then copy
            if(ReadFailedBefore(path))
            {
                return w;
            }
            std::shared_ptr<GeoMapf> tmp(new GeoMapf(nullptr,w.data_cols,w.data_rows,0,0,1,1,""));
            try
            {
                readRasterPixels(path,tmp,c0,r0,wc,wr,fband);
            }catch(...)
            {
                ReadFailed(path);
                return w;
            }
            for(int r = 0; r < w.data_rows; r++)
            {
                for(int c = 0; c < w.data_cols; c++)
                {
                    raster->data[r][c] = tmp->data[r][c];
                }
            }
        }
        w.ok = true;
        return w;
    }

    inline void FillValuesToRaster(BoundingBox b, std::shared_ptr<GeoMapf> raster,  int band = 0, int timeindex = 0)
    {

        double tsx = GetTotalSizeX(band);
        double tsy = GetTotalSizeY(band);
        double csx = GetCellSizeX(band);
        double csy = GetCellSizeY(band);
        float rel_fracx = (b.GetMinX() - m_Props.ulx)/(tsx * csx);
        float rel_fracy = (b.GetMinY() - m_Props.uly)/(tsy * csy);
        float rel_frac2x = (b.GetMaxX() - m_Props.ulx)/(tsx * csx);
        float rel_frac2y = (b.GetMaxY() - m_Props.uly)/(tsy * csy);


        int px0 =  std::max(0,std::min(m_Props.sizex - 1,(int)(rel_fracx * float(m_Props.sizex))));
        int py0 =  std::max(0,std::min(m_Props.sizey - 1,(int)(rel_frac2y * float(m_Props.sizey))));

        int pxcount = std::max(0,std::min(m_Props.sizex - 1 - px0,(int)(rel_frac2x * float(m_Props.sizex) - px0)));
        int pycount = std::max(0,std::min(m_Props.sizey - 1 - py0,(int)(rel_fracy * float(m_Props.sizey) - py0)));

        if(IsMemoryMap())
        {
            GeoMapf * m = GetMemoryMap(band,timeindex);

            if(m != nullptr)
            {
                if(false)
                {
                    //get in the same way, points from the memory stored map
                    std::thread t([px0,py0,m,pxcount,band,pycount,raster]()
                    {
                           readRasterPixelsMem(m,raster,px0,py0,pxcount,pycount);
                    });

                    t.join();
                }else
                {
                     readRasterPixelsMem(m,raster,px0,py0,pxcount,pycount);
                }
            }

        }else
        {
            if(m_Files.size() >  timeindex)
            {
                std::string path;
                if(m_IsDuo && band > 0)
                {
                    path = m_Files2.at(timeindex);
                    band = 0;
                }else {
                    path = m_Files.at(timeindex);
                }

                if(false)
                {

                    //do the rewriting on a thread
                    std::thread t([px0,py0,pxcount,band,pycount,path,raster]()
                    {
                        try
                        {
                            readRasterPixels(path,raster,px0,py0,pxcount,pycount,band);
                        }catch(...)
                        {
                            FF_ERROR("Error while reading pixels from " + path +  " to update visualization");
                        }
                    });

                    t.join();
                }else if(!ReadFailedBefore(path))
                {
                    try
                    {
                        readRasterPixels(path,raster,px0,py0,pxcount,pycount,band);
                    }catch(...)
                    {
                        ReadFailed(path);
                    }

                }

            }else {

            }
        }

    }


    inline BoundingBox GetBoundingBox()
    {
        return BoundingBox(m_Props.ulx,m_Props.ulx + (double)(m_Props.sizex) * m_Props.cellsizex,m_Props.uly,m_Props.uly + (double)(m_Props.sizey) * m_Props.cellsizey);
    }

    inline GeoProjection GetProjection()
    {
        return GeoProjection::FromString(m_Props.projection);

    }

    inline bool IsLDD()
    {
        return m_Props.is_ldd;
    }


    inline std::string GetFilePathAtTime(int t)
    {
        if(m_IsFile)
        {
            if(m_Files.size() > 0)
            {
                return m_Files.at(0);
            }
        }
        return "";
    }
    inline const std::vector<std::string> & GetFiles() const { return m_Files; }

    inline std::vector<double> GetTimeSeries(LSMVector2 loc, int band = 0)
    {
        std::vector<double> ret;

        if(m_HasTime)
        {
            for(int i = 0; i < m_Times.size(); i++)
            {
                ret.push_back(GetValueAtLocation(loc,FH_RASTER_SAMPLE_NEAREST, band, i));
            }

        }

        return ret;
    }


};




#endif // RASTERDATAPROVIDER_H
