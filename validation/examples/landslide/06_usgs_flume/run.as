// The debris flow flume of the USGS
// How far does 10 m³ of real debris run out at the end of a long flume?
// The simulations of the validation case landslide/06_usgs_flume: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=40; frames=80; folder=out/frames; gpu=off; material=debris flow; solid_fraction=0.6"), "");
}
