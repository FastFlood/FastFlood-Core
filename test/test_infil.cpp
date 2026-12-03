// main.cpp
// Standalone test for the EXACT GreenAndAmpt implementation and usage logic

#include <iostream>
#include <cmath>
#include <algorithm>
#include <tuple>
#include <utility>

// -----------------------------------------------------------------------------
// Dummy PCRaster replacement
// -----------------------------------------------------------------------------
namespace pcr
{
    inline bool isMV(float)
    {
        return false;
    }
}

// -----------------------------------------------------------------------------
// EXACT GreenAndAmpt implementation (copied)
// -----------------------------------------------------------------------------
inline static std::pair<float,float> GreenAndAmpt(
    float WFH,
    float water,
    float SD,
    float ksat,
    float ThetaS,
    float Theta,
    float psi,
    float dt)
{
    float wfhn = WFH;
    float watern = water;

    if(!pcr::isMV(WFH))
    {
        float space_infil = std::max((float) (0.0),(float)(SD - WFH));

        float GA_PSI = psi;
        float KSattop = ksat;
        float ksat_wfcomp = KSattop * (1.0f + (GA_PSI * std::max(0.00001f,(float)(ThetaS - Theta)))/(std::max(0.01f,(float)(WFH))));

        std::cout << ksat_wfcomp * 3600000 << std::endl;
        float infil_pot = std::min((float)(water),std::min((float)(space_infil * 0.5),(float)(ksat_wfcomp * dt)));

        watern = water - infil_pot;
        wfhn =  WFH + infil_pot/std::max(0.00001f,(ThetaS - Theta));
    }

    return std::pair<float,float>(wfhn,watern);
}

// -----------------------------------------------------------------------------
// Main test
// -----------------------------------------------------------------------------
int main()
{
    // -------------------------------------------------------------------------
    // Dummy inputs (matching your usage)
    // -------------------------------------------------------------------------

    float rain = 50.0f;          // mm/hour
    float duration = 10.0f;       // hours
    float shape = 5.0f;

    float infil = 30.0f;         // infiltration capacity mm/hour
    float infil_mult = 1.0f;

    float sm = 0.35f;            // soil moisture fraction [0-1]

    float layer2_depth = 0.035f;
    float layer2_ksat  = 30.0f;

    // -------------------------------------------------------------------------
    // EXACT parameter derivation from your code
    // -------------------------------------------------------------------------

    double ksat = infil; // in mm/hour

    double porosity =
        0.25 + 0.6 * std::pow((std::max(0.5,ksat)/7640.0),(0.2));

    double psi =
        250 * std::pow(60.0*std::max(0.5,ksat),-0.5)/100.0;

    ksat = infil/3600000.0; // in m/s

    // -------------------------------------------------------------------------
    // Time integration
    // -------------------------------------------------------------------------

    double t = 0.0;
    double timestep = 0.05 * 3600.0;

    float runoff = 0.0f;
    float wh_i = 0.0f;
    float wfh_i = 0.025f;

    int i_step = 0;

    double infil_total_local = 0.0;
    float wfd_final = 0.0f;

    while(t < std::min(240.0 * 3600.0, duration * 3600.0))
    {
        timestep = std::max(1.0,std::min(timestep,(std::min(240.0 * 3600.0, duration * 3600.0) - t)));
        // ---------------------------------------------------------------------
        // EXACT rainfall shape logic
        // ---------------------------------------------------------------------

        float rainh =
        (
            (shape <= 1.0) ?
            (
                rain * (1.0 - shape) +
                rain * shape * 2.0 *
                (
                    1.0 - std::abs(t - (duration * 1800.0)) /
                    (duration * 1800.0)
                )
            )
            :
            std::max
            (
                0.0,
                (rain * std::max(2.0f,shape)) *
                (
                    1.0 - std::abs(t - (duration * 1800.0)) /
                    (
                        (duration * 3600.0 * rain) /
                        (rain * std::max(2.0f,shape))
                    )
                )
            )
        );

        // water depth arriving this timestep
        wh_i = (rainh /(3600000.0)) * timestep;

        // ---------------------------------------------------------------------
        // EXACT layer switching logic
        // ---------------------------------------------------------------------

        float ksath = ksat;

        if (infil_total_local < layer2_depth && layer2_depth > 0.0)
        {
            ksath = layer2_ksat/3600000.0;
        }

        // ---------------------------------------------------------------------
        // EXACT Green-Ampt call
        // ---------------------------------------------------------------------

        std::pair<float,float> newstate =
            GreenAndAmpt(
                wfh_i,
                wh_i,
                1.5,
                ksath*infil_mult,
                porosity,
                sm*porosity,
                psi,
                timestep);

        wh_i = std::get<1>(newstate);
        runoff += wh_i;

        float new_wf = std::get<0>(newstate);

        infil_total_local +=
    (porosity - sm * porosity) * (new_wf - wfh_i);

        wfh_i = new_wf;

        wfd_final = new_wf;

        // ---------------------------------------------------------------------
        // Print timestep diagnostics
        // ---------------------------------------------------------------------

        std::cout
            << "Step: " << i_step
            << " | t(h): " << t / 3600.0
            << " | rainh(mm/h): " << rainh
            << " | wf(m): " << wfh_i
            << " | remaining water(m): " << wh_i
            << " | infil_total(m): " << infil_total_local
            << " | runoff_total(m): " << runoff
            << std::endl;

        i_step++;

        t += timestep;

        if(i_step >= 10)
        {
            timestep += 0.05 * 3600.0;
        }
    }

    // -------------------------------------------------------------------------
    // EXACT infil fraction computation
    // -------------------------------------------------------------------------

    float infil_frac =
        std::max(
            0.0,
            std::min(
                1.0,
                (infil_total_local * 1000.0)/(rain*duration)
            )
        );

    // -------------------------------------------------------------------------
    // Final summary
    // -------------------------------------------------------------------------

    std::cout << "\n==============================\n";
    std::cout << "FINAL RESULTS\n";
    std::cout << "==============================\n";

    std::cout << "Porosity          : " << porosity << std::endl;
    std::cout << "Psi               : " << psi << std::endl;
    std::cout << "Final wettingfront: " << wfd_final << " m" << std::endl;
    std::cout << "Total infiltration: " << infil_total_local << " m" << std::endl;
    std::cout << "Infiltration frac : " << infil_frac << std::endl;

    return 0;
}