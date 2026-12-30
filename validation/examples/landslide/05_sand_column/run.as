// A column of sand that falls over
// How far does a pile of sand spread when its wall is taken away?
// The simulations of the validation case landslide/05_sand_column: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=25; frames=2; folder=out/01_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "01_");
    DataLoad("inputs/release_2.tif", "release_in_3");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_3; duration=25; frames=2; folder=out/02_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "02_");
    DataLoad("inputs/release_3.tif", "release_in_4");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_4; duration=25; frames=2; folder=out/03_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "03_");
    DataLoad("inputs/release_4.tif", "release_in_5");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_5; duration=25; frames=2; folder=out/04_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "04_");
    DataLoad("inputs/release_5.tif", "release_in_6");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_6; duration=25; frames=2; folder=out/05_frames; gpu=off; material=granular (dry); friction_angle=31; pore_pressure=0; grain_size=0.0001; open_boundaries=false"), "05_");
}
