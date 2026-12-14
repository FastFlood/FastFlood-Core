// Debris flow down a valley of the steep island: the dynamic multiphase model (SimulateDebrisFlow)
//
// 3 m of debris released at the head of a valley run down it as one mixture of water and grains: the grains have
// Coulomb friction on the weight that the pore water does not carry, the water has Manning friction, and the flow picks
// up the loose bed on its way (entrainment). The frames go to the time slider. Runs on the GPU when there is one.
// About half a minute. Only the example data.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("island_dem.tif"));
    double cell = dem.CellSizeX() * dem.CellSizeX();

    // the release: the highest cell of the head of a valley in the north of the island, a disc of 60 m of 3 m deep
    int rr = 200, cc = 155;
    for(int r = 200; r < 240; r++) for(int c = 155; c < 195; c++) if(dem[r, c] > dem[rr, cc]) { rr = r; cc = c; }
    Map release = dem * 0.0;
    for(int r = rr - 3; r <= rr + 3; r++) for(int c = cc - 3; c <= cc + 3; c++)
        if((r - rr) * (r - rr) + (c - cc) * (c - cc) <= 9) release[r, c] = 3.0;
    Print("Released " + int(Total(release) * cell) + " m3 at " + int(dem[rr, cc]) + " m");

    // the run: 5 minutes, 1 m of erodible bed, frames every 15 s
    Map depth = SimulateDebrisFlow(dem, release, material: "debris flow", entrainment: 0.002, erodible_depth: 1.0,
                                   duration: 300, frames: 21, folder: O("debris_flow_island"));
    DataAdd("Debris flow: peak depth (m)", depth, "Dynamic models");
    MapShow("Debris flow: peak depth (m)");
    MapLayerColors("Debris flow: peak depth (m)", "Water");
    SaveMap(depth, O("debris_flow_peak_depth.tif"));
    Print("Reached " + int(Total(Gt(depth, 0.1)) * cell / 10000.0) + " ha, up to " + Maximum(depth) + " m deep");
    SimulationHistoryOpen(O("debris_flow_island") + "/history.json");
}
