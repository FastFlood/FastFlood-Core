// The same road in other directions
// Does the noise depend on the direction of the road on the map?
// The simulations of the validation case noise/03_all_directions: results/noise/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0"), "01_");
    DataLoad("inputs/sources_2.tif", "sources_in_3");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_3; background=0; bounces=1; ground=0"), "02_");
    DataLoad("inputs/sources_3.tif", "sources_in_4");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_4; background=0; bounces=1; ground=0"), "03_");
    DataLoad("inputs/sources_4.tif", "sources_in_5");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_5; background=0; bounces=1; ground=0"), "04_");
    DataLoad("inputs/sources_5.tif", "sources_in_6");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_6; background=0; bounces=1; ground=0"), "05_");
    DataLoad("inputs/sources_6.tif", "sources_in_7");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_7; background=0; bounces=1; ground=0"), "06_");
}
