// A live multi-hazard model driven from the script (experimental): start it, run it on minute by minute, and act on it
// while it runs: release a slope, drop boulders, add a bridge pier, change the rain and the wind, breach a barrier
//
// Experimental::SimulationStart sets up the model and gives its id; Experimental::SimulationRun runs it on and returns
// the events (slopes that fail, trees that fall, wind updates); the other Experimental::Simulation... functions act on
// it or read it. The depth is shown live on the map. 40 m cells of the island lidar. About two minutes.
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    Map dem = ResampleCascadeAvg(LoadMap(D("island_dem.tif")), 2);
    string id = Experimental::SimulationStart(dem, "landslides,bodies", 60, soil_depth: 1.0, cohesion: 4000, wetness: 0.6, infiltration: 60);
    Print("Model " + id + " started: 60 mm/h of rain");

    // the highest point of the northern ridges, and a valley below it (map coordinates)
    int rr = 100, cc = 78;
    for(int r = 100; r < 120; r++) for(int c = 78; c < 98; c++) if(dem[r, c] > dem[rr, cc]) { rr = r; cc = c; }
    double cell = dem.CellSizeX();
    double x = dem.West() + (cc + 0.5) * cell, y = dem.North() - (rr + 0.5) * cell;

    for(int minute = 1; minute <= 20; minute++)
    {
        string events = Experimental::SimulationRun(id, minute * 60);
        if(events.findFirst("\n") < int(events.length()) - 1) Print(events);
        MapLive("Flow depth (live)", Experimental::SimulationField(id, "depth"));
        if(minute == 3)
        {
            double v = parseFloat(Experimental::SimulationRelease(id, x, y, 60, 2.0, 0.6));
            Print("Released a slope: " + int(v) + " m3");
            for(int k = 0; k < 5; k++)
                Experimental::SimulationAddBoulder(id, x + 30 * (k - 2), y, 1.5);
        }
        if(minute == 5)
        {
            // a bridge pier where the flow has been deepest (the deepest cell outside the released area and the sea)
            Map d = Experimental::SimulationField(id, "max_depth");
            Map rel = Experimental::SimulationField(id, "released");
            Map off = IsMV(d);
            int br = -1, bc = -1;
            double best = 0.0;
            for(int r = 0; r < d.Rows(); r++) for(int c = 0; c < d.Cols(); c++)
                if(off[r, c] < 0.5 && rel[r, c] <= 0.0 && d[r, c] > best) { best = d[r, c]; br = r; bc = c; }
            if(br < 0) { br = rr; bc = cc; }
            double px = dem.West() + (bc + 0.5) * cell, py = dem.North() - (br + 0.5) * cell;
            Experimental::SimulationAddStructure(id, "pier", px, py, 8, 2, 0, dem[br, bc] - 1.0, dem[br, bc] + 10.0);
            Print("A bridge pier at " + int(px) + ", " + int(py) + " in " + d[br, bc] + " m of flow");
        }
        if(minute == 8) { Experimental::SimulationSetRain(id, 150); Print("Heavier rain: 150 mm/h"); }
        if(minute == 12) Experimental::SimulationSetWind(id, 30, 250);
    }
    DataAdd("Live model: peak depth (m)", Experimental::SimulationField(id, "max_depth"), "Dynamic models");
    DataAdd("Live model: soil that failed (m)", Experimental::SimulationField(id, "released"), "Dynamic models");
    MapShow("Live model: peak depth (m)");
    Print("Forces on the structures (name; peak flow force N; now; peak impact N; impulse N s; bodies; jam m3; blocked):");
    Print(Experimental::SimulationImpacts(id));
    Experimental::SimulationBodyPaths(id, O("live_model_bodies.geojson"));
    Print("All events:\n" + Experimental::SimulationEvents(id));
    Experimental::SimulationStop(id);
}
