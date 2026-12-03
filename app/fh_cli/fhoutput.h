//
// Created for FastHeat CLI
//

#ifndef FHOUTPUT_H
#define FHOUTPUT_H

#include <string>

#include "../common/defines.h"
#include "../ffoutput.h"
#include "../io/ffio.h"
#include "cl/clargparser.h"
#include "fhmodelinput.h"
#include "map/map.h"

// Helper to insert a suffix before the file extension
inline std::string insert_fh_suffix(const std::string& filepath, const std::string& suffix)
{
    size_t dot_pos = filepath.find_last_of(".");
    if (dot_pos == std::string::npos || dot_pos == 0)
    {
        return filepath + suffix;
    }
    return filepath.substr(0, dot_pos) + suffix + filepath.substr(dot_pos);
}

inline int FHOutputResults(ArgParser &parser, FHInputs &input)
{
    FF::coutI << "Writing FastHeat Output files..." << std::endl;

    std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if (parser.IsArgSet("pseudomercator"))
    {
        do_proj = true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    std::string outdir = input.ff_input_out_dir;

    if (parser.IsArgSet("utciout") && input.fh_ret_UTCI)
    {
        std::string path = outdir + parser.GetValue("utciout", 0);
        FF::coutI << "Writing peak UTCI map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_UTCI, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("wbgtout") && input.fh_ret_WBGT)
    {
        std::string path = outdir + parser.GetValue("wbgtout", 0);
        FF::coutI << "Writing peak WBGT map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_WBGT, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("sunhoursout") && input.fh_ret_SUNHOURS)
    {
        std::string path = outdir + parser.GetValue("sunhoursout", 0);
        FF::coutI << "Writing daily non-shaded sun hours map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_SUNHOURS, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("wbgth38out") && input.fh_ret_WBGT_H38)
    {
        std::string path = outdir + parser.GetValue("wbgth38out", 0);
        FF::coutI << "Writing hours >= 38 C map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_WBGT_H38, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("utcih38out") && (input.fh_ret_UTCI_H38 || input.fh_ret_WBGT_H38))
    {
        std::string path = outdir + parser.GetValue("utcih38out", 0);
        FF::coutI << "Writing UTCI hours >= 38 C map to: " << path << std::endl;
        writeRasterProjected(input.fh_ret_UTCI_H38 ? *input.fh_ret_UTCI_H38 : *input.fh_ret_WBGT_H38, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("wbgthoursout") && input.fh_ret_WBGT_HOURS)
    {
        std::string path = outdir + parser.GetValue("wbgthoursout", 0);
        FF::coutI << "Writing WBGT hours >= " << input.wbgt_threshold << " C map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_WBGT_HOURS, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("svfout") && input.fh_ret_SVF)
    {
        std::string path = outdir + parser.GetValue("svfout", 0);
        FF::coutI << "Writing Sky View Factor (SVF) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_SVF, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("tmrtout") || parser.IsArgSet("tmrtpeakout")) && input.fh_ret_TMRT)
    {
        std::string flag = parser.IsArgSet("tmrtout") ? "tmrtout" : "tmrtpeakout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing peak Mean Radiant Temperature (Tmrt) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_TMRT, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("tmrtdayout") || parser.IsArgSet("tmrtavgout")) && input.fh_ret_TMRT_AVG)
    {
        std::string flag = parser.IsArgSet("tmrtdayout") ? "tmrtdayout" : "tmrtavgout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing daylight average Mean Radiant Temperature (Tmrt_day) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_TMRT_AVG, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("utcidayout") || parser.IsArgSet("utciavgout")) && input.fh_ret_UTCI_AVG)
    {
        std::string flag = parser.IsArgSet("utcidayout") ? "utcidayout" : "utciavgout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing daylight average UTCI (UTCI_day) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_UTCI_AVG, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("petout") && input.fh_ret_PET)
    {
        std::string path = outdir + parser.GetValue("petout", 0);
        FF::coutI << "Writing peak PET map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_PET, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("petdayout") || parser.IsArgSet("petavgout")) && input.fh_ret_PET_AVG)
    {
        std::string flag = parser.IsArgSet("petdayout") ? "petdayout" : "petavgout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing daylight average PET (PET_day) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_PET_AVG, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("uhiout") && input.fh_ret_UHI)
    {
        std::string path = outdir + parser.GetValue("uhiout", 0);
        FF::coutI << "Writing Urban Heat Island (UHI_max) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_UHI, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("taout") && input.fh_ret_TA)
    {
        std::string path = outdir + parser.GetValue("taout", 0);
        FF::coutI << "Writing atmospheric temperature (Ta) map to: " << path << std::endl;
        writeRasterProjected(*input.fh_ret_TA, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("dout") && input.DEM)
    {
        std::string path = outdir + parser.GetValue("dout", 0);
        FF::coutI << "Writing DEM map to: " << path << std::endl;
        writeRasterProjected(*input.DEM, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("chout") && input.CH)
    {
        std::string path = outdir + parser.GetValue("chout", 0);
        FF::coutI << "Writing canopy height map to: " << path << std::endl;
        writeRasterProjected(*input.CH, path, format, -1, true, do_proj, p);

        FF::coutI << "Writing canopy height done " << std::endl;
    }

    if (parser.IsArgSet("albedoout") && input.ALBEDO)
    {
        std::string path = outdir + parser.GetValue("albedoout", 0);
        FF::coutI << "Writing surface albedo map to: " << path << std::endl;
        writeRasterProjected(*input.ALBEDO, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("tout") && input.fh_ret_UTCI)
    {
        std::string base = parser.GetValue("tout", 0);
        writeRasterProjected(*input.fh_ret_UTCI, outdir + insert_fh_suffix(base, "_utci"), format, -1, true, do_proj, p);
        if (input.fh_ret_WBGT)
        {
            writeRasterProjected(*input.fh_ret_WBGT, outdir + insert_fh_suffix(base, "_wbgt"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_PET)
        {
            writeRasterProjected(*input.fh_ret_PET, outdir + insert_fh_suffix(base, "_pet"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_PET_AVG)
        {
            writeRasterProjected(*input.fh_ret_PET_AVG, outdir + insert_fh_suffix(base, "_pet_day"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_UHI)
        {
            writeRasterProjected(*input.fh_ret_UHI, outdir + insert_fh_suffix(base, "_uhi"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_TA)
        {
            writeRasterProjected(*input.fh_ret_TA, outdir + insert_fh_suffix(base, "_ta"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_TMRT)
        {
            writeRasterProjected(*input.fh_ret_TMRT, outdir + insert_fh_suffix(base, "_tmrt"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_TMRT_AVG)
        {
            writeRasterProjected(*input.fh_ret_TMRT_AVG, outdir + insert_fh_suffix(base, "_tmrt_day"), format, -1, true, do_proj, p);
        }
        if (input.fh_ret_UTCI_AVG)
        {
            writeRasterProjected(*input.fh_ret_UTCI_AVG, outdir + insert_fh_suffix(base, "_utci_day"), format, -1, true, do_proj, p);
        }
        if (input.delta_T_map)
        {
            writeRasterProjected(*input.delta_T_map, outdir + insert_fh_suffix(base, "_deltat"), format, -1, true, do_proj, p);
        }
    }

    if (parser.IsArgSet("tempout") && input.TEMP)
    {
        std::string path = outdir + parser.GetValue("tempout", 0);
        FF::coutI << "Writing ambient temperature map to: " << path << std::endl;
        writeRasterProjected(*input.TEMP, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("deltatout") || parser.IsArgSet("climout")) && input.delta_T_map)
    {
        std::string flag = parser.IsArgSet("deltatout") ? "deltatout" : "climout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing climate change delta-T map to: " << path << std::endl;
        writeRasterProjected(*input.delta_T_map, path, format, -1, true, do_proj, p);
    }

    return 0;
}

#endif // FHOUTPUT_H
