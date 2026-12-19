#ifndef RUNOUT2_H
#define RUNOUT2_H

#define NUM_ITERS_LANDSLIDE_MOMENTUM 10

#include "../model/fastflood/flowwidth.h"
#include "../../common/ffrun.h"
#include <cmath>
#include <algorithm>
#include <vector>

/*
 * @brief
 * Options of the runout solver (see DinfiniteLandslideRunoutSolve)
 */
struct FSRunoutOptions
{
    //apparent friction coefficient per cell (H/L, see GetRunoutApparentFriction). Where it is set (not missing value), it
    //replaces the friction from the basal friction angle, the solid content and the pore pressure
    GeoMapf * MU = nullptr;

    //multiplier of the friction coefficient (tangent of the basal friction angle, or the apparent friction)
    float mult_bfa = 1.0f;

    //spread the flow over its downslope neighbors depending on its velocity and direction (see ls_runoutcellsolve),
    //otherwise the downslope fractions of the terrain are used as they are
    bool inertial_spread = true;

    //turbulent friction coefficient (m/s2) of the Voellmy rheology. When larger than zero, the resistance is the Voellmy
    //resistance: basal friction plus g v^2/(xi h), instead of the Manning and viscous resistance. Used with the apparent
    //friction, which already holds all energy loss of the runout (typical xi for debris flows 200 to 1000 m/s2)
    float voellmy_xi = 0.0f;
};

/*
 * @brief
 * Soil maps for the erosion by the runout (see ls_runoutcellsolve), the cascading maps hold the soil properties averaged
 * over a growing flow cross-section (see GetAvSoilPropsFromRiverVolume)
 */
struct FSRunoutErosion
{
    GeoMapf * COH = nullptr;
    GeoMapf * IFAB = nullptr;
    GeoMapf * SD = nullptr;
    std::vector<GeoMapf *> CMAPS_AREA;
    std::vector<GeoMapf *> CMAPS_COH;
    std::vector<GeoMapf *> CMAPS_IFAB;
    std::vector<GeoMapf *> CMAPS_SD;
    GeoMapf * EROSION = nullptr;
    float erosion_mult = 1.0f;
};

/*
 * @brief
 * Runout of the landslide material through cell (r,c): the material and momentum that flow in from the four neighbors
 * (with the outflow fractions of these neighbors), the sources, the capture by depressions, the acceleration over the
 * cell, the deposition, optionally the erosion, and the fractions with which the material leaves the cell.
 *
 * The material moves with the velocity of a block, accelerated by gravity along the slope and slowed down by the basal
 * friction, the viscous resistance of the mixture and the turbulent resistance (Manning):
 * dv/dt = g (sin(slope) - mu cos(slope)) - cc v - b v^2
 *
 * A decelerating flow deposits continuously: the fraction 1 - exp(-dx/L) of its material, with L the distance in which it
 * stops (from the start of the cell). Material that stops in the cell deposits there, so a flow that slows down slowly
 * leaves a thin deposit over a long distance, and a flow that runs onto flat ground deposits within a few cells.
 * The rest continues with its own velocity.
 *
 * With inertial spreading the outflow fractions of the cell follow the downslope fractions of the terrain to the power p,
 * times a persistence factor for the direction of the incoming momentum: (1 + beta cos(angle)). Slow flow spreads over all
 * downslope neighbors (p = 0.5), fast flow concentrates in the steepest direction (p = 2) and keeps its direction (beta
 * grows with the velocity head), so fast flow overshoots bends and spreads out where it slows down, in fans.
 *
 * Earlier version (ls_momentumsolve), changed here:
 *  - the density multiplied the gravity acceleration (also the friction part), so material accelerated twice as fast
 *  - the slope was the sum of the absolute gradients in x and y, up to 41 percent too steep in diagonal directions
 *  - a decelerating flow always stalled in the first step (the timestep was based on a velocity of 0.01 m/s), then deposited
 *    a fixed volume (std::tan(ifa) - s) * dx * dx * (dx + flow width), and the rest continued with the velocity it came in
 *    with. This gave a series of single cells with very thick deposits, independent of the amount of material.
 *  - the viscous resistance was left out when the flow decelerated
 *  - the flow height divided by the length of the moving mass, which can be zero at the sources (now at least one cell, as
 *    for the flow height map)
 */
