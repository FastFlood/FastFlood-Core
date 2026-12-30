// The same wind from other directions
// Does a fire run as fast in every direction?
// The simulations of the validation case wildfire/04_wind_directions: results/wildfire/README.md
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
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=180.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "01_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=187.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=195.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=202.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "04_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=210.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "05_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=217.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "06_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=225.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "07_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=232.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "08_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=240.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "09_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=247.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "10_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=255.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "11_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=262.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "12_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=3; wind_from=270.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "13_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=180.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "14_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=187.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "15_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=195.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "16_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=202.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "17_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=210.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "18_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=217.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "19_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=225.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "20_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=232.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "21_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=240.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "22_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=247.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "23_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=255.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "24_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=262.5; temperature=30; humidity=25; live_moisture=100; curing=70"), "25_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=2; wind_speed=8; wind_from=270.0; temperature=30; humidity=25; live_moisture=100; curing=70"), "26_");
}
