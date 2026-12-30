// The length of a shadow at noon
// Is the sun in the right place, in summer and in winter?
// The simulations of the validation case heat/03_shadow: results/heat/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("Shadow", "dem=dem_in; date=2026-06-21; time=12:00"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; date=2026-09-23; time=12:00"), "02_");
    Save(RunTool("Shadow", "dem=dem_in; date=2026-12-21; time=12:00"), "03_");
}
