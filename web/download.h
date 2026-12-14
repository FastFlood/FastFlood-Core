#ifndef DOWNLOAD_H
#define DOWNLOAD_H

#if FF_HAS_CURL
#include "curl/curl.h"
#endif

#include <optional>
#include <future>
#include <atomic>
#include <string>
#include <vector>
#include <memory>
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
inline std::size_t DownloadFilesStringAndWait_InternalDatacallback(
            const char* in,
            std::size_t size,
            std::size_t num,
            std::string* out)
    {
        const std::size_t totalBytes(size * num);
        out->append(in, totalBytes);
        return totalBytes;
    }



template<typename T>
inline std::vector<std::optional<std::string>> DownloadFileStringAndWait(const std::vector<std::string> furls,const std::vector<std::string> json_post,T f)
{
    //first attempt

    std::vector<std::optional<std::string>> ret = {};

    int n_urls = furls.size();
    if(n_urls == 0)
    {
        return{};
    }


    std::vector<std::string> httpData;
    std::vector<bool> is_done;

    for(int i = 0; i< n_urls; i++)
    {

        httpData.push_back(std::string());
        is_done.push_back(false);
    }

    //multiple attempts for downloads
    int attempts = 0;
    bool to_do = true;
    while(to_do == true && attempts < 5)
    {
        attempts +=1;
        to_do = false;
        CURLMsg *msg; /* for picking up messages with the transfer status */
        int msgs_left; /* how many messages are left */

        std::vector<CURL *>handles;
        std::vector<long> httpcodes;
        CURLM *multi_handle;

        bool do_clean_error = false;
        /* Allocate one CURL handle per transfer */
        for(int i = 0; i< n_urls; i++)
        {
            if(is_done[i])
            {
                handles.push_back(nullptr);
                continue;
            }
            CURL * curl = curl_easy_init();
            if(curl == nullptr)
            {
                do_clean_error =true;
                break;
            }
            FF::cout << "Download url: " << furls[i].data() << std::endl;
            curl_easy_setopt(curl, CURLOPT_URL, furls[i].data());
            curl_easy_setopt(curl, CURLOPT_TIMEOUT, 10);
            curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
            curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, false);
            if(json_post[i].size() > 0)
            {
                curl_easy_setopt(curl, CURLOPT_POSTFIELDS,json_post[i].data());
                curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,json_post[i].size());
            }else
            {
                curl_easy_setopt(curl, CURLOPT_POST,0);
            }


            curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, DownloadFilesStringAndWait_InternalDatacallback);
            httpcodes.push_back(0);
            curl_easy_setopt(curl, CURLOPT_WRITEDATA, &httpData[i]);

            //curl_easy_perform(curl);
            //curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
            //curl_easy_cleanup(curl);

            handles.push_back(curl);

        }

        if(do_clean_error)
        {
            for(int i = 0; i < handles.size(); i++)
            {
                if(handles[i] != nullptr)
                {
                    curl_easy_cleanup(handles[i]);
                }
            }
            return {};
        }

        /* init a multi stack */
        multi_handle = curl_multi_init();

        /* add the individual transfers */
        for(int i = 0; i< n_urls; i++)
        {
            if(handles[i] != nullptr)
            {
                curl_multi_add_handle(multi_handle, handles[i]);
            }
        }

        int still_running = 1; /* keep number of running handles */

        while(still_running) {
            CURLMcode mc = curl_multi_perform(multi_handle, &still_running);

            if(still_running)
            {
              /* wait for activity, timeout or "nothing" */
              mc = curl_multi_poll(multi_handle, NULL, 0, 1000, NULL);
            }

            if(mc)
            {
              break;
            }
        }

        /* See how the transfers went */
        /* !checksrc! disable EQUALSNULL 1 */
        while((msg = curl_multi_info_read(multi_handle, &msgs_left)) != NULL) {
            if(msg->msg == CURLMSG_DONE) {
              int idx;

              /* Find out which handle this message is about */
              for(idx = 0; idx<n_urls; idx++) {
                int found = (msg->easy_handle == handles[idx]);
                if(msg->data.result == 0)
                {
                    is_done[idx] = true;

                }
                if(found)
                  break;
              }
              //printf("HTTP transfer completed with status %d\n", msg->data.result);
              //FF::cout << " data: "  << httpData[idx].size() <<std::endl;
            }else
            {
                int idx;

                /* Find out which handle this message is about */
                for(idx = 0; idx<n_urls; idx++) {
                  int found = (msg->easy_handle == handles[idx]);
                  if(found)
                    break;
                }
                //FF::cout << "Message for download " << idx << " " << msg->msg << std::endl;
            }
        }

        /* remove the transfers and cleanup the handles */
        for(int i = 0; i < n_urls; i++) {
            if(handles[i] != nullptr)
            {
                curl_multi_remove_handle(multi_handle, handles[i]);
                curl_easy_cleanup(handles[i]);
            }
        }

        curl_multi_cleanup(multi_handle);

        for(int i = 0; i< n_urls; i++)
        {
            if(!(is_done[i]))
            {
                to_do = true;
                break;
            }
        }
    }


    //parse all of the geotiff files that came in
    for(int i = 0; i< n_urls; i++)
    {
        if(!(is_done[i]))
        {
            ret.push_back( std::nullopt);
        }else
        {
            ret.push_back(httpData[i]);
        }
    }

    return ret;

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
        fprintf(stderr, "Failed to open vector dataset from memory.\n");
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

