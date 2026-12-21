#ifndef DOWNLOAD_H
#define DOWNLOAD_H

#if FF_HAS_CURL
#include "curl/curl.h"
#include "../common/ffrunasync.h"
#endif

#include <optional>
#include <mutex>
#include <future>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>
#include <memory>
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../common/threading/background.h"

// downloads of many files at once (the curl multi interface), shared by the functions below
//  - a dead or stalled connection fails after a while instead of holding the run forever: no connection within
//    CONNECT_S, or not a byte for STALL_S, ends that transfer, and it is tried again (ATTEMPTS in all, with a pause that
//    grows in between); the log says so
//  - a busy server (408, 429, 5xx) is tried again too; any other answer, also 4xx, is the answer (the callers read it)
//  - every attempt starts with empty data: a partial answer is never glued to the next one
//  - the program closing ends the downloads
namespace fhdownload
{
    constexpr int  ATTEMPTS  = 4;
    constexpr long CONNECT_S = 20;
    constexpr long STALL_S   = 45;

    struct Options
    {
        long timeout_s = 1000;                  // the whole transfer at most (a large file on a slow connection)
        const char * user_agent = nullptr;
    };

    inline std::size_t Append(char * in, std::size_t size, std::size_t num, void * out)
    {
        static_cast<std::string *>(out)->append(in,size * num);
        return size * num;
    }

    // whether a transfer that ended like this is worth another attempt
    inline bool TryAgain(CURLcode rc, long status)
    {
        if(rc != CURLE_OK)
        {
            return rc != CURLE_UNSUPPORTED_PROTOCOL && rc != CURLE_URL_MALFORMAT && rc != CURLE_WRITE_ERROR;
        }
        return status == 408 || status == 429 || status >= 500;
    }

