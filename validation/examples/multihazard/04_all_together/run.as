// The storm as a whole
// Which land was hit by anything at all: a scar, debris or a flood?
// The simulations of the validation case multihazard/04_all_together: results/multihazard/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("../../../../data/examples/data/dem_lidar.tif", "dem_in");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.2; saturation=1; max_safety=100; friction=35; cohesion=3; density=1700"), "01_");
    DataLoad("../../../../data/examples/data/island_dem.tif", "dem_in_2");
    DataLoad("inputs/solids.tif", "solids_in");
    DataLoad("inputs/fluids.tif", "fluids_in");
    Save(RunTool("FlowDebrisFast", "dem=dem_in_2; solids=solids_in; fluids=fluids_in"), "02_");
    DataLoad("inputs/solids_2.tif", "solids_in_5");
    DataLoad("inputs/fluids_2.tif", "fluids_in_6");
    Save(RunTool("FlowDebrisFast", "dem=dem_in_2; solids=solids_in_5; fluids=fluids_in_6"), "03_");
}
