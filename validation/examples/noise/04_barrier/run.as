// Behind a noise barrier
// How much quieter is it behind a wall along the road?
// The simulations of the validation case noise/04_barrier: results/noise/README.md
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
    DataLoad("inputs/barriers.tif", "barriers_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in; background=0; bounces=1; ground=0"), "02_");
    DataLoad("inputs/barriers_2.tif", "barriers_in_4");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_4; background=0; bounces=1; ground=0"), "03_");
    DataLoad("inputs/barriers_3.tif", "barriers_in_5");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_5; background=0; bounces=1; ground=0"), "04_");
    DataLoad("inputs/barriers_4.tif", "barriers_in_6");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_6; background=0; bounces=1; ground=0"), "05_");
    DataLoad("inputs/barriers_5.tif", "barriers_in_7");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_7; background=0; bounces=1; ground=0"), "06_");
    DataLoad("inputs/barriers_6.tif", "barriers_in_8");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_8; background=0; bounces=1; ground=0"), "07_");
    DataLoad("inputs/barriers_7.tif", "barriers_in_9");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_9; background=0; bounces=1; ground=0"), "08_");
    DataLoad("inputs/barriers_8.tif", "barriers_in_10");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_10; background=0; bounces=1; ground=0"), "09_");
    DataLoad("inputs/barriers_9.tif", "barriers_in_11");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_11; background=0; bounces=1; ground=0"), "10_");
}