    // waits seconds, or less when the program closes
    inline void Pause(int seconds)
    {
        for(int i = 0; i < seconds * 10 && !FHBackgroundStopping(); i++)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    // the answers to urls[first, last) (with the body posts[i] as a POST when there is one), in their order; nullopt
    // for the ones that failed every attempt
    inline std::vector<std::optional<std::string>> Range(const std::vector<std::string> & urls, const std::vector<std::string> & posts, size_t first, size_t last, const Options & o = {})
    {
        enum State : char { PENDING, OK, FAILED };
        const size_t n = last - first;
        std::vector<std::string> data(n);
        std::vector<State> state(n,PENDING);
        std::vector<std::string> why(n);            // what went wrong with each one, the last time
        for(int attempt = 1; attempt <= ATTEMPTS && !FHBackgroundStopping(); attempt++)
        {
            CURLM * multi = curl_multi_init();
            if(multi == nullptr)
            {
                break;
            }
            std::vector<CURL *> handles;
            for(size_t i = 0; i < n; i++)
            {
                if(state[i] != PENDING)
                {
                    continue;
                }
                CURL * c = curl_easy_init();
                if(c == nullptr)
                {
                    continue;
                }
                const std::string & url = urls[first + i];
                const std::string * body = first + i < posts.size() && !posts[first + i].empty()? &posts[first + i] : nullptr;
                data[i].clear();
                FF::cout << "Download url: " << url << std::endl;
                curl_easy_setopt(c,CURLOPT_URL,url.c_str());
                curl_easy_setopt(c,CURLOPT_PRIVATE,reinterpret_cast<void *>(static_cast<std::uintptr_t>(i)));
                curl_easy_setopt(c,CURLOPT_FOLLOWLOCATION,1L);
                curl_easy_setopt(c,CURLOPT_SSL_VERIFYPEER,0L);
                curl_easy_setopt(c,CURLOPT_TIMEOUT,o.timeout_s);
                curl_easy_setopt(c,CURLOPT_CONNECTTIMEOUT,CONNECT_S);
                curl_easy_setopt(c,CURLOPT_LOW_SPEED_LIMIT,1L);
                curl_easy_setopt(c,CURLOPT_LOW_SPEED_TIME,STALL_S);
                if(o.user_agent != nullptr)
                {
                    curl_easy_setopt(c,CURLOPT_USERAGENT,o.user_agent);
                }
                if(body != nullptr)
                {
                    curl_easy_setopt(c,CURLOPT_POSTFIELDS,body->data());
                    curl_easy_setopt(c,CURLOPT_POSTFIELDSIZE,(long)(body->size()));
                }
                curl_easy_setopt(c,CURLOPT_WRITEFUNCTION,Append);
                curl_easy_setopt(c,CURLOPT_WRITEDATA,&data[i]);
                curl_multi_add_handle(multi,c);
                handles.push_back(c);
            }

            int running = 1;
            while(running > 0 && !FHBackgroundStopping() && !FFRunStopped())
            {
                if(curl_multi_perform(multi,&running) != CURLM_OK)
                {
                    break;
                }
                if(running > 0 && curl_multi_poll(multi,nullptr,0,500,nullptr) != CURLM_OK)
                {
                    break;
                }
            }

            int left = 0;
            while(CURLMsg * m = curl_multi_info_read(multi,&left))
            {
                if(m->msg != CURLMSG_DONE)
                {
                    continue;
                }
                void * p = nullptr;
                long status = 0;
                curl_easy_getinfo(m->easy_handle,CURLINFO_PRIVATE,&p);
                curl_easy_getinfo(m->easy_handle,CURLINFO_RESPONSE_CODE,&status);
                const size_t i = static_cast<size_t>(reinterpret_cast<std::uintptr_t>(p));
                const CURLcode rc = m->data.result;
                if(!TryAgain(rc,status))
                {
                    state[i] = rc == CURLE_OK? OK : FAILED;
                }
                if(state[i] != OK)
                {
                    why[i] = rc != CURLE_OK? std::string(curl_easy_strerror(rc)) : "HTTP " + std::to_string(status);
                }
            }
            for(CURL * c : handles)
            {
                curl_multi_remove_handle(multi,c);
                curl_easy_cleanup(c);
            }
            curl_multi_cleanup(multi);

            size_t pending = 0;
            std::string reason;
            for(size_t i = 0; i < n; i++)
            {
                if(state[i] == PENDING && pending++ == 0) reason = why[i];
            }
            if(pending == 0)
            {
                break;
            }
            if(attempt < ATTEMPTS)
            {
                FF::coutI << "Download: " << pending << " of " << n << " not received (" << reason << "), again in " << 2 * attempt << " s" << std::endl;
                Pause(2 * attempt);
            }
        }

        std::vector<std::optional<std::string>> out(n);
        size_t failed = 0;
        std::string reason;
        for(size_t i = 0; i < n; i++)
        {
            if(state[i] == OK)
            {
                out[i] = std::move(data[i]);
            }else if(failed++ == 0)
            {
                reason = why[i].empty()? std::string("stopped") : why[i];
            }
        }
        if(failed > 0)
        {
            FF::coutI << "Download: " << failed << " of " << n << " failed (" << reason << ")" << std::endl;
        }
        return out;
    }

    // all of urls, chunk at a time; each chunk is given to done(index of its first url, its answers) as it comes in
    template<typename Done>
    inline void Chunks(const std::vector<std::string> & urls, const std::vector<std::string> & posts, size_t chunk, const Options & o, Done done)
    {
        chunk = std::max<size_t>(1,chunk);
        for(size_t first = 0; first < urls.size(); first += chunk)
        {
            size_t last = std::min(urls.size(),first + chunk);
            done(first,Range(urls,posts,first,last,o));
        }
    }
}

// the answers as text, in the order of the urls; nullopt for a failed one
template<typename T>
inline std::vector<std::optional<std::string>> DownloadFileStringAndWait(const std::vector<std::string> furls,const std::vector<std::string> json_post,T)
{
    return fhdownload::Range(furls,json_post,0,furls.size());
}

inline std::vector<GeoMapf*> GetRasterListFromByteArray(const std::string &ba, std::string format= "GTiff", std::string ext = ".tif")
{

    std::lock_guard<std::mutex> lock(vsimem_mutex);

    const char *pszFormat = format.data();
    GDALDriver *poDriver;
    poDriver = GetGDALDriverManager()->GetDriverByName(pszFormat);


    VSILFILE* fpMem = VSIFileFromMemBuffer (std::string("/vsimem/temp" + ext).c_str(), (GByte*) ba.data(), (vsi_l_offset) ba.size(), FALSE );
    VSIFCloseL(fpMem);


    std::vector<GeoMapf *> ret;


    GDALDataset *dataset = (GDALDataset *) GDALOpen( std::string("/vsimem/temp" + ext).c_str(), GA_ReadOnly );
    if(!dataset) {
        FF::cout << "Can not parse GDAL dataset from downloaded byte array"<<std::endl;
        return ret;
    }

    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        FF::cout << "GDAL dataset from downloaded byte array has no bands"<<std::endl;
        return ret;
    }

