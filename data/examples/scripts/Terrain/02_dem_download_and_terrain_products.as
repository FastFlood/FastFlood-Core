// Elevation for any area with the FastFlood elevation tool, and a full set of terrain products from it: hillshade,
// slope, aspect, curvatures, ruggedness, topographic position, wetness index, landforms, streams, stream order,
// catchments, height above the stream and contour lines
//
// Change AREA to your own place (west, east, south, north in degrees). The download needs the internet and a FastHazard
// account; without them the script continues with the example valley. Everything is saved in output/terrain_products.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/terrain_products/" + f; }

// the Ourthe valley at La Roche-en-Ardenne (Belgium): steep, wooded and incised
Region AREA(5.53, 5.63, 50.16, 50.22);

// a result in the data catalog (to show it) and saved as a file
void Keep(const string &in name, const Map &in m)
{
    DataAdd(name, m, "Terrain products");
    SaveMap(m, O(name + ".tif"));
    Print("  " + name);
}
void Keep(const string &in name, const Shapes &in s)
{
    DataAdd(name, s, "Terrain products");
    SaveVector(s, O(name + ".gpkg"));
    Print("  " + name);
}

void main()
{
    // 1. the elevation: Copernicus 30 m blended with national lidar where it exists, gaps filled ("medium": the
    //    resolution follows the size of the area; or a resolution such as "10m"; the other options as in the tool)
    Map@ dem = null;
    try
    {
        @dem = FastFloodElevation(AREA, "medium");
    }
    catch
    {
        Print("The elevation could not be downloaded (internet, account?): the example valley is used instead");
    }
    if(dem is null || !(Maximum(dem) > -1e30))
    {
        @dem = LoadMap(D("valley_dem.tif"));
    }
    Keep("Elevation", dem);
    Print("Elevation: " + dem.Rows() + " x " + dem.Cols() + " cells of " + dem.CellSizeX() + " m, " + Minimum(dem) + " to " + Maximum(dem) + " m");

    // 2. the shape of the terrain
    Keep("Hillshade", TerrainHillshade(dem, multidirectional: true));
    Map slope = TerrainSlope(dem);
    Keep("Slope", slope);
    Keep("Aspect", TerrainAspect(dem));
    Keep("Profile curvature", TerrainCurvature(dem, type: "profile"));
    Keep("Plan curvature", TerrainCurvature(dem, type: "planform"));
    Keep("Ruggedness", TerrainRuggedness(dem));
    Keep("Topographic position", TerrainPosition(dem));
    Keep("Landforms", Geomorphons(dem));

    // 3. water: wetness, streams, stream order, catchments and the height above the streams (a stream starts where
    //    the upstream area is 1/150 of the area)
    double threshold = dem.Rows() * dem.Cols() * dem.CellSizeX() * dem.CellSizeX() / 150.0;
    Map wetness = TerrainWetness(dem);
    Keep("Wetness index", wetness);
    Map streams = StreamExtract(dem, threshold: threshold);
    Keep("Streams", streams);
    Keep("Stream order", StreamOrders(dem, threshold: threshold));
    Map catchments = Subcatchments(Ldd(dem));
    Keep("Catchments", catchments);
    Keep("Catchment outlines", Polygonize(catchments));
    Keep("Height above stream", HeightAboveStream(dem, threshold: threshold));
    Keep("Contours", Contours(dem, interval: Maximum(dem) - Minimum(dem) > 200 ? 20 : 5));

    // 4. a few numbers
    Print("Slope: mean " + Average(slope) + " degrees, " + (100.0 * Average(Gt(slope, 30.0))) + " % steeper than 30 degrees");
    Print("Wetness index: mean " + Average(wetness) + ", wet (> 10): " + (100.0 * Average(Gt(wetness, 10.0))) + " % of the area");

    // 5. on the map: the hillshade under the landforms, the streams and catchments on top
    MapShow("Hillshade");
    MapShow("Landforms");
    MapLayerOpacity("Landforms", 0.6);
    MapShow("Height above stream");
    MapLayerColors("Height above stream", "Water");
    MapLayerVisible("Height above stream", false);
    MapShow("Catchment outlines");
    MapShow("Streams");
    MapShow("Contours");
    MapZoomToLayer("Hillshade");
}
