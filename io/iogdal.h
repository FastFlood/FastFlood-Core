#ifndef IOGDAL_H
#define IOGDAL_H

#include "../common/defines.h"
#include "../geospatial/genericcrs.h"
#include "filesystem"

#if FF_HAS_GDAL
#include "gdal.h"
#include "gdal_priv.h"
#include "cpl_string.h"
#include "cpl_conv.h"
#include "cpl_vsi.h"
#include "ogr_api.h"
#include "ogrsf_frmts.h"
#include "../geospatial/geoprojection.h"
#include "../geospatial/geocoordtransform.h"
#include "cpl_vsi.h"
#include "../common/defines.h"
#include <thread>
#include "gdalwarper.h"
#include "gdal_alg.h"
#include "gdal_utils.h"
#endif

#include "../geospatial/map/map.h"

#if FF_HAS_GDAL
inline static bool PreInitializeGDAL(std::string working_path)
{

    //this is a bit of a nasty solution to a problem I have with the
    //PROJ library which is used by gdal for spatial reference data
    //this library requires proj.db, a file with all CRC systems
    //however, to find it it wants to use the environment variable
    //It does not seem to work when using any other trick (setting gdal config, etc..)
    //perhaps because the PROJ_LIB is not dynamically linked? idk..

    /*std::string projlibdir = qEnvironmentVariable("PROJ_LIB");
    FH_DEBUG_MSG("environment variable PROJ_LIB " + projlibdir);

    bool found  = false;
    if(!projlibdir.isEmpty())
    {
        QFileInfo f = QFileInfo(projlibdir);
        if(f.exists())
        {
            if(f.isDir())
            {
                QFileInfo f = QFileInfo(projlibdir + "/proj.db");
                if(f.exists() == true)
                {
                    FH_DEBUG_MSG("Found proj.db");
                    found = true;
                }
            }
        }
    }

    qputenv("HDF5_DISABLE_VERSION_CHECK", "1");
    qputenv("GDAL_MAX_BAND_COUNT", "1000000");


    //if(found == false)
    {
        std::string temp = exepath;
        qputenv("PROJ_LIB",exepath.data());

        QFileInfo f = QFileInfo(temp + "/proj.db");
        bool exist = f.exists();
        if(exist == true)
        {
        }
    }

    return false;*/
    return true;
}

//! Function to close a GDAL GDALDataset.
const auto close_gdal_dataset = [](GDALDataset* dataset) { GDALClose(dataset); };

//! Auto-ptr type for GDAL GDALDatasets.
using GDALDatasetPtr = std::unique_ptr<GDALDataset, decltype(
    close_gdal_dataset)>;

inline static void GDALERROR(CPLErr er, CPLErrorNum ernum, const char* message)
{
    FF::cout << "Error from gdal (" << ernum << ") " << message << std::endl;
}


inline static bool InitializeGDAL()
{
    //set the environment variables through local config
    //CPLSetConfigOption("GDAL_DATA",std::string(GetSite()+ "//gdal-data").data());
    //CPLSetConfigOption("PROJ_LIB",std::string(GetSite()).data());
    CPLSetConfigOption("GDAL_MAX_BAND_COUNT", "1000000");
    CPLSetConfigOption("HDF5_DISABLE_VERSION_CHECK", "1");

    // GDAL mustn't throw in case of an error.
    CPLSetErrorHandler(GDALERROR);

    // Register all GDAL drivers.
    GDALAllRegister();
    OGRRegisterAll();

    return true;
}

//Read the GeoMapf raster structure using GDAL
inline GeoMapf *readRaster(
    std::string const& pathName, int bandn = 0)
{

    FF::cout << "Read raster " <<  pathName << "  Bandnr: " << bandn << std::endl;
    std::thread::id this_id = std::this_thread::get_id();

    // Open raster dataset and obtain some properties.
    GDALDataset* dataset = static_cast<GDALDataset*>(GDALOpen(
        pathName.data(), GA_ReadOnly));
    if(!dataset) {
        ff_error = "Can not open file at location: " + pathName;
        return nullptr;
    }

    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        ff_error = "Raster file has no bands: " + pathName;
        return nullptr;
    }

    double transformation[6];
    dataset->GetGeoTransform(transformation);
    const OGRSpatialReference * ref = dataset->GetSpatialRef();
    char * refc = nullptr;
    if(ref != nullptr)
    {
        ref->exportToWkt(&refc);
    }

    std::string projection{dataset->GetProjectionRef()};
    if(projection.empty() && refc != nullptr)
    {
        projection = std::string(refc);
    }
    if(refc != nullptr)
    {
        CPLFree(refc);
    }


    // Read the first raster band.
    GDALRasterBand* band{dataset->GetRasterBand(1 + bandn)};
    assert(band);

    CSLConstList argv = band->GetMetadata();
    bool set_scale = false;
    float scale = 1.0f;
    bool set_offset = false;
    float offset = 0.0f;

    if(argv != nullptr)
    {
        while ( *argv )
        {
            std::string arg = std::string(*argv);
            if((arg).rfind(std::string("scale_factor"),0))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = atof(split[1].data());
                    if(ok)
                    {
                        set_scale = true;
                        //scale = val;
                        FF::cout << "scale metadata found, not used "  << val << std::endl;
                    }
                }
            }else if((arg).rfind(std::string("add_offset"),0))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size()> 1)
                {
                    bool ok = true;
                    double val =  atof(split[1].data());
                    if(ok)
                    {
                        FF::cout << "scale metadata found, not used "  << val << std::endl;
                        //set_offset = true;
                        //offset = val;
                    }
                }
            }
            argv++;
        }
    }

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
        ff_error = "Raster file has no bands: " + pathName;
        return nullptr;
    }

    int hasNoDataValue{false};
    double noDataValue{band->GetNoDataValue(&hasNoDataValue)};
    if(hasNoDataValue) {
        raster_data.replace_with_mv(noDataValue);
    }
    // NaN and Inf are missing values too, whatever the nodata value of the file
    raster_data.replace_nonfinite_with_mv();
    if(set_scale || set_offset)
    {
        raster_data.offsetscale(scale,offset);
    }

    GDALClose((GDALDatasetH) dataset);

    GeoMapf ret1 = GeoMapf(std::move(raster_data), projection,pathName,false);

    GeoMapf * ret = new GeoMapf(std::move(ret1));
    return ret;
}


