// Hydrology: fill depressions, drain directions, upstream area, stream order, catchments and streams as polygons
string D(const string &in f) { return GetDir() + "/../../data/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));

    // the depressions filled, how deep they were, then the drain directions of the filled terrain
    Map filled = HydroFill(dem);
    Print("Largest depression: " + Maximum(filled - dem) + " m (the pond)");
    Map ldd = Ldd(filled, fill: false);

    // the upstream area (m2), the order of the streams and the catchments of all streams
    Map area = UpstreamArea(ldd);
    Map order = LddStreamOrder(ldd);
    Map catchments = Subcatchments(ldd);
    Print("Largest upstream area: " + (Maximum(area) / 1e6) + " km2, highest stream order " + Maximum(order));

    // the streams: cells with more than 0.2 km2 upstream, as polygons
    Map streams = Reclassify(area, "200000 * 1");
    Shapes stream_shapes = Polygonize(streams);

    DataAdd("Elevation", dem, "Hydrology");
    DataAdd("Upstream area", area, "Hydrology");
    DataAdd("Catchments", catchments, "Hydrology");
    DataAdd("Streams", stream_shapes, "Hydrology");
    MapShow("Elevation");
    MapLayerHillshade("Elevation", "hybrid", 315, 45, 2);
    MapShow("Upstream area");
    MapLayerColors("Upstream area", "Discharge");
    MapLayerAutoRange("Upstream area", 50, 99.5, false);
    MapShow("Catchments");
    MapLayerVisible("Catchments", false);
    MapShow("Streams");
    MapZoomToLayer("Elevation");
}
