// Interpolation: rain gauges to a rain map (inverse distance, linear over triangles), a heatmap of buildings
string D(const string &in f) { return GetDir() + "/../../data/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));
    Shapes gauges = LoadVector(D("rain_gauges.geojson"));
    Shapes buildings = LoadVector(D("buildings.geojson"));

    // the rain of an event at 14 gauges to every cell of the elevation grid
    Map idw = Interpolate(gauges, "rain_mm", reference: dem, method: "inverse distance", radius: 0);
    Map linear = Interpolate(gauges, "rain_mm", reference: dem, method: "linear");
    Print("Rain: " + Minimum(idw) + " to " + Maximum(idw) + " mm");
    Print("Largest difference between the two methods: " + Maximum(abs(idw - linear)) + " mm");

    // the density of buildings (per m2, within 150 m)
    Map density = Heatmap(buildings, dem, radius: 150);

    DataAdd("Rain (inverse distance)", idw, "Rain");
    DataAdd("Rain (linear)", linear, "Rain");
    DataAdd("Rain gauges", gauges, "Rain");
    DataAdd("Building density", density, "Rain");
    MapShow("Rain (inverse distance)");
    MapLayerColors("Rain (inverse distance)", "Blues");
    MapShow("Rain gauges");
    MapShow("Building density");
    MapZoomToLayer("Rain (inverse distance)");
}
