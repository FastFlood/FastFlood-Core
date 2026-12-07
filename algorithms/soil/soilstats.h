#pragma once

extern "C"
{
    

// Helper: convert SoilGrids OC stock (t/ha) for a layer to percent organic matter (% OM by weight)
// Formula derivation:
//   %OC = OC_t_ha / (depth_cm * bulk_density_g_cm3)
// where OC_t_ha is t/ha, depth_cm is cm, bulk_density in g/cm3.
// Then %OM = 1.724 * %OC (Van Bemmelen)
inline float OC_t_ha_to_percent_OM(float OC_t_ha, float depth_cm, float bulk_density_g_cm3)
{
    if (OC_t_ha <= 0.0f || depth_cm <= 0.0f || bulk_density_g_cm3 <= 0.0f) return 0.0f;
    float percent_OC = OC_t_ha / (depth_cm * bulk_density_g_cm3); // this returns %OC directly (not fraction)
    float percent_OM = 1.724f * percent_OC;
    // keep within plausible bounds (Saxton excluded OM > 8% in regression; we clamp to 8)
    if (percent_OM > 8.0f) percent_OM = 8.0f;
    if (percent_OM < 0.0f) percent_OM = 0.0f;
    return percent_OM;
}

#include <algorithm>
#include <cmath>
#include <vector>

// Assuming the pcr header is available in your environment
// If not, replace with: #define pcr_isMV(x) (std::isnan(x))
// #include "pcr.h"

inline void EMSCRIPTEN_KEEPALIVE SaxtonKSat_corrected(float * ret, float * rettheta, float * in_SILT, float * in_CLAY, float * in_ORGANIC, int w, int h, float in_dx, float densityfactor)
{
    const int total_cells = w * h;
    const float ONE_OVER_265 = 1.0f / 2.65f; // Optimization: Precompute division

    for(int index = 0; index < total_cells; index++) {

        // 1. Check for Missing Values (MV) immediately to skip processing
        if(pcr::isMV(in_ORGANIC[index]) || pcr::isMV(in_CLAY[index]) || pcr::isMV(in_SILT[index])) {
             pcr::setMV(ret[index]);
             if(rettheta) pcr::setMV(rettheta[index]);
             continue;
        }

        // 2. Input Normalization
        // Standardize inputs to Fractions (0.0 - 1.0).
        // NOTE: The logic error of clamping to 0.1f is fixed here. Clamping to 0.0f.
        float C_raw  = in_CLAY[index] / 100.0f;
        float Si_raw = in_SILT[index] / 100.0f;

        // Clamp inputs to valid ranges
        float C  = std::max(0.0f, std::min(1.0f, C_raw));
        float Si = std::max(0.0f, std::min(1.0f, Si_raw));
        float S  = std::max(0.0f, std::min(1.0f, 1.0f - C - Si));

        // Normalize so C + Si + S = 1.0
        float total_texture = C + Si + S;
        if(total_texture > 0.00001f && std::abs(total_texture - 1.0f) > 0.0001f) {
            C  /= total_texture;
            Si /= total_texture;
            S  /= total_texture;
        }

        // 3. Organic Matter Calculation
        // Organic Carbon to Organic Matter.
        // Saxton 2006 inputs: S, C are Fractions (0-1); OM is PERCENT (0-100).
        float OM =  1.724f * in_ORGANIC[index] /  (0.2 * 1000.0f); // Assuming input is mg/kg or similar scaling to %
        OM = std::max(0.001f, std::min(10.0f, OM)); // Limit OM to reasonable % range (0-10%)

        // 4. Short-circuit for empty soil/water bodies
        if(C < 0.001f && Si < 0.001f) {
            ret[index] = 0.0f;
            if(rettheta) rettheta[index] = 1.0f; // Pure water or void
            continue;
        }

        float Gravel = 0.0f; // Hardcoded as per original, but ready for future input

        // 5. Step 1: Estimating Water Content at 1500 kPa (Permanent Wilting Point)
        // Eq: 0.031 - 0.024*S + 0.487*C + 0.006*OM + 0.005*S*OM - 0.013*C*OM + 0.068*S*C
        float M1500 = -0.024f*S + 0.487f*C + 0.006f*OM + 0.005f*S*OM - 0.013f*C*OM + 0.068f*S*C + 0.031f;

        // Adjust M1500 (Eq 2)
        float M1500adj = M1500 + 0.14f * M1500 - 0.02f;

        // 6. Step 2: Estimating Water Content at 33 kPa (Field Capacity)
        // Eq: 0.299 - 0.251*S + 0.195*C + 0.011*OM + 0.006*S*OM - 0.027*C*OM + 0.452*S*C
        float M33 = -0.251f*S + 0.195f*C + 0.011f*OM + 0.006f*S*OM - 0.027f*C*OM + 0.452f*S*C + 0.299f;

        // Adjust M33 (Eq 4)
        float M33adj = M33 + (1.283f * (M33 * M33) - 0.374f * M33 - 0.015f);

        // 7. Step 3: Estimating Saturation Porosity (PM33 and Sat)
        // Eq: 0.078 + 0.278*S + 0.034*C + 0.022*OM - 0.018*S*OM - 0.027*C*OM - 0.584*S*C
        float PM33 = 0.278f*S + 0.034f*C + 0.022f*OM - 0.018f*S*OM - 0.027f*C*OM - 0.584f*S*C + 0.078f;
        float PM33adj = PM33 + (0.636f * PM33 - 0.107f);

        float SatPM33 = M33adj + PM33adj;
        float SatSadj = -0.097f * S + 0.043f;
        float SadjSat = SatPM33 + SatSadj; // This is normal porosity (Theta_sat)

        // 8. Density Effects
        float Dens_om = (1.0f - SadjSat) * 2.65f; // Normal Bulk Density
        float Dens_comp = Dens_om * densityfactor; // Adjusted Bulk Density

        // Porosity Compaction Factor
        // (1 - D_om/2.65) - (1 - D_comp/2.65) simplifies to: (Dens_comp - Dens_om) / 2.65
        float PORE_comp = (Dens_comp - Dens_om) * ONE_OVER_265;

        float M33comp = M33adj - 0.2f * PORE_comp;
        float thetast = 1.0f - (Dens_comp * ONE_OVER_265); // Saturated Water Content (Porosity)

        // 9. Hydraulic Conductivity (Ksat) Calculation
        float PoreMcomp = thetast - M33comp;
        float LAMBDA = (std::log(M33comp) - std::log(M1500adj)) / (std::log(1500.0f) - std::log(33.0f));

        // Gravel reduction (currently Gravel is 0, so this is 1.0)
        float GravelRedKsat = (1.0f - Gravel) / (1.0f - Gravel * (1.0f - 1.5f * (Dens_comp * ONE_OVER_265)));

        // Saxton Eq 16: Ksat = 1930 * (Pe)^ (3-Lambda)
        float Ksat1 = 1930.0f * std::pow(PoreMcomp, (3.0f - LAMBDA)) * GravelRedKsat;

        // 10. Optional Green-Ampt Parameters (Calculated but not returned in original, kept for reference)
        /*
        float BD1 = Gravel * 2.65f + (1.0f - Gravel) * Dens_comp;
        float WP1 = M1500adj;
        float FC1 = M33adj;
        float PAW1 = (M33adj - M1500adj) * (1.0f - Gravel);
        float bB = 3.816f / (std::log(FC1) - std::log(WP1)); // 3.816 = ln(1500) - ln(33)
        float aA = std::exp(3.496f + bB * std::log(FC1));    // 3.496 = ln(33)
        float psi1 = std::max(10.0f, aA * std::pow((float)(FC1 + 0.7f * (thetast - FC1)), -bB));
        */

        // 11. Output Assignment
        if(rettheta != nullptr) {
            rettheta[index] = thetast;
        }

        if(!std::isnan(Ksat1) && !std::isinf(Ksat1)) {
            ret[index] = Ksat1;
        } else {
            ret[index] = 0.0;
        }
    }
}

inline void EMSCRIPTEN_KEEPALIVE SaxtonKSat(float * ret,float * rettheta, float * in_SILT, float * in_CLAY, float * in_ORGANIC, int w, int h, float in_dx, float densityfactor )
{
	GeoMapf * SILT = new GeoMapf(in_SILT,w,h,0.0,0.0, in_dx,- in_dx);
	GeoMapf * CLAY = new GeoMapf(in_CLAY,w,h,0.0,0.0, in_dx,- in_dx);
	GeoMapf * ORGANIC = new GeoMapf(in_ORGANIC,w,h,0.0,0.0, in_dx,- in_dx);
	
    for(int r = 0; r < SILT->Rows(); r++) {
            for(int c = 0; c < SILT->Cols(); c++)
            
    {

			int index = r* SILT->Cols() + c;
        float C = std::min(0.9f,std::max(0.1f,CLAY->data[r][c]/100.0f));
        float Si = std::min(0.9f,std::max(0.1f,SILT->data[r][c]/100.0f));
        float S = std::min(0.9f,std::max(0.1f,1.0f-C-Si));
        if(C+Si+S > 1.0001)
        {
            //sandy clay loam for urban regions? and soil-less mountain peaks?
            float total = std::max(1e-12f,C+ Si + S);
            C = C/total;
            Si = Si/total;
            S = S/total;
        }
        //Standard soil science conversion from Organic Carbon (OC) to Organic Matter (OM) uses the Van Bemmelen factor of 1.724 (based on OM being 58% carbon).
        float OM = std::min(1000.0f,std::max(0.001f,1.724f*ORGANIC->data[r][c]/1000.0f));
        if(pcr::isMV(ORGANIC->data[r][c]))
        {
            OM = 0.1f;
        }
        if(CLAY->data[r][c] < 0.01 && SILT->data[r][c]  < 0.01)
		{
			ret[index] = 0.0;
		}else{
			
            float Gravel = 0.00;

			float M1500 =-0.024*S+0.487*C+0.006*OM+0.005*S*OM-0.013*C*OM+0.068*S*C+0.031;
			float M1500adj =M1500+0.14*M1500-0.02;
			float M33  =-0.251*S+0.195*C+0.011*OM+0.006*S*OM-0.027*C*OM+0.452*S*C+0.299;
			float M33adj = M33+(1.283*M33*M33-0.374*M33-0.015);
			float PM33    = 0.278*S+0.034*C+0.022*OM-0.018*S*OM-0.027*C*OM-0.584*S*C+0.078;
			float PM33adj = PM33+(0.636*PM33-0.107);
			float SatPM33 = M33adj + PM33adj;
			float SatSadj = -0.097*S+0.043;
			float SadjSat = SatPM33  + SatSadj;
			float Dens_om = (1.0-SadjSat)*2.65;
			float Dens_comp = Dens_om * densityfactor;
			float PORE_comp =(1.0-Dens_om/2.65)-(1.0-Dens_comp/2.65);
			float M33comp = M33adj - 0.2*PORE_comp;
			float thetast = 1.0-(Dens_comp/2.65);
			float PoreMcomp = thetast-M33comp;
			float LAMBDA = (std::log(M33comp)-std::log(M1500adj))/(std::log(1500.0)-std::log(33.0));
			float GravelRedKsat =(1.0-Gravel)/(1.0-Gravel*(1.0-1.5*(Dens_comp/2.65)));

			float Ksat1 =(1930.0*std::pow((PoreMcomp),(3.0-LAMBDA))*GravelRedKsat);

			float BD1 = Gravel*2.65+(1.0f-Gravel)*Dens_comp;
			float WP1 = M1500adj;
			float FC1 = M33adj;
			float PAW1 = (M33adj - M1500adj)*(1.0f-Gravel);

			float bB = (std::log(1500.0f)-std::log(33.0f))/((std::log(FC1)-std::log(WP1)));
			float aA = exp(std::log(33.0f) + bB*std::log(FC1));

			float B = bB;
			float A = aA;

            float psi1 = std::max(10.0f,aA*(float) std::pow((FC1 + 0.7 * (thetast - FC1)),-bB));
			float thetai1 = (FC1 + 0.7 * (thetast - FC1));
		
            if(rettheta != 0)
            {
                rettheta[index] = thetast;
            }
			if(!pcr::isMV(Ksat1))
			{
				
				ret[index] = Ksat1;
			}else{
					
				pcr::setMV(ret[index]);
			}
		}
	}
	}
	
		
}

}