inline int writeGDALRaster(
    GeoMapf const& raster,
    std::string const& pathName,
    GDALDriver& driver,
    int bandn = -1, bool compress = false)
{

    CPLStringList sl;
    //if(raster.AS_IsLDD)
    //{
    //    sl.AddNameValue("PCRASTER_VALUESCALE","VS_LDD");
    //}else
    {
        if(compress)
        {
            //sl.AddNameValue("PCRASTER_VALUESCALE","VS_SCALAR");
            sl.AddNameValue("COMPRESS","DEFLATE");
            sl.AddNameValue("PREDICTOR","3");
            sl.AddNameValue("Tiled","YES");
            sl.AddNameValue("BLOCKXSIZE","256");
            sl.AddNameValue("BLOCKYSIZE","256");
            sl.AddString("COMPRESS=DEFLATE");
            sl.AddString("PREDICTOR=3");
            sl.AddString("Tiled=YES");
            sl.AddString("BLOCKXSIZE=256");
            sl.AddString("BLOCKYSIZE=256");
        }
    }
    try
    {



    if(bandn == -1)
    {
        //remove file if it exists


        if(std::filesystem::exists(pathName))
        {
            FF::cout << "Output file already exists (try and remove): " + pathName << std::endl;
            int remove_code = remove(pathName.data());
            if(remove_code != 0)
            {
                FF::cout << "Could not remove file" <<std::endl;
            }
        }
        // Create new dataset.
        int const nrRows{raster.nrRows()};
        int const nrCols{raster.nrCols()};
        int const nrBands{1};
        GDALDataset * d;

        //if(raster.AS_IsLDD)
        //{
        //    d = driver.Create(pathName.toLatin1().constData(),
        //              nrCols, nrRows, nrBands, GDT_Byte, sl.List());
        //}else
        {
            d = driver.Create(pathName.data(),
                      nrCols, nrRows, nrBands, GDT_Float32, sl.List());

        }
        //GDALDatasetPtr dataset{driver.Create(pathName.toLatin1().constData(),
        //    nrCols, nrRows, nrBands, GDT_Float32, nullptr), close_gdal_dataset};

        if(d == NULL) {
             ff_error = "Dataset cannot be created: " + pathName;

             const char * c = CPLGetLastErrorMsg();
             if(c!=nullptr)
             {
                 ff_error = "Dataset cannot be created: " + pathName + " error: " + std::string(c);
             }
             return -1;
        }


        MaskedRaster<float> const& raster_data{raster.data};

        // Set some metadata.
        double transformation[]{
            raster_data.west(),
            raster_data.cell_size(),
            0.0,
            raster_data.north(),
            0.0,
            raster_data.cell_sizeY()};

        d->SetGeoTransform(transformation);


        if(!IsGenericCRSName(raster.projectionstring()))
        {
            d->SetProjection(raster.projectionstring().data());
        }

        // PCRaster supports value scales, but other formats don't. We set the
        // value scale as a meta data item in the raster. If the format supports
        // setting meta data items, this allows for round tripping values scale
        // information back to the PCRaster format, in case the raster is
        // translated to PCRaster format later.

        //if(raster.AS_IsLDD)
        //{
        //    d->SetMetadataItem("PCRASTER_VALUESCALE", "VS_LDD");
        //}else
        {
            d->SetMetadataItem("PCRASTER_VALUESCALE", "VS_SCALAR");
        }

        // Write values to the raster band.
        auto band = d->GetRasterBand(1);

        band->SetNoDataValue(-FLT_MAX);


        /*if(raster.AS_IsLDD)
        {
            MaskedRaster<int32_t> data = MaskedRaster<int32_t>(raster_data.nr_rows(),raster_data.nr_cols(),0.0,0.0,1.0,1.0);
            for(int r = 0; r < data.nr_rows(); r ++)
            {
                for(int c = 0; c < data.nr_cols(); c ++)
                {

                    data[r][c] = (int32_t) raster_data[r][c];
                }
            }
            if(band->RasterIO(GF_Write, 0, 0, nrCols, nrRows,
                    const_cast<int32_t*>(&data.cell(0)),
                    nrCols, nrRows, GDT_Int32, 0, 0) != CE_None) {
                FH_ERROR_MSG(std::string("Raster band %1 cannot be written.").arg(pathName));
                throw 1;
            }
        }else*/
        {
            if(band->RasterIO(GF_Write, 0, 0, nrCols, nrRows,
                    const_cast<float*>(&raster_data.cell(0)),
                    nrCols, nrRows, GDT_Float32, 0, 0) != CE_None) {
                ff_error = "Raster band cannot be written: " + pathName;
                return -1;
            }
        }


        GDALClose( (GDALDataset*) d );


        return 0;
    }else {

        FF::cout << "try to append to existing file";

        // Open raster dataset and obtain some properties.
        GDALDataset* dataset(static_cast<GDALDataset*>(GDALOpen(
            pathName.data(), GA_Update)));
        if(!dataset) {

            // Create new dataset.
            int const nrRows{raster.nrRows()};
            int const nrCols{raster.nrCols()};
            int const nrBands{1};
            GDALDataset * d = driver.Create(pathName.data(),
                          nrCols, nrRows, nrBands, GDT_Float32, nullptr);
            //GDALDatasetPtr dataset{driver.Create(pathName.toLatin1().constData(),
            //    nrCols, nrRows, nrBands, GDT_Float32, nullptr), close_gdal_dataset};

            if(d == NULL) {
                 ff_error = "Dataset cannot be created: " + pathName;
                 return -1;
            }


            MaskedRaster<float> const& raster_data{raster.data};

            // Set some metadata.
            double transformation[]{
                raster_data.west(),
                raster_data.cell_size(),
                0.0,
                raster_data.north(),
                0.0,
                raster_data.cell_sizeY()};

            d->SetGeoTransform(transformation);



            if(!IsGenericCRSName(raster.projectionstring()))
            {
                d->SetProjection(raster.projectionstring().data());
            }

            // PCRaster supports value scales, but other formats don't. We set the
            // value scale as a meta data item in the raster. If the format supports
            // setting meta data items, this allows for round tripping values scale
            // information back to the PCRaster format, in case the raster is
            // translated to PCRaster format later.

            //if(raster.AS_IsLDD)
            //{
            //    d->SetMetadataItem("PCRASTER_VALUESCALE", "VS_LDD");
            //}else
            {
                d->SetMetadataItem("PCRASTER_VALUESCALE", "VS_SCALAR");
            }

            // Write values to the raster band.
            auto band = d->GetRasterBand(1);

            band->SetNoDataValue(-FLT_MAX);


            FF::cout << "writing to band create"<< band->GetAccess() << std::endl;

            if(band->RasterIO(GF_Write, 0, 0, nrCols, nrRows,
                    const_cast<float*>(&raster_data.cell(0)),
                    nrCols, nrRows, GDT_Float32, 0, 0) != CE_None) {

                ff_error = "Band can not be created: " + pathName;
                return -1;
            }


            GDALClose( (GDALDataset*) d );


            return 0;
        }

        int nr_bands = dataset->GetRasterCount();
        if(nr_bands < bandn) {

            ff_error = "Map %1 does not contain band: " + pathName + " band nr: ";
            return -1;
        }

        auto band = dataset->GetRasterBand(1+bandn);

        band->SetNoDataValue(-FLT_MAX);

        int const nrRows{raster.nrRows()};
        int const nrCols{raster.nrCols()};

        MaskedRaster<float> const& raster_data{raster.data};

        if(band->RasterIO(GF_Write, 0, 0, nrCols, nrRows,
                const_cast<float*>(&raster_data.cell(0)),
                nrCols, nrRows, GDT_Float32, 0, 0) != CE_None) {
            ff_error = "Band can not be written to file: " + pathName;
            return -1;

        }

        GDALClose( (GDALDataset*) dataset );

        return 0;


   }
    } catch (const std::exception& ex) {
        std::cout << "Error during writing of georaster: " << ex.what() <<std::endl;
    } catch (const std::string& ex) {
std::cout << "Error during writing of georaster: " << ex <<std::endl;
    }catch(...)
    {
std::cout << "Error during writing of georaster: " << "unkown" <<std::endl;
    }
    // an exception: not written
    ff_error = "The raster could not be written: " + pathName;
    return -1;
}
// -----------------------------------------------------------------------------
// writeRasterCOG: always writes a tiled, DEFLATE‐compressed GeoTIFF with
// internal overviews (COG‐style).
//
//   - Uses the GTiff driver.
//   - Lossless compression: DEFLATE + predictor = 3.
//   - Tiled with 256×256 blocks.
//   - Builds a full pyramid of overviews (2×, 4×, 8×, …) until both
//     dimensions would be ≤1.
//   - If bandn == -1, writes a new file (removing any existing file first).
//     Otherwise it tries to append to an existing file (very similar logic
//     to your writeGDALRaster’s “append” branch).
//
// NOTE: this assumes GDAL ≥ 2.1 (BuildOverviews is available in C++ API).
// -----------------------------------------------------------------------------
inline int writeRasterCOG(
    GeoMapf const& raster,
    std::string const& pathName,
    int bandn = -1)
{
    if (raster.nrRows() == 0 || raster.nrCols() == 0) {
        // nothing to write
        return -1;
    }
    if (pathName.empty()) {
        return -1;
    }

    // Get the GTiff driver
    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName("GTiff");
    if (!driver) {
        ff_error = "Raster driver does not exist: GTiff";
        return -1;
    }

    // Check that it can create new datasets
    CSLConstList md = driver->GetMetadata();
    bool canCreate = CSLFetchBoolean(md, GDAL_DCAP_CREATE, FALSE) != FALSE;
    if (!canCreate) {
        ff_error = "GTiff driver cannot create datasets";
        return -1;
    }

    // If bandn == -1, we want to create a brand‐new file (removing any old one).
    if (bandn == -1) {
        if (std::filesystem::exists(pathName)) {
            FF::cout << "Output file already exists (removing): " << pathName << "\n";
            if (std::remove(pathName.c_str()) != 0) {
                FF::cout << "Could not remove existing file: " << pathName << "\n";
            }
        }

        int const nrRows = raster.nrRows();
        int const nrCols = raster.nrCols();
        int const nrBands = 1;

        //
        // Build creation options for a COG‐style GeoTIFF:
        //   TILED=YES, COMPRESS=DEFLATE, PREDICTOR=3, BLOCKXSIZE=256, BLOCKYSIZE=256
        //
        CPLStringList createOpts;
        createOpts.AddNameValue("TILED",       "YES");
        createOpts.AddNameValue("COMPRESS",    "DEFLATE");
        createOpts.AddNameValue("PREDICTOR",   "3");
        createOpts.AddNameValue("BLOCKXSIZE",  "256");
        createOpts.AddNameValue("BLOCKYSIZE",  "256");

        // Create the dataset
        GDALDataset* ds = driver->Create(
            pathName.c_str(),
            nrCols,
            nrRows,
            nrBands,
            GDT_Float32,
            createOpts.List()
        );
        if (!ds) {
            const char* lastErr = CPLGetLastErrorMsg();
            if (lastErr) {
                ff_error = "Dataset cannot be created: " + pathName + "  /  " + std::string(lastErr);
            } else {
                ff_error = "Dataset cannot be created: " + pathName;
            }
            return -1;
        }

        // Set geotransform + projection
        auto const& raster_data = raster.data;
        double gt[6] = {
            raster_data.west(),
            raster_data.cell_size(),
            0.0,
            raster_data.north(),
            0.0,
            raster_data.cell_sizeY()
        };
        ds->SetGeoTransform(gt);

        if (!IsGenericCRSName(raster.projectionstring()))
        {
            ds->SetProjection(raster.projectionstring().c_str());
        }

        // Always store a metadata item for PCRaster value scale = VS_SCALAR
        ds->SetMetadataItem("PCRASTER_VALUESCALE", "VS_SCALAR");

        // Write the single band
        GDALRasterBand* band = ds->GetRasterBand(1);
        band->SetNoDataValue(-FLT_MAX);
        if (band->RasterIO(
                GF_Write,
                0, 0,
                nrCols, nrRows,
                (void*)(&raster_data.cell(0)),
                nrCols, nrRows,
                GDT_Float32,
                0, 0
            ) != CE_None)
        {
            ff_error = "Raster band cannot be written: " + pathName;
            GDALClose(ds);
            return -1;
        }

        //
        // Now build internal overviews. We'll generate overview factors 2,4,8,…
        // until both nrCols/factor < 1 or nrRows/factor < 1. In practice we stop
        // when at least one dimension would be < 1 pixel.
        //
        std::vector<int> ovFactors;
        {
            int maxDim = std::max(nrCols, nrRows);
            int factor = 2;
            while (maxDim / factor > 1) {
                ovFactors.push_back(factor);
                factor *= 2;
            }
        }

        if (!ovFactors.empty()) {
            // BuildOverview expects an array of ints, plus a list of band indices
            int nOverviews = static_cast<int>(ovFactors.size());
            int* pOv = ovFactors.data();
            int bandList[1] = { 1 };   // only one band

            CPLErr err = ds->BuildOverviews(
                "NEAREST",          // resampling method
                nOverviews,
                pOv,
                1,                  // number of bands
                bandList,
                nullptr,            // no custom progress func
                nullptr             // no progress data
            );
            if (err != CE_None) {
                FF::cout << "Warning: could not build overviews on " << pathName << "\n";
                // continue anyway: having no overviews is non‐fatal
            }
        }

        // Close dataset
        GDALClose(ds);
        return 0;
    }
    // -------------------------------------------------------------------------
    // Else, bandn >= 0 → append to existing file (or create first if it doesn't exist).
    // Similar to your original append block, but still ensuring DEFLATE/tiled/overviews.
    // -------------------------------------------------------------------------
    else {
        FF::cout << "Attempting to append to existing file: " << pathName << "\n";

        // First try opening in update mode
        GDALDataset* ds =
            static_cast<GDALDataset*>(GDALOpen(pathName.c_str(), GA_Update));
        if (!ds) {
            //
            // File doesn't exist or cannot open, so create it anew (same as above,
            // except we only create a one‐band file now since bandn ≥ 0 means either
            // we wanted to create band 'bandn' but if the file is missing we just
            // create it with a single band and write your data into band 1).
            //
            int const nrRows = raster.nrRows();
            int const nrCols = raster.nrCols();
            int const nrBands = 1;

            CPLStringList createOpts;
            createOpts.AddNameValue("TILED",       "YES");
            createOpts.AddNameValue("COMPRESS",    "DEFLATE");
            createOpts.AddNameValue("PREDICTOR",   "3");
            createOpts.AddNameValue("BLOCKXSIZE",  "256");
            createOpts.AddNameValue("BLOCKYSIZE",  "256");

            GDALDataset* newDs = driver->Create(
                pathName.c_str(),
                nrCols,
                nrRows,
                nrBands,
                GDT_Float32,
                createOpts.List()
            );
            if (!newDs) {
                ff_error = "Dataset cannot be created: " + pathName;
                return -1;
            }

            // Set geotransform + projection
            auto const& raster_data = raster.data;
            double gt[6] = {
                raster_data.west(),
                raster_data.cell_size(),
                0.0,
                raster_data.north(),
                0.0,
                raster_data.cell_sizeY()
            };
            newDs->SetGeoTransform(gt);
            if (!IsGenericCRSName(raster.projectionstring()))
            {
                newDs->SetProjection(raster.projectionstring().c_str());
            }
            newDs->SetMetadataItem("PCRASTER_VALUESCALE", "VS_SCALAR");

            // Write into band 1
            GDALRasterBand* band = newDs->GetRasterBand(1);
            band->SetNoDataValue(-FLT_MAX);
            if (band->RasterIO(
                    GF_Write,
                    0, 0,
                    nrCols, nrRows,
                    (void*)(&raster_data.cell(0)),
                    nrCols, nrRows,
                    GDT_Float32,
                    0, 0
                ) != CE_None)
            {
                ff_error = "Band cannot be created on new file: " + pathName;
                GDALClose(newDs);
                return -1;
            }

            // Build overviews on the newly‐created dataset
            std::vector<int> ovFactors;
            {
                int maxDim = std::max(nrCols, nrRows);
                int factor = 2;
                while (maxDim / factor > 1) {
                    ovFactors.push_back(factor);
                    factor *= 2;
                }
            }
            if (!ovFactors.empty()) {
                int nOverviews = static_cast<int>(ovFactors.size());
                int* pOv = ovFactors.data();
                int bandList[1] = { 1 };
                CPLErr err = newDs->BuildOverviews(
                    "NEAREST",
                    nOverviews,
                    pOv,
                    1,
                    bandList,
                    nullptr,
                    nullptr
                );
                if (err != CE_None) {
                    FF::cout << "Warning: could not build overviews on " << pathName << "\n";
                }
            }

            GDALClose(newDs);
            return 0;
        }

        // If we successfully opened, check if it has enough bands:
        int existingBands = ds->GetRasterCount();
        if (existingBands < bandn + 1) {
            ff_error = "File does not contain requested band ("
                       + pathName + " band: " + std::to_string(bandn) + ")";
            GDALClose(ds);
            return -1;
        }

        // Otherwise, write into band (bandn+1)
        {
            auto const& raster_data = raster.data;
            int const nrRows = raster.nrRows();
            int const nrCols = raster.nrCols();

            GDALRasterBand* band = ds->GetRasterBand(bandn + 1);
            band->SetNoDataValue(-FLT_MAX);
            if (band->RasterIO(
                    GF_Write,
                    0, 0,
                    nrCols, nrRows,
                    (void*)(&raster_data.cell(0)),
                    nrCols, nrRows,
                    GDT_Float32,
                    0, 0
                ) != CE_None)
            {
                ff_error = "Band cannot be written to file: " + pathName;
                GDALClose(ds);
                return -1;
            }
        }

        // After writing, rebuild overviews on that band (or all bands, but since
        // we only have one in this “append” branch, just update that).
        {
            int const nrRows = raster.nrRows();
            int const nrCols = raster.nrCols();
            std::vector<int> ovFactors;
            {
                int maxDim = std::max(nrCols, nrRows);
                int factor = 2;
                while (maxDim / factor > 1) {
                    ovFactors.push_back(factor);
                    factor *= 2;
                }
            }

            if (!ovFactors.empty()) {
                int nOverviews = static_cast<int>(ovFactors.size());
                int* pOv = ovFactors.data();
                int bandList[1] = { bandn + 1 };

                CPLErr err = ds->BuildOverviews(
                    "NEAREST",
                    nOverviews,
                    pOv,
                    1,
                    bandList,
                    nullptr,
                    nullptr
                );
                if (err != CE_None) {
                    FF::cout << "Warning: could not build overviews on " << pathName << "\n";
                }
            }
        }

        GDALClose(ds);
        return 0;
    }

    // Should never reach here
    return -1;
}