inline void ls_runoutcellsolve(int r, int c, float dx, GeoMapf * DEM, GeoMapf * manning, GeoMapf * momentum,
                               GeoMapf * fracx1,GeoMapf * fracx2,GeoMapf * fracy1, GeoMapf * fracy2,
                               GeoMapf * gradx1,GeoMapf * gradx2,GeoMapf * grady1, GeoMapf * grady2,
                               GeoMapf * materialf, GeoMapf * materials, GeoMapf * DEPRESSIONID,
                               GeoMapf * source_solid,GeoMapf * source_fluid,GeoMapf * ifamap, GeoMapf * density, GeoMapf * dist_variance,GeoMapf * width_org,GeoMapf * acc_org,
                               GeoMapf * velavg,GeoMapf * velacc,GeoMapf * slope, GeoMapf * mueff,
                               std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, GeoMapf *deposition, GeoMapf * HFLOOD,
                               const FSRunoutOptions &opt, FSRunoutErosion * ero)
{
    float in_dx = dx;

    float iters_inv = 1.0/((float)(NUM_ITERS_LANDSLIDE_MOMENTUM));

    double w_x1 = 0.0;
    double w_x2 = 0.0;
    double w_y1 = 0.0;
    double w_y2 = 0.0;

    double wf_x1 = 0.0;
    double wf_x2 = 0.0;
    double wf_y1 = 0.0;
    double wf_y2 = 0.0;

    double ws_x1 = 0.0;
    double ws_x2 = 0.0;
    double ws_y1 = 0.0;
    double ws_y2 = 0.0;
    if(c > 0)
    {
        if((std::fabs(fracx2->data[r][c-1]) > 1e-10) && !pcr::isMV(DEM->data[r][c-1]))
        {
            float h = momentum->data[r][c-1];
            w_x1 = std::fabs(fracx2->data[r][c-1]) * h;
            float hf = materialf->data[r][c-1];
            wf_x1 = std::fabs(fracx2->data[r][c-1]) * hf;
            float hs = materials->data[r][c-1];
            ws_x1 = std::fabs(fracx2->data[r][c-1]) * hs;
        }
    }
    if(r > 0)
    {
        if((std::fabs(fracy2->data[r-1][c]) > 1e-10) && !pcr::isMV(DEM->data[r-1][c]))
        {
            float h = momentum->data[r-1][c];
            w_y1 = std::fabs(fracy2->data[r-1][c]) *  h;
            float hf = materialf->data[r-1][c];
            wf_y1 = std::fabs(fracy2->data[r-1][c]) * hf;
            float hs = materials->data[r-1][c];
            ws_y1 = std::fabs(fracy2->data[r-1][c]) * hs;
        }
    }
    if(c < DEM->nrCols()-1)
    {
        if((std::fabs(fracx1->data[r][c+1]) > 1e-10) && !pcr::isMV(DEM->data[r][c+1]))
        {
            float h = momentum->data[r][c+1];
            w_x2 = std::fabs(fracx1->data[r][c+1]) * h;
            float hf = materialf->data[r][c+1];
            wf_x2 = std::fabs(fracx1->data[r][c+1]) * hf;
            float hs = materials->data[r][c+1];
            ws_x2 = std::fabs(fracx1->data[r][c+1]) * hs;
        }
    }
    if(r < DEM->nrRows()-1)
    {
        if((std::fabs(fracy1->data[r+1][c]) > 1e-10) && !pcr::isMV(DEM->data[r+1][c]))
        {
            float h = momentum->data[r+1][c];
            w_y2 = std::fabs(fracy1->data[r+1][c]) * h;
            float hf = materialf->data[r+1][c];
            wf_y2 = std::fabs(fracy1->data[r+1][c]) * hf;
            float hs = materials->data[r+1][c];
            ws_y2 = std::fabs(fracy1->data[r+1][c]) * hs;
        }
    }

    //direction of the incoming momentum (columns and rows)
    float mom_x = w_x1 - w_x2;
    float mom_y = w_y1 - w_y2;

    //get local properties
    float momentum_in = w_x1 + w_x2 + w_y1 + w_y2;
    float ifa = ifamap->data[r][c];
    float s = slope->data[r][c];
    float water = wf_x1 + wf_x2 + wf_y1 + wf_y2 + source_fluid->data[r][c] * in_dx* in_dx;
    float solid = ws_x1 + ws_x2 + ws_y1 + ws_y2 + source_solid->data[r][c] * in_dx* in_dx;
    float n = manning->data[r][c];
    float dens = density->data[r][c];

    float wh_flood = 0.0;
    if(HFLOOD != nullptr)
    {
        wh_flood = HFLOOD->data[r][c];
    }

    if(solid + water + wh_flood < 1e-8)
    {
        velavg->data[r][c] = 0.0;
        velacc->data[r][c] = 0.0;
        mueff->data[r][c] = 0.0;
        deposition->data[r][c] = 0.0;
        momentum->data[r][c] = 0.0;
        materialf->data[r][c] = water;
        materials->data[r][c] = solid;
        if(ero != nullptr && ero->EROSION != nullptr)
        {
            ero->EROSION->data[r][c] = 0.0;
        }
        return;
    }

    //check potential inflow into depression
    if(DEPRESSIONID != nullptr)
    {
        //chcek if there is a local depression here
        if(!pcr::isMV(DEPRESSIONID->data[r][c]))
        {
            int id = DEPRESSIONID->data[r][c];
            if(!((id >= DEPRESSIONVOLS.size()) || id < 0))
            {
                float vol = std::max(0.0f,DEPRESSIONVOLS.at(id)-DEPRESSIONCVOLS.at(id));

                float totalflow = water + solid;
                float frac_depr = std::max(0.0f,std::min(1.0f,vol/std::max(0.00001f,totalflow)));
                water = water * (1.0-frac_depr);
                solid = solid * (1.0-frac_depr);

                //otherwise do deposition
                DEPRESSIONCVOLS.at(id) =  std::min(DEPRESSIONVOLS.at(id),DEPRESSIONCVOLS.at(id) + frac_depr * totalflow);

                //fractionally remove momentum
                momentum_in = momentum_in * (1.0-frac_depr);
            }
        }
    }

    float material_total = water + solid;

    //estimate height (the moving mass is at least one cell long)
    float blocklength = dist_variance->data[r][c];

    float flowheight = material_total/(std::max(blocklength,dx)*dx);
    float cross_area = flowheight * dx;
    //get flow width and correct flow height
    float ratio_vol = material_total/(std::max(0.001f,acc_org->data[r][c])*dx*dx);
    float flowwidth = ratio_vol * width_org->data[r][c] + wh_flood;
    flowheight = flowheight * dx/std::max(dx,flowwidth);

    //get solid volumetric content ratio
    float sratio = std::min(1.0f,solid / std::max(0.001f,solid+water));
    float sratio_fl = std::min(1.0f,flowheight * sratio  / std::max(0.001f,flowheight + wh_flood));
    float fratio = std::min(1.0f,water / std::max(0.001f,solid+water));

    //estimate viscosity
    float visc = std::min(100.0,0.032 * std::exp(10.0 * sratio_fl));

    //based on jamming ratio distance? https://www.pnas.org/doi/10.1073/pnas.2209109119
    //better relation with grain sizes in there, upper bound 100?
    //visc = std::min(100.0,0.032 * std::exp(10.0 * sratio));

    //based on simple volumetric concentration? https://www.engr.colostate.edu/~pierre/ce_old/resume/Paperspdf/O'Brien-Julien-ASCE88.pdf
    //Traditional and well-tested, upper bound 100
    //estimate jamming ratio (0.499 + polydispersity (m3/m22) * 0.0019) Mk = the kth moment of the size distribution ( https://journals.aps.org/pre/abstract/10.1103/PhysRevE.89.040302)
    //estimate maximimal packing density of the grains (jamming ratio * 1.05)
    //visc = 0.01* delta_jamming ^2  (simple fit from graph in paper)

    //further simplificatition based on two-parameter model (DebrisIntermixing: https://gmd.copernicus.org/articles/9/2909/2016/gmd-9-2909-2016.pdf)

    //overview HEC: https://www.hec.usace.army.mil/confluence/rasdocs/rasmuddebris/non-newtonian-user-s-manual/introduction-taxonomy-and-rheology-of-debris-flows
    //paper behind HEC: Comparing single-phase, non-Newtonian approaches with experimental results: Validating flume-scale mud and debris flow in HEC-RAS

    float weight = (dens * sratio + 1000.0 * (1.0-sratio)) * flowheight;
    float basal_porepressure = flowheight * 1000.0 * (1.0-sratio) + wh_flood * 1000.0;

    float gamma = dens/1000.0;
    float invgamma = 1000.0/std::max(0.001f,dens);

    //friction coefficient of the base: the solid part carries the friction, reduced by the pore pressure,
    //or the apparent friction of the runout
    float mu = sratio *std::tan(ifa)*std::max(0.0f,(1.0f - basal_porepressure/std::max(1e-6f,weight)));
    if(opt.MU != nullptr && !pcr::isMV(opt.MU->data[r][c]))
    {
        mu = opt.MU->data[r][c];
    }
    mu = mu * opt.mult_bfa;

    //get coefficient for the differential equation
    float slope_angle = std::atan(s);
    float acc = 9.81f * (std::sin(slope_angle) - mu * std::cos(slope_angle));

    float vel_in = momentum_in/(std::max(0.00001f,water*1000.0f+solid*dens));
    float a = acc;
    float b = invgamma * std::max(9.81f*n*n/std::max(0.01f,flowheight + wh_flood),0.01f);
    float cc = invgamma * visc * 3.0 * fratio*(1.0/std::max(0.01f,flowheight + wh_flood));
    if(opt.voellmy_xi > 0.0f)
    {
        b = 9.81f/(opt.voellmy_xi * std::max(0.01f,flowheight + wh_flood));
        cc = 0.0;
    }

    //drag force?? dependent on velocity differences between flood waters and debris mixture
    //, so not balance any more ... that sucks

    float vel_final = vel_in;
    //distance from the start of the cell at which the flow stops (negative when it does not stop in this cell)
    float x_stop = -1.0;
    float t_erosion = 0.0;

    //if accalerating (at least, relative to rest)
    if(water + solid > 1e-6)
    {
        if(acc > 0.0)
        {
            //get balance velocity
            float vel_bal = std::max(0.01f,(-cc + std::sqrt(cc*cc + 4.0f * a*b))/(2.0f*b));

            bool slow = vel_bal < vel_in;

            //now since we always stay between vel_in and vel_bal, we can adjust the timestep to this.
            float vel_min = std::min(vel_in,vel_bal);
            float dt_min = iters_inv*dx/std::max(0.01f,vel_min);

            //numerically integrate position and velocity, untill reaching dx distance
            //prevent oscillating by limiting to balance velocity
            float x0 = 0.0;
            float v0 = vel_in;
            for(int i = 0; i < NUM_ITERS_LANDSLIDE_MOMENTUM; i++)
            {
                float dt = std::max(dt_min,iters_inv*dx/std::max(0.01f,v0));
                float v1 = v0 + (a -cc * v0 - b * v0 * v0)*dt;
                t_erosion += dt;

                if(slow)
                {
                    v1 = std::min(std::max(vel_bal,v1),vel_in);
                }else
                {
                    v1 = std::max(std::min(vel_bal,v1),vel_in);
                }

                float x1 = x0 + v0 * dt;
                if(x1 > dx)
                {
                    //we skipped the cell end, so lets interpolate linearly to get an approximation for the final velocity
                    float lfrac = (dx - x0)/std::max(0.01f,(x1-x0));
                    v0 = lfrac * v1 + (1.0-lfrac) * v0;
                    break;
                }else
                {
                    v0 = v1;
                    x0 = x1;
                }
            }
            vel_final = v0;

        //if decellarating to a level that it might stop moving
        }else
        {
            //numerically integrate position and velocity, untill reaching dx distance or stopping
            //(every step covers a tenth of the cell at the current velocity)
            float x0 = 0.0;
            float v0 = vel_in;
            if(!(v0 > 1e-6f))
            {
                //at rest on a slope below the friction slope
                x_stop = 0.0;
                v0 = 0.0;
            }else
            {
                for(int i = 0; i < NUM_ITERS_LANDSLIDE_MOMENTUM; i++)
                {
                    float dt = iters_inv*dx/std::max(0.01f,v0);
                    float v1 = v0 + (a - cc * v0 - b * v0 * v0)*dt;
                    if(!(v1 > 0.0f))
                    {
                        //stops in this step (linear decrease of the velocity)
                        float t_s = dt * v0/std::max(1e-12f,v0 - v1);
                        t_erosion += t_s;
                        x_stop = std::min(dx,x0 + 0.5f * v0 * t_s);
                        v0 = 0.0;
                        break;
                    }
                    t_erosion += dt;

                    float x1 = x0 + v0 * dt;
                    if(x1 > dx)
                    {
                        float lfrac = (dx - x0)/std::max(0.01f,(x1-x0));
                        v0 = lfrac * v1 + (1.0-lfrac) * v0;
                        break;
                    }else
                    {
                        v0 = v1;
                        x0 = x1;
                    }
                }
            }
            vel_final = v0;
        }
    }else{
        vel_final = 0.0;
    }

    //deposition of a decelerating flow: the fraction 1 - exp(-dx/L), with L the distance in which it stops
    float f_dep = 0.0;
    if(water + solid > 1e-6 && !(acc > 0.0))
    {
        float L = dx;
        if(x_stop >= 0.0f)
        {
            L = x_stop;
            t_erosion = 0.0;
        }else
        {
            //the distance after this cell follows from the deceleration at the end of the cell
            float dec = -(a - cc * vel_final - b * vel_final * vel_final);
            L = dx + vel_final * vel_final/(2.0f * std::max(1e-6f,dec));
        }
        f_dep = 1.0f - std::exp(-dx/std::max(1e-3f,L));
    }

    if(ero != nullptr)
    {
        //erosion of the soil below the flow, with the soil properties averaged over the flow cross-section
        //(linear interpolation between the cascading maps)
        float coh_here = 0.0;
        float ifab_here = 1.2;
        float sd_here = 0.0;

        float area_p = 0.0;
        for(int i = 0; i < ero->CMAPS_AREA.size(); i++)
        {
            if(cross_area < ero->CMAPS_AREA[i]->data[r][c])
            {
                float area_frac = std::max(0.0f,std::min(1.0f,(cross_area - area_p)/std::max(0.001f,(ero->CMAPS_AREA[i]->data[r][c] -area_p))));
                if(i == 0)
                {
                    coh_here = (1.0-area_frac) * ero->COH->data[r][c] + area_frac * ero->CMAPS_COH[i]->data[r][c];
                    ifab_here = (1.0-area_frac) * ero->IFAB->data[r][c] +area_frac * ero->CMAPS_IFAB[i]->data[r][c];
                    sd_here = (1.0-area_frac) * ero->SD->data[r][c] + area_frac * ero->CMAPS_SD[i]->data[r][c];
                }else
                {
                    //between the previous and this cascading map (both terms used map i before)
                    coh_here = (1.0-area_frac) * ero->CMAPS_COH[i-1]->data[r][c] + area_frac * ero->CMAPS_COH[i]->data[r][c];
                    ifab_here = (1.0-area_frac) * ero->CMAPS_IFAB[i-1]->data[r][c] +area_frac * ero->CMAPS_IFAB[i]->data[r][c];
                    sd_here = (1.0-area_frac) * ero->CMAPS_SD[i-1]->data[r][c] + area_frac * ero->CMAPS_SD[i]->data[r][c];
                }
                break;
            }else if(i == ero->CMAPS_AREA.size()-1)
            {
                coh_here = ero->CMAPS_COH[i]->data[r][c];
                ifab_here = ero->CMAPS_IFAB[i]->data[r][c];
                sd_here = ero->CMAPS_SD[i]->data[r][c];
            }else
            {
                area_p = ero->CMAPS_AREA[i]->data[r][c];
            }
        }

        //calculate chezy coefficient
        float chezy = (1.0/n) * std::pow(flowheight + wh_flood,0.166);
        //lower-flow boundary mobility factor for fluid and solid

        float vhere = vel_final;
        float zeta = std::sin(std::atan(s));//slope angle
        float e_eff = 0.79 * std::exp(-0.85*coh_here);
        float v_waterman = (1.0/n) * std::pow(wh_flood,2.0/3.0) *sqrt(s);

        if(wh_flood > 1e-6)
        {
            t_erosion = 0.5 * t_erosion + std::min(2.5f * dx,dx/std::max(0.1f,v_waterman));
        }

        float ef = ero->erosion_mult * e_eff * chezy * 0.5 *(0.1 + 0.1 * sratio_fl)* (std::max(0.0,1.0 - 2.5 * sratio_fl)) * (wh_flood + flowheight) * (vhere*flowheight + wh_flood * v_waterman)/std::max(0.001f,wh_flood + flowheight);

        //limit fluid flow erosion to 25 percent of flow volume
        float conc_base = 0.6;

        float es = std::max(0.0f,(float)(ero->erosion_mult *e_eff * (1.0 - gamma)*(ifa - ifab_here *conc_base/std::max(0.1f,sratio))*0.035*cos(zeta)*sqrt(9.81 * flowheight * sratio)*(1.0 + conc_base/std::max(0.1f,sratio))));

        float erosion_total_f = std::min(dx*wh_flood*dx * 0.35f,std::min(t_erosion*(ef+es),sd_here) * dx * std::min(flowwidth,100.0f));
        float erosion_total_s = std::min(std::max(0.0f,conc_base * (ifab_here/std::max(0.01f,ifa)) - sratio)* dx*flowheight*std::max(dx,std::min(flowwidth,100.0f)), std::min(t_erosion*(es),sd_here) * dx * std::min(flowwidth,100.0f));

        float erosion_total = erosion_total_f + erosion_total_s;

        //add materials
        water = water + conc_base * erosion_total;
        solid = solid + (1.0-conc_base) * erosion_total;

        if(ero->EROSION != nullptr)
        {
            ero->EROSION->data[r][c] = erosion_total;
        }
    }

    //deal with deposits
    float deposit = 0.0;
    if(f_dep > 0.0f)
    {
        deposit = f_dep * (water + solid);
        water = water * (1.0f - f_dep);
        solid = solid * (1.0f - f_dep);
    }

    velavg->data[r][c] = vel_final;
    velacc->data[r][c] = a;
    mueff->data[r][c] = mu;
    deposition->data[r][c] = deposit;
    momentum->data[r][c] = vel_final * (1000.0 * water  + dens * solid);
    materialf->data[r][c] = water;
    materials->data[r][c] = solid;

    //outflow fractions of this cell (see above)
    if(opt.inertial_spread && gradx1 != nullptr)
    {
        //downslope fractions of the terrain, and directions (columns, rows) of the west, east, north and south neighbor
        float g[4] = {std::fabs(gradx1->data[r][c]),std::fabs(gradx2->data[r][c]),std::fabs(grady1->data[r][c]),std::fabs(grady2->data[r][c])};
        const float ex[4] = {-1.0f,1.0f,0.0f,0.0f};
        const float ey[4] = {0.0f,0.0f,-1.0f,1.0f};

        float mom_l = std::sqrt(mom_x * mom_x + mom_y * mom_y);
        float p = 0.5f + 1.5f * std::min(1.0f,vel_final/10.0f);
        //persistence: the velocity head relative to the drop of a ten percent slope over one cell
        float beta = std::min(4.0f,vel_final * vel_final/(2.0f * 9.81f * 0.1f * dx));

        float wt[4] = {0.0f,0.0f,0.0f,0.0f};
        float wsum = 0.0;
        for(int i = 0; i < 4; i++)
        {
            if(g[i] > 0.0f)
            {
                float cosd = mom_l > 1e-12f? std::max(0.0f,(ex[i] * mom_x + ey[i] * mom_y)/mom_l) : 0.0f;
                wt[i] = std::pow(g[i],p) * (1.0f + beta * cosd);
                wsum += wt[i];
            }
        }
        if(wsum > 0.0f)
        {
            fracx1->data[r][c] = wt[0]/wsum;
            fracx2->data[r][c] = wt[1]/wsum;
            fracy1->data[r][c] = wt[2]/wsum;
            fracy2->data[r][c] = wt[3]/wsum;
        }
    }
}

