// Rain that makes a slope unstable
// Does the soil get wetter down the slope as it should, and weaker?
// The simulations of the validation case landslide/02_rain_and_slope: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("ShallowLandslide", "dem=dem_in; recharge=50.0; transmissivity=65; cohesion=2; friction=33; depth=1.0; density=1900"), "");
}
