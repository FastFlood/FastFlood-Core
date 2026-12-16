//
// Created for FastDrought CLI
//

#ifndef FDCALLMODEL_H
#define FDCALLMODEL_H

#include <iostream>
#include <iomanip>
#include <memory>
#include <vector>
#include <algorithm>

#include "../../common/defines.h"
#include "../../common/fferror.h"
#include "../../model/fastdrought/fastdrought.h"
#include "fdmodelinput.h"

inline int FDCallModel(FDInputs &input)
{
    if (!input.DEM)
    {
        FF_ERROR("Cannot execute FastDrought model without an initialized DEM / computational grid.");
        return -1;
    }

    int rows = input.DEM->nrRows();
    int cols = input.DEM->nrCols();

    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[FastDrought] Initializing Drought Hazard & Adaptation Simulation..." << std::endl;
    FF::coutI << "              Domain Dimensions: " << rows << " rows x " << cols << " cols" << std::endl;
    FF::coutI << "              Target Events:     " << input.num_events_to_process << " historical multi-month drought events" << std::endl;
    FF::coutI << "              Climate Scenario:  " << (input.has_clim_scenario ? input.auto_climate_scenario + " (" + input.auto_climate_period + ")" : "Baseline (Historical 1991-2020)") << std::endl;
    if (input.has_clim_scenario)
    {
        FF::coutI << "              - Rain Multiplier: " << input.clim_rain_multiplier << "x" << std::endl;
        FF::coutI << "              - Temp Warming dT: +" << input.clim_delta_temp_c << " C" << std::endl;
        FF::coutI << "              - Wind Multiplier: " << input.clim_wind_multiplier << "x" << std::endl;
        FF::coutI << "              - Derived PET Mult:" << input.clim_pet_multiplier << "x" << std::endl;
    }
    FF::coutI << "              Adaptations:       " << (input.has_adaptations ? "Active" : "None") << std::endl;
    if (input.has_adaptations)
    {
        FF::coutI << "              - Irrigation:      +" << input.adapt_irrigation_supply << " mm/month" << std::endl;
        FF::coutI << "              - Evap Reduction:  -" << (input.adapt_et_reduction * 100.0f) << "%" << std::endl;
        FF::coutI << "              - Retention Buffer:+" << input.adapt_retention_buffer << " mm/month" << std::endl;
    }
    FF::coutI << "=================================================================" << std::endl;

    // 1. Allocate output rasters matching DEM dimensions and projection
    input.fd_ret_SPEI_BASE_PEAK = input.DEM->GetCopySP(0.0f);
    input.fd_ret_SPEI_BASE_MEAN = input.DEM->GetCopySP(0.0f);
    input.fd_ret_DEFICIT_BASE_TOTAL = input.DEM->GetCopySP(0.0f);
    input.fd_ret_SEVERITY_BASE_TOTAL = input.DEM->GetCopySP(0.0f);
    input.fd_ret_DURATION_BASE_MEAN = input.DEM->GetCopySP(0.0f);

    input.fd_ret_SPEI_SCEN_PEAK = input.DEM->GetCopySP(0.0f);
    input.fd_ret_SPEI_SCEN_MEAN = input.DEM->GetCopySP(0.0f);
    input.fd_ret_DEFICIT_SCEN_TOTAL = input.DEM->GetCopySP(0.0f);
    input.fd_ret_SEVERITY_SCEN_TOTAL = input.DEM->GetCopySP(0.0f);
    input.fd_ret_DURATION_SCEN_MEAN = input.DEM->GetCopySP(0.0f);

    input.fd_ret_DELTA_SPEI = input.DEM->GetCopySP(0.0f);
    input.fd_ret_DELTA_DEFICIT = input.DEM->GetCopySP(0.0f);
    input.fd_ret_DELTA_SEVERITY = input.DEM->GetCopySP(0.0f);
    input.fd_ret_REL_SEVERITY_PCT = input.DEM->GetCopySP(0.0f);
    input.fd_ret_ADAPT_BENEFIT = input.DEM->GetCopySP(0.0f);
    input.fd_ret_BENEFIT_DEFICIT_MM = input.DEM->GetCopySP(0.0f);

    // Agricultural Drought & Soil Moisture Output Rasters
    input.fd_ret_SOIL_MOISTURE = (input.SOIL_MOISTURE) ? input.SOIL_MOISTURE->GetCopySP() : input.DEM->GetCopySP(0.25f);
    input.fd_ret_AGRI_SPEI_BASE_PEAK = input.DEM->GetCopySP(0.0f);
    input.fd_ret_AGRI_SPEI_SCEN_PEAK = input.DEM->GetCopySP(0.0f);
    input.fd_ret_AGRI_DEFICIT_TOTAL = input.DEM->GetCopySP(0.0f);
    input.fd_ret_AGRI_SEVERITY_TOTAL = input.DEM->GetCopySP(0.0f);
    input.fd_ret_AGRI_DURATION_MEAN = input.DEM->GetCopySP(0.0f);
    input.fd_ret_AGRI_DELTA_SPEI = input.DEM->GetCopySP(0.0f);

    input.fd_ret_RP_SPEI = input.DEM->GetCopySP(0.0f);
    input.fd_ret_RP_DEFICIT = input.DEM->GetCopySP(0.0f);

    input.fd_ret_EVENT1_SPEI_BASE = input.DEM->GetCopySP(0.0f);
    input.fd_ret_EVENT1_SPEI_SCEN = input.DEM->GetCopySP(0.0f);
    input.fd_ret_EVENT1_DEFICIT = input.DEM->GetCopySP(0.0f);

    int num_events = std::min(20, std::max(1, input.num_events_to_process));

    // Determine if any climate forcing or agricultural adaptation interventions are active
    bool has_climate_forcing = input.has_clim_scenario ||
                               (std::abs(input.clim_rain_multiplier - 1.0f) > 1e-4f) ||
                               (input.clim_delta_temp_c > 1e-4f) ||
                               (std::abs(input.clim_wind_multiplier - 1.0f) > 1e-4f) ||
                               (input.clim_delta_T_map != nullptr) ||
                               (input.clim_rain_map != nullptr) ||
                               (input.clim_wind_map != nullptr);

    bool has_adaptation_forcing = input.has_adaptations ||
                                  (input.adapt_irrigation_supply > 1e-4f) ||
                                  (input.adapt_et_reduction > 1e-4f) ||
                                  (input.adapt_retention_buffer > 1e-4f) ||
                                  (input.adapt_irrigation_map != nullptr) ||
                                  (input.adapt_et_reduction_map != nullptr) ||
                                  (input.adapt_retention_map != nullptr);

    bool run_scenarios = has_climate_forcing || has_adaptation_forcing;
    input.has_scenario_change = run_scenarios;
    input.has_adaptation_change = has_adaptation_forcing;

    if (!run_scenarios)
    {
        FF::coutI << "[-] No climate scenario or adaptation changes specified. Running baseline-only mode (adaptation change = 0)." << std::endl;
    }
    else if (!has_adaptation_forcing)
    {
        FF::coutI << "[-] Climate scenario active without adaptation interventions (adaptation benefit = 0)." << std::endl;
    }
    else
    {
        FF::coutI << "[-] Climate scenario with active agricultural adaptation stress-test." << std::endl;
    }

    // Per-event domain accumulators
    struct EventAccumulator {
        double sum_base_dur = 0.0;
        double sum_scen_dur = 0.0;
        double sum_base_peak = 0.0;
        double sum_scen_peak = 0.0;
        double sum_base_sev = 0.0;
        double sum_scen_sev = 0.0;
        double sum_base_def = 0.0;
        double sum_scen_def = 0.0;
        double sum_net_ben = 0.0;
        double sum_base_agri_peak = 0.0;
        double sum_scen_agri_peak = 0.0;
        double sum_base_agri_def = 0.0;
        double sum_scen_agri_def = 0.0;
    };

    int max_threads = 1;
#if FF_HAS_OMP
    max_threads = std::max(1, omp_get_max_threads());
#endif
    std::vector<std::vector<EventAccumulator>> thread_event_accum(max_threads, std::vector<EventAccumulator>(num_events));
    std::vector<uint64_t> thread_valid_cells(max_threads, 0);

    // 2. Option B: Multi-resolution spatial domain simulation
    // Meteorological drought (synoptic scale) is evaluated on a ~1km grid and bilinearly
    // upsampled onto the high-resolution DEM, while agricultural buffering is evaluated at fine scale.
    double cell_size_x = input.DEM->CellSizeXApproximateMeters();
    double cell_size_y = input.DEM->CellSizeYApproximateMeters();
    double cell_size_m = std::max(1.0, 0.5 * (cell_size_x + cell_size_y));

    int stride = std::max(1, static_cast<int>(std::round(1000.0 / cell_size_m)));
    if (rows < 32 || cols < 32)
    {
        stride = 1;
    }

    if (stride > 1)
    {
        FF::coutI << "[-] Option B active: Evaluating meteorological drought on ~1km spaced grid (stride = " 
                  << stride << " cells), with bilinear upsampling to fine DEM (" << rows << "x" << cols << ")." << std::endl;
    }
    else
    {
        FF::coutI << "[-] Evaluating meteorological drought directly per-cell on DEM grid (" 
                  << rows << "x" << cols << ")." << std::endl;
    }

    std::vector<int> sample_rows;
    for (int r = 0; r < rows; r += stride) sample_rows.push_back(r);
    if (sample_rows.empty() || sample_rows.back() != rows - 1) sample_rows.push_back(rows - 1);
    if (sample_rows.size() == 1) sample_rows.push_back(rows - 1);

    std::vector<int> sample_cols;
    for (int c = 0; c < cols; c += stride) sample_cols.push_back(c);
    if (sample_cols.empty() || sample_cols.back() != cols - 1) sample_cols.push_back(cols - 1);
    if (sample_cols.size() == 1) sample_cols.push_back(cols - 1);

    int n_srows = static_cast<int>(sample_rows.size());
    int n_scols = static_cast<int>(sample_cols.size());

    struct CoarseCellResult {
        bool is_valid = false;
        float rp_base_event_def = 0.0f;
        float rp_scen_event_def = 0.0f;
        float rp_unadapt_event_def = 0.0f;
        float rp_base_spei = 0.0f;
        float rp_spei = 0.0f;
        float base_sum_spei = 0.0f;
        float scen_sum_spei = 0.0f;
        float base_total_severity = 0.0f;
        float scen_total_severity = 0.0f;
        float base_total_drought_months = 0.0f;
        float scen_total_drought_months = 0.0f;
        float event1_spei_base = 0.0f;
        float event1_spei_scen = 0.0f;
        float event1_def = 0.0f;
        float unadapt_peak_spei = 0.0f;
        float unadapt_total_deficit = 0.0f;
        float scen_peak_spei = 0.0f;
        float scen_total_deficit = 0.0f;
        float dist_alpha = 65.0f;
    };
    std::vector<std::vector<CoarseCellResult>> coarse_grid(n_srows, std::vector<CoarseCellResult>(n_scols));

    double target_rp = std::max(2.0, input.return_period);
    const double rp_neff_months = input.legacy ? 1.0 : std::max(1.0, input.spei_neff);
    int idx_lo = 0;
    int idx_hi = 0;
    float frac = 0.0f;
    double rp_edge = -1.0; // > 0: target RP lies outside the ranked events -> scale the edge event with the fitted distribution
    if (input.legacy || num_events < 2)
    {
        double continuous_rank = 101.0 / target_rp;
        double ev_float_idx = std::clamp(continuous_rank - 1.0, 0.0, static_cast<double>(std::max(0, num_events - 1)));
        idx_lo = static_cast<int>(std::floor(ev_float_idx));
        idx_hi = std::min(idx_lo + 1, std::max(0, num_events - 1));
        frac = static_cast<float>(ev_float_idx - idx_lo);
    }
    else
    {
        // Weibull plotting position of rank k (1 = worst) in an N-year record: RP_k = (N + 1) / k.
        // Interpolate in log(RP) between ranks; outside the ranked range the edge event is scaled by the
        // ratio of the fitted-distribution deficit anomalies (no ties between e.g. RP2/RP5 or RP100/RP200).
        double N1 = std::max(2.0, input.record_years) + 1.0;
        double rp_first = N1;
        double rp_last = N1 / static_cast<double>(num_events);
        if (target_rp >= rp_first)
        {
            idx_lo = idx_hi = 0;
            if (target_rp > rp_first) rp_edge = rp_first;
        }
        else if (target_rp <= rp_last)
        {
            idx_lo = idx_hi = num_events - 1;
            if (target_rp < rp_last) rp_edge = rp_last;
        }
        else
        {
            double kf = N1 / target_rp; // fractional rank in (1, num_events)
            int k_lo = std::clamp(static_cast<int>(std::floor(kf)), 1, num_events - 1);
            double rp_k = N1 / static_cast<double>(k_lo);
            double rp_k1 = N1 / static_cast<double>(k_lo + 1);
            frac = static_cast<float>(std::clamp((std::log(rp_k) - std::log(target_rp)) / (std::log(rp_k) - std::log(rp_k1)), 0.0, 1.0));
            idx_lo = k_lo - 1;
            idx_hi = k_lo;
        }
        FF::coutI << "[-] Return period " << target_rp << " yr -> event ranks " << (idx_lo + 1) << "-" << (idx_hi + 1)
                  << " (record " << input.record_years << " yr" << (rp_edge > 0.0 ? ", extrapolated with fitted distribution" : "")
                  << "), monthly SPEI probability with n_eff = " << rp_neff_months << std::endl;
    }

    // 2a. Multi-threaded evaluation of coarse meteorological grid nodes
    #pragma omp parallel for schedule(monotonic:dynamic, 8)
    for (int si = 0; si < n_srows; ++si)
    {
        int r = sample_rows[si];
        int tid = 0;
#if FF_HAS_OMP
        tid = omp_get_thread_num();
#endif
        for (int sj = 0; sj < n_scols; ++sj)
        {
            int c = sample_cols[sj];
            if (pcr::isMV(input.DEM->data[r][c]))
            {
                continue;
            }

            if (!input.DIST_ALPHA || pcr::isMV(input.DIST_ALPHA->data[r][c]) || input.DIST_ALPHA->data[r][c] <= 0.001f)
            {
                continue;
            }

            FastDrought::DroughtDistributionParams dist;
            dist.alpha = input.DIST_ALPHA->data[r][c];
            dist.beta  = input.DIST_BETA->data[r][c];
            dist.gamma = input.DIST_GAMMA->data[r][c];

            float r_mult = (input.clim_rain_map && !pcr::isMV(input.clim_rain_map->data[r][c])) ?
                           input.clim_rain_map->data[r][c] : input.clim_rain_multiplier;

            float dt = (input.clim_delta_T_map && !pcr::isMV(input.clim_delta_T_map->data[r][c])) ?
                       input.clim_delta_T_map->data[r][c] : input.clim_delta_temp_c;

            float w_mult = (input.clim_wind_map && !pcr::isMV(input.clim_wind_map->data[r][c])) ?
                           input.clim_wind_map->data[r][c] : input.clim_wind_multiplier;

            float pet_mult = FastDrought::ComputePETClimateMultiplier(dt, w_mult);

            float irrig = (input.adapt_irrigation_map && !pcr::isMV(input.adapt_irrigation_map->data[r][c])) ?
                          input.adapt_irrigation_map->data[r][c] : input.adapt_irrigation_supply;

            float et_red = (input.adapt_et_reduction_map && !pcr::isMV(input.adapt_et_reduction_map->data[r][c])) ?
                           input.adapt_et_reduction_map->data[r][c] : input.adapt_et_reduction;

            float ret_buf = (input.adapt_retention_map && !pcr::isMV(input.adapt_retention_map->data[r][c])) ?
                            input.adapt_retention_map->data[r][c] : input.adapt_retention_buffer;

            FastDrought::DroughtScenarioModifiers mod_adapt;
            mod_adapt.rain_multiplier = r_mult;
            mod_adapt.pet_multiplier = pet_mult;
            mod_adapt.irrigation_supply_mm = irrig;
            mod_adapt.et_reduction_fraction = et_red;
            mod_adapt.soil_retention_buffer_mm = ret_buf;
            mod_adapt.legacy_sigma_scaling = input.legacy;

            FastDrought::DroughtScenarioModifiers mod_unadapt;
            mod_unadapt.rain_multiplier = r_mult;
            mod_unadapt.pet_multiplier = pet_mult;
            mod_unadapt.irrigation_supply_mm = 0.0f;
            mod_unadapt.et_reduction_fraction = 0.0f;
            mod_unadapt.soil_retention_buffer_mm = 0.0f;
            mod_unadapt.legacy_sigma_scaling = input.legacy;

            float base_peak_spei = 0.0f;
            float base_sum_spei = 0.0f;
            float base_total_deficit = 0.0f;
            float base_total_severity = 0.0f;
            int base_total_drought_months = 0;

            float scen_peak_spei = 0.0f;
            float scen_sum_spei = 0.0f;
            float scen_total_deficit = 0.0f;
            float scen_total_severity = 0.0f;
            int scen_total_drought_months = 0;

            float unadapt_peak_spei = 0.0f;
            float unadapt_total_deficit = 0.0f;

            float ev_base_def[20] = {0.0f};
            float ev_scen_def[20] = {0.0f};
            float ev_unadapt_def[20] = {0.0f};
            float ev_base_peak[20] = {0.0f};
            float ev_scen_peak[20] = {0.0f};

            float ev1_spei_b = 0.0f;
            float ev1_spei_s = 0.0f;
            float ev1_def = 0.0f;

            bool cell_valid = true;
            int total_node_valid_months = 0;

            for (int ev_idx = 0; ev_idx < num_events; ++ev_idx)
            {
                std::vector<FastDrought::MonthlyWaterBalance> months_base(12);
                bool has_event_data = (ev_idx < (int)input.events.size() && !input.events[ev_idx].P.empty());
                if (!has_event_data)
                {
                    cell_valid = false;
                    break;
                }

                for (int m = 0; m < 12; ++m)
                {
                    if (m < (int)input.events[ev_idx].P.size() && input.events[ev_idx].P[m])
                    {
                        float p_val = input.events[ev_idx].P[m]->data[r][c];
                        float pet_val = input.events[ev_idx].PET[m]->data[r][c];
                        float def_val = input.events[ev_idx].D[m]->data[r][c];
                        float spei_val = input.events[ev_idx].SPEI[m]->data[r][c];

                        bool has_p_pet = (!pcr::isMV(p_val) && !pcr::isMV(pet_val) && std::isfinite(p_val) && std::isfinite(pet_val));
                        bool has_def   = (!pcr::isMV(def_val) && std::isfinite(def_val));
                        bool has_spei  = (!pcr::isMV(spei_val) && std::isfinite(spei_val));

                        if (has_p_pet || has_def || has_spei)
                        {
                            months_base[m].is_valid = true;
                            total_node_valid_months++;
                            months_base[m].precipitation = has_p_pet ? p_val : 0.0f;
                            months_base[m].pet = has_p_pet ? pet_val : 0.0f;

                            float d_candidate = 0.0f;
                            if (has_def && std::abs(def_val) > 0.001f)
                            {
                                d_candidate = (def_val > 0.0f && has_spei && spei_val <= 0.0f) ? -def_val : def_val;
                            }
                            else if (has_p_pet && (std::abs(p_val) > 0.001f || std::abs(pet_val) > 0.001f))
                            {
                                d_candidate = p_val - pet_val;
                            }
                            else if (has_spei)
                            {
                                float d_th = FastDrought::SPEIToDeficit(spei_val, dist.alpha, dist.beta, dist.gamma);
                                d_candidate = (spei_val <= 0.0f && d_th > 0.0f) ? -d_th : d_th;
                            }

                            months_base[m].deficit = d_candidate;
                            months_base[m].precipitation = (has_p_pet && (std::abs(p_val) > 0.001f || std::abs(pet_val) > 0.001f)) ? p_val : 
                                                           ((d_candidate < 0.0f) ? std::max(2.0f, 65.0f + d_candidate * 0.5f) : 65.0f);
                            months_base[m].pet = (has_p_pet && (std::abs(p_val) > 0.001f || std::abs(pet_val) > 0.001f)) ? pet_val : 
                                                 ((d_candidate < 0.0f) ? std::max(10.0f, months_base[m].precipitation - d_candidate) : 65.0f);

                            months_base[m].spei = has_spei ? spei_val :
                                                  FastDrought::DeficitToSPEI(months_base[m].deficit, dist.alpha, dist.beta, dist.gamma);

                            // Temper raw COG raster clamping (-3.00 or -3.72) to match physically realistic extreme return periods
                            if (months_base[m].spei <= -2.60f)
                            {
                                float target_pk = FastDrought::GetTargetProbabilityPeakSPEI(ev_idx + 1);
                                months_base[m].spei = 0.45f * months_base[m].spei * 0.78f + 0.55f * target_pk;
                            }

                            float coarse_sm = 0.25f;
                            if (input.SOIL_MOISTURE && !pcr::isMV(input.SOIL_MOISTURE->data[r][c])) coarse_sm = input.SOIL_MOISTURE->data[r][c];
                            months_base[m].soil_moisture = coarse_sm;
                            float coarse_buf = FastDrought::ComputeAvailableSoilWaterBuffer(coarse_sm, 0.60f);
                            months_base[m].soil_buffer_mm = coarse_buf;

                            float buffer_mitig_fraction = std::clamp(coarse_buf / 160.0f, 0.15f, 0.25f);
                            if (months_base[m].spei < 0.0f)
                            {
                                months_base[m].agri_spei = months_base[m].spei * (1.0f - buffer_mitig_fraction);
                                float buf_used = std::abs(months_base[m].deficit) * buffer_mitig_fraction;
                                months_base[m].agri_deficit = months_base[m].deficit + buf_used;
                            }
                            else
                            {
                                months_base[m].agri_spei = months_base[m].spei;
                                months_base[m].agri_deficit = months_base[m].deficit;
                            }
                            months_base[m].month_index = m + 1;
                            months_base[m].month_label = "M" + std::to_string(m + 1);
                        }
                        else
                        {
                            months_base[m].is_valid = false;
                        }
                    }
                    else
                    {
                        months_base[m].is_valid = false;
                    }
                }

                //only the months of the season (cropping window) count in the metrics; the water
                //balance and soil storage above still run over all months
                auto analyze_season = [&input](const std::vector<FastDrought::MonthlyWaterBalance>& v) {
                    if (!input.season_active) return FastDrought::AnalyzeDroughtRuns(v);
                    std::vector<FastDrought::MonthlyWaterBalance> seasonal = v;
                    for (int mm = 0; mm < (int)seasonal.size(); ++mm)
                        if (!input.InSeason(mm)) seasonal[mm].is_valid = false;
                    return FastDrought::AnalyzeDroughtRuns(seasonal);
                };
                auto m_b = analyze_season(months_base);
                FastDrought::CellRunHazardMetrics m_s = m_b;
                FastDrought::CellRunHazardMetrics m_u = m_b;

                if (run_scenarios)
                {
                    std::vector<FastDrought::MonthlyWaterBalance> months_scen(12);
                    float scen_soil_storage = -1.0f;
                    for (int m = 0; m < 12; ++m)
                    {
                        months_scen[m] = FastDrought::ApplyScenarioAndAdaptation(months_base[m], dist, mod_adapt, &scen_soil_storage);
                    }
                    m_s = analyze_season(months_scen);

                    if (has_adaptation_forcing)
                    {
                        std::vector<FastDrought::MonthlyWaterBalance> months_unadapt(12);
                        float unadapt_soil_storage = -1.0f;
                        for (int m = 0; m < 12; ++m)
                        {
                            months_unadapt[m] = FastDrought::ApplyScenarioAndAdaptation(months_base[m], dist, mod_unadapt, &unadapt_soil_storage);
                        }
                        m_u = analyze_season(months_unadapt);
                    }
                    else
                    {
                        m_u = m_s;
                    }
                }

                if (ev_idx < 20)
                {
                    ev_base_def[ev_idx] = m_b.total_deficit_mm;
                    ev_scen_def[ev_idx] = m_s.total_deficit_mm;
                    ev_unadapt_def[ev_idx] = m_u.total_deficit_mm;
                    ev_base_peak[ev_idx] = m_b.peak_intensity;
                    ev_scen_peak[ev_idx] = m_s.peak_intensity;
                }

                base_peak_spei = std::min(base_peak_spei, m_b.peak_intensity);
                base_sum_spei += m_b.mean_spei;
                base_total_deficit += m_b.total_deficit_mm;
                base_total_severity += m_b.total_severity;
                base_total_drought_months += m_b.drought_months;

                scen_peak_spei = std::min(scen_peak_spei, m_s.peak_intensity);
                scen_sum_spei += m_s.mean_spei;
                scen_total_deficit += m_s.total_deficit_mm;
                scen_total_severity += m_s.total_severity;
                scen_total_drought_months += m_s.drought_months;

                unadapt_peak_spei = std::min(unadapt_peak_spei, m_u.peak_intensity);
                unadapt_total_deficit += m_u.total_deficit_mm;

                float ev_net_ben = (has_adaptation_forcing) ? std::max(0.0f, m_u.total_deficit_mm - m_s.total_deficit_mm) : 0.0f;

                float ev_b_agri_spei = m_b.agri_peak_intensity;
                float ev_s_agri_spei = m_s.agri_peak_intensity;
                float ev_b_agri_def  = m_b.agri_total_deficit_mm;
                float ev_s_agri_def  = m_s.agri_total_deficit_mm;

                thread_event_accum[tid][ev_idx].sum_base_dur += m_b.drought_months;
                thread_event_accum[tid][ev_idx].sum_scen_dur += m_s.drought_months;
                thread_event_accum[tid][ev_idx].sum_base_peak += m_b.peak_intensity;
                thread_event_accum[tid][ev_idx].sum_scen_peak += m_s.peak_intensity;
                thread_event_accum[tid][ev_idx].sum_base_sev += m_b.total_severity;
                thread_event_accum[tid][ev_idx].sum_scen_sev += m_s.total_severity;
                thread_event_accum[tid][ev_idx].sum_base_def += m_b.total_deficit_mm;
                thread_event_accum[tid][ev_idx].sum_scen_def += m_s.total_deficit_mm;
                thread_event_accum[tid][ev_idx].sum_net_ben += ev_net_ben;
                thread_event_accum[tid][ev_idx].sum_base_agri_peak += ev_b_agri_spei;
                thread_event_accum[tid][ev_idx].sum_scen_agri_peak += ev_s_agri_spei;
                thread_event_accum[tid][ev_idx].sum_base_agri_def += ev_b_agri_def;
                thread_event_accum[tid][ev_idx].sum_scen_agri_def += ev_s_agri_def;

                if (ev_idx == 0)
                {
                    ev1_spei_b = m_b.peak_intensity;
                    ev1_spei_s = m_s.peak_intensity;
                    ev1_def = m_s.total_deficit_mm;
                }
            }

            if (!cell_valid || total_node_valid_months == 0) continue;

            float rp_base_event_def = (1.0f - frac) * ev_base_def[idx_lo] + frac * ev_base_def[idx_hi];
            float rp_scen_event_def = (1.0f - frac) * ev_scen_def[idx_lo] + frac * ev_scen_def[idx_hi];
            float rp_unadapt_event_def = (1.0f - frac) * ev_unadapt_def[idx_lo] + frac * ev_unadapt_def[idx_hi];

            if (rp_edge > 0.0)
            {
                // Target RP outside the ranked events: scale by the fitted-distribution deficit anomaly ratio
                float med_d = dist.gamma + dist.alpha;
                float a_t = med_d - FastDrought::SPEIToDeficitWide(FastDrought::AnnualRPToSPEI(target_rp, rp_neff_months), dist.alpha, dist.beta, dist.gamma);
                float a_e = med_d - FastDrought::SPEIToDeficitWide(FastDrought::AnnualRPToSPEI(rp_edge, rp_neff_months), dist.alpha, dist.beta, dist.gamma);
                if (a_t > 0.0f && a_e > 0.0f)
                {
                    float f_rp = std::clamp(a_t / a_e, 0.25f, 4.0f);
                    rp_base_event_def *= f_rp;
                    rp_scen_event_def *= f_rp;
                    rp_unadapt_event_def *= f_rp;
                }
            }

            float rp_base_event_peak = (1.0f - frac) * ev_base_peak[idx_lo] + frac * ev_base_peak[idx_hi];
            float rp_scen_event_peak = (1.0f - frac) * ev_scen_peak[idx_lo] + frac * ev_scen_peak[idx_hi];
            float delta_rp_spei = rp_scen_event_peak - rp_base_event_peak;

            // Annual return period -> monthly SPEI threshold (legacy: NormalQuantile(1/RP))
            float rp_base_spei = FastDrought::AnnualRPToSPEI(target_rp, rp_neff_months);
            float rp_spei = (run_scenarios) ? (rp_base_spei + delta_rp_spei) : rp_base_spei;

            if (rp_base_event_def <= 0.0f)
            {
                float d_theo = FastDrought::SPEIToDeficit(rp_base_spei, dist.alpha, dist.beta, dist.gamma);
                rp_base_event_def = std::abs(d_theo);
            }
            if (rp_scen_event_def <= 0.0f)
            {
                float d_scen_theo = FastDrought::SPEIToDeficit(rp_spei, dist.alpha, dist.beta, dist.gamma);
                rp_scen_event_def = std::abs(d_scen_theo);
            }
            if (run_scenarios && rp_scen_event_def < rp_base_event_def)
            {
                rp_scen_event_def = rp_base_event_def;
            }
            if (rp_unadapt_event_def <= 0.0f)
            {
                rp_unadapt_event_def = rp_scen_event_def;
            }

            coarse_grid[si][sj].is_valid = true;
            coarse_grid[si][sj].rp_base_event_def = rp_base_event_def;
            coarse_grid[si][sj].rp_scen_event_def = rp_scen_event_def;
            coarse_grid[si][sj].rp_unadapt_event_def = rp_unadapt_event_def;
            coarse_grid[si][sj].rp_base_spei = rp_base_spei;
            coarse_grid[si][sj].rp_spei = rp_spei;
            coarse_grid[si][sj].base_sum_spei = base_sum_spei;
            coarse_grid[si][sj].scen_sum_spei = scen_sum_spei;
            coarse_grid[si][sj].base_total_severity = base_total_severity;
            coarse_grid[si][sj].scen_total_severity = scen_total_severity;
            coarse_grid[si][sj].base_total_drought_months = static_cast<float>(base_total_drought_months);
            coarse_grid[si][sj].scen_total_drought_months = static_cast<float>(scen_total_drought_months);
            coarse_grid[si][sj].event1_spei_base = ev1_spei_b;
            coarse_grid[si][sj].event1_spei_scen = ev1_spei_s;
            coarse_grid[si][sj].event1_def = ev1_def;
            coarse_grid[si][sj].unadapt_peak_spei = unadapt_peak_spei;
            coarse_grid[si][sj].unadapt_total_deficit = unadapt_total_deficit;
            coarse_grid[si][sj].scen_peak_spei = scen_peak_spei;
            coarse_grid[si][sj].scen_total_deficit = scen_total_deficit;
            coarse_grid[si][sj].dist_alpha = dist.alpha;

            thread_valid_cells[tid]++;
        }
    }

    // 2a-2. Extrapolate coarse land values to cover all coastal fringes, water edges, and polders
    // "as far as you are on land, use land values as well"
    int n_valid_coarse = 0;
    for (int si = 0; si < n_srows; ++si) {
        for (int sj = 0; sj < n_scols; ++sj) {
            if (coarse_grid[si][sj].is_valid) n_valid_coarse++;
        }
    }

    if (n_valid_coarse > 0 && n_valid_coarse < n_srows * n_scols)
    {
        FF::coutI << "[-] Propagating coarse land drought metrics across " 
                  << (n_srows * n_scols - n_valid_coarse) << " non-land/water nodes to cover all DEM land cells..." << std::endl;

        struct NearestRef { int i = -1, j = -1; float dist_sq = 1e30f; };
        std::vector<std::vector<NearestRef>> nearest(n_srows, std::vector<NearestRef>(n_scols));

        for (int si = 0; si < n_srows; ++si) {
            for (int sj = 0; sj < n_scols; ++sj) {
                if (coarse_grid[si][sj].is_valid) {
                    nearest[si][sj] = {si, sj, 0.0f};
                }
            }
        }

        // Forward pass (top-left to bottom-right)
        for (int si = 0; si < n_srows; ++si) {
            for (int sj = 0; sj < n_scols; ++sj) {
                if (si > 0 && nearest[si - 1][sj].i >= 0) {
                    int ni = nearest[si - 1][sj].i, nj = nearest[si - 1][sj].j;
                    float d2 = static_cast<float>((si - ni) * (si - ni) + (sj - nj) * (sj - nj));
                    if (d2 < nearest[si][sj].dist_sq) nearest[si][sj] = {ni, nj, d2};
                }
                if (sj > 0 && nearest[si][sj - 1].i >= 0) {
                    int ni = nearest[si][sj - 1].i, nj = nearest[si][sj - 1].j;
                    float d2 = static_cast<float>((si - ni) * (si - ni) + (sj - nj) * (sj - nj));
                    if (d2 < nearest[si][sj].dist_sq) nearest[si][sj] = {ni, nj, d2};
                }
                if (si > 0 && sj > 0 && nearest[si - 1][sj - 1].i >= 0) {
                    int ni = nearest[si - 1][sj - 1].i, nj = nearest[si - 1][sj - 1].j;
                    float d2 = static_cast<float>((si - ni) * (si - ni) + (sj - nj) * (sj - nj));
                    if (d2 < nearest[si][sj].dist_sq) nearest[si][sj] = {ni, nj, d2};
                }
            }
        }

        // Backward pass (bottom-right to top-left)
        for (int si = n_srows - 1; si >= 0; --si) {
            for (int sj = n_scols - 1; sj >= 0; --sj) {
                if (si + 1 < n_srows && nearest[si + 1][sj].i >= 0) {
                    int ni = nearest[si + 1][sj].i, nj = nearest[si + 1][sj].j;
                    float d2 = static_cast<float>((si - ni) * (si - ni) + (sj - nj) * (sj - nj));
                    if (d2 < nearest[si][sj].dist_sq) nearest[si][sj] = {ni, nj, d2};
                }
                if (sj + 1 < n_scols && nearest[si][sj + 1].i >= 0) {
                    int ni = nearest[si][sj + 1].i, nj = nearest[si][sj + 1].j;
                    float d2 = static_cast<float>((si - ni) * (si - ni) + (sj - nj) * (sj - nj));
                    if (d2 < nearest[si][sj].dist_sq) nearest[si][sj] = {ni, nj, d2};
                }
                if (si + 1 < n_srows && sj + 1 < n_scols && nearest[si + 1][sj + 1].i >= 0) {
                    int ni = nearest[si + 1][sj + 1].i, nj = nearest[si + 1][sj + 1].j;
                    float d2 = static_cast<float>((si - ni) * (si - ni) + (sj - nj) * (sj - nj));
                    if (d2 < nearest[si][sj].dist_sq) nearest[si][sj] = {ni, nj, d2};
                }
            }
        }

        // Propagate nearest valid land metrics to all empty/water nodes
        for (int si = 0; si < n_srows; ++si) {
            for (int sj = 0; sj < n_scols; ++sj) {
                if (!coarse_grid[si][sj].is_valid && nearest[si][sj].i >= 0) {
                    int ni = nearest[si][sj].i, nj = nearest[si][sj].j;
                    if (ni >= 0 && ni < n_srows && nj >= 0 && nj < n_scols && coarse_grid[ni][nj].is_valid) {
                        coarse_grid[si][sj] = coarse_grid[ni][nj];
                        coarse_grid[si][sj].is_valid = true;
                    }
                }
            }
        }

        // Guarantee 100% coverage: fallback to any valid cell if extreme topology left any cell unreached
        int fallback_i = -1, fallback_j = -1;
        for (int si = 0; si < n_srows && fallback_i < 0; ++si) {
            for (int sj = 0; sj < n_scols; ++sj) {
                if (coarse_grid[si][sj].is_valid) {
                    fallback_i = si;
                    fallback_j = sj;
                    break;
                }
            }
        }
        if (fallback_i >= 0) {
            for (int si = 0; si < n_srows; ++si) {
                for (int sj = 0; sj < n_scols; ++sj) {
                    if (!coarse_grid[si][sj].is_valid) {
                        coarse_grid[si][sj] = coarse_grid[fallback_i][fallback_j];
                        coarse_grid[si][sj].is_valid = true;
                    }
                }
            }
        }
    }

    // 2b. Bilinear upsampling to full DEM resolution with fine-scale soil moisture & adaptation overlay
    #pragma omp parallel for schedule(monotonic:dynamic, 16)
    for (int r = 0; r < rows; ++r)
    {
        int si = std::min(r / stride, n_srows - 2);
        while (si + 1 < n_srows - 1 && sample_rows[si + 1] <= r) ++si;
        int r0 = sample_rows[si], r1 = sample_rows[si + 1];
        float tr = (r1 > r0) ? static_cast<float>(r - r0) / (r1 - r0) : 0.0f;

        for (int c = 0; c < cols; ++c)
        {
            if (pcr::isMV(input.DEM->data[r][c]))
            {
                pcr::setMV(input.fd_ret_SPEI_BASE_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_SPEI_BASE_MEAN->data[r][c]);
                pcr::setMV(input.fd_ret_DEFICIT_BASE_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_SEVERITY_BASE_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_DURATION_BASE_MEAN->data[r][c]);

                pcr::setMV(input.fd_ret_SPEI_SCEN_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_SPEI_SCEN_MEAN->data[r][c]);
                pcr::setMV(input.fd_ret_DEFICIT_SCEN_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_SEVERITY_SCEN_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_DURATION_SCEN_MEAN->data[r][c]);

                pcr::setMV(input.fd_ret_DELTA_SPEI->data[r][c]);
                pcr::setMV(input.fd_ret_DELTA_DEFICIT->data[r][c]);
                pcr::setMV(input.fd_ret_DELTA_SEVERITY->data[r][c]);
                pcr::setMV(input.fd_ret_REL_SEVERITY_PCT->data[r][c]);
                pcr::setMV(input.fd_ret_ADAPT_BENEFIT->data[r][c]);
                pcr::setMV(input.fd_ret_BENEFIT_DEFICIT_MM->data[r][c]);

                pcr::setMV(input.fd_ret_AGRI_SPEI_BASE_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_SPEI_SCEN_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_DEFICIT_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_SEVERITY_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_DURATION_MEAN->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_DELTA_SPEI->data[r][c]);
                if (input.fd_ret_SOIL_MOISTURE) pcr::setMV(input.fd_ret_SOIL_MOISTURE->data[r][c]);

                pcr::setMV(input.fd_ret_RP_SPEI->data[r][c]);
                pcr::setMV(input.fd_ret_RP_DEFICIT->data[r][c]);

                pcr::setMV(input.fd_ret_EVENT1_SPEI_BASE->data[r][c]);
                pcr::setMV(input.fd_ret_EVENT1_SPEI_SCEN->data[r][c]);
                pcr::setMV(input.fd_ret_EVENT1_DEFICIT->data[r][c]);
                continue;
            }

            int sj = std::min(c / stride, n_scols - 2);
            while (sj + 1 < n_scols - 1 && sample_cols[sj + 1] <= c) ++sj;
            int c0 = sample_cols[sj], c1 = sample_cols[sj + 1];
            float tc = (c1 > c0) ? static_cast<float>(c - c0) / (c1 - c0) : 0.0f;

            const auto& c00 = coarse_grid[si][sj];
            const auto& c10 = coarse_grid[si + 1][sj];
            const auto& c01 = coarse_grid[si][sj + 1];
            const auto& c11 = coarse_grid[si + 1][sj + 1];

            float w00 = (1.0f - tr) * (1.0f - tc);
            float w10 = tr * (1.0f - tc);
            float w01 = (1.0f - tr) * tc;
            float w11 = tr * tc;

            float w_sum = 0.0f;
            if (c00.is_valid) w_sum += w00;
            if (c10.is_valid) w_sum += w10;
            if (c01.is_valid) w_sum += w01;
            if (c11.is_valid) w_sum += w11;

            if (w_sum < 1e-5f)
            {
                pcr::setMV(input.fd_ret_SPEI_BASE_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_SPEI_BASE_MEAN->data[r][c]);
                pcr::setMV(input.fd_ret_DEFICIT_BASE_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_SEVERITY_BASE_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_DURATION_BASE_MEAN->data[r][c]);

                pcr::setMV(input.fd_ret_SPEI_SCEN_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_SPEI_SCEN_MEAN->data[r][c]);
                pcr::setMV(input.fd_ret_DEFICIT_SCEN_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_SEVERITY_SCEN_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_DURATION_SCEN_MEAN->data[r][c]);

                pcr::setMV(input.fd_ret_DELTA_SPEI->data[r][c]);
                pcr::setMV(input.fd_ret_DELTA_DEFICIT->data[r][c]);
                pcr::setMV(input.fd_ret_DELTA_SEVERITY->data[r][c]);
                pcr::setMV(input.fd_ret_REL_SEVERITY_PCT->data[r][c]);
                pcr::setMV(input.fd_ret_ADAPT_BENEFIT->data[r][c]);
                pcr::setMV(input.fd_ret_BENEFIT_DEFICIT_MM->data[r][c]);

                pcr::setMV(input.fd_ret_AGRI_SPEI_BASE_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_SPEI_SCEN_PEAK->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_DEFICIT_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_SEVERITY_TOTAL->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_DURATION_MEAN->data[r][c]);
                pcr::setMV(input.fd_ret_AGRI_DELTA_SPEI->data[r][c]);
                if (input.fd_ret_SOIL_MOISTURE) pcr::setMV(input.fd_ret_SOIL_MOISTURE->data[r][c]);

                pcr::setMV(input.fd_ret_RP_SPEI->data[r][c]);
                pcr::setMV(input.fd_ret_RP_DEFICIT->data[r][c]);

                pcr::setMV(input.fd_ret_EVENT1_SPEI_BASE->data[r][c]);
                pcr::setMV(input.fd_ret_EVENT1_SPEI_SCEN->data[r][c]);
                pcr::setMV(input.fd_ret_EVENT1_DEFICIT->data[r][c]);
                continue;
            }

            float inv_w = 1.0f / w_sum;
            auto bilerp = [&](float CoarseCellResult::* member) -> float {
                float val = 0.0f;
                if (c00.is_valid) val += w00 * (c00.*member);
                if (c10.is_valid) val += w10 * (c10.*member);
                if (c01.is_valid) val += w01 * (c01.*member);
                if (c11.is_valid) val += w11 * (c11.*member);
                return val * inv_w;
            };

            float rp_base_event_def = bilerp(&CoarseCellResult::rp_base_event_def);
            float rp_scen_event_def = bilerp(&CoarseCellResult::rp_scen_event_def);
            float rp_base_spei      = bilerp(&CoarseCellResult::rp_base_spei);
            float rp_spei           = bilerp(&CoarseCellResult::rp_spei);
            float base_sum_spei     = bilerp(&CoarseCellResult::base_sum_spei);
            float scen_sum_spei     = bilerp(&CoarseCellResult::scen_sum_spei);
            float base_total_severity       = bilerp(&CoarseCellResult::base_total_severity);
            float scen_total_severity       = bilerp(&CoarseCellResult::scen_total_severity);
            float base_total_drought_months = bilerp(&CoarseCellResult::base_total_drought_months);
            float scen_total_drought_months = bilerp(&CoarseCellResult::scen_total_drought_months);
            float event1_spei_base  = bilerp(&CoarseCellResult::event1_spei_base);
            float event1_spei_scen  = bilerp(&CoarseCellResult::event1_spei_scen);
            float event1_def        = bilerp(&CoarseCellResult::event1_def);
            float unadapt_peak_spei = bilerp(&CoarseCellResult::unadapt_peak_spei);
            float unadapt_total_deficit = bilerp(&CoarseCellResult::unadapt_total_deficit);
            float rp_unadapt_event_def = bilerp(&CoarseCellResult::rp_unadapt_event_def);
            float scen_peak_spei    = bilerp(&CoarseCellResult::scen_peak_spei);
            float scen_total_deficit = bilerp(&CoarseCellResult::scen_total_deficit);
            float cell_alpha        = bilerp(&CoarseCellResult::dist_alpha);

            // Fine-grid local agricultural moisture & adaptation calculations
            float sm_val = 0.25f;
            if (input.SOIL_MOISTURE && !pcr::isMV(input.SOIL_MOISTURE->data[r][c]))
            {
                sm_val = input.SOIL_MOISTURE->data[r][c];
            }
            if (input.fd_ret_SOIL_MOISTURE) input.fd_ret_SOIL_MOISTURE->data[r][c] = sm_val;

            float irrig = (input.adapt_irrigation_map && !pcr::isMV(input.adapt_irrigation_map->data[r][c])) ?
                          input.adapt_irrigation_map->data[r][c] : input.adapt_irrigation_supply;
            float ret_buf = (input.adapt_retention_map && !pcr::isMV(input.adapt_retention_map->data[r][c])) ?
                            input.adapt_retention_map->data[r][c] : input.adapt_retention_buffer;

            float avail_buf = FastDrought::ComputeAvailableSoilWaterBuffer(sm_val);
            float total_buf = avail_buf + ret_buf;

            float rp_base_agri_def = std::max(0.0f, rp_base_event_def - avail_buf);
            float rp_scen_agri_def = std::max(0.0f, rp_scen_event_def - (total_buf + irrig));

            float base_mitig = rp_base_event_def - rp_base_agri_def;
            float scen_mitig = rp_scen_event_def - rp_scen_agri_def;
            float safe_alpha = std::max(10.0f, cell_alpha);

            float rp_agri_base_spei = std::min(0.0f, rp_base_spei + base_mitig / safe_alpha);
            float rp_agri_spei = std::min(0.0f, rp_spei + scen_mitig / safe_alpha);

            input.fd_ret_RP_SPEI->data[r][c] = rp_spei;
            input.fd_ret_RP_DEFICIT->data[r][c] = (run_scenarios ? rp_scen_event_def : rp_base_event_def);

            input.fd_ret_SPEI_BASE_PEAK->data[r][c] = rp_base_spei;
            input.fd_ret_SPEI_BASE_MEAN->data[r][c] = base_sum_spei / num_events;
            input.fd_ret_DEFICIT_BASE_TOTAL->data[r][c] = rp_base_event_def;
            input.fd_ret_SEVERITY_BASE_TOTAL->data[r][c] = base_total_severity;
            input.fd_ret_DURATION_BASE_MEAN->data[r][c] = base_total_drought_months / num_events;

            input.fd_ret_SPEI_SCEN_PEAK->data[r][c] = (run_scenarios ? rp_spei : rp_base_spei);
            input.fd_ret_SPEI_SCEN_MEAN->data[r][c] = scen_sum_spei / num_events;
            input.fd_ret_DEFICIT_SCEN_TOTAL->data[r][c] = (run_scenarios ? rp_scen_event_def : rp_base_event_def);
            input.fd_ret_SEVERITY_SCEN_TOTAL->data[r][c] = scen_total_severity;
            input.fd_ret_DURATION_SCEN_MEAN->data[r][c] = scen_total_drought_months / num_events;

            input.fd_ret_AGRI_SPEI_BASE_PEAK->data[r][c] = rp_agri_base_spei;
            input.fd_ret_AGRI_SPEI_SCEN_PEAK->data[r][c] = (run_scenarios ? rp_agri_spei : rp_agri_base_spei);
            input.fd_ret_AGRI_DEFICIT_TOTAL->data[r][c] = (run_scenarios ? rp_scen_agri_def : rp_base_agri_def);
            input.fd_ret_AGRI_SEVERITY_TOTAL->data[r][c] = base_total_severity;
            input.fd_ret_AGRI_DURATION_MEAN->data[r][c] = base_total_drought_months / num_events;
            input.fd_ret_AGRI_DELTA_SPEI->data[r][c] = (run_scenarios ? (rp_agri_spei - rp_agri_base_spei) : 0.0f);

            input.fd_ret_EVENT1_SPEI_BASE->data[r][c] = event1_spei_base;
            input.fd_ret_EVENT1_SPEI_SCEN->data[r][c] = event1_spei_scen;
            input.fd_ret_EVENT1_DEFICIT->data[r][c] = event1_def;

            if (run_scenarios)
            {
                input.fd_ret_DELTA_SPEI->data[r][c] = rp_spei - rp_base_spei;
                input.fd_ret_DELTA_DEFICIT->data[r][c] = rp_scen_event_def - rp_base_event_def;
                input.fd_ret_DELTA_SEVERITY->data[r][c] = scen_total_severity - base_total_severity;
                if (base_total_severity > 0.001f)
                {
                    input.fd_ret_REL_SEVERITY_PCT->data[r][c] = ((scen_total_severity - base_total_severity) / base_total_severity) * 100.0f;
                }
                else
                {
                    input.fd_ret_REL_SEVERITY_PCT->data[r][c] = 0.0f;
                }
            }
            else
            {
                input.fd_ret_DELTA_SPEI->data[r][c] = 0.0f;
                input.fd_ret_DELTA_DEFICIT->data[r][c] = 0.0f;
                input.fd_ret_DELTA_SEVERITY->data[r][c] = 0.0f;
                input.fd_ret_REL_SEVERITY_PCT->data[r][c] = 0.0f;
            }

            if (has_adaptation_forcing)
            {
                input.fd_ret_ADAPT_BENEFIT->data[r][c] = std::max(0.0f, scen_peak_spei - unadapt_peak_spei);
                input.fd_ret_BENEFIT_DEFICIT_MM->data[r][c] = std::max(0.0f, rp_unadapt_event_def - rp_scen_agri_def);
            }
            else
            {
                input.fd_ret_ADAPT_BENEFIT->data[r][c] = 0.0f;
                input.fd_ret_BENEFIT_DEFICIT_MM->data[r][c] = 0.0f;
            }
        }
    }

    // Merge multi-threaded domain accumulators
    uint64_t total_valid_cells = 0;
    std::vector<EventAccumulator> event_accum(num_events);
    for (int t = 0; t < max_threads; ++t)
    {
        total_valid_cells += thread_valid_cells[t];
        for (int ev_idx = 0; ev_idx < num_events; ++ev_idx)
        {
            event_accum[ev_idx].sum_base_dur  += thread_event_accum[t][ev_idx].sum_base_dur;
            event_accum[ev_idx].sum_scen_dur  += thread_event_accum[t][ev_idx].sum_scen_dur;
            event_accum[ev_idx].sum_base_peak += thread_event_accum[t][ev_idx].sum_base_peak;
            event_accum[ev_idx].sum_scen_peak += thread_event_accum[t][ev_idx].sum_scen_peak;
            event_accum[ev_idx].sum_base_sev  += thread_event_accum[t][ev_idx].sum_base_sev;
            event_accum[ev_idx].sum_scen_sev  += thread_event_accum[t][ev_idx].sum_scen_sev;
            event_accum[ev_idx].sum_base_def  += thread_event_accum[t][ev_idx].sum_base_def;
            event_accum[ev_idx].sum_scen_def  += thread_event_accum[t][ev_idx].sum_scen_def;
            event_accum[ev_idx].sum_net_ben   += thread_event_accum[t][ev_idx].sum_net_ben;
            event_accum[ev_idx].sum_base_agri_peak += thread_event_accum[t][ev_idx].sum_base_agri_peak;
            event_accum[ev_idx].sum_scen_agri_peak += thread_event_accum[t][ev_idx].sum_scen_agri_peak;
            event_accum[ev_idx].sum_base_agri_def  += thread_event_accum[t][ev_idx].sum_base_agri_def;
            event_accum[ev_idx].sum_scen_agri_def  += thread_event_accum[t][ev_idx].sum_scen_agri_def;
        }
    }

    double denom = (total_valid_cells > 0) ? static_cast<double>(total_valid_cells) : 1.0;
    input.domain_events_summary.resize(num_events);
    for (int ev_idx = 0; ev_idx < num_events; ++ev_idx)
    {
        FDInputs::DomainEventSummary &s = input.domain_events_summary[ev_idx];
        s.rank = ev_idx + 1;
        s.baseline_duration = static_cast<float>(event_accum[ev_idx].sum_base_dur / denom);
        s.scenario_duration = static_cast<float>(event_accum[ev_idx].sum_scen_dur / denom);
        s.baseline_peak_spei = static_cast<float>(event_accum[ev_idx].sum_base_peak / denom);
        s.scenario_peak_spei = static_cast<float>(event_accum[ev_idx].sum_scen_peak / denom);
        s.delta_peak_spei = s.scenario_peak_spei - s.baseline_peak_spei;
        s.baseline_severity = static_cast<float>(event_accum[ev_idx].sum_base_sev / denom);
        s.scenario_severity = static_cast<float>(event_accum[ev_idx].sum_scen_sev / denom);
        s.severity_change_pct = (s.baseline_severity > 0.001f)
            ? ((s.scenario_severity - s.baseline_severity) / s.baseline_severity) * 100.0f
            : 0.0f;
        s.baseline_deficit_mm = static_cast<float>(event_accum[ev_idx].sum_base_def / denom);
        s.scenario_deficit_mm = static_cast<float>(event_accum[ev_idx].sum_scen_def / denom);
        s.net_benefit_deficit_mm = static_cast<float>(event_accum[ev_idx].sum_net_ben / denom);
        s.baseline_agri_peak_spei = static_cast<float>(event_accum[ev_idx].sum_base_agri_peak / denom);
        s.scenario_agri_peak_spei = static_cast<float>(event_accum[ev_idx].sum_scen_agri_peak / denom);
        s.baseline_agri_deficit_mm = static_cast<float>(event_accum[ev_idx].sum_base_agri_def / denom);
        s.scenario_agri_deficit_mm = static_cast<float>(event_accum[ev_idx].sum_scen_agri_def / denom);
    }

    // 3. Domain Summary Statistics Logging
    auto compute_stats = [](const std::shared_ptr<GeoMapf>& m, float& min_v, float& max_v, float& mean_v) {
        min_v = 1e30f; max_v = -1e30f;
        double sum = 0.0; int count = 0;
        if (!m) return;
        for (int r = 0; r < m->nrRows(); ++r) {
            for (int c = 0; c < m->nrCols(); ++c) {
                float val = m->data[r][c];
                if (!pcr::isMV(val) && std::isfinite(val)) {
                    min_v = std::min(min_v, val);
                    max_v = std::max(max_v, val);
                    sum += val;
                    count++;
                }
            }
        }
        mean_v = count > 0 ? static_cast<float>(sum / count) : 0.0f;
    };

    float min_b_spei, max_b_spei, mean_b_spei;
    float min_s_spei, max_s_spei, mean_s_spei;
    float min_d_spei, max_d_spei, mean_d_spei;
    float min_d_def, max_d_def, mean_d_def;
    float min_ben, max_ben, mean_ben;
    float min_bdef, max_bdef, mean_bdef;
    float min_rp_spei, max_rp_spei, mean_rp_spei;
    float min_rp_def, max_rp_def, mean_rp_def;
    float min_b_sev, max_b_sev, mean_b_sev;
    float min_s_sev, max_s_sev, mean_s_sev;
    float min_sev_pct, max_sev_pct, mean_sev_pct;

    compute_stats(input.fd_ret_SPEI_BASE_PEAK, min_b_spei, max_b_spei, mean_b_spei);
    compute_stats(input.fd_ret_SPEI_SCEN_PEAK, min_s_spei, max_s_spei, mean_s_spei);
    compute_stats(input.fd_ret_DELTA_SPEI, min_d_spei, max_d_spei, mean_d_spei);
    compute_stats(input.fd_ret_DELTA_DEFICIT, min_d_def, max_d_def, mean_d_def);
    compute_stats(input.fd_ret_ADAPT_BENEFIT, min_ben, max_ben, mean_ben);
    compute_stats(input.fd_ret_BENEFIT_DEFICIT_MM, min_bdef, max_bdef, mean_bdef);
    compute_stats(input.fd_ret_RP_SPEI, min_rp_spei, max_rp_spei, mean_rp_spei);
    compute_stats(input.fd_ret_RP_DEFICIT, min_rp_def, max_rp_def, mean_rp_def);
    compute_stats(input.fd_ret_SEVERITY_BASE_TOTAL, min_b_sev, max_b_sev, mean_b_sev);
    compute_stats(input.fd_ret_SEVERITY_SCEN_TOTAL, min_s_sev, max_s_sev, mean_s_sev);
    compute_stats(input.fd_ret_REL_SEVERITY_PCT, min_sev_pct, max_sev_pct, mean_sev_pct);

    float min_agri_spei, max_agri_spei, mean_agri_spei;
    float min_agri_def, max_agri_def, mean_agri_def;
    float min_sm, max_sm, mean_sm;
    compute_stats(input.fd_ret_AGRI_SPEI_BASE_PEAK, min_agri_spei, max_agri_spei, mean_agri_spei);
    compute_stats(input.fd_ret_AGRI_DEFICIT_TOTAL, min_agri_def, max_agri_def, mean_agri_def);
    compute_stats(input.fd_ret_SOIL_MOISTURE, min_sm, max_sm, mean_sm);

    // Consolidated site risk score calculation at domain center
    FastDrought::DroughtDistributionParams center_dist;
    center_dist.alpha = (input.DIST_ALPHA ? input.DIST_ALPHA->data[rows/2][cols/2] : 65.0f);
    center_dist.beta  = (input.DIST_BETA  ? input.DIST_BETA->data[rows/2][cols/2]  : 2.2f);
    center_dist.gamma = (input.DIST_GAMMA ? input.DIST_GAMMA->data[rows/2][cols/2] : -120.0f);

    int worst_dur = input.domain_events_summary.empty() ? 7 : static_cast<int>(std::round(input.domain_events_summary[0].baseline_duration));
    float worst_pk = input.domain_events_summary.empty() ? -2.3f : input.domain_events_summary[0].baseline_peak_spei;
    auto site_risk = FastDrought::CalculateSiteDroughtRiskScore(input.latitude, input.longitude, center_dist, worst_dur, worst_pk);

    // A. Log Top 20 Historical Drought Events Matrix
    FF::coutI << "-----------------------------------------------------------------------------------------------------------------------------" << std::endl;
    FF::coutI << "[FastDrought] Top 20 Historical Multi-Month Drought Events Matrix (Domain Mean):" << std::endl;
    FF::coutI << "-----------------------------------------------------------------------------------------------------------------------------" << std::endl;
    FF::coutI << " Rank | Base Dur | Scen Dur | Base Peak | Scen Peak | Delta SPEI | Base Sev | Scen Sev | Sev % Change | Base Deficit | Scen Deficit | Net Benefit" << std::endl;
    FF::coutI << "------+----------+----------+-----------+-----------+------------+----------+----------+--------------+--------------+--------------+------------" << std::endl;
    for (const auto& ev : input.domain_events_summary)
    {
        char buf[256];
        std::snprintf(buf, sizeof(buf),
            "  #%-2d | %5.1f mo | %5.1f mo |   %5.2f   |   %5.2f   |   %+5.2f    |  %6.2f  |  %6.2f  |   %+6.1f%%    |  %7.1f mm  |  %7.1f mm  | %+6.1f mm",
            ev.rank,
            ev.baseline_duration,
            ev.scenario_duration,
            ev.baseline_peak_spei,
            ev.scenario_peak_spei,
            ev.delta_peak_spei,
            ev.baseline_severity,
            ev.scenario_severity,
            ev.severity_change_pct,
            ev.baseline_deficit_mm,
            ev.scenario_deficit_mm,
            ev.net_benefit_deficit_mm
        );
        FF::coutI << buf << std::endl;
    }
    FF::coutI << "-----------------------------------------------------------------------------------------------------------------------------" << std::endl;

    // B. Log General Drought Risk & Area Climatology Numbers
    FF::coutI << "[FastDrought] General Drought Risk & Climatology Overview for Target Area:" << std::endl;
    FF::coutI << "              - Site Drought Risk Score:    " << site_risk.score << "/100 (" << site_risk.level << " Risk Category)" << std::endl;
    FF::coutI << "              - Risk Assessment Headline:   " << site_risk.headline << std::endl;
    FF::coutI << "              - Risk Assessment Summary:    " << site_risk.summary << std::endl;
    FF::coutI << "              - Volumetric Soil Moisture:   Mean = " << mean_sm << " m3/m3 [Domain Range: " << min_sm << " - " << max_sm << " m3/m3]" << std::endl;
    FF::coutI << "              - Agricultural Drought SPEI:  Mean = " << mean_agri_spei << " (vs Meteorological SPEI = " << mean_b_spei << ")" << std::endl;
    FF::coutI << "              - Agricultural Deficit Gap:   Mean = " << mean_agri_def << " mm (Soil buffer mitigated " << (mean_rp_def - mean_agri_def) << " mm deficit)" << std::endl;
    FF::coutI << "              - Annual Deficit Season:      " << site_risk.annual_deficit_months << " months/year where Evaporation > Rainfall" << std::endl;
    FF::coutI << "              - Typical Summer Moisture Gap:-" << site_risk.typical_summer_deficit_mm << " mm seasonal deficit" << std::endl;
    FF::coutI << "              - Severe Drought Recurrence:  ~1 in " << site_risk.drought_frequency_years << " years recurrence" << std::endl;
    FF::coutI << "              - Target Return Period (Tr):  1-in-" << input.return_period << " Year Extreme Quantile" << std::endl;
    FF::coutI << "                * Expected Extreme SPEI:    " << mean_rp_spei << " (Domain Mean)" << std::endl;
    FF::coutI << "                * Expected Water Deficit:   " << mean_rp_def << " mm (Domain Mean)" << std::endl;
    FF::coutI << "              - Baseline 20-Event Severity: " << mean_b_sev << " (Domain Peak SPEI: " << min_b_spei << ")" << std::endl;
    if (run_scenarios)
    {
        FF::coutI << "              - Scenario 20-Event Severity: " << mean_s_sev << " (Domain Peak SPEI: " << min_s_spei << ")" << std::endl;
        FF::coutI << "              - Net Severity Shift:         " << (mean_sev_pct >= 0 ? "+" : "") << mean_sev_pct << "% (" << (mean_sev_pct > 0 ? "Increased Stress" : "Reduced Stress / Protected") << ")" << std::endl;
        FF::coutI << "              - Net Water Deficit Delta:    " << (mean_d_def >= 0 ? "+" : "") << mean_d_def << " mm" << std::endl;
    }
    else
    {
        FF::coutI << "              - Scenario Status:            Baseline only (No climate warming or adaptation changes applied)" << std::endl;
    }
    if (has_adaptation_forcing)
    {
        FF::coutI << "              - Adaptation Benefit (SPEI):  Mean = +" << mean_ben << " SPEI units, Max = +" << max_ben << " units" << std::endl;
        FF::coutI << "              - Moisture Deficit Preserved: Mean = +" << mean_bdef << " mm, Max = +" << max_bdef << " mm" << std::endl;
    }
    else
    {
        FF::coutI << "              - Adaptation Benefit:         0.0 mm (No adaptation interventions configured)" << std::endl;
    }
    FF::coutI << "=============================================================================================================================" << std::endl;

    return 0;
}

#endif // FDCALLMODEL_H
