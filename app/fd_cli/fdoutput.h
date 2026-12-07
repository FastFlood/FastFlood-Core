//
// Created for FastDrought CLI
//

#ifndef FDOUTPUT_H
#define FDOUTPUT_H

#include <string>
#include <iostream>
#include <fstream>
#include <iomanip>

#include "../common/defines.h"
#include "../ffoutput.h"
#include "../io/ffio.h"
#include "cl/clargparser.h"
#include "fdmodelinput.h"
#include "map/map.h"

inline std::string insert_fd_suffix(const std::string& filepath, const std::string& suffix)
{
    size_t dot_pos = filepath.find_last_of(".");
    if (dot_pos == std::string::npos || dot_pos == 0)
    {
        return filepath + suffix;
    }
    return filepath.substr(0, dot_pos) + suffix + filepath.substr(dot_pos);
}

inline void WriteDroughtEventsCSV(const std::string& csv_filepath, const std::vector<FDInputs::DomainEventSummary>& events)
{
    std::ofstream ofs(csv_filepath);
    if (!ofs.is_open())
    {
        FF::coutE << "[!] Failed to open CSV file for writing: " << csv_filepath << std::endl;
        return;
    }
    // Headers matching DroughtClimateModal.svelte:generateCsvContent() with agricultural extensions
    ofs << "Event_Rank,Baseline_Duration_Months,Scenario_Duration_Months,Baseline_Peak_SPEI,Scenario_Peak_SPEI,Delta_Peak_SPEI,Baseline_Severity,Scenario_Severity,Severity_Change_Percent,Baseline_Deficit_mm,Scenario_Deficit_mm,Net_Deficit_Benefit_mm,Baseline_Agri_Peak_SPEI,Scenario_Agri_Peak_SPEI,Baseline_Agri_Deficit_mm,Scenario_Agri_Deficit_mm\n";
    for (const auto& ev : events)
    {
        ofs << ev.rank << ","
            << std::fixed << std::setprecision(1) << ev.baseline_duration << ","
            << ev.scenario_duration << ","
            << std::setprecision(2) << ev.baseline_peak_spei << ","
            << ev.scenario_peak_spei << ","
            << ev.delta_peak_spei << ","
            << ev.baseline_severity << ","
            << ev.scenario_severity << ","
            << std::setprecision(1) << ev.severity_change_pct << ","
            << ev.baseline_deficit_mm << ","
            << ev.scenario_deficit_mm << ","
            << ev.net_benefit_deficit_mm << ","
            << std::setprecision(2) << ev.baseline_agri_peak_spei << ","
            << ev.scenario_agri_peak_spei << ","
            << std::setprecision(1) << ev.baseline_agri_deficit_mm << ","
            << ev.scenario_agri_deficit_mm << "\n";
    }
    ofs.close();
    FF::coutI << "    [+] Exported 20-event drought matrix CSV table to: " << csv_filepath << std::endl;
}

