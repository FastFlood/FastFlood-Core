// Tubbs fire, California 2017
// How far had the fire that reached Santa Rosa come after five and a half hours?
// The simulations of the validation case wildfire/07_tubbs_2017: results/wildfire/README.md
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
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=5.5; weather=table; weather_table=0,17.06,35.3,25,29.2; 0.5,18.19,37.5,25,27.6; 1,18.28,40.1,25,26.7; 1.5,18.52,40.8,25,26.3; 2,18.06,40.4,25,26.0; 2.5,18.44,38.6,25,26.1; 3,18.74,37.6,25,27.4; 3.5,17.69,36.8,25,27.6; 4,17.03,35.8,25,27.1; 4.5,16.48,38.3,25,27.0; 5,16.46,38.1,25,26.9; 5.5,16.48,38.7,25,26.5; 6,16.74,41.7,25,26.1; 6.5,16.63,39.7,25,26.4; live_moisture=70; curing=100"), "01_");
    DataLoad("inputs/canopy_base.tif", "canopy_base_in");
    DataLoad("inputs/canopy_density.tif", "canopy_density_in");
    DataLoad("inputs/canopy_height.tif", "canopy_height_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=5.5; weather=table; weather_table=0,17.06,35.3,25,29.2; 0.5,18.19,37.5,25,27.6; 1,18.28,40.1,25,26.7; 1.5,18.52,40.8,25,26.3; 2,18.06,40.4,25,26.0; 2.5,18.44,38.6,25,26.1; 3,18.74,37.6,25,27.4; 3.5,17.69,36.8,25,27.6; 4,17.03,35.8,25,27.1; 4.5,16.48,38.3,25,27.0; 5,16.46,38.1,25,26.9; 5.5,16.48,38.7,25,26.5; 6,16.74,41.7,25,26.1; 6.5,16.63,39.7,25,26.4; live_moisture=70; curing=100; crowns=true; embers=30"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=5.5; weather=table; weather_table=0,17.06,35.3,25,29.2; 0.5,18.19,37.5,25,27.6; 1,18.28,40.1,25,26.7; 1.5,18.52,40.8,25,26.3; 2,18.06,40.4,25,26.0; 2.5,18.44,38.6,25,26.1; 3,18.74,37.6,25,27.4; 3.5,17.69,36.8,25,27.6; 4,17.03,35.8,25,27.1; 4.5,16.48,38.3,25,27.0; 5,16.46,38.1,25,26.9; 5.5,16.48,38.7,25,26.5; 6,16.74,41.7,25,26.1; 6.5,16.63,39.7,25,26.4; live_moisture=70; curing=100; crowns=true; embers=30; fastwind=true"), "03_");
}
