#ifndef FR_MAINCLIFUNC_H
#define FR_MAINCLIFUNC_H

#include "../util/platform/fhprojpaths.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>
#include <mutex>
#include <optional>
#include <vector>
#include <string>
#include <filesystem>

#include "../util/platform/executablepath.h"

#include "../common/defines.h"
#include "../common/fferror.h"

#include <Eigen/Core>
#include "../io/csv.h"
#include "../io/ffio.h"

#include "auth.h"
#if FF_HAS_OMP
#include "omp.h"
#endif

#include "../climodelinputs.h"
#include "json/json.hpp"
#include "map/map.h"
#include "../geospatial/map/algorithms.h"
#include "../geospatial/shape/shapefile.h"
#include "../io/iogdalshape.h"
#include "../algorithms/rasteralgorithms/rasterize.h"
#include "../util/cl/clargparser.h"

#include "fastrisk/fastrisk.h"
#include "froptions.h"
#include "proj.h"
#include "../ffinputprepare.h"

inline int frmainclifunc(int argc, const char ** argv)
{
    FF::coutI << "FastRisk command line tool, version " << FASTHAZARD_VERSION_STRING << " , " << __DATE__ << std::endl;
    FF::coutI << "This software is a commercial property of FastHazard, the Netherlands" << std::endl;
    FF::coutI << "Do not share this software without explicit permission of its original owner" << std::endl;
    FF::coutI << " " << std::endl;

    // Set the current exe path for the proj.db lib search
    std::string cwd = std::filesystem::current_path().string();
    std::string exepath = getExecutableDirectory();
    {
        //proj.db: a folder whose proj.db this PROJ can read (util/platform/fhprojpaths.h), for PROJ and GDAL; without
        //one every coordinate system fails (areas of zero size, cells of size zero), so the program stops here
        FHProjSetupResult proj = FHProjSetup();
        if(!proj.folder.empty()) FF::coutI << "proj.db: " << proj.folder << std::endl;
        if(!proj.ok)
        {
            FF::coutE << proj.message << std::endl;
            return -1;
        }
        if(!proj.message.empty()) FF::coutI << proj.message << std::endl;
    }

    auto t1 = std::chrono::high_resolution_clock::now();

    ArgParser g_parser;
    AddCLRiskOptions(g_parser);

    if (parse_args(g_parser, argc, argv) < 0)
    {
        FF::coutE << "Error encountered while parsing input: " << FFLastError() << std::endl;
        FF::coutE << "Use -help for an explanation on usage" << std::endl;
        return -1;
    }

    FFSetDebug(g_parser.IsArgSet("verbose"));

#if FF_HAS_OMP
    omp_set_num_threads(std::thread::hardware_concurrency());
    if (g_parser.IsArgSet("cores"))
    {
        omp_set_dynamic(0);
        omp_set_num_threads(g_parser.GetValueI("cores", 0));
        FF::coutI << "Setting threads to " << g_parser.GetValueI("cores", 0) << std::endl;
    }
#endif

    CLIHelpPrinting(g_parser);

    if (g_parser.IsArgSet("help") || g_parser.IsArgSet("helpfull"))
    {
        return 0;
    }

    std::string ff_input_token = "";
    if (g_parser.IsArgSet("token"))
    {
        ff_input_token = g_parser.GetValue("token", 0);
    }

#if FF_HAS_AUTH
    ff_input_token = CLICheckAuth(g_parser, ff_input_token);
#else
    if (g_parser.IsArgSet("key"))
    {
        ff_input_token = FHDataToken(g_parser.GetValue("key", 0));
    }
#endif

    CLIInitGDAL();

    // 1. Currency / Monetary Unit
    std::string mon_unit = "EUR";
    if (g_parser.IsArgSet("monunit")) {
        std::string mu = g_parser.GetValue("monunit", 0);
        std::transform(mu.begin(), mu.end(), mu.begin(), ::toupper);
        if (mu.find("USD") != std::string::npos || mu.find("DOLLAR") != std::string::npos || mu == "$") {
            mon_unit = "USD";
        }
    }

    // Default replacement costs based on currency
    double bldg_val_per_m2 = (mon_unit == "USD") ? 1800.0 : 1500.0;
    double road_val_per_m2 = (mon_unit == "USD") ? 130.0 : 120.0;
    double agri_val_per_m2 = (mon_unit == "USD") ? 2.80 : 2.50;
    double grounds_val_per_m2 = (mon_unit == "USD") ? 45.0 : 40.0;
    double ffh_m = 0.30; // default 0.3m / ~1.0 ft first floor height

    if (g_parser.IsArgSet("buildings_val")) bldg_val_per_m2 = g_parser.GetValueD("buildings_val", 0);
    if (g_parser.IsArgSet("roads_val")) road_val_per_m2 = g_parser.GetValueD("roads_val", 0);
    if (g_parser.IsArgSet("agriplots_val")) agri_val_per_m2 = g_parser.GetValueD("agriplots_val", 0);
    if (g_parser.IsArgSet("grounds_val")) grounds_val_per_m2 = g_parser.GetValueD("grounds_val", 0);
    if (g_parser.IsArgSet("ffh")) ffh_m = g_parser.GetValueD("ffh", 0);

    double impact_threshold = 0.05;
    if (g_parser.IsArgSet("i1_impactthreshold")) {
        impact_threshold = g_parser.GetValueD("i1_impactthreshold", 0);
    }

    // 2. Peril / Hazard Type and Vulnerability Function Scheme
    std::string hazard_type = "flood";
    if (g_parser.IsArgSet("hazard")) {
        hazard_type = g_parser.GetValue("hazard", 0);
    }

    std::string vulnfunc = "JRC";
    if (g_parser.IsArgSet("vulnfunc")) {
        vulnfunc = g_parser.GetValue("vulnfunc", 0);
    }

    // 3. Resolve Intensity Input (i1 or autorisk)
    std::string i1_path = "";
    bool is_autorisk = false;
    double auto_ulx = 0.0, auto_uly = 0.0, auto_brx = 0.0, auto_bry = 0.0;

    if (g_parser.IsArgSet("autorisk")) {
        is_autorisk = true;
        auto_ulx = g_parser.GetValueD("autorisk", 0);
        auto_uly = g_parser.GetValueD("autorisk", 1);
        auto_brx = g_parser.GetValueD("autorisk", 2);
        auto_bry = g_parser.GetValueD("autorisk", 3);
        hazard_type = g_parser.GetValue("autorisk", 4);
        i1_path = g_parser.GetValue("autorisk", 5);
    }

    if (g_parser.IsArgSet("i1")) {
        i1_path = g_parser.GetValue("i1", 0);
    }

    if (i1_path.empty()) {
        FFLastError() = "No primary intensity input provided. Use -i1 <file_or_cog> or -autorisk.";
        FF::coutE << FFLastError() << std::endl;
        return 1;
    }

    FastRisk::FastRiskRasterReader I1_reader;
    if (!I1_reader.Initialize(i1_path, ff_input_token)) {
        FF::coutE << "Failed to load primary hazard raster: " << i1_path << std::endl;
        return 1;
    }

    bool export_pmtiles = g_parser.IsArgSet("pmtile");

    // ========================================================================
    // USAGE ROUTE 1: SINGLE PROPERTY ASSESSMENT
    // ========================================================================
    if (g_parser.IsArgSet("structure")) {
        std::string struct_file = g_parser.GetValue("structure", 0);
        std::string grounds_file = g_parser.IsArgSet("grounds") ? g_parser.GetValue("grounds", 0) : "";

        FF::coutI << "Running Single Property Flood Assessment..." << std::endl;
        FF::coutI << "Structure: " << struct_file << std::endl;
        if (!grounds_file.empty()) {
            FF::coutI << "Grounds:   " << grounds_file << std::endl;
        }

        ShapeFile* struct_sf = LoadVector(struct_file);
        ShapeFile* grounds_sf = grounds_file.empty() ? nullptr : LoadVector(grounds_file);

        if (!struct_sf || struct_sf->GetLayerCount() == 0) {
            FF::coutE << "Failed to load structure vector: " << struct_file << std::endl;
            return 1;
        }

        BoundingBox prop_bbox = struct_sf->GetBoundingBox();
        if (grounds_sf) {
            BoundingBox g_bbox = grounds_sf->GetBoundingBox();
            prop_bbox = BoundingBox(std::min(prop_bbox.GetMinX(), g_bbox.GetMinX()),
                                    std::max(prop_bbox.GetMaxX(), g_bbox.GetMaxX()),
                                    std::min(prop_bbox.GetMinY(), g_bbox.GetMinY()),
                                    std::max(prop_bbox.GetMaxY(), g_bbox.GetMaxY()));
        }

        I1_reader.PrepareForExposure(1, &prop_bbox);

        FastRisk::VulnerabilityCurve bldg_vcurve = FastRisk::GetVulnerabilityCurve(vulnfunc, "residential", hazard_type);
        FastRisk::VulnerabilityCurve grounds_vcurve = FastRisk::GetVulnerabilityCurve(vulnfunc, "grounds", hazard_type);

        FastRisk::SinglePropertyLossResult prop_res = FastRisk::ComputeSinglePropertyLoss(
            struct_sf, grounds_sf, I1_reader,
            bldg_vcurve, grounds_vcurve,
            bldg_val_per_m2, grounds_val_per_m2, ffh_m, mon_unit, hazard_type
        );

        std::string intensity_unit = "m";
        std::string intensity_label = "Depth Above Grade";
        if (hazard_type.find("wind") != std::string::npos) {
            intensity_unit = "m/s";
            intensity_label = "Wind Speed (2m)";
        } else if (hazard_type.find("heat") != std::string::npos || hazard_type.find("temp") != std::string::npos) {
            intensity_unit = "°C";
            intensity_label = "Max Temperature";
        }

        // Print Property Report Exhibit to Console
        FF::coutI << "\n========================================================\n";
        FF::coutI << "         PROPERTY LOSS & VULNERABILITY EXHIBIT\n";
        FF::coutI << "========================================================\n";
        FF::coutI << "Hazard Peril:           " << hazard_type << "\n";
        FF::coutI << "Vulnerability Model:    " << bldg_vcurve.name << " + Continuous Grounds Curve\n";
        FF::coutI << "Currency:               " << mon_unit << "\n\n";

        FF::coutI << "STRUCTURE (COVERAGE A):\n";
        FF::coutI << "  Footprint Area:       " << std::fixed << std::setprecision(1) << prop_res.structure_area_m2 << " m2 (" << prop_res.structure_area_m2 * 10.7639 << " sqft)\n";
        FF::coutI << "  Replacement Cost:     " << mon_unit << " " << std::setprecision(2) << prop_res.structure_rcv << "\n";
        if (intensity_unit == "m") {
            FF::coutI << "  " << intensity_label << ":    " << prop_res.depth_at_grade_m << " m (" << prop_res.depth_at_grade_m * 3.28084 << " ft)\n";
            FF::coutI << "  First Floor Height:   " << prop_res.first_floor_height_m << " m (" << prop_res.first_floor_height_m * 3.28084 << " ft)\n";
            FF::coutI << "  Depth Relative FFE:   " << prop_res.depth_rel_ffe_m << " m (" << prop_res.depth_rel_ffe_m * 3.28084 << " ft)\n";
        } else {
            FF::coutI << "  " << intensity_label << ":    " << prop_res.depth_at_grade_m << " " << intensity_unit << "\n";
        }
        FF::coutI << "  Structural Damage:    " << prop_res.structural_damage_pct << " %\n";
        FF::coutI << "  Structural Loss:      " << mon_unit << " " << prop_res.structural_loss << "\n\n";

        if (grounds_sf) {
            FF::coutI << "GROUNDS & SITE (COVERAGE B):\n";
            FF::coutI << "  Grounds / Site Area:  " << prop_res.grounds_area_m2 << " m2 (" << prop_res.grounds_area_m2 * 10.7639 << " sqft)\n";
            FF::coutI << "  Grounds Valuation:    " << mon_unit << " " << prop_res.grounds_rcv << "\n";
            if (intensity_unit == "m") {
                FF::coutI << "  Max Flood on Site:    " << prop_res.grounds_depth_m << " m (" << prop_res.grounds_depth_m * 3.28084 << " ft)\n";
            } else {
                FF::coutI << "  Max Site Intensity:   " << prop_res.grounds_depth_m << " " << intensity_unit << "\n";
            }
            FF::coutI << "  Ingress/Egress:       " << prop_res.access_status << " (" << prop_res.access_notes << ")\n";
            FF::coutI << "  Grounds Damage:       " << prop_res.grounds_damage_pct << " %\n";
            FF::coutI << "  Grounds Loss:         " << mon_unit << " " << prop_res.grounds_loss << "\n\n";
        }

        FF::coutI << "--------------------------------------------------------\n";
        FF::coutI << "TOTAL PROPERTY VALUE:   " << mon_unit << " " << prop_res.total_property_rcv << "\n";
        FF::coutI << "TOTAL ESTIMATED LOSS:   " << mon_unit << " " << prop_res.total_loss << " (" << prop_res.total_damage_pct << "%)\n";
        FF::coutI << "========================================================\n\n";

        // Save structure and grounds vector outputs
        if (g_parser.IsArgSet("bout")) {
            FastRisk::SaveVectorOutputs(struct_sf, g_parser.GetValue("bout", 0), "structure", export_pmtiles);
        }
        if (grounds_sf && g_parser.IsArgSet("rout")) {
            FastRisk::SaveVectorOutputs(grounds_sf, g_parser.GetValue("rout", 0), "grounds", export_pmtiles);
        } else if (grounds_sf && g_parser.IsArgSet("bout")) {
            FastRisk::SaveVectorOutputs(grounds_sf, g_parser.GetValue("bout", 0) + "_grounds", "grounds", export_pmtiles);
        }

        // Save JSON report if requested
        if (g_parser.IsArgSet("report")) {
            std::string rep_path = g_parser.GetValue("report", 0);
            std::ofstream rf(rep_path);
            if (rf.is_open()) {
                rf << "{\n";
                rf << "  \"assessment_type\": \"single_property\",\n";
                rf << "  \"hazard_type\": \"" << hazard_type << "\",\n";
                rf << "  \"mon_unit\": \"" << mon_unit << "\",\n";
                rf << "  \"structure_area_m2\": " << prop_res.structure_area_m2 << ",\n";
                rf << "  \"structure_rcv\": " << prop_res.structure_rcv << ",\n";
                rf << "  \"depth_at_grade_m\": " << prop_res.depth_at_grade_m << ",\n";
                rf << "  \"depth_rel_ffe_m\": " << prop_res.depth_rel_ffe_m << ",\n";
                rf << "  \"structural_loss\": " << prop_res.structural_loss << ",\n";
                rf << "  \"structural_damage_pct\": " << prop_res.structural_damage_pct << ",\n";
                rf << "  \"grounds_area_m2\": " << prop_res.grounds_area_m2 << ",\n";
                rf << "  \"grounds_depth_m\": " << prop_res.grounds_depth_m << ",\n";
                rf << "  \"access_status\": \"" << prop_res.access_status << "\",\n";
                rf << "  \"access_notes\": \"" << prop_res.access_notes << "\",\n";
                rf << "  \"grounds_loss\": " << prop_res.grounds_loss << ",\n";
                rf << "  \"grounds_damage_pct\": " << prop_res.grounds_damage_pct << ",\n";
                rf << "  \"total_rcv\": " << prop_res.total_property_rcv << ",\n";
                rf << "  \"total_loss\": " << prop_res.total_loss << "\n";
                rf << "}\n";
                rf.close();
                FF::coutI << "Loss assessment report written to " << rep_path << std::endl;
            }
        }

        delete struct_sf;
        if (grounds_sf) delete grounds_sf;
        return 0;
    }

    // ========================================================================
    // USAGE ROUTE 2: TOTAL AREA / PORTFOLIO ASSESSMENT
    // ========================================================================
    ShapeFile* build = nullptr;
    ShapeFile* roads = nullptr;
    ShapeFile* agriplots = nullptr;
    ShapeFile* full_osm = nullptr;
    // (the layers are freed when this ends, also when a run inside FastHazard stops early: common/ffrun.h)
    struct FreeLayers
    {
        std::vector<ShapeFile **> layers;
        ~FreeLayers() { for(ShapeFile ** l : layers) { delete *l; *l = nullptr; } }
    } free_layers{{&build,&roads,&agriplots,&full_osm}};

    bool want_buildings = is_autorisk || g_parser.IsArgSet("d_buildings") || g_parser.IsArgSet("buildings") || g_parser.IsArgSet("bout");
    bool want_roads = is_autorisk || g_parser.IsArgSet("d_roads") || g_parser.IsArgSet("roads") || g_parser.IsArgSet("rout");
    bool want_agri = is_autorisk || g_parser.IsArgSet("d_agriplots") || g_parser.IsArgSet("agriplots") || g_parser.IsArgSet("aout");

    // 1. Retrieve or Load Elements at Risk
    if (g_parser.IsArgSet("buildings")) {
        build = LoadVector(g_parser.GetValue("buildings", 0));
    } else if (want_buildings) {
        build = FastRisk::DownloadGlobalBuildings(I1_reader.GetRaster().get(), ff_input_token);
    }

    if (g_parser.IsArgSet("roads")) {
        roads = LoadVector(g_parser.GetValue("roads", 0));
    } else if (want_roads) {
        roads = FastRisk::DownloadGlobalRoads(I1_reader.GetRaster().get(), ff_input_token, &full_osm);
    }

    if (g_parser.IsArgSet("agriplots")) {
        agriplots = LoadVector(g_parser.GetValue("agriplots", 0));
    } else if (want_agri) {
        agriplots = FastRisk::DownloadGlobalAgriPlots(I1_reader.GetRaster().get(), ff_input_token);
    }

    int total_elements = 0;
    BoundingBox total_bbox;
    bool has_bbox = false;

    auto update_bbox = [&](ShapeFile* sf) {
        if (sf && sf->GetLayerCount() > 0) {
            BoundingBox b = sf->GetBoundingBox();
            if (!has_bbox) {
                total_bbox = b;
                has_bbox = true;
            } else {
                total_bbox = BoundingBox(std::min(total_bbox.GetMinX(), b.GetMinX()),
                                         std::max(total_bbox.GetMaxX(), b.GetMaxX()),
                                         std::min(total_bbox.GetMinY(), b.GetMinY()),
                                         std::max(total_bbox.GetMaxY(), b.GetMaxY()));
            }
            total_elements += sf->GetFeatureCount();
        }
    };

    update_bbox(build);
    update_bbox(roads);
    update_bbox(agriplots);

    // Prepare raster reader with intelligent size / portfolio checking
    I1_reader.PrepareForExposure(total_elements, has_bbox ? &total_bbox : nullptr);

    if(FFRunStopped()) return -1;
    // 2. Inverse Rasterization / Sample Intensity on Elements
    std::shared_ptr<GeoMapf> full_raster = I1_reader.GetRaster();
    if (full_raster) {
        if (roads) FastRisk::SampleIntensityOnVectors(roads, "i1", full_raster.get());
        if (build) FastRisk::SampleIntensityOnVectors(build, "i1", full_raster.get());
        if (agriplots) FastRisk::SampleIntensityOnVectors(agriplots, "i1", full_raster.get());
    } else {
        // On-demand COG sampling per feature
        auto sample_layer_ondemand = [&](ShapeFile* sf) {
            if (!sf) return;
            for (int l = 0; l < sf->GetLayerCount(); ++l) {
                ShapeLayer* layer = sf->GetLayer(l);
                layer->AddAttribute("i1", ATTRIBUTE_TYPE_FLOAT64);
                for (int i = 0; i < layer->GetFeatureCount(); ++i) {
                    Feature* f = layer->GetFeature(i);
                    double val = 0.0;
                    if (f->GetShapeCount() > 0) {
                        val = I1_reader.SampleShapeMax(f->GetShape(0), sf->GetProjection());
                    }
                    layer->SetFeatureAttribute(i, "i1", val);
                }
            }
        };
        sample_layer_ondemand(build);
        sample_layer_ondemand(roads);
        sample_layer_ondemand(agriplots);
    }

    if(FFRunStopped()) return -1;
    // 3. Loss Calculations
    FastRisk::PortfolioRiskSummary summary;
    summary.hazard_type = hazard_type;
    summary.vuln_curve_name = vulnfunc;
    summary.mon_unit = mon_unit;

    FastRisk::VulnerabilityCurve bldg_vcurve = FastRisk::GetVulnerabilityCurve(vulnfunc, "residential", hazard_type);
    FastRisk::VulnerabilityCurve roads_vcurve = FastRisk::GetVulnerabilityCurve(vulnfunc, "roads", hazard_type);
    FastRisk::VulnerabilityCurve agri_vcurve = FastRisk::GetVulnerabilityCurve(vulnfunc, "agriculture", hazard_type);

    if (build) {
        FastRisk::ComputeBuildingsLoss(build, bldg_vcurve, bldg_val_per_m2, ffh_m, mon_unit, summary, hazard_type);
    }
    if (roads) {
        FastRisk::ComputeRoadsLoss(roads, roads_vcurve, road_val_per_m2, mon_unit, summary, hazard_type);
    }
    if (agriplots) {
        FastRisk::ComputeAgriLoss(agriplots, agri_vcurve, agri_val_per_m2, mon_unit, summary, hazard_type);
    }

    summary.total_rcv = summary.buildings_rcv + summary.roads_rcv + summary.agriplots_rcv;
    summary.total_loss = summary.buildings_loss + summary.roads_loss + summary.agriplots_loss;

    // 4. Population & District Modeling (if requested)
    if ((g_parser.IsArgSet("pout") || g_parser.IsArgSet("dout")) && full_raster) {
        ShapeFile* data_globaladm = FastRisk::DownloadGlobalAdmin(full_raster.get(), ff_input_token);
        std::string popdataout_file = g_parser.IsArgSet("popdataout") ? g_parser.GetValue("popdataout", 0) : "";
        FastRisk::PopulationExposureResult pop_res = FastRisk::ComputePopulationExposure(
            full_raster.get(), data_globaladm, impact_threshold, ff_input_token, popdataout_file
        );

        if (data_globaladm && g_parser.IsArgSet("pout")) {
            FastRisk::SaveVectorOutputs(data_globaladm, g_parser.GetValue("pout", 0), "administrative bounds", export_pmtiles);
        }
        if (data_globaladm && g_parser.IsArgSet("dout")) {
            FastRisk::SaveVectorOutputs(data_globaladm, g_parser.GetValue("dout", 0), "district bounds", export_pmtiles);
        }
        if (pop_res.grid_shape && g_parser.IsArgSet("pout")) {
            FastRisk::SaveVectorOutputs(pop_res.grid_shape, g_parser.GetValue("pout", 0) + "_grid", "population grid", export_pmtiles);
            pop_res.grid_shape->Destroy();
            delete pop_res.grid_shape;
        }
        if (data_globaladm) delete data_globaladm;
    }

    if(FFRunStopped()) return -1;
    // 5. Export Output Vector Layers
    if (build && g_parser.IsArgSet("bout")) {
        FastRisk::SaveVectorOutputs(build, g_parser.GetValue("bout", 0), "buildings", export_pmtiles);
    }
    if (roads && g_parser.IsArgSet("rout")) {
        FastRisk::SaveVectorOutputs(roads, g_parser.GetValue("rout", 0), "roads", export_pmtiles);
    }
    if (agriplots && g_parser.IsArgSet("aout")) {
        FastRisk::SaveVectorOutputs(agriplots, g_parser.GetValue("aout", 0), "agriplots", export_pmtiles);
    }

    // Print Console Summary Table
    summary.PrintSummary();

    // 6. Output JSON Report if requested
    if (g_parser.IsArgSet("report")) {
        std::string rep_path = g_parser.GetValue("report", 0);
        std::ofstream rf(rep_path);
        if (rf.is_open()) {
            rf << summary.ToJSON() << std::endl;
            rf.close();
            FF::coutI << "Assessment report written to " << rep_path << std::endl;
        }
    }

    auto t2 = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double, std::milli> ms_double = t2 - t1;
    FF::coutI << "FastRisk total execution time: " << ms_double.count() / 1000.0 << " s" << std::endl;

    return 0;
}

#endif // FR_MAINCLIFUNC_H
