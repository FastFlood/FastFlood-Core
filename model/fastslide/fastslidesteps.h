#ifndef FASTSLIDESTEPS_H
#define FASTSLIDESTEPS_H

/*
 * The steps of FastSlide as functions of maps: the routing fractions (D-infinity), the soil depth of the steady state
 * (with the rapid calibration to a regional soil depth) and the runout of the failed material in pulses. FSCallModel
 * (app/fs_cli/fscallmodel.h) runs them one after the other; the tools of the interface and the scripts
 * (SoilDepth, FlowDebrisFast) run them on maps of their own.
 */

#include <vector>
#include <string>
#include <functional>
#include "../../geospatial/map/algorithms.h"
#include "../../algorithms/rasteralgorithms/derivatives.h"
#include "../../algorithms/rasteralgorithms/rasterreduce.h"
#include "../fastflood/fastflood.h"
#include "../../algorithms/rasteralgorithms/dinfinite.h"
#include "../../algorithms/soil/soildepth.h"
#include "../../algorithms/filter/dtmfilter.h"
#include "stability.h"
#include "runout2.h"

// the depressions of an elevation model: their ids (DEMDID), depths (DEMD) and volumes (the caller deletes the maps)
inline void GetDepressions(
    GeoMapf * DEM,
    GeoMapf *& DEMDID, // output
    std::vector<float> & depressionvols, // output
    std::vector<float> & depressioncvols, // output
    GeoMapf *& DEMD // output
    )
{
    float dx = DEM->cellSize();
    GeoMapf * DEMDM = nullptr;

    DEMD = SpreadDepressionFind(DEM);

    DEMDM = new GeoMapf(nullptr,  DEM->nrCols(),DEM->nrRows(), DEM->north(), DEM->west(), DEM->cellSize(),DEM->cellSizeY());

    int depressioncells = 0;
    #pragma omp parallel for collapse(2) reduction(+:depressioncells)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {
                float valn = DEMD->data[r][c]-DEM->data[r][c];

                if(valn > 0.0001)
                {
                    DEMDM->data[r][c] = DEMD->data[r][c];
                    depressioncells++;

                }else
                {
                    pcr::setMV(DEMDM->data[r][c]);
                }
                DEMD->data[r][c] = valn;
            }else
            {
                pcr::setMV(DEMDM->data[r][c]);
            }
        }
    }

    DEMDID = Clump(DEMDM,0.1,true);
    delete DEMDM;

    //get depression volumes
    float cellarea = dx * dx;

    int max_id = 0;
    for(int r = 0; r < DEMDID->Rows();r++)
    {
        for(int c = 0; c < DEMDID->Cols();c++)
        {
            if(!pcr::isMV(DEMDID->data[r][c]))
            {
                if(DEMDID->data[r][c] > max_id)
                {
                    max_id = DEMDID->data[r][c];
                }
            }
        }
    }
    depressionvols.assign(max_id + 1, 0.0);

    #pragma omp parallel for
    for(int i = 0; i < depressionvols.size(); i++)
    {
        float total_vol = 0.0;
        for(int r = 0; r < DEMDID->Rows();r++)
        {
            for(int c = 0; c < DEMDID->Cols();c++)
            {
                if(!pcr::isMV(DEMDID->data[r][c]))
                {
                    if(((int)DEMDID->data[r][c]) == i)
                    {
                        total_vol += cellarea * DEMD->data[r][c];
                    }
                }
            }
        }
        depressionvols[i] = total_vol;
    }


    depressioncvols.assign(depressionvols.size(), 0.0);


    FF_INFO("Found depressions: " + std::to_string(depressioncvols.size()) + " " + std::to_string(depressioncells));
    if(depressioncvols.size() == 0)
    {
      depressionvols.push_back(0.0);
      depressioncvols.push_back(0.0);
    }
}

