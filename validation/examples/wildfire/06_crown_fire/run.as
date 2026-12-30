// Fire from crown to crown
// Does fire run through the tops of the trees as fast as it did in forests in Canada?
// The simulations of the validation case wildfire/06_crown_fire: results/wildfire/README.md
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
    DataLoad("inputs/canopy_base.tif", "canopy_base_in");
    DataLoad("inputs/canopy_density.tif", "canopy_density_in");
    DataLoad("inputs/canopy_height.tif", "canopy_height_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=4.166666666666667; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "01_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=5.555555555555555; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=6.944444444444445; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "03_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=8.333333333333334; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "04_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=9.722222222222221; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "05_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=1; wind_speed=11.11111111111111; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "06_");
    DataLoad("inputs/canopy_base_2.tif", "canopy_base_in_8");
    DataLoad("inputs/canopy_density_2.tif", "canopy_density_in_9");
    DataLoad("inputs/canopy_height_2.tif", "canopy_height_in_10");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_8; canopy_density=canopy_density_in_9; canopy_height=canopy_height_in_10; duration=1; wind_speed=4.166666666666667; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "07_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_8; canopy_density=canopy_density_in_9; canopy_height=canopy_height_in_10; duration=1; wind_speed=5.555555555555555; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "08_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_8; canopy_density=canopy_density_in_9; canopy_height=canopy_height_in_10; duration=1; wind_speed=6.944444444444445; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "09_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_8; canopy_density=canopy_density_in_9; canopy_height=canopy_height_in_10; duration=1; wind_speed=8.333333333333334; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "10_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_8; canopy_density=canopy_density_in_9; canopy_height=canopy_height_in_10; duration=1; wind_speed=9.722222222222221; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "11_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_8; canopy_density=canopy_density_in_9; canopy_height=canopy_height_in_10; duration=1; wind_speed=11.11111111111111; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "12_");
    DataLoad("inputs/canopy_base_3.tif", "canopy_base_in_11");
    DataLoad("inputs/canopy_density_3.tif", "canopy_density_in_12");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_11; canopy_density=canopy_density_in_12; canopy_height=canopy_height_in; duration=1; wind_speed=4.166666666666667; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "13_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_11; canopy_density=canopy_density_in_12; canopy_height=canopy_height_in; duration=1; wind_speed=5.555555555555555; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "14_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_11; canopy_density=canopy_density_in_12; canopy_height=canopy_height_in; duration=1; wind_speed=6.944444444444445; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "15_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_11; canopy_density=canopy_density_in_12; canopy_height=canopy_height_in; duration=1; wind_speed=8.333333333333334; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "16_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_11; canopy_density=canopy_density_in_12; canopy_height=canopy_height_in; duration=1; wind_speed=9.722222222222221; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "17_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in_11; canopy_density=canopy_density_in_12; canopy_height=canopy_height_in; duration=1; wind_speed=11.11111111111111; wind_from=180; temperature=25; humidity=36.92; live_moisture=100; curing=100; crowns=true"), "18_");
}