    double transformation[6];
    dataset->GetGeoTransform(transformation);
    const OGRSpatialReference * ref = dataset->GetSpatialRef();
    char * refc;
    if(ref != nullptr)
    {

        ref->exportToWkt(&refc);
    }

    std::string projection{dataset->GetProjectionRef()};


    for(int i = 0; i < nr_bands; i++)
    {

        // Read the first raster band.
        GDALRasterBand* band{dataset->GetRasterBand(i+1)};
        assert(band);

        int const nr_rows{band->GetYSize()};
        int const nr_cols{band->GetXSize()};
        double const west{transformation[0]};
        double const north{transformation[3]};
        double const cell_size{transformation[1]};
        double const cell_sizeY{transformation[5]};


        MaskedRaster<float> raster_data(nr_rows, nr_cols, north, west, cell_size, cell_sizeY);

        // All raster values are read into float. PCRaster value scales are not
        // taken into account.
        if(band->RasterIO(GF_Read, 0, 0, nr_cols, nr_rows, raster_data[0],
                nr_cols, nr_rows, GDT_Float32, 0, 0) != CE_None) {
            FF::cout << "Issue reading band from GDAL dataset obtained from byte array"<<std::endl;
            return ret;
        }

        int hasNoDataValue{false};
        double noDataValue{band->GetNoDataValue(&hasNoDataValue)};
        if(hasNoDataValue) {
            raster_data.replace_with_mv(noDataValue);
        }

        //FF::cout << "map read from byte array " << nr_cols << " " << nr_rows << std::endl;
        ret.push_back(new GeoMapf(std::move(raster_data), projection, "Byte Array Memory",false));

        //FH_DEBUG_MSG("Map found, create map from data.");
    }


    GDALClose( (GDALDatasetH) dataset);
    VSIUnlink( std::string("/vsimem/temp" + ext).c_str() );


    return ret;

}

// a counter for names of in-memory files of their own: vector tiles are parsed on several threads at once
inline std::atomic<unsigned long long> g_pmtile_vsimem_counter{0};

inline ShapeFile * GetPMShapeFileFromByteArray(std::string &vectorData, std::string format= "PMTiles", std::string ext = ".pmtiles")
{
    if(vectorData.empty())
    {
        return nullptr;
    }

    // Open the vector data string using the VSI*L file API (a file name of its own: no lock is needed, so several
    // tiles are parsed at the same time)
    std::string vsiFilename = "/vsimem/pmtile_" + std::to_string(g_pmtile_vsimem_counter.fetch_add(1));
    VSIFCloseL(VSIFileFromMemBuffer(vsiFilename.c_str(),
                                    reinterpret_cast<GByte*>(vectorData.data()),
                                    vectorData.size(),
                                    false));

    // Open the in-memory vector data
    GDALDataset* vectorDataset = static_cast<GDALDataset*>(GDALOpenEx(vsiFilename.c_str(), GDAL_OF_VECTOR, nullptr, nullptr, nullptr));
    if (vectorDataset == nullptr) {
        // (once: without the PMTiles and MVT drivers every archive fails, and the models lose their rivers, roads and
        // buildings; wasm/README.md, "The libraries for WebAssembly")
        static std::once_flag no_tiles;
        if(GDALGetDriverByName("PMTiles") == nullptr || GDALGetDriverByName("MVT") == nullptr)
        {
            std::call_once(no_tiles,[](){ FF::coutE << "This GDAL has no PMTiles or MVT driver: the vector tiles (rivers, roads, buildings) can not be read" << std::endl; });
        }else
        {
            fprintf(stderr, "Failed to open vector dataset from memory.\n");
        }
        VSIUnlink(vsiFilename.c_str());
        return nullptr;
    }

    ShapeFile * ret = FromGDALDataset(vectorDataset);
    const OGRSpatialReference * ref = vectorDataset->GetLayerCount() > 0? vectorDataset->GetLayer(0)->GetSpatialRef() : nullptr;
    if(ref != nullptr)
    {
        ret->SetProjection(ref);
    }

    ret->GetAndCalcBoundingBox();


    // Clean up
    VSIUnlink(vsiFilename.c_str());
    GDALClose(vectorDataset);

    return ret;
}

