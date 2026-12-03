// Hazard models: the models and their options, and an automatic run of a flood and a wind model for an area
//
// Needs the internet and a FastHazard account: the automatic workflow downloads elevation, land use, soils and the
// design events. Takes a few minutes per model.
void main()
{
    array<string>@ models = HazardModels();
    for(uint i = 0; i < models.length(); i++) Print("Model: " + models[i]);
    Print(HazardOptions("flood"));

    Region area(5.74,5.78,51.39,51.41);
    array<string>@ flood = RunHazard("flood",area,"flashflood","medium",100);
    for(uint i = 0; i < flood.length(); i++) Print("Flood output: " + flood[i]);

    array<string>@ wind = RunHazard("wind",area,"","medium",50);
    for(uint i = 0; i < wind.length(); i++) Print("Wind output: " + wind[i]);
    MapZoom(area);
}
