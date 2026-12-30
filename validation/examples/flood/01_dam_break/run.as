// A dam that breaks
// Does a wall of water run out at the right speed, over dry land and over water?
// The simulations of the validation case flood/01_dam_break: results/flood/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; material=water; manning=0; duration=25.0; frames=1; folder=out/01_frames; gpu=off"), "01_");
    DataLoad("inputs/release_2.tif", "release_in_3");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_3; material=water; manning=0; duration=25.0; frames=1; folder=out/02_frames; gpu=off"), "02_");
}