/*
 * @brief
 * Runout of landslide material over the downslope network dinf (fractions to the west, east, north and south neighbor).
 * Gauss-Seidel sweeps in alternating directions, until iter_max sweeps.
 * The flow follows the network, the slope of DEM drives it. Route over a DEM without pits (see GetRunoutNetwork), material
 * that reaches a cell without downslope neighbor is lost.
 * Returns: water, solid (volumes leaving the cells, m3), velocity, acceleration, deposition (m3), momentum and the friction
 * coefficient used (see ls_runoutcellsolve)
 */
inline std::vector<GeoMapf *> DinfiniteLandslideRunoutSolve(std::vector<GeoMapf*> dinf,GeoMapf * DEM, GeoMapf * manning, GeoMapf * source_solid, GeoMapf * source_fluid, GeoMapf * density, GeoMapf * acc_org, GeoMapf * width_org, GeoMapf * ifamap, GeoMapf * HFLOOD, GeoMapf * dist_variance,GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, FSRunoutErosion * ero, const FSRunoutOptions &opt, int iter_max)
{
    GeoMapf * materialf = source_solid->GetCopy0();
    GeoMapf * materials = source_fluid->GetCopy0();
    GeoMapf * deposition = source_solid->GetCopy0();
    GeoMapf * momentum = DEM->GetCopy0();
    GeoMapf * velavg = DEM->GetCopy0();
    GeoMapf * velacc = DEM->GetCopy0();
    GeoMapf * mueff = DEM->GetCopy0();

    //outflow fractions of the cells, which change with the flow (see ls_runoutcellsolve), start from the terrain fractions
    GeoMapf * fracx1 = dinf[0]->GetCopy();
    GeoMapf * fracx2 = dinf[1]->GetCopy();
    GeoMapf * fracy1 = dinf[2]->GetCopy();
    GeoMapf * fracy2 = dinf[3]->GetCopy();

    float dx = DEM->cellSize();

    //slope (length of the gradient)
    GeoMapf * slope = DEM->GetCopy0();
    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {
                float SlopeX = UF2D_Derivative(DEM,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_LR);
                float SlopeY = UF2D_Derivative(DEM,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_LR);
                float Slope = std::sqrt(SlopeX * SlopeX + SlopeY * SlopeY);
                slope->data[r][c] = std::max(1e-4f,Slope);
            }
        }
    }

    auto cell = [&](int r, int c)
    {
        if(!pcr::isMV(DEM->data[r][c]))
        {
            ls_runoutcellsolve(r, c, dx, DEM, manning, momentum, fracx1,fracx2,fracy1, fracy2,dinf[0],dinf[1],dinf[2],dinf[3],materialf, materials, DEPRESSIONID,
                               source_solid,source_fluid,ifamap, density, dist_variance,width_org,acc_org,velavg,velacc,slope,mueff,DEPRESSIONVOLS, DEPRESSIONCVOLS, deposition, HFLOOD, opt, ero);
        }
    };

    int n_rows = DEM->data.nr_rows();
    int n_cols = DEM->data.nr_cols();
    int iter = 0;
    while((iter_max <= 0 && iter < 1) || (iter_max > 0 && iter < iter_max))
    {
        iter ++;

        //the volume captured by the depressions is counted once per sweep (every sweep visits all cells once, with the
        //material that flows into them at that moment)
        auto reset_depressions = [&]()
        {
            for(int k = 0; k < DEPRESSIONCVOLS.size(); k++)
            {
                DEPRESSIONCVOLS[k] = 0.0;
            }
        };

        if(iter%2 == 0)
        {
            //first we move in right-lower direction, then in left-upper direction
            reset_depressions();
            for(int r = 0; r < n_rows;r++)
            {
                for(int c = 0; c < n_cols;c++)
                {
                    cell(r,c);
                }
            }
            reset_depressions();
            for(int r = n_rows-1; r > -1 ;r--)
            {
                for(int c = n_cols-1; c > -1 ;c--)
                {
                    cell(r,c);
                }
            }
        }else
        {
            //first we move in left-lower direction, then in right-upper direction
            reset_depressions();
            for(int r = 0; r < n_rows;r++)
            {
                for(int c = n_cols-1; c > -1 ;c--)
                {
                    cell(r,c);
                }
            }
            reset_depressions();
            for(int r = n_rows-1; r > -1 ;r--)
            {
                for(int c = 0; c < n_cols;c++)
                {
                    cell(r,c);
                }
            }
        }
    }

    delete slope;
    delete fracx1;
    delete fracx2;
    delete fracy1;
    delete fracy2;

    return {materialf, materials, velavg,velacc,deposition,momentum,mueff};
}

