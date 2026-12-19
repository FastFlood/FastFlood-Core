#ifndef HAZARDMODELS_H
#define HAZARDMODELS_H

//the hazard models of FastHazard as command line programs, their tools are generated from their options (see clitools.h)
//a new model only needs a line in AddHazardModelPrograms with its options function

#include "../../common/registry/clitools.h"
#include "../../model/inputprepare/floodsetup.h"
#include "../../util/cl/clargparser.h"
#include "../ffoptions.h"
#include "../fs_cli/fsoptions.h"
#include "../fw_cli/fwoptions.h"
#include "../fh_cli/fhoptions.h"
#include "../fha_cli/fhaoptions.h"
#include "../fd_cli/fdoptions.h"
#include "../ff_cli/ffwaveoptions.h"
#include "../ft_cli/ftoptions.h"
#include "../fn_cli/fnoptions.h"
#include "../fr_cli/froptions.h"
#include "../fwf_cli/fwfoptions.h"

inline void AddHazardModelPrograms()
{
    std::vector<CommandLineProgram> & p = GetCommandLinePrograms();
    if(!p.empty())
    {
        return;
    }
    auto add = [&p](std::string id, std::string exe, std::string name, std::string category, std::string description,
                    std::vector<std::string> keywords, std::function<void(ArgParser &)> options, std::vector<std::string> outputs)
    {
        CommandLineProgram prog;
        prog.id = id;
        prog.executable = exe;
        prog.name = name;
        prog.category = category;
        prog.description = description;
        prog.keywords = keywords;
        prog.options = options;
        prog.main_outputs = outputs;
        p.push_back(prog);
    };

    add("flood","fastflood","FastFlood","Hazard models/Flood","Flash floods, river floods, dam breaks and coastal floods: water height, velocity and discharge.",
        {"flood","water","inundation","rain","river","flash"},AddCLOptions,{"whout","vout","vxout","vyout","qout","bcondout","channelout","culvertsout","hydrograph"});
    p.back().input_outputs = {"dout","manout","luout","ksatout","culvertsout"};
    p.back().prepare_option = "prepareonly";
    p.back().setup_params = FloodSetupParams(false);
    p.back().setup_args = FloodSetupArgs;
    add("slide","fastslide","FastSlide","Hazard models/Landslide","Shallow landslides and debris flows: slope stability, runout height and velocity, deposition.",
        {"landslide","slope","debris","runout","stability"},AddCLSlideOptions,{"fosout","hmaxout","depout"});
    add("wind","fastwind","FastWind","Hazard models/Wind","Extreme wind speeds over terrain and buildings, for return periods and directions.",
        {"wind","storm","gust","speed"},AddCLWindOptions,{"vtotout","gout","vxyzout"});
    p.back().input_outputs = {"dout"};
    add("heat","fastheat","FastHeat","Hazard models/Heat","Heat stress: air temperature, UTCI, WBGT, radiation and the urban heat island.",
        {"heat","temperature","utci","wbgt","urban"},AddCLHeatOptions,{"utciout","tout","wbgtout"});
    add("hail","fasthail","FastHail","Hazard models/Hail","Hail size, kinetic energy, impact and damage.",
        {"hail","storm","impact","damage"},AddCLHailOptions,{"sizeout","impactout","damageout"});
    add("drought","fastdrought","FastDrought","Hazard models/Drought","Meteorological and agricultural drought: SPEI, deficit, severity and duration.",
        {"drought","spei","deficit","soil moisture"},AddCLDroughtOptions,{"speiout","sevout","durout"});
    // FastWave: the flood model for the sea (the program fastflood with the options of the coast)
    add("coast","fastflood","FastWave","Hazard models/Coastal","Coastal floods from the tide, storm surge, sea level rise and waves raised by the wind: the waves of the storm "
        "from its wind, fetch and the depth of the sea (global bathymetry), their breaking and decay over the land, set automatically or by hand.",
        {"coast","coastal","surge","sea level","wave","waves","wind","fetch","bathymetry","fastwave"},AddCLWaveOptions,{"whout","vout"});
    p.back().input_outputs = {"dout","manout","luout"};
    p.back().prepare_option = "prepareonly";
    p.back().processes = {"coastal","coastal+flashflood","coastal+fluvialflood","coastal+climate"};
    p.back().switches = {{"d_wave","Waves raised by the wind",true}};
    add("tsunami","fasttsunami","FastTsunami","Hazard models/Tsunami","Tsunamis from earthquakes, landslides and impacts: wave height, inundation, flow speed and arrival time, with global bathymetry and return periods.",
        {"tsunami","earthquake","wave","inundation","run-up","subduction","bathymetry"},AddCLTsunamiOptions,{"waveout","inunout","vmaxout","arrivalout"});
    p.back().input_outputs = {"dout","oceandout"};
    add("noise","fastnoise","FastNoise","Hazard models/Noise","Noise pollution from roads, railways, industry and aircraft (Lden, Lnight).",
        {"noise","sound","lden","lnight","traffic"},AddCLNoiseOptions,{"ldenout","lnightout"});
    add("risk","fastrisk","FastRisk","Hazard models/Risk","Exposure, vulnerability and risk of buildings and population.",
        {"risk","exposure","population","buildings","damage"},AddCLRiskOptions,{"rout","aout"});
    add("wildfire","fastwildfire","FastWildfire","Hazard models/Wildfire","Wildfire danger, spread and exposure.",
        {"wildfire","fire","burn","fwi","spread"},AddCLWildfireOptions,{"ffwiout","riskout","spreadout"});
}

inline void RegisterHazardModelTools()
{
    AddHazardModelPrograms();
    RegisterCommandLineTools();
}

#endif // HAZARDMODELS_H
