#ifndef SCRIPTFILENAMES_H
#define SCRIPTFILENAMES_H

/*
 * File names as values in scripts (the preprocessor of scripts turns them into these functions):
 *     slope.tif = Slope(dem.tif);        ->  SaveThisMap("slope.tif") = Slope(LoadMap("dem.tif"));
 *     roads2.gpkg = Buffer(roads.shp,5);  ->  SaveThisVector("roads2.gpkg") = Buffer(LoadVector("roads.shp"),5);
 * A file that is assigned to is written when the value is assigned. Relative names are in the working folder.
 */

#include <string>
#include <filesystem>
#include <stdexcept>
#include "../scriptengine.h"
#include "../workingdirectory.h"
#include "scriptmap.h"
#include "../../io/iogdal.h"
#include "../../util/platform/pathutils.h"
#include "fhscriptcall.h"

inline std::string AS_FileNamePath(const std::string & name)
{
    if(PathUtils::isRelativePath(name))
    {
        return GetWorkingDir() + name;
    }
    return name;
}

inline GeoMapf * AS_SaveThisMap(const std::string & name)
{
    std::string path = AS_FileNamePath(name);
    AS_Map * m = new AS_Map();
    m->AS_FileName = path;
    m->AS_writeonassign = true;
    m->AS_BandFilePath = path;
    m->AS_writefunc = [](GeoMapf * map, std::string p)
    {
        std::error_code ec;
        std::filesystem::path parent = std::filesystem::path(p).parent_path();
        if(!parent.empty() && !std::filesystem::exists(parent,ec))
        {
            throw std::runtime_error("The folder to save the map in does not exist: " + parent.string());
        }
        if(map == nullptr || map->nrRows() < 1 || map->nrCols() < 1)
        {
            throw std::runtime_error("There is no map to save to " + p);
        }
        int rc = writeRaster(*map,p);
        if(rc != 0 && !std::filesystem::exists(p))
        {
            throw std::runtime_error("The map could not be saved to " + p);
        }
    };
    return m;
}

inline void RegisterScriptFileNames(ScriptEngine * engine)
{
    int r = engine->RegisterGlobalFunction("Map@ SaveThisMap(const string &in file)",FH_SCRIPT_FUNCTION(AS_SaveThisMap)); assert(r >= 0);
    (void)r;
}

#endif // SCRIPTFILENAMES_H