// the routing fractions of D-infinity to the four neighbours (x left, x right, y up, y down), the caller deletes them
inline std::vector<GeoMapf*> FSDinfGradients(GeoMapf * DEM)
{
    GeoMapf* GradX1 = DEM->GetCopy0();
    GeoMapf* GradX2 = DEM->GetCopy0();
    GeoMapf* GradY1 = DEM->GetCopy0();
    GeoMapf* GradY2 = DEM->GetCopy0();

    #pragma omp parallel for collapse(2)
    for (int r = 0; r < DEM->Rows(); r++) {
        for (int c = 0; c < DEM->Cols(); c++) {
            if (!pcr::isMV(DEM->data[r][c])) {
                float gx1 = std::min(0.0, -UF2D_Derivative(DEM, r, c, UF_DIRECTION_X, 1.0, UF_DERIVATIVE_L));
                float gx2 = std::max(0.0, -UF2D_Derivative(DEM, r, c, UF_DIRECTION_X, 1.0, UF_DERIVATIVE_R));
                float gy1 = std::min(0.0, -UF2D_Derivative(DEM, r, c, UF_DIRECTION_Y, 1.0, UF_DERIVATIVE_L));
                float gy2 = std::max(0.0, -UF2D_Derivative(DEM, r, c, UF_DIRECTION_Y, 1.0, UF_DERIVATIVE_R));

                float gtot = std::max(1e-12f, std::fabs(gx1) + std::fabs(gx2) + std::fabs(gy1) + std::fabs(gy2));
                GradX1->data[r][c] = gx1 / gtot;
                GradX2->data[r][c] = gx2 / gtot;
                GradY1->data[r][c] = gy1 / gtot;
                GradY2->data[r][c] = gy2 / gtot;
            } else {
                pcr::setMV(GradX1->data[r][c]);
                pcr::setMV(GradX2->data[r][c]);
                pcr::setMV(GradY1->data[r][c]);
                pcr::setMV(GradY2->data[r][c]);
            }
        }
    }
    return {GradX1, GradX2, GradY1, GradY2};
}

// the parameters of the soil depth of the steady state: production of soil (m/year), the depth at which the production
// halves (m) and the creep of the soil downslope (m2/year)
struct FSSoilDepthOptions
{
    float production = 0.001f;
    float thickness = 25.0f;
    float movement = 0.01f;
    int iterations = 25;
    double mult = 1.0;                     // multiplier of the depth (calibration)
    GeoMapf * reference = nullptr;          // a regional soil depth (for example SoilGrids) for the rapid calibration
    double reference_to_m = 0.001;         // the units of the reference to meters (mm: 0.001)
    double reference_scale = 3.0;          // the depth that can fail as a multiple of the reference (SoilGrids gives
                                           // shallow regional depths: without it the volumes are far too small)
    float reference_window = 800.0f;       // the size of the window of the regional average of the reference (m)
    float model_window = 200.0f;           // the size of the window of the regional average of the model (m)
};

