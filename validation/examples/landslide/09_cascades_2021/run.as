// Cascade Mountains, 2021
// And a slide of a quarter of the size, from the same scar twelve years later?
// The simulations of the validation case landslide/09_cascades_2021: results/landslide/README.md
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
