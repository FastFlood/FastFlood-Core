// Viewing data: load maps and shapes, colours, ranges, hillshade, interpolation, 3D, screenshots
//
// The example data (data/examples/data) is a synthetic valley of 3.2 x 4 km with a river, a town and hills.
// Run with F5. The pictures are written to data/examples/output.

string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    string dem = DataLoad(D("valley_dem.tif"),"Elevation");
    string bld = DataLoad(D("buildings.geojson"),"Buildings");
    string river = DataLoad(D("river.geojson"),"River");
    MapShow(dem);
    MapShow(river);
    MapShow(bld);
    MapZoomToLayer(dem);
    Sleep(1.0);

    // colours and range: a gradient by name, the range from the 2 and 98 percent of the values in view
    MapLayerColors(dem,"Elevation");
    MapLayerAutoRange(dem,2,98,true);
    MapScreenshot(O("01_elevation.png"));

    // hillshade: grey (one sun), multi (from several directions), hybrid (colours with shade), adaptive
    MapLayerHillshade(dem,"hybrid",315,45,2);
    Sleep(0.5);
    MapScreenshot(O("01_hillshade.png"));

    // how the cells are drawn: nearest (the exact cells), linear or bicubic
    MapLayerInterpolation(dem,"nearest");
    MapZoom(Region(5.767,5.771,51.399,51.401));
    Sleep(0.5);
    MapScreenshot(O("01_cells.png"));
    MapLayerInterpolation(dem,"bicubic");
    MapZoomToLayer(dem);

    // the 3D view, and back
    Map3D(true);
    Sleep(1.0);
    MapScreenshot(O("01_3d.png"));
    Map3D(false);

    // an image of the map for a report (legend, scale bar and north arrow included)
    MapExport(O("01_map.png"));
    Print("Pictures in " + O(""));
}