inline int writeRaster(
    GeoMapf const& raster,
    std::string const& pathName,
    std::string format = "GTIFF",
    int bandn = -1,
        bool compress = true)
{
    if(raster.nrRows() == 0 || raster.nrCols() == 0) {
        return -1;
    }

    if(pathName == "") {

        return -1;
    }


    if(format == "COG")
    {
        return writeRasterCOG(raster,pathName,bandn);
    }
    //FH_DEBUG_MSG(std::string("report file ") + pathName);


    GDALDriver* driver = GetGDALDriverManager()->GetDriverByName(
        format.data());

    if(!driver) {

        ff_error = "Raster driver does not exist " + format;
        return -1;
    }

    CSLConstList metadata{driver->GetMetadata()};
    bool driverSupportsCreate{CSLFetchBoolean(metadata, GDAL_DCAP_CREATE,
        FALSE) != FALSE};


    /*if(format == "PCRaster") {

            writePCRasterRaster(raster, pathName);
    }else */
    if(driverSupportsCreate) {
    // All is well, write using GDAL.
    return writeGDALRaster(raster, pathName, *driver,bandn,compress);
    }else {
        ff_error = "Raster driver can not be used to create dataset " + format;
        return -1;
    }

    return 0;
}


inline GeoMapf *load_map(std::string file)
{
    GeoMapf * m = readRaster(file,0);

    return m;
}



