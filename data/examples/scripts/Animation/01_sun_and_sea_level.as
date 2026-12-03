// Animations: the sun and the shadows over the island during a summer day (the AnimatedShading tool), and your own
// animation of a rising sea with eased keyframes (the Animation framework), both opened in the time slider
//
// An Animation is a folder of frames (one GeoTIFF per layer and frame) and an index (history.json) that the time
// slider of the map opens, like the results of a simulation. Frames can be added one by one (AddMap, AddFrame) or
// made in parallel from a function of the time (Render).
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

Map g_dem;
Animation@ g_sea;

// one frame of the sea: the water depth on the land below the sea level at time t (hours)
array<Map@>@ SeaFrame(double t)
{
    double level = g_sea.Value("level", t);
    Map depth = Where(Lt(g_dem, level), level - g_dem, 0.0);
    return {depth};
}

void main()
{
    g_dem = LoadMap(D("island_dem.tif"));

    // 1. the sun from 5 to 21 h on the longest day: hillshade and cast shadows, 33 frames
    AnimatedShading(g_dem, date: "2026-06-21", start: 5, end: 21, frames: 33, mode: "both", folder: O("island_sun"));
    Print("Sun and shadows: " + O("island_sun"));

    // 2. a rising sea over 10 "hours" of animation: slow at first, fast in the middle, slow at the end (in_out), up to
    //    40 m (keyframes on a track; Value gives the eased value at any time)
    @g_sea = Animation(O("island_sea"), 0.0, 10.0, 41);
    g_sea.Key("level", 0.0, 0.0, "in_out");
    g_sea.Key("level", 10.0, 40.0);
    g_sea.SetLayers("sea");
    int made = g_sea.Render(SeaFrame);       // the frames in parallel
    string index = g_sea.Save();
    Print(made + " frames of the sea: " + index);

    // 3. open the sea in the time slider (drag it, or press play); the sun is opened the same way:
    //    SimulationHistoryOpen(O("island_sun") + "/history.json")
    DataAdd("Island", g_dem);
    MapShow("Island");
    MapLayerHillshade("Island", "grey", 315, 45, 2);
    SimulationHistoryOpen(index);
}
