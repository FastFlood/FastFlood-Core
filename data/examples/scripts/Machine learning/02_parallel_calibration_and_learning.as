// Parallel work, GPU kernels, calibration, ensembles and machine learning on the example valley
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

Map@ g_dem;

// a smoothed elevation per window size (runs for all sizes at the same time)
Map@ Smoothed(const string &in size) { return WindowAverage(g_dem, ParseNumber(size)); }

// the error of a simple model of "observed" heights: a * dem + b against 0.8 * dem + 5
double Error(const array<double> &in v)
{
    Map@ model = g_dem * v[0] + v[1];
    return ErrorOf(g_dem * 0.8 + 5.0, model, "rmse");
}

void main()
{
    @g_dem = LoadMap(D("valley_dem.tif"));

    // 1. parallel: four smoothings at once
    array<string> sizes = {"20", "50", "100", "200"};
    array<Map@>@ sm = ParallelMaps(Smoothed, sizes);
    DataAdd("Smoothed 200 m", sm[3], "Examples");

    // 2. a kernel on the GPU: relief and a diffusion of 100 iterations
    Print("Kernels run on: " + KernelDevice());
    array<Map@> m = {g_dem, sm[1]};
    Map@ relief = Kernel("out = dem - smooth > 2 ? 1 : (dem - smooth < -2 ? -1 : 0)", m, "dem, smooth");
    DataAdd("Relief class", relief, "Examples");
    array<Map@> h = {g_dem};
    DataAdd("Diffused elevation", Kernel("z = z + 0.2 * (z[1,0] + z[-1,0] + z[0,1] + z[0,-1] - 4 * z)", h, "z", "iterations=100"), "Examples");

    // 3. calibration: the a and b of the model above (the answer is 0.8 and 5)
    array<double>@ best = Calibrate(Error, "a=0.1..2; b=-20..20", "budget=120");
    Print("calibrated a=" + best[0] + ", b=" + best[1]);

    // 4. machine learning: where is the valley floor (below 70 m), learned from relief and infiltration
    Map@ floor = Lt(g_dem, 70.0);
    array<Map@> pred = {sm[1] - g_dem, sm[3] - g_dem, LoadMap(D("ksat.tif"))};
    Print(MLTrain("floor", "forest", pred, floor, "names=relief50,relief200,ksat; trees=100"));
    DataAdd("Chance of the valley floor", MLPredict("floor", pred), "Examples");

    // 5. a design storm for return period 100 (your own Sherman parameters; with a place: lon=..., lat=...)
    Print(DesignStorm(a: 60, b: 0.25, n: 0.75, hours: 3, step: 10));
}
