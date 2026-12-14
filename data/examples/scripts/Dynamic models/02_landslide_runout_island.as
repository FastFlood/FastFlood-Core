// Landslides of a wet island and their runout: the factor of safety of an infinite slope, then the dynamic runout of
// the cells that fail (SimulateLandslideDynamic)
//
// Thin soils (1 m on gentle slopes, thinner towards rock at 50 degrees) on the lidar of the island, saturated by a long
// wet spell: the factor of safety of every cell, the cells under 1 fail with their soil depth, and the failed soil runs
// out as a mixture of soil and water. With FastSlide (an account) use its -fosout and -fdout instead. About a minute.
// (the cohesion of the soil varies from cell to cell: +-30 % around 4500 Pa; a uniform soil would fail all at once)
uint g_seed = 2024;
double Random()
{
    g_seed = g_seed * 1664525 + 1013904223;
    return double(g_seed % 100000) / 100000.0;
}
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("island_dem.tif"));
    Map slope = TerrainSlope(dem);            // degrees
    Map fos = dem * 0.0;
    Map depth = dem * 0.0;
    const double PI = 3.14159265;
    double phi = 33.0, gamma_s = 19000.0, gamma_w = 9810.0, wet = 1.0;
    int failing = 0;
    for(int r = 0; r < dem.Rows(); r++) for(int c = 0; c < dem.Cols(); c++)
    {
        double b = slope[r, c];
        if(!(b > 1.0) || b > 89.0) { fos[r, c] = 9.0; continue; }
        // the soil thins on steep slopes, to rock at 50 degrees
        double t = (b - 25.0) / 25.0;
        if(t < 0.0) t = 0.0;
        if(t > 1.0) t = 1.0;
        double d = 1.0 - 0.8 * t;
        double br = b * PI / 180.0;
        double cohesion = 4500.0 * (1.0 + 0.6 * (Random() - 0.5));
        double f = (cohesion + (gamma_s - wet * gamma_w) * d * cos(br) * cos(br) * tan(phi * PI / 180.0)) / (gamma_s * d * sin(br) * cos(br));
        fos[r, c] = f < 9.0 ? f : 9.0;
        depth[r, c] = d;
        if(f < 1.0) failing++;
    }
    Print(failing + " cells fail (factor of safety under 1)");
    DataAdd("Factor of safety (saturated)", fos, "Dynamic models");

    Map runout = SimulateLandslideDynamic(dem, fos, depth, fos_threshold: 1.0, material: "landslide (saturated soil)",
                                          duration: 300, frames: 21, folder: O("landslide_runout_island"));
    DataAdd("Landslide runout: peak depth (m)", runout, "Dynamic models");
    MapShow("Landslide runout: peak depth (m)");
    MapLayerColors("Landslide runout: peak depth (m)", "Water");
    SaveMap(runout, O("landslide_runout_peak_depth.tif"));
    SimulationHistoryOpen(O("landslide_runout_island") + "/history.json");
}