inline std::vector<GeoMapf *> DinfiniteLandslideMomentumDepositionSolve2(std::vector<GeoMapf*> dinf,GeoMapf * DEM, GeoMapf * manning, GeoMapf * source_solid, GeoMapf * source_fluid, GeoMapf * density, GeoMapf * acc_org, GeoMapf * width_org, GeoMapf * ifamap,GeoMapf * rocksizemap, GeoMapf * HFLOOD, GeoMapf * dist_variance,GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, int iter_max = 0, const FSRunoutOptions &opt = FSRunoutOptions())
{
    return DinfiniteLandslideRunoutSolve(dinf,DEM,manning,source_solid,source_fluid,density,acc_org,width_org,ifamap,HFLOOD,dist_variance,DEPRESSIONID,DEPRESSIONVOLS,DEPRESSIONCVOLS,nullptr,opt,iter_max);
}

inline std::vector<GeoMapf *> DinfiniteLandslideMomentumDepositionErosionSolve2(std::vector<GeoMapf*> dinf,GeoMapf * DEM, GeoMapf * manning, GeoMapf * source_solid, GeoMapf * source_fluid, GeoMapf * density, GeoMapf * acc_org, GeoMapf * width_org, GeoMapf * ifamap,GeoMapf * rocksizemap, GeoMapf * HFLOOD, GeoMapf * dist_variance,GeoMapf * DEPRESSIONID, std::vector<float> & DEPRESSIONVOLS, std::vector<float> & DEPRESSIONCVOLS, GeoMapf * COH, GeoMapf * IFAB, GeoMapf * SD, GeoMapf * ERODE, float erosion_mult, int iter_max = 0, const FSRunoutOptions &opt = FSRunoutOptions())
{
    //for erosion, we want the exponentially-cascaded structure for soil properties
    FSRunoutErosion ero;
    ero.COH = COH;
    ero.IFAB = IFAB;
    ero.SD = SD;
    ero.EROSION = ERODE;
    ero.erosion_mult = erosion_mult;

    std::vector<GeoMapf*> maps_area_ifab;
    std::vector<GeoMapf*> maps_area_sd;
    GetAvSoilPropsFromRiverVolume(DEM,COH,ero.CMAPS_COH,ero.CMAPS_AREA,5,true);
    GetAvSoilPropsFromRiverVolume(DEM,IFAB,ero.CMAPS_IFAB,ero.CMAPS_AREA,5,false);
    GetAvSoilPropsFromRiverVolume(DEM,SD,ero.CMAPS_SD,ero.CMAPS_AREA,5,false);

    std::vector<GeoMapf *> res = DinfiniteLandslideRunoutSolve(dinf,DEM,manning,source_solid,source_fluid,density,acc_org,width_org,ifamap,HFLOOD,dist_variance,DEPRESSIONID,DEPRESSIONVOLS,DEPRESSIONCVOLS,&ero,opt,iter_max);

    for(int i = 0; i < ero.CMAPS_AREA.size(); i++)
    {
        delete ero.CMAPS_AREA[i];
    }
    for(int i = 0; i < ero.CMAPS_COH.size(); i++)
    {
        delete ero.CMAPS_COH[i];
    }
    for(int i = 0; i < ero.CMAPS_IFAB.size(); i++)
    {
        delete ero.CMAPS_IFAB[i];
    }
    for(int i = 0; i < ero.CMAPS_SD.size(); i++)
    {
        delete ero.CMAPS_SD[i];
    }
    return res;
}

