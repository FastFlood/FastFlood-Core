// Days that made history
// Does the danger index stand out on the days of the great fires in Australia?
// The simulations of the validation case wildfire/05_danger_days: results/wildfire/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/temperature_map.tif", "temperature_map_in");
    DataLoad("inputs/humidity_map.tif", "humidity_map_in");
    DataLoad("inputs/wind_map.tif", "wind_map_in");
    DataLoad("inputs/drought_factor_map.tif", "drought_factor_map_in");
    Save(RunTool("FireRiskIndex", "temperature_map=temperature_map_in; humidity_map=humidity_map_in; wind_map=wind_map_in; drought_factor_map=drought_factor_map_in"), "");
}
