// Tsunamis: the earthquake of a return period for a place, and the sea floor and first sea surface of an earthquake
// off the island of the examples; with an account and the internet, the whole run for an area
//
// TsunamiScenario and TsunamiSource run offline in a second. RunHazard("tsunami", ...) downloads the elevation and the
// bathymetry (ETOPO 2022) and runs FastTsunami: a few minutes.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }

void main()
{
    // the earthquake of 500 years for Sendai: the zone, the magnitude, the fault
    uint64 s = RunToolAsync("TsunamiScenario","lon=141.0; lat=38.3; return_period=500");
    RunWait(s);
    Print(RunResult(s));
    // a Mw 8 thrust 20 km west of the island (UTM 20N, about 61.31 W 15.28 N): the movement of the sea floor and the
    // first sea surface, with a sea of 80 m where the elevation has no value
    Map dem = LoadMap(D("island_dem.tif"));
    DataAdd("Island (m)", dem, "Tsunami");
    uint64 q = RunToolAsync("TsunamiSource","dem=Island (m); lon=-61.49; lat=15.28; mw=8.0; strike=0; dip=15; depth=15; sea_depth=80");
    RunWait(q);
    Print(RunResult(q));
    // the whole run for an area of the coast of Sendai, the tsunami of 500 years (needs an account)
    // Region area(140.90,141.05,38.15,38.30);
    // array<string>@ t = RunHazard("tsunami",area,"","low",500);
    // for(uint i = 0; i < t.length(); i++) Print("Tsunami output: " + t[i]);
}
