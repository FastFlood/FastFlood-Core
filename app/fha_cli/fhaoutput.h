//
// Created for FastHail CLI
//

#ifndef FHAOUTPUT_H
#define FHAOUTPUT_H

#include <string>

#include "../common/defines.h"
#include "../ffoutput.h"
#include "../io/ffio.h"
#include "cl/clargparser.h"
#include "fhamodelinput.h"
#include "map/map.h"

// Helper to insert a suffix before the file extension
inline std::string insert_fha_suffix(const std::string& filepath, const std::string& suffix)
{
    size_t dot_pos = filepath.find_last_of(".");
    if (dot_pos == std::string::npos || dot_pos == 0)
    {
        return filepath + suffix + ".tif";
    }
    return filepath.substr(0, dot_pos) + suffix + filepath.substr(dot_pos);
}

inline int FHAOutputResults(ArgParser &parser, FHAInputs &input)
{
    FF::coutI << "Writing FastHail Output files..." << std::endl;

    std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if (parser.IsArgSet("pseudomercator"))
    {
        do_proj = true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    std::string outdir = input.ff_input_out_dir;

    if ((parser.IsArgSet("sizeout") || parser.IsArgSet("diamout")) && input.fha_ret_SIZE_EFF)
    {
        std::string flag = parser.IsArgSet("sizeout") ? "sizeout" : "diamout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing effective hailstone diameter map [cm] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_SIZE_EFF, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("rawsizeout") && input.fha_ret_SIZE_RAW)
    {
        std::string path = outdir + parser.GetValue("rawsizeout", 0);
        FF::coutI << "Writing raw meteorological GEV hailstone diameter map [cm] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_SIZE_RAW, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("keout") && input.fha_ret_KE)
    {
        std::string path = outdir + parser.GetValue("keout", 0);
        FF::coutI << "Writing protected single-stone kinetic impact energy map [J] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_KE, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("rawkeout") && input.fha_ret_KE_RAW)
    {
        std::string path = outdir + parser.GetValue("rawkeout", 0);
        FF::coutI << "Writing unprotected single-stone kinetic impact energy map [J] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_KE_RAW, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("impactout") || parser.IsArgSet("ieout")) && input.fha_ret_IMPACT_ENERGY)
    {
        std::string flag = parser.IsArgSet("impactout") ? "impactout" : "ieout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing protected cumulative storm impact energy density map [J/m2] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_IMPACT_ENERGY, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("rawimpactout") && input.fha_ret_IMPACT_ENERGY_RAW)
    {
        std::string path = outdir + parser.GetValue("rawimpactout", 0);
        FF::coutI << "Writing unprotected cumulative storm impact energy density map [J/m2] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_IMPACT_ENERGY_RAW, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("vimpactout") || parser.IsArgSet("velout")) && input.fha_ret_V_IMPACT)
    {
        std::string flag = parser.IsArgSet("vimpactout") ? "vimpactout" : "velout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing resultant 3D hailstone impact velocity map [m/s] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_V_IMPACT, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("vtout") && input.fha_ret_V_TERMINAL)
    {
        std::string path = outdir + parser.GetValue("vtout", 0);
        FF::coutI << "Writing vertical terminal fall velocity map [m/s] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_V_TERMINAL, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("windout") && input.fha_ret_WIND_LOCAL)
    {
        std::string path = outdir + parser.GetValue("windout", 0);
        FF::coutI << "Writing local storm wind speed map [m/s] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_WIND_LOCAL, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("protout") && input.fha_ret_PROTECTION)
    {
        std::string path = outdir + parser.GetValue("protout", 0);
        FF::coutI << "Writing combined adaptation and canopy protection factor map [0-1] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_PROTECTION, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("torroout") && input.fha_ret_TORRO)
    {
        std::string path = outdir + parser.GetValue("torroout", 0);
        FF::coutI << "Writing TORRO hailstorm intensity scale map [0-10] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_TORRO, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("damageout") || parser.IsArgSet("vulnout")) && input.fha_ret_DAMAGE)
    {
        std::string flag = parser.IsArgSet("damageout") ? "damageout" : "vulnout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing building/roof hail damage ratio proxy map [0-1] to: " << path << std::endl;
        writeRasterProjected(*input.fha_ret_DAMAGE, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("aepout") && input.AEP)
    {
        std::string path = outdir + parser.GetValue("aepout", 0);
        FF::coutI << "Writing Annual Exceedance Probability (AEP) map to: " << path << std::endl;
        writeRasterProjected(*input.AEP, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("rateout") && input.EVENT_RATE)
    {
        std::string path = outdir + parser.GetValue("rateout", 0);
        FF::coutI << "Writing Mean Annual Event Rate [events/yr] map to: " << path << std::endl;
        writeRasterProjected(*input.EVENT_RATE, path, format, -1, true, do_proj, p);
    }

    if ((parser.IsArgSet("climout") || parser.IsArgSet("relchangeout")) && input.CLIM_RELCHANGE_SIZE)
    {
        std::string flag = parser.IsArgSet("climout") ? "climout" : "relchangeout";
        std::string path = outdir + parser.GetValue(flag, 0);
        FF::coutI << "Writing climate change relative change ratio (hail size) map to: " << path << std::endl;
        writeRasterProjected(*input.CLIM_RELCHANGE_SIZE, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("climoccout") && input.CLIM_RELCHANGE_OCC)
    {
        std::string path = outdir + parser.GetValue("climoccout", 0);
        FF::coutI << "Writing climate change relative change ratio (>=5cm occurrence) map to: " << path << std::endl;
        writeRasterProjected(*input.CLIM_RELCHANGE_OCC, path, format, -1, true, do_proj, p);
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
    }

    if (parser.IsArgSet("bhout") && input.BH)
    {
        std::string path = outdir + parser.GetValue("bhout", 0);
        FF::coutI << "Writing building height map to: " << path << std::endl;
        writeRasterProjected(*input.BH, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("hout") && input.fha_ret_SIZE_EFF)
    {
        std::string base = parser.GetValue("hout", 0);
        writeRasterProjected(*input.fha_ret_SIZE_EFF, outdir + insert_fha_suffix(base, "_size"), format, -1, true, do_proj, p);
        if (input.fha_ret_SIZE_RAW)
        {
            writeRasterProjected(*input.fha_ret_SIZE_RAW, outdir + insert_fha_suffix(base, "_rawsize"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_KE)
        {
            writeRasterProjected(*input.fha_ret_KE, outdir + insert_fha_suffix(base, "_ke"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_KE_RAW)
        {
            writeRasterProjected(*input.fha_ret_KE_RAW, outdir + insert_fha_suffix(base, "_rawke"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_IMPACT_ENERGY)
        {
            writeRasterProjected(*input.fha_ret_IMPACT_ENERGY, outdir + insert_fha_suffix(base, "_impact"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_IMPACT_ENERGY_RAW)
        {
            writeRasterProjected(*input.fha_ret_IMPACT_ENERGY_RAW, outdir + insert_fha_suffix(base, "_rawimpact"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_V_IMPACT)
        {
            writeRasterProjected(*input.fha_ret_V_IMPACT, outdir + insert_fha_suffix(base, "_vimpact"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_V_TERMINAL)
        {
            writeRasterProjected(*input.fha_ret_V_TERMINAL, outdir + insert_fha_suffix(base, "_vt"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_WIND_LOCAL)
        {
            writeRasterProjected(*input.fha_ret_WIND_LOCAL, outdir + insert_fha_suffix(base, "_wind"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_PROTECTION)
        {
            writeRasterProjected(*input.fha_ret_PROTECTION, outdir + insert_fha_suffix(base, "_prot"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_TORRO)
        {
            writeRasterProjected(*input.fha_ret_TORRO, outdir + insert_fha_suffix(base, "_torro"), format, -1, true, do_proj, p);
        }
        if (input.fha_ret_DAMAGE)
        {
            writeRasterProjected(*input.fha_ret_DAMAGE, outdir + insert_fha_suffix(base, "_damage"), format, -1, true, do_proj, p);
        }
        if (input.CLIM_RELCHANGE_SIZE)
        {
            writeRasterProjected(*input.CLIM_RELCHANGE_SIZE, outdir + insert_fha_suffix(base, "_clim"), format, -1, true, do_proj, p);
        }
    }

    return 0;
}

#endif // FHAOUTPUT_H
