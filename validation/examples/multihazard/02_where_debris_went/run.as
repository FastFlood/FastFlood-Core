// Where the debris went
// From the scars that were mapped, does the debris flow to the right places?
// The simulations of the validation case multihazard/02_where_debris_went: results/multihazard/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("../../../../data/examples/data/island_dem.tif", "dem_in");
    DataLoad("inputs/solids.tif", "solids_in");
    DataLoad("inputs/fluids.tif", "fluids_in");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in; fluids=fluids_in"), "");
}