inline std::size_t DownloadFilesGTIFFAndWait_InternalDatacallback(
            const char* in,
            std::size_t size,
            std::size_t num,
            std::string* out)
    {
        const std::size_t totalBytes(size * num);
        out->append(in, totalBytes);
        return totalBytes;
    }


template<typename T>
inline std::vector<std::optional<std::vector<GeoMapf*>>> DownloadFilesGTIFFAndWait(const std::vector<std::string> & furls,const std::vector<std::string> &json_post,T f)
{
    //first attempt

    std::vector<std::optional<std::vector<GeoMapf*>>> ret = {};

    int CHUNK_SIZE = 50;
    int length_all = furls.size();
    int chunks = std::max(1,(length_all/CHUNK_SIZE)+1);

    for(int r = 0; r < chunks; r++)
    {
        std::vector<std::string> furls_i;
        std::vector<std::string> json_i;
        for(int j = r * CHUNK_SIZE; j < std::min(length_all,(r+1)*CHUNK_SIZE);j++)
        {
            furls_i.push_back(furls[j]);
            json_i.push_back(json_post[j]);
        }



        int n_urls = furls_i.size();
        if(n_urls == 0)
        {
            continue;
        }


        std::vector<std::string> httpData;
        std::vector<bool> is_done;

        for(int i = 0; i< n_urls; i++)
        {

            httpData.push_back(std::string());
            is_done.push_back(false);
        }

        //multiple attempts for downloads
        int attempts = 0;
        bool to_do = true;
        while(to_do == true && attempts < 5)
        {
            attempts +=1;
            to_do = false;
            CURLMsg *msg; /* for picking up messages with the transfer status */
            int msgs_left; /* how many messages are left */

            std::vector<CURL *>handles;
            std::vector<long> httpcodes;
            CURLM *multi_handle;

            bool do_clean_error = false;
            /* Allocate one CURL handle per transfer */
            for(int i = 0; i< n_urls; i++)
            {
                if(is_done[i])
                {
                    handles.push_back(nullptr);
                    continue;
                }
                CURL * curl = curl_easy_init();
                if(curl == nullptr)
                {
                    do_clean_error =true;
                    break;
                }
                FF::cout << "Download url: " << furls_i[i].data() << std::endl;
                curl_easy_setopt(curl, CURLOPT_URL, furls_i[i].data());
                curl_easy_setopt(curl, CURLOPT_TIMEOUT, 1000);
                curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
                curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, false);
                if(json_post[i].size() > 0)
                {
                    curl_easy_setopt(curl, CURLOPT_POSTFIELDS,json_i[i].data());
                    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,json_i[i].size());
                }else
                {
                    curl_easy_setopt(curl, CURLOPT_POST,0);
                }

                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, DownloadFilesGTIFFAndWait_InternalDatacallback);
                httpcodes.push_back(0);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &httpData[i]);

                //curl_easy_perform(curl);
                //curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
                //curl_easy_cleanup(curl);

                handles.push_back(curl);

            }

            if(do_clean_error)
            {
                for(int i = 0; i < handles.size(); i++)
                {
                    if(handles[i] != nullptr)
                    {
                        curl_easy_cleanup(handles[i]);
                    }
                }
                return {};
            }

            /* init a multi stack */
            multi_handle = curl_multi_init();

            /* add the individual transfers */
            for(int i = 0; i< n_urls; i++)
            {
                if(handles[i] != nullptr)
                {
                    curl_multi_add_handle(multi_handle, handles[i]);
                }
            }

            int still_running = 1; /* keep number of running handles */

            while(still_running) {
                CURLMcode mc = curl_multi_perform(multi_handle, &still_running);

                if(still_running)
                {
                  /* wait for activity, timeout or "nothing" */
                  mc = curl_multi_poll(multi_handle, NULL, 0, 60000, NULL);
                }

                if(mc)
                {
                  break;
                }
            }

            /* See how the transfers went */
            /* !checksrc! disable EQUALSNULL 1 */
            while((msg = curl_multi_info_read(multi_handle, &msgs_left)) != NULL) {
                if(msg->msg == CURLMSG_DONE) {
                  int idx;

                  /* Find out which handle this message is about */
                  for(idx = 0; idx<n_urls; idx++) {
                    int found = (msg->easy_handle == handles[idx]);
                    if(msg->data.result == 0)
                    {
                        is_done[idx] = true;

                    }
                    if(found)
                      break;
                  }
                  FF::cout << "HTTP transfer completed with status " <<  msg->data.result << std::endl;
                  //FF::cout << " data: "  << httpData[idx].size() <<std::endl;
                }else
                {
                    int idx;

                    /* Find out which handle this message is about */
                    for(idx = 0; idx<n_urls; idx++) {
                      int found = (msg->easy_handle == handles[idx]);
                      if(found)
                        break;
                    }
                    FF::cout << "Message for download " << idx << " " << msg->msg << std::endl;
                }
            }

            /* remove the transfers and cleanup the handles */
            for(int i = 0; i < n_urls; i++) {
                if(handles[i] != nullptr)
                {
                    curl_multi_remove_handle(multi_handle, handles[i]);
                    curl_easy_cleanup(handles[i]);
                }
            }

            curl_multi_cleanup(multi_handle);

            for(int i = 0; i< n_urls; i++)
            {
                if(!(is_done[i]))
                {
                    to_do = true;
                    break;
                }
            }
        }


        //parse all of the geotiff files that came in
        for(int i = 0; i< n_urls; i++)
        {
            if(!(is_done[i]))
            {
                ret.push_back( std::nullopt);
            }

            //get a byte pointer to the data
            std::vector<GeoMapf *> bands = GetRasterListFromByteArray(httpData[i]);

            if(bands.size() == 0)
            {
                ret.push_back( std::nullopt);
            }else
            {

                std::vector<GeoMapf*> append_data = {};

                for(int k = 0; k < bands.size(); k++)
                {
                    append_data.push_back(bands[k]);
                }
                ret.push_back(append_data);
            }
        }
    }



    return ret;

}

