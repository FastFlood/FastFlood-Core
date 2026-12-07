#include <gtest/gtest.h>
#include "geospatial/map/map.h"

TEST(MapSuite, BasicCreation) {
    float data[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    GeoMap<float> map(data, 2, 2, 50.0f, 4.0f, 10.0f, -10.0f, "EPSG:4326");
    EXPECT_EQ(map.nrCols(), 2);
    EXPECT_EQ(map.nrRows(), 2);
    EXPECT_DOUBLE_EQ(map.north(), 50.0);
    EXPECT_DOUBLE_EQ(map.west(), 4.0);
    EXPECT_DOUBLE_EQ(map.cellSizeX(), 10.0);
    EXPECT_DOUBLE_EQ(map.cellSizeY(), -10.0);
}

TEST(MapSuite, Arithmetic) {
    float data1[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    GeoMap<float> map1(data1, 2, 2, 50.0f, 4.0f, 10.0f, -10.0f, "EPSG:4326");

    GeoMap<float> map2 = map1 + 5.0f;
    EXPECT_FLOAT_EQ(map2.data[0][0], 6.0f);
    EXPECT_FLOAT_EQ(map2.data[1][1], 9.0f);
}

#include "algorithms/rasteralgorithms/shadowmaps.h"

TEST(SolarSuite, SolarPositionAndDaylight) {
    // Summer solstice near noon at mid-latitudes: high elevation
    auto posSummerNoon = SolarShadow::solarPosition(51.5555, 5.0913, 2026, 6, 21, 11.7);
    EXPECT_GT(posSummerNoon.elevationDeg, 55.0);

    // Winter midnight: well below horizon
    auto posWinterNight = SolarShadow::solarPosition(51.5555, 5.0913, 2026, 12, 21, 0.0);
    EXPECT_LT(posWinterNight.elevationDeg, 0.0);

    // Daylight hours: summer > 15h, winter < 9h at latitude 51.5
    double daylightSummer = SolarShadow::daylightHours(51.5555, 2026, 6, 21);
    EXPECT_GT(daylightSummer, 15.0);
    EXPECT_LT(daylightSummer, 18.0);

    double daylightWinter = SolarShadow::daylightHours(51.5555, 2026, 12, 21);
    EXPECT_GT(daylightWinter, 6.5);
    EXPECT_LT(daylightWinter, 9.0);
}

TEST(SolarSuite, ShadowMapFlatTerrain) {
    float data[9] = {
        50.0f, 50.0f, 50.0f,
        50.0f, 50.0f, 50.0f,
        50.0f, 50.0f, 50.0f
    };
    auto dem = std::make_shared<GeoMapf>(data, 3, 3, 50.0f, 4.0f, 10.0f, -10.0f, "");

    // Sun above horizon -> all cells illuminated
    auto lit = SolarShadow::shadowMap(dem, 180.0, 45.0);
    ASSERT_NE(lit, nullptr);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            EXPECT_FLOAT_EQ(lit->data[r][c], 1.0f);
        }
    }

    // Sun below horizon -> all cells 0.0
    auto dark = SolarShadow::shadowMap(dem, 180.0, -10.0);
    ASSERT_NE(dark, nullptr);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            EXPECT_FLOAT_EQ(dark->data[r][c], 0.0f);
        }
    }
}

