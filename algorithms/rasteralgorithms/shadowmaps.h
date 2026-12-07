#ifndef SHADOWMAPS_H
#define SHADOWMAPS_H

#include "map/map.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <vector>
#include <thread>

#ifndef M_PI
#define M_PI 3.141592653589793238462643383279502884
#endif

namespace SolarShadow
{
    constexpr double PI = 3.1415926535897932384626433832795;
    constexpr double DEG2RAD = PI / 180.0;
    constexpr double RAD2DEG = 180.0 / PI;

    // -------------------------------------------------------------------------
    // Solar position
    //
    // azimuthDeg:
    //   degrees clockwise from true north (0 = North, 90 = East, 180 = South, 270 = West)
    //
    // elevationDeg:
    //   degrees above horizon
    //
    // UTC decimal hour is used.
    // -------------------------------------------------------------------------

    struct SolarPosition
    {
        double azimuthDeg;
        double elevationDeg;
    };

    inline double degToRad(double x)
    {
        return x * DEG2RAD;
    }

    inline double radToDeg(double x)
    {
        return x * RAD2DEG;
    }

    inline double deg2rad(double x)
    {
        return degToRad(x);
    }

    inline double rad2deg(double x)
    {
        return radToDeg(x);
    }

    inline double clamp(double x, double lo, double hi)
    {
        return std::max(lo, std::min(hi, x));
    }

    inline double julianDay(int year, int month, int day, double hourUTC)
    {
        if (month <= 2)
        {
            --year;
            month += 12;
        }

        const int A = year / 100;
        const int B = 2 - A + A / 4;

        return std::floor(365.25 * (year + 4716))
             + std::floor(30.6001 * (month + 1))
             + day + B - 1524.5
             + hourUTC / 24.0;
    }

    inline SolarPosition solarPosition(
        double latitudeDeg,
        double longitudeDeg,
        int year,
        int month,
        int day,
        double hourUTC)
    {
        const double JD = julianDay(year, month, day, hourUTC);
        const double T = (JD - 2451545.0) / 36525.0;

        const double L0 = std::fmod(
            280.46646 + T * (36000.76983 + T * 0.0003032),
            360.0);

        const double M = 357.52911 + T * (35999.05029 - 0.0001537 * T);
        const double Mrad = degToRad(M);

        const double C =
            (1.914602 - T * (0.004817 + 0.000014 * T)) * std::sin(Mrad)
            + (0.019993 - 0.000101 * T) * std::sin(2.0 * Mrad)
            + 0.000289 * std::sin(3.0 * Mrad);

        const double trueLong = L0 + C;
        const double omega = 125.04 - 1934.136 * T;

        const double lambda = trueLong - 0.00569
            - 0.00478 * std::sin(degToRad(omega));

        const double epsilon = 23.439291 - 0.0130042 * T;

        const double lambdaRad = degToRad(lambda);
        const double epsilonRad = degToRad(epsilon);

        const double decl = std::asin(std::sin(epsilonRad) * std::sin(lambdaRad));

        const double y = std::tan(epsilonRad / 2.0) * std::tan(epsilonRad / 2.0);

        const double eqTime = 4.0 * radToDeg(
            y * std::sin(2.0 * degToRad(L0))
            - 2.0 * 0.016708634 * std::sin(Mrad)
            + 4.0 * 0.016708634 * y * std::sin(Mrad) * std::cos(2.0 * degToRad(L0))
            - 0.5 * y * y * std::sin(4.0 * degToRad(L0))
            - 1.25 * 0.016708634 * 0.016708634 * std::sin(2.0 * Mrad));

        const double trueSolarMinutes = hourUTC * 60.0 + eqTime + 4.0 * longitudeDeg;

        double hourAngleDeg = trueSolarMinutes / 4.0 - 180.0;

        while (hourAngleDeg < -180.0)
            hourAngleDeg += 360.0;

        while (hourAngleDeg > 180.0)
            hourAngleDeg -= 360.0;

        const double latRad = degToRad(latitudeDeg);
        const double haRad = degToRad(hourAngleDeg);

        const double sinElev = std::sin(latRad) * std::sin(decl)
            + std::cos(latRad) * std::cos(decl) * std::cos(haRad);

        const double elevationRad = std::asin(std::clamp(sinElev, -1.0, 1.0));

        // Azimuth measured clockwise from north.
        const double azimuthRad = std::atan2(
            std::sin(haRad),
            std::cos(haRad) * std::sin(latRad) - std::tan(decl) * std::cos(latRad));

        double azimuthDeg = radToDeg(azimuthRad) + 180.0;

        while (azimuthDeg < 0.0)
            azimuthDeg += 360.0;

        while (azimuthDeg >= 360.0)
            azimuthDeg -= 360.0;

        return {
            azimuthDeg,
            radToDeg(elevationRad)
        };
    }

    // Alias for backward compatibility
    using Position = SolarPosition;
    inline SolarPosition position(
        double latitudeDeg,
        double longitudeDeg,
        int year,
        int month,
        int day,
        double hourUTC)
    {
        return solarPosition(latitudeDeg, longitudeDeg, year, month, day, hourUTC);
    }

    // -------------------------------------------------------------------------
    // Create a GeoMapf with the same geometry as DEM.
    // -------------------------------------------------------------------------

    inline std::shared_ptr<GeoMapf> makeLike(
        const std::shared_ptr<GeoMapf>& DEM)
    {
        if (!DEM)
            return nullptr;

        MaskedRaster<float> raster(
            DEM->data.nr_rows(),
            DEM->data.nr_cols(),
            DEM->data.north(),
            DEM->data.west(),
            std::abs(DEM->cellSizeX()),
            DEM->data.cell_sizeY());

        return std::make_shared<GeoMapf>(
            std::move(raster),
            DEM->projectionstring(),
            "");
    }

    inline std::shared_ptr<GeoMapf> makeLike(GeoMapf* DEM)
    {
        if (!DEM)
            return nullptr;

        MaskedRaster<float> raster(
            DEM->data.nr_rows(),
            DEM->data.nr_cols(),
            DEM->data.north(),
            DEM->data.west(),
            std::abs(DEM->cellSizeX()),
            DEM->data.cell_sizeY());

        return std::make_shared<GeoMapf>(
            std::move(raster),
            DEM->projectionstring(),
            "");
    }

