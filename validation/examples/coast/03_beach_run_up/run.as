// Waves that run up a beach
// How high do waves reach on a beach?
// The simulations of the validation case coast/03_beach_run_up: results/coast/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/01_frames; edge=west; manning=0.02; frames=40; wave_height=0.5; wave_period=10.0; duration=240"), "01_");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/02_frames; edge=west; manning=0.02; frames=40; wave_height=1.0; wave_period=10.0; duration=240"), "02_");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/03_frames; edge=west; manning=0.02; frames=40; wave_height=1.5; wave_period=10.0; duration=240"), "03_");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/04_frames; edge=west; manning=0.02; frames=40; wave_height=2.0; wave_period=10.0; duration=240"), "04_");
}