inline int FDOutputResults(ArgParser &parser, FDInputs &input)
{
    FF::coutI << "=================================================================" << std::endl;
    FF::coutI << "[-] Writing FastDrought Output Rasters..." << std::endl;
    FF::coutI << "=================================================================" << std::endl;

    std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if (parser.IsArgSet("pseudomercator"))
    {
        do_proj = true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    std::string outdir = input.ff_input_out_dir;

    auto write_out = [&](const std::shared_ptr<GeoMapf>& map_ptr, const std::string& filename, const std::string& desc) {
        if (!map_ptr) return;
        std::string full_path = outdir + filename;
        FF::coutI << "    [+] Writing " << desc << " to: " << full_path << std::endl;
        writeRasterProjected(*map_ptr, full_path, format, -1, true, do_proj, p);
    };

    // 1. Digital Elevation Model
    if (parser.IsArgSet("dout") && input.DEM)
    {
        write_out(input.DEM, parser.GetValue("dout", 0), "Reference DEM");
    }

    // 2. Base Composite Drought Hazard Output
    if (parser.IsArgSet("droughtout"))
    {
        std::string base_path = parser.GetValue("droughtout", 0);
        write_out(input.fd_ret_SPEI_BASE_PEAK,       insert_fd_suffix(base_path, "_spei"),           "Baseline Peak Drought Intensity (SPEI)");
        write_out(input.fd_ret_SPEI_SCEN_PEAK,       insert_fd_suffix(base_path, "_spei_scen"),      "Scenario Peak Drought Intensity (SPEI)");
        write_out(input.fd_ret_DELTA_SPEI,           insert_fd_suffix(base_path, "_spei_delta"),     "Relative Drought Change (Delta SPEI)");
        write_out(input.fd_ret_DEFICIT_BASE_TOTAL,   insert_fd_suffix(base_path, "_deficit"),        "Baseline Cumulative Water Deficit [mm]");
        write_out(input.fd_ret_DEFICIT_SCEN_TOTAL,   insert_fd_suffix(base_path, "_deficit_scen"),   "Scenario Cumulative Water Deficit [mm]");
        write_out(input.fd_ret_DELTA_DEFICIT,        insert_fd_suffix(base_path, "_deficit_delta"),   "Relative Water Deficit Change [mm]");
        write_out(input.fd_ret_SEVERITY_BASE_TOTAL,  insert_fd_suffix(base_path, "_severity"),       "Baseline Drought Severity");
        write_out(input.fd_ret_SEVERITY_SCEN_TOTAL,  insert_fd_suffix(base_path, "_severity_scen"),  "Scenario Drought Severity");
        write_out(input.fd_ret_DELTA_SEVERITY,       insert_fd_suffix(base_path, "_severity_delta"), "Relative Drought Severity Change");
        write_out(input.fd_ret_DURATION_BASE_MEAN,   insert_fd_suffix(base_path, "_duration"),       "Baseline Mean Drought Duration [months]");
        write_out(input.fd_ret_DURATION_SCEN_MEAN,   insert_fd_suffix(base_path, "_duration_scen"),  "Scenario Mean Drought Duration [months]");
        write_out(input.fd_ret_ADAPT_BENEFIT,        insert_fd_suffix(base_path, "_benefit"),        "Adaptation Benefit (Delta SPEI)");
        write_out(input.fd_ret_BENEFIT_DEFICIT_MM,   insert_fd_suffix(base_path, "_benefit_def"),    "Adaptation Moisture Deficit Preserved [mm]");
        write_out(input.fd_ret_REL_SEVERITY_PCT,     insert_fd_suffix(base_path, "_severity_pct"),   "Relative Severity Change [%]");
        write_out(input.fd_ret_RP_SPEI,              insert_fd_suffix(base_path, "_rp_spei"),        "Target Return Period Drought SPEI");
        write_out(input.fd_ret_RP_DEFICIT,           insert_fd_suffix(base_path, "_rp_deficit"),     "Target Return Period Water Deficit [mm]");
        write_out(input.fd_ret_AGRI_SPEI_BASE_PEAK,  insert_fd_suffix(base_path, "_agri_spei"),      "Baseline Peak Agricultural Drought Intensity (Agri-SPEI)");
        write_out(input.fd_ret_AGRI_SPEI_SCEN_PEAK,  insert_fd_suffix(base_path, "_agri_spei_scen"), "Scenario Peak Agricultural Drought Intensity (Agri-SPEI)");
        write_out(input.fd_ret_AGRI_DELTA_SPEI,      insert_fd_suffix(base_path, "_agri_spei_delta"),"Relative Agricultural SPEI Change");
        write_out(input.fd_ret_AGRI_DEFICIT_TOTAL,   insert_fd_suffix(base_path, "_agri_deficit"),   "Cumulative Agricultural Water Deficit [mm]");
        write_out(input.fd_ret_AGRI_SEVERITY_TOTAL,  insert_fd_suffix(base_path, "_agri_severity"),  "Baseline Agricultural Drought Severity");
        write_out(input.fd_ret_AGRI_DURATION_MEAN,   insert_fd_suffix(base_path, "_agri_duration"),  "Baseline Mean Agricultural Drought Duration [months]");
        write_out(input.fd_ret_SOIL_MOISTURE,        insert_fd_suffix(base_path, "_sm"),             "Volumetric Soil Moisture [m3/m3]");
    }

    // 3. Individual Outputs: SPEI Drought Intensity
    if ((parser.IsArgSet("speiout") || parser.IsArgSet("speiminout")) && input.fd_ret_SPEI_BASE_PEAK)
    {
        std::string flag = parser.IsArgSet("speiout") ? "speiout" : "speiminout";
        write_out(input.fd_ret_SPEI_BASE_PEAK, parser.GetValue(flag, 0), "Peak Drought Intensity (SPEI)");
    }

    if (parser.IsArgSet("speiavgout") && input.fd_ret_SPEI_BASE_MEAN)
    {
        write_out(input.fd_ret_SPEI_BASE_MEAN, parser.GetValue("speiavgout", 0), "Average Drought SPEI");
    }

    if (parser.IsArgSet("speiscenout") && input.fd_ret_SPEI_SCEN_PEAK)
    {
        write_out(input.fd_ret_SPEI_SCEN_PEAK, parser.GetValue("speiscenout", 0), "Scenario Peak SPEI");
    }

    if ((parser.IsArgSet("speideltaout") || parser.IsArgSet("relspeiout")) && input.fd_ret_DELTA_SPEI)
    {
        std::string flag = parser.IsArgSet("speideltaout") ? "speideltaout" : "relspeiout";
        write_out(input.fd_ret_DELTA_SPEI, parser.GetValue(flag, 0), "Relative SPEI Change (Delta SPEI)");
    }

    // 4. Individual Outputs: Water Deficit [mm]
    if ((parser.IsArgSet("defout") || parser.IsArgSet("deficitsumout")) && input.fd_ret_DEFICIT_BASE_TOTAL)
    {
        std::string flag = parser.IsArgSet("defout") ? "defout" : "deficitsumout";
        write_out(input.fd_ret_DEFICIT_BASE_TOTAL, parser.GetValue(flag, 0), "Cumulative Water Deficit [mm]");
    }

    if (parser.IsArgSet("defscenout") && input.fd_ret_DEFICIT_SCEN_TOTAL)
    {
        write_out(input.fd_ret_DEFICIT_SCEN_TOTAL, parser.GetValue("defscenout", 0), "Scenario Cumulative Water Deficit [mm]");
    }

    if (parser.IsArgSet("defdeltaout") && input.fd_ret_DELTA_DEFICIT)
    {
        write_out(input.fd_ret_DELTA_DEFICIT, parser.GetValue("defdeltaout", 0), "Relative Water Deficit Change [mm]");
    }

    // 5. Individual Outputs: Severity and Duration
    if (parser.IsArgSet("sevout") && input.fd_ret_SEVERITY_BASE_TOTAL)
    {
        write_out(input.fd_ret_SEVERITY_BASE_TOTAL, parser.GetValue("sevout", 0), "Baseline Drought Severity");
    }

    if (parser.IsArgSet("sevscenout") && input.fd_ret_SEVERITY_SCEN_TOTAL)
    {
        write_out(input.fd_ret_SEVERITY_SCEN_TOTAL, parser.GetValue("sevscenout", 0), "Scenario Drought Severity");
    }

    if ((parser.IsArgSet("sevdeltaout") || parser.IsArgSet("deltaout")) && input.fd_ret_DELTA_SEVERITY)
    {
        std::string flag = parser.IsArgSet("sevdeltaout") ? "sevdeltaout" : "deltaout";
        write_out(input.fd_ret_DELTA_SEVERITY, parser.GetValue(flag, 0), "Relative Severity Change");
    }

    if (parser.IsArgSet("sevpctout") && input.fd_ret_REL_SEVERITY_PCT)
    {
        write_out(input.fd_ret_REL_SEVERITY_PCT, parser.GetValue("sevpctout", 0), "Relative Severity Change [%]");
    }

    if (parser.IsArgSet("durout") && input.fd_ret_DURATION_BASE_MEAN)
    {
        write_out(input.fd_ret_DURATION_BASE_MEAN, parser.GetValue("durout", 0), "Baseline Drought Duration [months]");
    }

    if (parser.IsArgSet("durscenout") && input.fd_ret_DURATION_SCEN_MEAN)
    {
        write_out(input.fd_ret_DURATION_SCEN_MEAN, parser.GetValue("durscenout", 0), "Scenario Drought Duration [months]");
    }

    // 6. Adaptation Benefit Maps
    if ((parser.IsArgSet("benefitout") || parser.IsArgSet("benefitspeiout")) && input.fd_ret_ADAPT_BENEFIT)
    {
        std::string flag = parser.IsArgSet("benefitout") ? "benefitout" : "benefitspeiout";
        write_out(input.fd_ret_ADAPT_BENEFIT, parser.GetValue(flag, 0), "Adaptation Benefit (Delta SPEI)");
    }

    if ((parser.IsArgSet("benefitdefout") || parser.IsArgSet("defbenefitout")) && input.fd_ret_BENEFIT_DEFICIT_MM)
    {
        std::string flag = parser.IsArgSet("benefitdefout") ? "benefitdefout" : "defbenefitout";
        write_out(input.fd_ret_BENEFIT_DEFICIT_MM, parser.GetValue(flag, 0), "Moisture Deficit Preserved via Adaptation [mm]");
    }

    // 7. Return Period Extreme Hazard Maps
    if (parser.IsArgSet("rpspeiout") && input.fd_ret_RP_SPEI)
    {
        write_out(input.fd_ret_RP_SPEI, parser.GetValue("rpspeiout", 0), "Target Return Period Drought SPEI");
    }

    if (parser.IsArgSet("rpdefout") && input.fd_ret_RP_DEFICIT)
    {
        write_out(input.fd_ret_RP_DEFICIT, parser.GetValue("rpdefout", 0), "Target Return Period Water Deficit [mm]");
    }

    // 7. Event 1 (Worst Historical Event) Peak SPEI
    if (parser.IsArgSet("eventout") && input.fd_ret_EVENT1_SPEI_BASE)
    {
        write_out(input.fd_ret_EVENT1_SPEI_BASE, parser.GetValue("eventout", 0), "Event 1 Peak Drought Intensity");
    }

    // 8. Distribution and Adaptation Maps
    if (parser.IsArgSet("alphaout") && input.DIST_ALPHA)
    {
        write_out(input.DIST_ALPHA, parser.GetValue("alphaout", 0), "Log-Logistic Alpha (Scale)");
    }
    if (parser.IsArgSet("betaout") && input.DIST_BETA)
    {
        write_out(input.DIST_BETA, parser.GetValue("betaout", 0), "Log-Logistic Beta (Shape)");
    }
    if (parser.IsArgSet("gammaout") && input.DIST_GAMMA)
    {
        write_out(input.DIST_GAMMA, parser.GetValue("gammaout", 0), "Log-Logistic Gamma (Origin)");
    }
    if (parser.IsArgSet("irrout") && input.adapt_irrigation_map)
    {
        write_out(input.adapt_irrigation_map, parser.GetValue("irrout", 0), "Agricultural Irrigation Map [mm/month]");
    }
    if (parser.IsArgSet("evapredout") && input.adapt_et_reduction_map)
    {
        write_out(input.adapt_et_reduction_map, parser.GetValue("evapredout", 0), "Evaporation Reduction Fraction");
    }
    if (parser.IsArgSet("retout") && input.adapt_retention_map)
    {
        write_out(input.adapt_retention_map, parser.GetValue("retout", 0), "Soil Water Retention Map [mm/month]");
    }

    // 8b. Agricultural Drought and Soil Moisture Outputs
    if (parser.IsArgSet("smout") && input.fd_ret_SOIL_MOISTURE)
    {
        write_out(input.fd_ret_SOIL_MOISTURE, parser.GetValue("smout", 0), "Volumetric Soil Moisture [m3/m3]");
    }
    if (parser.IsArgSet("agrispeiout") && input.fd_ret_AGRI_SPEI_BASE_PEAK)
    {
        write_out(input.fd_ret_AGRI_SPEI_BASE_PEAK, parser.GetValue("agrispeiout", 0), "Baseline Peak Agricultural Drought (Agri-SPEI)");
    }
    if (parser.IsArgSet("agrispeiscenout") && input.fd_ret_AGRI_SPEI_SCEN_PEAK)
    {
        write_out(input.fd_ret_AGRI_SPEI_SCEN_PEAK, parser.GetValue("agrispeiscenout", 0), "Scenario Peak Agricultural Drought (Agri-SPEI)");
    }
    if (parser.IsArgSet("agrideltaout") && input.fd_ret_AGRI_DELTA_SPEI)
    {
        write_out(input.fd_ret_AGRI_DELTA_SPEI, parser.GetValue("agrideltaout", 0), "Relative Agricultural SPEI Change");
    }
    if (parser.IsArgSet("agridefout") && input.fd_ret_AGRI_DEFICIT_TOTAL)
    {
        write_out(input.fd_ret_AGRI_DEFICIT_TOTAL, parser.GetValue("agridefout", 0), "Cumulative Agricultural Water Deficit [mm]");
    }
    if (parser.IsArgSet("agrisevout") && input.fd_ret_AGRI_SEVERITY_TOTAL)
    {
        write_out(input.fd_ret_AGRI_SEVERITY_TOTAL, parser.GetValue("agrisevout", 0), "Baseline Agricultural Drought Severity");
    }
    if (parser.IsArgSet("agridurout") && input.fd_ret_AGRI_DURATION_MEAN)
    {
        write_out(input.fd_ret_AGRI_DURATION_MEAN, parser.GetValue("agridurout", 0), "Baseline Mean Agricultural Drought Duration [months]");
    }

    // 9. Top 20 Drought Events Summary Table CSV Export
    if ((parser.IsArgSet("tableout") || parser.IsArgSet("csvout")) && !input.domain_events_summary.empty())
    {
        std::string flag = parser.IsArgSet("tableout") ? "tableout" : "csvout";
        std::string csv_path = outdir + parser.GetValue(flag, 0);
        WriteDroughtEventsCSV(csv_path, input.domain_events_summary);
    }
    else if (parser.IsArgSet("droughtout") && !input.domain_events_summary.empty())
    {
        std::string base_path = parser.GetValue("droughtout", 0);
        std::string csv_path = outdir + insert_fd_suffix(base_path, "_events");
        size_t dot_pos = csv_path.find_last_of(".");
        if (dot_pos != std::string::npos && csv_path.substr(dot_pos) != ".csv")
        {
            csv_path = csv_path.substr(0, dot_pos) + ".csv";
        }
        else if (dot_pos == std::string::npos)
        {
            csv_path += ".csv";
        }
        WriteDroughtEventsCSV(csv_path, input.domain_events_summary);
    }

    FF::coutI << "[-] All FastDrought output files written successfully." << std::endl;
    return 0;
}

#endif // FDOUTPUT_H
