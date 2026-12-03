// Statistics and charts: summary statistics, zonal statistics, correlation, histograms, scatter plots, charts from
// numbers, and saving charts as pictures
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));
    Map landuse = LoadMap(D("landuse.tif"));

    // the statistics (count, mean, sd, percentiles, histogram) as text
    Print(Statistics(dem, bins: 20));
    Print("Elevation: " + Minimum(dem) + " to " + Maximum(dem) + " m, mean " + Average(dem) + " m");

    // the mean elevation of every land use class (a map with the mean of its class in every cell)
    Map zonal = ZonalStatistics(dem, zones: landuse, statistic: "mean");
    DataAdd("Mean elevation of the land use", zonal, "Statistics");

    // slope against elevation: correlation (in the log) and a scatter plot
    Map slope = TerrainSlope(dem);
    Correlation(dem, slope);
    ShowScatter(dem, slope, "Slope and elevation", "elevation (m)", "slope (degrees)");

    // a histogram of the elevation
    ShowHistogram(dem, "Elevation");
    ChartSave("Elevation", O("elevation_histogram.png"));

    // a chart of numbers: the rain of the example event (csv: x and a column per series; options after ;)
    string csv = "time (h),rain (mm/h)\n0,2\n0.5,15\n0.75,33\n1,47\n1.25,33\n1.5,15\n2,3\n3,2\n";
    ChartShow("Rain event", csv, "bars;xlabel=time (h);ylabel=mm/h");
    ChartSave("Rain event", O("rain_event.png"));
}
