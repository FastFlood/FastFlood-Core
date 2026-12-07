#ifndef RAINFALLPROCESS_H
#define RAINFALLPROCESS_H

#include <cmath>
#include <cfloat>
#include <string>
#include <mutex>
#include <memory>
#include "map/map.h"
#include "map/algorithms.h"
#include "geoprojection.h"
#include "geocoordtransform.h"
#include "fferror.h"

struct RainfallWarpResult {
    GeoMapf* map = nullptr;
    bool success = false;
    bool warped = false;
    bool has_missing_data = false;
    std::string error_message;
};

/**
 * @brief Checks if a rainfall raster already matches the target domain's dimensions,
 *        spatial extent/cell size, and CRS (so no warping is required).
 */
inline bool DoesRainfallMapMatchDomain(GeoMapf* target_domain, GeoMapf* rain_map)
{
    if (!target_domain || !rain_map) {
        return false;
    }
    if (target_domain->nrRows() != rain_map->nrRows() ||
        target_domain->nrCols() != rain_map->nrCols()) {
        return false;
    }

    double tol_x = std::max(1e-6, 1e-3 * std::fabs(target_domain->cellSizeX()));
    double tol_y = std::max(1e-6, 1e-3 * std::fabs(target_domain->cellSizeY()));
    if (std::fabs(target_domain->west() - rain_map->west()) > tol_x ||
        std::fabs(target_domain->north() - rain_map->north()) > tol_y ||
        std::fabs(target_domain->cellSizeX() - rain_map->cellSizeX()) > tol_x * 1e-2 ||
        std::fabs(target_domain->cellSizeY() - rain_map->cellSizeY()) > tol_y * 1e-2) {
        return false;
    }

    std::string target_wkt = target_domain->projectionstring();
    std::string rain_wkt = rain_map->projectionstring();
    if (target_wkt.empty() && rain_wkt.empty()) {
        return true;
    }
    if (target_wkt.empty() != rain_wkt.empty()) {
        return false;
    }

    GeoProjection p_target = GeoProjection::GetFromWKT(target_wkt);
    GeoProjection p_rain = GeoProjection::GetFromWKT(rain_wkt);
    if (!p_target.IsValid() || p_target.IsGeneric() || p_target.GetOGRRef().IsEmpty() ||
        !p_rain.IsValid() || p_rain.IsGeneric() || p_rain.GetOGRRef().IsEmpty()) {
        return false;
    }

    return p_target.IsEqualTo(p_rain);
}

/**
 * @brief Validates CRS and automatically warps a rainfall input map to match the target domain
 *        using RasterWarp ("bilinear") if needed. Missing data in the target domain is replaced
 *        with 0.0f and a warning is emitted.
 */