inline GDALDataset * ToGDALDataset(GDALDataset * to, GeoMapf * raster, int bandn = 1)
{
    //return new ShapeFile();

    int const nrRows{raster->nrRows()};
    int const nrCols{raster->nrCols()};
    int const nrBands{1};

    MaskedRaster<float> const& raster_data{raster->data};

    double transformation[]{
        raster_data.west(),
        raster_data.cell_sizeX(),
        0.0,
        raster_data.north(),
        0.0,
        raster_data.cell_sizeY()};

    to->SetGeoTransform(transformation);
    GeoProjection proj = GeoProjection::FromString(raster->m_projection);
    to->SetProjection(proj.GetWKT().data());

    auto band = to->GetRasterBand(bandn);
    band->SetNoDataValue(-FLT_MAX);
    if(band->RasterIO(GF_Write, 0, 0, nrCols, nrRows,
            const_cast<float*>(&raster_data.cell(0)),
            nrCols, nrRows, GDT_Float32, 0, 0) != CE_None) {
        FF::cout << "Raster band cannot be written to memory file." << std::endl;
        return to;
    }




    return to;
}


inline std::vector<GeoMapf*> readRasterList(
    std::string const& pathName)
{

    //MAP *pcrm = Mopen(pathName.toStdString().c_str(),M_READ);
    bool ldd = false;
    /*if(pcrm != NULL)
    {
        int valscale = RgetValueScale(pcrm);
        if(valscale == VS_LDD)
        {
            ldd = true;
        }
        Mclose(pcrm);
    }*/

    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.data(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        FF::cout << "Map cannot be opened. " << pathName << std::endl;
        throw 1;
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



    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        FF::cout << "Map contains no bands. " << pathName << std::endl;
        throw 1;
    }

    std::vector<GeoMapf*> ret;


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
            FF::cout << "Raster Band can not be read. " << pathName << std::endl;
            throw 1;
        }

        int hasNoDataValue{false};
        double noDataValue{band->GetNoDataValue(&hasNoDataValue)};
        if(hasNoDataValue) {
            raster_data.replace_with_mv(noDataValue);
        }
        // NaN and Inf are missing values too, whatever the nodata value of the file
        raster_data.replace_nonfinite_with_mv();

        GeoMapf * add = new GeoMapf(std::move(raster_data), projection, pathName);
        ret.push_back(add);
    }
    return ret;
}


