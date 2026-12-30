// Thomas fire, California 2017
// And a fire in dry shrubs and steep hills, at its first night?
// The simulations of the validation case wildfire/08_thomas_2017: results/wildfire/README.md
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
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; duration=6.6; weather=table; weather_table=0,9.71,52.7,25,18.7; 1,10.61,56.9,25,17.1; 2,13.25,56.2,25,16.7; 3,14.44,51.4,25,16.1; 4,15.38,57.7,25,26.1; 5,17.21,47.6,25,91.6; 6,16.18,54.9,25,65.0; 7,16.02,47.2,25,40.0; live_moisture=70; curing=100"), "01_");
    DataLoad("inputs/canopy_base.tif", "canopy_base_in");
    DataLoad("inputs/canopy_density.tif", "canopy_density_in");
    DataLoad("inputs/canopy_height.tif", "canopy_height_in");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=6.6; weather=table; weather_table=0,9.71,52.7,25,18.7; 1,10.61,56.9,25,17.1; 2,13.25,56.2,25,16.7; 3,14.44,51.4,25,16.1; 4,15.38,57.7,25,26.1; 5,17.21,47.6,25,91.6; 6,16.18,54.9,25,65.0; 7,16.02,47.2,25,40.0; live_moisture=70; curing=100; crowns=true; embers=30"), "02_");
    Save(RunTool("FireSpread", "dem=dem_in; landcover=landcover_in; fuel_models=fuel_models_in; ignition_map=ignition_map_in; canopy_base=canopy_base_in; canopy_density=canopy_density_in; canopy_height=canopy_height_in; duration=6.6; weather=table; weather_table=0,9.71,52.7,25,18.7; 1,10.61,56.9,25,17.1; 2,13.25,56.2,25,16.7; 3,14.44,51.4,25,16.1; 4,15.38,57.7,25,26.1; 5,17.21,47.6,25,91.6; 6,16.18,54.9,25,65.0; 7,16.02,47.2,25,40.0; live_moisture=70; curing=100; crowns=true; embers=30; fastwind=true"), "03_");
}
