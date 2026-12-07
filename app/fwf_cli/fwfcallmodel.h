//
// Created for FastWildFire (FastFire) CLI
//

#ifndef FWFCALLMODEL_H
#define FWFCALLMODEL_H

#include "../../common/defines.h"
#include "../../common/fferror.h"
#include "../../model/fastwildfire/fastwildfire.h"
#include "fwfmodelinput.h"

inline int FWFCallModel(FWFInputs &input, bool /*output_test*/ = false)
{
    if (!input.DEM)
    {
        FF_ERROR("Cannot run FastWildfire model without DEM");
        return -1;
    }

    FF::coutI << "Running FastWildfire model simulation..." << std::endl;

    FastWildfireModel::WildfireParameters params;
    params.return_period_ext = input.return_period_ext;
    params.return_period_comp = input.return_period_comp;
    params.drought_factor = input.drought_factor;
    params.omega = input.omega;
    params.tau_0 = input.tau_0;
    params.delta_T_cc = input.delta_T_cc;
    params.gamma_U = input.gamma_U;
    params.delta_Td_cc = input.delta_Td_cc;
    params.single_sector = input.single_sector;
    params.legacy_mode = input.legacy;
    params.fetch_length_m = input.fetch_length_m;
    params.fetch_weight = input.fetch_weight;
    params.ember_length_m = input.ember_length_m;
    params.radiant_distance_m = input.radiant_distance_m;
    params.use_grass_fdi = input.use_grass_fdi;

    FastWildfireModel::WildfireModelOutputs outputs;

    // If adaptations were provided, run baseline simulation first to compute Delta J benefit
    std::shared_ptr<GeoMapf> baseline_J = nullptr;
    if (input.has_adaptations && input.BASELINE_FUEL)
    {
        FF::coutI << "[FastWildfire] Running pre-adaptation baseline simulation to evaluate adaptation benefit..." << std::endl;
        FastWildfireModel::WildfireModelOutputs base_outputs;
        int base_ret = FastWildfireModel::RunFastWildfire(
            input.DEM,
            input.BASELINE_FUEL,
            input.LU,
            input.TEMP_EXT,
            input.TEMP_COMP,
            input.DEWPOINT,
            input.WIND_EXT,
            input.WIND_COMP,
            input.FASTWIND,
            input.IGNITION,
            params,
            base_outputs,
            input.SOIL_MOISTURE,
            input.SM_MIN,
            input.SM_VAR);

        if (base_ret == 0 && base_outputs.ConnectedRisk_env)
        {
            baseline_J = base_outputs.ConnectedRisk_env;
            FF::coutI << "[FastWildfire] Baseline simulation complete." << std::endl;
        }
    }

    // Run active/adapted simulation
    int ret = FastWildfireModel::RunFastWildfire(
        input.DEM,
        input.FUEL,
        input.LU,
        input.TEMP_EXT,
        input.TEMP_COMP,
        input.DEWPOINT,
        input.WIND_EXT,
        input.WIND_COMP,
        input.FASTWIND,
        input.IGNITION,
        params,
        outputs,
        input.SOIL_MOISTURE,
        input.SM_MIN,
        input.SM_VAR);

    if (ret == 0)
    {
        input.fwf_ret_FFWI_env = outputs.FFWI_env;
        input.fwf_ret_FFDI_env = outputs.FFDI_env;
        input.fwf_ret_FFWI_met_env = outputs.FFWI_met_env;
        input.fwf_ret_FFDI_met_env = outputs.FFDI_met_env;
        input.fwf_ret_H_hyb_env = outputs.H_hyb_env;
        input.fwf_ret_S_env = outputs.S_env;
        input.fwf_ret_J_env = outputs.ConnectedRisk_env;
        input.fwf_ret_Regime_env = outputs.Dominant_Regime_env;
        input.fwf_ret_RH_ext = outputs.RH_ext;
        input.fwf_ret_RH_comp = outputs.RH_comp;
        input.fwf_ret_SM = outputs.Soil_Moisture;
        input.fwf_ret_DF = outputs.Drought_Factor;
        input.fwf_ret_SM_Damp = outputs.SM_Damping;
        input.fwf_sectors = outputs.sectors;
        input.fwf_ret_Curing = outputs.Curing;
        input.fwf_ret_GFDI_met_env = outputs.GFDI_met_env;
        input.fwf_ret_Ember_env = outputs.Ember_env;
        input.fwf_ret_Radiant_env = outputs.Radiant_env;
        input.fwf_ret_Exposure_env = outputs.Exposure_env;

        // If baseline J exists, compute Adaptation Benefit Delta J = J_baseline - J_adapted
        if (baseline_J && input.fwf_ret_J_env)
        {
            input.fwf_ret_Delta_J = input.DEM->GetCopySP0();
            double sumBenefit = 0.0;
            int countBenefit = 0;

            for (int r = 0; r < input.DEM->nrRows(); ++r)
            {
                for (int c = 0; c < input.DEM->nrCols(); ++c)
                {
                    if (pcr::isMV(input.DEM->data[r][c]))
                    {
                        pcr::setMV(input.fwf_ret_Delta_J->data[r][c]);
                    }
                    else
                    {
                        float j_base = baseline_J->data[r][c];
                        float j_adapt = input.fwf_ret_J_env->data[r][c];
                        float dj = std::max(0.0f, j_base - j_adapt);
                        input.fwf_ret_Delta_J->data[r][c] = dj;
                        sumBenefit += dj;
                        countBenefit++;
                    }
                }
            }

            if (countBenefit > 0)
            {
                FF::coutI << "[FastWildfire] Adaptation benefit evaluated: Mean Delta J reduction = "
                          << (sumBenefit / countBenefit) << std::endl;
            }
        }

        FF::coutI << "[FastWildfire] Simulation outputs successfully prepared." << std::endl;
    }
    else
    {
        FF::coutE << "[FastWildfire] Simulation failed." << std::endl;
    }

    return ret;
}

#endif // FWFCALLMODEL_H