template<typename T>
std::vector<std::optional<std::vector<GeoMapf*>>> DownloadFilesGTIFFAndWaitSplit(const std::vector<std::string> & furls,const std::vector<std::string> &json_post,T f)
{

    return DownloadFilesGTIFFAndWait(furls,json_post,f);

}




inline std::size_t DownloadFileBytesAndWait_InternalDatacallback(
            const char* in,
            std::size_t size,
            std::size_t num,
            std::vector<unsigned char>* out)
    {
        const std::size_t totalBytes(size * num);
        for(int i = 0; i < totalBytes; i++)
        {
            //reinterpret cast from char to unsigned char
            out->push_back(*((unsigned char*)(&(in[i]))));
        }
        return totalBytes;
    }
template<typename T>
inline std::vector<std::optional<std::vector<unsigned char>>> DownloadFileBytesAndWait(const std::vector<std::string> & furls, int multi, const std::vector<std::string> &json_post,T f)
{
    //first attempt

    std::vector<std::optional<std::vector<unsigned char>>> ret = {};

    int CHUNK_SIZE = multi;
    int length_all = furls.size();
    int chunks = std::max(1,(length_all/CHUNK_SIZE)+1);

    int i_total = 0;

    for(int r = 0; r < chunks; r++)
    {
        std::vector<std::string> furls_i;
        std::vector<std::string> json_i;
        for(int j = r * CHUNK_SIZE; j < std::min(length_all,(r+1)*CHUNK_SIZE);j++)
        {
            furls_i.push_back(furls[j]);
            if(json_post.size() > 0)
            {
                json_i.push_back(json_post[j]);
            }
        }

        int n_urls = furls_i.size();
        if(n_urls == 0)
        {
            continue;
        }

        std::vector<std::vector<unsigned char>> httpData;
        std::vector<bool> is_done;

        for(int i = 0; i< n_urls; i++)
        {

            httpData.push_back(std::vector<unsigned char>());
            is_done.push_back(false);
        }

        //multiple attempts for downloads
        int attempts = 0;
        bool to_do = true;
        while(to_do == true && attempts < 5)
        {
            attempts +=1;
            to_do = false;
            CURLMsg *msg; /* for picking up messages with the transfer status */
            int msgs_left; /* how many messages are left */

            std::vector<CURL *>handles;
            std::vector<long> httpcodes;
            CURLM *multi_handle;

            bool do_clean_error = false;
            /* Allocate one CURL handle per transfer */
            for(int i = 0; i< n_urls; i++)
            {
                if(is_done[i])
                {
                    handles.push_back(nullptr);
                    continue;
                }
                CURL * curl = curl_easy_init();
                if(curl == nullptr)
                {
                    do_clean_error =true;
                    break;
                }
                FF::cout << "Download url: " << furls_i[i].data() << std::endl;
                curl_easy_setopt(curl, CURLOPT_URL, furls_i[i].data());
                curl_easy_setopt(curl, CURLOPT_TIMEOUT, 1000);
                curl_easy_setopt(curl, CURLOPT_USERAGENT, "FastFloodApp");
                curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
                curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, false);
                if(json_post.size() > 0)
                {
                    if(json_post[i].size() > 0)
                    {
                        curl_easy_setopt(curl, CURLOPT_POSTFIELDS,json_i[i].data());
                        curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,json_i[i].size());
                    }else
                    {
                        curl_easy_setopt(curl, CURLOPT_POST,0);
                    }
                }else
                {
                    curl_easy_setopt(curl, CURLOPT_POST,0);
                }

                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, DownloadFileBytesAndWait_InternalDatacallback);
                httpcodes.push_back(0);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &httpData[i]);

                //curl_easy_perform(curl);
                //curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
                //curl_easy_cleanup(curl);

                handles.push_back(curl);

            }

            if(do_clean_error)
            {
                for(int i = 0; i < handles.size(); i++)
                {
                    if(handles[i] != nullptr)
                    {
                        curl_easy_cleanup(handles[i]);
                    }
                }
                return {};
            }

            /* init a multi stack */
            multi_handle = curl_multi_init();

            /* add the individual transfers */
            for(int i = 0; i< n_urls; i++)
            {
                if(handles[i] != nullptr)
                {
                    curl_multi_add_handle(multi_handle, handles[i]);
                }
            }

            int still_running = 1; /* keep number of running handles */

            while(still_running) {
                CURLMcode mc = curl_multi_perform(multi_handle, &still_running);

                if(still_running)
                {
                  /* wait for activity, timeout or "nothing" */
                  mc = curl_multi_poll(multi_handle, NULL, 0, 60000, NULL);
                }

                if(mc)
                {
                  break;
                }
            }

            /* See how the transfers went */
            /* !checksrc! disable EQUALSNULL 1 */
            while((msg = curl_multi_info_read(multi_handle, &msgs_left)) != NULL) {
                if(msg->msg == CURLMSG_DONE) {
                  int idx;

                  /* Find out which handle this message is about */
                  for(idx = 0; idx<n_urls; idx++) {
                    int found = (msg->easy_handle == handles[idx]);
                    if(msg->data.result == 0)
                    {
                        is_done[idx] = true;

                    }
                    if(found)
                      break;
                  }
                  FF::cout << "HTTP transfer completed with status " <<  msg->data.result << std::endl;
                  //FF::cout << " data: "  << httpData[idx].size() <<std::endl;
                }else
                {
                    int idx;

                    /* Find out which handle this message is about */
                    for(idx = 0; idx<n_urls; idx++) {
                      int found = (msg->easy_handle == handles[idx]);
                      if(found)
                        break;
                    }
                    FF::cout << "Message for download " << idx << " " << msg->msg << std::endl;
                }
            }

            /* remove the transfers and cleanup the handles */
            for(int i = 0; i < n_urls; i++) {
                if(handles[i] != nullptr)
                {
                    curl_multi_remove_handle(multi_handle, handles[i]);
                    curl_easy_cleanup(handles[i]);
                }
            }

            curl_multi_cleanup(multi_handle);

            for(int i = 0; i< n_urls; i++)
            {
                if(!(is_done[i]))
                {
                    to_do = true;
                    break;
                }
            }
        }


        //parse all of the geotiff files that came in
        for(int i = 0; i< n_urls; i++)
        {
            if(!(is_done[i]))
            {
                ret.push_back( std::nullopt);
            }else
            {

                //get a byte pointer to the data
                std::vector<unsigned char> &data = (httpData[i]);
                f(i_total,data);

            }
            i_total++;

        }
    }



    return ret;

}



