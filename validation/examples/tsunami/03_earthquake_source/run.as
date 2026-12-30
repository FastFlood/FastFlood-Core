// The sea floor after an earthquake
// Does the sea floor rise and sink as the theory of faults says?
// The simulations of the validation case tsunami/03_earthquake_source: results/tsunami/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("TsunamiSource", "dem=dem_in; lon=140.99999999999997; lat=36.14471809881776; mw=8; strike=90; dip=70; rake=0; depth=61.20614758428183; length=60.0; width=40.0; slip=10.0; smooth=false"), "01_");
    Save(RunTool("TsunamiSource", "dem=dem_in; lon=140.99999999999997; lat=36.14471809881776; mw=8; strike=90; dip=70; rake=90; depth=61.20614758428183; length=60.0; width=40.0; slip=10.0; smooth=false"), "02_");
}