    // -------------------------------------------------------------------------
    // Directional horizon sweep
    //
    // Returns:
    //   1.0 = sunlight reaches the cell
    //   0.0 = terrain-shadowed
    //   MV  = DEM cell is MV
    //
    // Solar azimuth is clockwise from true north.
    //
    // The sweep proceeds from the sun-facing edge towards the opposite edge.
    //
    // Complexity:
    //   O(number_of_cells)
    // rather than O(number_of_cells * DEM diameter).
    // -------------------------------------------------------------------------

    inline void shadowSweepInto(
        const std::shared_ptr<GeoMapf>& DEM,
        double solarAzimuthDeg,
        double solarElevationDeg,
        const std::shared_ptr<GeoMapf>& result,
        std::vector<float>& horizonTan,
        std::vector<float>& horizonDistance)
    {
        if (!DEM || !result)
            return;

        const int rows = DEM->data.nr_rows();
        const int cols = DEM->data.nr_cols();
        if (rows <= 0 || cols <= 0)
            return;

        const std::size_t n = static_cast<std::size_t>(rows) * cols;
        if (horizonTan.size() < n)
            horizonTan.resize(n);
        if (horizonDistance.size() < n)
            horizonDistance.resize(n);

        double cellX = std::abs(DEM->cellSizeX());
        double cellY = std::abs(DEM->data.cell_sizeY());
        if (cellX <= 0.0) cellX = 1.0;
        if (cellY <= 0.0) cellY = 1.0;

        const double az = degToRad(solarAzimuthDeg);

        // Direction from a target cell TOWARDS the sun.
        // East  = sin(A)
        // North = cos(A)
        // Raster row increases towards south, hence:
        const double dirX = std::sin(az);
        const double dirY = -std::cos(az);

        const double absX = std::abs(dirX);
        const double absY = std::abs(dirY);

        const float invalid = -std::numeric_limits<float>::infinity();

        std::fill(horizonTan.begin(), horizonTan.begin() + n, invalid);
        std::fill(horizonDistance.begin(), horizonDistance.begin() + n, 0.0f);

        // ---------------------------------------------------------------------
        // Solar elevation: no terrain shadow calculation is necessary below horizon.
        // ---------------------------------------------------------------------

        if (solarElevationDeg <= 0.0)
        {
            for (int r = 0; r < rows; ++r)
            {
                for (int c = 0; c < cols; ++c)
                {
                    if (pcr::isMV(DEM->data[r][c]))
                    {
                        pcr::setMV(result->data[r][c]);
                    }
                    else
                    {
                        result->data[r][c] = 0.0f;
                    }
                }
            }
            return;
        }

        const double sunTan = std::tan(degToRad(solarElevationDeg));

        // ---------------------------------------------------------------------
        // Decide which raster axis is the sweep axis.
        // If the sun direction is mostly east/west, sweep columns.
        // Otherwise sweep rows.
        // ---------------------------------------------------------------------

        if (absX >= absY)
        {
            // ================================================================
            // COLUMN SWEEP
            // ================================================================

            const int dc = (dirX > 0.0) ? 1 : -1;
            const int startCol = (dc > 0) ? cols - 1 : 0;
            const int endCol = (dc > 0) ? -1 : cols;

            // Ideal upwind row displacement for one column step.
            // Accounts for non-square cell aspect ratio.
            const double rowShift = (dirY / absX) * (cellX / cellY);

            for (int c = startCol; c != endCol; c -= dc)
            {
                const int upCol = c + dc;
                const bool upwindOutside = (upCol < 0 || upCol >= cols);

                for (int r = 0; r < rows; ++r)
                {
                    const std::size_t idx = static_cast<std::size_t>(r) * cols + c;
                    const float z = DEM->data[r][c];

                    if (pcr::isMV(z))
                    {
                        pcr::setMV(result->data[r][c]);
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        continue;
                    }

                    if (upwindOutside)
                    {
                        // Cell lies on the sunward border of the DEM: no raster terrain blocks the sun.
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        result->data[r][c] = 1.0f;
                        continue;
                    }

                    float bestHorizon = invalid;
                    float bestDistance = 0.0f;

                    // ---------------------------------------------------------
                    // Check the two raster cells surrounding the ideal upwind location.
                    // ---------------------------------------------------------

                    const double idealRow = static_cast<double>(r) + rowShift;
                    const int r0 = static_cast<int>(std::floor(idealRow));
                    const int candidates[2] = { r0, r0 + 1 };

                    for (int k = 0; k < 2; ++k)
                    {
                        const int rr = candidates[k];
                        if (rr < 0 || rr >= rows)
                            continue;

                        const float zp = DEM->data[rr][upCol];
                        if (pcr::isMV(zp))
                            continue;

                        const double dx = cellX;
                        const double dy = (static_cast<double>(rr) - r) * cellY;
                        const double d = std::sqrt(dx * dx + dy * dy);
                        if (d <= 0.0)
                            continue;

                        // Immediate predecessor itself
                        const float localSlope = static_cast<float>((static_cast<double>(zp) - z) / d);
                        if (localSlope > bestHorizon)
                        {
                            bestHorizon = localSlope;
                            bestDistance = static_cast<float>(d);
                        }

                        // Propagate predecessor's horizon
                        const std::size_t pidx = static_cast<std::size_t>(rr) * cols + upCol;
                        const float oldH = horizonTan[pidx];
                        if (!std::isfinite(oldH))
                            continue;

                        const float oldD = horizonDistance[pidx];
                        if (oldD <= 0.0f)
                            continue;

                        const double blockerZ = static_cast<double>(zp) + static_cast<double>(oldH) * oldD;
                        const double newD = oldD + d;
                        const float propagated = static_cast<float>((blockerZ - z) / newD);

                        if (propagated > bestHorizon)
                        {
                            bestHorizon = propagated;
                            bestDistance = static_cast<float>(newD);
                        }
                    }

                    horizonTan[idx] = bestHorizon;
                    horizonDistance[idx] = bestDistance;

                    // Terrain blocks the sun if its horizon slope exceeds tan(solarElevation)
                    result->data[r][c] = (bestHorizon >= sunTan) ? 0.0f : 1.0f;
                }
            }
        }
        else
        {
            // ================================================================
            // ROW SWEEP
            // ================================================================

            const int dr = (dirY > 0.0) ? 1 : -1;
            const int startRow = (dr > 0) ? rows - 1 : 0;
            const int endRow = (dr > 0) ? -1 : rows;

            // Ideal upwind column displacement for one row step.
            const double colShift = (dirX / absY) * (cellY / cellX);

            for (int r = startRow; r != endRow; r -= dr)
            {
                const int upRow = r + dr;
                const bool upwindOutside = (upRow < 0 || upRow >= rows);

                for (int c = 0; c < cols; ++c)
                {
                    const std::size_t idx = static_cast<std::size_t>(r) * cols + c;
                    const float z = DEM->data[r][c];

                    if (pcr::isMV(z))
                    {
                        pcr::setMV(result->data[r][c]);
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        continue;
                    }

                    if (upwindOutside)
                    {
                        // Cell lies on the sunward border of the DEM: no raster terrain blocks the sun.
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        result->data[r][c] = 1.0f;
                        continue;
                    }

                    float bestHorizon = invalid;
                    float bestDistance = 0.0f;

                    const double idealCol = static_cast<double>(c) + colShift;
                    const int c0 = static_cast<int>(std::floor(idealCol));
                    const int candidates[2] = { c0, c0 + 1 };

                    for (int k = 0; k < 2; ++k)
                    {
                        const int cc = candidates[k];
                        if (cc < 0 || cc >= cols)
                            continue;

                        const float zp = DEM->data[upRow][cc];
                        if (pcr::isMV(zp))
                            continue;

                        const double dy = cellY;
                        const double dx = (static_cast<double>(cc) - c) * cellX;
                        const double d = std::sqrt(dx * dx + dy * dy);
                        if (d <= 0.0)
                            continue;

                        // Immediate predecessor
                        const float localSlope = static_cast<float>((static_cast<double>(zp) - z) / d);
                        if (localSlope > bestHorizon)
                        {
                            bestHorizon = localSlope;
                            bestDistance = static_cast<float>(d);
                        }

                        // Propagate predecessor horizon
                        const std::size_t pidx = static_cast<std::size_t>(upRow) * cols + cc;
                        const float oldH = horizonTan[pidx];
                        if (!std::isfinite(oldH))
                            continue;

                        const float oldD = horizonDistance[pidx];
                        if (oldD <= 0.0f)
                            continue;

                        const double blockerZ = static_cast<double>(zp) + static_cast<double>(oldH) * oldD;
                        const double newD = oldD + d;
                        const float propagated = static_cast<float>((blockerZ - z) / newD);

                        if (propagated > bestHorizon)
                        {
                            bestHorizon = propagated;
                            bestDistance = static_cast<float>(newD);
                        }
                    }

                    horizonTan[idx] = bestHorizon;
                    horizonDistance[idx] = bestDistance;

                    result->data[r][c] = (bestHorizon >= sunTan) ? 0.0f : 1.0f;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Convenience wrapper.
    //
    // Only one output map is allocated.
    // Horizon information lives in vectors rather than additional GeoMapf's.
    // -------------------------------------------------------------------------

    inline std::shared_ptr<GeoMapf> shadowMap(
        const std::shared_ptr<GeoMapf>& DEM,
        double solarAzimuthDeg,
        double solarElevationDeg)
    {
        if (!DEM)
            return nullptr;

        const int rows = DEM->data.nr_rows();
        const int cols = DEM->data.nr_cols();
        if (rows <= 0 || cols <= 0)
            return nullptr;

        auto result = makeLike(DEM);

        const std::size_t n = static_cast<std::size_t>(rows) * cols;
        std::vector<float> horizonTan(n);
        std::vector<float> horizonDistance(n);

        shadowSweepInto(
            DEM,
            solarAzimuthDeg,
            solarElevationDeg,
            result,
            horizonTan,
            horizonDistance);

        return result;
    }

    inline std::shared_ptr<GeoMapf> shadowMap(
        GeoMapf* DEM,
        double solarAzimuthDeg,
        double solarElevationDeg)
    {
        if (!DEM)
            return nullptr;
        std::shared_ptr<GeoMapf> sp(DEM, [](GeoMapf*) {});
        return shadowMap(sp, solarAzimuthDeg, solarElevationDeg);
    }

    // -------------------------------------------------------------------------
    // Approximate astronomical daylight duration.
    //
    // Uses latitude only for the declination/hour-angle calculation.
    // -------------------------------------------------------------------------

    inline double daylightHours(
        double latitudeDeg,
        int year,
        int month,
        int day)
    {
        const double JD = julianDay(year, month, day, 12.0);
        const double T = (JD - 2451545.0) / 36525.0;

        const double M = 357.52911 + T * (35999.05029 - 0.0001537 * T);

        const double lambda = 280.46646
            + T * (36000.76983 + T * 0.0003032)
            + (1.914602 - T * (0.004817 + 0.000014 * T)) * std::sin(degToRad(M))
            + 0.019993 * std::sin(2.0 * degToRad(M))
            + 0.000289 * std::sin(3.0 * degToRad(M));

        const double epsilon = 23.439291 - 0.0130042 * T;

        const double decl = std::asin(std::sin(degToRad(epsilon)) * std::sin(degToRad(lambda)));

        // Standard approximate sunrise/sunset zenith.
        const double zenith = degToRad(90.833);
        const double lat = degToRad(latitudeDeg);

        double cosH = (std::cos(zenith) - std::sin(lat) * std::sin(decl))
                    / (std::cos(lat) * std::cos(decl));

        if (cosH <= -1.0)
            return 24.0; // Polar day
        if (cosH >= 1.0)
            return 0.0;  // Polar night

        cosH = std::clamp(cosH, -1.0, 1.0);
        const double H = std::acos(cosH);

        return 2.0 * radToDeg(H) / 15.0;
    }

    inline double daylightHours(
        double latitudeDeg,
        double /*longitudeDeg*/,
        int year,
        int month,
        int day)
    {
        return daylightHours(latitudeDeg, year, month, day);
    }

    // -------------------------------------------------------------------------
    // Daily sun hours.
    //
    // nSteps samples the daylight period.
    //
    // Example:
    //   nSteps = 12
    // means 12 equal-duration solar samples.
    //
    // Each sample contributes:
    //   daylightHours / nSteps
    // if terrain allows sunlight at that sample.
    //
    // Multithreaded across the solar sample steps using std::thread.
    // -------------------------------------------------------------------------

    inline std::shared_ptr<GeoMapf> dailySunHours(
        const std::shared_ptr<GeoMapf>& DEM,
        double latitudeDeg,
        double longitudeDeg,
        int year,
        int month,
        int day,
        int nSteps = 12)
    {
        if (!DEM)
            return nullptr;

        const int rows = DEM->data.nr_rows();
        const int cols = DEM->data.nr_cols();
        if (rows <= 0 || cols <= 0)
            return nullptr;

        nSteps = std::max(1, nSteps);

        auto result = makeLike(DEM);
        const std::size_t n = static_cast<std::size_t>(rows) * cols;

        // Initialize result.
        // MV DEM -> MV result.
        // Valid DEM -> 0 sun hours.
        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                if (pcr::isMV(DEM->data[r][c]))
                    pcr::setMV(result->data[r][c]);
                else
                    result->data[r][c] = 0.0f;
            }
        }

        const double daylight = daylightHours(latitudeDeg, year, month, day);
        if (daylight <= 0.0)
            return result;

        const double sunrise = 12.0 - daylight / 2.0;
        const double dt = daylight / static_cast<double>(nSteps);

        struct SolarSample
        {
            double azimuthDeg;
            double elevationDeg;
        };

        std::vector<SolarSample> activeSamples;
        activeSamples.reserve(nSteps);

        // Midpoint sampling avoids placing samples exactly at sunrise and sunset.
        for (int step = 0; step < nSteps; ++step)
        {
            const double utcHour = sunrise + (static_cast<double>(step) + 0.5) * dt;
            const SolarPosition sun = solarPosition(
                latitudeDeg,
                longitudeDeg,
                year,
                month,
                day,
                utcHour);

            if (sun.elevationDeg > 0.0)
            {
                activeSamples.push_back({ sun.azimuthDeg, sun.elevationDeg });
            }
        }

        if (activeSamples.empty())
            return result;

        const unsigned int hw = std::thread::hardware_concurrency();
        const unsigned int numThreads = std::clamp(hw == 0 ? 2u : hw, 1u, static_cast<unsigned int>(activeSamples.size()));

        if (numThreads <= 1)
        {
            auto shadow = makeLike(DEM);
            std::vector<float> horizonTan(n);
            std::vector<float> horizonDistance(n);

            for (const auto& sample : activeSamples)
            {
                shadowSweepInto(
                    DEM,
                    sample.azimuthDeg,
                    sample.elevationDeg,
                    shadow,
                    horizonTan,
                    horizonDistance);

                for (int r = 0; r < rows; ++r)
                {
                    for (int c = 0; c < cols; ++c)
                    {
                        if (pcr::isMV(DEM->data[r][c]))
                            continue;

                        if (shadow->data[r][c] > 0.5f)
                        {
                            result->data[r][c] += static_cast<float>(dt);
                        }
                    }
                }
            }
        }
        else
        {
            // Multithreaded execution across samples.
            // Each thread maintains its own shadow map, horizon buffers, and thread-local hours accumulator.
            std::vector<std::vector<float>> threadHours(numThreads, std::vector<float>(n, 0.0f));
            std::vector<std::thread> workers;
            workers.reserve(numThreads);

            for (unsigned int t = 0; t < numThreads; ++t)
            {
                workers.emplace_back([&, t]()
                {
                    auto shadow = makeLike(DEM);
                    std::vector<float> horizonTan(n);
                    std::vector<float> horizonDistance(n);
                    auto& localHours = threadHours[t];

                    for (std::size_t i = t; i < activeSamples.size(); i += numThreads)
                    {
                        const auto& sample = activeSamples[i];
                        shadowSweepInto(
                            DEM,
                            sample.azimuthDeg,
                            sample.elevationDeg,
                            shadow,
                            horizonTan,
                            horizonDistance);

                        for (int r = 0; r < rows; ++r)
                        {
                            for (int c = 0; c < cols; ++c)
                            {
                                const std::size_t idx = static_cast<std::size_t>(r) * cols + c;
                                if (pcr::isMV(DEM->data[r][c]))
                                    continue;

                                if (shadow->data[r][c] > 0.5f)
                                {
                                    localHours[idx] += static_cast<float>(dt);
                                }
                            }
                        }
                    }
                });
            }

            for (auto& w : workers)
            {
                if (w.joinable())
                    w.join();
            }

            for (unsigned int t = 0; t < numThreads; ++t)
            {
                const auto& localHours = threadHours[t];
                for (int r = 0; r < rows; ++r)
                {
                    for (int c = 0; c < cols; ++c)
                    {
                        if (!pcr::isMV(DEM->data[r][c]))
                        {
                            result->data[r][c] += localHours[static_cast<std::size_t>(r) * cols + c];
                        }
                    }
                }
            }
        }

        // Numerical safety: never exceed astronomical daylight.
        const float maxHours = static_cast<float>(daylight);
        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                if (pcr::isMV(DEM->data[r][c]))
                    continue;

                result->data[r][c] = std::clamp(
                    result->data[r][c],
                    0.0f,
                    maxHours);
            }
        }

        return result;
    }

