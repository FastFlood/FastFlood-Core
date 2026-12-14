// The registration of the tools of fhtiletools.h: compiled once here, not again in every file that includes the header.
#include "../algorithms/rasteralgorithms/derivatives.h"
#include "../algorithms/rasteralgorithms/distancefield.h"
#include "../common/registry/toolregistry.h"
#include "../common/registry/clitools.h"
#include "fhdatasources.h"
#include "fhtiletools.h"
#include "../io/datasetstructure.h"

void FHRegisterTileTools()
{
    using namespace fhtiles;
    auto add = [](ToolInfo t, std::function<bool(ToolContext &)> run)
    {
        if(GetToolRegistry().Find(t.id) != nullptr) return;
        t.origin = "C++";
        t.run = [run](ToolContext & ctx) -> bool
        {
            try
            {
                return run(ctx);
            }catch(const std::exception & e)
            {
                ctx.error = e.what();
            }catch(...)
            {
                ctx.error = "The tool failed";
            }
            return false;
        };
        GetToolRegistry().Register(t);
    };
    const std::string cat = "Tiles/Export";
    const std::vector<std::string> resamplings = {"nearest","bilinear","cubic","cubicspline","lanczos","average","mode"};

    // --- cloud optimized GeoTIFF --------------------------------------------------------------------------------------
    {
        ToolInfo t;
        t.id = "CreateCOG";
        t.name = "Create a cloud optimized GeoTIFF";
        t.category = cat;
        t.description = "One cloud optimized GeoTIFF (COG) of many rasters: a mosaic of the tiles of a large area at full resolution (or each input as a band), of any size (BigTIFF, hundreds of gigabytes), with progress. Inputs: files, folders, patterns (folder/*.tif) or data, separated by ; or new lines. 'staged' first writes a tiled GeoTIFF with its overviews (stage_compress, NONE by default: quick) and then compresses it into the COG; 'direct' writes the COG in one go.";
        t.keywords = {"cog","cloud optimized","geotiff","mosaic","merge","tiles","export","bigtiff","compression","overviews"};
        t.params.push_back(ParamText("inputs","Files, folders, patterns or data (; or new lines)",""));
        t.params.push_back(ParamFile("output","The COG file to write","tif",true));
        t.params.push_back(ParamChoice("compress","Compression",{"DEFLATE","ZSTD","LZW","LERC","LERC_DEFLATE","LERC_ZSTD","WEBP","JPEG","NONE"},"DEFLATE"));
        t.params.push_back(ParamInteger("level","Compression level (-1: the default of the method; DEFLATE 1-12, ZSTD 1-22, WEBP/JPEG quality 1-100)",-1,-1,100));
        t.params.push_back(ParamChoice("predictor","Predictor (better compression of smooth data; auto: floating point for float data)",{"auto","none","horizontal","floating_point"},"auto"));
        t.params.push_back(ParamInteger("blocksize","The size of the internal tiles (cells)",512,128,4096));
        t.params.push_back(ParamChoice("tiling","Tiling scheme: as the data, or Google Maps compatible (web mercator, tiles of zoom levels; the data is warped)",{"as the data","GoogleMapsCompatible"},"as the data"));
        t.params.push_back(Param("crs","A coordinate system to warp to (empty: as the data)",""));
        t.params.back().type = ParamType::Projection;
        t.params.back().optional = true;
        t.params.push_back(ParamChoice("resampling","Resampling when warping or changing the resolution",resamplings,"bilinear"));
        t.params.push_back(ParamNumber("resolution","Cell size of the output (0: the finest of the inputs)",0.0,0.0));
        t.params.push_back(ParamChoice("overviews","Overviews (lower resolutions for zoomed out views)",{"auto","none"},"auto"));
        t.params.push_back(ParamChoice("overview_resampling","Resampling of the overviews",{"average","nearest","bilinear","cubic","mode","rms"},"average"));
        t.params.push_back(ParamChoice("overview_compress","Compression of the overviews",{"same","DEFLATE","ZSTD","LZW","WEBP","JPEG","NONE"},"same"));
        t.params.push_back(ParamBool("separate","Every input is a band (instead of a mosaic)",false));
        t.params.push_back(ParamText("bands","The bands to keep, in order (for example 1,2,3; empty: all)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamChoice("datatype","Data type of the output",{"keep","Byte","UInt16","Int16","UInt32","Int32","Float32","Float64"},"keep"));
        t.params.push_back(ParamText("nodata","No data value (empty: as the data)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamChoice("method","direct: the COG in one go; staged: a tiled GeoTIFF with overviews first, then compressed",{"direct","staged"},"direct"));
        t.params.push_back(ParamChoice("stage_compress","Compression of the staged GeoTIFF",{"NONE","LZW","DEFLATE","ZSTD"},"NONE"));
        t.params.push_back(ParamChoice("bigtiff","BigTIFF (needed above 4 GB)",{"IF_SAFER","YES","NO"},"IF_SAFER"));
        t.params.push_back(ParamText("threads","Threads for compression (ALL_CPUS or a number)","ALL_CPUS"));
        add(t,[](ToolContext & ctx) -> bool
        {
            auto start = std::chrono::steady_clock::now();
            std::vector<std::string> files, temps;
            std::string err;
            for(const std::string & in : Split(ctx.args.GetText("inputs","")))
            {
                if(!ResolveInput(in,true,files,temps,err)) { ctx.error = err; RemoveFiles(temps); return false; }
            }
            std::string out = ctx.args.GetText("output","");
            if(files.empty() || out.empty()) { ctx.error = "Give inputs and an output file"; RemoveFiles(temps); return false; }
            std::error_code ec;
            fs::create_directories(fs::path(out).parent_path(),ec);
            ctx.Log(std::to_string(files.size()) + " input file(s)");
            std::string vrt = out + ".inputs.vrt";
            std::string src = Mosaic(files,ctx.args.GetBool("separate",false),vrt,err,&ctx);
            if(src.empty()) { ctx.error = err; RemoveFiles(temps); return false; }
            if(src == vrt) temps.push_back(vrt);
            std::string compress = ctx.args.GetText("compress","DEFLATE");
            int level = (int)(ctx.args.GetNumber("level",-1));
            std::string predictor = ctx.args.GetText("predictor","auto");
            std::string block = std::to_string((int)(ctx.args.GetNumber("blocksize",512)));
            std::string tiling = ctx.args.GetText("tiling","as the data");
            std::string crs = Trim(ctx.args.GetText("crs",""));
            std::string resampling = ctx.args.GetText("resampling","bilinear");
            double res = ctx.args.GetNumber("resolution",0.0);
            std::string ovr = ctx.args.GetText("overviews","auto");
            std::string ovr_res = ctx.args.GetText("overview_resampling","average");
            std::string ovr_comp = ctx.args.GetText("overview_compress","same");
            std::string bands = Trim(ctx.args.GetText("bands",""));
            std::string dtype = ctx.args.GetText("datatype","keep");
            std::string nodata = Trim(ctx.args.GetText("nodata",""));
            std::string method = ctx.args.GetText("method","direct");
            std::string threads = ctx.args.GetText("threads","ALL_CPUS");
            std::string bigtiff = ctx.args.GetText("bigtiff","IF_SAFER");
            bool warp = !crs.empty() || tiling == "GoogleMapsCompatible";
            //the options of gdal_translate that are the same for both methods: bands, type, no data, resolution
            auto common = [&](Args & a)
            {
                for(const std::string & b : Split(bands,',')) a.Add("-b",b);
                if(dtype != "keep") a.Add("-ot",dtype);
                if(!nodata.empty()) a.Add("-a_nodata",nodata);
                if(res > 0.0 && !warp) { a.Add("-tr",std::to_string(res)); a.Add(std::to_string(res)); a.Add("-r",resampling); }
            };
            auto cog_options = [&](Args & a, bool use_existing)
            {
                a.Add("-of","COG");
                a.Co("COMPRESS",compress);
                if(level >= 0)
                {
                    if(compress == "WEBP" || compress == "JPEG") a.Co("QUALITY",std::to_string(level));
                    else if(compress != "NONE" && compress.rfind("LERC",0) != 0) a.Co("LEVEL",std::to_string(level));
                }
                if(predictor == "horizontal") a.Co("PREDICTOR","STANDARD");
                else if(predictor == "floating_point") a.Co("PREDICTOR","FLOATING_POINT");
                else if(predictor == "auto" && compress != "NONE" && compress != "WEBP" && compress != "JPEG" && compress.rfind("LERC",0) != 0) a.Co("PREDICTOR","YES");
                a.Co("BLOCKSIZE",block);
                a.Co("BIGTIFF",bigtiff);
                a.Co("NUM_THREADS",threads);
                a.Co("RESAMPLING",resampling);
                a.Co("OVERVIEW_RESAMPLING",ovr_res);
                if(ovr_comp != "same") a.Co("OVERVIEW_COMPRESS",ovr_comp);
                a.Co("OVERVIEWS",ovr == "none"? "NONE" : (use_existing? "FORCE_USE_EXISTING" : "AUTO"));
                if(tiling == "GoogleMapsCompatible") a.Co("TILING_SCHEME","GoogleMapsCompatible");
                if(!crs.empty()) a.Co("TARGET_SRS",crs);
                if(res > 0.0 && warp) a.Co("RES",std::to_string(res));
                a.Co("STATISTICS","YES");
            };
            auto translate = [&](const std::string & from, const std::string & to, Args & a, Progress & pr) -> bool
            {
                std::vector<char *> argv = a.Argv();
                GDALTranslateOptions * o = GDALTranslateOptionsNew(argv.data(),nullptr);
                if(o == nullptr) { err = std::string("Wrong options: ") + CPLGetLastErrorMsg(); return false; }
                GDALTranslateOptionsSetProgress(o,ProgressFn,&pr);
                GDALDatasetH in = GDALOpenEx(from.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                if(in == nullptr) { GDALTranslateOptionsFree(o); err = "Could not open " + from; return false; }
                int usage = 0;
                GDALDatasetH r = GDALTranslate(to.c_str(),in,o,&usage);
                GDALTranslateOptionsFree(o);
                // the output first: a VRT that is written reads from the input until it is closed
                if(r == nullptr) { GDALClose(in); err = ctx.Cancelled()? std::string("Cancelled") : std::string("Writing failed: ") + CPLGetLastErrorMsg(); return false; }
                GDALClose(r);
                GDALClose(in);
                return true;
            };
            bool ok = false;
            if(method == "staged")
            {
                //1. a tiled GeoTIFF (quick, by default uncompressed)
                std::string stage = out + ".stage.tif";
                Args a;
                a.Add("-of","GTiff");
                common(a);
                a.Co("TILED","YES");
                a.Co("BLOCKXSIZE",block);
                a.Co("BLOCKYSIZE",block);
                a.Co("BIGTIFF","YES");
                a.Co("COMPRESS",ctx.args.GetText("stage_compress","NONE"));
                a.Co("NUM_THREADS",threads);
                Progress p1{&ctx,0.02,0.45,"Writing the tiled GeoTIFF"};
                ok = translate(src,stage,a,p1);
                //2. its overviews
                if(ok && ovr != "none" && !warp)
                {
                    GDALDatasetH sd = GDALOpenEx(stage.c_str(),GDAL_OF_RASTER | GDAL_OF_UPDATE,nullptr,nullptr,nullptr);
                    if(sd != nullptr)
                    {
                        GDALDataset * d = GDALDataset::FromHandle(sd);
                        std::vector<int> levels;
                        int b = std::stoi(block);
                        for(int f = 2; d->GetRasterXSize() / f >= b || d->GetRasterYSize() / f >= b; f *= 2) levels.push_back(f);
                        Progress p2{&ctx,0.45,0.70,"Overviews"};
                        CPLSetConfigOption("GDAL_NUM_THREADS",threads.c_str());
                        if(!levels.empty() && GDALBuildOverviews(sd,ovr_res.c_str(),(int)(levels.size()),levels.data(),0,nullptr,ProgressFn,&p2) != CE_None)
                        {
                            ok = false;
                            err = ctx.Cancelled()? std::string("Cancelled") : std::string("Overviews failed: ") + CPLGetLastErrorMsg();
                        }
                        CPLSetConfigOption("GDAL_NUM_THREADS",nullptr);
                        GDALClose(sd);
                    }
                }
                //3. compressed into the COG (the overviews of the stage are used)
                if(ok)
                {
                    Args c;
                    cog_options(c,ovr != "none" && !warp);
                    Progress p3{&ctx,0.70,1.0,"Compressing into the COG"};
                    ok = translate(stage,out,c,p3);
                }
                temps.push_back(stage);
                temps.push_back(stage + ".ovr");
            }else
            {
                Args a;
                common(a);
                cog_options(a,false);
                Progress p{&ctx,0.02,1.0,"Writing the COG"};
                ok = translate(src,out,a,p);
            }
            RemoveFiles(temps);
            if(!ok) { ctx.error = err; std::remove(out.c_str()); return false; }
            double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
            ctx.Log(CogInfo(out));
            ctx.Log("Done in " + std::to_string((int)(secs)) + " s");
            ctx.result_text = out;
            return true;
        });
    }
    {
        ToolInfo t;
        t.id = "COGInfo";
        t.name = "Information of a COG";
        t.category = cat;
        t.description = "The layout (COG or not), size, bands, data type, compression, blocks, overviews, cell size and coordinate system of a GeoTIFF.";
        t.keywords = {"cog","info","geotiff","validate","layout"};
        t.params.push_back(ParamFile("file","The GeoTIFF","tif",false));
        add(t,[](ToolContext & ctx) -> bool
        {
            ctx.result_text = CogInfo(ctx.args.GetText("file",""));
            ctx.Log(ctx.result_text);
            return true;
        });
    }

    {
        ToolInfo t;
        t.id = "DataStructure";
        t.name = "Structure of a data file";
        t.category = "Data/Files";
        t.description = "What is inside a data file, without reading its data: of NetCDF, HDF5, GRIB, Zarr and the other multidimensional formats the groups with their variables (type, unit, missing value, coordinate system), dimensions (size, and the range and step of their coordinates, such as the first and last time) and attributes; of other rasters the bands and subdatasets; of vector files the layers with their fields and number of features. In the interface also by a right click on a file in Files (Explore the structure).";
        t.keywords = {"netcdf","hdf5","hdf","grib","zarr","variables","dimensions","attributes","metadata","structure","info","subdatasets","ncdump","gdalinfo"};
        t.params.push_back(ParamFile("file","The file","nc;nc4;h5;hdf;hdf5;he5;grib;grb;grb2;grib2;zarr;tif;tiff;vrt;gpkg",false));
        add(t,[](ToolContext & ctx) -> bool
        {
            std::string err;
            DSNode n = DatasetStructure(ctx.args.GetText("file",""),err);
            if(!err.empty())
            {
                ctx.error = err;
                return false;
            }
            std::ostringstream o;
            DatasetStructureText(n,o);
            ctx.result_text = o.str();
            ctx.Log(ctx.result_text);
            return true;
        });
    }

    // --- vector PMTiles -----------------------------------------------------------------------------------------------
    {
        ToolInfo t;
        t.id = "CreatePMTiles";
        t.name = "Create vector PMTiles";
        t.category = cat;
        t.description = "Vector tiles (Mapbox Vector Tiles) in one PMTiles archive. Every input is 'file or data | layer name | minzoom | maxzoom' (the last three optional): the same layer name with other files for other zoom ranges makes a layer that is generalized at low zooms and detailed at high zooms. The archive works in web maps (MapLibre, OpenLayers, Leaflet) and in FastHazard.";
        t.keywords = {"pmtiles","vector tiles","mvt","tiles","web map","export","mbtiles"};
        t.params.push_back(ParamText("inputs","Inputs: file | layer | minzoom | maxzoom; ... (or new lines)",""));
        t.params.push_back(ParamFile("output","The PMTiles file to write","pmtiles",true));
        t.params.push_back(ParamInteger("minzoom","The lowest zoom level",0,0,24));
        t.params.push_back(ParamInteger("maxzoom","The highest zoom level",14,0,24));
        t.params.push_back(ParamText("name","Name of the tile set","FastHazard"));
        t.params.push_back(ParamText("description","Description",""));
        t.params.back().optional = true;
        t.params.push_back(ParamText("attribution","Attribution (credits of the data)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamNumber("simplification","Simplification of the shapes (in tile units; 0: none)",0.0,0.0));
        t.params.push_back(ParamNumber("simplification_max_zoom","Simplification at the highest zoom (in tile units)",0.0,0.0));
        t.params.push_back(ParamInteger("extent","Resolution of a tile (units)",4096,256,16384));
        t.params.push_back(ParamInteger("buffer","Buffer around tiles (units)",80,0,4096));
        t.params.push_back(ParamInteger("max_size","Largest size of a tile (bytes; larger tiles are simplified or thinned)",500000,10000,10000000));
        t.params.push_back(ParamInteger("max_features","Most features in a tile",200000,100,10000000));
        add(t,[](ToolContext & ctx) -> bool
        {
            std::string out = ctx.args.GetText("output","");
            if(out.empty()) { ctx.error = "Give an output file"; return false; }
            std::error_code ec;
            fs::create_directories(fs::path(out).parent_path(),ec);
            int minz = (int)(ctx.args.GetNumber("minzoom",0)), maxz = (int)(ctx.args.GetNumber("maxzoom",14));
            //1. every input as a layer of a temporary GeoPackage, with its target layer and zoom range
            std::string gpkg = out + ".layers.gpkg";
            fs::remove(fs::path(gpkg),ec);
            std::vector<std::string> temps = {gpkg};
            nlohmann::json conf = nlohmann::json::object();
            std::vector<std::string> inputs = Split(ctx.args.GetText("inputs",""));
            if(inputs.empty()) { ctx.error = "Give inputs"; return false; }
            for(size_t i = 0; i < inputs.size(); i++)
            {
                std::vector<std::string> parts = Split(inputs[i],'|');
                if(parts.empty()) continue;
                std::vector<std::string> files;
                std::string err;
                if(!ResolveInput(parts[0],false,files,temps,err)) { ctx.error = err; RemoveFiles(temps); return false; }
                std::string target = parts.size() > 1 && !parts[1].empty()? parts[1] : fs::path(files[0]).stem().string();
                int lz = minz, hz = maxz;
                if(parts.size() > 2) TryParseNumber(parts[2],lz);
                if(parts.size() > 3) TryParseNumber(parts[3],hz);
                for(size_t k = 0; k < files.size(); k++)
                {
                    std::string lname = "l" + std::to_string(i) + "_" + std::to_string(k);
                    Args a;
                    a.Add("-f","GPKG");
                    if(fs::exists(fs::path(gpkg),ec)) a.Add("-update");
                    a.Add("-nln",lname);
                    a.Add("-t_srs","EPSG:4326");
                    a.Add("-nlt","PROMOTE_TO_MULTI");
                    std::vector<char *> argv = a.Argv();
                    GDALVectorTranslateOptions * o = GDALVectorTranslateOptionsNew(argv.data(),nullptr);
                    GDALDatasetH in = GDALOpenEx(files[k].c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                    if(in == nullptr || o == nullptr) { if(o) GDALVectorTranslateOptionsFree(o); if(in) GDALClose(in); ctx.error = "Could not read " + files[k]; RemoveFiles(temps); return false; }
                    int usage = 0;
                    GDALDatasetH r = GDALVectorTranslate(gpkg.c_str(),nullptr,1,&in,o,&usage);
                    GDALVectorTranslateOptionsFree(o);
                    // the output first: a VRT that is written reads from the input until it is closed
                    if(r == nullptr) { GDALClose(in); ctx.error = std::string("Could not read ") + files[k] + ": " + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
                    GDALClose(r);
                    GDALClose(in);
                    conf[lname] = {{"target_name",target},{"minzoom",lz},{"maxzoom",hz}};
                    ctx.Log(files[k] + " -> layer " + target + ", zoom " + std::to_string(lz) + " to " + std::to_string(hz));
                }
                ctx.Progress(0.1 * (double)(i + 1) / (double)(inputs.size()),"Reading the inputs");
            }
            //2. the tiles: the PMTiles driver of GDAL, or MBTiles packed into PMTiles when this GDAL has no PMTiles driver
            bool pm = GetGDALDriverManager()->GetDriverByName("PMTiles") != nullptr;
            std::string target = pm? out : out + ".mbtiles";
            if(!pm) temps.push_back(target);
            fs::remove(fs::path(out),ec);
            Args a;
            a.Add("-f",pm? "PMTiles" : "MBTiles");
            auto dsco = [&a](const std::string & k, const std::string & v){ a.Add("-dsco",k + "=" + v); };
            dsco("MINZOOM",std::to_string(minz));
            dsco("MAXZOOM",std::to_string(maxz));
            dsco("NAME",ctx.args.GetText("name","FastHazard"));
            if(!ctx.args.GetText("description","").empty()) dsco("DESCRIPTION",ctx.args.GetText("description",""));
            if(ctx.args.GetNumber("simplification",0.0) > 0.0) dsco("SIMPLIFICATION",std::to_string(ctx.args.GetNumber("simplification",0.0)));
            if(ctx.args.GetNumber("simplification_max_zoom",0.0) > 0.0) dsco("SIMPLIFICATION_MAX_ZOOM",std::to_string(ctx.args.GetNumber("simplification_max_zoom",0.0)));
            dsco("EXTENT",std::to_string((int)(ctx.args.GetNumber("extent",4096))));
            dsco("BUFFER",std::to_string((int)(ctx.args.GetNumber("buffer",80))));
            dsco("MAX_SIZE",std::to_string((int)(ctx.args.GetNumber("max_size",500000))));
            dsco("MAX_FEATURES",std::to_string((int)(ctx.args.GetNumber("max_features",200000))));
            dsco("CONF",conf.dump());
            std::vector<char *> argv = a.Argv();
            GDALVectorTranslateOptions * o = GDALVectorTranslateOptionsNew(argv.data(),nullptr);
            if(o == nullptr) { ctx.error = std::string("Wrong options: ") + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
            Progress pr{&ctx,0.1,pm? 1.0 : 0.85,"Making the tiles"};
            GDALVectorTranslateOptionsSetProgress(o,ProgressFn,&pr);
            GDALDatasetH in = GDALOpenEx(gpkg.c_str(),GDAL_OF_VECTOR | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
            int usage = 0;
            GDALDatasetH r = in? GDALVectorTranslate(target.c_str(),nullptr,1,&in,o,&usage) : nullptr;
            GDALVectorTranslateOptionsFree(o);
            // the output first: a VRT that is written reads from the input until it is closed
            if(r == nullptr) { if(in) GDALClose(in); ctx.error = ctx.Cancelled()? std::string("Cancelled") : std::string("Making the tiles failed: ") + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
            GDALClose(r);
            if(in) GDALClose(in);
            if(!pm)
            {
                FHPMTilesWriter w;
                std::string err;
                if(!w.Open(out,err) || !FHMBTilesAddTo(target,0,30,w,err,[&ctx](double f){ ctx.Progress(0.85 + 0.15 * f,"Packing"); return !ctx.Cancelled(); }) ||
                   !w.Finish(FHTileType::MVT,2,-180,-85,180,85,nlohmann::json({{"name",ctx.args.GetText("name","FastHazard")}}).dump(),err))
                {
                    ctx.error = err;
                    RemoveFiles(temps);
                    return false;
                }
            }
            RemoveFiles(temps);
            std::error_code ec2;
            ctx.Log(out + ": " + HumanSize((double)(fs::file_size(fs::path(out),ec2))));
            ctx.result_text = out;
            return true;
        });
    }

    // --- raster PMTiles -----------------------------------------------------------------------------------------------
    {
        ToolInfo t;
        t.id = "CreateRasterPMTiles";
        t.name = "Create raster PMTiles";
        t.category = cat;
        t.description = "Image tiles (PNG, JPEG, WEBP) in one PMTiles archive, from rasters. Every input is 'files | minzoom | maxzoom' (zooms optional): other data for other zoom ranges, for example a coarse global raster for zoom 0-8 and detailed tiles for 9-16. render: the cells as they are (8-bit images), grey or colors of a gradient between min and max, or terrarium (elevation encoded in RGB, for terrain in web maps; always PNG, as the heights must be exact).";
        t.keywords = {"pmtiles","raster tiles","png","webp","tiles","web map","export","terrarium","terrain"};
        t.params.push_back(ParamText("inputs","Inputs: files | minzoom | maxzoom; ... (or new lines)",""));
        t.params.push_back(ParamFile("output","The PMTiles file to write","pmtiles",true));
        t.params.push_back(ParamInteger("minzoom","The lowest zoom level",0,0,24));
        t.params.push_back(ParamInteger("maxzoom","The highest zoom level (-1: from the resolution of the data)",-1,-1,24));
        t.params.push_back(ParamChoice("format","Image format of the tiles",{"PNG","WEBP","JPEG"},"PNG"));
        t.params.push_back(ParamInteger("quality","Quality of JPEG and WEBP (1-100)",80,1,100));
        t.params.push_back(ParamChoice("render","How the cells become colors",{"as is","grey","colors","terrarium"},"as is"));
        t.params.push_back(ParamChoice("gradient","Gradient for render=colors",{"viridis","elevation","blues","reds","greys","spectral"},"viridis"));
        t.params.push_back(ParamText("min","The value of the lowest color (empty: the minimum of the data)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamText("max","The value of the highest color (empty: the maximum of the data)",""));
        t.params.back().optional = true;
        t.params.push_back(ParamChoice("resampling","Resampling to the tiles and lower zoom levels",{"bilinear","nearest","cubic","average","lanczos","mode"},"bilinear"));
        t.params.push_back(ParamText("name","Name of the tile set","FastHazard"));
        t.params.push_back(ParamText("attribution","Attribution (credits of the data)",""));
        t.params.back().optional = true;
        add(t,[](ToolContext & ctx) -> bool
        {
            std::string out = ctx.args.GetText("output","");
            if(out.empty()) { ctx.error = "Give an output file"; return false; }
            std::error_code ec;
            fs::create_directories(fs::path(out).parent_path(),ec);
            std::vector<std::string> inputs = Split(ctx.args.GetText("inputs",""));
            if(inputs.empty()) { ctx.error = "Give inputs"; return false; }
            int gminz = (int)(ctx.args.GetNumber("minzoom",0)), gmaxz = (int)(ctx.args.GetNumber("maxzoom",-1));
            std::string format = ctx.args.GetText("format","PNG"), render = ctx.args.GetText("render","as is"), resampling = ctx.args.GetText("resampling","bilinear");
            // a GDAL without the WEBP or JPEG driver: the tiles become PNG instead of failing
            if(format != "PNG" && GetGDALDriverManager()->GetDriverByName(format.c_str()) == nullptr)
            {
                ctx.Log("This GDAL has no " + format + " driver: the tiles are PNG");
                format = "PNG";
            }
            FHPMTilesWriter w;
            std::string err;
            if(!w.Open(out,err)) { ctx.error = err; return false; }
            std::vector<std::string> temps;
            double west = 180, south = 90, east = -180, north = -90;
            int lowest = 99, highest = 0;
            for(size_t i = 0; i < inputs.size(); i++)
            {
                double base = (double)(i) / (double)(inputs.size()), span = 1.0 / (double)(inputs.size());
                std::vector<std::string> parts = Split(inputs[i],'|');
                std::vector<std::string> files;
                for(const std::string & f : Split(parts[0],','))
                {
                    if(!ResolveInput(f,true,files,temps,err)) { ctx.error = err; RemoveFiles(temps); return false; }
                }
                int minz = gminz, maxz = gmaxz;
                if(parts.size() > 1) TryParseNumber(parts[1],minz);
            if(parts.size() > 2) TryParseNumber(parts[2],maxz);
                std::string tag = out + "." + std::to_string(i);
                std::string src = Mosaic(files,false,tag + ".vrt",err,&ctx);
                if(src.empty()) { ctx.error = err; RemoveFiles(temps); return false; }
                if(src == tag + ".vrt") temps.push_back(src);
                //the colors: a VRT that scales (grey), a color relief, or Terrarium encoded heights (written block by block)
                GDALDatasetH sh = GDALOpenEx(src.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                if(sh == nullptr) { ctx.error = "Could not open " + src; RemoveFiles(temps); return false; }
                GDALDataset * sd = GDALDataset::FromHandle(sh);
                double mn = 0.0, mx = 0.0;
                {
                    GDALRasterBand * b = sd->GetRasterBand(1);
                    double mm[2] = {0,0};
                    b->ComputeRasterMinMax(TRUE,mm);
                    mn = mm[0]; mx = mm[1];
                    TryParseNumber(ctx.args.GetText("min",""),mn);
            TryParseNumber(ctx.args.GetText("max",""),mx);
                }
                // the bounds in longitude and latitude
                {
                    double gt[6];
                    if(sd->GetGeoTransform(gt) == CE_None && sd->GetSpatialRef() != nullptr)
                    {
                        OGRSpatialReference wgs;
                        wgs.importFromEPSG(4326);
                        wgs.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                        OGRSpatialReference s(*sd->GetSpatialRef());
                        s.SetAxisMappingStrategy(OAMS_TRADITIONAL_GIS_ORDER);
                        OGRCoordinateTransformation * tr = OGRCreateCoordinateTransformation(&s,&wgs);
                        double xs[4] = {gt[0],gt[0] + gt[1] * sd->GetRasterXSize(),gt[0],gt[0] + gt[1] * sd->GetRasterXSize()};
                        double ys[4] = {gt[3],gt[3],gt[3] + gt[5] * sd->GetRasterYSize(),gt[3] + gt[5] * sd->GetRasterYSize()};
                        if(tr && tr->Transform(4,xs,ys))
                        {
                            for(int k = 0; k < 4; k++) { west = std::min(west,xs[k]); east = std::max(east,xs[k]); south = std::min(south,ys[k]); north = std::max(north,ys[k]); }
                        }
                        if(tr) OGRCoordinateTransformation::DestroyCT(tr);
                    }
                }
                std::string colored = src;
                if(render == "grey")
                {
                    GDALClose(sh);
                    Args a;
                    a.Add("-of","VRT");
                    a.Add("-ot","Byte");
                    a.Add("-b","1");
                    a.Add("-scale"); a.Add(std::to_string(mn)); a.Add(std::to_string(mx)); a.Add("1"); a.Add("255");
                    a.Add("-a_nodata","0");
                    std::vector<char *> argv = a.Argv();
                    GDALTranslateOptions * o = GDALTranslateOptionsNew(argv.data(),nullptr);
                    GDALDatasetH in = GDALOpenEx(src.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                    int usage = 0;
                    colored = tag + ".grey.vrt";
                    GDALDatasetH r = GDALTranslate(colored.c_str(),in,o,&usage);
                    GDALTranslateOptionsFree(o);
                    // the output first: a VRT that is written reads from the input until it is closed
                    if(r == nullptr) { GDALClose(in); ctx.error = std::string("Scaling failed: ") + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
                    GDALClose(r);
                    GDALClose(in);
                    temps.push_back(colored);
                }else if(render == "colors")
                {
                    GDALClose(sh);
                    // the gradient between min and max as percentages of the values: written with the values
                    std::string table;
                    {
                        std::string pct = ColorTable(ctx.args.GetText("gradient","viridis"));
                        std::istringstream is(pct);
                        std::string line;
                        while(std::getline(is,line))
                        {
                            if(line.rfind("nv",0) == 0) { table += line + "\n"; continue; }
                            double p = std::stod(line.substr(0,line.find('%'))) / 100.0;
                            table += std::to_string(mn + (mx - mn) * p) + line.substr(line.find('%') + 1) + "\n";
                        }
                    }
                    std::string cfile = tag + ".colors.txt";
                    { std::ofstream cf(cfile); cf << table; }
                    temps.push_back(cfile);
                    Args a;
                    a.Add("-of","VRT");
                    a.Add("-alpha");
                    std::vector<char *> argv = a.Argv();
                    GDALDEMProcessingOptions * o = GDALDEMProcessingOptionsNew(argv.data(),nullptr);
                    GDALDatasetH in = GDALOpenEx(src.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                    int usage = 0;
                    colored = tag + ".colors.vrt";
                    GDALDatasetH r = GDALDEMProcessing(colored.c_str(),in,"color-relief",cfile.c_str(),o,&usage);
                    GDALDEMProcessingOptionsFree(o);
                    // the output first: a VRT that is written reads from the input until it is closed
                    if(r == nullptr) { GDALClose(in); ctx.error = std::string("Colors failed: ") + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
                    GDALClose(r);
                    GDALClose(in);
                    temps.push_back(colored);
                }else if(render == "terrarium")
                {
                    //heights h as R*256 + G + B/256 - 32768, written in strips to a tiled GeoTIFF (any size)
                    colored = tag + ".terrarium.tif";
                    GDALDriver * gt = GetGDALDriverManager()->GetDriverByName("GTiff");
                    char ** co = nullptr;
                    co = CSLSetNameValue(co,"TILED","YES");
                    co = CSLSetNameValue(co,"BIGTIFF","IF_SAFER");
                    co = CSLSetNameValue(co,"COMPRESS","LZW");
                    int nx = sd->GetRasterXSize(), ny = sd->GetRasterYSize();
                    GDALDataset * od = gt->Create(colored.c_str(),nx,ny,4,GDT_Byte,co);
                    CSLDestroy(co);
                    if(od == nullptr) { GDALClose(sh); ctx.error = "Could not write " + colored; RemoveFiles(temps); return false; }
                    double g[6];
                    if(sd->GetGeoTransform(g) == CE_None) od->SetGeoTransform(g);
                    if(sd->GetSpatialRef()) od->SetSpatialRef(sd->GetSpatialRef());
                    GDALRasterBand * b = sd->GetRasterBand(1);
                    int has_nd = 0;
                    double nd = b->GetNoDataValue(&has_nd);
                    int strip = 256;
                    std::vector<float> h((size_t)(nx) * strip);
                    std::vector<unsigned char> rgba((size_t)(nx) * strip * 4);
                    for(int y0 = 0; y0 < ny; y0 += strip)
                    {
                        int rows = std::min(strip,ny - y0);
                        if(b->RasterIO(GF_Read,0,y0,nx,rows,h.data(),nx,rows,GDT_Float32,0,0) != CE_None) break;
                        for(size_t k = 0; k < (size_t)(nx) * rows; k++)
                        {
                            float v = h[k];
                            bool miss = !std::isfinite(v) || (has_nd && v == (float)(nd));
                            double e = miss? 0.0 : std::max(-32768.0,std::min(32767.0,(double)(v))) + 32768.0;
                            rgba[k] = (unsigned char)(std::floor(e / 256.0));
                            rgba[(size_t)(nx) * rows + k] = (unsigned char)((int)(std::floor(e)) % 256);
                            rgba[(size_t)(2) * nx * rows + k] = (unsigned char)(std::floor((e - std::floor(e)) * 256.0));
                            rgba[(size_t)(3) * nx * rows + k] = miss? 0 : 255;
                        }
                        bool write_ok = true;
                        for(int band = 0; band < 4; band++)
                        {
                            if(od->GetRasterBand(band + 1)->RasterIO(GF_Write,0,y0,nx,rows,&rgba[(size_t)(band) * nx * rows],nx,rows,GDT_Byte,0,0) != CE_None)
                            {
                                write_ok = false;
                            }
                        }
                        if(!write_ok)
                        {
                            ctx.error = std::string("Could not write ") + colored + ": " + CPLGetLastErrorMsg();
                            GDALClose(od);
                            GDALClose(sh);
                            RemoveFiles(temps);
                            return false;
                        }
                        ctx.Progress(base + span * 0.3 * (double)(y0 + rows) / ny,"Terrarium heights");
                        if(ctx.Cancelled()) break;
                    }
                    od->GetRasterBand(4)->SetColorInterpretation(GCI_AlphaBand);
                    GDALClose(od);
                    GDALClose(sh);
                    temps.push_back(colored);
                    if(ctx.Cancelled()) { ctx.error = "Cancelled"; RemoveFiles(temps); return false; }
                }else
                {
                    GDALClose(sh);
                }
                //every zoom level: the colored data warped to web mercator at the resolution of the level (aligned to the
                //tiles), written as MBTiles by GDAL and packed into the archive
                const double world = 156543.03392804097;     // meters per cell at zoom 0
                std::string warp_r = render == "terrarium"? std::string("near") : (resampling == "nearest"? std::string("near") : resampling);
                auto warp = [&](double res, const std::string & vrt) -> bool
                {
                    Args a;
                    a.Add("-of","VRT");
                    a.Add("-t_srs","EPSG:3857");
                    a.Add("-r",warp_r);
                    if(res > 0.0)
                    {
                        a.Add("-tr",std::to_string(res));
                        a.Add(std::to_string(res));
                        a.Add("-tap");
                    }
                    a.Add("-overwrite");
                    std::vector<char *> argv = a.Argv();
                    GDALWarpAppOptions * o = GDALWarpAppOptionsNew(argv.data(),nullptr);
                    if(o == nullptr) { err = std::string("Wrong options: ") + CPLGetLastErrorMsg(); return false; }
                    GDALDatasetH in = GDALOpenEx(colored.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                    int usage = 0;
                    GDALDatasetH r = in? GDALWarp(vrt.c_str(),nullptr,1,&in,o,&usage) : nullptr;
                    GDALWarpAppOptionsFree(o);
                    // the output first: a VRT that is written reads from the input until it is closed
                    if(r == nullptr) { if(in) GDALClose(in); err = std::string("Warping failed: ") + CPLGetLastErrorMsg(); return false; }
                    GDALClose(r);
                    if(in) GDALClose(in);
                    return true;
                };
                int top = maxz;
                if(top < 0)
                {
                    // the level with cells as fine as the data
                    std::string probe = tag + ".probe.vrt";
                    temps.push_back(probe);
                    if(!warp(0.0,probe)) { ctx.error = err; RemoveFiles(temps); return false; }
                    GDALDatasetH ph = GDALOpen(probe.c_str(),GA_ReadOnly);
                    double g[6] = {0,1,0,0,0,-1};
                    if(ph) { GDALGetGeoTransform(ph,g); GDALClose(ph); }
                    top = std::max(0,std::min(24,(int)(std::ceil(std::log2(world / std::max(1e-6,g[1])) - 1e-6))));
                    ctx.Log("Highest zoom level from the resolution of the data: " + std::to_string(top));
                }
                minz = std::min(minz,top);
                for(int z = top; z >= minz; z--)
                {
                    double f0 = base + span * (0.3 + 0.7 * (double)(top - z) / (double)(top - minz + 1));
                    double f1 = base + span * (0.3 + 0.7 * (double)(top - z + 1) / (double)(top - minz + 1));
                    std::string vrt = tag + ".z" + std::to_string(z) + ".vrt";
                    std::string mb = tag + ".z" + std::to_string(z) + ".mbtiles";
                    fs::remove(fs::path(mb),ec);
                    temps.push_back(vrt);
                    temps.push_back(mb);
                    if(!warp(world / std::pow(2.0,z),vrt)) { ctx.error = err; RemoveFiles(temps); return false; }
                    Args a;
                    a.Add("-of","MBTiles");
                    a.Co("TILE_FORMAT",format);
                    a.Co("QUALITY",std::to_string((int)(ctx.args.GetNumber("quality",80))));
                    a.Co("RESAMPLING","NEAREST");
                    a.Co("ZOOM_LEVEL_STRATEGY","AUTO");
                    if(render == "terrarium") a.Co("TILE_FORMAT","PNG");    // encoded heights must be exact: lossless PNG
                    a.Co("NAME",ctx.args.GetText("name","FastHazard"));
                    std::vector<char *> argv = a.Argv();
                    GDALTranslateOptions * o = GDALTranslateOptionsNew(argv.data(),nullptr);
                    if(o == nullptr) { ctx.error = std::string("Wrong options: ") + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
                    Progress pr{&ctx,f0,f0 + (f1 - f0) * 0.9,"Tiles of zoom level " + std::to_string(z)};
                    GDALTranslateOptionsSetProgress(o,ProgressFn,&pr);
                    GDALDatasetH in = GDALOpenEx(vrt.c_str(),GDAL_OF_RASTER | GDAL_OF_READONLY,nullptr,nullptr,nullptr);
                    int usage = 0;
                    GDALDatasetH r = in? GDALTranslate(mb.c_str(),in,o,&usage) : nullptr;
                    GDALTranslateOptionsFree(o);
                    // the output first: a VRT that is written reads from the input until it is closed
                    if(r == nullptr) { if(in) GDALClose(in); ctx.error = ctx.Cancelled()? std::string("Cancelled") : std::string("The tiles failed: ") + CPLGetLastErrorMsg(); RemoveFiles(temps); return false; }
                    GDALClose(r);
                    if(in) GDALClose(in);
                    if(!FHMBTilesAddTo(mb,z,z,w,err,[&ctx,f0,f1](double f){ ctx.Progress(f0 + (f1 - f0) * (0.9 + 0.1 * f),"Packing"); return !ctx.Cancelled(); }))
                    {
                        ctx.error = err;
                        RemoveFiles(temps);
                        return false;
                    }
                    // the files of this level are not needed any more: large data does not pile up on disk
                    RemoveFiles({vrt,mb});
                }
                ctx.Log("Source " + std::to_string(i + 1) + ": zoom " + std::to_string(minz) + " to " + std::to_string(top));
                lowest = std::min(lowest,minz);
                highest = std::max(highest,top);
            }
            if(render == "terrarium") format = "PNG";
            FHTileType tt = format == "JPEG"? FHTileType::JPEG : (format == "WEBP"? FHTileType::WEBP : FHTileType::PNG);
            nlohmann::json meta = {{"name",ctx.args.GetText("name","FastHazard")},{"format",Lower(format)},{"type","overlay"},{"minzoom",lowest},{"maxzoom",highest}};
            if(!ctx.args.GetText("attribution","").empty()) meta["attribution"] = ctx.args.GetText("attribution","");
            if(render == "terrarium") meta["encoding"] = "terrarium";
            if(!w.Finish(tt,1,west,south,east,north,meta.dump(),err))
            {
                ctx.error = err;
                RemoveFiles(temps);
                return false;
            }
            RemoveFiles(temps);
            std::error_code ec2;
            ctx.Log(out + ": " + std::to_string(w.TileCount()) + " tiles, " + HumanSize((double)(fs::file_size(fs::path(out),ec2))));
            ctx.result_text = out;
            return true;
        });
    }
}