inline int readRasterBandCount(
    std::string const& pathName)
{

    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.data(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        return 0;
    }

    int nr_bands = dataset->GetRasterCount();

    return nr_bands;

}



inline RasterBandStats readRasterStats(
    std::string const& pathName, int band = 0)
{


    RasterBandStats stats;

    stats.band = band;

    //MAP *pcrm = Mopen(pathName.toStdString().c_str(),M_READ);
    bool ldd = false;
    /*if(pcrm != NULL)
    {
        int valscale = RgetValueScale(pcrm);
        if(valscale == VS_LDD)
        {
            ldd = true;
        }
        Mclose(pcrm);
    }*/

    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.c_str(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        return stats;
    }

    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        return stats;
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


    // Read the first raster band.
    GDALRasterBand* gdband{dataset->GetRasterBand(1+band)};
    assert(gdband);

    CSLConstList argv = gdband->GetMetadata();
    bool set_scale = false;
    float scale = 1.0f;
    bool set_offset = false;
    float offset = 0.0f;

    if(argv != nullptr)
    {
        while ( *argv )
        {
            std::string arg = std::string(*argv);
            if((arg).starts_with(std::string("scale_factor")))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = StringToDouble(split[1],&ok);
                    if(ok)
                    {
                        set_scale = true;
                        scale = val;
                    }
                }
            }else if((arg).starts_with(std::string("add_offset")))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = StringToDouble(split[1],&ok);
                    if(ok)
                    {
                        set_offset = true;
                        offset = val;
                    }
                }
            }
            argv++;
        }
    }

    double min = 0.0;
    double max = 0.0;
    double mean = 0.0;
    double stdev = 0.0;

    gdband->GetStatistics(TRUE,TRUE,&min,&max,&mean,&stdev);
    stats.max = max;
    stats.min = min;
    stats.mean = mean;
    stats.stdev = stdev;
    return stats;

}

