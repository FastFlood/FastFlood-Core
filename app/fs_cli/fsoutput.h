#ifndef FSOUTPUT_H
#define FSOUTPUT_H

#include "cl/clargparser.h"
#include "fsmodelinput.h"
#include "map/map.h"
#include "../io/ffio.h"
#include "../ffoutput.h"

inline int FSOutputResults(ArgParser &parser, FSInputs & input)
{
    FF_INFO("Write FastSlide Output files");

    std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
    bool do_proj = false;
    GeoProjection p = GeoProjection::GetGeneric();
    if(parser.IsArgSet("pseudomercator"))
    {
        do_proj = true;
        p = GeoProjection::GetFromEPSG(3857);
    }

    std::string outdir = input.ff_input_out_dir;

    if(parser.IsArgSet("fosout") && input.fs_ret_FOS)
        writeRasterProjected(*input.fs_ret_FOS, outdir + parser.GetValue("fosout", 0), format, -1, true, do_proj, p);
        
    if(parser.IsArgSet("fdout") && input.fs_ret_FAILURE)
        writeRasterProjected(*input.fs_ret_FAILURE, outdir + parser.GetValue("fdout", 0), format, -1, true, do_proj, p);
        
    if(parser.IsArgSet("hmaxout") && input.fs_ret_HMAX)
        writeRasterProjected(*input.fs_ret_HMAX, outdir + parser.GetValue("hmaxout", 0), format, -1, true, do_proj, p);
        
    if(parser.IsArgSet("vmaxout") && input.fs_ret_VMAX)
        writeRasterProjected(*input.fs_ret_VMAX, outdir + parser.GetValue("vmaxout", 0), format, -1, true, do_proj, p);
        
    if(parser.IsArgSet("depout") && input.fs_ret_DEP)
        writeRasterProjected(*input.fs_ret_DEP, outdir + parser.GetValue("depout", 0), format, -1, true, do_proj, p);
        
    if(parser.IsArgSet("erout") && input.fs_ret_EROSION)
        writeRasterProjected(*input.fs_ret_EROSION, outdir + parser.GetValue("erout", 0), format, -1, true, do_proj, p);
        
    if(parser.IsArgSet("sdout") && input.SD)
        writeRasterProjected(*input.SD, outdir + parser.GetValue("sdout", 0), format, -1, true, do_proj, p);

    return 0;
}
#endif // FSOUTPUT_H
