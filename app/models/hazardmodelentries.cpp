#include "hazardmodelentries.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

const std::vector<HazardModelEntry> & HazardModelEntries()
{
    static const std::vector<HazardModelEntry> entries = {
        {"fastflood", FastFloodMain},
        {"fastslide", FastSlideMain},
        {"fastwind", FastWindMain},
        {"fastheat", FastHeatMain},
        {"fasthail", FastHailMain},
        {"fastdrought", FastDroughtMain},
        {"fastcoast", FastCoastMain},
        {"fasttsunami", FastTsunamiMain},
        {"fasterosion", FastErosionMain},
        {"fastnoise", FastNoiseMain},
        {"fastrisk", FastRiskMain},
        {"fastwildfire", FastWildfireMain},
    };
    return entries;
}

HazardModelFunction FindHazardModel(const std::string & program)
{
    // the name without its folder and extension, in lower case (fastflood.exe, FastFlood)
    std::string name = std::filesystem::path(program).stem().string();
    std::transform(name.begin(),name.end(),name.begin(),[](unsigned char c){ return (char)(std::tolower(c)); });
    for(const HazardModelEntry & e : HazardModelEntries())
    {
        if(e.program == name)
        {
            return e.run;
        }
    }
    return nullptr;
}

int RunHazardModel(const std::string & program, const std::vector<std::string> & args)
{
    HazardModelFunction run = FindHazardModel(program);
    if(run == nullptr)
    {
        return -1;
    }
    std::vector<const char *> argv;
    argv.reserve(args.size() + 2);
    argv.push_back(program.c_str());
    for(const std::string & a : args)
    {
        argv.push_back(a.c_str());
    }
    argv.push_back(nullptr);
    return run((int)(args.size() + 1),argv.data());
}
