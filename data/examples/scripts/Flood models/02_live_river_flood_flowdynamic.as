// Live flood model with FlowDynamic: a river flood wave from your own fluctuating inflow, shown on the map step by step
//
// The full dynamic (shallow water) equations of FlowDynamic, called step by step from the script: you decide what goes
// in and out every step. Here a flood hydrograph with a fluctuation and random bursts flows into the river where it
// enters the valley. Every minute the water depth on the map and the hydrograph chart are updated (MapLive and
// ChartShow); at the end the maximum depth and velocity are kept, and the run opens in the time slider (Animation).
//
// Takes about a minute and a half (20 m cells; set CELLS to 1 for the 10 m cells: four times the cells, about 8 times slower).
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

const int CELLS = 2;              // cells of the 10 m example grid per cell of the model
const double DT = 10.0;           // seconds per step (FlowDynamic takes smaller steps inside when it must)
const double DURATION = 5400.0;   // seconds simulated
const double SHOW_EVERY = 60.0;   // seconds between updates of the map and the chart

// the inflow (m3/s) at time t (s): a base flow, a flood wave peaking after 20 minutes, a fluctuation with a period
// of 8 minutes and random bursts (change this function to make your own boundary condition)
uint g_seed = 12345;
double Random()
{
    g_seed = g_seed * 1664525 + 1013904223;
    return double(g_seed % 100000) / 100000.0;
}
double Inflow(double t)
{
    double wave = 120.0 * exp(-0.5 * pow((t - 1200.0) / 420.0, 2));
    double fluctuation = 10.0 * sin(2.0 * 3.14159265 * t / 480.0);
    double burst = Random() < 0.02 ? 40.0 * Random() : 0.0;
    return max(0.0, 15.0 + wave + fluctuation + burst);
}

void main()
{
    // the terrain and the roughness (coarser cells: averaged)
    Map dem = ResampleCascadeAvg(LoadMap(D("valley_dem.tif")), CELLS);
    Map n = ResampleCascadeAvg(LoadMap(D("manning.tif")), CELLS);
    double area = dem.CellSizeX() * dem.CellSizeX();

    // where the river enters (the lowest cell of a column 200 m from the west edge, so the water does not run out of
    // the map on the upstream side) and a cross section 1 km downstream
    // where the discharge is measured
    int cin = 20 / CELLS;
    int rin = 0;
    for(int r = 0; r < dem.Rows(); r++) if(dem[r, cin] < dem[rin, cin]) rin = r;
    int cdown = cin + 1000 / int(dem.CellSizeX());
    Print("Inflow at row " + rin + ", column " + cin + "; discharge measured in column " + cdown);

    // a closed boundary upstream: the cells west of the inflow become a wall, so the flood wave does not run back out
    // of the map (the edges of FlowDynamic are open: water that reaches them leaves)
    for(int r = 0; r < dem.Rows(); r++) for(int c = 0; c < cin; c++) dem[r, c] = dem[r, c] + 20.0;

    // the state: water depth (m) and velocities (m/s), all dry
    Map h = dem * 0.0;
    Map vx = dem * 0.0;
    Map vy = dem * 0.0;
    Map hmax = dem * 0.0;
    Map vmax = dem * 0.0;

    Animation@ anim = Animation(O("live_flowdynamic"), 0.0, DURATION / 3600.0, int(DURATION / SHOW_EVERY) + 1);
    string csv = "time (min),inflow (m3/s),1 km downstream (m3/s)\n";
    array<double> tmin, qin, qout;
    double vin = 0.0;
    double next_show = 0.0;
    for(double t = 0.0; t <= DURATION; t += DT)
    {
        // the boundary condition: the inflow volume of this step into the inflow cell
        double q = Inflow(t);
        h[rin, cin] = h[rin, cin] + q * DT / area;
        vin += q * DT;

        // one step of the shallow water equations
        array<Map>@ s = FlowDynamic(dem, n, h, vx, vy, DT);
        h = s[0];
        vx = s[1];
        vy = s[2];

        // the maxima
        Map v = (vx * vx + vy * vy) ^ 0.5;
        hmax = Where(Gt(h, hmax), h, hmax);
        vmax = Where(Gt(v, vmax), v, vmax);

        if(t >= next_show)
        {
            next_show += SHOW_EVERY;
            double qo = 0.0;
            for(int r = 0; r < dem.Rows(); r++) qo += h[r, cdown] * vx[r, cdown] * dem.CellSizeX();
            csv += (t / 60.0) + "," + q + "," + qo + "\n";
            tmin.InsertLast(t / 60.0);
            qin.InsertLast(q);
            qout.InsertLast(qo);
            MapLive("Water depth (live)", h);
            ChartShow("Live hydrograph", csv, "xlabel=time (min);ylabel=discharge (m3/s)");
            anim.AddMap(t / 3600.0, "depth", h);
            Print("t = " + int(t / 60.0) + " min: inflow " + int(q) + " m3/s, 1 km downstream " + int(qo) + " m3/s, water on the map " + int(Total(h) * area) + " of " + int(vin) + " m3");
        }
    }

    // the results: kept in the data catalog, a picture of the hydrograph, and the run in the time slider
    DataAdd("FlowDynamic maximum depth", hmax, "Examples");
    DataAdd("FlowDynamic maximum velocity", vmax, "Examples");
    MapShow("FlowDynamic maximum depth");
    MapLayerColors("FlowDynamic maximum depth", "Water");
    ChartSave("Live hydrograph", O("flowdynamic_hydrograph.png"));
    Table@ hydrograph = Table();
    hydrograph.AddColumn("time_min", tmin);
    hydrograph.AddColumn("inflow_m3s", qin);
    hydrograph.AddColumn("downstream_m3s", qout);
    SaveTable(hydrograph, O("flowdynamic_hydrograph.csv"));
    string index = anim.Save();
    SimulationHistoryOpen(index);
    Print("Flooded (> 10 cm): " + int(Total(Gt(hmax, 0.1)) * area / 10000.0) + " ha; the frames are in " + index);
}
