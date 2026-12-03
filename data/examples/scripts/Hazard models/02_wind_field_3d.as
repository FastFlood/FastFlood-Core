// 3D fields: a synthetic wind field over the valley on levels above the ground (as FastWind makes), shown in the 3D field
// window with a horizontal slice, a vertical transect and volume rendering
string D(const string &in f) { return GetDir() + "/../../data/" + f; }

void main()
{
    Map dem = LoadMap(D("valley_dem.tif"));
    DataAdd("Valley elevation",dem,"Examples");

    // the wind speed grows with the height (a logarithmic profile) and is faster over the hills (speed-up on ridges)
    array<double> heights = {2.0, 5.0, 10.0, 20.0, 50.0, 100.0, 200.0};
    array<string> levels;
    Map rel = (dem - Minimum(dem)) / (Maximum(dem) - Minimum(dem));
    Map ridge = dem - WindowAverage(dem,300.0);
    for(uint i = 0; i < heights.length(); i++)
    {
        double h = heights[i];
        double profile = log(h / 0.1) / log(10.0 / 0.1);
        // the effect of the terrain fades with the height
        double fade = exp(-h / 80.0);
        Map speed = 6.0 * profile * (1.0 + 0.5 * rel * fade) + ridge * 0.15 * fade;
        string name = "Wind speed " + h + " m";
        DataAdd(name,speed,"Examples");
        levels.InsertLast(name);
    }

    // the field: the maps of the levels with their heights above the ground
    Field3DShow(levels,heights,"Valley elevation","Wind speed (m/s)",true);
    Field3DView("slice=2; transect=x:0.5; volume=off; colors=Turbo");
    Print("The 3D field window is open: rotate with the mouse, try the volume rendering");
}
