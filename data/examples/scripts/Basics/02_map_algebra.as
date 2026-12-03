// Map algebra: maps as values in calculations, functions of maps, windows, resampling, reclassification, saving
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));
    Map lu = LoadMap(D("landuse.tif"));

    // arithmetic cell by cell, and functions of maps
    Map rel = dem - Minimum(dem);                       // height above the lowest point
    Map relpct = rel / Maximum(rel) * 100.0;
    Map smooth = WindowAverage(dem, 50.0);              // the mean within 50 m
    Map detail = dem - smooth;                          // small bumps and dips
    Map coarse = ResampleLinear(dem, 2.0);              // cells twice as large
    Map hyp = sqrt(abs(detail));

    Print("Relief: " + Maximum(rel) + " m");
    Print("Detail: sd " + sqrt(Average(detail * detail)) + " m");

    // classes with a tool (a tool is a function): low, middle and high ground
    Map classes = Reclassify(relpct, "* 20 1; 20 60 2; 60 * 3");
    Print("High ground: " + (100.0 * Average(Eq(classes, 3.0))) + " % of the valley");

    // add maps to the catalog to show them, or save them
    DataAdd("Height above the valley (%)", relpct, "Examples");
    DataAdd("Terrain detail", detail, "Examples");
    DataAdd("Low, middle and high ground", classes, "Examples");
    MapShow("Terrain detail");
    MapShow("Low, middle and high ground");
    SaveMap(coarse, O("dem_20m.tif"));
}