/*
 * @brief
 * Downslope network for the runout over a DEM without pits: the monotonic reconstruction of the DEM (every cell drains to
 * the edge of the grid or to missing values, with a minimal slope over flats and filled pits). Single-cell pits are common in
 * lidar elevation models, and on the DEM itself the runout material that reached one was lost (no downslope neighbor).
 * Returns the fractions to the west, east, north and south neighbor, and the monotonic DEM (in DEMMONO, if not null)
 */
inline std::vector<GeoMapf *> GetRunoutNetwork(GeoMapf * DEM, GeoMapf ** DEMMONO = nullptr)
{
    GeoMapf * DEM2 = SpreadMonotonicReconstruct(DEM,0.0,0);
    GeoMapf * GradX1 = DEM->GetCopy0();
    GeoMapf * GradX2 = DEM->GetCopy0();
    GeoMapf * GradY1 = DEM->GetCopy0();
    GeoMapf * GradY2 = DEM->GetCopy0();

    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {
                float gx1 = std::min(0.0,-UF2D_Derivative(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_L));
                float gx2 = std::max(0.0,-UF2D_Derivative(DEM2,r,c,UF_DIRECTION_X,1.0,UF_DERIVATIVE_R));
                float gy1 = std::min(0.0,-UF2D_Derivative(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_L));
                float gy2 = std::max(0.0,-UF2D_Derivative(DEM2,r,c,UF_DIRECTION_Y,1.0,UF_DERIVATIVE_R));

                float gtot = std::max(1e-12f,std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));
                GradX1->data[r][c] = gx1/gtot;
                GradX2->data[r][c] = gx2/gtot;
                GradY1->data[r][c] = gy1/gtot;
                GradY2->data[r][c] = gy2/gtot;
            }else
            {
                pcr::setMV(GradX1->data[r][c]);
                pcr::setMV(GradX2->data[r][c]);
                pcr::setMV(GradY1->data[r][c]);
                pcr::setMV(GradY2->data[r][c]);
            }
        }
    }
    if(DEMMONO != nullptr)
    {
        *DEMMONO = DEM2;
    }else
    {
        delete DEM2;
    }
    return {GradX1,GradX2,GradY1,GradY2};
}

