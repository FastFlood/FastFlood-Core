// UTCI, the temperature that a person feels
// Is the heat index computed as it was defined?
// The simulations of the validation case heat/01_utci: results/heat/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/temperature_map.tif", "temperature_map_in");
    DataLoad("inputs/tmrt_map.tif", "tmrt_map_in");
    DataLoad("inputs/humidity_map.tif", "humidity_map_in");
    DataLoad("inputs/wind_map.tif", "wind_map_in");
    Save(RunTool("UTCI", "temperature_map=temperature_map_in; tmrt_map=tmrt_map_in; humidity_map=humidity_map_in; wind_map=wind_map_in"), "");
}