inline std::size_t DownloadFilesPMShapesAndWait_InternalDatacallback(
            const char* in,
            std::size_t size,
            std::size_t num,
            std::string* out)
    {
        const std::size_t totalBytes(size * num);
        out->append(in, totalBytes);
        return totalBytes;
    }


template<typename T>
inline std::vector<std::optional<ShapeFile*>> DownloadFilesPMShapesAndWait(const std::vector<std::string> & furls,const std::vector<std::string> &json_post,T f)
{
    //first attempt

    std::vector<std::optional<ShapeFile*>> ret = {};
    std::vector<std::future<std::vector<std::optional<ShapeFile*>>>> parsing;

    int CHUNK_SIZE = 50;
    int length_all = furls.size();
    int chunks = std::max(1,(length_all/CHUNK_SIZE)+1);

    for(int r = 0; r < chunks; r++)
    {
        std::vector<std::string> furls_i;
        std::vector<std::string> json_i;
        for(int j = r * CHUNK_SIZE; j < std::min(length_all,(r+1)*CHUNK_SIZE);j++)
        {
            furls_i.push_back(furls[j]);
            json_i.push_back(json_post[j]);
        }



        int n_urls = furls_i.size();
        if(n_urls == 0)
        {
            continue;
        }


        std::vector<std::string> httpData;
        std::vector<bool> is_done;

        for(int i = 0; i< n_urls; i++)
        {

            httpData.push_back(std::string());
            is_done.push_back(false);
        }

        //multiple attempts for downloads
        int attempts = 0;
        bool to_do = true;
        while(to_do == true && attempts < 5)
        {
            attempts +=1;
            to_do = false;
            CURLMsg *msg; /* for picking up messages with the transfer status */
            int msgs_left; /* how many messages are left */

            std::vector<CURL *>handles;
            std::vector<long> httpcodes;
            CURLM *multi_handle;

            bool do_clean_error = false;
            /* Allocate one CURL handle per transfer */
            for(int i = 0; i< n_urls; i++)
            {
                if(is_done[i])
                {
                    handles.push_back(nullptr);
                    continue;
                }
                CURL * curl = curl_easy_init();
                if(curl == nullptr)
                {
                    do_clean_error =true;
                    break;
                }
                FF::cout << "Download url: " << furls_i[i].data() << std::endl;
                curl_easy_setopt(curl, CURLOPT_URL, furls_i[i].data());
                curl_easy_setopt(curl, CURLOPT_POST, 0);
                curl_easy_setopt(curl, CURLOPT_TIMEOUT, 1000);
                curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
                curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, false);

                //curl_easy_setopt(curl, CURLOPT_POSTFIELDS,json_i[i].data());
                //curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,json_i[i].size());

                curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, DownloadFilesPMShapesAndWait_InternalDatacallback);
                httpcodes.push_back(0);
                curl_easy_setopt(curl, CURLOPT_WRITEDATA, &httpData[i]);

                //curl_easy_perform(curl);
                //curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &httpCode);
                //curl_easy_cleanup(curl);

                handles.push_back(curl);

            }

            if(do_clean_error)
            {
                for(int i = 0; i < handles.size(); i++)
                {
                    if(handles[i] != nullptr)
                    {
                        curl_easy_cleanup(handles[i]);
                    }
                }
                return {};
            }

            /* init a multi stack */
            multi_handle = curl_multi_init();

            /* add the individual transfers */
            for(int i = 0; i< n_urls; i++)
            {
                if(handles[i] != nullptr)
                {
                    curl_multi_add_handle(multi_handle, handles[i]);
                }
            }

            int still_running = 1; /* keep number of running handles */

            while(still_running) {
                CURLMcode mc = curl_multi_perform(multi_handle, &still_running);

                if(still_running)
                {
                  /* wait for activity, timeout or "nothing" */
                  mc = curl_multi_poll(multi_handle, NULL, 0, 60000, NULL);
                }

                if(mc)
                {
                  break;
                }
            }

            /* See how the transfers went */
            /* !checksrc! disable EQUALSNULL 1 */
            while((msg = curl_multi_info_read(multi_handle, &msgs_left)) != NULL) {
                if(msg->msg == CURLMSG_DONE) {
                  int idx;

                  /* Find out which handle this message is about */
                  for(idx = 0; idx<n_urls; idx++) {
                    int found = (msg->easy_handle == handles[idx]);
                    if(msg->data.result == 0)
                    {
                        is_done[idx] = true;

                    }
                    if(found)
                      break;
                  }
                  FF::cout << "HTTP transfer completed with status " <<  msg->data.result << std::endl;
                  //FF::cout << " data: "  << httpData[idx].size() <<std::endl;
                }else
                {
                    int idx;

                    /* Find out which handle this message is about */
                    for(idx = 0; idx<n_urls; idx++) {
                      int found = (msg->easy_handle == handles[idx]);
                      if(found)
                        break;
                    }
                    FF::cout << "Message for download " << idx << " " << msg->msg << std::endl;
                }
            }

            /* remove the transfers and cleanup the handles */
            for(int i = 0; i < n_urls; i++) {
                if(handles[i] != nullptr)
                {
                    curl_multi_remove_handle(multi_handle, handles[i]);
                    curl_easy_cleanup(handles[i]);
                }
            }

            curl_multi_cleanup(multi_handle);

            for(int i = 0; i< n_urls; i++)
            {
                if(!(is_done[i]))
                {
                    to_do = true;
                    break;
                }
            }
        }


        //parse the vector tiles of this chunk in the background, on all cores, while the next chunk downloads: one
        //entry per tile, in the order of the urls (the caller places the tiles by their index); a failed download or an
        //empty tile (no features, for example the sea) has none
        auto data = std::make_shared<std::vector<std::string>>(std::move(httpData));
        auto done = std::make_shared<std::vector<bool>>(is_done);
        parsing.push_back(std::async(std::launch::async,[data, done]()
        {
            int n = (int)(data->size());
            std::vector<ShapeFile *> parsed((size_t)(n),nullptr);
            #pragma omp parallel for schedule(monotonic:dynamic,1)
            for(int i = 0; i < n; i++)
            {
                if((*done)[(size_t)(i)] && !(*data)[(size_t)(i)].empty())
                {
                    parsed[(size_t)(i)] = GetPMShapeFileFromByteArray((*data)[(size_t)(i)]);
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
    }

    //the chunks in their order
    for(auto & f : parsing)
    {
        std::vector<std::optional<ShapeFile*>> part = f.get();
        ret.insert(ret.end(),part.begin(),part.end());
    }

    return ret;

}

template<typename T>
std::vector<std::optional<std::vector<GeoMapf*>>> DownloadFilesPMShapesAndWaitSplit(const std::vector<std::string> & furls,const std::vector<std::string> &json_post,T f)
{

    return DownloadFilesPMShapesAndWait(furls,json_post,f);

}



#endif // DOWNLOAD_H
