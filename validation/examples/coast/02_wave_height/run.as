// Waves that keep their height
// Does a wave lose height on its way when nothing slows it down?
// The simulations of the validation case coast/02_wave_height: results/coast/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/01_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=12; duration=274.5382575702292"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_2; folder=out/02_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=6; duration=117.29452829171784"), "02_");
}
