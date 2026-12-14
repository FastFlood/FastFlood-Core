// A mudflow from the hills into the valley town: an inflow hydrograph of mud where the river enters the valley
// (SimulateDebrisFlow with an inflow, material mudflow)
//
// The example valley (synthetic, 10 m cells): 200 m3/s of mud at its peak for 10 minutes where the river enters from
// the west, over 20 minutes. Compare with a flood of clear water (material water): the mud, held by the friction of its
// grains on the gentle valley floor, piles up near where it enters, while the water spreads over the floodplain. About
// three minutes.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));
    // where the river enters: the lowest cell of the column 200 m from the west edge
    int cin = 20, rin = 0;
    for(int r = 0; r < dem.Rows(); r++) if(dem[r, cin] < dem[rin, cin]) rin = r;
    double x = dem.West() + (cin + 0.5) * dem.CellSizeX(), y = dem.North() - (rin + 0.5) * dem.CellSizeX();
    Map none = dem * 0.0;
    Map mud = SimulateDebrisFlow(dem, none, material: "mudflow", inflow_x: x, inflow_y: y, inflow_peak: 200, inflow_duration: 600,
                                 duration: 1200, frames: 25, folder: O("mudflow_valley"));
    Map water = SimulateDebrisFlow(dem, none, material: "water", inflow_x: x, inflow_y: y, inflow_peak: 200, inflow_duration: 600,
                                   duration: 1200, frames: 0);
    DataAdd("Mudflow: peak depth (m)", mud, "Dynamic models");
    DataAdd("Clear water: peak depth (m)", water, "Dynamic models");
    MapShow("Mudflow: peak depth (m)");
    double ha = dem.CellSizeX() * dem.CellSizeX() / 10000.0;
    Print("Reached (> 10 cm): mud " + int(Total(Gt(mud, 0.1)) * ha) + " ha, clear water " + int(Total(Gt(water, 0.1)) * ha) + " ha");
    SimulationHistoryOpen(O("mudflow_valley") + "/history.json");
}
