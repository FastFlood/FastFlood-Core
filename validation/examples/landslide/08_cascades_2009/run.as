// Cascade Mountains, 2009
// Does a debris avalanche of 90,000 m³ run down the slope and stop in the valley, as the real one did?
// The simulations of the validation case landslide/08_cascades_2009: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=31; folder=out/frames; gpu=off; material=debris flow"), "");
}
