// Long and short waves
// Do short waves lag behind long ones, as they do at sea?
// The simulations of the validation case coast/01_wave_length: results/coast/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/01_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=5.0; duration=88.67049166548482"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_2; folder=out/02_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=6.0; duration=117.29452829171784"), "02_");
    DataLoad("inputs/dem_3.tif", "dem_in_3");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_3; folder=out/03_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=8.0; duration=171.79593389959746"), "03_");
    DataLoad("inputs/dem_4.tif", "dem_in_4");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_4; folder=out/04_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=10.0; duration=223.83391430919272"), "04_");
    DataLoad("inputs/dem_5.tif", "dem_in_5");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_5; folder=out/05_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=14.0; duration=324.46945030490696"), "05_");
}
