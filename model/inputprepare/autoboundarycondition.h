#ifndef AUTOBOUNDARYCONDITION_H
#define AUTOBOUNDARYCONDITION_H

#include <cmath>
#include <algorithm>
#include <iostream>
#include <memory>
#include "map/map.h"
#include "projtools.h"
#include "geoprojection.h"
#include "geocoordtransform.h"

struct RiverGridMatchResult {
    bool found = false;
    int best_r = -1;
    int best_c = -1;
    int r_center = -1;
    int c_center = -1;
    double da_best = 0.0;     // Best matched drainage area in km^2
    double ratio_best = 1.0;  // Ratio between grid DA and real DA
    double q_val = 0.0;       // Raw sampled discharge value from data_q if provided
};

/**
 * @brief Estimates the approximate pixel size in meters (dx and dy) for a raster.
 *        Accounts for non-projected (geographic WGS84 lat/lon degrees) as well as projected CRS.
 */
inline void EstimateRasterPixelSizeMeters(GeoMapf* raster, double sample_y, double &dx_m, double &dy_m)
{
    if (!raster) {
        dx_m = 1.0;
        dy_m = 1.0;
        return;
    }

    double cell_x = std::fabs(raster->cellSizeX());
    double cell_y = std::fabs(raster->cellSizeY());

    bool is_geographic = false;
    GeoProjection p = GeoProjection::GetFromWKT(raster->projectionstring());
    if (p.IsValid() && !p.IsProjected()) {
        is_geographic = true;
    } else if (cell_x < 0.5 && std::fabs(raster->north()) <= 90.0 && std::fabs(raster->north() + raster->cellSizeY() * ((double)raster->nrRows())) <= 90.0) {
        is_geographic = true;
    }

    if (is_geographic) {
        double lat = sample_y;
        if (std::fabs(lat) > 90.0) {
            lat = raster->north() + 0.5 * raster->cellSizeY() * ((double)raster->nrRows());
        }
        lat = std::max(-89.9, std::min(89.9, lat));
        const double DEG_TO_RAD = 3.14159265358979323846 / 180.0;
        double m_per_deg_lat = 111139.0;
        double m_per_deg_lon = 111320.0 * std::cos(lat * DEG_TO_RAD);
        dx_m = std::max(0.01, cell_x * m_per_deg_lon);
        dy_m = std::max(0.01, cell_y * m_per_deg_lat);
    } else {
        dx_m = std::max(0.01, cell_x);
        dy_m = std::max(0.01, cell_y);
    }
}

/**
 * @brief Corrects discharge Q based on the ratio between real drainage area and the grid drainage area.
 */
inline double CorrectDischargeForDrainageArea(double q_val, double da_real, double da_best)
{
    return q_val * std::max(0.1, std::min(1000.0, da_real / std::max(1e-12, da_best)));
}

/**
 * @brief Generic function to search for the best drainage area / discharge match within a distance window.
 *
 * @param data_da Drainage area raster (in any coordinate system)
 * @param data_q Optional discharge raster (can be nullptr)
 * @param target_x X coordinate of the river entry point in data_da CRS
 * @param target_y Y coordinate of the river entry point in data_da CRS
 * @param da_real Actual river drainage area in km^2
 * @param da_scale Conversion multiplier for data_da values to km^2 (<= 0 for auto-detect, 1e-6 for m^2)
 * @param search_dist_meters Search distance in meters (default 27785.0 m, ~5 GloFAS cells)
 * @return RiverGridMatchResult containing match details
 */
inline RiverGridMatchResult FindBestRiverGridMatch(
    GeoMapf* data_da,
    GeoMapf* data_q,
    double target_x,
    double target_y,
    double da_real,
    double da_scale = 0.0,
    double search_dist_meters = 27785.0)
{
    RiverGridMatchResult res;
    if (!data_da) return res;

    int r_center = (target_y - data_da->north()) / data_da->cellSizeY();
    int c_center = (target_x - data_da->west()) / data_da->cellSizeX();
    res.r_center = r_center;
    res.c_center = c_center;

    double dx_m = 0.0, dy_m = 0.0;
    EstimateRasterPixelSizeMeters(data_da, target_y, dx_m, dy_m);

    int win_r = std::max(1, (int)std::round(search_dist_meters / dy_m));
    int win_c = std::max(1, (int)std::round(search_dist_meters / dx_m));

    int r_min = std::max(0, r_center - win_r);
    int r_max = std::min(data_da->nrRows() - 1, r_center + win_r);
    int c_min = std::max(0, c_center - win_c);
    int c_max = std::min(data_da->nrCols() - 1, c_center + win_c);

    if (r_min > r_max || c_min > c_max) {
        return res;
    }

    da_real = std::max(1e-12, da_real);
    double ratio_best = 1.0;
    double da_best = 0.0;
    int r_best = -1;
    int c_best = -1;
    bool found = false;

    for (int r = r_min; r <= r_max; r++) {
        for (int c = c_min; c <= c_max; c++) {
            if (!pcr::isMV(data_da->data[r][c])) {
                double raw_da = data_da->data[r][c];
                double da_val = raw_da;
                if (da_scale > 0.0) {
                    da_val *= da_scale;
                } else {
                    // Auto-detect if user grid is in m^2 vs km^2
                    if (da_val > 5000.0 * da_real && (da_val / 1000000.0) > 1e-5) {
                        da_val = da_val / 1000000.0;
                    }
                }

                if (da_val <= 0.0) continue;

                double ratio = std::max(da_val / da_real, da_real / std::max(1e-12, da_val));
                if (!found || ratio < ratio_best) {
                    ratio_best = ratio;
                    da_best = da_val;
                    r_best = r;
                    c_best = c;
                    found = true;
                }
            }
        }
    }

    if (found) {
        res.found = true;
        res.best_r = r_best;
        res.best_c = c_best;
        res.da_best = da_best;
        res.ratio_best = ratio_best;

        if (data_q) {
            // Sample data_q safely within row/col bounds
            if (data_q->nrRows() == data_da->nrRows() && data_q->nrCols() == data_da->nrCols()) {
                if (r_best >= 0 && r_best < data_q->nrRows() && c_best >= 0 && c_best < data_q->nrCols()) {
                    if (!pcr::isMV(data_q->data[r_best][c_best])) {
                        res.q_val = data_q->data[r_best][c_best];
                    }
                }
            } else {
                // Map coordinate to data_q pixel
                double best_coord_x = data_da->west() + ((double)c_best + 0.5) * data_da->cellSizeX();
                double best_coord_y = data_da->north() + ((double)r_best + 0.5) * data_da->cellSizeY();
                int rq = (best_coord_y - data_q->north()) / data_q->cellSizeY();
                int cq = (best_coord_x - data_q->west()) / data_q->cellSizeX();
                if (rq >= 0 && rq < data_q->nrRows() && cq >= 0 && cq < data_q->nrCols()) {
                    if (!pcr::isMV(data_q->data[rq][cq])) {
                        res.q_val = data_q->data[rq][cq];
                    }
                }
            }
        }
    }

    return res;
}

#endif // AUTOBOUNDARYCONDITION_H
