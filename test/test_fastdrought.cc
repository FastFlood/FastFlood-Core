#include <gtest/gtest.h>
#include <cmath>
#include <memory>
#include <vector>
#include <numeric>

#include "model/fastdrought/fastdrought.h"

// 1. Test Normal Quantile and Normal CDF Clamping
TEST(FastDroughtTest, NormalQuantileAndCDFClamping)
{
    // Extreme lower tail must be clamped to -3.00, not -3.72
    float q_zero = FastDrought::NormalQuantile(0.00001f);
    EXPECT_FLOAT_EQ(q_zero, -3.00f);

    float q_low = FastDrought::NormalQuantile(0.00135f);
    EXPECT_NEAR(q_low, -3.00f, 0.01f);

    // Median (p = 0.5) must be 0.0
    float q_mid = FastDrought::NormalQuantile(0.5f);
    EXPECT_NEAR(q_mid, 0.0f, 1e-4f);

    // Extreme upper tail must be clamped to +3.00
    float q_high = FastDrought::NormalQuantile(0.9999f);
    EXPECT_FLOAT_EQ(q_high, 3.00f);

    // NormalCDF round-trip
    float p_orig = 0.05f;
    float z_val = FastDrought::NormalQuantile(p_orig);
    float p_recon = FastDrought::NormalCDF(z_val);
    EXPECT_NEAR(p_recon, p_orig, 1e-3f);
}

// 2. Test 3-Parameter Log-Logistic CDF and Smooth Tail Continuation
TEST(FastDroughtTest, LogLogisticCDFAndTailContinuation)
{
    float alpha = 65.0f;
    float beta = 2.15f;
    float gamma = -120.0f;

    // Normal range: D > gamma
    float cdf_normal = FastDrought::DeficitToLogLogisticCDF(-55.0f, alpha, beta, gamma); // D - gamma = 65 = alpha
    EXPECT_NEAR(cdf_normal, 0.50f, 0.01f);

    // SPEI at median must be ~0.0
    float spei_med = FastDrought::DeficitToSPEI(gamma + alpha, alpha, beta, gamma);
    EXPECT_NEAR(spei_med, 0.0f, 0.02f);

    // Deficit strictly below physical floor gamma: must NOT crash or step cliff to -3.72
    float cdf_below_gamma = FastDrought::DeficitToLogLogisticCDF(gamma - 10.0f, alpha, beta, gamma);
    EXPECT_GE(cdf_below_gamma, 0.00135f);
    EXPECT_LE(cdf_below_gamma, 0.002f);

    float spei_extreme = FastDrought::DeficitToSPEI(gamma - 25.0f, alpha, beta, gamma);
    EXPECT_GE(spei_extreme, -3.00f);
    EXPECT_LE(spei_extreme, -2.85f);

    // SPEIToDeficit round-trip
    float spei_target = -1.50f;
    float def = FastDrought::SPEIToDeficit(spei_target, alpha, beta, gamma);
    float spei_back = FastDrought::DeficitToSPEI(def, alpha, beta, gamma);
    EXPECT_NEAR(spei_back, spei_target, 0.05f);
}

// 3. Test Thermodynamic PET Climate Multiplier
TEST(FastDroughtTest, PETClimateMultiplier)
{
    // Baseline: dT = 0, wind = 1.0 -> multiplier = 1.0
    float m_base = FastDrought::ComputePETClimateMultiplier(0.0f, 1.0f);
    EXPECT_FLOAT_EQ(m_base, 1.0f);

    // +2 deg C warming -> 5.5% increase in PET (2.75% per deg C)
    float m_warm = FastDrought::ComputePETClimateMultiplier(2.0f, 1.0f);
    EXPECT_NEAR(m_warm, 1.055f, 0.001f);

    // +4 deg C warming and +10% wind speed
    float m_both = FastDrought::ComputePETClimateMultiplier(4.0f, 1.10f);
    EXPECT_GT(m_both, 1.12f);
    EXPECT_LE(m_both, 2.50f);
}

// 4. Test FAO-56 Root-Zone Soil Moisture Buffering
TEST(FastDroughtTest, SoilMoistureBuffering)
{
    // Wilting point (SM = 0.10): buffer should be 0 mm
    float buf_pwp = FastDrought::ComputeAvailableSoilWaterBuffer(0.10f, 0.60f);
    EXPECT_FLOAT_EQ(buf_pwp, 0.0f);

    // Saturated / high moisture (SM = 0.35, depth = 0.60m):
    // excess = 0.25, buffer = 0.25 * 0.60 * 1000 = 150 mm
    float buf_mid = FastDrought::ComputeAvailableSoilWaterBuffer(0.35f, 0.60f);
    EXPECT_NEAR(buf_mid, 150.0f, 0.5f);

    // Buffer is capped at 180 mm/month
    float buf_max = FastDrought::ComputeAvailableSoilWaterBuffer(0.55f, 1.0f);
    EXPECT_FLOAT_EQ(buf_max, 180.0f);
}

