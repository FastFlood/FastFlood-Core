// Noise of one machine
// And from a single source, such as a pump or a wind turbine?
// The simulations of the validation case noise/02_single_source: results/noise/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0; points=true"), "");
}
