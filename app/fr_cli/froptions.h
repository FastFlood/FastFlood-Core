#ifndef FROPTIONS_H
#define FROPTIONS_H

#include "../util/cl/clargparser.h"

inline void AddCLRiskOptions(ArgParser &g_parser)
{
    g_parser.AddOption("version", "Prints the version and compilation date", 0, {}, {}, false);
    g_parser.AddOption("verbose", "Output extra debug info", 0, {}, {}, false);
    g_parser.AddOption("help", "Prints the command line options", 0, {}, {}, false);
    g_parser.AddOption("helpfull", "Prints the command line options, and descriptions of all other parameters", 0, {}, {}, false);

    // Hazard inputs
    g_parser.AddOption("i1", "First hazard intensity input (local file path or cog:<url>)", 1, {"STRING"}, {"The location of the geotiff file or cog:<url> to load for intensity data"}, false);
    g_parser.AddOption("i2", "Second intensity input", 1, {"STRING"}, {"Optional secondary intensity geotiff or cog:<url>"}, false);
    g_parser.AddOption("i3", "Third intensity input", 1, {"STRING"}, {"Optional tertiary intensity geotiff or cog:<url>"}, false);

    // Peril / Hazard type and vulnerability curve
    g_parser.AddOption("hazard", "Hazard type (e.g. fluvial, coastal, pluvial, flood)", 1, {"STRING"}, {"Hazard peril type"}, false);
    g_parser.AddOption("vulnfunc", "Vulnerability function: 'JRC' (default), 'HAZUS', or path to custom CSV", 1, {"STRING"}, {"Vulnerability curve scheme or CSV path"}, false);

    // Automated full-area risk assessment
    g_parser.AddOption("autorisk", "Automated risk evaluation with coordinates, hazard type, and intensity layer", 6,
                       {"DOUBLE", "DOUBLE", "DOUBLE", "DOUBLE", "STRING", "STRING"},
                       {"Bounding box ulx", "Bounding box uly", "Bounding box brx", "Bounding box bry", "Hazard type (e.g. coastal, fluvial, pluvial)", "Intensity layer URL or filename"}, false);

    // Elements at risk inputs: Buildings
    g_parser.AddOption("d_buildings", "Automatically download building elements at risk from global PMTiles", 0, {}, {}, false);
    g_parser.AddOption("buildings", "Path to custom elements at risk vector file (GeoJSON, GPKG, Shapefile)", 1, {"STRING"}, {"Path to buildings vector file"}, false);

    // Elements at risk inputs: Roads
    g_parser.AddOption("d_roads", "Automatically download road infrastructure from global PMTiles", 0, {}, {}, false);
    g_parser.AddOption("roads", "Path to custom road vector file (polygon or polyline)", 1, {"STRING"}, {"Path to roads vector file"}, false);

    // Elements at risk inputs: Agricultural plots
    g_parser.AddOption("d_agriplots", "Automatically download / extract agricultural land plots from OSM and ESA WorldCover", 0, {}, {}, false);
    g_parser.AddOption("agriplots", "Path to custom agricultural land plots vector file", 1, {"STRING"}, {"Path to agriplots vector file"}, false);

    // Single Property Assessment mode
    g_parser.AddOption("structure", "Building structure footprint for single property assessment (GeoJSON, GPKG)", 1, {"STRING"}, {"Path to structure vector"}, false);
    g_parser.AddOption("grounds", "Grounds / site parcel footprint for single property assessment (GeoJSON, GPKG)", 1, {"STRING"}, {"Path to grounds vector"}, false);

    // Asset unit values & parameters
    g_parser.AddOption("buildings_val", "Replacement cost value per square meter of buildings (default: 1500 EUR or 220 USD)", 1, {"DOUBLE"}, {"Value per m2"}, false);
    g_parser.AddOption("roads_val", "Value per m2 of roads (default: 120 EUR or 130 USD; polylines assumed 25m width)", 1, {"DOUBLE"}, {"Value per m2"}, false);
    g_parser.AddOption("agriplots_val", "Value per m2 of agricultural plots (default: 2.5 EUR or 2.8 USD)", 1, {"DOUBLE"}, {"Value per m2"}, false);
    g_parser.AddOption("grounds_val", "Value per m2 of grounds / site parcel (default: 40 EUR or 45 USD)", 1, {"DOUBLE"}, {"Value per m2"}, false);
    g_parser.AddOption("ffh", "First floor height above grade in meters (default: 0.3m / 1.0 ft)", 1, {"DOUBLE"}, {"Height in meters"}, false);

    // Currency / Monetary unit
    g_parser.AddOption("monunit", "Monetary currency unit: 'EUR' (default) or 'USD' / 'Dollar'", 1, {"STRING"}, {"Currency unit (EUR or USD)"}, false);

    // Impact threshold
    g_parser.AddOption("i1_impactthreshold", "Minimum value of i1 for an element to be considered impacted (default: 0.05)", 1, {"DOUBLE"}, {"Threshold value"}, false);

    // Output filenames (without extension)
    g_parser.AddOption("bout", "Building output filename (will generate .gpkg and if -pmtile also .pmtiles)", 1, {"STRING"}, {"Filename base"}, false);
    g_parser.AddOption("rout", "Roads output filename (will generate .gpkg and if -pmtile also .pmtiles)", 1, {"STRING"}, {"Filename base"}, false);
    g_parser.AddOption("aout", "Agriplots output filename (will generate .gpkg and if -pmtile also .pmtiles)", 1, {"STRING"}, {"Filename base"}, false);
    g_parser.AddOption("pout", "Population impact output filename (will generate .gpkg and if -pmtile also .pmtiles)", 1, {"STRING"}, {"Filename base"}, false);
    g_parser.AddOption("dout", "Districtwise impact output filename (will generate .gpkg and if -pmtile also .pmtiles)", 1, {"STRING"}, {"Filename base"}, false);
    g_parser.AddOption("popdataout", "Population raster output GeoTIFF", 1, {"STRING"}, {"Raster filename"}, false);
    g_parser.AddOption("report", "Loss assessment summary report output file (JSON)", 1, {"STRING"}, {"Report filename"}, false);
    g_parser.AddOption("pmtile", "Whether to output PMTiles in addition to GeoPackage files", 0, {}, {}, false);

    // Authentication and concurrency
    g_parser.AddOption("key", "API access token", 1, {"STRING"}, {"The API Access token for data access"}, false);
    g_parser.AddOption("use_key_cache", "Use cached API access token", 0, {}, {"Use cached API access token"}, false);
    g_parser.AddOption("token", "API data access token", 1, {"STRING"}, {"API Access token"}, false);
    g_parser.AddOption("cores", "Number of CPU cores to use", 1, {"INT"}, {"Core count"}, false);
}

#endif // FROPTIONS_H
