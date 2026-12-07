#include <gtest/gtest.h>
#include <cmath>
#include <memory>
#include <vector>

#include "model/fastwildfire/fastwildfire.h"
#include "app/fwf_cli/fwfmodelinput.h"

// 1. Test GEV Quantile Calculation
TEST(FastWildfireTest, GEVQuantile)
{
    // Test with Gumbel limit (xi = 0)
    double q_gumbel = FastWildfireModel::calculateGEVQuantile(50.0, 30.0, 5.0, 0.0);
    double y50 = -std::log(1.0 - 1.0 / 50.0);
    double expected_gumbel = 30.0 - 5.0 * std::log(y50);
    EXPECT_NEAR(q_gumbel, expected_gumbel, 1e-4);

    // Test with Fréchet / heavy-tailed (xi > 0)
    double q_frechet = FastWildfireModel::calculateGEVQuantile(100.0, 35.0, 4.0, 0.1);
    EXPECT_GT(q_frechet, 35.0);

    // Higher return period must yield strictly higher extreme temperature
    double q2 = FastWildfireModel::calculateGEVQuantile(2.0, 30.0, 4.0, -0.05);
    double q50 = FastWildfireModel::calculateGEVQuantile(50.0, 30.0, 4.0, -0.05);
    EXPECT_GT(q50, q2);
}

// 2. Test Thermodynamic Relative Humidity (Magnus-Tetens)
TEST(FastWildfireTest, ThermodynamicRH)
{
    // If temp == dew point, RH is (almost) 100% (the dew point is kept 0.1 C below the temperature)
    double rh_sat = FastWildfireModel::calculateRelativeHumidity(20.0, 20.0);
    EXPECT_NEAR(rh_sat, 99.4, 0.2);

    // Extreme heat with moderate dewpoint -> very low RH
    double rh_dry = FastWildfireModel::calculateRelativeHumidity(42.0, 8.0);
    EXPECT_LT(rh_dry, 20.0);
    EXPECT_GE(rh_dry, 3.0); // Extreme floor

    // Ultra-dry condition clipped at the floor of 3.0%
    double rh_ultra_dry = FastWildfireModel::calculateRelativeHumidity(50.0, -40.0);
    EXPECT_EQ(rh_ultra_dry, 3.0);
}

// 3. Test Fosberg Fire Weather Index (FFWI)
TEST(FastWildfireTest, FosbergFFWI)
{
    // Low risk: cool, high RH, low wind
    double ffwi_low = FastWildfireModel::calculateFFWI(15.0, 80.0, 10.0);
    EXPECT_LT(ffwi_low, 15.0);

    // High catastrophic risk: hot (40 C), dry (10% RH), high wind (60 km/h)
    double ffwi_high = FastWildfireModel::calculateFFWI(40.0, 10.0, 60.0);
    EXPECT_GT(ffwi_high, 50.0);

    // Higher wind must strictly increase FFWI
    double ffwi_w1 = FastWildfireModel::calculateFFWI(35.0, 15.0, 20.0);
    double ffwi_w2 = FastWildfireModel::calculateFFWI(35.0, 15.0, 50.0);
    EXPECT_GT(ffwi_w2, ffwi_w1);
}

// 4. Test McArthur Forest Fire Danger Index (FFDI Mark 5)
TEST(FastWildfireTest, McArthurFFDI)
{
    // Catastrophic conditions: T=40 C, RH=10%, V=50 km/h, DF=10.0
    double ffdi_cat = FastWildfireModel::calculateFFDI(40.0, 10.0, 50.0, 10.0);
    EXPECT_GT(ffdi_cat, 75.0);

    // Mild conditions
    double ffdi_mild = FastWildfireModel::calculateFFDI(20.0, 60.0, 10.0, 5.0);
    EXPECT_LT(ffdi_mild, 10.0);

    // Higher drought factor strictly increases FFDI
    double ffdi_df5 = FastWildfireModel::calculateFFDI(35.0, 20.0, 30.0, 5.0);
    double ffdi_df10 = FastWildfireModel::calculateFFDI(35.0, 20.0, 30.0, 10.0);
    EXPECT_GT(ffdi_df10, ffdi_df5);
}

// 5. Test Normalized Hybrid Hazard Parameter
TEST(FastWildfireTest, HybridHazard)
{
    double ffwi = 50.0;
    double ffdi = 80.0;
    double hyb = FastWildfireModel::calculateHybridHazard(ffwi, ffdi);
    double expected_hyb = 0.5 * (1.0 - std::exp(-std::pow(50.0 / 70.0, 1.2))) + 0.5 * (1.0 - std::exp(-std::pow(80.0 / 70.0, 1.2)));
    EXPECT_NEAR(hyb, expected_hyb, 1e-4);
    EXPECT_GE(hyb, 0.0);
    EXPECT_LE(hyb, 1.0);
}

