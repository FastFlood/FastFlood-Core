// Terrain analysis: slope, aspect, curvature, wetness index, topographic position, contour lines and a viewshed
//
// Every tool of the toolbox is a function of the scripting language with the name of the tool: it takes the maps and
// shapes themselves and returns its result (the first output). Leave out the options to take the defaults, or name
// the ones you want: TerrainSlope(dem, units: "percent"). DataAdd puts a result in the data catalog to show it.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));

    Map slope = TerrainSlope(dem);                              // degrees
    Map aspect = TerrainAspect(dem);
    Map curvature = TerrainCurvature(dem, type: "profile");
    Map wetness = TerrainWetness(dem);
    Map position = TerrainPosition(dem, radius: 20);
    Shapes contours = Contours(dem, interval: 5);
    Print("Slope: mean " + Average(slope) + " degrees, steepest " + Maximum(slope) + " degrees");

    // what can be seen from the top of the hill in the north east (coordinates of the map, UTM 31N)
    Map view = Viewshed(dem, x: 693000, y: 5699400, observer_height: 20);
    Print("Visible from the hill: " + (100.0 * Average(view)) + " % of the area");

    DataAdd("Elevation", dem, "Terrain");
    DataAdd("Wetness index", wetness, "Terrain");
    DataAdd("Visible from the hill", view, "Terrain");
    DataAdd("Contours", contours, "Terrain");
    MapShow("Elevation");
    MapLayerHillshade("Elevation", "grey", 315, 45, 2);
    MapShow("Wetness index");
    MapLayerColors("Wetness index", "Water");
    MapShow("Contours");
    MapZoomToLayer("Elevation");
}
