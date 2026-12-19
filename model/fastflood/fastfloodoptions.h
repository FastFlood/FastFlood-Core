#ifndef FASTFLOODOPTIONS_H
#define FASTFLOODOPTIONS_H

/*
 * The settings of a run of the rapid FastFlood model (ff_do_algo_fastflood, fastflood.h), and what the run keeps between
 * its steps. One per run: the program of the model fills it from its command line (app/ff_cli/inputprepare/
 * ffprepoptions.h), so several runs in one program (FastHazard) do not share anything. The defaults are those of the
 * program. The methods are described at the functions that use them (flowwidthq.h, demchannel.h, spread.h).
 */

#include "../../algorithms/rasteralgorithms/demchannel.h"

#include <memory>


struct FastFloodOptions
{
    // --- the cross sections ------------------------------------------------------------------------------------------
    // Manning multiplier of the conveyance of the cross sections (-man_cscprof). It was 2.0, when the cross sections used
    // the sum of the four one-sided gradients (2 - 2.8 times the bed slope) with a minimum of 1e-2 and no backwater; with
    // the reach slope (minimum 1e-5) 1.0 is right, 2 gives the former behaviour
    float manning_mult_cscprof = 1.0f;

    // --- the routing elevation ---------------------------------------------------------------------------------------
    // flats that drain towards their outlet and away from higher ground (-flatres; SpreadMonotonicReconstructFlatRes)
    bool flatres = true;
    // river splits from the permanent water (-riversplit; with the splits found on the grid, see demchannel.h)
    FFRiverSplits riversplit;

    // --- slopes ------------------------------------------------------------------------------------------------------
    // the long, adaptive reach fit for flows from this discharge (m3/s; -reachslope, -reachslope_q), see FFReachSlope
    float reach_qnew = 50.0f;
    // slope of the large rivers from this drainage area (km2; 0: off; -slopemin_da), at least c A^-e, see
    // FFLargeRiverSlope
    float slopemin_da = 1000.0f;
    float slopemin_c = 0.0035f;
    float slopemin_e = 0.35f;
    // flow length of the four-direction routing (-flowlen), the direction averaged over +-radius cells, see
    // FFFlowLengthFactor
    bool flowlen = true;
    int flowlen_radius = 4;

    // --- backwater (-backwater 0 off, 1 simple, 2 standard step), see FFBackwaterLevels --------------------------------
    int backwater = 2;
    bool bw_drawdown = false;      // also lowered levels (-backwater_drawdown)
    float bw_qmin = 1.0f;          // river cells: at least this discharge (m3/s; -backwater_qmin)
    float bw_lateral_m = 2000.0f;  // half width of the sections of the standard step (m; -backwater_lateral)
    float bw_maxraise = 10.0f;     // the largest raise of a river level (m; -backwater_maxraise)

    // --- the water-level pre-distribution of the rivers (-predist 3 blend, 2 levels, 1 cascade), see FFLevelPreDistribute
    int predist = 3;
    float predist_qmin = 1.0f;          // a level from this discharge (m3/s; -predist_qmin)
    float predist_da = 10.0f;           // ... and this drainage area (km2; -predist_da), see FFLevelRiverCells
    float predist_spread_da = 100.0f;   // rivers that spread their full distance from this drainage area (km2)
    float predist_blend_m = 200.0f;     // the fade of the blend (m), see FFLevelBlendWeight
    // steady-state compensation: the velocity at this reference runoff rate (mm/h; 0: the event's own; -sscomp_rref),
    // with this exponent (-sscomp_vexp)
    float sscomp_rref = 19.1f;
    float sscomp_vexp = 0.25f;

    // --- maps of the application (not owned; nullptr: none; ignored on another grid) -----------------------------------
    // the depth of the river bed carved into the elevation: the reach slope adds it back (water surface, not bed)
    GeoMapf * reach_height_add = nullptr;
    // the pre-calibration Manning multiplier of the rivers, for the roughness of the 1D channels (-precalib)
    GeoMapf * precalib_man = nullptr;
    // the mapped waterways (> 0): their flow gets a water level whatever its drainage area
    GeoMapf * predist_waterway = nullptr;
    // the depressions drawn by the user (> 0.5): the model stores water in every depression that holds such cells
    GeoMapf * user_depr = nullptr;

    // --- what the run gives back -------------------------------------------------------------------------------------
    // the slope used in the conveyance of the cross sections, kept when asked (-slopeout)
    bool keep_slope_used = false;
    std::shared_ptr<GeoMapf> slope_used;
};

#endif // FASTFLOODOPTIONS_H
