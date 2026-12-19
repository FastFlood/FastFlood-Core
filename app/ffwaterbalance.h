#ifndef FFWATERBALANCE_H
#define FFWATERBALANCE_H

/*
 * The water balance of a run of FastFlood, for the people who use it: where the rain went (infiltration, runoff,
 * recharge, the storm water drainage) and what came of it (the volume of the flood, its area and depth, the peak
 * discharge). Reported as the series "Hydrology" (one row, common/ffrun.h), which FastHazard shows with the results of
 * the run; the dynamic model reports the series "Water balance" of every step besides (fullflood_step.h).
 */

#include "climodelinputs.h"
#include "../common/fferror.h"

#include <algorithm>
#include <cmath>

inline void FFReportWaterBalance(const FFInputs & in)
{
    if(!in.hydrology.set)
    {
        return;
    }
    const FFInputs::Hydrology & hy = in.hydrology;
    FFSeriesRow row = {{"Duration (h)",(double)(in.duration)},{"Rain (mm)",hy.rain_mm},{"Infiltration (mm)",hy.infiltration_mm},
                       {"Runoff (mm)",hy.runoff_mm},{"Recharge (mm)",hy.recharge_mm},{"Storm drainage (mm)",hy.drainage_mm},
                       {"Area (km2)",hy.area_km2},
                       {"Rain (m3)",hy.rain_mm/1000.0 * hy.area_km2 * 1.0e6},{"Runoff (m3)",hy.runoff_mm/1000.0 * hy.area_km2 * 1.0e6}};
    if(hy.saturated_pct >= 0.0)
    {
        row.push_back({"Saturated before the storm (%)",hy.saturated_pct});
    }
    // the flood: its volume, the area with more than 10 cm of water, the deepest water
    if(in.ff_ret_WH)
    {
        const GeoMapf & h = *in.ff_ret_WH;
        const double cell = std::fabs((double)(h.cellSizeX()) * h.cellSizeY());
        double volume = 0.0, deepest = 0.0;
        size_t wet = 0;
        for(int r = 0; r < h.nrRows(); r++)
        {
            for(int c = 0; c < h.nrCols(); c++)
            {
                float v = h.data[r][c];
                if(pcr::isMV(v) || !std::isfinite(v) || v <= 0.0f) continue;
                volume += v * cell;
                if(v > 0.1f) wet++;
                deepest = std::max(deepest,(double)(v));
            }
        }
        row.push_back({"Flood volume (m3)",volume});
        row.push_back({"Flooded area (km2)",(double)(wet) * cell/1.0e6});
        row.push_back({"Deepest water (m)",deepest});
    }
    if(in.ff_ret_Q)
    {
        double peak = 0.0;
        for(int r = 0; r < in.ff_ret_Q->nrRows(); r++)
        {
            for(int c = 0; c < in.ff_ret_Q->nrCols(); c++)
            {
                float q = in.ff_ret_Q->data[r][c];
                if(!pcr::isMV(q) && std::isfinite(q)) peak = std::max(peak,(double)(q));
            }
        }
        row.push_back({"Peak discharge (m3/s)",peak});
    }
    FF_INFO(FFSeriesLine("Hydrology",row));
}

// the sea at the coast (-ocean, -d_ocean, -wave, -d_wave): its level, the waves and the wind that raised them, as the
// series "Sea" (one row)
inline void FFReportSea(const FFInputs & in)
{
    if(!in.do_ocean_boundary && !in.do_wave)
    {
        return;
    }
    const FFInputs::Waves & w = in.waves;
    FFSeriesRow row;
    if(w.set)
    {
        row.push_back({"Wind over the sea (m/s)",w.wind_ms});
        if(w.from_deg >= 0.0) row.push_back({"Wind from (degrees)",w.from_deg});
        row.push_back({w.fetch_open? "Fetch, at least (km)" : "Fetch (km)",w.fetch_km});
        if(w.depth_m > 0.0) row.push_back({"Depth over the fetch (m)",w.depth_m});
        row.push_back({"Waves offshore (m)",w.offshore_h});
        if(w.coast_depth_m > 0.0) row.push_back({"Depth where the waves enter (m)",w.coast_depth_m});
    }
    if(in.do_wave)
    {
        row.push_back({"Waves at the coast (m)",in.wave_h});
        if(in.wave_freq > 0.0) row.push_back({"Wave period (s)",1.0 / in.wave_freq});
    }
    if(w.set) row.push_back({"Wave setup (m)",w.setup_m});
    if(in.clim_sea_level_rise != 0.0f) row.push_back({"Sea level rise (m)",(double)(in.clim_sea_level_rise)});
    row.push_back({"Sea level (m)",in.ocean_boundary_value});
    FF_INFO(FFSeriesLine("Sea",row));
}

#endif // FFWATERBALANCE_H