    inline std::shared_ptr<GeoMapf> dailySunHours(
        GeoMapf* DEM,
        double latitudeDeg,
        double longitudeDeg,
        int year,
        int month,
        int day,
        int nSteps = 12)
    {
        if (!DEM)
            return nullptr;
        std::shared_ptr<GeoMapf> sp(DEM, [](GeoMapf*) {});
        return dailySunHours(sp, latitudeDeg, longitudeDeg, year, month, day, nSteps);
    }

    // -------------------------------------------------------------------------
    // Clear-sky solar radiation model (Bird & Ineichen)
    // Pure geometric and elevation function of (lat, lon, datetime, elevation).
    // Computes Direct Normal Irradiance (DNI / Idir),
    // Diffuse Horizontal Irradiance (DHI / Idiff), and Global Horizontal (GHI).
    // -------------------------------------------------------------------------
    struct ClearSkyRadiation
    {
        double dni;         // Direct normal irradiance [W/m^2] (Idir beam)
        double dhi;         // Diffuse horizontal irradiance [W/m^2] (Idiff)
        double ghi;         // Global horizontal irradiance [W/m^2] (GHI)
        double zenithDeg;   // Solar zenith angle [degrees]
        double elevationDeg;// Solar elevation angle [degrees]
        double azimuthDeg;  // Solar azimuth angle [degrees]
    };