inline std::vector<std::shared_ptr<GeoMapf>> GetRasterListFromByteArray(const std::vector<unsigned char> &ba, std::string format= "GTiff", std::string ext = ".tif")
{

    std::lock_guard<std::mutex> lock(vsimem_mutex);

    const char *pszFormat = format.data();
    GDALDriver *poDriver;
    poDriver = GetGDALDriverManager()->GetDriverByName(pszFormat);


    VSILFILE* fpMem = VSIFileFromMemBuffer (std::string("/vsimem/temp" + ext).c_str(), (GByte*) ba.data(), (vsi_l_offset) ba.size(), FALSE );
    VSIFCloseL(fpMem);


    std::vector<std::shared_ptr<GeoMapf>> ret;


    GDALDataset *dataset = (GDALDataset *) GDALOpen( std::string("/vsimem/temp" + ext).c_str(), GA_ReadOnly );
    if(!dataset) {
        FF::cout << "Can not parse GDAL dataset from downloaded byte array"<<std::endl;
        return ret;
    }

    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        FF::cout << "GDAL dataset from downloaded byte array has no bands"<<std::endl;
        return ret;
    }

    double transformation[6];
    dataset->GetGeoTransform(transformation);
    const OGRSpatialReference * ref = dataset->GetSpatialRef();
    char * refc;
    if(ref != nullptr)
    {

        ref->exportToWkt(&refc);
    }

    std::string projection{dataset->GetProjectionRef()};


    for(int i = 0; i < nr_bands; i++)
    {

        // Read the first raster band.
        GDALRasterBand* band{dataset->GetRasterBand(i+1)};
        assert(band);

        int const nr_rows{band->GetYSize()};
        int const nr_cols{band->GetXSize()};
        double const west{transformation[0]};
        double const north{transformation[3]};
        double const cell_size{transformation[1]};
        double const cell_sizeY{transformation[5]};


        MaskedRaster<float> raster_data(nr_rows, nr_cols, north, west, cell_size, cell_sizeY);

        // All raster values are read into float. PCRaster value scales are not
        // taken into account.
        if(band->RasterIO(GF_Read, 0, 0, nr_cols, nr_rows, raster_data[0],
                nr_cols, nr_rows, GDT_Float32, 0, 0) != CE_None) {
            FF::cout << "Issue reading band from GDAL dataset obtained from byte array"<<std::endl;
            return ret;
        }

        int hasNoDataValue{false};
        double noDataValue{band->GetNoDataValue(&hasNoDataValue)};
        if(hasNoDataValue) {
            raster_data.replace_with_mv(noDataValue);
        }

        //FF::cout << "map read from byte array " << nr_cols << " " << nr_rows << std::endl;
        ret.push_back(std::shared_ptr<GeoMapf>(new GeoMapf(std::move(raster_data), projection, "Byte Array Memory",false)));

        //FH_DEBUG_MSG("Map found, create map from data.");
    }


    GDALClose( (GDALDatasetH) dataset);
    VSIUnlink( std::string("/vsimem/temp" + ext).c_str() );


    return ret;

}