TEST(SolarSuite, ShadowMapCliff) {
    // 1 row, 5 columns: cliff at column 0 (height 100), ground at cols 1..4 (height 0)
    // Cell size = 10m
    float data[5] = { 100.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    auto dem = std::make_shared<GeoMapf>(data, 5, 1, 50.0f, 4.0f, 10.0f, -10.0f, "");

    // Sun from West (azimuth 270):
    // Col 0 faces sun. Cols 1..4 are downwind of the 100m cliff.
    // At solar elevation 14 degrees (slope ~ 0.25):
    // Col 1 (10m away): slope = 100 / 10 = 10.0 > 0.25 -> shadowed
    // Col 2 (20m away): slope = 100 / 20 = 5.0 > 0.25 -> shadowed
    // Col 4 (40m away): slope = 100 / 40 = 2.5 > 0.25 -> shadowed
    auto shadowLow = SolarShadow::shadowMap(dem, 270.0, 14.0);
    ASSERT_NE(shadowLow, nullptr);
    EXPECT_FLOAT_EQ(shadowLow->data[0][0], 1.0f); // Top of cliff
    EXPECT_FLOAT_EQ(shadowLow->data[0][1], 0.0f); // In shadow
    EXPECT_FLOAT_EQ(shadowLow->data[0][2], 0.0f); // In shadow
    EXPECT_FLOAT_EQ(shadowLow->data[0][3], 0.0f); // In shadow
    EXPECT_FLOAT_EQ(shadowLow->data[0][4], 0.0f); // In shadow

    // With sun near overhead (elevation 85 deg, tan(85) ~= 11.43):
    // Even col 1 (slope 10.0 < 11.43) is illuminated!
    auto shadowHigh = SolarShadow::shadowMap(dem, 270.0, 85.0);
    ASSERT_NE(shadowHigh, nullptr);
    EXPECT_FLOAT_EQ(shadowHigh->data[0][0], 1.0f);
    EXPECT_FLOAT_EQ(shadowHigh->data[0][1], 1.0f);
}

TEST(SolarSuite, DailySunHoursAndMissingValues) {
    float data[4] = { 10.0f, 10.0f, 10.0f, 10.0f };
    auto dem = std::make_shared<GeoMapf>(data, 2, 2, 51.5555f, 5.0913f, 10.0f, -10.0f, "");
    pcr::setMV(dem->data[1][1]); // set bottom-right cell to MV

    auto sunHours = SolarShadow::dailySunHours(dem, 51.5555, 5.0913, 2026, 6, 21, 12);
    ASSERT_NE(sunHours, nullptr);

    double daylight = SolarShadow::daylightHours(51.5555, 2026, 6, 21);
    EXPECT_GT(sunHours->data[0][0], 0.0f);
    EXPECT_LE(sunHours->data[0][0], daylight + 1e-4);
    EXPECT_TRUE(pcr::isMV(sunHours->data[1][1]));

    // Also test single-threaded / shadowMap MV propagation
    auto sm = SolarShadow::shadowMap(dem, 180.0, 45.0);
    ASSERT_NE(sm, nullptr);
    EXPECT_FLOAT_EQ(sm->data[0][0], 1.0f);
    EXPECT_TRUE(pcr::isMV(sm->data[1][1]));
}

#include "algorithms/rasteralgorithms/mapdistance.h"

TEST(MapDistanceSuite, DistanceTransformFastSweeping) {
    // 1 row, 5 cols: col 0 is land (1.0), cols 1..4 are water (0.0)
    float data[5] = { 1.0f, 0.0f, 0.0f, 0.0f, 0.0f };
    GeoMapf mask(data, 5, 1, 0.0f, 0.0f, 10.0f, -10.0f, "");

    GeoMapf * dist = DistanceTransform(&mask, 10.0f, 2);
    ASSERT_NE(dist, nullptr);

    EXPECT_FLOAT_EQ(dist->data[0][0], 0.0f);
    EXPECT_NEAR(dist->data[0][1], 10.0f, 1e-3);
    EXPECT_NEAR(dist->data[0][2], 20.0f, 1e-3);
    EXPECT_NEAR(dist->data[0][3], 30.0f, 1e-3);
    EXPECT_NEAR(dist->data[0][4], 40.0f, 1e-3);

    delete dist;
}

#include "algorithms/rasteralgorithms/griddistance.h"

// the distance transforms against the distance to every target: exact; jump flooding nearly always exact; fast
// sweeping within a cell or two
TEST(MapDistanceSuite, DistanceTransformsAgainstBruteForce) {
    const int R = 61, C = 83;
    const double dx = 2.0, dy = 3.0;
    std::vector<char> t((size_t)(R) * C, 0);
    std::vector<std::pair<int,int>> pts;
    unsigned s = 7;
    for (int k = 0; k < 25; ++k) {
        s = s * 1103515245u + 12345u; int r = (int)((s >> 8) % R);
        s = s * 1103515245u + 12345u; int c = (int)((s >> 8) % C);
        t[(size_t)(r) * C + c] = 1; pts.push_back({r, c});
    }
    std::vector<int> nearest((size_t)(R) * C, -1);
    for (size_t i = 0; i < t.size(); ++i) if (t[i]) nearest[i] = (int)(i);
    std::vector<float> j = griddist::JumpFloodCpu(nearest, R, C, dx, dy);
    std::vector<float> w = griddist::SweepDistance(t, R, C, dx, dy);
    std::vector<float> e = griddist::ExactDistance(t, R, C, dx, dy);
    size_t wrong = 0;
    for (int r = 0; r < R; ++r) {
        for (int c = 0; c < C; ++c) {
            double b = 1e300;
            for (auto & p : pts) { double a = (r - p.first) * dy, q = (c - p.second) * dx; b = std::min(b, a * a + q * q); }
            b = std::sqrt(b);
            size_t i = (size_t)(r) * C + c;
            if (std::fabs(j[i] - b) > 1e-3) wrong++;
            EXPECT_NEAR(e[i], b, 1e-3);
            EXPECT_NEAR(w[i], b, 2.0 * std::max(dx, dy));
            ASSERT_GE(nearest[i], 0);
            EXPECT_EQ(t[(size_t)(nearest[i])], 1);
        }
    }
    EXPECT_LE(wrong, (size_t)(R * C / 1000));
}

TEST(MapDistanceSuite, EstimateBathymetrySeamlessAndEdgePreservation) {
    // 5 rows, 8 cols, cell size = 10m
    // Land at (2, 1) and (2, 2) at elevation 1.0m. All other cells are MV.
    const int rows = 5;
    const int cols = 8;
    float data[rows * cols];
    for (int i = 0; i < rows * cols; ++i) {
        data[i] = 0.0f;
    }
    GeoMapf dem(data, cols, rows, 0.0f, 0.0f, 10.0f, -10.0f, "");
    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            if (r == 2 && (c == 1 || c == 2)) {
                dem.data[r][c] = 1.0f; // Land
            } else {
                pcr::setMV(dem.data[r][c]); // Water / MV
            }
        }
    }

    // Gradient = 0.15, max_dist = 25m (so d = 10m and d = 20m are filled, d >= 30m remain MV)
    EstimateBathymetry(&dem, 0.15f, 25.0f);

    // 1. Original land must remain intact
    EXPECT_NEAR(dem.data[2][1], 1.0f, 0.1);
    EXPECT_NEAR(dem.data[2][2], 1.0f, 0.1);

    // 2. Interior cell adjacent to land (2, 3) is at distance ~10m <= 25m: must be filled
    EXPECT_FALSE(pcr::isMV(dem.data[2][3]));
    EXPECT_LT(dem.data[2][3], 1.0f);

    // 3. Cell at (2, 4) is at distance ~20m <= 25m: must be filled and deeper than (2, 3)
    EXPECT_FALSE(pcr::isMV(dem.data[2][4]));
    EXPECT_LT(dem.data[2][4], dem.data[2][3]);

    // 4. Cell at (2, 5) is at distance ~30m > 25m: MUST REMAIN MV
    EXPECT_TRUE(pcr::isMV(dem.data[2][5]));

    // 5. Domain edge MV cells: MUST REMAIN MV
    // Top edge (row 0)
    EXPECT_TRUE(pcr::isMV(dem.data[0][2]));
    // Bottom edge (row 4)
    EXPECT_TRUE(pcr::isMV(dem.data[4][2]));
    // Left edge (col 0)
    EXPECT_TRUE(pcr::isMV(dem.data[2][0]));
    // Right edge (col 7)
    EXPECT_TRUE(pcr::isMV(dem.data[2][7]));
}

