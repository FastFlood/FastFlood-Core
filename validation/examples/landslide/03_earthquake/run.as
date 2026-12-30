// Slopes that slide in an earthquake
// How far does a slope move when the ground shakes?
// The simulations of the validation case landslide/03_earthquake: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/safety.tif", "safety_in");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.2"), "01_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.3"), "02_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.4"), "03_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.6"), "04_");
    Save(RunTool("NewmarkDisplacement", "dem=dem_in; safety=safety_in; pga=0.8"), "05_");
}