inline GeoMapProps readRasterProps(
    std::string const& pathName, int band = 0)
{

    GeoMapProps props;


    //MAP *pcrm = Mopen(pathName.toStdString().c_str(),M_READ);
    bool ldd = false;
    /*if(pcrm != NULL)
    {
        int valscale = RgetValueScale(pcrm);
        if(valscale == VS_LDD)
        {
            ldd = true;
        }
        Mclose(pcrm);
    }*/

    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.c_str(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        props.can_be_read = false;
        return props;
    }

    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        props.can_be_read = false;
        return props;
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


    // Read the first raster band.
    GDALRasterBand* gdband{dataset->GetRasterBand(1+band)};
    assert(gdband);

    CSLConstList argv = gdband->GetMetadata();
    bool set_scale = false;
    float scale = 1.0f;
    bool set_offset = false;
    float offset = 0.0f;

    if(argv != nullptr)
    {
        while ( *argv )
        {
            std::string arg = std::string(*argv);
            if((arg).starts_with(std::string("scale_factor")))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = StringToDouble(split[1],&ok);
                    if(ok)
                    {
                        set_scale = true;
                        scale = val;
                    }
                }
            }else if((arg).starts_with(std::string("add_offset")))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = StringToDouble(split[1],&ok);
                    if(ok)
                    {
                        set_offset = true;
                        offset = val;
                    }
                }
            }
            argv++;
        }
    }

    int const nr_rows{gdband->GetYSize()};
    int const nr_cols{gdband->GetXSize()};
    double const west{transformation[0]};
    double const north{transformation[3]};
    double const cell_size{transformation[1]};
    double const cell_sizeY{transformation[5]};


    props.file_path = pathName;
    props.ulx = west;
    props.uly = north;
    props.sizex = nr_cols;
    props.sizey = nr_rows;
    props.cellsizex = cell_size;
    props.cellsizey = cell_sizeY;
    props.bands = nr_bands;
    props.projection = projection;
    props.is_ldd = ldd;
    props.can_be_read = true;
    props.band = band;
    return props;

}
inline std::vector<RasterBandStats> readRasterListStats(
    std::string const& pathName)
{


    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.c_str(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        FF_ERROR("Map " + pathName + " cannot be opened.");
        throw 1;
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



    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        FF_ERROR("Map " + pathName + " does not contain any bands.");
        throw 1;
    }

    std::vector<RasterBandStats> ret;

    for(int i = 0; i < nr_bands; i++)
    {
        // Read the first raster band.
        GDALRasterBand* band{dataset->GetRasterBand(i+1)};
        assert(band);

        CSLConstList argv = band->GetMetadata();
        bool set_scale = false;
        float scale = 1.0f;
        bool set_offset = false;
        float offset = 0.0f;

        if(argv != nullptr)
        {
            while ( *argv )
            {
                std::string arg = std::string(*argv);
                if((arg).starts_with(std::string("scale_factor")))
                {
                    std::vector<std::string> split = string_split(arg,'=');
                    if(split.size() > 1)
                    {
                        bool ok = true;
                        double val = StringToDouble(split[1],&ok);
                        if(ok)
                        {
                            set_scale = true;
                            scale = val;
                        }
                    }
                }else if((arg).starts_with(std::string("add_offset")))
                {
                    std::vector<std::string> split = string_split(arg,'=');
                    if(split.size() > 1)
                    {
                        bool ok = true;
                        double val = StringToDouble(split[1],&ok);
                        if(ok)
                        {
                            set_offset = true;
                            offset = val;
                        }
                    }
                }
                argv++;
            }
        }


        double min = 0.0;
        double max = 0.0;
        double mean = 0.0;
        double stdev = 0.0;

        RasterBandStats stats;
        band->ComputeStatistics(FALSE,&min,&max,&mean,&stdev,nullptr,nullptr);
        //band->GetStatistics(FALSE,TRUE,&min,&max,&mean,&stdev);
        stats.max = max;
        stats.min = min;
        stats.mean = mean;
        stats.stdev = stdev;
        stats.band = i;
        ret.push_back(stats);
    }
    return ret;
}