// the rasters of the answers (GeoTIFF), in the order of the urls; nullopt for a failed download or an answer that is
// not a raster
template<typename T>
inline std::vector<std::optional<std::vector<GeoMapf*>>> DownloadFilesGTIFFAndWait(const std::vector<std::string> & furls,const std::vector<std::string> &json_post,T)
{
    std::vector<std::optional<std::vector<GeoMapf*>>> ret;
    ret.reserve(furls.size());
    fhdownload::Chunks(furls,json_post,50,{},[&ret](size_t, std::vector<std::optional<std::string>> answers)
    {
        for(std::optional<std::string> & a : answers)
        {
            std::vector<GeoMapf *> bands;
            if(a)
            {
                bands = GetRasterListFromByteArray(*a);
            }
            if(bands.empty())
            {
                ret.push_back(std::nullopt);
            }else
            {
                ret.push_back(std::move(bands));
            }
        }
    });
    return ret;
}

// the files, multi at a time: every one that came in goes to f(its index, its bytes) right away; the result has nullopt
// for the ones that failed (and an empty entry for the others, whose bytes went to f)
template<typename T>
inline std::vector<std::optional<std::vector<unsigned char>>> DownloadFileBytesAndWait(const std::vector<std::string> & furls, int multi, const std::vector<std::string> &json_post,T f)
{
    std::vector<std::optional<std::vector<unsigned char>>> ret;
    ret.reserve(furls.size());
    fhdownload::Options o;
    o.user_agent = "FastFloodApp";
    fhdownload::Chunks(furls,json_post,(size_t)(std::max(1,multi)),o,[&ret,&f](size_t first, std::vector<std::optional<std::string>> answers)
    {
        for(size_t i = 0; i < answers.size(); i++)
        {
            if(!answers[i])
            {
                ret.push_back(std::nullopt);
                continue;
            }
            std::vector<unsigned char> data(answers[i]->begin(),answers[i]->end());
            f((int)(first + i),data);
            ret.push_back(std::vector<unsigned char>());
        }
    });
    return ret;
}

// the vector tiles (PMTiles, Mapbox vector tiles), in the order of the urls; nullopt for a failed download or an empty
// tile (no features, for example the sea)
template<typename T>
inline std::vector<std::optional<ShapeFile*>> DownloadFilesPMShapesAndWait(const std::vector<std::string> & furls,const std::vector<std::string> &,T)
{
    //the tiles of a chunk are parsed in the background, on all cores, while the next chunk downloads
    std::vector<std::future<std::vector<std::optional<ShapeFile*>>>> parsing;
    fhdownload::Chunks(furls,{},50,{},[&parsing](size_t, std::vector<std::optional<std::string>> answers)
    {
        auto data = std::make_shared<std::vector<std::optional<std::string>>>(std::move(answers));
        parsing.push_back(FFRunAsync([data]()
        {
            int n = (int)(data->size());
            std::vector<ShapeFile *> parsed((size_t)(n),nullptr);
            #pragma omp parallel for schedule(monotonic:dynamic,1)
            for(int i = 0; i < n; i++)
            {
                std::optional<std::string> & a = (*data)[(size_t)(i)];
                if(a && !a->empty())
                {
                    parsed[(size_t)(i)] = GetPMShapeFileFromByteArray(*a);
                }
            }
            std::vector<std::optional<ShapeFile*>> out;
            out.reserve((size_t)(n));
            for(ShapeFile * s : parsed)
            {
                if(s == nullptr) out.push_back(std::nullopt); else out.push_back(s);
            }
            return out;
        }));
    });

    //the chunks in their order
    std::vector<std::optional<ShapeFile*>> ret;
    ret.reserve(furls.size());
    for(auto & p : parsing)
    {
        std::vector<std::optional<ShapeFile*>> part = p.get();
        ret.insert(ret.end(),part.begin(),part.end());
    }
    return ret;
}

#endif // DOWNLOAD_H
