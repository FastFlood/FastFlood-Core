#ifndef MAPDISTANCE_H
#define MAPDISTANCE_H

#include "map/map.h"
#include <cmath>
#include <algorithm>
#include <memory>
#include <vector>
#include <cfloat>
#include "griddistance.h"

/**
 * @brief Computes Euclidean distance transform from land/source cells using the Fast Sweeping Method.
 * 
 * @param mask Input raster where values >= 0.5f (and not MV) represent source (distance = 0),
 *             and other cells represent target to compute distance to nearest source.
 * @param dx Grid spacing in meters (if <= 0, automatically computed from mask).
 * @param max_iters Number of sweep cycles (each cycle runs 4 directional sweeps).
 * @return GeoMapf* Newly allocated distance raster in meters (caller owns memory).
 */
inline GeoMapf * DistanceTransform(GeoMapf * mask, float dx = 0.0f, int max_iters = 2)
{
    if (mask == nullptr) return nullptr;

    float cell_dx = dx;
    if (cell_dx <= 0.0f) {
        cell_dx = (float)mask->CellSizeXApproximateMeters();
    }
    if (cell_dx <= 0.0f) {
        cell_dx = std::fabs(mask->cellSizeX());
    }
    if (cell_dx <= 0.0f) {
        cell_dx = 1.0f;
    }

    float cell_dy = cell_dx;
    double cs_y = mask->CellSizeYApproximateMeters();
    if (cs_y > 0.0) {
        cell_dy = (float)cs_y;
    }
    if (cell_dy <= 0.0f) {
        cell_dy = std::fabs(mask->cellSizeY());
    }
    if (cell_dy <= 0.0f) {
        cell_dy = cell_dx;
    }

    int nr_rows = mask->nrRows();
    int nr_cols = mask->nrCols();

    // Sources: values >= 0.5 (not MV); the sweeps themselves are those of griddist::SweepDistance
    std::vector<char> source((size_t)nr_rows * nr_cols, 0);
    for (int r = 0; r < nr_rows; ++r) {
        for (int c = 0; c < nr_cols; ++c) {
            float val = mask->data[r][c];
            source[(size_t)r * nr_cols + c] = (!pcr::isMV(val) && val >= 0.5f) ? 1 : 0;
        }
    }
    if (max_iters <= 0) max_iters = 2;
    std::vector<float> d = griddist::SweepDistance(source, nr_rows, nr_cols, cell_dx, cell_dy, max_iters);

    GeoMapf * dist = mask->GetCopy0();
    for (int r = 0; r < nr_rows; ++r) {
        for (int c = 0; c < nr_cols; ++c) {
            dist->data[r][c] = d[(size_t)r * nr_cols + c];
        }
    }
    return dist;
}

/**
 * @brief Computes Euclidean distance from land (cells where !isMV) in meters using Fast Sweeping Method.
 */
inline GeoMapf * DistanceTransformFromLand(GeoMapf * dem, float dx = 0.0f, int max_iters = 2)
{
    if (dem == nullptr) return nullptr;
    GeoMapf * mask = dem->GetCopy0();
    for (int r = 0; r < dem->nrRows(); ++r) {
        for (int c = 0; c < dem->nrCols(); ++c) {
            mask->data[r][c] = !pcr::isMV(dem->data[r][c]) ? 1.0f : 0.0f;
        }
    }
    GeoMapf * dist = DistanceTransform(mask, dx, max_iters);
    delete mask;
    return dist;
}

/**
 * @brief Estimates bathymetry in all missing value (MV) cells of a DEM based on a coastal gradient
 *        extending out from the existing terrain data, ensuring a seamless transition.
 * 
 * @param dem Input DEM to be modified in-place.
 * @param gradient Typical slope for coastline bathymetry (default = 0.15 m/m).
 * @param max_dist Maximum distance along existing terrain data to extend coastal slope (default = 300.0 m).
 */
