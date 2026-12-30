// Large landslides go further
// Does the debris reach as far as real landslides of the same size?
// The simulations of the validation case landslide/07_reach_and_size: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/solids.tif", "solids_in");
    DataLoad("inputs/fluids.tif", "fluids_in");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in; fluids=fluids_in"), "01_");
    DataLoad("inputs/solids_2.tif", "solids_in_4");
    DataLoad("inputs/fluids_2.tif", "fluids_in_5");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_4; fluids=fluids_in_5"), "02_");
    DataLoad("inputs/solids_3.tif", "solids_in_6");
    DataLoad("inputs/fluids_3.tif", "fluids_in_7");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_6; fluids=fluids_in_7"), "03_");
    DataLoad("inputs/solids_4.tif", "solids_in_8");
    DataLoad("inputs/fluids_4.tif", "fluids_in_9");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_8; fluids=fluids_in_9"), "04_");
    DataLoad("inputs/solids_5.tif", "solids_in_10");
    DataLoad("inputs/fluids_5.tif", "fluids_in_11");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_10; fluids=fluids_in_11"), "05_");
    DataLoad("inputs/solids_6.tif", "solids_in_12");
    DataLoad("inputs/fluids_6.tif", "fluids_in_13");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_12; fluids=fluids_in_13"), "06_");
    DataLoad("inputs/solids_7.tif", "solids_in_14");
    DataLoad("inputs/fluids_7.tif", "fluids_in_15");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_14; fluids=fluids_in_15"), "07_");
    DataLoad("inputs/solids_8.tif", "solids_in_16");
    DataLoad("inputs/fluids_8.tif", "fluids_in_17");
    Save(RunTool("FlowDebrisFast", "dem=dem_in; solids=solids_in_16; fluids=fluids_in_17"), "08_");
}
