// Downloading data for an area or a place: the datasets of FastHazard (elevation, land use, soils, rain, population),
// values at a point, satellite images from STAC catalogs, a cloud optimized GeoTIFF from any address, the ECMWF
// weather forecast, and text from a web API
//
// Needs the internet; the datasets of FastHazard and the forecast need a FastHazard account. Every part is tried on its
// own, so a part that fails (no account, a service down) does not stop the rest. Change AREA to your own place.
string O(const string &in f) { return GetDir() + "/../../output/downloads/" + f; }

Region AREA(5.73, 5.79, 51.39, 51.42);
const double LON = 5.76;
const double LAT = 51.40;

void main()
{
    // 1. the datasets of FastHazard: search them, read about one, fetch it for the area (1024 cells across at most)
    try
    {
        array<string>@ src = DataSources("land");
        for(uint i = 0; i < src.length() && i < 8; i++) Print("  dataset: " + src[i]);
        if(src.length() > 0)
        {
            Print(DataSourceInfo(src[0]));
            string lc = DataFetch(src[0], AREA, 1024);
            DataSave(lc, O("land_cover.tif"));
            MapShow(lc);
        }
        string dem = DataFetch(DataSources("elevation")[0], AREA, 1024);
        DataSave(dem, O("elevation.tif"));
    }
    catch
    {
        Print("The datasets of FastHazard could not be fetched (account?)");
    }

    // 2. values at a point: all bands of a dataset (for example the rain of several return periods)
    try
    {
        array<string>@ found = DataSources("rain");
        for(uint k = 0; k < found.length(); k++)
        {
            if(found[k].findFirst("rain") != 0) continue;
            array<double>@ v = DataSourceValues(found[k], LON, LAT);
            string s;
            for(uint i = 0; i < v.length(); i++) s += (i > 0 ? ", " : "") + v[i];
            Print(found[k] + " at the point: " + s);
        }
        Print(ClimateStats("climate", LON, LAT));
    }
    catch
    {
        Print("No values at the point");
    }

    // 3. satellite images: Sentinel-2 of a summer from the Planetary Computer (no account), the least cloudy scene,
    //    its red, near infrared and true colour read for the area only
    try
    {
        array<string>@ items = StacSearch("planetary-computer", "sentinel-2-l2a", AREA, "2024-06-01/2024-08-31", "cloud=10; limit=20");
        Print(items.length() + " Sentinel-2 scenes with less than 10 % cloud");
        if(items.length() > 0)
        {
            Print(StacItemInfo(items[0]));
            string red = StacLoad(items[0], "B04", AREA, "name=S2 red");
            string nir = StacLoad(items[0], "B08", AREA, "name=S2 nir");
            StacLoad(items[0], "visual", AREA, "name=S2 true colour");
            Map ndvi = VegetationIndex("ndvi", red: DataMap(red), nir: DataMap(nir));
            SaveMap(ndvi, O("ndvi.tif"));
            DataAdd("NDVI (Sentinel-2)", ndvi);
            MapShow("NDVI (Sentinel-2)");
        }
    }
    catch
    {
        Print("No satellite images (internet?)");
    }

    // 4. any cloud optimized GeoTIFF on the web: only the part of the area is read (here the Copernicus 30 m elevation
    //    tile on AWS open data)
    try
    {
        string url = "https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N51_00_E005_00_DEM/Copernicus_DSM_COG_10_N51_00_E005_00_DEM.tif";
        string cop = CogFetch(url, AREA, 1024);
        DataSave(cop, O("copernicus_dem.tif"));
        Print("Copernicus DEM: " + Minimum(DataMap(cop)) + " to " + Maximum(DataMap(cop)) + " m");
    }
    catch
    {
        Print("The cloud geotiff could not be read");
    }

    // 5. the ECMWF forecast: the latest run, and the wind speed and rain on the grid of a map for the next 3 days
    try
    {
        string run = ForecastLatest();
        Print("Latest forecast: " + run + " (" + ForecastSource() + ")");
        Map grid = LoadMap(GetDir() + "/../../data/valley_dem.tif");
        Map wind = ForecastMap(grid, "speed", 24, run);
        Print("Wind speed after 24 hours: " + Average(wind) + " m/s");
        ForecastMaps(grid, variable: "rain_acc", hours: "0-72:6", folder: O("forecast"));
    }
    catch
    {
        Print("No forecast (account?)");
    }

    // 6. text from a web API: a JSON weather forecast of Open-Meteo for the point
    try
    {
        string json = DownloadText("https://api.open-meteo.com/v1/forecast?latitude=" + LAT + "&longitude=" + LON + "&hourly=precipitation&forecast_days=2");
        Print("Open-Meteo: " + json.substr(0, 300) + " ...");
    }
    catch
    {
        Print("The web API could not be reached");
    }
    MapZoom(AREA);
}
