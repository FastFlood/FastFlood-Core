// A storm surge over low land
// Does the water stop where the land is as high as the surge?
// The simulations of the validation case coast/05_surge: results/coast/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/frames; edge=west; manning=0.02; frames=40; wave_height=0; surge=2.0; duration=2400"), "");
}