inline std::vector<GeoMapProps> readRasterListProps(
    std::string const& pathName)
{
    //FH_DEBUG_MSG("load map from data " + pathName);

    //MAP *pcrm = Mopen(pathName.toStdString().c_str(),M_READ);
    bool ldd = false;
    /*if(pcrm != NULL)
    {
        int valscale = RgetValueScale(pcrm);
        if(valscale == VS_LDD)
        {
            ldd = true;
        }
        Mclose(pcrm);
    }*/

    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.c_str(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        FF_ERROR("Map " + pathName + "cannot be opened.");
        throw 1;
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



    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        FF_ERROR("Map " + pathName+ " does not contain any bands.");
        throw 1;
    }

    std::vector<GeoMapProps> ret;

    for(int i = 0; i < nr_bands; i++)
    {
        // Read the first raster band.
        GDALRasterBand* band{dataset->GetRasterBand(i+1)};
        assert(band);

        CSLConstList argv = band->GetMetadata();
        bool set_scale = false;
        float scale = 1.0f;
        bool set_offset = false;
        float offset = 0.0f;

        if(argv != nullptr)
        {
            while ( *argv )
            {
                std::string arg = std::string(*argv);
                if((arg).starts_with(std::string("scale_factor")))
                {
                    std::vector<std::string> split = string_split(arg,'=');
                    if(split.size() > 1)
                    {
                        bool ok = true;
                        double val = StringToDouble(split[1],&ok);
                        if(ok)
                        {
                            set_scale = true;
                            scale = val;
                        }
                    }
                }else if((arg).starts_with(std::string("add_offset")))
                {
                    std::vector<std::string> split = string_split(arg,'=');
                    if(split.size() > 1)
                    {
                        bool ok = true;
                        double val = StringToDouble(split[1],&ok);
                        if(ok)
                        {
                            set_offset = true;
                            offset = val;
                        }
                    }
                }
            }
        }



        int const nr_rows{band->GetYSize()};
        int const nr_cols{band->GetXSize()};
        double const west{transformation[0]};
        double const north{transformation[3]};
        double const cell_size{transformation[1]};
        double const cell_sizeY{transformation[5]};

        GeoMapProps props;
        props.can_be_read = true;
        props.file_path = pathName;
        props.ulx = west;
        props.uly = north;
        props.sizex = nr_cols;
        props.sizey = nr_rows;
        props.cellsizex = cell_size;
        props.cellsizey = cell_sizeY;
        props.bands = nr_bands;
        props.projection = projection;
        props.is_ldd = ldd;
        props.can_be_read = true;
        props.band = i;
        props.is_ldd = ldd;
        ret.push_back(props);
    }
    return ret;
}