    inline int dayOfYear(int year, int month, int day)
    {
        static const int daysBeforeMonth[12] = {
            0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334
        };
        int doy = daysBeforeMonth[month - 1] + day;
        bool isLeap = (year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
        if (isLeap && month > 2)
            doy += 1;
        return doy;
    }

    inline ClearSkyRadiation clearSkySolarRadiation(
        double latitudeDeg,
        double longitudeDeg,
        int year,
        int month,
        int day,
        double hourUTC,
        double elevationM = 0.0)
    {
        SolarPosition sun = solarPosition(latitudeDeg, longitudeDeg, year, month, day, hourUTC);
        double elev = sun.elevationDeg;
        double zen = std::max(0.0, 90.0 - elev);

        ClearSkyRadiation rad;
        rad.azimuthDeg = sun.azimuthDeg;
        rad.elevationDeg = elev;
        rad.zenithDeg = zen;
        rad.dni = 0.0;
        rad.dhi = 0.0;
        rad.ghi = 0.0;

        if (elev <= 0.0)
        {
            return rad;
        }

        const int doy = dayOfYear(year, month, day);
        const double dayAngle = 2.0 * PI * (doy - 1) / 365.0;

        // Extraterrestrial solar irradiance (Solar constant Isc = 1367 W/m^2)
        const double Isc = 1367.0;
        const double E0 = 1.000110 + 0.034221 * std::cos(dayAngle) + 0.001280 * std::sin(dayAngle)
                        + 0.000719 * std::cos(2.0 * dayAngle) + 0.000077 * std::sin(2.0 * dayAngle);
        const double I0 = Isc * E0;

        const double zenRad = degToRad(zen);
        const double cosZen = std::max(1e-4, std::cos(zenRad));

        // Relative optical air mass (Kasten and Young, 1989)
        double AM = 1.0 / (cosZen + 0.50572 * std::pow(std::max(0.01, 96.07995 - zen), -1.6364));
        if (AM < 1.0) AM = 1.0;

        // Pressure correction with elevation
        double elevClamp = std::clamp(elevationM, -500.0, 9000.0);
        double presRatio = std::exp(-elevClamp / 8434.5);
        double AMp = AM * presRatio;

        // Rayleigh transmittance (Bird and Hulstrom 1981)
        double Tr = std::exp(-0.0903 * std::pow(AMp, 0.84) * (1.0 + AMp - std::pow(AMp, 1.01)));
        Tr = std::clamp(Tr, 0.0, 1.0);

        // Ozone transmittance (assuming typical clear sky ozone column ~ 0.35 cm)
        double U3 = 0.35 * AM;
        double To = 1.0 - 0.1611 * U3 * std::pow(1.0 + 139.48 * U3, -0.3035)
                    - 0.002715 * U3 / (1.0 + 0.044 * U3 + 0.0003 * U3 * U3);
        To = std::clamp(To, 0.0, 1.0);

        // Mixed gases transmittance
        double Tmg = std::exp(-0.0127 * std::pow(AMp, 0.26));
        Tmg = std::clamp(Tmg, 0.0, 1.0);

        // Water vapor transmittance (precipitable water w ~ 1.5 cm standard summer)
        double w = 1.5;
        double Uw = w * AMp;
        double Tw = 1.0 - 2.4959 * Uw / (std::pow(1.0 + 79.034 * Uw, 0.6828) + 6.385 * Uw);
        Tw = std::clamp(Tw, 0.0, 1.0);

        // Aerosol transmittance (AOD at 500nm ~ 0.10 for clean summer sky)
        double tauA = 0.10;
        double Ta = std::exp(-std::pow(tauA, 0.873) * (1.0 + tauA - std::pow(tauA, 0.7088)) * std::pow(AM, 0.9108));
        Ta = std::clamp(Ta, 0.0, 1.0);

        // Direct Normal Irradiance (Bird clear-sky model)
        double dni = 0.9662 * I0 * Tr * To * Tmg * Tw * Ta;
        rad.dni = std::max(0.0, dni);

        // Diffuse Horizontal Irradiance (Rayleigh + aerosol scattering)
        double Taa = 1.0 - 0.1 * (1.0 - AM + std::pow(AM, 1.06)) * (1.0 - Ta);
        Taa = std::clamp(Taa, 0.0, 1.0);

        double Id_rayleigh = 0.79 * I0 * cosZen * To * Tmg * Tw * Taa * 0.5 * (1.0 - Tr)
                             / std::max(0.1, 1.0 - AM + std::pow(AM, 1.02));
        double Id_aerosol = 0.79 * I0 * cosZen * To * Tmg * Tw * 0.85 * (1.0 - Ta)
                            / std::max(0.1, 1.0 - AM + std::pow(AM, 1.02));
        double dhi = std::max(0.0, Id_rayleigh + Id_aerosol);
        rad.dhi = dhi;

        // Global Horizontal Irradiance
        rad.ghi = rad.dni * cosZen + rad.dhi;

        return rad;
    }

    // -------------------------------------------------------------------------
    // Directional horizon slope sweep
    // Computes max tan(horizon_elevation) in direction azimuthDeg for every cell.
    // -------------------------------------------------------------------------
    inline void horizonSlopeSweep(
        const std::shared_ptr<GeoMapf>& surface,
        double azimuthDeg,
        std::vector<float>& horizonTan,
        std::vector<float>& horizonDistance)
    {
        if (!surface) return;
        const int rows = surface->data.nr_rows();
        const int cols = surface->data.nr_cols();
        if (rows <= 0 || cols <= 0) return;

        const std::size_t n = static_cast<std::size_t>(rows) * cols;
        if (horizonTan.size() < n) horizonTan.resize(n);
        if (horizonDistance.size() < n) horizonDistance.resize(n);

        double cellX = std::abs(surface->cellSizeX());
        double cellY = std::abs(surface->data.cell_sizeY());
        if (cellX <= 0.0) cellX = 1.0;
        if (cellY <= 0.0) cellY = 1.0;

        const double az = degToRad(azimuthDeg);
        const double dirX = std::sin(az);
        const double dirY = -std::cos(az);
        const double absX = std::abs(dirX);
        const double absY = std::abs(dirY);

        const float invalid = -std::numeric_limits<float>::infinity();
        std::fill(horizonTan.begin(), horizonTan.begin() + n, invalid);
        std::fill(horizonDistance.begin(), horizonDistance.begin() + n, 0.0f);

        if (absX >= absY)
        {
            const int dc = (dirX > 0.0) ? 1 : -1;
            const int startCol = (dc > 0) ? cols - 1 : 0;
            const int endCol = (dc > 0) ? -1 : cols;
            const double rowShift = (dirY / absX) * (cellX / cellY);

            for (int c = startCol; c != endCol; c -= dc)
            {
                const int upCol = c + dc;
                const bool upwindOutside = (upCol < 0 || upCol >= cols);

                for (int r = 0; r < rows; ++r)
                {
                    const std::size_t idx = static_cast<std::size_t>(r) * cols + c;
                    const float z = surface->data[r][c];
                    if (pcr::isMV(z))
                    {
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        continue;
                    }

                    if (upwindOutside)
                    {
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        continue;
                    }

                    float bestHorizon = invalid;
                    float bestDistance = 0.0f;

                    const double idealRow = static_cast<double>(r) + rowShift;
                    const int r0 = static_cast<int>(std::floor(idealRow));
                    const int candidates[2] = { r0, r0 + 1 };

                    for (int k = 0; k < 2; ++k)
                    {
                        const int rr = candidates[k];
                        if (rr < 0 || rr >= rows) continue;
                        const float zp = surface->data[rr][upCol];
                        if (pcr::isMV(zp)) continue;

                        const double dx = cellX;
                        const double dy = (static_cast<double>(rr) - r) * cellY;
                        const double d = std::sqrt(dx * dx + dy * dy);
                        if (d <= 0.0) continue;

                        const float localSlope = static_cast<float>((static_cast<double>(zp) - z) / d);
                        if (localSlope > bestHorizon)
                        {
                            bestHorizon = localSlope;
                            bestDistance = static_cast<float>(d);
                        }

                        const std::size_t pidx = static_cast<std::size_t>(rr) * cols + upCol;
                        const float oldH = horizonTan[pidx];
                        if (!std::isfinite(oldH)) continue;
                        const float oldD = horizonDistance[pidx];
                        if (oldD <= 0.0f) continue;

                        const double blockerZ = static_cast<double>(zp) + static_cast<double>(oldH) * oldD;
                        const double newD = oldD + d;
                        const float propagated = static_cast<float>((blockerZ - z) / newD);
                        if (propagated > bestHorizon)
                        {
                            bestHorizon = propagated;
                            bestDistance = static_cast<float>(newD);
                        }
                    }

                    horizonTan[idx] = bestHorizon;
                    horizonDistance[idx] = bestDistance;
                }
            }
        }
        else
        {
            const int dr = (dirY > 0.0) ? 1 : -1;
            const int startRow = (dr > 0) ? rows - 1 : 0;
            const int endRow = (dr > 0) ? -1 : rows;
            const double colShift = (dirX / absY) * (cellY / cellX);

            for (int r = startRow; r != endRow; r -= dr)
            {
                const int upRow = r + dr;
                const bool upwindOutside = (upRow < 0 || upRow >= rows);

                for (int c = 0; c < cols; ++c)
                {
                    const std::size_t idx = static_cast<std::size_t>(r) * cols + c;
                    const float z = surface->data[r][c];
                    if (pcr::isMV(z))
                    {
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        continue;
                    }

                    if (upwindOutside)
                    {
                        horizonTan[idx] = invalid;
                        horizonDistance[idx] = 0.0f;
                        continue;
                    }

                    float bestHorizon = invalid;
                    float bestDistance = 0.0f;

                    const double idealCol = static_cast<double>(c) + colShift;
                    const int c0 = static_cast<int>(std::floor(idealCol));
                    const int candidates[2] = { c0, c0 + 1 };

                    for (int k = 0; k < 2; ++k)
                    {
                        const int cc = candidates[k];
                        if (cc < 0 || cc >= cols) continue;
                        const float zp = surface->data[upRow][cc];
                        if (pcr::isMV(zp)) continue;

                        const double dy = cellY;
                        const double dx = (static_cast<double>(cc) - c) * cellX;
                        const double d = std::sqrt(dx * dx + dy * dy);
                        if (d <= 0.0) continue;

                        const float localSlope = static_cast<float>((static_cast<double>(zp) - z) / d);
                        if (localSlope > bestHorizon)
                        {
                            bestHorizon = localSlope;
                            bestDistance = static_cast<float>(d);
                        }

                        const std::size_t pidx = static_cast<std::size_t>(upRow) * cols + cc;
                        const float oldH = horizonTan[pidx];
                        if (!std::isfinite(oldH)) continue;
                        const float oldD = horizonDistance[pidx];
                        if (oldD <= 0.0f) continue;

                        const double blockerZ = static_cast<double>(zp) + static_cast<double>(oldH) * oldD;
                        const double newD = oldD + d;
                        const float propagated = static_cast<float>((blockerZ - z) / newD);
                        if (propagated > bestHorizon)
                        {
                            bestHorizon = propagated;
                            bestDistance = static_cast<float>(newD);
                        }
                    }

                    horizonTan[idx] = bestHorizon;
                    horizonDistance[idx] = bestDistance;
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Sky View Factor (SVF) calculation
    // Multi-directional horizon sweep around the azimuth circle.
    // Accounts for both buildings and vegetation canopy with canopy transmissivity.
    // -------------------------------------------------------------------------
    inline std::shared_ptr<GeoMapf> skyViewFactor(
        const std::shared_ptr<GeoMapf>& DEM,
        const std::shared_ptr<GeoMapf>& BH,
        const std::shared_ptr<GeoMapf>& CH,
        float canopyTransmissivity = 0.1f,
        int nDirections = 16)
    {
        if (!DEM) return nullptr;
        const int rows = DEM->data.nr_rows();
        const int cols = DEM->data.nr_cols();
        if (rows <= 0 || cols <= 0) return nullptr;

        nDirections = std::max(4, nDirections);
        const std::size_t n = static_cast<std::size_t>(rows) * cols;

        // Prepare surface with buildings: DTM + BH
        auto surfaceBldg = makeLike(DEM);
        // Prepare surface with canopy: DTM + CH
        auto surfaceVeg = makeLike(DEM);

        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                float z = DEM->data[r][c];
                if (pcr::isMV(z))
                {
                    pcr::setMV(surfaceBldg->data[r][c]);
                    pcr::setMV(surfaceVeg->data[r][c]);
                }
                else
                {
                    float bh = (BH && !pcr::isMV(BH->data[r][c])) ? std::max(0.0f, BH->data[r][c]) : 0.0f;
                    float ch = (CH && !pcr::isMV(CH->data[r][c])) ? std::max(0.0f, CH->data[r][c]) : 0.0f;
                    surfaceBldg->data[r][c] = z + bh;
                    surfaceVeg->data[r][c] = z + ch;
                }
            }
        }

        auto svfResult = makeLike(DEM);
        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                if (pcr::isMV(DEM->data[r][c]))
                    pcr::setMV(svfResult->data[r][c]);
                else
                    svfResult->data[r][c] = 0.0f;
            }
        }

        std::vector<float> dirWeights(nDirections, 1.0f / static_cast<float>(nDirections));

        std::vector<float> horizonTanBldg(n);
        std::vector<float> horizonDistBldg(n);
        std::vector<float> horizonTanVeg(n);
        std::vector<float> horizonDistVeg(n);

        float tau = std::clamp(canopyTransmissivity, 0.0f, 1.0f);

        for (int d = 0; d < nDirections; ++d)
        {
            double az = d * (360.0 / static_cast<double>(nDirections));

            horizonSlopeSweep(surfaceBldg, az, horizonTanBldg, horizonDistBldg);
            horizonSlopeSweep(surfaceVeg, az, horizonTanVeg, horizonDistVeg);

            float weight = dirWeights[d];

            for (int r = 0; r < rows; ++r)
            {
                for (int c = 0; c < cols; ++c)
                {
                    if (pcr::isMV(DEM->data[r][c])) continue;

                    std::size_t idx = static_cast<std::size_t>(r) * cols + c;

                    // Obstruction from buildings
                    float slopeBldg = std::max(0.0f, horizonTanBldg[idx]);
                    // cos^2(theta) = 1 / (1 + slope^2)
                    float svfBldg = 1.0f / (1.0f + slopeBldg * slopeBldg);

                    // Obstruction from vegetation canopy
                    float slopeVeg = std::max(0.0f, horizonTanVeg[idx]);
                    float svfVeg = 1.0f / (1.0f + slopeVeg * slopeVeg);

                    // Combined directional SVF:
                    // Buildings block completely; vegetation canopy transmits tau.
                    float svfDir = svfBldg;
                    if (svfVeg < svfBldg)
                    {
                        // Vegetation blocks a portion of the sky not already blocked by buildings
                        svfDir = svfBldg - (1.0f - tau) * (svfBldg - svfVeg);
                    }

                    svfResult->data[r][c] += svfDir * weight;
                }
            }
        }

        // Account for overhead vegetation canopy (Beer-Lambert extinction with canopy height)
        if (CH)
        {
            for (int r = 0; r < rows; ++r)
            {
                for (int c = 0; c < cols; ++c)
                {
                    if (pcr::isMV(svfResult->data[r][c])) continue;
                    float ch = (CH && !pcr::isMV(CH->data[r][c])) ? std::max(0.0f, CH->data[r][c]) : 0.0f;
                    if (ch > 0.0f)
                    {
                        // Continuous zenith view reduction proportional to canopy depth
                        float overheadFactor = tau + (1.0f - tau) * std::exp(-0.2f * ch);
                        svfResult->data[r][c] *= overheadFactor;
                    }
                    svfResult->data[r][c] = std::clamp(svfResult->data[r][c], 0.01f, 1.0f);
                }
            }
        }

        return svfResult;
    }

    // -------------------------------------------------------------------------
    // Dual-surface canopy shadow sweep
    // Runs shadow sweep on:
    //   1) DTM + Buildings (buildings shade 100%)
    //   2) DTM + Forest Canopy (forest shades with transmissivity tau, default 0.1)
    // Returns direct beam factor map in [0.0, 1.0].
    // -------------------------------------------------------------------------
    inline std::shared_ptr<GeoMapf> shadowSweepCanopy(
        const std::shared_ptr<GeoMapf>& DEM,
        const std::shared_ptr<GeoMapf>& BH,
        const std::shared_ptr<GeoMapf>& CH,
        double solarAzimuthDeg,
        double solarElevationDeg,
        float canopyTransmissivity = 0.1f)
    {
        if (!DEM) return nullptr;
        const int rows = DEM->data.nr_rows();
        const int cols = DEM->data.nr_cols();
        if (rows <= 0 || cols <= 0) return nullptr;

        const std::size_t n = static_cast<std::size_t>(rows) * cols;

        auto surfaceBldg = makeLike(DEM);
        auto surfaceVeg = makeLike(DEM);

        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                float z = DEM->data[r][c];
                if (pcr::isMV(z))
                {
                    pcr::setMV(surfaceBldg->data[r][c]);
                    pcr::setMV(surfaceVeg->data[r][c]);
                }
                else
                {
                    float bh = (BH && !pcr::isMV(BH->data[r][c])) ? std::max(0.0f, BH->data[r][c]) : 0.0f;
                    float ch = (CH && !pcr::isMV(CH->data[r][c])) ? std::max(0.0f, CH->data[r][c]) : 0.0f;
                    surfaceBldg->data[r][c] = z + bh;
                    surfaceVeg->data[r][c] = z + ch;
                }
            }
        }

