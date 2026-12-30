// Acheron rock avalanche, New Zealand
// Does a rock avalanche of 6 million m³ turn into the valley and run on for 3.5 km?
// The simulations of the validation case landslide/11_acheron: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=2; folder=out/01_frames; gpu=off; material=rock avalanche"), "01_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; frames=31; folder=out/02_frames; gpu=off; material=landslide (saturated soil)"), "02_");
}
