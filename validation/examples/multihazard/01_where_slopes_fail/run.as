// Where the slopes failed
// Do the slopes that failed in the hurricane come out as the weak ones?
// The simulations of the validation case multihazard/01_where_slopes_fail: results/multihazard/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("../../../../data/examples/data/dem_lidar.tif", "dem_in");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.2; saturation=1; max_safety=100; friction=35; cohesion=3; density=1700"), "");
}
