// Olympic Mountains, 1980s
// Do small slides in a logged valley turn into debris flows that follow the streams?
// The simulations of the validation case landslide/10_olympic_mountains: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=600; frames=61; folder=out/frames; gpu=off; material=debris flow; erosion=0.1; erodible_depth=1.2"), "");
}
