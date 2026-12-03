//
// Created for FastHeat CLI
//

#ifndef FHCALLMODEL_H
#define FHCALLMODEL_H

#include "../../common/defines.h"
#include "../../common/fferror.h"
#include "../../model/fastheat/fastheat.h"
#include "fhmodelinput.h"

inline int FHCallModel(FHInputs &input, bool /*output_test*/ = false)
{
    if (!input.DEM)
    {
        FF_ERROR("Cannot run FastHeat model without DEM");
        return -1;
    }

    FF::coutI << "Running FastHeat model simulation..." << std::endl;

    FastHeatModel::HeatModelOutputs outputs;

    FastHeatModel::HeatModelOptions opts;
    opts.legacy = input.legacy;
    opts.lapseRateKPerKm = input.lapse_rate_k_per_km;
    opts.wbgtThreshold = input.wbgt_threshold;

    int ret = FastHeatModel::RunFastHeat(
        input.DEM,
        input.BH,
        input.CH,
        input.TEMP,
        input.RH,
        input.wind_speed_v10,
        input.canopy_transmissivity,
        input.latitude,
        input.longitude,
        input.year,
        input.month,
        input.day,
        input.hour_utc,
        outputs,
        input.LU,
        input.ALBEDO,
        opts);

    if (ret == 0)
    {
        input.fh_ret_UTCI = outputs.UTCI;
        input.fh_ret_WBGT = outputs.WBGT;
        input.fh_ret_SUNHOURS = outputs.SUNHOURS;
        input.fh_ret_WBGT_H38 = outputs.WBGT_H38;
        input.fh_ret_SVF = outputs.SVF;
        input.fh_ret_TMRT = outputs.TMRT;
        input.fh_ret_TMRT_AVG = outputs.TMRT_AVG;
        input.fh_ret_UTCI_AVG = outputs.UTCI_AVG;
        input.fh_ret_PET = outputs.PET;
        input.fh_ret_PET_AVG = outputs.PET_AVG;
        input.fh_ret_UHI = outputs.UHI;
        input.fh_ret_TA = outputs.TA;
        input.fh_ret_UTCI_H38 = outputs.UTCI_H38 ? outputs.UTCI_H38 : outputs.WBGT_H38;
        input.fh_ret_WBGT_HOURS = outputs.WBGT_HOURS;
        FF::coutI << "FastHeat simulation outputs prepared." << std::endl;
    }
    else
    {
        FF::coutE << "FastHeat simulation failed." << std::endl;
    }

    return ret;
}

#endif // FHCALLMODEL_H
