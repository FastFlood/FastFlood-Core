// The length of the flames
// Are the flames as long as they should be?
// The simulations of the validation case wildfire/02_flame_length: results/wildfire/README.md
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
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=0; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_5");
    Save(RunTool("FireSpread", "dem=dem_in_5; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=0; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=3; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=6; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
    Save(RunTool("FireSpread", "dem=dem_in_5; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=6; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "05_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=1; wind_speed=10; wind_from=180; temperature=30; humidity=25; live_moisture=100; curing=70"), "06_");
}
