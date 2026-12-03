//
// Created for FastHail CLI
//

#ifndef FHACALLMODEL_H
#define FHACALLMODEL_H

#include "../../common/defines.h"
#include "../../common/fferror.h"
#include "../../model/fasthail/fasthail.h"
#include "fhamodelinput.h"

inline int FHACallModel(FHAInputs &input, bool /*output_test*/ = false)
{
    if (!input.DEM)
    {
        FF_ERROR("Cannot run FastHail model without DEM");
        return -1;
    }

    FF::coutI << "Running FastHail model simulation..." << std::endl;

    FastHailModel::HailModelOutputs outputs;

    int ret = FastHailModel::RunFastHail(
        input.DEM,
        input.BH,
        input.CH,
        input.HAIL_SIZE,
        input.WIND,
        input.ADAPT_PROT,
        input.ADAPT_THRESH_J,
        input.wind_speed_v10,
        input.canopy_interception,
        outputs);

    if (ret == 0)
    {
        input.fha_ret_SIZE_EFF          = outputs.HAIL_SIZE_EFF;
        input.fha_ret_SIZE_RAW          = outputs.HAIL_SIZE_RAW;
        input.fha_ret_KE                = outputs.KINETIC_ENERGY;
        input.fha_ret_KE_RAW            = outputs.KINETIC_ENERGY_RAW;
        input.fha_ret_IMPACT_ENERGY     = outputs.IMPACT_ENERGY;
        input.fha_ret_IMPACT_ENERGY_RAW = outputs.IMPACT_ENERGY_RAW;
        input.fha_ret_V_IMPACT          = outputs.V_IMPACT;
        input.fha_ret_V_TERMINAL        = outputs.V_TERMINAL;
        input.fha_ret_WIND_LOCAL        = outputs.WIND_LOCAL;
        input.fha_ret_PROTECTION        = outputs.PROTECTION;
        input.fha_ret_TORRO             = outputs.TORRO_SCALE;
        input.fha_ret_DAMAGE            = outputs.DAMAGE_RATIO;

        if (input.fha_ret_SIZE_EFF && input.fha_ret_KE && input.fha_ret_IMPACT_ENERGY)
        {
            double sum_sz_raw = 0.0, sum_sz_eff = 0.0;
            double sum_ke_raw = 0.0, sum_ke_eff = 0.0;
            double sum_ie_raw = 0.0, sum_ie_eff = 0.0;
            long count = 0;

            for (int r = 0; r < input.fha_ret_SIZE_EFF->nrRows(); ++r)
            {
                for (int c = 0; c < input.fha_ret_SIZE_EFF->nrCols(); ++c)
                {
                    float sz_eff = input.fha_ret_SIZE_EFF->data[r][c];
                    if (!pcr::isMV(sz_eff) && std::isfinite(sz_eff))
                    {
                        sum_sz_eff += sz_eff;
                        sum_sz_raw += input.fha_ret_SIZE_RAW ? input.fha_ret_SIZE_RAW->data[r][c] : sz_eff;
                        sum_ke_eff += input.fha_ret_KE->data[r][c];
                        sum_ke_raw += input.fha_ret_KE_RAW ? input.fha_ret_KE_RAW->data[r][c] : input.fha_ret_KE->data[r][c];
                        sum_ie_eff += input.fha_ret_IMPACT_ENERGY->data[r][c];
                        sum_ie_raw += input.fha_ret_IMPACT_ENERGY_RAW ? input.fha_ret_IMPACT_ENERGY_RAW->data[r][c] : input.fha_ret_IMPACT_ENERGY->data[r][c];
                        count++;
                    }
                }
            }

            if (count > 0)
            {
                FF::coutI << "=================================================================" << std::endl;
                FF::coutI << "[FastHail] Simulation Summary (" << count << " valid cells):" << std::endl;
                FF::coutI << "           Mean Hail Diameter (Raw -> Protected/Eff): "
                          << (sum_sz_raw / count) << " cm -> " << (sum_sz_eff / count) << " cm" << std::endl;
                FF::coutI << "           Mean Single-Stone Kinetic Energy (Raw -> Protected): "
                          << (sum_ke_raw / count) << " J -> " << (sum_ke_eff / count) << " J" << std::endl;
                FF::coutI << "           Mean Storm Impact Energy Density (Raw -> Protected): "
                          << (sum_ie_raw / count) << " J/m2 -> " << (sum_ie_eff / count) << " J/m2" << std::endl;
                FF::coutI << "=================================================================" << std::endl;
            }
        }

        FF::coutI << "FastHail simulation outputs prepared." << std::endl;
    }
    else
    {
        FF::coutE << "FastHail simulation failed." << std::endl;
    }

    return ret;
}

#endif // FHACALLMODEL_H