#include "util/textnumber.h"

// numbers from text without exceptions: as std::stod and std::stoi read them, false when there is none
TEST(TextNumberSuite, AsStodWithoutExceptions) {
    double d = -1.0;
    EXPECT_TRUE(TryParseNumber(std::string(" 12.5m"), d));
    EXPECT_DOUBLE_EQ(d, 12.5);
    d = -1.0;
    EXPECT_FALSE(TryParseNumber(std::string("abc"), d));
    EXPECT_DOUBLE_EQ(d, -1.0);
    EXPECT_FALSE(TryParseNumber(std::string(""), d));
    int i = 7;
    EXPECT_TRUE(TryParseNumber(std::string("42.9"), i));
    EXPECT_EQ(i, 42);
    EXPECT_FALSE(TryParseNumber(std::string("99999999999"), i));
    EXPECT_EQ(i, 42);
    float f = 0.0f;
    EXPECT_FALSE(TryParseNumber(std::string("1e60"), f));
    EXPECT_TRUE(TryParseWholeNumber(std::string(" 3.5 "), d));
    EXPECT_FALSE(TryParseWholeNumber(std::string("3.5x"), d));
    EXPECT_EQ(NumberOr<int>("x", 5), 5);
    EXPECT_EQ(NumberOr<int>("8", 5), 8);
}

#include "common/threading/background.h"

// tasks in the background: they run, an exception in one is caught (it does not end the program), and they are counted
TEST(BackgroundSuite, TasksRunAndFailuresAreCaught) {
    std::atomic<int> sum{0};
    for (int i = 1; i <= 4; ++i) {
        EXPECT_TRUE(FHRunInBackground([&sum, i]() { sum += i; }, "adding"));
    }
    EXPECT_TRUE(FHRunInBackground([]() { throw std::runtime_error("on purpose"); }, "a task that fails"));
    for (int k = 0; k < 500 && FHBackgroundRunning() > 0; ++k) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    EXPECT_EQ(FHBackgroundRunning(), 0);
    EXPECT_EQ(sum.load(), 10);
    EXPECT_FALSE(FHBackgroundStopping());
}
