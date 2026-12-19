#ifndef GDALINIT_H
#define GDALINIT_H

/*
 * GDAL for the program: its settings, its error handler and all its drivers, registered once. Every part that uses GDAL
 * (the readers and writers, the cloud optimized geotiffs, the list of formats) starts it here: the models that run
 * inside FastHazard, several at once, all use it, and registering the drivers twice at the same time breaks GDAL.
 */

#include "../common/fferror.h"
#include "gdal.h"
#include "ogr_api.h"
#include "cpl_conv.h"
#include "cpl_error.h"

#include <mutex>

inline void CPL_STDCALL GDALERROR(CPLErr, CPLErrorNum ernum, const char * message)
{
    FF::cout << "Error from gdal (" << ernum << ") " << message << std::endl;
}

inline bool InitializeGDAL()
{
    static std::once_flag once;
    std::call_once(once,[]()
    {
        CPLSetConfigOption("GDAL_MAX_BAND_COUNT", "1000000");
        CPLSetConfigOption("HDF5_DISABLE_VERSION_CHECK", "1");

        // GDAL mustn't throw in case of an error.
        CPLSetErrorHandler(GDALERROR);

        // Register all GDAL drivers.
        GDALAllRegister();
        OGRRegisterAll();
    });
    return true;
}

#endif // GDALINIT_H