inline RainfallWarpResult WarpRainfallMapToDomain(
    GeoMapf* target_domain,
    GeoMapf* rain_in,
    const std::string& map_name = "",
    std::mutex* warp_mutex = nullptr,
    GeoMapf* dem_mask = nullptr)
{
    RainfallWarpResult res;
    if (!target_domain || !rain_in) {
        res.error_message = "Error: Null target domain or rainfall map provided for warping.";
        FF::coutE << res.error_message << std::endl;
        return res;
    }

    std::string label = map_name.empty() ? "" : (" (" + map_name + ")");

    if (DoesRainfallMapMatchDomain(target_domain, rain_in)) {
        GeoMapf* copy_map = rain_in->GetCopy();
        bool has_missing = false;
        for (int r = 0; r < copy_map->nrRows(); r++) {
            for (int c = 0; c < copy_map->nrCols(); c++) {
                float v = copy_map->data[r][c];
                if (pcr::isMV(v) || std::isnan(v) || !std::isfinite(v) || v <= -1e30f) {
                    bool in_active_domain = true;
                    if (dem_mask && r < dem_mask->nrRows() && c < dem_mask->nrCols()) {
                        if (pcr::isMV(dem_mask->data[r][c])) {
                            in_active_domain = false;
                        }
                    }
                    if (in_active_domain) {
                        has_missing = true;
                    }
                    copy_map->data[r][c] = 0.0f;
                } else if (v < 0.0f) {
                    copy_map->data[r][c] = 0.0f;
                }
            }
        }
        if (has_missing) {
            FF::coutI << "Warning: Rainfall input map" << label
                      << " has missing data for the target domain; rain will be 0 there! "
                      << "Use -rainout to check effective average rainfall rate." << std::endl;
        }
        res.map = copy_map;
        res.success = true;
        res.warped = false;
        res.has_missing_data = has_missing;
        return res;
    }

    // Validate CRSs before warping
    std::string target_wkt = target_domain->projectionstring();
    GeoProjection p_target = GeoProjection::GetFromWKT(target_wkt);
    if (target_wkt.empty() || !p_target.IsValid() || p_target.IsGeneric() || p_target.GetOGRRef().IsEmpty()) {
        res.error_message = "Error: Model domain (DEM) has an invalid or missing CRS/projection; cannot warp rainfall input map" + label + ".";
        FF::coutE << res.error_message << std::endl;
        return res;
    }

    std::string rain_wkt = rain_in->projectionstring();
    GeoProjection p_rain = GeoProjection::GetFromWKT(rain_wkt);
    if (rain_wkt.empty() || !p_rain.IsValid() || p_rain.IsGeneric() || p_rain.GetOGRRef().IsEmpty()) {
        res.error_message = "Error: Rainfall input map" + label + " has an invalid or missing CRS/projection; cannot warp to model domain.";
        FF::coutE << res.error_message << std::endl;
        return res;
    }

    if (!p_rain.IsEqualTo(p_target)) {
        OGRCoordinateTransformation* poCT = OGRCreateCoordinateTransformation(p_rain.GetOGRRefP(), p_target.GetOGRRefP());
        if (poCT == nullptr) {
            res.error_message = "Error: Failed to create CRS coordinate transformation from rainfall input map" + label + " to model domain (DEM) CRS.";
            FF::coutE << res.error_message << std::endl;
            return res;
        }
        OCTDestroyCoordinateTransformation(poCT);
    }

    FF::coutI << "Warping rainfall input map" << label << " to match model domain ("
              << rain_in->nrCols() << "x" << rain_in->nrRows() << " -> "
              << target_domain->nrCols() << "x" << target_domain->nrRows() << "). "
              << "Warning: if the warping has missing data for the target domain, rain will be 0 there! "
              << "Use -rainout to check effective average rainfall rate." << std::endl;

    // Prepare source copy where MV/NaN cells are set to -FLT_MAX (matching ToGDALDataset's NoDataValue)
    GeoMapf* src_copy = rain_in->GetCopy();
    for (int r = 0; r < src_copy->nrRows(); r++) {
        for (int c = 0; c < src_copy->nrCols(); c++) {
            float v = src_copy->data[r][c];
            if (pcr::isMV(v) || std::isnan(v) || !std::isfinite(v)) {
                src_copy->data[r][c] = -FLT_MAX;
            }
        }
    }

    // Prepare target map initialized to -FLT_MAX so unwarped/nodata cells can be detected
    GeoMapf* warped = target_domain->GetCopy0();
    for (int r = 0; r < warped->nrRows(); r++) {
        for (int c = 0; c < warped->nrCols(); c++) {
            warped->data[r][c] = -FLT_MAX;
        }
    }

    bool warp_ok = true;
    try {
        if (warp_mutex) {
            std::lock_guard<std::mutex> lock(*warp_mutex);
            RasterWarp(warped, {src_copy}, "bilinear");
        } else {
            RasterWarp(warped, {src_copy}, "bilinear");
        }
    } catch (...) {
        warp_ok = false;
    }

    delete src_copy;

    if (!warp_ok) {
        delete warped;
        res.error_message = "Error: RasterWarp failed while warping rainfall input map" + label + " to model domain.";
        FF::coutE << res.error_message << std::endl;
        return res;
    }

    bool has_missing = false;
    for (int r = 0; r < warped->nrRows(); r++) {
        for (int c = 0; c < warped->nrCols(); c++) {
            float v = warped->data[r][c];
            if (pcr::isMV(v) || std::isnan(v) || !std::isfinite(v) || v <= -1e30f) {
                bool in_active_domain = true;
                if (dem_mask && r < dem_mask->nrRows() && c < dem_mask->nrCols()) {
                    if (pcr::isMV(dem_mask->data[r][c])) {
                        in_active_domain = false;
                    }
                }
                if (in_active_domain) {
                    has_missing = true;
                }
                warped->data[r][c] = 0.0f;
            } else if (v < 0.0f) {
                warped->data[r][c] = 0.0f;
            }
        }
    }

    if (has_missing) {
        FF::coutI << "Warning: Warped rainfall map" << label
                  << " has missing data for the target domain; rain has been set to 0 there! "
                  << "Use -rainout to check effective average rainfall rate." << std::endl;
    }

    res.map = warped;
    res.success = true;
    res.warped = true;
    res.has_missing_data = has_missing;
    return res;
}

#endif // RAINFALLPROCESS_H