        auto shadowBldg = makeLike(DEM);
        auto shadowVeg = makeLike(DEM);
        auto result = makeLike(DEM);

        std::vector<float> hTan(n);
        std::vector<float> hDist(n);

        shadowSweepInto(surfaceBldg, solarAzimuthDeg, solarElevationDeg, shadowBldg, hTan, hDist);
        shadowSweepInto(surfaceVeg, solarAzimuthDeg, solarElevationDeg, shadowVeg, hTan, hDist);

        const float tau = std::clamp(canopyTransmissivity, 0.0f, 1.0f);

        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                if (pcr::isMV(DEM->data[r][c]))
                {
                    pcr::setMV(result->data[r][c]);
                    continue;
                }

                if (solarElevationDeg <= 0.0)
                {
                    result->data[r][c] = 0.0f;
                    continue;
                }

                float sBldg = shadowBldg->data[r][c];
                float sVeg = shadowVeg->data[r][c];
                float ch = (CH && !pcr::isMV(CH->data[r][c])) ? std::max(0.0f, CH->data[r][c]) : 0.0f;

                // 1. Terrain or Building shadow -> 100% shade (0 direct beam, 0 smoothing)
                if (sBldg < 0.5f)
                {
                    result->data[r][c] = 0.0f;
                }
                // 2. Not blocked by buildings, but affected by tree canopy (overhead or cast shadow)
                else
                {
                    // Continuous vegetation presence factor from canopy height (0.0 at 0m, 1.0 at >=10m)
                    float fveg = std::clamp(ch / 10.0f, 0.0f, 1.0f);
                    // Continuous direct beam transmissivity under local canopy
                    float transLocal = 1.0f - (1.0f - tau) * fveg;

                    if (sVeg < 0.5f)
                    {
                        // In the cast shadow of upwind canopy
                        if (ch > 0.0f)
                        {
                            result->data[r][c] = std::min(transLocal, tau + (1.0f - tau) * (1.0f - fveg) * 0.5f);
                        }
                        else
                        {
                            result->data[r][c] = tau;
                        }
                    }
                    else if (ch > 0.0f)
                    {
                        // Directly under local canopy (no cast shadow from distant obstacles)
                        result->data[r][c] = transLocal;
                    }
                    else
                    {
                        // 3. Fully unshaded open sunlight
                        result->data[r][c] = 1.0f;
                    }
                }
            }
        }

        return result;
    }

    // -------------------------------------------------------------------------
    // Daily non-shaded sun hours with canopy transmissivity
    // Accounts for building shade (100%) and forest canopy shade (tau factor, default 0.1).
    // A cell behind a tree gets 10% of sun hours.
    // -------------------------------------------------------------------------
    inline std::shared_ptr<GeoMapf> dailySunHoursWithCanopy(
        const std::shared_ptr<GeoMapf>& DEM,
        const std::shared_ptr<GeoMapf>& BH,
        const std::shared_ptr<GeoMapf>& CH,
        float canopyTransmissivity,
        double latitudeDeg,
        double longitudeDeg,
        int year,
        int month,
        int day,
        int nSteps = 16)
    {
        if (!DEM) return nullptr;
        const int rows = DEM->data.nr_rows();
        const int cols = DEM->data.nr_cols();
        if (rows <= 0 || cols <= 0) return nullptr;

        nSteps = std::max(1, nSteps);
        auto result = makeLike(DEM);

        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                if (pcr::isMV(DEM->data[r][c]))
                    pcr::setMV(result->data[r][c]);
                else
                    result->data[r][c] = 0.0f;
            }
        }

        const double daylight = daylightHours(latitudeDeg, year, month, day);
        if (daylight <= 0.0)
            return result;

        const double sunrise = 12.0 - daylight / 2.0;
        const double dt = daylight / static_cast<double>(nSteps);

        for (int step = 0; step < nSteps; ++step)
        {
            const double utcHour = sunrise + (static_cast<double>(step) + 0.5) * dt;
            const SolarPosition sun = solarPosition(latitudeDeg, longitudeDeg, year, month, day, utcHour);

            if (sun.elevationDeg > 0.0)
            {
                auto beamFactor = shadowSweepCanopy(DEM, BH, CH, sun.azimuthDeg, sun.elevationDeg, canopyTransmissivity);
                if (beamFactor)
                {
                    for (int r = 0; r < rows; ++r)
                    {
                        for (int c = 0; c < cols; ++c)
                        {
                            if (!pcr::isMV(DEM->data[r][c]))
                            {
                                result->data[r][c] += beamFactor->data[r][c] * static_cast<float>(dt);
                            }
                        }
                    }
                }
            }
        }

        // Numerical safety
        const float maxHours = static_cast<float>(daylight);
        for (int r = 0; r < rows; ++r)
        {
            for (int c = 0; c < cols; ++c)
            {
                if (!pcr::isMV(DEM->data[r][c]))
                {
                    result->data[r][c] = std::clamp(result->data[r][c], 0.0f, maxHours);
                }
            }
        }

        return result;
    }

} // namespace SolarShadow

namespace Solar
{
    using namespace SolarShadow;
}

#endif // SHADOWMAPS_H