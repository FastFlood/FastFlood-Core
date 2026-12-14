// Waves running up the coast of the island: surge, tide and waves with the dispersive (Boussinesq-type) model
// (SimulateCoastalWaves)
//
// The lidar has no sea bed: the script makes a shelf that slopes 1:30 from the shore down to 15 m (a distance to the
// coast in two passes over the grid). Waves of 1.5 m and 40 s (long enough for 20 m cells) on a surge of 1 m come in
// from the open sea and run up the shore. About a minute.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("island_dem.tif"));
    Map sea = IsMV(dem);
    int R = dem.Rows(), C = dem.Cols();
    // the distance to the land (cells), two passes of a chamfer
    Map dist = dem * 0.0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++) dist[r, c] = sea[r, c] > 0.5 ? 1e6 : 0.0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
    {
        float d = dist[r, c];
        if(r > 0 && dist[r - 1, c] + 1.0 < d) d = dist[r - 1, c] + 1.0;
        if(c > 0 && dist[r, c - 1] + 1.0 < d) d = dist[r, c - 1] + 1.0;
        dist[r, c] = d;
    }
    for(int r = R - 1; r >= 0; r--) for(int c = C - 1; c >= 0; c--)
    {
        float d = dist[r, c];
        if(r < R - 1 && dist[r + 1, c] + 1.0 < d) d = dist[r + 1, c] + 1.0;
        if(c < C - 1 && dist[r, c + 1] + 1.0 < d) d = dist[r, c + 1] + 1.0;
        dist[r, c] = d;
    }
    Map bathy = dem * 1.0;
    for(int r = 0; r < R; r++) for(int c = 0; c < C; c++)
        if(sea[r, c] > 0.5) { double z = dist[r, c] * dem.CellSizeX() / 30.0; bathy[r, c] = z < 15.0 ? -z : -15.0; }
    DataAdd("Island with a shelf (m)", bathy, "Dynamic models");

    Map level = SimulateCoastalWaves(bathy, sea_level: 0, surge: 1.0, wave_height: 1.5, wave_period: 40, dispersive: true,
                                     duration: 300, frames: 31, folder: O("coastal_waves_island"));
    DataAdd("Coastal waves: highest water level (m)", level, "Dynamic models");
    MapShow("Coastal waves: highest water level (m)");
    SimulationHistoryOpen(O("coastal_waves_island") + "/history.json");
}
