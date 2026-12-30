// Between buildings and trees
// And at a place that lies in the shade for half of the day?
// The simulations of the validation case heat/05_campus: results/heat/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("../../../data/heat/gvc/surface.tif", "dem_in");
    DataLoad("../../../data/heat/gvc/trees.tif", "vegetation_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; vegetation=vegetation_in; radius=150; directions=32"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=07:30; utc_offset=1"), "02_");
    DataLoad("inputs/svf_map.tif", "svf_map_in");
    DataLoad("inputs/sunlit_map.tif", "sunlit_map_in");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in; temperature=16.47; humidity=66.01; direct=362.25; diffuse=194.67; sun_elevation=28.663"), "03_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=08:30; utc_offset=1"), "04_");
    DataLoad("inputs/sunlit_map_2.tif", "sunlit_map_in_5");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_5; temperature=17.25; humidity=59.57; direct=473.83; diffuse=215.57; sun_elevation=36.551"), "05_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=09:30; utc_offset=1"), "06_");
    DataLoad("inputs/sunlit_map_3.tif", "sunlit_map_in_6");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_6; temperature=18.59; humidity=54.05; direct=559.79; diffuse=265.6; sun_elevation=43.864"), "07_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=10:30; utc_offset=1"), "08_");
    DataLoad("inputs/sunlit_map_4.tif", "sunlit_map_in_7");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_7; temperature=19.08; humidity=51.46; direct=805.97; diffuse=239.58; sun_elevation=49.93"), "09_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=11:30; utc_offset=1"), "10_");
    DataLoad("inputs/sunlit_map_5.tif", "sunlit_map_in_8");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_8; temperature=18.72; humidity=52.39; direct=568.11; diffuse=194.18; sun_elevation=53.855"), "11_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=12:30; utc_offset=1"), "12_");
    DataLoad("inputs/sunlit_map_6.tif", "sunlit_map_in_9");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_9; temperature=19.22; humidity=50.59; direct=607.31; diffuse=196.03; sun_elevation=54.772"), "13_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=13:30; utc_offset=1"), "14_");
    DataLoad("inputs/sunlit_map_7.tif", "sunlit_map_in_10");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_10; temperature=20.0; humidity=47.37; direct=815.97; diffuse=138.03; sun_elevation=52.433"), "15_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=14:30; utc_offset=1"), "16_");
    DataLoad("inputs/sunlit_map_8.tif", "sunlit_map_in_11");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_11; temperature=20.61; humidity=46.12; direct=848.92; diffuse=111.9; sun_elevation=47.434"), "17_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=15:30; utc_offset=1"), "18_");
    DataLoad("inputs/sunlit_map_9.tif", "sunlit_map_in_12");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_12; temperature=19.95; humidity=52.29; direct=691.18; diffuse=155.03; sun_elevation=40.712"), "19_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=16:30; utc_offset=1"), "20_");
    DataLoad("inputs/sunlit_map_10.tif", "sunlit_map_in_13");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_13; temperature=20.21; humidity=50.24; direct=748.81; diffuse=94.08; sun_elevation=33.069"), "21_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=17:30; utc_offset=1"), "22_");
    DataLoad("inputs/sunlit_map_11.tif", "sunlit_map_in_14");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_14; temperature=20.15; humidity=48.67; direct=630.12; diffuse=91.75; sun_elevation=25.083"), "23_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=11:30; utc_offset=1"), "24_");
    DataLoad("inputs/sunlit_map_12.tif", "sunlit_map_in_15");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_15; temperature=27.6; humidity=50.84; direct=811.38; diffuse=127.78; sun_elevation=53.525"), "25_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=12:30; utc_offset=1"), "26_");
    DataLoad("inputs/sunlit_map_13.tif", "sunlit_map_in_16");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_16; temperature=27.34; humidity=48.91; direct=873.3; diffuse=100.47; sun_elevation=54.464"), "27_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=13:30; utc_offset=1"), "28_");
    DataLoad("inputs/sunlit_map_14.tif", "sunlit_map_in_17");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_17; temperature=27.33; humidity=45.57; direct=890.4; diffuse=79.13; sun_elevation=52.161"), "29_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=14:30; utc_offset=1"), "30_");
    DataLoad("inputs/sunlit_map_15.tif", "sunlit_map_in_18");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_18; temperature=28.2; humidity=40.84; direct=880.2; diffuse=77.78; sun_elevation=47.198"), "31_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=15:30; utc_offset=1"), "32_");
    DataLoad("inputs/sunlit_map_16.tif", "sunlit_map_in_19");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_19; temperature=28.5; humidity=38.26; direct=859.25; diffuse=63.22; sun_elevation=40.501"), "33_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=16:30; utc_offset=1"), "34_");
    DataLoad("inputs/sunlit_map_17.tif", "sunlit_map_in_20");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_20; temperature=27.06; humidity=40.61; direct=803.64; diffuse=62.71; sun_elevation=32.872"), "35_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-10; time=17:30; utc_offset=1"), "36_");
    DataLoad("inputs/sunlit_map_18.tif", "sunlit_map_in_21");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_21; temperature=26.1; humidity=41.73; direct=729.35; diffuse=59.83; sun_elevation=24.888"), "37_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=06:30; utc_offset=1"), "38_");
    DataLoad("inputs/sunlit_map_19.tif", "sunlit_map_in_22");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_22; temperature=19.95; humidity=92.65; direct=158.46; diffuse=119.53; sun_elevation=20.128"), "39_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=07:30; utc_offset=1"), "40_");
    DataLoad("inputs/sunlit_map_20.tif", "sunlit_map_in_23");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_23; temperature=22.48; humidity=73.26; direct=513.84; diffuse=140.6; sun_elevation=28.107"), "41_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=08:30; utc_offset=1"), "42_");
    DataLoad("inputs/sunlit_map_21.tif", "sunlit_map_in_24");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_24; temperature=24.63; humidity=60.03; direct=578.55; diffuse=173.75; sun_elevation=35.99"), "43_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=09:30; utc_offset=1"), "44_");
    DataLoad("inputs/sunlit_map_22.tif", "sunlit_map_in_25");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_25; temperature=27.61; humidity=47.33; direct=650.17; diffuse=198.52; sun_elevation=43.292"), "45_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=10:30; utc_offset=1"), "46_");
    DataLoad("inputs/sunlit_map_23.tif", "sunlit_map_in_26");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_26; temperature=28.3; humidity=45.72; direct=470.38; diffuse=286.75; sun_elevation=49.347"), "47_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=11:30; utc_offset=1"), "48_");
    DataLoad("inputs/sunlit_map_24.tif", "sunlit_map_in_27");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_27; temperature=29.8; humidity=41.83; direct=586.09; diffuse=252.15; sun_elevation=53.275"), "49_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=12:30; utc_offset=1"), "50_");
    DataLoad("inputs/sunlit_map_25.tif", "sunlit_map_in_28");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_28; temperature=30.33; humidity=40.91; direct=544.07; diffuse=317.55; sun_elevation=54.226"), "51_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=13:30; utc_offset=1"), "52_");
    DataLoad("inputs/sunlit_map_26.tif", "sunlit_map_in_29");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_29; temperature=30.39; humidity=40.18; direct=612.98; diffuse=199.1; sun_elevation=51.947"), "53_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=14:30; utc_offset=1"), "54_");
    DataLoad("inputs/sunlit_map_27.tif", "sunlit_map_in_30");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_30; temperature=31.18; humidity=39.59; direct=593.93; diffuse=164.48; sun_elevation=47.009"), "55_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=15:30; utc_offset=1"), "56_");
    DataLoad("inputs/sunlit_map_28.tif", "sunlit_map_in_31");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_31; temperature=29.46; humidity=40.91; direct=716.15; diffuse=130.93; sun_elevation=40.331"), "57_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=16:30; utc_offset=1"), "58_");
    DataLoad("inputs/sunlit_map_29.tif", "sunlit_map_in_32");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_32; temperature=30.2; humidity=40.32; direct=692.73; diffuse=94.4; sun_elevation=32.71"), "59_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-12; time=17:30; utc_offset=1"), "60_");
    DataLoad("inputs/sunlit_map_30.tif", "sunlit_map_in_33");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_33; temperature=30.26; humidity=41.36; direct=528.49; diffuse=92.92; sun_elevation=24.728"), "61_");
}