// the soil depth of the steady state between production and downslope movement of the soil (AS_SoilDepthSolve), with
// the rapid calibration: the model is scaled region by region to the average of the reference (the caller deletes it)
inline GeoMapf * FSSoilDepth(GeoMapf * DEM, const std::vector<GeoMapf*> & dinf, const FSSoilDepthOptions & o)
{
    float dx = DEM->cellSize();
    GeoMapf* prod = DEM->GetCopy0();
    GeoMapf* thickness = DEM->GetCopy0();
    GeoMapf* mov = DEM->GetCopy0();
    GeoMapf* flowwidth = DEM->GetCopy0();

    #pragma omp parallel for collapse(2)
    for(int r=0; r<DEM->Rows(); r++) {
        for(int c=0; c<DEM->Cols(); c++) {
            prod->data[r][c] = o.production;
            thickness->data[r][c] = o.thickness;
            mov->data[r][c] = o.movement;
            flowwidth->data[r][c] = dx;
        }
    }

    GeoMapf* sd_res = AS_SoilDepthSolve(dinf, DEM, prod, thickness, mov, flowwidth, o.iterations, true);

    // Apply calibration modifiers and adjust derived result
    if(o.mult != 1.0) {
        #pragma omp parallel for collapse(2)
        for(int r=0; r<DEM->Rows(); r++) {
            for(int c=0; c<DEM->Cols(); c++) {
                if(!pcr::isMV(sd_res->data[r][c]))
                    sd_res->data[r][c] *= o.mult;
            }
        }
    }
    delete prod; delete thickness; delete mov; delete flowwidth;

    if (o.reference != nullptr) {
        FF_INFO("Rapid soil depth calibration");
        //see what average soil depth we have
        GeoMapf* SD_AV = WindowAverageCasc(sd_res,o.model_window,dx);
        GeoMapf* SD_ARCAV = WindowAverageCasc(o.reference,o.reference_window,dx);

        //make it match on average region by region
        #pragma omp parallel for collapse(2)
        for(int r=0; r<DEM->Rows(); r++) {
            for(int c=0; c<DEM->Cols(); c++) {
                if(!pcr::isMV(sd_res->data[r][c]) && !pcr::isMV(o.reference->data[r][c])) {
                    //normalize to the regional estimates, in meters
                    sd_res->data[r][c] *= o.mult*o.reference_scale*o.reference_to_m*SD_ARCAV->data[r][c]/std::max(0.001f,SD_AV->data[r][c]);
                    sd_res->data[r][c] = std::max(0.1f,sd_res->data[r][c]);
                }
            }
        }
        delete SD_AV; SD_AV = nullptr;
        delete SD_ARCAV; SD_ARCAV = nullptr;
    }
    return sd_res;
}

// the inputs of the runout (FSRunout): the elevation, the material that fails (m of solids and of fluids per cell) and
// the properties of the flow
struct FSRunoutInputs
{
    GeoMapf * manning = nullptr;
    GeoMapf * density = nullptr;
    GeoMapf * bfa = nullptr;                // basal friction angle (radians)
    GeoMapf * flood_wh = nullptr;           // water of a flood the flow runs into (optional)
    GeoMapf * coh = nullptr;                // erosion of the soil on the way (optional): cohesion, friction angle, soil depth
    GeoMapf * ifa = nullptr;
    GeoMapf * sd = nullptr;
    GeoMapf * source_solid = nullptr;
    GeoMapf * source_fluid = nullptr;
    int pulses = 1;
    bool bfa_auto = false;                 // the apparent friction of the volume and drop above each cell (and Voellmy xi)
    float xi = 0.0f;
    float mult_bfa = 1.0f;
    bool depressions = false;              // material stops in depressions deeper than pit_depth
    float pit_depth = 0.0f;
    int spread_iters = 0;
    float path_share = 0.15f;              // the share of the deposit along the path of the flow (see RunoutDepositSpreadArea)
    bool spread_area = true;               // the deposits spread over the flow around their sites
    float packing = 0.6f;                  // how much the moving mass stretches along its path for its flow height: its
                                           // length is dx (L / dx)^packing (L: the spread of the travel distances of
                                           // its material); 1: all of L (thins as 1/L downstream), lower: more compact
    bool erosion = false;
};

// the results of the runout (the caller deletes the maps; erosion only with the erosion)
struct FSRunoutResult
{
    GeoMapf * hmax = nullptr;               // maximum flow height (m)
    GeoMapf * vmax = nullptr;               // maximum velocity (m/s)
    GeoMapf * dep = nullptr;                // deposit (m)
    GeoMapf * erosion = nullptr;            // erosion (m)
    double vol_source = 0.0, vol_dep = 0.0, vol_dep_depr = 0.0, vol_lost_relax = 0.0;
};

