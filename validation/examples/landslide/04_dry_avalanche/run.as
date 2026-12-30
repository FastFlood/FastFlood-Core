// Dry sand let loose on a slope
// Does a mass of dry material run down a slope at the right speed?
// The simulations of the validation case landslide/04_dry_avalanche: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=2.0; frames=2; folder=out/01_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "01_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=4.0; frames=2; folder=out/02_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "02_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=6.0; frames=2; folder=out/03_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "03_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=8.0; frames=2; folder=out/04_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "04_");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=10.0; frames=2; folder=out/05_frames; gpu=off; material=granular (dry); friction_angle=23; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "05_");
    DataLoad("inputs/dem_2.tif", "dem_in_3");
    DataLoad("inputs/release_2.tif", "release_in_4");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_3; release=release_in_4; duration=4; frames=2; folder=out/06_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "06_");
    DataLoad("inputs/dem_3.tif", "dem_in_5");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_5; release=release_in_4; duration=4; frames=2; folder=out/07_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "07_");
    DataLoad("inputs/dem_4.tif", "dem_in_6");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_6; release=release_in_4; duration=4; frames=2; folder=out/08_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "08_");
    DataLoad("inputs/dem_5.tif", "dem_in_7");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_7; release=release_in_4; duration=4; frames=2; folder=out/09_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "09_");
    DataLoad("inputs/dem_6.tif", "dem_in_8");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_8; release=release_in_4; duration=4; frames=2; folder=out/10_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "10_");
    DataLoad("inputs/dem_7.tif", "dem_in_9");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in_9; release=release_in_4; duration=4; frames=2; folder=out/11_frames; gpu=off; material=granular (dry); friction_angle=10; pore_pressure=0; grain_size=0.0001; grain_drag=false; earth_pressure=false"), "11_");
}
