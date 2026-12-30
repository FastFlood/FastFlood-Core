// The sky seen from a street
// How much sky is left between two rows of houses?
// The simulations of the validation case heat/02_canyon_sky: results/heat/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; radius=400; directions=64"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SkyViewFactor", "dem=dem_in_2; radius=400; directions=64"), "02_");
    DataLoad("inputs/dem_3.tif", "dem_in_3");
    Save(RunTool("SkyViewFactor", "dem=dem_in_3; radius=400; directions=64"), "03_");
    DataLoad("inputs/dem_4.tif", "dem_in_4");
    Save(RunTool("SkyViewFactor", "dem=dem_in_4; radius=400; directions=64"), "04_");
    DataLoad("inputs/dem_5.tif", "dem_in_5");
    Save(RunTool("SkyViewFactor", "dem=dem_in_5; radius=400; directions=64"), "05_");
    DataLoad("inputs/dem_6.tif", "dem_in_6");
    Save(RunTool("SkyViewFactor", "dem=dem_in_6; radius=400; directions=64"), "06_");
}
