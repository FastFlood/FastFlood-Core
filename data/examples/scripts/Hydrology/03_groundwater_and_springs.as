// Groundwater: the water table under a steep island in a steady state, where it reaches the surface (springs and wet
// valleys), and how much it drops in a dry period with half the recharge
//
// A 3D finite volume model of an aquifer below the terrain (two layers of 10 m), fed by recharge from rain. Where the
// water table would rise above the terrain it seeps out; the coast (sea level) drains the island. About a minute.
// Wells: give points with a rate (m3/day, negative for pumping) and a layer: Groundwater(..., wells: points).
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = LoadMap(D("island_dem.tif"));
    double cell = dem.CellSizeX() * dem.CellSizeX();

    // 1. the steady state: 300 mm/yr of recharge into an aquifer of 0.2 m/day conductivity; the tool gives the head (the
    //    level of the water table), its depth is the terrain minus the head
    Map head = Groundwater(dem, layers: 2, conductivity: 0.2, recharge: 300);
    Map depth = dem - head;
    Print("Water table: " + Average(depth) + " m below the surface on average");
    Print("Springs and seepage (water table at the surface): " + Total(Lt(depth, 0.05)) * cell / 10000.0 + " ha");
    DataAdd("Depth of the water table", depth, "Groundwater");
    SaveMap(depth, O("groundwater_depth.tif"));

    // 2. a dry period: half the recharge
    Map dry = dem - Groundwater(dem, layers: 2, conductivity: 0.2, recharge: 150);
    Map drop = dry - depth;
    DataAdd("Drop of the water table with half the recharge (m)", drop, "Groundwater");
    Print("With half the recharge the water table is " + Average(drop) + " m deeper on average, up to " + Maximum(drop) + " m");
    Print("Seepage areas left: " + Total(Lt(dry, 0.05)) * cell / 10000.0 + " ha");

    MapShow("Depth of the water table");
    MapLayerColors("Depth of the water table", "Water");
    MapShow("Drop of the water table with half the recharge (m)");
    MapZoomToLayer("Depth of the water table");
}
