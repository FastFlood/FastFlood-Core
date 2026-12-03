// Dynamic flood simulation: rain on the valley with the live flood model (FullFlood), followed on the map, with the
// water at moments in time, a time series and a profile, and pictures of the flood
//
// The inputs are the example maps (custom data: nothing is downloaded). Takes a minute or two.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    string dem = DataLoad(D("valley_dem.tif"),"Elevation");
    string man = DataLoad(D("manning.tif"),"Manning");
    string ksat = DataLoad(D("ksat.tif"),"Infiltration");
    MapShow(dem);
    MapLayerHillshade(dem,"grey",315,45,2);
    MapZoomToLayer(dem);

    // 60 mm/h for 45 minutes, 2 hours simulated
    bool ok = SimulationStart("SimulateFullFlood","data=custom; dem=" + dem + "; manning=" + man + "; ksat=" + ksat +
                              "; rain_intensity=60; rain_duration=0.75; simulation_time=2; no_refine=true");
    Assert(ok,"the simulation starts");
    SimulationPlay();
    SimulationShow("Water height");

    // pictures while it runs
    for(int i = 1; i <= 4; i++)
    {
        Sleep(5.0);
        MapScreenshot(O("06_flood_" + i + ".png"));
        Print("Time: " + SimulationTime() + " h");
    }
    SimulationWait(900);
    Print("Done at " + SimulationTime() + " h");

    // back in time: the water after one hour
    SimulationSeek(1.0);
    Sleep(1.0);
    MapScreenshot(O("06_flood_1h.png"));
    SimulationSeek(-1);

    // the water over time in the town, and along a line across the valley
    TimeSeries(5.769,51.400);
    MapProfile("",5.765,51.415,5.775,51.392);

    // the final maps (maximum water height, velocity, arrival time) are in the data catalog
    array<string>@ maps = DataSearch("FullFlood");
    for(uint i = 0; i < maps.length(); i++) Print("  " + maps[i]);
}
