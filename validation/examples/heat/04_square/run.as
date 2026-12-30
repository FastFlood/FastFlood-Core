// A square in Gothenburg
// Is the radiant heat on a paved square right through the day?
// The simulations of the validation case heat/04_square: results/heat/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("../../../data/heat/gustav_adolfs/surface.tif", "dem_in");
    DataLoad("../../../data/heat/gustav_adolfs/trees.tif", "vegetation_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; vegetation=vegetation_in; radius=150; directions=32"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=07:30; utc_offset=1"), "02_");
    DataLoad("inputs/svf_map.tif", "svf_map_in");
    DataLoad("inputs/sunlit_map.tif", "sunlit_map_in");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in; temperature=12.5; humidity=86.0; direct=222.1; diffuse=39.3; sun_elevation=6.085"), "03_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=08:30; utc_offset=1"), "04_");
    DataLoad("inputs/sunlit_map_2.tif", "sunlit_map_in_5");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_5; temperature=14.3; humidity=78.0; direct=499.1; diffuse=59.8; sun_elevation=13.024"), "05_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=09:30; utc_offset=1"), "06_");
    DataLoad("inputs/sunlit_map_3.tif", "sunlit_map_in_6");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_6; temperature=16.0; humidity=71.0; direct=624.0; diffuse=70.6; sun_elevation=18.815"), "07_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=10:30; utc_offset=1"), "08_");
    DataLoad("inputs/sunlit_map_4.tif", "sunlit_map_in_7");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_7; temperature=17.5; humidity=64.0; direct=695.7; diffuse=75.5; sun_elevation=23.007"), "09_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=11:30; utc_offset=1"), "10_");
    DataLoad("inputs/sunlit_map_5.tif", "sunlit_map_in_8");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_8; temperature=18.3; humidity=60.0; direct=720.0; diffuse=80.4; sun_elevation=25.193"), "11_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=12:30; utc_offset=1"), "12_");
    DataLoad("inputs/sunlit_map_6.tif", "sunlit_map_in_9");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_9; temperature=19.3; humidity=54.0; direct=726.6; diffuse=78.8; sun_elevation=25.126"), "13_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=13:30; utc_offset=1"), "14_");
    DataLoad("inputs/sunlit_map_7.tif", "sunlit_map_in_10");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_10; temperature=19.4; humidity=48.0; direct=714.2; diffuse=72.8; sun_elevation=22.814"), "15_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=14:30; utc_offset=1"), "16_");
    DataLoad("inputs/sunlit_map_8.tif", "sunlit_map_in_11");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_11; temperature=19.3; humidity=51.0; direct=668.8; diffuse=61.4; sun_elevation=18.513"), "17_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=15:30; utc_offset=1"), "18_");
    DataLoad("inputs/sunlit_map_9.tif", "sunlit_map_in_12");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_12; temperature=18.8; humidity=57.0; direct=525.6; diffuse=51.6; sun_elevation=12.636"), "19_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=16:30; utc_offset=1"), "20_");
    DataLoad("inputs/sunlit_map_10.tif", "sunlit_map_in_13");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_13; temperature=17.6; humidity=64.0; direct=281.8; diffuse=30.3; sun_elevation=5.633"), "21_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=05:30; utc_offset=1"), "22_");
    DataLoad("inputs/sunlit_map_11.tif", "sunlit_map_in_14");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_14; temperature=19.4; humidity=93.0; direct=0.0; diffuse=50.8; sun_elevation=10.31"), "23_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=06:30; utc_offset=1"), "24_");
    DataLoad("inputs/sunlit_map_12.tif", "sunlit_map_in_15");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_15; temperature=19.8; humidity=92.0; direct=14.4; diffuse=127.6; sun_elevation=18.043"), "25_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=07:30; utc_offset=1"), "26_");
    DataLoad("inputs/sunlit_map_13.tif", "sunlit_map_in_16");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_16; temperature=21.1; humidity=86.0; direct=244.9; diffuse=158.1; sun_elevation=26.029"), "27_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=08:30; utc_offset=1"), "28_");
    DataLoad("inputs/sunlit_map_14.tif", "sunlit_map_in_17");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_17; temperature=23.2; humidity=74.0; direct=706.6; diffuse=106.5; sun_elevation=33.878"), "29_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=09:30; utc_offset=1"), "30_");
    DataLoad("inputs/sunlit_map_15.tif", "sunlit_map_in_18");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_18; temperature=24.1; humidity=69.0; direct=762.1; diffuse=104.1; sun_elevation=41.107"), "31_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=10:30; utc_offset=1"), "32_");
    DataLoad("inputs/sunlit_map_16.tif", "sunlit_map_in_19");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_19; temperature=25.7; humidity=63.0; direct=769.4; diffuse=137.0; sun_elevation=47.062"), "33_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=11:30; utc_offset=1"), "34_");
    DataLoad("inputs/sunlit_map_17.tif", "sunlit_map_in_20");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_20; temperature=27.2; humidity=52.0; direct=826.7; diffuse=111.4; sun_elevation=50.915"), "35_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=12:30; utc_offset=1"), "36_");
    DataLoad("inputs/sunlit_map_18.tif", "sunlit_map_in_21");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_21; temperature=27.3; humidity=53.0; direct=808.7; diffuse=131.7; sun_elevation=51.889"), "37_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=13:30; utc_offset=1"), "38_");
    DataLoad("inputs/sunlit_map_19.tif", "sunlit_map_in_22");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_22; temperature=27.6; humidity=55.0; direct=758.3; diffuse=157.3; sun_elevation=49.745"), "39_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=14:30; utc_offset=1"), "40_");
    DataLoad("inputs/sunlit_map_20.tif", "sunlit_map_in_23");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_23; temperature=28.3; humidity=46.0; direct=794.3; diffuse=123.2; sun_elevation=44.981"), "41_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=15:30; utc_offset=1"), "42_");
    DataLoad("inputs/sunlit_map_21.tif", "sunlit_map_in_24");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_24; temperature=28.7; humidity=40.0; direct=764.7; diffuse=115.2; sun_elevation=38.444"), "43_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=16:30; utc_offset=1"), "44_");
    DataLoad("inputs/sunlit_map_22.tif", "sunlit_map_in_25");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_25; temperature=29.1; humidity=35.0; direct=685.3; diffuse=111.4; sun_elevation=30.902"), "45_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=17:30; utc_offset=1"), "46_");
    DataLoad("inputs/sunlit_map_23.tif", "sunlit_map_in_26");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_26; temperature=29.1; humidity=34.0; direct=648.7; diffuse=80.7; sun_elevation=22.938"), "47_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=18:30; utc_offset=1"), "48_");
    DataLoad("inputs/sunlit_map_24.tif", "sunlit_map_in_27");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_27; temperature=28.1; humidity=39.0; direct=505.0; diffuse=72.4; sun_elevation=14.989"), "49_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-07-26; time=19:30; utc_offset=1"), "50_");
    DataLoad("inputs/sunlit_map_25.tif", "sunlit_map_in_28");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_28; temperature=27.0; humidity=47.0; direct=323.8; diffuse=33.8; sun_elevation=7.425"), "51_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=05:30; utc_offset=1"), "52_");
    DataLoad("inputs/sunlit_map_26.tif", "sunlit_map_in_29");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_29; temperature=19.8; humidity=84.0; direct=263.7; diffuse=52.7; sun_elevation=9.183"), "53_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=06:30; utc_offset=1"), "54_");
    DataLoad("inputs/sunlit_map_27.tif", "sunlit_map_in_30");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_30; temperature=21.0; humidity=79.0; direct=515.4; diffuse=85.7; sun_elevation=16.942"), "55_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=07:30; utc_offset=1"), "56_");
    DataLoad("inputs/sunlit_map_28.tif", "sunlit_map_in_31");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_31; temperature=21.7; humidity=73.0; direct=365.4; diffuse=119.8; sun_elevation=24.93"), "57_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=08:30; utc_offset=1"), "58_");
    DataLoad("inputs/sunlit_map_29.tif", "sunlit_map_in_32");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_32; temperature=21.7; humidity=75.0; direct=568.9; diffuse=113.6; sun_elevation=32.755"), "59_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=09:30; utc_offset=1"), "60_");
    DataLoad("inputs/sunlit_map_30.tif", "sunlit_map_in_33");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_33; temperature=22.5; humidity=63.0; direct=697.1; diffuse=134.5; sun_elevation=39.93"), "61_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=10:30; utc_offset=1"), "62_");
    DataLoad("inputs/sunlit_map_31.tif", "sunlit_map_in_34");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_34; temperature=22.8; humidity=61.0; direct=701.6; diffuse=153.3; sun_elevation=45.811"), "63_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=11:30; utc_offset=1"), "64_");
    DataLoad("inputs/sunlit_map_32.tif", "sunlit_map_in_35");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_35; temperature=22.9; humidity=63.0; direct=601.0; diffuse=164.5; sun_elevation=49.595"), "65_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=12:30; utc_offset=1"), "66_");
    DataLoad("inputs/sunlit_map_33.tif", "sunlit_map_in_36");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_36; temperature=23.4; humidity=61.0; direct=354.9; diffuse=229.4; sun_elevation=50.544"), "67_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=13:30; utc_offset=1"), "68_");
    DataLoad("inputs/sunlit_map_34.tif", "sunlit_map_in_37");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_37; temperature=24.1; humidity=55.0; direct=513.9; diffuse=250.7; sun_elevation=48.437"), "69_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=14:30; utc_offset=1"), "70_");
    DataLoad("inputs/sunlit_map_35.tif", "sunlit_map_in_38");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_38; temperature=24.3; humidity=54.0; direct=633.9; diffuse=201.5; sun_elevation=43.742"), "71_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=15:30; utc_offset=1"), "72_");
    DataLoad("inputs/sunlit_map_36.tif", "sunlit_map_in_39");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_39; temperature=22.6; humidity=66.0; direct=86.2; diffuse=125.5; sun_elevation=37.267"), "73_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=17:30; utc_offset=1"), "74_");
    DataLoad("inputs/sunlit_map_37.tif", "sunlit_map_in_40");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_40; temperature=19.4; humidity=86.0; direct=0.0; diffuse=58.6; sun_elevation=21.811"), "75_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=18:30; utc_offset=1"), "76_");
    DataLoad("inputs/sunlit_map_38.tif", "sunlit_map_in_41");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_41; temperature=20.1; humidity=82.0; direct=2.6; diffuse=49.4; sun_elevation=13.849"), "77_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2006-08-01; time=19:30; utc_offset=1"), "78_");
    DataLoad("inputs/sunlit_map_39.tif", "sunlit_map_in_42");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_42; temperature=20.9; humidity=78.0; direct=188.8; diffuse=33.8; sun_elevation=6.251"), "79_");
}
