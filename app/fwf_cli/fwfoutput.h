//
// Created for FastWildFire (FastFire) CLI
//

#ifndef FWFOUTPUT_H
#define FWFOUTPUT_H

#include <string>

#include "../common/defines.h"
#include "../ffoutput.h"
#include "../io/ffio.h"
#include "cl/clargparser.h"
#include "fwfmodelinput.h"
#include "map/map.h"

inline std::string insert_fwf_suffix(const std::string& filepath, const std::string& suffix)
{
    size_t dot_pos = filepath.find_last_of(".");
    if (dot_pos == std::string::npos || dot_pos == 0)
    {
        return filepath + suffix;
    }
    return filepath.substr(0, dot_pos) + suffix + filepath.substr(dot_pos);
}

inline int FWFOutputResults(ArgParser &parser, FWFInputs &input)
{
    FF::coutI << "Writing FastWildfire Output files..." << std::endl;

    std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if (parser.IsArgSet("pseudomercator"))
    {
        do_proj = true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    std::string outdir = input.ff_input_out_dir;

    // fuel models and the fire spread
    auto write_if = [&](const char * flag, const std::shared_ptr<GeoMapf> & m, const char * what)
    {
        if (!parser.IsArgSet(flag) || !m) return;
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing " << what << " to: " << path << std::endl;
        writeRasterProjected(*m, path, format, -1, true, do_proj, p);
    };
    write_if("fuelmodelout", input.fwf_ret_FuelModels ? input.fwf_ret_FuelModels : input.FUELCODES, "Scott and Burgan fuel models");
    write_if("arrivalout", input.fwf_ret_Arrival, "fire arrival time (hours)");
    write_if("rosout", input.fwf_ret_ROS, "head rate of spread (m/min)");
    write_if("intensityout", input.fwf_ret_Intensity, "fire line intensity (kW/m)");
    write_if("flameout", input.fwf_ret_Flame, "flame length (m)");
    write_if("crownout", input.fwf_ret_Crown, "burning crowns");
    write_if("shareout", input.fwf_ret_Share, "share of the runs in which a cell burns");

    if (parser.IsArgSet("ffwiout") && input.fwf_ret_FFWI_env)
    {
        std::string path = outdir + parser.GetValue("ffwiout", 0);
        FF::coutI << "Writing Realized Fosberg FFWI envelope map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_FFWI_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("ffdiout") && input.fwf_ret_FFDI_env)
    {
        std::string path = outdir + parser.GetValue("ffdiout", 0);
        FF::coutI << "Writing Realized McArthur FFDI envelope map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_FFDI_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("ffwimetout") && input.fwf_ret_FFWI_met_env)
    {
        std::string path = outdir + parser.GetValue("ffwimetout", 0);
        FF::coutI << "Writing Pure Meteorological Fosberg FFWI envelope map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_FFWI_met_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("ffdimetout") && input.fwf_ret_FFDI_met_env)
    {
        std::string path = outdir + parser.GetValue("ffdimetout", 0);
        FF::coutI << "Writing Pure Meteorological McArthur FFDI envelope map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_FFDI_met_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("hybout") && input.fwf_ret_H_hyb_env)
    {
        std::string path = outdir + parser.GetValue("hybout", 0);
        FF::coutI << "Writing Normalized Hybrid Hazard (H_hyb) envelope map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_H_hyb_env, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("jout") || parser.IsArgSet("riskout")) && input.fwf_ret_J_env)
    {
        std::string flag = parser.IsArgSet("jout") ? "jout" : "riskout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing Connected Landscape Risk (J_env) map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_J_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("exposureout") && input.fwf_ret_Exposure_env)
    {
        std::string path = outdir + parser.GetValue("exposureout", 0);
        FF::coutI << "Writing Combined Fire Exposure map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_Exposure_env, path, format, -1, true, do_proj, p);
    }
    if (parser.IsArgSet("emberout") && input.fwf_ret_Ember_env)
    {
        std::string path = outdir + parser.GetValue("emberout", 0);
        FF::coutI << "Writing Ember Exposure map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_Ember_env, path, format, -1, true, do_proj, p);
    }
    if (parser.IsArgSet("radiantout") && input.fwf_ret_Radiant_env)
    {
        std::string path = outdir + parser.GetValue("radiantout", 0);
        FF::coutI << "Writing Radiant Heat Exposure map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_Radiant_env, path, format, -1, true, do_proj, p);
    }
    if (parser.IsArgSet("curingout") && input.fwf_ret_Curing)
    {
        std::string path = outdir + parser.GetValue("curingout", 0);
        FF::coutI << "Writing Grass Curing map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_Curing, path, format, -1, true, do_proj, p);
    }
    if (parser.IsArgSet("gfdiout") && input.fwf_ret_GFDI_met_env)
    {
        std::string path = outdir + parser.GetValue("gfdiout", 0);
        FF::coutI << "Writing Pure Meteorological Grassland FDI envelope map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_GFDI_met_env, path, format, -1, true, do_proj, p);
    }
    if (parser.IsArgSet("spreadout") && input.fwf_ret_S_env)
    {
        std::string path = outdir + parser.GetValue("spreadout", 0);
        FF::coutI << "Writing Local Spread Potential (S_env) map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_S_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("regimeout") && input.fwf_ret_Regime_env)
    {
        std::string path = outdir + parser.GetValue("regimeout", 0);
        FF::coutI << "Writing Dominant Hazard Regime map (0=Heat, 1=Wind) to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_Regime_env, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("rhout") && input.fwf_ret_RH_ext)
    {
        std::string path = outdir + parser.GetValue("rhout", 0);
        FF::coutI << "Writing Coincident Extreme RH map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_RH_ext, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("deltaout") || parser.IsArgSet("benefitout")) && input.fwf_ret_Delta_J)
    {
        std::string flag = parser.IsArgSet("deltaout") ? "deltaout" : "benefitout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing Adaptation Benefit (Delta J) map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_Delta_J, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("fuelout") && input.FUEL)
    {
        std::string path = outdir + parser.GetValue("fuelout", 0);
        FF::coutI << "Writing Fuel Flammability F(x) map to: " << path << std::endl;
        writeRasterProjected(*input.FUEL, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("smout") && input.fwf_ret_SM)
    {
        std::string path = outdir + parser.GetValue("smout", 0);
        FF::coutI << "Writing Soil Moisture map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_SM, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("dfout") && input.fwf_ret_DF)
    {
        std::string path = outdir + parser.GetValue("dfout", 0);
        FF::coutI << "Writing Realized McArthur Drought Factor (DF) map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_DF, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("smdampout") && input.fwf_ret_SM_Damp)
    {
        std::string path = outdir + parser.GetValue("smdampout", 0);
        FF::coutI << "Writing Soil Moisture Spread Damping Factor map to: " << path << std::endl;
        writeRasterProjected(*input.fwf_ret_SM_Damp, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("dout") && input.DEM)
    {
        std::string path = outdir + parser.GetValue("dout", 0);
        FF::coutI << "Writing DEM map to: " << path << std::endl;
        writeRasterProjected(*input.DEM, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("tempout") && input.TEMP_EXT)
    {
        std::string path = outdir + parser.GetValue("tempout", 0);
        FF::coutI << "Writing Extreme Temperature map to: " << path << std::endl;
        writeRasterProjected(*input.TEMP_EXT, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("windout") && !input.WIND_EXT.empty() && input.WIND_EXT[0])
    {
        std::string path = outdir + parser.GetValue("windout", 0);
        FF::coutI << "Writing Wind Speed map to: " << path << std::endl;
        writeRasterProjected(*input.WIND_EXT[0], path, format, -1, true, do_proj, p);
    }

    // Directional sectors output if requested (-dirout or -allsectors)
    if (input.output_all_sectors && !input.fwf_sectors.empty())
    {
        FF::coutI << "Writing 12 directional sector rasters..." << std::endl;
        std::string baseName = "fwf";
        if (parser.IsArgSet("jout")) baseName = parser.GetValue("jout", 0);
        else if (parser.IsArgSet("riskout")) baseName = parser.GetValue("riskout", 0);
        else if (parser.IsArgSet("hybout")) baseName = parser.GetValue("hybout", 0);

        for (const auto& sec : input.fwf_sectors)
        {
            if (sec.ConnectedRisk_J)
            {
                char buf[64];
                snprintf(buf, sizeof(buf), "_dir_%03d_risk.tif", static_cast<int>(sec.azimuth_deg));
                std::string path = outdir + insert_fwf_suffix(baseName, buf);
                writeRasterProjected(*sec.ConnectedRisk_J, path, format, -1, true, do_proj, p);
            }
            if (sec.H_hyb_max)
            {
                char buf[64];
                snprintf(buf, sizeof(buf), "_dir_%03d_hyb.tif", static_cast<int>(sec.azimuth_deg));
                std::string path = outdir + insert_fwf_suffix(baseName, buf);
                writeRasterProjected(*sec.H_hyb_max, path, format, -1, true, do_proj, p);
            }
        }
    }

    FF::coutI << "FastWildfire outputs written successfully." << std::endl;
    return 0;
}

#endif // FWFOUTPUT_H
