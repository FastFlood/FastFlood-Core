// Climate and other data: the climate at a place, the datasets that can be fetched, a dataset for an area
//
// Needs the internet and a FastHazard account (sign in with the account button): the climate and global data come
// from the data services of FastHazard.
void main()
{
    // the climate (monthly normals, evaporation, aridity) and the extremes of rain at a place
    Print(ClimateStats("climate",5.76,51.40));
    Print(ClimateStats("rain",5.76,51.40));

    // the datasets that can be fetched, and one of them for an area
    array<string>@ src = DataSources("elevation");
    for(uint i = 0; i < src.length() && i < 10; i++) Print("  " + src[i]);
    if(src.length() > 0)
    {
        string dem = DataFetch(src[0],Region(5.73,5.79,51.39,51.42),1024);
        MapShow(dem);
        MapZoomToLayer(dem);
    }
}
