#include <gtest/gtest.h>
#include "test_fastflood_cli.h"
#include "test_helpers.h"
#include "model/inputprepare/inputprepare.h"
#include "model/inputprepare/autoboundarycondition.h"
#include "model/inputprepare/rainfallprocess.h"

TEST(InputPrepareSuite, RainfallDataCreation) {
    RainfallData rfData;
    EXPECT_TRUE(true);
}

TEST(InputPrepareSuite, RiverBoundaryConditionMatch) {
    // Test CorrectDischargeForDrainageArea
    double q_corr = CorrectDischargeForDrainageArea(100.0, 50.0, 50.0);
    EXPECT_NEAR(q_corr, 100.0, 1e-4);

    double q_corr2 = CorrectDischargeForDrainageArea(100.0, 100.0, 50.0);
    EXPECT_NEAR(q_corr2, 200.0, 1e-4);

    // Test FindBestRiverGridMatch with synthetic maps
    // 5 cols (width), 5 rows (height)
    GeoMapf da_map(nullptr, 5, 5, 50.0f, 10.0f, 0.05f, -0.05f, "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563]],PRIMEM[\"Greenwich\",0],UNIT[\"degree\",0.0174532925199433]]");
    GeoMapf q_map(nullptr, 5, 5, 50.0f, 10.0f, 0.05f, -0.05f, "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563]],PRIMEM[\"Greenwich\",0],UNIT[\"degree\",0.0174532925199433]]");

    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            da_map.data[r][c] = 10.0f;
            q_map.data[r][c] = 5.0f;
        }
    }
    // Set cell (2, 2) to match 50.0 km^2
    da_map.data[2][2] = 50.0f;
    q_map.data[2][2] = 25.0f;

    // Center coordinate of pixel (2, 2)
    double target_x = 10.0 + 2.5 * 0.05;
    double target_y = 50.0 - 2.5 * 0.05;

    RiverGridMatchResult res = FindBestRiverGridMatch(&da_map, &q_map, target_x, target_y, 48.0, 1.0);
    EXPECT_TRUE(res.found);
    EXPECT_EQ(res.best_r, 2);
    EXPECT_EQ(res.best_c, 2);
    EXPECT_NEAR(res.da_best, 50.0, 1e-4);
    EXPECT_NEAR(res.q_val, 25.0, 1e-4);
}

TEST(InputPrepareSuite, RainfallWarpSameCRSAndResolutionMismatch) {
    //(the warping needs the GDAL drivers)
    FHTestInit();
    const std::string wgs84_wkt = "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563]],PRIMEM[\"Greenwich\",0],UNIT[\"degree\",0.0174532925199433]]";
    GeoMapf target(nullptr, 10, 10, 50.0f, 10.0f, 0.05f, -0.05f, wgs84_wkt);
    GeoMapf rain(nullptr, 20, 20, 50.0f, 10.0f, 0.025f, -0.025f, wgs84_wkt);

    for (int r = 0; r < 10; r++) {
        for (int c = 0; c < 10; c++) {
            target.data[r][c] = 100.0f;
        }
    }
    for (int r = 0; r < 20; r++) {
        for (int c = 0; c < 20; c++) {
            rain.data[r][c] = 25.0f;
        }
    }

    RainfallWarpResult res = WarpRainfallMapToDomain(&target, &rain, "test_rain.tif", nullptr, &target);
    ASSERT_TRUE(res.success);
    ASSERT_NE(res.map, nullptr);
    EXPECT_TRUE(res.warped);
    EXPECT_FALSE(res.has_missing_data);
    EXPECT_EQ(res.map->nrRows(), 10);
    EXPECT_EQ(res.map->nrCols(), 10);
    EXPECT_NEAR(res.map->data[5][5], 25.0f, 1e-3f);
    delete res.map;
}

TEST(InputPrepareSuite, RainfallWarpPartialOverlapSetsMissingDataToZero) {
    //(the warping needs the GDAL drivers)
    FHTestInit();
    const std::string wgs84_wkt = "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563]],PRIMEM[\"Greenwich\",0],UNIT[\"degree\",0.0174532925199433]]";
    GeoMapf target(nullptr, 10, 10, 50.0f, 10.0f, 0.1f, -0.1f, wgs84_wkt);
    GeoMapf rain(nullptr, 5, 5, 50.0f, 10.0f, 0.1f, -0.1f, wgs84_wkt);

    for (int r = 0; r < 10; r++) {
        for (int c = 0; c < 10; c++) {
            target.data[r][c] = 100.0f;
        }
    }
    for (int r = 0; r < 5; r++) {
        for (int c = 0; c < 5; c++) {
            rain.data[r][c] = 40.0f;
        }
    }

    RainfallWarpResult res = WarpRainfallMapToDomain(&target, &rain, "partial_rain.tif", nullptr, &target);
    ASSERT_TRUE(res.success);
    ASSERT_NE(res.map, nullptr);
    EXPECT_TRUE(res.warped);
    EXPECT_TRUE(res.has_missing_data);
    EXPECT_NEAR(res.map->data[1][1], 40.0f, 1e-3f);
    EXPECT_FALSE(pcr::isMV(res.map->data[8][8]));
    EXPECT_NEAR(res.map->data[8][8], 0.0f, 1e-5f);
    delete res.map;
}

TEST(InputPrepareSuite, RainfallWarpInvalidCRSError) {
    //(the warping needs the GDAL drivers)
    FHTestInit();
    const std::string wgs84_wkt = "GEOGCS[\"WGS 84\",DATUM[\"WGS_1984\",SPHEROID[\"WGS 84\",6378137,298.257223563]],PRIMEM[\"Greenwich\",0],UNIT[\"degree\",0.0174532925199433]]";
    GeoMapf target(nullptr, 10, 10, 50.0f, 10.0f, 0.1f, -0.1f, wgs84_wkt);
    GeoMapf rain_no_crs(nullptr, 5, 5, 50.0f, 10.0f, 0.1f, -0.1f, "");

    RainfallWarpResult res = WarpRainfallMapToDomain(&target, &rain_no_crs, "no_crs_rain.tif", nullptr, &target);
    EXPECT_FALSE(res.success);
    EXPECT_EQ(res.map, nullptr);
    EXPECT_FALSE(res.error_message.empty());
}