/*
 * @brief
 * Apparent friction coefficient (H/L, the tangent of the angle of reach) of the runout, from the empirical relation for
 * debris flows of Rickenmann (1999): L = 1.9 V^0.16 H^0.83 (L the travel distance and H the drop in m, V the volume in m3),
 * so H/L = H^0.17/(1.9 V^0.16).
 * Per cell, V is the volume of the sources above it (ACCV, m3) and H the drop from the mean elevation of these sources
 * (ACCVZ/ACCV, with ACCVZ the accumulated volume times elevation) to the cell. Material with only this friction stops where
 * the drop over its travel distance equals H/L, so with the drop to the cell the relation holds where the material stops.
 * H/L holds all energy loss of the runout. With the Voellmy rheology (see FSRunoutOptions), the turbulent friction takes a
 * large part of it (fast flows), so the basal friction is the fraction coulomb_frac of H/L. With xi = 500 m/s2 and 0.3, the
 * runout of small landslides (1e3 to 2e4 m3, test on a 10 m lidar DEM) reached a median 0.8 to 0.9 of the length of the
 * relation, at H/L about 0.4.
 * Limited to mu_min to mu_max, missing value where no material arrives.
 */
//(the defaults give 80 % of the friction of the earlier 0.3, 0.02 and 0.4: the runouts were too short)
inline GeoMapf * GetRunoutApparentFriction(GeoMapf * DEM, GeoMapf * ACCV, GeoMapf * ACCVZ, float coulomb_frac = 0.24f, float mu_min = 0.016f, float mu_max = 0.32f)
{
    GeoMapf * MU = DEM->GetCopy0();
    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (pcr::isMV(DEM->data[r][c])) {
                pcr::setMV(MU->data[r][c]);
                continue;
            }
            float v = ACCV->data[r][c];
            if(!(v > 1e-3f))
            {
                pcr::setMV(MU->data[r][c]);
                continue;
            }
            float z_src = ACCVZ->data[r][c]/v;
            float h = std::max(1.0f,z_src - DEM->data[r][c]);
            float mu = coulomb_frac * std::pow(h,0.17f)/(1.9f * std::pow(v,0.16f));
            MU->data[r][c] = std::min(mu_max,std::max(mu_min,mu));
        }
    }
    return MU;
}

/*
 * @brief
 * Mean thickness (m) of the deposits of a debris flow of volume V (m3): the volume over the area it covers,
 * B = 20 V^(2/3) (Griswold and Iverson, 2008, USGS SIR 2007-5276), so V^(1/3)/20, limited to h_min to h_max
 */
inline float GetRunoutLobeThickness(float v, float h_min = 0.1f, float h_max = 5.0f)
{
    return std::min(h_max,std::max(h_min,(float)(std::cbrt(std::max(0.0f,v))/20.0)));
}

/*
 * @brief
 * Spread the deposits of a runout (thickness DEP, m) over the area covered by the flow (FH, the maximum flow height, m):
 * within the flow, the deposit becomes proportional to the flow height, so the deposits cover the width of the flow
 * instead of only the cells along its centre line, and deeper parts of the flow get more. Exchange between neighbors
 * (eight directions) that both carry flow (FH > h_min), of the difference in deposit per flow height. The volume is
 * conserved, the reach is about the square root of iters cells.
 */
inline void RunoutDepositSpreadFlow(GeoMapf * DEP, GeoMapf * FH, float h_min, int iters)
{
    int rows = DEP->Rows();
    int cols = DEP->Cols();
    const int dr[8] = {-1,1,0,0,-1,-1,1,1};
    const int dc[8] = {0,0,-1,1,-1,1,-1,1};
    const float kd[8] = {0.1f,0.1f,0.1f,0.1f,0.07f,0.07f,0.07f,0.07f};

    GeoMapf * DN = DEP->GetCopy();
    for(int iter = 0; iter < iters; iter++)
    {
        if(FFRunStopped()) break;
        #pragma omp parallel for
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                if(pcr::isMV(DEP->data[r][c]) || !(FH->data[r][c] > h_min))
                {
                    continue;
                }
                float w = FH->data[r][c];
                float q = DEP->data[r][c]/w;
                float d = 0.0;
                for(int i = 0; i < 8; i++)
                {
                    int r2 = r + dr[i];
                    int c2 = c + dc[i];
                    if(r2 > -1 && c2 > -1 && r2 < rows && c2 < cols && !pcr::isMV(DEP->data[r2][c2]) && FH->data[r2][c2] > h_min)
                    {
                        float w2 = FH->data[r2][c2];
                        d += kd[i] * std::min(w,w2) * (DEP->data[r2][c2]/w2 - q);
                    }
                }
                DN->data[r][c] = std::max(0.0f,DEP->data[r][c] + d);
            }
        }
        #pragma omp parallel for
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                if(!pcr::isMV(DEP->data[r][c]))
                {
                    DEP->data[r][c] = DN->data[r][c];
                }
            }
        }
    }
    delete DN;
}

