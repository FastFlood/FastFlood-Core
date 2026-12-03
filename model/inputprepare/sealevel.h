#ifndef FF_SEALEVEL_H
#define FF_SEALEVEL_H

#include <string>
#include <vector>
#include <algorithm>
#include "../../math/spline.h"

// Set of spline functions for expected sea level rise (in meters) from 2000 to 2100
// based on IPCC AR6 GMSL projections for all supported SSP scenarios ("ssp124", "ssp245", "ssp460", "ssp585")
// with knots at years 2000, 2030, 2050, 2080, and 2100, unique for quantiles q15, q50, and q85.

inline spline GetSeaLevelRiseSpline(std::string scenario, std::string quantile)
{
    const std::vector<double> years = {2000.0, 2030.0, 2050.0, 2080.0, 2100.0};
    std::vector<double> slr;

    // Normalize scenario name
    std::string s_norm = "ssp245";
    if (scenario.find("124") != std::string::npos || scenario.find("126") != std::string::npos) {
        s_norm = "ssp124";
    } else if (scenario.find("245") != std::string::npos) {
        s_norm = "ssp245";
    } else if (scenario.find("460") != std::string::npos || scenario.find("60") != std::string::npos) {
        s_norm = "ssp460";
    } else if (scenario.find("585") != std::string::npos || scenario.find("85") != std::string::npos) {
        s_norm = "ssp585";
    }

    // Normalize quantile
    std::string q_norm = "q50";
    if (quantile.find("15") != std::string::npos) {
        q_norm = "q15";
    } else if (quantile.find("85") != std::string::npos) {
        q_norm = "q85";
    }

    if (s_norm == "ssp124") {
        if (q_norm == "q15") {
            slr = {0.00, 0.08, 0.15, 0.25, 0.32};
        } else if (q_norm == "q85") {
            slr = {0.00, 0.13, 0.25, 0.45, 0.62};
        } else { // q50
            slr = {0.00, 0.10, 0.19, 0.33, 0.44};
        }
    } else if (s_norm == "ssp245") {
        if (q_norm == "q15") {
            slr = {0.00, 0.08, 0.16, 0.29, 0.44};
        } else if (q_norm == "q85") {
            slr = {0.00, 0.14, 0.26, 0.53, 0.76};
        } else { // q50
            slr = {0.00, 0.11, 0.20, 0.39, 0.56};
        }
    } else if (s_norm == "ssp460") {
        if (q_norm == "q15") {
            slr = {0.00, 0.09, 0.17, 0.33, 0.50};
        } else if (q_norm == "q85") {
            slr = {0.00, 0.14, 0.28, 0.61, 0.88};
        } else { // q50
            slr = {0.00, 0.11, 0.21, 0.45, 0.65};
        }
    } else if (s_norm == "ssp585") {
        if (q_norm == "q15") {
            slr = {0.00, 0.09, 0.19, 0.39, 0.63};
        } else if (q_norm == "q85") {
            slr = {0.00, 0.15, 0.30, 0.72, 1.01};
        } else { // q50
            slr = {0.00, 0.12, 0.23, 0.53, 0.77};
        }
    }

    spline s(years, slr, spline::cspline, true);
    return s;
}

// Individual spline functions for all supported SSP scenarios and quantiles
inline spline GetSeaLevelRiseSpline_ssp124_q15() { return GetSeaLevelRiseSpline("ssp124", "15"); }
inline spline GetSeaLevelRiseSpline_ssp124_q50() { return GetSeaLevelRiseSpline("ssp124", "50"); }
inline spline GetSeaLevelRiseSpline_ssp124_q85() { return GetSeaLevelRiseSpline("ssp124", "85"); }

inline spline GetSeaLevelRiseSpline_ssp245_q15() { return GetSeaLevelRiseSpline("ssp245", "15"); }
inline spline GetSeaLevelRiseSpline_ssp245_q50() { return GetSeaLevelRiseSpline("ssp245", "50"); }
inline spline GetSeaLevelRiseSpline_ssp245_q85() { return GetSeaLevelRiseSpline("ssp245", "85"); }

inline spline GetSeaLevelRiseSpline_ssp460_q15() { return GetSeaLevelRiseSpline("ssp460", "15"); }
inline spline GetSeaLevelRiseSpline_ssp460_q50() { return GetSeaLevelRiseSpline("ssp460", "50"); }
inline spline GetSeaLevelRiseSpline_ssp460_q85() { return GetSeaLevelRiseSpline("ssp460", "85"); }

inline spline GetSeaLevelRiseSpline_ssp585_q15() { return GetSeaLevelRiseSpline("ssp585", "15"); }
inline spline GetSeaLevelRiseSpline_ssp585_q50() { return GetSeaLevelRiseSpline("ssp585", "50"); }
inline spline GetSeaLevelRiseSpline_ssp585_q85() { return GetSeaLevelRiseSpline("ssp585", "85"); }

// Interpolates sea level rise (in meters) between 2000 and 2100 for a given scenario, year, and quantile
inline double InterpolateSeaLevelRise(const std::string& scenario, double year, const std::string& quantile = "50")
{
    spline s = GetSeaLevelRiseSpline(scenario, quantile);
    double y_clamped = std::max(2000.0, std::min(2100.0, year));
    return s(y_clamped);
}

#endif // FF_SEALEVEL_H
