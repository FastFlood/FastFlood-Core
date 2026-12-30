// When a slope fails
// Is the balance between weight, friction, cohesion and water right?
// The simulations of the validation case landslide/01_factor_of_safety: results/landslide/README.md
// In this folder: fhscript run.as

void Save(array<string>@ maps, const string &in start)
{
    for(uint i = 0; i < maps.length(); i++) { DataSave(maps[i], "out/" + start + maps[i] + ".tif"); DataRemove(maps[i]); }
}

void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0; max_safety=100"), "01_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0.5; max_safety=100"), "02_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=1; max_safety=100"), "03_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0; max_safety=100"), "04_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0.5; max_safety=100"), "05_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=1; max_safety=100"), "06_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0; max_safety=100"), "07_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0.5; max_safety=100"), "08_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=1; max_safety=100"), "09_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=0; max_safety=100"), "10_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=0.5; max_safety=100"), "11_");
    Save(RunTool("SlopeStability", "dem=dem_in; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=1; max_safety=100"), "12_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0; max_safety=100"), "13_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0.5; max_safety=100"), "14_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=1; max_safety=100"), "15_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0; max_safety=100"), "16_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0.5; max_safety=100"), "17_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=1; max_safety=100"), "18_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0; max_safety=100"), "19_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0.5; max_safety=100"), "20_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=1; max_safety=100"), "21_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=0; max_safety=100"), "22_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=0.5; max_safety=100"), "23_");
    Save(RunTool("SlopeStability", "dem=dem_in_2; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=1; max_safety=100"), "24_");
    DataLoad("inputs/dem_3.tif", "dem_in_3");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0; max_safety=100"), "25_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=0.5; max_safety=100"), "26_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=0; friction=32; density=1800; saturation=1; max_safety=100"), "27_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0; max_safety=100"), "28_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=0.5; max_safety=100"), "29_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=2; friction=32; density=1800; saturation=1; max_safety=100"), "30_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0; max_safety=100"), "31_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=0.5; max_safety=100"), "32_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=5; friction=32; density=1800; saturation=1; max_safety=100"), "33_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=0; max_safety=100"), "34_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=0.5; max_safety=100"), "35_");
    Save(RunTool("SlopeStability", "dem=dem_in_3; soil_depth=1.5; cohesion=10; friction=32; density=1800; saturation=1; max_safety=100"), "36_");
}