// 5. Test Agricultural Water Balance
TEST(FastDroughtTest, AgriculturalWaterBalance)
{
    float alpha = 65.0f;
    float beta = 2.15f;
    float gamma = -140.0f;

    // Severe atmospheric deficit: P = 10, PET = 110 -> d_met = -100 mm
    // With SM = 0.25 (excess = 0.15, buffer = 90 mm)
    auto res = FastDrought::CalculateAgriculturalWaterBalance(10.0f, 110.0f, 0.25f, alpha, beta, gamma);
    EXPECT_FLOAT_EQ(res.met_deficit, -100.0f);
    EXPECT_FLOAT_EQ(res.soil_buffer_used, 90.0f);
    EXPECT_NEAR(res.agri_deficit, -10.0f, 0.1f);
    // Agricultural SPEI should be significantly milder than meteorological SPEI
    EXPECT_GT(res.agri_spei, res.met_spei);
}

// 6. Test Macro-Climatic Regimes in Annual Climatology
TEST(FastDroughtTest, AnnualClimatologyRegimes)
{
    // Amazon Basin (Wet Tropics: lat -3.0, lng -60.0): rain should exceed PET, no annual deficit
    auto clim_amazon = FastDrought::GetAnnualClimatology(-3.0, -60.0);
    int amazon_deficits = 0;
    for (const auto& cp : clim_amazon) {
        if (cp.is_deficit) amazon_deficits++;
    }
    EXPECT_EQ(amazon_deficits, 0);

    // Mediterranean (Athens, Greece: lat 38.0, lng 23.7): dry hot summer, wet winter
    auto clim_med = FastDrought::GetAnnualClimatology(38.0, 23.7);
    int med_deficits = 0;
    for (const auto& cp : clim_med) {
        if (cp.is_deficit) med_deficits++;
    }
    EXPECT_GT(med_deficits, 0);
    // Summer months (Jun-Aug, index 5..7) must have significant deficits
    EXPECT_TRUE(clim_med[6].is_deficit); // July

    // Sahara / Hyper-Arid (Cairo, Egypt: lat 30.0, lng 31.2): year-round high deficit
    auto clim_sahara = FastDrought::GetAnnualClimatology(30.0, 31.2);
    int sahara_deficits = 0;
    for (const auto& cp : clim_sahara) {
        if (cp.is_deficit) sahara_deficits++;
    }
    EXPECT_GE(sahara_deficits, 10);
}

// 7. Test Extreme Value Order Statistics for Peak SPEI
TEST(FastDroughtTest, TargetProbabilityPeakSPEI)
{
    float peak_r1 = FastDrought::GetTargetProbabilityPeakSPEI(1);
    float peak_r10 = FastDrought::GetTargetProbabilityPeakSPEI(10);
    float peak_r20 = FastDrought::GetTargetProbabilityPeakSPEI(20);

    // Rank 1 (1-in-50 yr) must be worst (~ -2.38)
    EXPECT_NEAR(peak_r1, -2.38f, 0.15f);
    // Rank 20 (1-in-2.2 yr) must be mildest (~ -1.08)
    EXPECT_NEAR(peak_r20, -1.08f, 0.15f);
    // Monotonic scaling across ranks
    EXPECT_LT(peak_r1, peak_r10);
    EXPECT_LT(peak_r10, peak_r20);
}

// 8. Test 12-Month Progression Hydrograph Generation
TEST(FastDroughtTest, ProgressionHydrographProperties)
{
    auto params = FastDrought::GenerateSyntheticDroughtParams(52.0, 5.0); // Netherlands
    auto baseline_sm = FastDrought::GenerateSyntheticSoilMoisture(52.0, 5.0);
    auto annual_clim = FastDrought::GetAnnualClimatology(52.0, 5.0);

    float target_peak = -2.25f;
    auto ev = FastDrought::BuildDroughtProgressionHydrograph(1, target_peak, params, baseline_sm, annual_clim);

    EXPECT_EQ(ev.months.size(), 12);
    EXPECT_GE(ev.duration, 2);
    EXPECT_NEAR(ev.peak_intensity, target_peak, 0.15f);
    EXPECT_GT(ev.total_deficit_mm, 0.0f);
    EXPECT_GT(ev.agri_peak_intensity, ev.peak_intensity); // Agricultural drought buffered
    EXPECT_GE(ev.soil_buffer_mitigated_mm, 0.0f);

    // P - PET === Deficit identically across all 12 months
    for (const auto& m : ev.months) {
        EXPECT_NEAR(m.precipitation - m.pet, m.deficit, 0.05f);
        EXPECT_GE(m.precipitation, 0.0f);
        EXPECT_GE(m.pet, 0.0f);
    }
}

