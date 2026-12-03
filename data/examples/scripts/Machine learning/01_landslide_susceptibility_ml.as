// Machine learning: a landslide susceptibility map from terrain factors, with three models compared by spatial cross
// validation (logistic regression, random forest, gradient boosting), the importance of each factor, and a test on an
// area that the models never saw
//
// The terrain is the lidar of a steep island (20 m cells). The landslides are made up for the example (steep, concave,
// wet slopes, with chance): replace "inventory" with a map of your own landslides (1: landslide, 0: none, missing: not
// mapped), or use MLTrainSamples with points or polygons.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("island_dem.tif"));

    // 1. the factors (predictors): terrain shape and water
    Map slope = TerrainSlope(dem);
    Map curvature = TerrainCurvature(dem, type: "profile", smoothing: 1.0);
    Map position = TerrainPosition(dem);
    Map wetness = TerrainWetness(dem);
    Map ruggedness = TerrainRuggedness(dem);
    array<Map@> factors = {slope, curvature, position, wetness, ruggedness, dem};
    string names = "names=slope,curvature,position,wetness,ruggedness,elevation";

    // 2. a made-up inventory: the chance of a landslide grows with the slope, concave slopes and wetness
    Map chance = (slope - 25.0) / 15.0 - curvature * 20.0 + (wetness - 8.0) / 4.0;
    Map noise = AddNoise(dem * 0.0, amount: 1.0, seed: 7);
    Map inventory = Gt(chance + noise, 2.5);
    Print("Landslide cells: " + Total(inventory) + " of " + Total(Ge(dem, -1e9)));

    // 3. three models, each tested with spatial block cross validation (blocks of 20 cells: neighbouring cells are not
    //    in training and test at the same time); the reports (in the log) give the AUC per fold and the importance of
    //    each factor
    MLTrain("glm", "glm", factors, inventory, names);
    MLTrain("forest", "forest", factors, inventory, names + "; trees=150; samples=20000");
    MLTrain("boost", "boost", factors, inventory, names + "; samples=20000");

    // 4. the map of the forest: the chance of a landslide in every cell, and in five classes
    Map susceptibility = MLPredict("forest", factors);
    DataAdd("Landslide susceptibility (forest)", susceptibility, "Machine learning");
    DataAdd("Landslide susceptibility (boost)", MLPredict("boost", factors), "Machine learning");
    DataAdd("Landslides (made up)", inventory, "Machine learning");
    SaveMap(susceptibility, O("ml_susceptibility.tif"));

    // 5. how well the map finds the landslides: the share of the landslides in the 10 % most susceptible cells
    double cut = 0.0;
    for(double c = 0.95; c > 0.0; c -= 0.01) if(Average(Ge(susceptibility, c)) >= 0.10) { cut = c; break; }
    Map top = Ge(susceptibility, cut);
    Print("The 10 % most susceptible cells hold " + (100.0 * Total(top * inventory) / Total(inventory)) + " % of the landslides");

    // 6. the model is kept for later (MLLoad), for example to apply it to another area with the same factors
    MLSave("forest", O("landslide_forest.model"));

    MapShow("Landslide susceptibility (forest)");
    MapLayerColors("Landslide susceptibility (forest)", "Hazard");
    MapShow("Landslides (made up)");
    MapZoomToLayer("Landslide susceptibility (forest)");
}
