// Classification of a multispectral image: unsupervised (k-means, Gaussian mixture) and supervised (maximum
// likelihood from training areas, a random forest), the accuracy against the truth, cleaning and class names
//
// The image is made from the example land use: five bands (blue, green, red, near infrared, short-wave infrared) with
// typical reflectances of each class and noise, so the truth is known. With a real image load its bands instead
// (LoadMapBandList, or DataFetch / StacSearch, see Data and downloads).
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

// a band: the reflectance of each class (1 forest, 2 grassland, 3 built-up, 4 water, 5 crops) with noise
Map@ Band(const Map &in lu, array<double> r, int seed)
{
    Map b = Where(Eq(lu, 1.0), r[0], Where(Eq(lu, 2.0), r[1], Where(Eq(lu, 3.0), r[2], Where(Eq(lu, 4.0), r[3], r[4]))));
    return AddNoise(b, "gaussian", 0.01, seed);
}

// the share of cells where two class maps agree
double Accuracy(const Map &in truth, const Map &in classes)
{
    return 100.0 * Average(Eq(truth, classes));
}

void main()
{
    Map lu = LoadMap(D("landuse.tif"));

    // 1. the image:                          forest grass  built  water  crops
    Map blue  = Band(lu, array<double> = {0.03, 0.05, 0.12, 0.06, 0.06}, 1);
    Map green = Band(lu, array<double> = {0.06, 0.10, 0.13, 0.07, 0.09}, 2);
    Map red   = Band(lu, array<double> = {0.03, 0.06, 0.15, 0.05, 0.08}, 3);
    Map nir   = Band(lu, array<double> = {0.40, 0.35, 0.18, 0.03, 0.30}, 4);
    Map swir  = Band(lu, array<double> = {0.15, 0.22, 0.25, 0.02, 0.28}, 5);
    // (the classification tools take the bands by their names in the data catalog)
    DataAdd("blue", blue, "Image");
    DataAdd("green", green, "Image");
    DataAdd("red", red, "Image");
    DataAdd("nir", nir, "Image");
    DataAdd("swir", swir, "Image");
    string bands = "blue,green,red,nir,swir";

    // 2. an index: NDVI (green vegetation high, water below 0)
    Map ndvi = VegetationIndex("ndvi", red: red, nir: nir);
    Print("NDVI: " + Minimum(ndvi) + " to " + Maximum(ndvi));

    // 3. unsupervised: groups of similar cells (the numbers of the groups are not the land use codes)
    Map kmeans = KMeansClusters(bands, classes: 5);
    Map mixture = GaussianMixture(bands, classes: 5);
    Print("k-means: " + Maximum(kmeans) + " groups, Gaussian mixture: " + Maximum(mixture) + " groups");

    // 4. supervised: training areas are the land use in the northern quarter of the image only
    Map training = lu * 0.0;
    for(int r = 0; r < lu.Rows() / 4; r++) for(int c = 0; c < lu.Cols(); c++) training[r, c] = lu[r, c];
    Map likelihood = MaximumLikelihood(bands, training);
    Print("Maximum likelihood: " + Accuracy(lu, likelihood) + " % correct");

    array<Map@> image = {blue, green, red, nir, swir};
    Map labels = Where(Gt(training, 0.0), training, SetMV(training));   // missing outside the training areas
    MLTrain("landcover", "forest", image, labels, "names=" + bands + "; task=classes; trees=100");   // the report is in the log
    Map forest = MLPredict("landcover", image);
    Print("Random forest: " + Accuracy(lu, forest) + " % correct");

    // 5. cleaning: groups of fewer than 10 cells take the class around them, and the classes get names
    Map clean = Sieve(forest, cells: 10);
    Print("After the sieve: " + Accuracy(lu, clean) + " % correct");
    DataAdd("Land cover", clean, "Classification");
    SetClassNames("Land cover", names: "1:forest,2:grassland,3:built-up,4:water,5:crops");
    SaveMap(clean, O("land_cover_classified.tif"));

    DataAdd("k-means groups", kmeans, "Classification");
    MapShow("nir");
    MapShow("k-means groups");
    MapLayerVisible("k-means groups", false);
    MapShow("Land cover");
    MapZoomToLayer("Land cover");
}