// a box blur of a grid in place (radius rad cells; at the edges the window is cut, the mean of what is inside)
inline void RunoutBoxBlur(std::vector<double> & a, int rows, int cols, int rad)
{
    if(rad < 1) return;
    std::vector<double> t(a.size());
    #pragma omp parallel for
    for(int r = 0; r < rows; r++)
    {
        const double * row = &a[(size_t)(r) * cols];
        double s = 0.0;
        int n = 0;
        for(int c = 0; c <= std::min(rad,cols - 1); c++) { s += row[c]; n++; }
        for(int c = 0; c < cols; c++)
        {
            t[(size_t)(r) * cols + c] = s / n;
            int add = c + rad + 1, rem = c - rad;
            if(add < cols) { s += row[add]; n++; }
            if(rem >= 0) { s -= row[rem]; n--; }
        }
    }
    #pragma omp parallel for
    for(int c = 0; c < cols; c++)
    {
        double s = 0.0;
        int n = 0;
        for(int r = 0; r <= std::min(rad,rows - 1); r++) { s += t[(size_t)(r) * cols + c]; n++; }
        for(int r = 0; r < rows; r++)
        {
            a[(size_t)(r) * cols + c] = s / n;
            int add = r + rad + 1, rem = r - rad;
            if(add < rows) { s += t[(size_t)(add) * cols + c]; n++; }
            if(rem >= 0) { s -= t[(size_t)(rem) * cols + c]; n--; }
        }
    }
}

/*
 * @brief
 * Spread the deposits of a runout (DEP, m) over the area the flow covered (FH, the maximum flow height, m), deposit by
 * deposit (the connected groups of cells with a deposit):
 *  - a share (path_share) of its volume settles along the path of the flow near it, more where the flow was deep and
 *    the terrain gentle (none on slopes steeper than 0.6 m/m: material does not stay there)
 *  - the rest spreads around where it stopped, over the cells of the flow within the size of a deposit of its own
 *    volume (the area of debris flow deposits B = 20 V^(2/3), Griswold and Iverson 2008), in proportion to the flow
 *    height; a part (keep) keeps the shape the solver gave it
 * Each deposit stays near its own site (a small one spreads little, a large one more). Deposits outside the flow (in
 * depressions) stay where they are. The volume is kept.
 */
inline void RunoutDepositSpreadArea(GeoMapf * DEP, GeoMapf * FH, GeoMapf * DEM, float h_min, float path_share, float keep = 0.25f)
{
    int rows = DEP->Rows(), cols = DEP->Cols();
    size_t N = (size_t)(rows) * cols;
    double dx = std::fabs(DEM->cellSize());
    std::vector<double> w(N,0.0), d(N,0.0), pw(N,0.0), out(N,0.0);
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++)
    {
        size_t i = (size_t)(r) * cols + c;
        float v = DEP->data[r][c];
        if(!pcr::isMV(v) && v > 0.0f) d[i] = v;
        float h = FH->data[r][c];
        if(!pcr::isMV(h) && h > h_min && !pcr::isMV(DEM->data[r][c])) w[i] = h;
    }
    //the weights along the path: the flow height times how gentle the terrain is
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++)
    {
        size_t i = (size_t)(r) * cols + c;
        if(w[i] <= 0.0) continue;
        auto z = [&](int rr, int cc) { rr = std::clamp(rr,0,rows - 1); cc = std::clamp(cc,0,cols - 1); float v = DEM->data[rr][cc]; return pcr::isMV(v)? (double)(DEM->data[r][c]) : (double)(v); };
        double gx = (z(r,c + 1) - z(r,c - 1)) / (2.0 * dx), gy = (z(r + 1,c) - z(r - 1,c)) / (2.0 * dx);
        double g = std::max(0.0,1.0 - std::hypot(gx,gy) / 0.6);
        pw[i] = w[i] * g * g;
    }
    //the deposits outside the flow stay; those inside, deposit by deposit
    std::vector<int> label(N,-1);
    std::vector<int> cells, stack;
    int nlab = 0;
    for(size_t i = 0; i < N; i++)
    {
        if(d[i] <= 0.0) continue;
        if(w[i] <= 0.0) { out[i] += d[i]; continue; }
        if(label[i] >= 0) continue;
        //(the cells of this deposit: connected in eight directions)
        cells.clear();
        stack.assign(1,(int)(i));
        label[i] = nlab;
        int r0 = rows, r1 = -1, c0 = cols, c1 = -1;
        double vol = 0.0;
        while(!stack.empty())
        {
            int k = stack.back();
            stack.pop_back();
            cells.push_back(k);
            int r = k / cols, c = k % cols;
            r0 = std::min(r0,r); r1 = std::max(r1,r); c0 = std::min(c0,c); c1 = std::max(c1,c);
            vol += d[(size_t)k];
            for(int dr = -1; dr <= 1; dr++) for(int dc = -1; dc <= 1; dc++)
            {
                int rr = r + dr, cc = c + dc;
                if(rr < 0 || cc < 0 || rr >= rows || cc >= cols) continue;
                size_t j = (size_t)(rr) * cols + cc;
                if(label[j] >= 0 || d[j] <= 0.0 || w[j] <= 0.0) continue;
                label[j] = nlab;
                stack.push_back((int)(j));
            }
        }
        nlab++;
        //the size of a deposit of this volume, and the window around it
        double V = vol * dx * dx;
        double radius_m = std::sqrt(20.0 * std::pow(V,2.0 / 3.0) / 3.14159265);
        int rad = std::clamp((int)(std::lround(0.5 * radius_m / dx)),1,40);
        int m = 3 * rad + 1, mp = 4 * rad + 2;
        int wr0 = std::max(0,r0 - mp), wr1 = std::min(rows - 1,r1 + mp), wc0 = std::max(0,c0 - mp), wc1 = std::min(cols - 1,c1 + mp);
        int R = wr1 - wr0 + 1, C = wc1 - wc0 + 1;
        std::vector<double> sd((size_t)(R) * C,0.0), sw((size_t)(R) * C,0.0);
        for(int k : cells) { int r = k / cols, c = k % cols; sd[(size_t)(r - wr0) * C + (c - wc0)] = d[(size_t)k]; }
        for(int r = wr0; r <= wr1; r++) for(int c = wc0; c <= wc1; c++) sw[(size_t)(r - wr0) * C + (c - wc0)] = w[(size_t)(r) * cols + c];
        for(int k = 0; k < 3; k++) { RunoutBoxBlur(sd,R,C,rad); RunoutBoxBlur(sw,R,C,rad); }
        //(around the site: within m cells of the deposit; along the path: within mp cells)
        double ssum = 0.0, psum = 0.0;
        std::vector<double> spread((size_t)(R) * C,0.0);
        for(int r = wr0; r <= wr1; r++) for(int c = wc0; c <= wc1; c++)
        {
            size_t li = (size_t)(r - wr0) * C + (c - wc0), gi = (size_t)(r) * cols + c;
            if(w[gi] <= 0.0) continue;
            if(sw[li] > 1e-12 && r >= r0 - m && r <= r1 + m && c >= c0 - m && c <= c1 + m) { spread[li] = w[gi] * sd[li] / sw[li]; ssum += spread[li]; }
            psum += pw[gi];
        }
        double vpath = psum > 0.0? path_share * vol : 0.0;
        double vsite = vol - vpath;
        for(int k : cells) out[(size_t)k] += keep * d[(size_t)k] * (vsite / vol);
        double vspread = (1.0 - keep) * vsite;
        if(!(ssum > 0.0)) { for(int k : cells) out[(size_t)k] += (1.0 - keep) * d[(size_t)k] * (vsite / vol); vspread = 0.0; }
        for(int r = wr0; r <= wr1; r++) for(int c = wc0; c <= wc1; c++)
        {
            size_t li = (size_t)(r - wr0) * C + (c - wc0), gi = (size_t)(r) * cols + c;
            if(vspread > 0.0) out[gi] += spread[li] * vspread / ssum;
            if(vpath > 0.0) out[gi] += pw[gi] * vpath / psum;
        }
    }
    for(int r = 0; r < rows; r++) for(int c = 0; c < cols; c++)
    {
        if(pcr::isMV(DEP->data[r][c])) continue;
        DEP->data[r][c] = (float)(out[(size_t)(r) * cols + c]);
    }
}