inline void readRasterPixelsMem(GeoMapf * mapsource, std::shared_ptr<GeoMapf> map,int px0, int py0, int sizex, int sizey )
{
    double dx = mapsource->cellSizeX() *((double)(sizex))/((double)(std::max(1,map->nrCols())));
    double dy = mapsource->cellSizeY() *((double)(sizey))/((double)(std::max(1,map->nrRows())));
    double tlx = mapsource->west();
    double tly = mapsource->north();

    //parallelize
    //GetTPool().parallel_for(0,map->nrRows(),[&](int j)
    for(int r = 0; r < map->nrRows(); r++)
    {
        //int r = j;
        for(int c = 0; c < map->nrCols(); c++)
        {

            double xh = px0  + sizex* ((double)(c)/(double)(map->nrCols()));
            double yh = py0  + sizey * ((double)(r)/(double)(map->nrRows()));

            map->data[r][c] = mapsource->SampleLinearPS(xh,yh);
        }
    }//);
}


inline void readRasterPixels(std::string const& pathName, std::shared_ptr<GeoMapf> map,int px0, int py0, int sizex, int sizey, int band = 0)
{
    //FH_DEBUG_MSG("load map from data " + pathName);

    //MAP *pcrm = Mopen(pathName.toStdString().c_str(),M_READ);
    bool ldd = false;
    /*if(pcrm != NULL)
    {
        int valscale = RgetValueScale(pcrm);
        if(valscale == VS_LDD)
        {
            ldd = true;
        }
        Mclose(pcrm);
    }*/

    // Open raster dataset and obtain some properties.
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.c_str(), GA_ReadOnly)), close_gdal_dataset);
    if(!dataset) {
        FF_ERROR("Map " + pathName + " cannot be opened.");
        throw 1;
    }

    int nr_bands = dataset->GetRasterCount();
    if(nr_bands == 0) {
        FF_ERROR("Map " + pathName + " does not contain any bands.");
        throw 1;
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


    // Read the first raster band.
    GDALRasterBand* gdband{dataset->GetRasterBand(1+band)};
    assert(gdband);

    CSLConstList argv = gdband->GetMetadata();
    bool set_scale = false;
    float scale = 1.0f;
    bool set_offset = false;
    float offset = 0.0f;

    /*if(argv != nullptr)
    {
        while ( *argv )
        {
            std::string arg = std::string(*argv);
            if((arg).starts_with(std::string("scale_factor")))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = StringToDouble(split[1],&ok);
                    if(ok)
                    {
                        set_scale = true;
                        scale = val;
                    }
                }
            }else if((arg).starts_with(std::string("add_offset")))
            {
                std::vector<std::string> split = string_split(arg,'=');
                if(split.size() > 1)
                {
                    bool ok = true;
                    double val = StringToDouble(split[1],&ok);
                    if(ok)
                    {
                        set_offset = true;
                        offset = val;
                    }
                }
            }
        }
    }*/

    int const nr_rows{gdband->GetYSize()};
    int const nr_cols{gdband->GetXSize()};
    double const west{transformation[0]};
    double const north{transformation[3]};
    double const cell_size{transformation[1]};
    double const cell_sizeY{transformation[5]};

    if(px0 == -1)
    {
        px0 = 0;
    }
    if(py0 == -1)
    {
        py0 = 0;
    }
    if(sizex == -1)
    {
        sizex = nr_cols;
    }
    if(sizey == -1)
    {
        sizey = nr_rows;
    }
    // All raster values are read into float. PCRaster value scales are not
    // taken into account.
    if(gdband->RasterIO(GF_Read, px0, py0, sizex,sizey, map->data[0],
            map->nrCols(), map->nrRows(), GDT_Float32, 0, 0) != CE_None) {
        // (with the reason GDAL gives: a codec that is missing, a damaged or cut-off file, memory)
        FF_ERROR("Raster band " +pathName + " cannot be read: " + std::string(CPLGetLastErrorMsg()));
        throw 1;
    }

    int hasNoDataValue{false};
    double noDataValue{gdband->GetNoDataValue(&hasNoDataValue)};
    if(hasNoDataValue) {
        map->data.replace_with_mv(noDataValue);
    }
    // NaN and Inf are missing values too, whatever the nodata value of the file
    map->data.replace_nonfinite_with_mv();
    if(set_scale || set_offset)
    {
        map->data.offsetscale(scale,offset);
    }

}

inline bool rasterCanBeOpenedForReading(
    std::string const& pathName)
{
    GDALDatasetPtr dataset(static_cast<GDALDataset*>(GDALOpen(
        pathName.c_str(), GA_ReadOnly)), close_gdal_dataset);
    bool result{dataset};

    return result;
}


inline bool CheckAllRastersInListSameSize(std::vector<GeoMapf*> const& rasters)
{
    if(rasters.size() == 0)
    {
        return true;
    }

    GeoMapf * ref = rasters.at(0);
    for (int i = 1; i < rasters.size();i++) {

        if(!(ref->nrCols() == rasters.at(i)->nrCols() && ref->nrRows() == rasters.at(i)->nrRows()))
        {
            return false;
        }
    }

    return true;
}



#endif
#endif // IOGDAL_H
