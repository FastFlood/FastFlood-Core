// A dark courtyard
// And in a courtyard where the autumn sun does not reach the ground?
// The simulations of the validation case heat/06_courtyard: results/heat/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("../../../data/heat/kronenhuset/surface.tif", "dem_in");
    DataLoad("../../../data/heat/kronenhuset/trees.tif", "vegetation_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; vegetation=vegetation_in; radius=150; directions=32"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=07:30; utc_offset=1"), "02_");
    DataLoad("inputs/svf_map.tif", "svf_map_in");
    DataLoad("inputs/sunlit_map.tif", "sunlit_map_in");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in; temperature=11.3; humidity=97.0; direct=370.0; diffuse=43.7; sun_elevation=7.296"), "03_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=08:30; utc_offset=1"), "04_");
    DataLoad("inputs/sunlit_map_2.tif", "sunlit_map_in_5");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_5; temperature=13.5; humidity=81.0; direct=618.1; diffuse=49.0; sun_elevation=14.301"), "05_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=09:30; utc_offset=1"), "06_");
    DataLoad("inputs/sunlit_map_3.tif", "sunlit_map_in_6");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_6; temperature=15.4; humidity=77.0; direct=718.1; diffuse=58.1; sun_elevation=20.178"), "07_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=10:30; utc_offset=1"), "08_");
    DataLoad("inputs/sunlit_map_4.tif", "sunlit_map_in_7");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_7; temperature=16.7; humidity=73.0; direct=768.1; diffuse=61.0; sun_elevation=24.459"), "09_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=11:30; utc_offset=1"), "10_");
    DataLoad("inputs/sunlit_map_5.tif", "sunlit_map_in_8");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_8; temperature=18.0; humidity=67.0; direct=797.7; diffuse=60.6; sun_elevation=26.719"), "11_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=12:30; utc_offset=1"), "12_");
    DataLoad("inputs/sunlit_map_6.tif", "sunlit_map_in_9");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_9; temperature=18.9; humidity=59.0; direct=802.2; diffuse=59.8; sun_elevation=26.694"), "13_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=13:30; utc_offset=1"), "14_");
    DataLoad("inputs/sunlit_map_7.tif", "sunlit_map_in_10");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_10; temperature=19.5; humidity=57.0; direct=784.4; diffuse=54.1; sun_elevation=24.386"), "15_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=14:30; utc_offset=1"), "16_");
    DataLoad("inputs/sunlit_map_8.tif", "sunlit_map_in_11");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_11; temperature=19.4; humidity=55.0; direct=733.9; diffuse=50.7; sun_elevation=20.062"), "17_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=15:30; utc_offset=1"), "18_");
    DataLoad("inputs/sunlit_map_9.tif", "sunlit_map_in_12");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_12; temperature=19.3; humidity=55.0; direct=617.0; diffuse=45.2; sun_elevation=14.149"), "19_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=16:30; utc_offset=1"), "20_");
    DataLoad("inputs/sunlit_map_10.tif", "sunlit_map_in_13");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_13; temperature=18.0; humidity=54.0; direct=434.1; diffuse=30.3; sun_elevation=7.112"), "21_");
}