// 9. Test Blending Real Historical Features with Synthetic Distributions
TEST(FastDroughtTest, BlendRealAndSyntheticTopEvents)
{
    auto params = FastDrought::GenerateSyntheticDroughtParams(40.4, -3.7); // Madrid, Spain
    std::vector<FastDrought::HistoricalEventFeature> real_feats(20);

    // Real event 1: summer drought peaking in July (month idx 6)
    real_feats[0].rank = 1;
    real_feats[0].peak_month = 6;
    real_feats[0].peak_spei = -2.75f; // Clamped in raw COG
    real_feats[0].duration = 5;
    real_feats[0].has_data = true;

    // Real event 2: spring drought peaking in April (month idx 3)
    real_feats[1].rank = 2;
    real_feats[1].peak_month = 3;
    real_feats[1].peak_spei = -1.95f;
    real_feats[1].duration = 4;
    real_feats[1].has_data = true;

    auto events = FastDrought::BlendRealAndSyntheticTopEvents(params, real_feats, 20);

    EXPECT_EQ(events.size(), 20);
    // Strict ranking from worst to mildest
    for (size_t i = 1; i < events.size(); ++i) {
        EXPECT_GE(events[i].peak_intensity, events[i - 1].peak_intensity);
        EXPECT_EQ(events[i].rank, static_cast<int>(i + 1));
    }

    // Clamped peak (-2.75) tempered into physically realistic extreme (-2.30 to -2.45)
    EXPECT_GT(events[0].peak_intensity, -2.60f);
    EXPECT_LE(events[0].peak_intensity, -2.20f);
}

// 10. Test Physical Scenario Simulation Engine
TEST(FastDroughtTest, ScenarioSimulationEngine)
{
    auto params = FastDrought::GenerateSyntheticDroughtParams(45.0, 9.0); // Po Valley, Italy
    auto events = FastDrought::GenerateSyntheticTopEvents(params, 5);

    FastDrought::DroughtScenarioModifiers mod;
    mod.delta_temp_c = 2.5f;             // +2.5 C warming
    mod.rain_multiplier = 0.90f;         // -10% rain
    mod.irrigation_supply_mm = 20.0f;    // +20 mm/mo irrigation
    mod.et_reduction_fraction = 0.15f;   // 15% ET reduction from mulch
    mod.soil_retention_buffer_mm = 15.0f;// 15 mm retention

    auto eval = FastDrought::SimulateDroughtScenario(events, params, mod);
    EXPECT_EQ(eval.size(), 5);

    for (const auto& es : eval) {
        // Net benefit should be positive due to irrigation and retention
        EXPECT_GE(es.net_benefit_mm, 0.0f);
        EXPECT_GE(es.soil_buffer_mitigated_mm, 0.0f);
        EXPECT_EQ(es.months.size(), 12);

        // Verification of baseline vs scenario metrics
        EXPECT_LE(es.baseline_peak_spei, 0.0f);
        EXPECT_LE(es.scenario_peak_spei, 0.0f);
    }
}

// 11. Test Site Drought Risk Scoring Calibration
TEST(FastDroughtTest, SiteDroughtRiskScoreCalibration)
{
    // High-risk Mediterranean location (Spain)
    auto params_spain = FastDrought::GenerateSyntheticDroughtParams(37.5, -3.5);
    auto events_spain = FastDrought::GenerateSyntheticTopEvents(params_spain, 20);
    auto risk_spain = FastDrought::CalculateSiteDroughtRiskScore(params_spain, events_spain);

    EXPECT_GE(risk_spain.score, 50); // Should be High or Extreme
    EXPECT_TRUE(risk_spain.level == "High" || risk_spain.level == "Extreme");
    EXPECT_GT(risk_spain.annual_deficit_months, 3);
    EXPECT_LE(risk_spain.drought_frequency_years, 20);

    // Low-risk Oceanic / Wet location (Western Ireland: lat 53.5, lng -9.5)
    auto params_ireland = FastDrought::GenerateSyntheticDroughtParams(53.5, -9.5);
    auto events_ireland = FastDrought::GenerateSyntheticTopEvents(params_ireland, 20);
    auto risk_ireland = FastDrought::CalculateSiteDroughtRiskScore(params_ireland, events_ireland);

    EXPECT_LT(risk_ireland.score, 50); // Low or Moderate (the classes of the model: Moderate is 20 to 49)
    EXPECT_LT(risk_ireland.score, risk_spain.score);
    EXPECT_TRUE(risk_ireland.level == "Low" || risk_ireland.level == "Moderate");
}