// the runout of the failed material over the terrain in pulses (tick: the part done, false stops early)
inline FSRunoutResult FSRunout(GeoMapf * DEM, const FSRunoutInputs & in, const std::function<bool(double)> & tick = nullptr)
{
    float dx = DEM->cellSize();
    GeoMapf * source_solid = in.source_solid;
    GeoMapf * source_fluid = in.source_fluid;
    //the runout is done in pulses. Every pulse has the flow of the whole event (its velocity and height depend on the
    //volume), runs over the terrain with the deposits of the earlier pulses, and deposits its share of the material.
    //So the deposits of the earlier pulses divert the later material, and lobes and fans build up.
    int n_pulses = std::max(1,in.pulses);
    float pulse_frac = 1.0f/((float)(n_pulses));

    GeoMapf * DEPACC = DEM->GetCopy0();
    GeoMapf * MUACC = DEM->GetCopy0();
    GeoMapf * HLACC = DEM->GetCopy0();
    GeoMapf * HMAXACC = DEM->GetCopy0();
    GeoMapf * VMAXACC = DEM->GetCopy0();
    GeoMapf * EROSIONACC = DEM->GetCopy0();
    GeoMapf * EROSIONK = DEM->GetCopy0();
    double vol_source = 0.0;
    double vol_lost_relax = 0.0;
    double vol_dep_solve = 0.0;
    double vol_dep_depr = 0.0;
    float mu_sum = 0.0;
    float mu_n = 0.0;

    for(int r=0; r<DEM->Rows(); r++) {
        for(int c=0; c<DEM->Cols(); c++) {
            if(!pcr::isMV(DEM->data[r][c])) {
                vol_source += (source_solid->data[r][c] + source_fluid->data[r][c]) * dx * dx;
            }
        }
    }

    for(int pulse = 0; pulse < n_pulses; pulse++)
    {
        if(tick && !tick((double)(pulse) / n_pulses))
        {
            break;
        }
        //terrain with the deposits of the earlier pulses
        GeoMapf * DEMK = DEM->GetCopy();
        #pragma omp parallel for collapse(2)
        for(int r=0; r<DEMK->Rows(); r++) {
            for(int c=0; c<DEMK->Cols(); c++) {
                if(!pcr::isMV(DEMK->data[r][c])) {
                    DEMK->data[r][c] += DEPACC->data[r][c];
                }
            }
        }

        //network without pits (see GetRunoutNetwork), all routing of the runout uses it
        GeoMapf * DEMM = nullptr;
        std::vector<GeoMapf*> dinfr = GetRunoutNetwork(DEMK,&DEMM);

        GeoMapf * SourceONE = source_solid->GetCopy1();
        GeoMapf * SourceH = source_solid->GetCopy();
        GeoMapf * SourceHZ = source_solid->GetCopy0();
        #pragma omp parallel for collapse(2)
        for(int r=0; r<DEM->Rows(); r++) {
            for(int c=0; c<DEM->Cols(); c++) {
                if(!pcr::isMV(source_solid->data[r][c])) {
                    SourceH->data[r][c] += source_fluid->data[r][c];
                    SourceHZ->data[r][c] = SourceH->data[r][c] * DEMK->data[r][c];
                    if(SourceH->data[r][c] > 0.001) {
                        SourceONE->data[r][c] = 1.0;
                    } else {
                        SourceONE->data[r][c] = 0.0;
                    }
                }
            }
        }

        GeoMapf * ACC1 = AccufluxDInfinite(dinfr,SourceONE,25);
        GeoMapf * ACCH = AccufluxDInfinite(dinfr,SourceH,25);
        GeoMapf * ACCACC1 = AccufluxDInfinite(dinfr,ACC1,25);
        GeoMapf * ACCDIST = DEM->GetCopy0();
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                ACCDIST->data[r][c] = dx * ACCACC1->data[r][c]/std::max(ACC1->data[r][c],0.001f);
                }
            }
        }

        GeoMapf * ACCDISTVAR = DInfiniteVariance(dinfr,ACCDIST,SourceONE,ACC1,25);
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                ACCDISTVAR->data[r][c] = std::sqrt(12.0 * ACCDISTVAR->data[r][c]);
                }
            }
        }

        GeoMapf * LSH = DEM->GetCopy0();
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                LSH->data[r][c] = ACCH->data[r][c]/ std::max(dx,ACCDISTVAR->data[r][c]);
                }
            }
        }

        GeoMapf * FW = GetFlowWidthFromRiverVolume(DEMK,LSH,5);

        GeoMapf* manning = in.manning;
        GeoMapf* ifa = in.bfa;
        GeoMapf* rocksizemap = DEM->GetCopy0();

        #pragma omp parallel for collapse(2)
        for(int r=0; r<DEM->Rows(); r++) {
            for(int c=0; c<DEM->Cols(); c++) {
                rocksizemap->data[r][c] = 0.05f;
            }
        }

        //friction: the apparent friction of the landslides (volume and drop above each cell), or the basal friction angle
        FSRunoutOptions ropt;
        ropt.mult_bfa = in.mult_bfa;
        GeoMapf * MUAUTO = nullptr;
        if(in.bfa_auto)
        {
            GeoMapf * ACCHZ = AccufluxDInfinite(dinfr,SourceHZ,25);
            GeoMapf * ACCV = ACCH->GetCopy();
            GeoMapf * ACCVZ = ACCHZ->GetCopy();
            #pragma omp parallel for collapse(2)
            for(int r=0; r<DEM->Rows(); r++) {
                for(int c=0; c<DEM->Cols(); c++) {
                    if(!pcr::isMV(DEM->data[r][c])) {
                        ACCV->data[r][c] *= dx * dx;
                        ACCVZ->data[r][c] *= dx * dx;
                    }
                }
            }
            MUAUTO = GetRunoutApparentFriction(DEMK,ACCV,ACCVZ);
            ropt.MU = MUAUTO;
            ropt.voellmy_xi = in.xi;
            delete ACCHZ; delete ACCV; delete ACCVZ;
        }

        std::vector<float> depr_vols;
        std::vector<float> depr_cvols;
        GeoMapf * DEMDID = nullptr;
        GeoMapf * DEMD = nullptr;

        if(in.depressions) {
          GetDepressions(DEMK, DEMDID, depr_vols, depr_cvols, DEMD);

          //depressions less deep than runout_pit_depth do not capture material (pits in lidar elevation models,
          //the network passes over them), otherwise every pit along the path gets a deposit of its own
          std::vector<float> depr_depth(depr_vols.size(),0.0f);
          for(int r=0; r<DEM->Rows(); r++) {
              for(int c=0; c<DEM->Cols(); c++) {
                  if(!pcr::isMV(DEMDID->data[r][c])) {
                      int id = DEMDID->data[r][c];
                      if(id > -1 && id < depr_depth.size()) {
                          depr_depth[id] = std::max(depr_depth[id],DEMD->data[r][c]);
                      }
                  }
              }
          }
          for(int r=0; r<DEM->Rows(); r++) {
              for(int c=0; c<DEM->Cols(); c++) {
                  if(!pcr::isMV(DEMDID->data[r][c])) {
                      int id = DEMDID->data[r][c];
                      if(id < 0 || id >= depr_depth.size() || depr_depth[id] < in.pit_depth) {
                          pcr::setMV(DEMDID->data[r][c]);
                      }
                  }
              }
          }
        }

        std::vector<GeoMapf *> runout_res;

        //the monotonic DEM drives the flow (no slopes into the pits that the network passes over)
        if(in.erosion && in.coh && in.ifa && in.sd) {
            runout_res = DinfiniteLandslideMomentumDepositionErosionSolve2(
                dinfr, DEMM, manning, source_solid, source_fluid,
                in.density,
                ACCH, FW, ifa, rocksizemap, in.flood_wh, ACCDISTVAR, DEMDID,
                depr_vols, depr_cvols, in.coh, in.ifa, in.sd,
                EROSIONK, 1.0f, 25, ropt);

        } else {
            runout_res = DinfiniteLandslideMomentumDepositionSolve2(
                dinfr, DEMM, manning, source_solid, source_fluid, in.density,
                ACCH, FW, ifa, rocksizemap, in.flood_wh, ACCDISTVAR, DEMDID,
                depr_vols, depr_cvols, 25, ropt);
        }

        GeoMapf * FHM = DEM->GetCopy0();
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                //(the moving mass stays packed: it stretches less than the spread of the travel distances of its
                // material, so the flow keeps more of its height downstream; the deposits are not changed by this)
                float len = std::max(dx,ACCDISTVAR->data[r][c]);
                if(in.packing < 0.999f) len = dx * std::pow(len/dx,std::max(0.0f,in.packing));
                FHM->data[r][c] = ((runout_res[0]->data[r][c] + runout_res[1]->data[r][c])/(dx * len));
                }
            }
        }

        GeoMapf * DEMTEMP = DEMK->GetCopy();
        if(in.flood_wh) {
            #pragma omp parallel for collapse(2)
            for(int r=0; r<DEMTEMP->Rows(); r++) {
                for(int c=0; c<DEMTEMP->Cols(); c++) {
                    if(!pcr::isMV(DEMTEMP->data[r][c])) {
                        DEMTEMP->data[r][c] += in.flood_wh->data[r][c];
                    }
                }
            }
        }

        std::vector<GeoMapf *> results_widthdir = GetFlowWidthDirectionFromRiverVolume(DEMTEMP,FHM,5);
        GeoMapf * RATIO = DEM->GetCopy0();
        GeoMapf * HTEMP = DEM->GetCopy0();
        //deposit of this pulse (m), from the solver and in the depressions
        GeoMapf * DEPK = DEM->GetCopy0();

        float scale_subcell = std::min(1.0f,(float)(std::max(0.1,std::exp(-0.075*dx))));

        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    results_widthdir[1]->data[r][c] = -results_widthdir[1]->data[r][c];
                    results_widthdir[2]->data[r][c] = -results_widthdir[2]->data[r][c];

                    float scale_subcell_here = scale_subcell;
                    float frac_ratio_subcell = (std::min(0.25f * dx,FHM->data[r][c])/FHM->data[r][c]);
                    scale_subcell_here = std::max(0.0f,std::min(1.0f,frac_ratio_subcell * scale_subcell_here + (1.0f-frac_ratio_subcell)));
                    RATIO->data[r][c]=std::min(1.0f,std::max(0.0f,scale_subcell_here*results_widthdir[0]->data[r][c] - dx)/std::max(0.0001f,results_widthdir[0]->data[r][c]));
                    DEMTEMP->data[r][c]=DEMTEMP->data[r][c] + (1.0-RATIO->data[r][c]) * FHM->data[r][c];
                    HTEMP->data[r][c]= RATIO->data[r][c] * FHM->data[r][c];

                    DEPK->data[r][c] = runout_res[4]->data[r][c]/(dx * dx);

                    if(in.depressions && DEMDID != nullptr && !pcr::isMV(DEMDID->data[r][c]))
                    {
                        int id = DEMDID->data[r][c];
                        if(!(id >= depr_cvols.size() || id < 0))
                        {
                            float frac = std::min(1.0f,std::max(0.0f,depr_cvols.at(id)/ std::max(0.01f,depr_vols.at(id))));
                            HTEMP->data[r][c] += DEMD->data[r][c] * frac;
                            DEPK->data[r][c] += DEMD->data[r][c] * frac;
                            #pragma omp atomic
                            vol_dep_depr += pulse_frac * DEMD->data[r][c] * frac * dx * dx;
                        }
                    }
                }
            }
        }

        GeoMapf * FHCORR = DiffusiveMaxWavePrefDir(DEMTEMP,HTEMP, results_widthdir[1], results_widthdir[2],75,0.1);
        GeoMapf * FHCORR2 = DiffusiveMaxWave(DEMTEMP,FHCORR,50,0.1);

        //maximum flow height of this pulse
        GeoMapf * HMAXK = DEM->GetCopy0();
        #pragma omp parallel for collapse(2)
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    HMAXK->data[r][c] = (1.0-RATIO->data[r][c]) * FHM->data[r][c] + FHCORR2->data[r][c];
                }
            }
        }

        //the deposits of this pulse cover the flow, not only the cells along its centre line (see RunoutDepositSpreadFlow)
        RunoutDepositSpreadFlow(DEPK,HMAXK,0.01f,in.spread_iters);
        //and over the flow around the sites of the deposits, at the scale of their volume, and a share along the path
        if(in.spread_area)
        {
            RunoutDepositSpreadArea(DEPK,HMAXK,DEMK,0.01f,in.path_share);
        }

        //maximum flow height and velocity over the pulses, deposits and erosion are the share of this pulse
        for (int r = 0; r < DEM->Rows(); r++)
        {
            for(int c = 0; c < DEM->Cols(); c++)
            {
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    float hmax = HMAXK->data[r][c];
                    HMAXACC->data[r][c] = std::max(HMAXACC->data[r][c],hmax);
                    //thickness of the deposit lobe for the volume that comes through here (see GetRunoutLobeThickness)
                    if(ACCH->data[r][c] > 1e-6f)
                    {
                        HLACC->data[r][c] = std::max(HLACC->data[r][c],GetRunoutLobeThickness(ACCH->data[r][c] * dx * dx));
                    }
                    VMAXACC->data[r][c] = std::max(VMAXACC->data[r][c],runout_res[2]->data[r][c]);
                    DEPACC->data[r][c] += pulse_frac * DEPK->data[r][c];
                    EROSIONACC->data[r][c] += pulse_frac * EROSIONK->data[r][c];
                    vol_dep_solve += pulse_frac * runout_res[4]->data[r][c];
                    if(runout_res[4]->data[r][c] > 0.0f && runout_res[6]->data[r][c] > 0.0f)
                    {
                        //friction of the material where it deposits (for the slope of the deposits)
                        MUACC->data[r][c] = runout_res[6]->data[r][c];
                        mu_sum += runout_res[6]->data[r][c];
                        mu_n += 1.0;
                    }
                }
            }
        }

        //the deposits take the slope at which the material stops (see RunoutDepositRelax)
        float mu_def = mu_n > 0.5? mu_sum/mu_n : 0.15f;
        RunoutDepositRelax(DEM,DEPACC,MUACC,mu_def,0.02f,3000,&vol_lost_relax,HLACC);

        for(int i = 0; i < runout_res.size(); i++)
        {
            delete runout_res[i];
        }
        delete SourceONE; delete SourceH; delete SourceHZ;
        delete ACC1; delete ACCH; delete ACCACC1; delete ACCDIST; delete ACCDISTVAR;
        delete LSH; delete FW; delete rocksizemap;
        delete FHM; delete DEMTEMP;
        delete results_widthdir[0]; delete results_widthdir[1]; delete results_widthdir[2];
        delete RATIO; delete HTEMP; delete DEPK; delete HMAXK;
        delete FHCORR; delete FHCORR2;
        delete dinfr[0]; delete dinfr[1]; delete dinfr[2]; delete dinfr[3];
        delete DEMM; delete DEMK;
        if(MUAUTO) delete MUAUTO;
        if(DEMDID) delete DEMDID;
        if(DEMD) delete DEMD;
    }

    //mass balance of the runout
    double vol_dep = 0.0;
    for(int r=0; r<DEM->Rows(); r++) {
        for(int c=0; c<DEM->Cols(); c++) {
            if(!pcr::isMV(DEM->data[r][c])) {
                vol_dep += DEPACC->data[r][c] * dx * dx;
            }
        }
    }
    FF_INFO("Runout: source volume " + std::to_string(vol_source) + " m3, deposited " + std::to_string(vol_dep) + " m3 (in depressions " + std::to_string(vol_dep_depr) + " m3), left the area while spreading " + std::to_string(vol_lost_relax) + " m3, the rest left the area with the flow or was eroded/added");

    FSRunoutResult res;
    res.hmax = HMAXACC;
    res.vmax = VMAXACC;
    res.dep = DEPACC;
    res.erosion = EROSIONACC;
    res.vol_source = vol_source;
    res.vol_dep = vol_dep;
    res.vol_dep_depr = vol_dep_depr;
    res.vol_lost_relax = vol_lost_relax;
    delete MUACC; delete HLACC; delete EROSIONK;
    return res;
}

#endif
