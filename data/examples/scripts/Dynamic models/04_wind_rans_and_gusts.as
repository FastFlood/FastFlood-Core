// The wind over the island's ridges: the steady RANS wind field (the dynamic mode of FastWind) and, in a box over the
// ridges, the gusts of a lattice Boltzmann large-eddy simulation driven by it (experimental)
//
// SimulateWindRANS solves the Reynolds-averaged flow with k-epsilon turbulence on a grid that follows the terrain; on
// the command line it is fastwind -dynamic. Experimental::WindGusts nests the LES box (aligned with the wind) and gives
// the gusts (the largest 3 s mean) and the gust factor at 10 m. A few minutes on the CPU, much less with a GPU.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("island_dem.tif"));
    // 1. the RANS field: 20 m/s from the west, columns of 120 m (6 cells), the wind at 10 and 50 m
    Map speed = SimulateWindRANS(dem, speed: 20, direction: 270, heights: "10,50", coarsen: 6, iterations: 1500);
    DataAdd("RANS wind speed at 10 m (m/s)", speed, "Dynamic models");
    MapShow("RANS wind speed at 10 m (m/s)");
    SaveMap(speed, O("rans_wind_speed_10m.tif"));
    Print("Wind at 10 m: " + Minimum(speed) + " to " + Maximum(speed) + " m/s");

    // 2. the gusts in a box of 1.5 by 1 km over the northern ridges (centre: 3.5 km east and 3.8 km south of the
    //    north-west corner of the map), cells of 25 m, 4 minutes of statistics
    double x = dem.West() + 3500.0, y = dem.North() - 3800.0;
    Map gust = Experimental::WindGusts(dem, 20, 270, x: x, y: y, length: 1500, width: 1000, resolution: 25, spinup: 120, sample: 240);
    DataAdd("LES gust at 10 m (m/s)", gust, "Dynamic models");
    MapShow("LES gust at 10 m (m/s)");
    SaveMap(gust, O("les_gust_10m.tif"));
    Print("Gusts in the box: up to " + Maximum(gust) + " m/s");
}
