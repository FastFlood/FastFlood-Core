// Rapid flood model (FastFlood): the maximum water height of a rain storm in seconds, for several storms at once
//
// FastFlood solves the peak of a flood directly (no time steps), so many scenarios are cheap: here the example valley
// with 25 to 150 mm of rain in 3 hours, all on your own data (dem_mode=file, the roughness map, one infiltration
// value): nothing is downloaded. The flooded area per storm goes into a chart and the largest flood onto the map.
//
// Needs a FastHazard account (the FastFlood program runs on this computer). For an automatic run anywhere (elevation,
// land use, soils and design rain downloaded) see Hazard models/01_automatic_hazard_models.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/rapid_flood/" + f; }

void main()
{
    // the area of the example valley (longitude and latitude), and its own inputs
    Region area(5.738, 5.784, 51.382, 51.418);
    string inputs = "dem_mode=file; dem_file=" + D("valley_dem.tif") + "; lu_mode=map; manning_map=" + D("manning.tif") +
                    "; inf_mode=single value; ksat_value=8; bathymetry=false; bc_mode=points; rain_mode=single value; rain_duration=3";

    array<double> rains = {25, 50, 75, 100, 150};
    string csv = "rain (mm),flooded (ha),deepest (m)\n";
    string last;
    for(uint i = 0; i < rains.length(); i++)
    {
        double t0 = GetAppTime();
        string folder = O("rain_" + int(rains[i]) + "mm");
        array<string>@ res = RunHazard("flood", area, "flashflood", "high", 0,
                                       inputs + "; rain_value=" + rains[i] + "; output_folder=" + folder);
        if(res.length() == 0) { Print("No result for " + rains[i] + " mm"); continue; }
        Map h = DataMap(res[0]);
        double ha = Total(Gt(h, 0.1)) * h.CellSizeX() * h.CellSizeX() / 10000.0;
        csv += rains[i] + "," + ha + "," + Maximum(h) + "\n";
        Print(rains[i] + " mm: " + ha + " ha deeper than 10 cm, deepest " + Maximum(h) + " m (" + (GetAppTime() - t0) + " s)");
        last = res[0];
    }

    ChartShow("Flooded area per storm", csv, "bars;xlabel=rain in 3 hours (mm);ylabel=flooded (ha)");
    if(!last.isEmpty())
    {
        MapShow(last);
        MapLayerColors(last, "Water");
        MapZoomToLayer(last);
    }
}
