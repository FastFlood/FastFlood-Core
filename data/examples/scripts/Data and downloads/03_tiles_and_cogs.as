// Tiles for the web and for large areas: a cloud optimized GeoTIFF of several rasters (a band each), vector PMTiles with
// a layer per file and its own zoom levels, and raster PMTiles with colors, made in the background with progress
string D(const string &in f) { return GetDir() + "/../../data/" + f; }
string O(const string &in f) { return GetDir() + "/../../output/" + f; }

void main()
{
    // one COG of the elevation, infiltration and roughness (each a band), compressed with ZSTD; staged: a tiled GeoTIFF
    // with its overviews first, then compressed in one pass (the way to build COGs of hundreds of gigabytes).
    // A tool called as a function waits until it is done; RunToolAsync runs it in the background (its parameters as
    // name=value; text), so the script can show the progress or do other work meanwhile
    uint64 run = RunToolAsync("CreateCOG","inputs=" + D("valley_dem.tif") + ";" + D("ksat.tif") + ";" + D("manning.tif") +
                              "; output=" + O("valley_bands_cog.tif") + "; separate=true; datatype=Float32; compress=ZSTD; level=12" +
                              "; predictor=floating_point; method=staged; blocksize=512; threads=ALL_CPUS");
    while(!RunDone(run))
    {
        Print(ToString(int(RunProgress(run) * 100.0)) + "%  " + RunStatus(run));
        Sleep(0.5);
    }
    if(RunState(run) != "done")
    {
        Print("The COG failed: " + RunStatus(run));
        return;
    }
    Print(COGInfo(RunResult(run)));

    // the same as one big mosaic: a folder or pattern of tiles works too, for example inputs=D:/tiles/*.tif
    // (tiling=GoogleMapsCompatible gives blocks on the tiles of web maps)

    // vector tiles: the roads from zoom 10, the buildings only from zoom 13
    CreatePMTiles(inputs: D("roads.geojson") + "|roads|10|14;" + D("buildings.geojson") + "|buildings|13|15;" + D("river.geojson") + "|water|10|15",
                  output: O("valley_vector.pmtiles"), minzoom: 10, maxzoom: 15, name: "Valley");
    AddPMTilesLayer(O("valley_vector.pmtiles"),"Valley (vector tiles)");

    // image tiles of the elevation in colors, and Terrarium heights (for terrain in web maps)
    CreateRasterPMTiles(inputs: D("valley_dem.tif") + "|10|", output: O("valley_colors.pmtiles"), render: "colors", gradient: "elevation", format: "WEBP", quality: 85);
    CreateRasterPMTiles(inputs: D("valley_dem.tif") + "|10|", output: O("valley_terrarium.pmtiles"), render: "terrarium", format: "PNG");
    AddPMTilesLayer(O("valley_colors.pmtiles"),"Valley (image tiles)");
}