/*
 * @brief
 * Spread deposits (thickness DEP, m) until the surface of the deposit (DEM + DEP) is nowhere steeper than the friction slope
 * of the material (MU per cell, mu_def where missing, at least mu_min), and the deposit is nowhere thicker than the lobe
 * thickness (HL per cell, see GetRunoutLobeThickness) above a lower neighbor. Material moves from a cell to its lower
 * neighbors (eight directions), in proportion to the excess towards them. Only deposited material moves, the terrain below
 * stays. Material that moves off the grid or onto missing values (the sea for example) is lost, its volume is added to lost
 * (m3).
 * A pile of material in a few cells (where the flow stopped) becomes a lobe, and on open terrain a fan, with the thickness of
 * debris flow deposits of that volume and the slope at which the material stops.
 */
inline void RunoutDepositRelax(GeoMapf * DEM, GeoMapf * DEP, GeoMapf * MU, float mu_def, float mu_min, int iter_max, double * lost = nullptr, GeoMapf * HL = nullptr)
{
    int rows = DEM->Rows();
    int cols = DEM->Cols();
    float dx = DEM->cellSize();
    const int dr[8] = {-1,1,0,0,-1,-1,1,1};
    const int dc[8] = {0,0,-1,1,-1,1,-1,1};
    const float dl[8] = {1.0f,1.0f,1.0f,1.0f,1.41421356f,1.41421356f,1.41421356f,1.41421356f};

    std::vector<float> delta(((size_t)(rows)) * ((size_t)(cols)),0.0f);
    std::vector<int> active;
    double vol_lost = 0.0;

    for(int iter = 0; iter < iter_max; iter++)
    {
        if(FFRunStopped()) break;
        //cells with a deposit
        active.clear();
        for(int r = 0; r < rows; r++)
        {
            for(int c = 0; c < cols; c++)
            {
                if(!pcr::isMV(DEM->data[r][c]) && DEP->data[r][c] > 1e-6f)
                {
                    active.push_back(r * cols + c);
                }
            }
        }
        if(active.size() == 0)
        {
            break;
        }

        float move_max = 0.0;
        for(int k = 0; k < active.size(); k++)
        {
            int r = active[k] / cols;
            int c = active[k] % cols;
            float d = DEP->data[r][c];
            float s_here = DEM->data[r][c] + d;
            float mu = mu_def;
            if(MU != nullptr && !pcr::isMV(MU->data[r][c]) && MU->data[r][c] > 0.0f)
            {
                mu = MU->data[r][c];
            }
            mu = std::max(mu_min,mu);
            float hl = 1e30f;
            if(HL != nullptr && !pcr::isMV(HL->data[r][c]) && HL->data[r][c] > 0.0f)
            {
                hl = HL->data[r][c];
            }

            //how much steeper than the friction slope is the surface towards each neighbor, or how much thicker than a lobe
            //is the deposit above a lower neighbor
            float e[8];
            float e_sum = 0.0;
            float e_max = 0.0;
            for(int i = 0; i < 8; i++)
            {
                e[i] = 0.0;
                int r2 = r + dr[i];
                int c2 = c + dc[i];
                //(off the grid or onto missing values: as if the terrain continues at the level of this cell)
                float s_n = DEM->data[r][c];
                if(r2 > -1 && c2 > -1 && r2 < rows && c2 < cols && !pcr::isMV(DEM->data[r2][c2]))
                {
                    s_n = DEM->data[r2][c2] + DEP->data[r2][c2];
                }
                float ex = (s_here - s_n) - mu * dl[i] * dx;
                if(d > hl && s_here > s_n)
                {
                    ex = std::max(ex,std::min(d - hl,s_here - s_n));
                }
                if(ex > 0.0f)
                {
                    e[i] = ex;
                    e_sum += ex;
                    e_max = std::max(e_max,ex);
                }
            }
            if(!(e_sum > 0.0f))
            {
                continue;
            }

            //move a quarter of the largest excess (half would level the two cells, a quarter keeps the simultaneous
            //moves of all cells stable), at most the deposit
            float move = std::min(d,0.25f * e_max);
            move_max = std::max(move_max,move);
            delta[active[k]] -= move;
            for(int i = 0; i < 8; i++)
            {
                if(e[i] > 0.0f)
                {
                    int r2 = r + dr[i];
                    int c2 = c + dc[i];
                    float m = move * e[i]/e_sum;
                    if(r2 > -1 && c2 > -1 && r2 < rows && c2 < cols && !pcr::isMV(DEM->data[r2][c2]))
                    {
                        delta[r2 * cols + c2] += m;
                    }else
                    {
                        vol_lost += m * dx * dx;
                    }
                }
            }
        }

        //apply the moves (also to the cells that received material)
        for(int k = 0; k < active.size(); k++)
        {
            int r = active[k] / cols;
            int c = active[k] % cols;
            for(int i = -1; i < 8; i++)
            {
                int r2 = i < 0? r : r + dr[i];
                int c2 = i < 0? c : c + dc[i];
                if(r2 > -1 && c2 > -1 && r2 < rows && c2 < cols)
                {
                    size_t j = ((size_t)(r2)) * cols + c2;
                    if(delta[j] != 0.0f)
                    {
                        DEP->data[r2][c2] = std::max(0.0f,DEP->data[r2][c2] + delta[j]);
                        delta[j] = 0.0f;
                    }
                }
            }
        }

        if(move_max < 1e-4f)
        {
            break;
        }
    }
    if(lost != nullptr)
    {
        *lost += vol_lost;
    }
}

#endif // RUNOUT2_H