// 6. Test Wind Alignment and Slope Factors
TEST(FastWildfireTest, DirectionalFactors)
{
    // Downwind direction = 180 (propagating South).
    // Step towards South (azimuth 180) -> alignment = 1.0 (maximum)
    double aw_downwind = FastWildfireModel::calculateWindAlignmentFactor(180.0, 180.0, 40.0);
    EXPECT_NEAR(aw_downwind, 1.0, 1e-3);

    // Step towards North (azimuth 0, into the wind) -> alignment < 0.2
    double aw_upwind = FastWildfireModel::calculateWindAlignmentFactor(0.0, 180.0, 40.0);
    EXPECT_LT(aw_upwind, aw_downwind);
    EXPECT_GE(aw_upwind, 0.05);

    // Slope factor: uphill (elev increases from 100m to 120m over 20m) -> accelerates fire spread
    double az_uphill = FastWildfireModel::calculateTopographicSlopeFactor(100.0, 120.0, 20.0);
    // Flat ground -> factor = 1.0
    double az_flat = FastWildfireModel::calculateTopographicSlopeFactor(100.0, 100.0, 20.0);
    EXPECT_NEAR(az_flat, 1.0, 1e-3);
    EXPECT_GT(az_uphill, 1.0);
}

// 7. Test Fast Sweeping Method (FSM) Solver and Connected Landscape Risk
TEST(FastWildfireTest, FastSweepingSolverAndAdaptation)
{
    // Create a 20x20 synthetic grid
    std::vector<float> data(400, 50.0f);
    auto dem = std::make_shared<GeoMapf>(data.data(), 20, 20, 400.0f, 0.0f, 20.0f, -20.0f, "EPSG:3857");
    auto fuel_base = dem->GetCopySP0();
    auto fuel_adapt = dem->GetCopySP0();

    for (int r = 0; r < 20; ++r)
    {
        for (int c = 0; c < 20; ++c)
        {
            dem->data[r][c] = 50.0f + static_cast<float>(r) * 1.5f; // Gentle slope
            fuel_base->data[r][c] = 0.85f; // Continuous forest
            fuel_adapt->data[r][c] = 0.85f;
        }
    }

    // Apply a wide fuel break across row 10 in the adapted fuel layer
    for (int c = 0; c < 20; ++c)
    {
        fuel_adapt->data[10][c] = 0.01f; // Cleared fuelbreak barrier
    }

    FastWildfireModel::WildfireParameters params;
    params.return_period_ext = 50.0;
    params.return_period_comp = 2.0;
    params.drought_factor = 10.0;
    params.omega = 0.5;
    params.tau_0 = 1000.0;
    params.single_sector = 0; // Sector 0: wind from North (0 deg) spreading South (180 deg)
    params.log_verbose = false;

    std::vector<std::shared_ptr<GeoMapf>> w_ext(12, dem->GetCopySP(50.0f));
    std::vector<std::shared_ptr<GeoMapf>> w_comp(12, dem->GetCopySP(20.0f));
    std::vector<std::shared_ptr<GeoMapf>> fw(12, nullptr);

    FastWildfireModel::WildfireModelOutputs out_base;
    int ret1 = FastWildfireModel::RunFastWildfire(
        dem, fuel_base, nullptr,
        dem->GetCopySP(38.0f), dem->GetCopySP(30.0f), dem->GetCopySP(10.0f),
        w_ext, w_comp, fw, nullptr, params, out_base);
    EXPECT_EQ(ret1, 0);

    FastWildfireModel::WildfireModelOutputs out_adapt;
    int ret2 = FastWildfireModel::RunFastWildfire(
        dem, fuel_adapt, nullptr,
        dem->GetCopySP(38.0f), dem->GetCopySP(30.0f), dem->GetCopySP(10.0f),
        w_ext, w_comp, fw, nullptr, params, out_adapt);
    EXPECT_EQ(ret2, 0);

    ASSERT_TRUE(out_base.ConnectedRisk_env != nullptr);
    ASSERT_TRUE(out_adapt.ConnectedRisk_env != nullptr);

    // Upwind cells (rows 0-5) have a substantial risk in both (about 0.19 since the recalibration of 2026-11)
    EXPECT_GT(out_base.ConnectedRisk_env->data[2][10], 0.15f);

    // Downwind of fuelbreak (row 15), adapted risk should be strictly lower than baseline risk
    float j_base_downwind = out_base.ConnectedRisk_env->data[15][10];
    float j_adapt_downwind = out_adapt.ConnectedRisk_env->data[15][10];
    EXPECT_GT(j_base_downwind, j_adapt_downwind);

    // Adaptation benefit Delta J must be positive downwind
    float delta_j = j_base_downwind - j_adapt_downwind;
    EXPECT_GT(delta_j, 0.05f);
}
