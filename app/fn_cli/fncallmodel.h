//
// Created for FastNoise CLI
//

#ifndef FNCALLMODEL_H
#define FNCALLMODEL_H

#include "../../common/defines.h"
#include "../../common/fferror.h"
#include "../../model/fastnoise/fastnoise.h"
#include "fnmodelinput.h"

inline int FNCallModel(FNInputs &input, bool /*output_test*/ = false)
{
    if (!input.DEM)
    {
        FF_ERROR("Cannot run FastNoise model without DEM");
        return -1;
    }

    FF::coutI << "Running FastNoise model simulation..." << std::endl;

    FastNoiseModel::NoiseModelOutputs outputs;

    // Ensure max distance for noise during the sweep numerical method defaults to 800.0m (doubled from 400.0m)
    if (input.max_distance <= 0.0)
    {
        input.max_distance = 2500.0;
    }

    int ret = FastNoiseModel::RunFastNoise(
        input.DEM,
        input.BH,
        input.CH,
        input.ROADS,
        input.TRANSIT,
        input.COMMERCIAL,
        input.BARRIERS,
        input.GROUND_ABS,
        input.traffic_flow,
        input.traffic_speed,
        input.temp_c,
        input.rh_pct,
        input.wind_speed,
        input.wind_dir,
        input.receiver_height,
        input.background_noise,
        input.max_distance,
        input.road_surface,
        input.kruispunt_detection,
        outputs,
        input.AIRPORTS,
        input.INDUSTRY,
        input.ROAD_SPEED,
        input.heavy_vehicle_pct,
        input.bounces);

    if (ret == 0)
    {
        input.fn_ret_LDEN = outputs.LDEN;
        input.fn_ret_LDAY = outputs.LDAY;
        input.fn_ret_LEVENING = outputs.LEVENING;
        input.fn_ret_LNIGHT = outputs.LNIGHT;
        input.fn_ret_SOURCES = outputs.SOURCES;
        input.fn_ret_KRUISPUNTEN = outputs.KRUISPUNTEN;
        input.fn_ret_AIRPORTS = outputs.AIRPORTS;
        input.fn_ret_INDUSTRY = outputs.INDUSTRY;
        input.fn_ret_BARRIERS = outputs.BARRIERS;
        input.fn_ret_REFLECTIONS = outputs.REFLECTIONS;
        FF::coutI << "FastNoise simulation outputs prepared successfully." << std::endl;
    }
    else
    {
        FF::coutE << "FastNoise simulation failed." << std::endl;
    }

    return ret;
}

#endif // FNCALLMODEL_H
