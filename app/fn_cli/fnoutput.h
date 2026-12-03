//
// Created for FastNoise CLI
// Output files generation (GeoTIFF, Cloud Optimized GeoTIFF)
//

#ifndef FNOUTPUT_H
#define FNOUTPUT_H

#include <string>

#include "../common/defines.h"
#include "../ffoutput.h"
#include "../io/ffio.h"
#include "../io/iogdalshape.h"
#include "cl/clargparser.h"
#include "fnmodelinput.h"
#include "map/map.h"

inline std::string insert_fn_suffix(const std::string& filepath, const std::string& suffix)
{
    size_t dot_pos = filepath.find_last_of(".");
    if (dot_pos == std::string::npos || dot_pos == 0)
    {
        return filepath + suffix;
    }
    return filepath.substr(0, dot_pos) + suffix + filepath.substr(dot_pos);
}

inline int FNOutputResults(ArgParser &parser, FNInputs &input)
{
    FF::coutI << "Writing FastNoise output files..." << std::endl;

    std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if (parser.IsArgSet("pseudomercator"))
    {
        do_proj = true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    std::string outdir = input.ff_input_out_dir;

    if (parser.IsArgSet("dout") && input.DEM)
    {
        std::string path = outdir + parser.GetValue("dout", 0);
        FF::coutI << "Writing DEM to: " << path << std::endl;
        writeRasterProjected(*input.DEM, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("ldenout") && input.fn_ret_LDEN)
    {
        std::string path = outdir + parser.GetValue("ldenout", 0);
        FF::coutI << "Writing Lden noise map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_LDEN, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("ldayout") && input.fn_ret_LDAY)
    {
        std::string path = outdir + parser.GetValue("ldayout", 0);
        FF::coutI << "Writing Lday noise map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_LDAY, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("leveningout") && input.fn_ret_LEVENING)
    {
        std::string path = outdir + parser.GetValue("leveningout", 0);
        FF::coutI << "Writing Levening noise map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_LEVENING, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("lnightout") && input.fn_ret_LNIGHT)
    {
        std::string path = outdir + parser.GetValue("lnightout", 0);
        FF::coutI << "Writing Lnight noise map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_LNIGHT, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("sourcesout") && input.fn_ret_SOURCES)
    {
        std::string path = outdir + parser.GetValue("sourcesout", 0);
        FF::coutI << "Writing noise sources map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_SOURCES, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("kruispuntout") && input.fn_ret_KRUISPUNTEN)
    {
        std::string path = outdir + parser.GetValue("kruispuntout", 0);
        FF::coutI << "Writing kruispunten correction map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_KRUISPUNTEN, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("airportsout") && input.fn_ret_AIRPORTS)
    {
        std::string path = outdir + parser.GetValue("airportsout", 0);
        FF::coutI << "Writing airport noise sources map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_AIRPORTS, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("industryout") && input.fn_ret_INDUSTRY)
    {
        std::string path = outdir + parser.GetValue("industryout", 0);
        FF::coutI << "Writing industrial noise sources map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_INDUSTRY, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("barriersout") && input.fn_ret_BARRIERS)
    {
        std::string path = outdir + parser.GetValue("barriersout", 0);
        FF::coutI << "Writing noise barriers map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_BARRIERS, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("reflout") && input.fn_ret_REFLECTIONS)
    {
        std::string path = outdir + parser.GetValue("reflout", 0);
        FF::coutI << "Writing facade reflections map to: " << path << std::endl;
        writeRasterProjected(*input.fn_ret_REFLECTIONS, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("roadspeedout") && input.ROAD_SPEED)
    {
        std::string path = outdir + parser.GetValue("roadspeedout", 0);
        FF::coutI << "Writing road speed limits map to: " << path << std::endl;
        writeRasterProjected(*input.ROAD_SPEED, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("chout") && input.CH)
    {
        std::string path = outdir + parser.GetValue("chout", 0);
        FF::coutI << "Writing canopy height map to: " << path << std::endl;
        writeRasterProjected(*input.CH, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("groundabsout") && input.GROUND_ABS)
    {
        std::string path = outdir + parser.GetValue("groundabsout", 0);
        FF::coutI << "Writing ground absorption map to: " << path << std::endl;
        writeRasterProjected(*input.GROUND_ABS, path, format, -1, true, do_proj, p);
    }

    if (parser.IsArgSet("streetout") && input.fn_ret_STREETS)
    {
        std::string path = outdir + parser.GetValue("streetout", 0);
        FF::coutI << "Writing classified road network vector to: " << path << std::endl;
        SaveVector(input.fn_ret_STREETS.get(), path);
    }

    if (parser.IsArgSet("nout"))
    {
        std::string base = outdir + parser.GetValue("nout", 0);
        if (input.fn_ret_LDEN)
        {
            std::string path = insert_fn_suffix(base, "_lden");
            FF::coutI << "Writing Lden to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_LDEN, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_LDAY)
        {
            std::string path = insert_fn_suffix(base, "_lday");
            FF::coutI << "Writing Lday to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_LDAY, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_LEVENING)
        {
            std::string path = insert_fn_suffix(base, "_levening");
            FF::coutI << "Writing Levening to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_LEVENING, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_LNIGHT)
        {
            std::string path = insert_fn_suffix(base, "_lnight");
            FF::coutI << "Writing Lnight to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_LNIGHT, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_KRUISPUNTEN)
        {
            std::string path = insert_fn_suffix(base, "_kruispunten");
            FF::coutI << "Writing kruispunten to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_KRUISPUNTEN, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_SOURCES)
        {
            std::string path = insert_fn_suffix(base, "_sources");
            FF::coutI << "Writing sources to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_SOURCES, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_AIRPORTS)
        {
            std::string path = insert_fn_suffix(base, "_airports");
            FF::coutI << "Writing airports to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_AIRPORTS, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_INDUSTRY)
        {
            std::string path = insert_fn_suffix(base, "_industry");
            FF::coutI << "Writing industry to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_INDUSTRY, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_BARRIERS)
        {
            std::string path = insert_fn_suffix(base, "_barriers");
            FF::coutI << "Writing barriers to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_BARRIERS, path, format, -1, true, do_proj, p);
        }
        if (input.fn_ret_REFLECTIONS)
        {
            std::string path = insert_fn_suffix(base, "_reflections");
            FF::coutI << "Writing reflections to: " << path << std::endl;
            writeRasterProjected(*input.fn_ret_REFLECTIONS, path, format, -1, true, do_proj, p);
        }
    }

    FF::coutI << "FastNoise outputs written successfully." << std::endl;
    return 0;
}

#endif // FNOUTPUT_H