inline void EstimateBathymetry(GeoMapf * dem, float gradient = 0.15f, float max_dist = 300.0f)
{
    if (dem == nullptr) return;

    if (gradient <= 0.0f) gradient = 0.15f;
    if (max_dist <= 0.0f) max_dist = 300.0f;

    int nr_rows = dem->nrRows();
    int nr_cols = dem->nrCols();

    bool has_mv = false;
    bool has_valid = false;
    for (int r = 0; r < nr_rows; ++r) {
        for (int c = 0; c < nr_cols; ++c) {
            if (pcr::isMV(dem->data[r][c])) {
                has_mv = true;
            } else {
                has_valid = true;
            }
        }
    }

    if (!has_mv || !has_valid) {
        return; // Nothing to fill or no terrain data to extend from
    }

    float cell_dx = (float)dem->CellSizeXApproximateMeters();
    if (cell_dx <= 0.0f) cell_dx = std::fabs(dem->cellSizeX());
    if (cell_dx <= 0.0f) cell_dx = 1.0f;

    float cell_dy = cell_dx;
    double cs_y = dem->CellSizeYApproximateMeters();
    if (cs_y > 0.0) cell_dy = (float)cs_y;
    if (cell_dy <= 0.0f) cell_dy = std::fabs(dem->cellSizeY());
    if (cell_dy <= 0.0f) cell_dy = cell_dx;

    const float INF_DIST = 1e30f;

    GeoMapf * dist = dem->GetCopy0();
    GeoMapf * z_edge = dem->GetCopy0();
    GeoMapf * was_mv = dem->GetCopy0();

    for (int r = 0; r < nr_rows; ++r) {
        for (int c = 0; c < nr_cols; ++c) {
            if (!pcr::isMV(dem->data[r][c])) {
                dist->data[r][c] = 0.0f;
                z_edge->data[r][c] = dem->data[r][c];
                was_mv->data[r][c] = 0.0f;
            } else {
                dist->data[r][c] = INF_DIST;
                z_edge->data[r][c] = 0.0f;
                was_mv->data[r][c] = 1.0f;
            }
        }
    }

    float inv_dx2 = 1.0f / (cell_dx * cell_dx);
    float inv_dy2 = 1.0f / (cell_dy * cell_dy);

    auto update_cell = [&](int r, int c) {
        if (was_mv->data[r][c] < 0.5f) return;

        float d_x = INF_DIST;
        float z_x = 0.0f;
        if (c > 0 && dist->data[r][c - 1] < d_x) {
            d_x = dist->data[r][c - 1];
            z_x = z_edge->data[r][c - 1];
        }
        if (c < nr_cols - 1 && dist->data[r][c + 1] < d_x) {
            d_x = dist->data[r][c + 1];
            z_x = z_edge->data[r][c + 1];
        }

        float d_y = INF_DIST;
        float z_y = 0.0f;
        if (r > 0 && dist->data[r - 1][c] < d_y) {
            d_y = dist->data[r - 1][c];
            z_y = z_edge->data[r - 1][c];
        }
        if (r < nr_rows - 1 && dist->data[r + 1][c] < d_y) {
            d_y = dist->data[r + 1][c];
            z_y = z_edge->data[r + 1][c];
        }

        float u_new = INF_DIST;
        float z_new = z_edge->data[r][c];

        if (d_x < INF_DIST && d_y < INF_DIST) {
            float a = inv_dx2 + inv_dy2;
            float b = -2.0f * (d_x * inv_dx2 + d_y * inv_dy2);
            float c_eq = d_x * d_x * inv_dx2 + d_y * d_y * inv_dy2 - 1.0f;
            float disc = b * b - 4.0f * a * c_eq;
            if (disc >= 0.0f) {
                float u_sol = (-b + std::sqrt(disc)) / (2.0f * a);
                if (u_sol > d_x && u_sol > d_y) {
                    u_new = u_sol;
                    float wx = std::max(1e-6f, (u_sol - d_x) * inv_dx2);
                    float wy = std::max(1e-6f, (u_sol - d_y) * inv_dy2);
                    z_new = (wx * z_x + wy * z_y) / (wx + wy);
                } else {
                    if (d_x + cell_dx < d_y + cell_dy) {
                        u_new = d_x + cell_dx;
                        z_new = z_x;
                    } else {
                        u_new = d_y + cell_dy;
                        z_new = z_y;
                    }
                }
            } else {
                if (d_x + cell_dx < d_y + cell_dy) {
                    u_new = d_x + cell_dx;
                    z_new = z_x;
                } else {
                    u_new = d_y + cell_dy;
                    z_new = z_y;
                }
            }
        } else if (d_x < INF_DIST) {
            u_new = d_x + cell_dx;
            z_new = z_x;
        } else if (d_y < INF_DIST) {
            u_new = d_y + cell_dy;
            z_new = z_y;
        }

        if (u_new < dist->data[r][c]) {
            dist->data[r][c] = u_new;
            z_edge->data[r][c] = z_new;
        }
    };

    // 2 cycles = 8 sweeps for full convergence
    for (int iter = 0; iter < 2; ++iter) {
        for (int r = 0; r < nr_rows; ++r) {
            for (int c = 0; c < nr_cols; ++c) {
                update_cell(r, c);
            }
        }
        for (int r = nr_rows - 1; r >= 0; --r) {
            for (int c = 0; c < nr_cols; ++c) {
                update_cell(r, c);
            }
        }
        for (int r = nr_rows - 1; r >= 0; --r) {
            for (int c = nr_cols - 1; c >= 0; --c) {
                update_cell(r, c);
            }
        }
        for (int r = 0; r < nr_rows; ++r) {
            for (int c = nr_cols - 1; c >= 0; --c) {
                update_cell(r, c);
            }
        }
    }

    // Now calculate bathymetry in MV cells within max_dist (not on domain edge)
    float d_elbow = 0.85f * max_dist;
    float delta_elbow = max_dist - d_elbow;

    for (int r = 0; r < nr_rows; ++r) {
        for (int c = 0; c < nr_cols; ++c) {
            if (was_mv->data[r][c] >= 0.5f) {
                bool is_domain_edge = false;
                if (nr_rows > 1 && (r == 0 || r == nr_rows - 1)) is_domain_edge = true;
                if (nr_cols > 1 && (c == 0 || c == nr_cols - 1)) is_domain_edge = true;

                float d = dist->data[r][c];

                // Keep outside of bath distance MV, and keep edge MV pixels as MV
                if (is_domain_edge || d > max_dist || d >= INF_DIST * 0.5f) {
                    pcr::setMV(dem->data[r][c]);
                    continue;
                }

                float z0 = z_edge->data[r][c];

                // Smooth saturation curve up to max_dist
                float d_eff = d;
                if (d >= max_dist) {
                    d_eff = max_dist;
                } else if (d > d_elbow && delta_elbow > 1e-4f) {
                    float s = (d - d_elbow) / delta_elbow;
                    d_eff = d_elbow + delta_elbow * (s + s * s - s * s * s);
                }

                // Seamless coastline connection:
                // If coastal edge elevation is above water (>0), transition down to 0
                // smoothly over a short transition distance so ocean water is not above sea level
                float z_base = z0;
                if (z0 > 0.0f) {
                    float d_trans = std::min(30.0f, max_dist * 0.1f);
                    if (d < d_trans) {
                        float w = 1.0f - d / d_trans;
                        z_base = z0 * (w * w);
                    } else {
                        z_base = 0.0f;
                    }
                }

                float z_bathy = z_base - gradient * d_eff;
                dem->data[r][c] = z_bathy;
            }
        }
    }

    // Light smoothing on filled cells to guarantee a seamless, continuous seabed surface
    GeoMapf * temp = dem->GetCopy();
    for (int pass = 0; pass < 2; ++pass) {
        for (int r = 0; r < nr_rows; ++r) {
            for (int c = 0; c < nr_cols; ++c) {
                bool is_domain_edge = false;
                if (nr_rows > 1 && (r == 0 || r == nr_rows - 1)) is_domain_edge = true;
                if (nr_cols > 1 && (c == 0 || c == nr_cols - 1)) is_domain_edge = true;

                if (was_mv->data[r][c] >= 0.5f && !is_domain_edge && !pcr::isMV(dem->data[r][c])) {
                    float sum = temp->data[r][c] * 2.0f;
                    float count = 2.0f;

                    if (r > 0 && !pcr::isMV(temp->data[r - 1][c])) {
                        sum += temp->data[r - 1][c];
                        count += 1.0f;
                    }
                    if (r < nr_rows - 1 && !pcr::isMV(temp->data[r + 1][c])) {
                        sum += temp->data[r + 1][c];
                        count += 1.0f;
                    }
                    if (c > 0 && !pcr::isMV(temp->data[r][c - 1])) {
                        sum += temp->data[r][c - 1];
                        count += 1.0f;
                    }
                    if (c < nr_cols - 1 && !pcr::isMV(temp->data[r][c + 1])) {
                        sum += temp->data[r][c + 1];
                        count += 1.0f;
                    }

                    dem->data[r][c] = sum / count;
                }
            }
        }
        if (pass == 0) {
            for (int r = 0; r < nr_rows; ++r) {
                for (int c = 0; c < nr_cols; ++c) {
                    temp->data[r][c] = dem->data[r][c];
                }
            }
        }
    }

    // Guarantee that all pixels outside bath distance and edge MV pixels remain strictly MV
    for (int r = 0; r < nr_rows; ++r) {
        for (int c = 0; c < nr_cols; ++c) {
            bool is_domain_edge = false;
            if (nr_rows > 1 && (r == 0 || r == nr_rows - 1)) is_domain_edge = true;
            if (nr_cols > 1 && (c == 0 || c == nr_cols - 1)) is_domain_edge = true;

            if (was_mv->data[r][c] >= 0.5f) {
                if (is_domain_edge || dist->data[r][c] > max_dist || dist->data[r][c] >= INF_DIST * 0.5f) {
                    pcr::setMV(dem->data[r][c]);
                }
            }
        }
    }

    delete temp;
    delete dist;
    delete z_edge;
    delete was_mv;
}

#endif // MAPDISTANCE_H
