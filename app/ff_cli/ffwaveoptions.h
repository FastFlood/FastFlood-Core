#ifndef FFWAVEOPTIONS_H
#define FFWAVEOPTIONS_H

/*
 * FastWave: FastFlood for floods from the sea. The same program and options (fastflood), of which the tools of FastWave
 * offer those of the coast: the level of the sea (tide, storm surge, sea level rise: -ocean, -d_ocean, -climate), the waves
 * raised by the wind with their decay over the land (-wave, -d_wave and its settings), the elevation and the land, and
 * the outputs. The live wave model of FastHazard is a model of its own (fhmultiphase).
 */

#include "../ffoptions.h"

#include <algorithm>
#include <string>
#include <vector>

inline const std::vector<std::string> & FFWaveOptionNames()
{
    static const std::vector<std::string> names = {
        "version","verbose","help","helpfull","key","use_key_cache","token","cores","customurl",
        "autohazard","sim","prepareonly","dynamic","dur",
        // the sea and the waves
        "ocean","d_ocean","climate","wave","d_wave","wavewind","wavedir","wavefetch","wavedepth","bathyurl",
        // the elevation and the land
        "dem","d_dem","autodem","burncoast","nobathest","man","d_lu","nolu","inf","noinf","barriers","adaptations",
        // the outputs
        "whout","vout","vxout","vyout","atout","durout","dout","manout","luout","cog","pseudomercator"};
    return names;
}

inline void AddCLWaveOptions(ArgParser & g_parser)
{
    ArgParser all;
    AddCLOptions(all);
    const std::vector<std::string> & keep = FFWaveOptionNames();
    for(int i = 0; i < all.GetOptionCount(); i++)
    {
        ArgParser::OptionInfo o = all.GetOptionInfo(i);
        if(std::find(keep.begin(),keep.end(),o.name) == keep.end()) continue;
        if(o.name == "autohazard")
        {
            o.description = "Automatic setup of the coast of an area, with all best practices applied: the sea level of the return period (tide, storm surge) and the elevation and land; other options replace that part of the setup";
            if(o.subdescriptions.size() > 4) o.subdescriptions[4] = "Scenario (coastal, with flashflood, fluvialflood or climate in a contiguous string, as coastal+flashflood)";
        }
        g_parser.AddOption(o.name,o.description,o.length,o.types,o.subdescriptions,o.required,o.additive,o.default_values);
    }
}

#endif // FFWAVEOPTIONS_H
