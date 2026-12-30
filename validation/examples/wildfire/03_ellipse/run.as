// The shape of a fire in the wind
// Does a fire from one point grow into the right ellipse?
// The simulations of the validation case wildfire/03_ellipse: results/wildfire/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/landcover.tif", "landcover_in");
    DataLoad("inputs/fuel_models.tif", "fuel_models_in");
    DataLoad("inputs/ignition_map.tif", "ignition_map_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=0; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=3; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=6; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=40; wind_speed=10; wind_from=270; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
}
