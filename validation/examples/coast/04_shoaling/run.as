// Waves that grow and break
// Do waves grow in front of the beach and then break?
// The simulations of the validation case coast/04_shoaling: results/coast/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/frames; edge=west; manning=0; frames=40; wave_height=1.0; wave_period=12.0; duration=300"), "");
}
