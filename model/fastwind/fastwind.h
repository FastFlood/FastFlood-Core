#ifndef FASTWIND_H
#define FASTWIND_H

#include <fastmath.h>

#include "../geospatial/map/map.h"
#include "../common/threading/parallel.h"


/*
 -key <your-api-key> -sim -dem bolund_dem.tif -vxbcond 10 -vybcond 0 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif


-key <your-api-key> -sim -dem dem_block.tif -man rl_block.tif -bh bh_block.tif -vxbcond 10 -vybcond 0 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif
-key <your-api-key> -sim -autoscenario -61.559959018 15.688957979 -61.165043425 15.169320632 50 high 270 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif
-key <your-api-key> -sim -autoscenario -61.399107658355845 15.321686105862176 -61.36651054564369 15.29024521473749 50 high 270 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif

-autohazard flashfloodfluvialflood 100 medium
-key <your-api-key> -sim -autoscenario -61.391806431 15.302905255 -61.377766048 15.29216288 50 medium 270 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif
-key <your-api-key> -sim -autohazard -61.39863489324715 15.320432145233246 -61.366037975773295 15.288991254108561 50 medium 270 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif
-key <your-api-key> -key <your-api-key> -sim -autohazard -61.39863489324715 15.320432145233246 -61.366037975773295 15.288991254108561 50 wind medium 270 -dout dem.tif -bhout bh.tif -vtotout vtot.tif -vxyzout v.tif -gout g.tif -pout p.tif
*/

#define FW_MAX_SLOPE 1.0f

static const bool BLOCK_BUILDINGS = true;

/**
 * @brief Helper to dispatch row iterations across the thread pool via efficient block chunking.
 * Each chunk runs contiguous rows directly on a thread without work-stealing or per-row atomics.
 * Uses a local completion counter so concurrent directional simulations never block each other
 * on global thread pool barriers.
 */
template <typename F>
inline void ParallelOrSerialFor(int start, int end, F&& func, int min_rows_for_parallel = 16) {
    int total = end - start;
    if (total <= 0) return;
    int n_threads = static_cast<int>(GetTPool().get_active_threads());
    if (total < min_rows_for_parallel || n_threads <= 1) {
        for (int i = start; i < end; ++i) {
            func(i);
        }
        return;
    }

    int n_chunks = std::min(total, n_threads);
    std::atomic<int> remaining(n_chunks - 1);

    for (int k = 1; k < n_chunks; ++k) {
        int r_start = start + (total * k) / n_chunks;
        int r_end = start + (total * (k + 1)) / n_chunks;

        GetTPool().push([&func, r_start, r_end, &remaining]() {
            for (int r = r_start; r < r_end; ++r) {
                func(r);
            }
            remaining.fetch_sub(1, std::memory_order_release);
        });
    }

    // Calling thread computes chunk 0 directly
    int r0_start = start;
    int r0_end = start + total / n_chunks;
    for (int r = r0_start; r < r0_end; ++r) {
        func(r);
    }

    while (remaining.load(std::memory_order_acquire) > 0) {
        std::this_thread::yield();
    }
}

/**
 * @brief Resamples a source grid to a destination grid.
 *
 * @param src The source map to resample from.
 * @param dst The destination map to resample to.
 * @param method The resampling method (1 for bilinear interpolation).
 */
inline void ResampleGrid(GeoMapf * src, GeoMapf * dst, int method) {
    if (method == 1) { // Bilinear interpolation
        ParallelOrSerialFor(0, dst->nrRows(), [&](int r) {
            for (int c = 0; c < dst->nrCols(); ++c) {
                // Calculate world coordinates of the center of the destination cell
                double x = dst->west() + (c + 0.5) * dst->cellSizeX();
                // Note: y-coordinate calculation depends on whether cellSizeY is positive or negative.
                // The SampleLinear function should handle this correctly.
                double y = dst->north() + (r + 0.5) * dst->cellSizeY();

                // Sample from the source map using bilinear interpolation
                dst->data[r][c] = src->SampleLinear(x, y);
            }
        });
    }
}

// ------------------------------------------------------------------------------------------------
// ROUGHNESS AND THE BOUNDARY CONDITIONS
// The reference wind (VEL_HIGH_X/Y) is a wind measured over land: at ref_wind_height above a surface of roughness
// bc_ref_roughness (open terrain, 0.05 m, as the stations ERA5-Land is corrected with). Every cell gets it for its
// own roughness with the terrain factor of EN 1991-1-4 (Eurocode 1, 4.3.2):
//   v(z) = kr(z0) ln(max(z, zmin(z0)) / z0) vb,   kr = 0.19 (z0 / 0.05)^0.07
// relative to the same expression for the reference height and roughness, so a cell with the reference roughness gets
// exactly the reference wind at the reference height. zmin (EN table 4.1: 1 m for the sea, 2 m for open land, 5 m for
// suburbs and forest, 10 m for cities) is where the log law ends: below it the wind is taken as at zmin (for buildings
// the canopy profile of the urban morphology takes over). Above the blending height (100 m) the surface no longer
// matters: from 100 to 200 m the factor goes over to that of the reference roughness.
// ------------------------------------------------------------------------------------------------

// the height below which the log law does not hold (EN 1991-1-4 table 4.1: 0.003 m -> 1 m, 0.05 -> 2, 0.3 -> 5, 1 -> 10)
inline float FWLogLawMinHeight(float z0)
{
    return std::max(1.0f, std::min(10.0f, 10.0f * std::pow(std::max(1e-5f, z0), 0.55f)));
}

// kr(z0) ln(max(z, zmin) / z0): the mean wind at height z over roughness z0, per unit of the basic wind
inline float FWTerrainWind(float z, float z0)
{
    z0 = std::max(1e-4f, z0);
    float kr = 0.19f * std::pow(z0 / 0.05f, 0.07f);
    float ze = std::max(z, std::max(FWLogLawMinHeight(z0), 1.5f * z0));
    return kr * std::log(ze / z0);
}

// the multiplier on the reference wind (zref over z0ref) at height z over the local roughness z0
inline float FWProfileMultiplier(float z, float z0, float zref, float z0ref)
{
    const float zb = 100.0f;                 // blending height: above it the surface does not matter
    float den = std::max(1e-3f, FWTerrainWind(zref, z0ref));
    float local = FWTerrainWind(z, z0) / den;
    if (z <= zb) return local;
    float ref = FWTerrainWind(z, z0ref) / den;
    float w = std::max(0.0f, std::min(1.0f, std::log(z / zb) / std::log(2.0f)));
    return (1.0f - w) * local + w * ref;
}

// the aerodynamic roughness length (m) from Manning's n, when the land use is not known: through the Manning values of
// the land use classes (water 0.01, built 0.02, grass 0.03, crops 0.05, wetland/moss 0.07-0.09, shrubs 0.1, forest 0.12)
// to the roughness of those surfaces (log-linear in between)
inline float FWRoughnessFromManning(float n)
{
    if (!std::isfinite(n) || n <= 0.0f) return 0.05f;
    static const float nn[] = {0.010f, 0.020f, 0.030f, 0.050f, 0.070f, 0.100f, 0.120f, 0.200f};
    static const float zz[] = {0.003f, 0.010f, 0.030f, 0.070f, 0.100f, 0.250f, 1.000f, 2.000f};
    const int k = 8;
    if (n <= nn[0]) return zz[0];
    if (n >= nn[k - 1]) return zz[k - 1];
    for (int i = 0; i + 1 < k; i++) {
        if (n <= nn[i + 1]) {
            float t = (n - nn[i]) / (nn[i + 1] - nn[i]);
            return std::exp(std::log(zz[i]) * (1.0f - t) + std::log(zz[i + 1]) * t);
        }
    }
    return 0.05f;
}

// the aerodynamic roughness length (m) of an ESA WorldCover class (EN 1991-1-4 terrain categories, for strong winds).
// Built-up land: the ground between the buildings when the buildings are in the model (their roughness comes from
// their heights and density), else the roughness of a town
inline float FWRoughnessFromLandUse(int cls, bool buildings_known)
{
    switch (cls) {
        case 10: return 1.0f;      // trees
        case 20: return 0.2f;      // shrubs
        case 30: return 0.03f;     // grass
        case 40: return 0.07f;     // crops
        case 50: return buildings_known ? 0.1f : 0.6f;   // built-up
        case 60: return 0.01f;     // bare, sparse vegetation
        case 70: return 0.003f;    // snow and ice
        case 80: return 0.003f;    // water (sea in a storm, EN category 0)
        case 90: return 0.05f;     // herbaceous wetland
        case 95: return 0.8f;      // mangroves
        case 100: return 0.02f;    // moss and lichen
        default: return 0.05f;
    }
}

//FastWind function,
//does a mass balancing, physics corrected
//rapid diagnostic wind model
//data needed, extreme wind speeds ERA5 /ERA5-LAND + some statistical/AI refinement based on station wind data
//then local modelling based on approach below
//the gust output is the total velocity including gustiness, not the added gust velocity
//so it can be directly used
//returns 1 for success
//and negative for error
#include "fwturbine.h"

inline int FastWind(
        //raw high resolution elevation data in meter
        //must not be 0
        //must be somewhat smooth(continuous) (though we can handle a lot)
        //all other maps must in principle be in this same rows/cols/dx/dy/ulx/uly/brx/bry
    GeoMapf * in_DEM,
        //building height in meters
        //we need to seperate as the topography-following coordinates
        //need a contiuous surface
    GeoMapf * in_BH,
        //frictional length for the terrain, for energy loss
        //must not be 0
    const GeoMapf * in_N,
        //the layer heights, would suggest something like
        //layers_z = {2,4,8,20,100,500}
    const std::vector<float> &layers_z,
        //the layer lateral pixel scales, would suggest something like
        //layers_z = {1,1,3,9,27,81}
        //but it needs to be in cascades of scale 1 or 3, and first one has to be 1
        //((layers_pxlatscale[i]/layers_pxlatscale[i-1]) == 3 || ((layers_pxlatscale[i]/layers_pxlatscale[i-1]) == 1
        //though the function checks this for you
    const std::vector<int> &layers_pxlatscale,
        //the reference velocity without topographical effects
        //forced at boundary conditions
    const GeoMapf* VEL_HIGH_X,
    const GeoMapf* VEL_HIGH_Y,
        //output, velocity maps, are going to be in coarsers
        //resolution, lower layer at high resolution first,
        //then coarser lower resolution layers
        //same numnber of maps as count of layers_z provided to function
        //these maps are allocated within this function, ownership returned to caller
        //these references to vectors of maps should be empty at the start, though we
        //will call clear before adding the actual output
    std::vector<std::shared_ptr<GeoMapf>> &out_velx,
        //for y component
    std::vector<std::shared_ptr<GeoMapf>> &out_vely,
        //for z component
    std::vector<std::shared_ptr<GeoMapf>> &out_velz,
        //output pressure layers,
        std::vector<std::shared_ptr<GeoMapf>> &out_P,
        //output gust speed layers
         std::vector<std::shared_ptr<GeoMapf>> &out_gust,

         bool output_test,

        //iterations for the shadow sweeping
        int n_iters_sweepshadow = 6,
        //reference height for the input wind field
         float ref_wind_height = 2.0,
        //iterations for the potential flow
        int n_iters_flow = 250,
        //iterations for the turbulence propagation
        int n_iters_turb = 3,
        //Velocity shadowing coefficient
        float velocity_deficit_coefficient = 0.5,
        //critical shadowing angle
        float velocity_deficit_angle_strength = 0.5,
        //Wake expension rate
        float wake_diffusion_rate = 0.25,
        //vertical weight ratio multiplier
        float alpha_sq = 25.0f,
        // Reference roughness length for the input wind field (VEL_HIGH_X/Y)
        float ref_roughness_length = 0.25,
        // Von Karman constant for turbulence calculations
        float von_karman_constant = 0.41f,
        // MOMENTUM: iterations of the optional post-Poisson simplified momentum relaxation (0 = skip, default)
        int n_iters_momentum = 0,
        // ROTOR: strength of Roeckle/QUIC-URB-type building cavity + wake zones in the first guess (0 = off, 1 = nominal)
        float rotor_strength = 0.5f,
        // URBAN: multiplier on the Macdonald displacement-height effect (0 = off, 1 = nominal)
        float urban_displacement = 1.0f,
        // URBAN: multiplier on the exponential canopy attenuation below mean roof height (0 = off, 1 = nominal)
        float urban_canopy = 1.0f,
        // URBAN: radius [m] of the neighbourhood used for building morphology (plan density, mean height)
        float urban_radius = 100.0f,
        // WINDMILLS: optional list of wind turbines (actuator disks), nullptr or empty = none
        const std::vector<FWTurbine> * turbines = nullptr,
        // MULTIGRID (cascadic / nested iteration): total number of grid levels including this one; each extra level is
        // 2x coarser laterally and solved first to provide the initial potential (0 or 1 = off, 3 recommended)
        int mg_levels = 0,
        // MULTIGRID: max SOR iterations on this level when started from a coarse solution (0 = max(40, n_iters_flow / 4))
        int mg_fine_iters = 0,
        // MULTIGRID internal: initial potential per layer (from a coarser level), and output of the final potential
        const std::vector<std::shared_ptr<GeoMapf>> * psi_init = nullptr,
        std::vector<std::shared_ptr<GeoMapf>> * psi_out = nullptr,
        // ROUGHNESS: the roughness length (m) of every cell (nullptr: from Manning's n, FWRoughnessFromManning)
        const GeoMapf * in_Z0 = nullptr,
        // BOUNDARY: the roughness (m) the reference wind was measured over (<= 0: 0.05, open land)
        float bc_ref_roughness = 0.05f,
        // BOUNDARY: 1 the terrain factor of EN 1991-1-4 for the roughness (FWProfileMultiplier), 0 the earlier profile
        // (Manning x 25, the reference roughness above 2.5 z0)
        int bc_profile_mode = 1,
        // URBAN: buildings that are not obstacles at this resolution (fwbuildings.h): the plan area fraction of buildings
        // in every cell and their height (both nullptr: the morphology from the obstacles in in_BH, as before)
        const GeoMapf * in_URB_LP = nullptr,
        const GeoMapf * in_URB_H = nullptr,
        // POROSITY: the part of a building cell that lets the wind through (0 solid .. 1 open), for buildings whose
        // gaps the grid does not resolve (fwbuildings.h, FWBuildingPorosity); nullptr: all solid
        const GeoMapf * in_POR = nullptr,
        // URBAN WAKES (see there): the blockage of buildings that are in the roughness already (1: full), and the
        // lowest shade in the canopy there (0: none)
        float urban_wake = 0.5f,
        float urban_wake_floor = 0.5f,
        // OUTER WAKE (the internal boundary layer): how much of the deficit of the wind above goes down to a layer
        // (0: none, each layer on its own as before, 1: all)
        float ibl_outer_coupling = 1.0f
    ) {
    //Mass consistent Diagnostic Wind Model


    n_iters_flow = 500;

    // ------------------------------------------------------------------------------------------------
    // MULTIGRID (cascadic multigrid / nested iteration). SOR removes short-wavelength errors quickly but
    // needs O(N) sweeps for the long-wavelength part of the potential. We first solve the SAME problem on
    // 2x coarser inputs (recursively, mg_levels deep) and start this level's SOR from the bilinearly
    // interpolated coarse potential, so this level only removes the remaining short-wavelength error.
    // The coarse level runs the full model (shading, profiles, rotors, turbines) without momentum passes.
    // ------------------------------------------------------------------------------------------------
    std::vector<std::shared_ptr<GeoMapf>> mg_psi_coarse;
    const std::vector<std::shared_ptr<GeoMapf>> * psi_start = psi_init;
    if (mg_levels > 1 && psi_init == nullptr) {
        int max_scale = 1;
        for (int sc : layers_pxlatscale) max_scale = std::max(max_scale, sc);
        int nr_c = in_DEM->nrRows() / 2, nc_c = in_DEM->nrCols() / 2;
        if (nr_c / max_scale >= 4 && nc_c / max_scale >= 4) {
            std::unique_ptr<GeoMapf> dem_c(in_DEM->GetCopy0Cascade(2));
            std::unique_ptr<GeoMapf> bh_c(in_BH->GetCopy0Cascade(2));
            std::unique_ptr<GeoMapf> n_c(in_N->GetCopy0Cascade(2));
            CreateMapCascadeAvg(in_DEM, dem_c.get(), 2);
            CreateMapCascadeAvg(in_BH, bh_c.get(), 2);
            CreateMapCascadeAvg(const_cast<GeoMapf*>(in_N), n_c.get(), 2);
            //(the roughness and the urban morphology of the coarse level)
            std::unique_ptr<GeoMapf> z0_c, lp_c, uh_c;
            if (in_Z0) { z0_c.reset(in_Z0->GetCopy0Cascade(2)); CreateMapCascadeAvg(const_cast<GeoMapf*>(in_Z0), z0_c.get(), 2); }
            std::unique_ptr<GeoMapf> por_c;
            if (in_POR) { por_c.reset(in_POR->GetCopy0Cascade(2)); CreateMapCascadeAvg(const_cast<GeoMapf*>(in_POR), por_c.get(), 2); }
            if (in_URB_LP && in_URB_H) {
                lp_c.reset(in_URB_LP->GetCopy0Cascade(2)); CreateMapCascadeAvg(const_cast<GeoMapf*>(in_URB_LP), lp_c.get(), 2);
                uh_c.reset(in_URB_H->GetCopy0Cascade(2)); CreateMapCascadeAvg(const_cast<GeoMapf*>(in_URB_H), uh_c.get(), 2);
            }
            std::vector<std::shared_ptr<GeoMapf>> o_vx, o_vy, o_vz, o_p, o_g;
            std::cout << "Multigrid: solving coarse level (" << dem_c->nrRows() << " x " << dem_c->nrCols() << "), " << mg_levels - 1 << " level(s) incl. this one" << std::endl;
            int ret_c = FastWind(dem_c.get(), bh_c.get(), n_c.get(), layers_z, layers_pxlatscale, VEL_HIGH_X, VEL_HIGH_Y,
                                 o_vx, o_vy, o_vz, o_p, o_g, false,
                                 n_iters_sweepshadow, ref_wind_height, n_iters_flow, n_iters_turb,
                                 velocity_deficit_coefficient, velocity_deficit_angle_strength, wake_diffusion_rate, alpha_sq,
                                 ref_roughness_length, von_karman_constant,
                                 0, rotor_strength, urban_displacement, urban_canopy, urban_radius, turbines,
                                 mg_levels - 1, mg_fine_iters, nullptr, &mg_psi_coarse,
                                 z0_c.get(), bc_ref_roughness, bc_profile_mode, lp_c.get(), uh_c.get(), por_c.get(),
                                 urban_wake, urban_wake_floor, ibl_outer_coupling);
            if (ret_c >= 0 && mg_psi_coarse.size() == layers_z.size()) {
                psi_start = &mg_psi_coarse;
                std::cout << "Multigrid: fine level starts from the coarse potential" << std::endl;
            } else {
                std::cout << "Multigrid: coarse level failed, fine level starts from zero" << std::endl;
            }
        } else {
            std::cout << "Multigrid: grid too small for another level, skipping" << std::endl;
        }
    }

    //allocate variables

    std::vector<std::shared_ptr<GeoMapf>> MAXBH;//max building height underneath this cascade voxel
    std::vector<std::shared_ptr<GeoMapf>> BBF; //building block fraction
    // POROSITY: per layer; the open part of a building cell (1 where there is no porosity map)
    std::vector<std::shared_ptr<GeoMapf>> POR;
    auto por_open = [&POR](int li, int r, int c) -> float {
        if (li < 0 || li >= static_cast<int>(POR.size())) return 1.0f;
        const GeoMapf* p = POR[li].get();
        if (r < 0 || c < 0 || r >= p->nrRows() || c >= p->nrCols()) return 1.0f;
        float v = p->data[r][c];
        return (std::isfinite(v) && !pcr::isMV(v)) ? 1.0f - std::max(0.0f, std::min(0.95f, v)) : 1.0f;
    };

    std::vector<std::shared_ptr<GeoMapf>> WAKE_DIST;
    std::vector<std::shared_ptr<GeoMapf>> WAKE_H; // ROTOR: height of the building that casts the wake
    std::vector<std::shared_ptr<GeoMapf>> WAKE_DIST_MAX;
    std::vector<std::shared_ptr<GeoMapf>> WAKE_LAT_DIST;
    std::vector<std::shared_ptr<GeoMapf>> WAKE_LAT_DIST_MAX;

    std::vector<std::shared_ptr<GeoMapf>> PROF;
    std::vector<std::shared_ptr<GeoMapf>> SHADE;
    std::vector<std::shared_ptr<GeoMapf>> TKE;
    std::vector<std::shared_ptr<GeoMapf>> RL;
    std::vector<std::shared_ptr<GeoMapf>> N;
    std::vector<std::shared_ptr<GeoMapf>> DEM;
    std::vector<std::shared_ptr<GeoMapf>> PSI;
    std::vector<std::shared_ptr<GeoMapf>> SINTF;
    std::vector<std::shared_ptr<GeoMapf>> COSTF;
    std::vector<std::shared_ptr<GeoMapf>> ux;
    std::vector<std::shared_ptr<GeoMapf>> uy;
    std::vector<std::shared_ptr<GeoMapf>> uz;
    std::vector<std::shared_ptr<GeoMapf>> ux_initial;
    std::vector<std::shared_ptr<GeoMapf>> uy_initial;
    std::vector<std::shared_ptr<GeoMapf>> uz_initial;

    if (layers_z.empty() || layers_pxlatscale.empty()) {
        return -1;
    }

    //define grid sizes
    std::vector<float> layers_dz = {};
    std::vector<float> layers_dx = {};
    std::vector<int> layers_scaledown = {};
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        if (i > 0) {
            if (layers_z[i]-layers_z[i-1] < 1e-6) {
                return -1;
            }

            layers_dz.push_back(layers_z[i]-layers_z[i-1]);
        }else {
            layers_dz.push_back(layers_z[i]-0);
        }
    }



    //then setup 3d grid stack for variables
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {

        if (layers_pxlatscale[i] < 1) {
            return -1;
        }
        int cscale = 1;
        GeoMapf* ref = in_DEM;
        GeoMapf* refn = const_cast<GeoMapf*>(in_N);
        if (i == 0) {
            cscale = 1;
            ref = in_DEM;
            refn = const_cast<GeoMapf*>(in_N);
        }else
        {
            ref = DEM[i-1].get();
            refn = N[i-1].get();
            if (layers_pxlatscale[i] > layers_pxlatscale[i-1]) {
                cscale = layers_pxlatscale[i]/layers_pxlatscale[i-1];
            }else if(layers_pxlatscale[i] == layers_pxlatscale[i-1]) {
                cscale = 1;
            }else {
                return -1;
            }
        }

        std::cout << "cscale :  " << cscale << std::endl;
        layers_scaledown.push_back(cscale);

        GeoMapf* map_casc = ref->GetCopy0Cascade(cscale);
        GeoMapf* map_cascn = map_casc->GetCopy0();
        CreateMapCascadeAvg(ref,map_casc,cscale);
        CreateMapCascadeAvg(refn,map_cascn,cscale);
        DEM.push_back(std::shared_ptr<GeoMapf>(map_casc));
        RL.push_back(map_casc->GetCopySP0());
        PSI.push_back(map_casc->GetCopySP0());
        N.push_back(std::shared_ptr<GeoMapf>(map_cascn));
        //(the porosity of the buildings on the grid of this layer)
        if (in_POR != nullptr && in_POR->nrRows() == in_DEM->nrRows() && in_POR->nrCols() == in_DEM->nrCols()) {
            GeoMapf* srcp = (i == 0) ? const_cast<GeoMapf*>(in_POR) : POR[i - 1].get();
            GeoMapf* pc = srcp->GetCopy0Cascade(cscale);
            CreateMapCascadeAvg(srcp, pc, cscale);
            POR.push_back(std::shared_ptr<GeoMapf>(pc));
        }
        ux.push_back(map_casc->GetCopySP0());
        uy.push_back(map_casc->GetCopySP0());
        uz.push_back(map_casc->GetCopySP0());
        ux_initial.push_back(map_casc->GetCopySP0());
        uy_initial.push_back(map_casc->GetCopySP0());
        uz_initial.push_back(map_casc->GetCopySP0());
        SINTF.push_back(map_casc->GetCopySP0());
        COSTF.push_back(map_casc->GetCopySP0());
        SHADE.push_back(map_casc->GetCopySP1());
        TKE.push_back(map_casc->GetCopySP0());

        PROF.push_back(map_casc->GetCopySP1());

        WAKE_DIST.push_back(map_casc->GetCopySP0());
        WAKE_H.push_back(map_casc->GetCopySP0());
        WAKE_DIST_MAX.push_back(map_casc->GetCopySP0());
        WAKE_LAT_DIST.push_back(map_casc->GetCopySP0());
        WAKE_LAT_DIST_MAX.push_back(map_casc->GetCopySP0());

        //track max building height per level
        //and fractional blocking per level
        BBF.push_back(map_casc->GetCopySP0());
        MAXBH.push_back(map_casc->GetCopySP0());

        if (i == 0)
        {
            for (int r= 0; r < BBF[i]->nrRows(); r++) {
                for (int c = 0; c < BBF[i]->nrCols(); c++) {
                    if (pcr::isMV(in_BH->data[r][c])) {
                        BBF[i]->data[r][c] = 0.0f;
                        MAXBH[i]->data[r][c] = 0.0f;
                    }else {
                        BBF[i]->data[r][c] = std::min(1.0f,in_BH->data[r][c]/layers_dz[i]) * por_open(i, r, c);
                        MAXBH[i]->data[r][c] = in_BH->data[r][c];
                    }

                }
            }
        }else {
            for (int r = 0; r < BBF[i]->nrRows(); r++) {
                for (int c = 0; c < BBF[i]->nrCols(); c++) {
                    float max_bh = 0.0f;
                    float frac_cover = 0.0f;
                    //do we need to heck 3x3 subgrid
                    if (layers_scaledown[i] == 3) {
                        for ( int dr = 0; dr < 3; dr++) {
                            for ( int dc = 0; dc < 3; dc++) {
                                int r2 = r*3+dr;
                                int c2 = c*3+dc;
                                if (r2 < MAXBH[i-1]->nrRows() && c2 < MAXBH[i-1]->nrCols()) {
                                    max_bh = std::max(max_bh,MAXBH[i-1]->data[r2][c2]) ;
                                    frac_cover += (1.0f/9.0f) * std::min(1.0f,std::max(0.0f,(MAXBH[i-1]->data[r2][c2] - layers_z[i-1]))/layers_dz[i]) * por_open(i - 1, r2, c2);
                                }
                            }
                        }

                        MAXBH[i]->data[r][c] = max_bh;
                        BBF[i]->data[r][c] = frac_cover;

                    }else {
                        //otherwise just continue with a 1x1 voxel underneath
                        if (r < MAXBH[i-1]->nrRows() && c < MAXBH[i-1]->nrCols()){
                            MAXBH[i]->data[r][c] = MAXBH[i-1]->data[r][c];
                            //get fractional presence for remaining building height withing this voxel
                            BBF[i]->data[r][c] = std::min(1.0f,std::max(0.0f,(MAXBH[i]->data[r][c] - layers_z[i-1]))/layers_dz[i]) * por_open(i, r, c);
                        }
                    }
                }
            }
        }
    }

    // ROUGHNESS: the roughness map on the grid of every layer (averaged as ln z0, as the wind follows it)
    std::vector<std::shared_ptr<GeoMapf>> Z0L;
    if (in_Z0 != nullptr && bc_profile_mode != 0 && in_Z0->nrRows() == in_DEM->nrRows() && in_Z0->nrCols() == in_DEM->nrCols()) {
        std::shared_ptr<GeoMapf> ln0(in_Z0->GetCopy());
        for (int r = 0; r < ln0->nrRows(); r++) for (int c = 0; c < ln0->nrCols(); c++) {
            float z = ln0->data[r][c];
            ln0->data[r][c] = std::log(std::max(1e-4f, (std::isfinite(z) && z > 0.0f) ? z : 0.05f));
        }
        std::vector<std::shared_ptr<GeoMapf>> LNZ;
        for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
            if (i == 0 || layers_scaledown[i] == 1) {
                LNZ.push_back(std::shared_ptr<GeoMapf>((i == 0 ? ln0.get() : LNZ[i - 1].get())->GetCopy()));
            } else {
                GeoMapf* src = LNZ[i - 1].get();
                GeoMapf* dst = src->GetCopy0Cascade(layers_scaledown[i]);
                CreateMapCascadeAvg(src, dst, layers_scaledown[i]);
                LNZ.push_back(std::shared_ptr<GeoMapf>(dst));
            }
            std::shared_ptr<GeoMapf> z0i(LNZ[i]->GetCopy());
            for (int r = 0; r < z0i->nrRows(); r++) for (int c = 0; c < z0i->nrCols(); c++) z0i->data[r][c] = std::exp(z0i->data[r][c]);
            //(the same grid as the other maps of the layer)
            if (z0i->nrRows() != DEM[i]->nrRows() || z0i->nrCols() != DEM[i]->nrCols()) { Z0L.clear(); break; }
            Z0L.push_back(z0i);
        }
    }

    //set lateral grid spacing for each layer
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        layers_dx.push_back(DEM[i]->cellSizeX());
        std::cout << "layer " << i << "  dx : " <<  layers_dx[i] <<  "  dz : " <<  layers_dz[i] << std::endl;
    }

    //shielding analysis
    //sweep through in direction of wind input
    //and track for each layer shadowing effect in this direction

    //this helper function requires that there is onyl 1 distance for either i, r or c, with i2, r2 and c2
    //we assume here that the user ignores the scales between layers. So just uses r, c for r2 and c2,
    //even if the next layer is 3 times finer or courser in scale
    std::function<float(std::vector<std::shared_ptr<GeoMapf>>&, int, int, int, int, int, int)> getvoxelmasked;
    getvoxelmasked = [&](std::vector<std::shared_ptr<GeoMapf>> & VOX, int i, int r, int c, int i2, int r2, int c2) -> float {
        //try to get the voxel value from the struct
        //we might need to do 3x3 pixel average from layer below
        //or look at larger gridcells above
        if (i2 < 0 || i2 >= static_cast<int>(VOX.size()) ||( (i2 == i) && (r2 < 0 || r2 >= VOX[i2]->nrRows() || c2 < 0 || c2 >= VOX[i2]->nrCols()))) {
            return VOX[i]->data[r][c];
        }
        if (i2 == i-1) {

            if (layers_scaledown[i] == 3) {
                float av = 0.0f;
                float w = 0.0f;
                for (int dr = 0; dr < 3; dr++) {
                    for (int dc = 0; dc < 3; dc++) {
                        if (r2*3+dr < VOX[i2]->nrRows() && c2*3+dc < VOX[i2]->nrCols()) {
                            if (!pcr::isMV(VOX[i2]->data[r2*3+dr ][c2*3+dc])) {
                                av += (1.0f/9.0f)* VOX[i2]->data[r2*3+dr ][c2*3+dc];
                                w+= 1.0f/9.0f;
                            }
                        }
                    }
                }
                if ( w < 1e-6f) {
                    return VOX[i]->data[r][c];
                }

                return av/std::max(w,1e-6f);
            }else {
                return VOX[i2]->data[r2][c2];
            }
        }else if (i2 == i+1)
        {
            if (layers_scaledown[i2] == 3) {
                // 1. Map fine cell center to continuous coarse coordinates
                float r_c_exact = (r2 + 0.5f) / 3.0f - 0.5f;
                float c_c_exact = (c2 + 0.5f) / 3.0f - 0.5f;

                // 2. Base top-left cell for the central 2x2 of the 4x4 stencil
                int r0 = (int)std::floor(r_c_exact);
                int c0 = (int)std::floor(c_c_exact);

                // 3. Fractional weights [0.0, 1.0)
                float wr = r_c_exact - (float)r0;
                float wc = c_c_exact - (float)c0;

                // 4. Helper to fetch coarse values safely (clamped to boundaries)
                auto get_c = [&](int row, int col) {
                    int cr = std::max(0, std::min(VOX[i2]->nrRows() - 1, row));
                    int cc = std::max(0, std::min(VOX[i2]->nrCols() - 1, col));
                    return VOX[i2]->data[cr][cc];
                };

                // 5. 1D Catmull-Rom cubic interpolation helper
                auto cubic_interp = [](float p0, float p1, float p2, float p3, float t) {
                    return p1 + 0.5f * t * (p2 - p0 + t * (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3 + t * (3.0f * (p1 - p2) + p3 - p0)));
                };

                // 6. Evaluate the 4x4 grid: interpolate horizontally across the 4 rows
                float col_vals[4];
                for (int dr = -1; dr <= 2; ++dr) {
                    float p0 = get_c(r0 + dr, c0 - 1);
                    float p1 = get_c(r0 + dr, c0);
                    float p2 = get_c(r0 + dr, c0 + 1);
                    float p3 = get_c(r0 + dr, c0 + 2);
                    col_vals[dr + 1] = cubic_interp(p0, p1, p2, p3, wc);
                }

                // 7. Interpolate vertically across the 4 results
                float val = cubic_interp(col_vals[0], col_vals[1], col_vals[2], col_vals[3], wr);

                return val;

            } else {
                // Fallback for non-scaled cascades
                if (r2 < 0 || r2 >= VOX[i2]->nrRows() || c2 < 0 || c2 >= VOX[i2]->nrCols()) {
                    return VOX[i]->data[r][c];
                }
                return VOX[i2]->data[r2][c2];
            }
        }else if (i == i2){
            return VOX[i2]->data[r2][c2];
        }

        return VOX[i]->data[r][c];
    };

    //this helper function requires that there is onyl 1 distance for either i, r or c, with i2, r2 and c2
    //we assume here that the user ignores the scales between layers. So just uses r, c for r2 and c2,
    //even if the next layer is 3 times finer or courser in scale
    std::function<float(std::vector<std::shared_ptr<GeoMapf>>&, int, int, int, int, int, int)> getvoxelmaskedzerob;
    getvoxelmaskedzerob = [&](std::vector<std::shared_ptr<GeoMapf>> & VOX, int i, int r, int c, int i2, int r2, int c2) -> float {
        //try to get the voxel value from the struct
        //we might need to do 3x3 pixel average from layer below
        //or look at larger gridcells above
        if (i2 < 0) {
            return 0.0f;
        }

        if (i2 >= static_cast<int>(VOX.size())) {
            return getvoxelmaskedzerob(VOX, i, r, c, i - 1, r, c);
        }

        // Only check lateral out-of-bounds using direct r2, c2 if we are on the same layer
        if (i2 == i && (r2 < 0 || r2 >= VOX[i2]->nrRows() || c2 < 0 || c2 >= VOX[i2]->nrCols())) {
            return VOX[i]->data[r][c];
        }
        if (i2 == i-1) {

            if (layers_scaledown[i] == 3) {
                float av = 0.0f;
                float w = 0.0f;
                for (int dr = 0; dr < 3; dr++) {
                    for (int dc = 0; dc < 3; dc++) {
                        if (r*3+dr < VOX[i2]->nrRows() && c*3+dc < VOX[i2]->nrCols())
                            {
                            if (!pcr::isMV(VOX[i2]->data[r*3+dr ][c*3+dc])) {
                                av += (1.0f/9.0f)* VOX[i2]->data[r*3+dr ][c*3+dc];
                                w+= 1.0f/9.0f;
                            }
                        }
                    }
                }
                if ( w < 1e-6f) {
                    return VOX[i]->data[r][c];
                }
                return av/std::max(w,1e-6f);
            }else {
                return VOX[i2]->data[r2][c2];
            }
        }else if (i2 == i+1)
        {
            if (layers_scaledown[i2] == 3) {
                int r_coarse = r/3;
                int c_coarse = c/3;
                if (r_coarse < 0 || r_coarse > VOX[i2]->nrRows()-1 || c_coarse < 0 || c_coarse > VOX[i2]->nrCols()-1) {
                    return VOX[i]->data[r][c];
                }
                return VOX[i2]->data[r_coarse][c_coarse];
            }else {

                return VOX[i2]->data[r2][c2];
            }
        }else if (i == i2){
            return VOX[i2]->data[r2][c2];
        }

        return VOX[i]->data[r][c];
    };

    auto fw_slopex =[&](int i, int r, int c) {

        r = std::max(0,std::min(r,DEM[i]->nrRows()-1));
        c = std::max(0,std::min(c,DEM[i]->nrCols()-1));
        float z = DEM[i]->data[r][c];
        float z1 = z; float z2 = z;
        if (c > 0){ z1 = DEM[i]->data[r][c-1];};
        if (c < DEM[i]->nrCols()-1){ z2 = DEM[i]->data[r][c+1];};
        return std::min(FW_MAX_SLOPE,std::max(-FW_MAX_SLOPE,(z2-z1)/(2.0f*layers_dx[i])));
    };

    auto fw_slopey = [&](int i, int r, int c) {

        r = std::max(0,std::min(r,DEM[i]->nrRows()-1));
        c = std::max(0,std::min(c,DEM[i]->nrCols()-1));
        float z = DEM[i]->data[r][c];
        float z1 = z; float z2 = z;
        if (r > 0){ z1 = DEM[i]->data[r-1][c];};
        if (r < DEM[i]->nrRows()-1){ z2 = DEM[i]->data[r+1][c];};
        return std::min(FW_MAX_SLOPE,std::max(-FW_MAX_SLOPE,(z2-z1)/(2.0f*layers_dx[i])));
    };

    //pre-compute sin and cos of terrain angle
    for (int i = static_cast<int>(layers_z.size()) - 1; i > -1; i--) {
        float dx = layers_dx[i];
        GeoMapf* map = DEM[i].get(); //our reference domain for this layer
        for (int r = 0; r < map->nrRows(); r++) {
            for (int c = 0; c < map->nrCols(); c++) {

                float dz_x = fw_slopex(i,r,c) * dx;
                float dz_y = fw_slopey(i,r,c) * dx;
                float total_dz = std::fabs(dz_x) + std::fabs(dz_y);
                float dist = M_SQRT2*dx;

                float inflow_lat = std::fabs(fast_cos_atanf(total_dz,dist));
                float inflow_z = std::fabs(fast_sin_atanf(total_dz,dist));

                float inflow_t = std::max(1e-6f, inflow_z + inflow_lat);
                inflow_lat /= inflow_t;
                inflow_z /= inflow_t;

                COSTF[i]->data[r][c] = inflow_lat;
                SINTF[i]->data[r][c] = inflow_z;

            }
        }
        if (output_test) writeRaster(*SINTF[i], "inflowz_" +to_string<int>(i) + ".tif");
    }

    std::shared_ptr<GeoMapf> seperation = DEM[0]->GetCopySP0();
    std::shared_ptr<GeoMapf> sx = DEM[0]->GetCopySP0();
    std::shared_ptr<GeoMapf> sy = DEM[0]->GetCopySP0();
    std::shared_ptr<GeoMapf> sdir = DEM[0]->GetCopySP0();

    std::cout << "do shadow sweep " << n_iters_sweepshadow << std::endl;
    // 2. Shadow sweep
    // We use terrain and buildings to look at obstacles blocking wind flow,
    // Using intiial estimated of direction through the boundary conditions
    // ------------------------------------------------------------------------------------------------
    // WINDMILLS: each turbine is an actuator disk facing the local reference wind. Its momentum deficit
    // enters as a partial shading source on the rotor-disk cells (all layers the rotor overlaps):
    //   axial induction a = (1 - sqrt(1 - Ct)) / 2, far-wake deficit 2a  ->  S_disk = 1 - 2a * f_vert * f_lat
    // f_vert = (pi/4) * overlap of [hub-R, hub+R] with the layer band / layer thickness (round disk),
    // f_lat  = covered fraction of the cell width across the wind. The existing shadow sweep then carries the
    // deficit downstream and recovers it by turbulent mixing (WAKE-MIX), and the mass-consistent solve lets
    // the flow go around and over the rotor (blockage / speed-up at the tips).
    // ------------------------------------------------------------------------------------------------
    if (turbines != nullptr && !turbines->empty()) {
        int n_applied = 0;
        for (const FWTurbine& t : *turbines) {
            float R = std::max(0.5f, t.rotor_radius);
            float ct = std::max(0.0f, std::min(0.95f, t.ct));
            float a_ind = 0.5f * (1.0f - std::sqrt(1.0f - ct));
            // local reference wind direction at the turbine (north-positive y)
            int r_v = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>((t.y - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
            int c_v = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>((t.x - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
            float wx = VEL_HIGH_X->data[r_v][c_v], wy = VEL_HIGH_Y->data[r_v][c_v];
            float wm = std::sqrt(wx * wx + wy * wy);
            if (!(wm > 1e-3f)) continue;
            float ex = wx / wm, ey = wy / wm;
            bool any = false;
            for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
                float z_top = layers_z[i], z_bot = layers_z[i] - layers_dz[i];
                float overlap = std::min(z_top, t.hub_height + R) - std::max(z_bot, t.hub_height - R);
                if (overlap <= 0.0f) continue;
                float f_v = std::min(1.0f, 0.785398f * overlap / std::max(1e-3f, layers_dz[i]));
                GeoMapf* m = SHADE[i].get();
                float csx = m->cellSizeX(), csy = m->cellSizeY(), dxl = std::fabs(csx);
                int rc = static_cast<int>((t.y - m->north()) / csy), cc = static_cast<int>((t.x - m->west()) / csx);
                int ext = static_cast<int>(R / dxl) + 2;
                bool hit_cell = false;
                for (int r = std::max(0, rc - ext); r <= std::min(m->nrRows() - 1, rc + ext); r++) {
                    for (int c = std::max(0, cc - ext); c <= std::min(m->nrCols() - 1, cc + ext); c++) {
                        double xc = m->west() + (c + 0.5) * csx, yc = m->north() + (r + 0.5) * csy;
                        double s_al = (xc - t.x) * ex + (yc - t.y) * ey;      // along wind
                        double n_cr = -(xc - t.x) * ey + (yc - t.y) * ex;     // across wind
                        bool own = (r == rc && c == cc);
                        if (std::fabs(s_al) > 0.5 * dxl && !own) continue;
                        float f_l = static_cast<float>((std::min(n_cr + 0.5 * dxl, (double)R) - std::max(n_cr - 0.5 * dxl, -(double)R)) / dxl);
                        f_l = std::max(0.0f, std::min(1.0f, f_l));
                        if (f_l <= 0.0f) continue;
                        float s_disk = 1.0f - 2.0f * a_ind * f_v * f_l;
                        SHADE[i]->data[r][c] = std::max(0.0f, std::min(SHADE[i]->data[r][c], s_disk));
                        hit_cell = true;
                    }
                }
                any = any || hit_cell;
            }
            if (any) n_applied++;
        }
        std::cout << "Windmills applied as actuator disks: " << n_applied << " of " << turbines->size() << std::endl;
    }

    // ------------------------------------------------------------------------------------------------
    // URBAN morphology (Macdonald et al. 1998): from the finest building map, compute per location
    //   lambda_p = plan area fraction of buildings within urban_radius, H_m = mean building height,
    //   d  = H_m * (1 + 4.43^-lambda_p * (lambda_p - 1))             (displacement height)
    //   z0 = H_m * (1 - d/H_m) * exp(-(0.5*1.2/kappa^2 * (1 - d/H_m) * lambda_f)^-0.5), lambda_f ~ lambda_p
    //   a  = 9.6 * lambda_f (canopy attenuation coefficient, Macdonald 2000), clamped to [0.5, 6]
    // Without buildings (lambda_p ~ 0 or H_m < 1 m) d = z0 = 0 and nothing changes downstream.
    // ------------------------------------------------------------------------------------------------
    std::shared_ptr<GeoMapf> URB_H, URB_D, URB_Z0, URB_A, URB_LP;
    // buildings the grid does not resolve (plan fractions per cell, coarse grids): they count by their roughness only
    // (urban_factor), the displacement height and canopy profile are for resolved towns
    const bool urb_unresolved = in_URB_LP != nullptr && in_URB_H != nullptr;
    {
        GeoMapf* m0 = MAXBH[0].get();
        const int nr0 = m0->nrRows(), nc0 = m0->nrCols();
        URB_H = MAXBH[0]->GetCopySP0(); URB_D = MAXBH[0]->GetCopySP0(); URB_Z0 = MAXBH[0]->GetCopySP0(); URB_A = MAXBH[0]->GetCopySP0(); URB_LP = MAXBH[0]->GetCopySP0();
        // summed-area tables of built flag and built height (double precision)
        std::vector<double> S_n((size_t)(nr0 + 1) * (nc0 + 1), 0.0), S_h((size_t)(nr0 + 1) * (nc0 + 1), 0.0);
        auto idx = [&](int r, int c) { return (size_t)r * (nc0 + 1) + c; };
        //(the buildings that are not obstacles at this resolution: their plan area fraction and height per cell, so the
        // morphology counts the part of a cell that is built, not every touched cell as built)
        const bool urb_maps = in_URB_LP != nullptr && in_URB_H != nullptr && in_URB_LP->nrRows() == nr0 && in_URB_LP->nrCols() == nc0 &&
                              in_URB_H->nrRows() == nr0 && in_URB_H->nrCols() == nc0;
        for (int r = 0; r < nr0; r++) {
            for (int c = 0; c < nc0; c++) {
                float h = m0->data[r][c];
                double f = 0.0, fh = 0.0;
                if (urb_maps) {
                    float lp = in_URB_LP->data[r][c], uh = in_URB_H->data[r][c];
                    if (std::isfinite(lp) && std::isfinite(uh) && uh > 2.0f && lp > 0.0f) { f = std::min(1.0f, lp); fh = f * uh; }
                } else {
                    bool built = std::isfinite(h) && h > 2.0f;
                    f = built ? 1.0 : 0.0;
                    fh = built ? (double)h : 0.0;
                }
                S_n[idx(r + 1, c + 1)] = S_n[idx(r, c + 1)] + S_n[idx(r + 1, c)] - S_n[idx(r, c)] + f;
                S_h[idx(r + 1, c + 1)] = S_h[idx(r, c + 1)] + S_h[idx(r + 1, c)] - S_h[idx(r, c)] + fh;
            }
        }
        //(with the plan fraction per cell (urb_maps) a coarse cell is its own neighbourhood: no spreading of a village)
        int rad_c = urb_maps ? std::max(0, static_cast<int>(urban_radius / std::max(1e-3f, layers_dx[0])))
                             : std::max(1, static_cast<int>(urban_radius / std::max(1e-3f, layers_dx[0])));
        const float kap2_u = 0.41f * 0.41f;
        ParallelOrSerialFor(0, nr0, [&](int r) {
            for (int c = 0; c < nc0; c++) {
                int r0 = std::max(0, r - rad_c), r1 = std::min(nr0, r + rad_c + 1);
                int c0 = std::max(0, c - rad_c), c1 = std::min(nc0, c + rad_c + 1);
                double n_all = (double)(r1 - r0) * (c1 - c0);
                double n_b = S_n[idx(r1, c1)] - S_n[idx(r0, c1)] - S_n[idx(r1, c0)] + S_n[idx(r0, c0)];
                double h_b = S_h[idx(r1, c1)] - S_h[idx(r0, c1)] - S_h[idx(r1, c0)] + S_h[idx(r0, c0)];
                float lp = (float)(n_b / std::max(1.0, n_all));
                float Hm = (n_b > 0.0) ? (float)(h_b / n_b) : 0.0f;
                float d = 0.0f, z0u = 0.0f, a = 0.0f;
                if (Hm >= 1.0f && lp >= 0.01f) {
                    float dH = 1.0f + std::pow(4.43f, -lp) * (lp - 1.0f);
                    dH = std::max(0.0f, std::min(0.95f, dH));
                    float inner = 0.5f * 1.2f / kap2_u * (1.0f - dH) * lp;
                    z0u = Hm * (1.0f - dH) * std::exp(-1.0f / std::sqrt(std::max(1e-6f, inner)));
                    d = Hm * dH;
                    a = std::max(0.5f, std::min(6.0f, 9.6f * lp));
                    //(buildings the grid does not resolve (urb_maps): sparse ones stand apart and the wind goes round each,
                    // no canopy layer forms: displacement and canopy profile fade in from lambda_p 0.03 to 0.15, below
                    // that the buildings count by their roughness only)
                    if (urb_maps) {
                        float t = std::max(0.0f, std::min(1.0f, (lp - 0.03f) / 0.12f));
                        float fade = t * t * (3.0f - 2.0f * t);
                        d *= fade;
                        a = std::min(6.0f, 9.6f * lp) * fade;
                    }
                }
                URB_H->data[r][c] = Hm; URB_LP->data[r][c] = lp; URB_D->data[r][c] = d; URB_Z0->data[r][c] = z0u; URB_A->data[r][c] = a;
            }
        });
    }
    // sample the layer-0 morphology at the centre of a cell of layer i
    auto urban_sample = [&](int i, int r, int c, float& H, float& d, float& z0u, float& a) {
        GeoMapf* mi = DEM[i].get(); GeoMapf* m0 = URB_H.get();
        float y = mi->north() + (r + 0.5f) * mi->cellSizeY();
        float x = mi->west() + (c + 0.5f) * mi->cellSizeX();
        int r0 = std::max(0, std::min(m0->nrRows() - 1, static_cast<int>((y - m0->north()) / m0->cellSizeY())));
        int c0 = std::max(0, std::min(m0->nrCols() - 1, static_cast<int>((x - m0->west()) / m0->cellSizeX())));
        H = URB_H->data[r0][c0]; d = URB_D->data[r0][c0]; z0u = URB_Z0->data[r0][c0]; a = URB_A->data[r0][c0];
    };
    // Multiplier on the profile factor at height z: displacement height (matched to the undisplaced log profile
    // at a blending height zb = max(2.5 H, 30 m), so winds aloft are preserved) and exponential canopy profile
    // below the mean roof height. Returns exactly 1 where there are no buildings.
    auto urban_factor = [&](int i, int r, int c, float z) -> float {
        float H, d, z0u, a; urban_sample(i, r, c, H, d, z0u, a);
        if (H < 1.0f || z0u <= 1e-4f || (urban_displacement <= 0.0f && urban_canopy <= 0.0f)) return 1.0f;
        float zb = std::max(2.5f * H, 30.0f);
        auto flog = [&](float zz) { return std::log(std::max(zz, 1.5f * z0u) / z0u); };
        auto Fd_at = [&](float zz) {
            if (zz >= zb) return 1.0f;
            float f = (flog(zz - d) / flog(zz)) * (flog(zb) / flog(zb - d));
            return 1.0f + urban_displacement * (f - 1.0f);
        };
        //(buildings the grid does not resolve count by their roughness only: no displacement and canopy profile on
        // a coarse grid, where a cell is mostly streets, yards and gardens)
        if (urb_unresolved) return 1.0f;
        const float lo = 0.05f;
        if (z >= H) return std::max(lo, Fd_at(z));
        float Fh = Fd_at(H);
        return std::max(lo, Fh * std::exp(urban_canopy * a * (z / H - 1.0f)));
    };


    // ------------------------------------------------------------------------------------------------
    // URBAN WAKES: where the buildings are part of the roughness of the model (the urban morphology above: plan area
    // fraction lambda_p within urban_radius), their drag on the flow is in the profile already (roughness length,
    // displacement height, canopy profile). Their shadows there should only give the pattern between the buildings,
    // not slow the flow a second time, compounding building after building over a whole town. So in such areas
    //   - a building blocks with urban_wake times its blockage (its wake is shallower), and
    //   - the shade does not drop below urban_wake_floor in the canopy, rising to 1 (no shade) at twice the mean
    //     building height (the roughness profile alone slows the wind there; higher up nothing is clipped, so the
    //     shade of hills stays).
    // Both fade in from lambda_p 0.05 to 0.15: single buildings and sparse ones keep their full (validated) wakes.
    // And both fade in with the cell size, from 2 m to 5 m: at 2 m or finer every building blocks fully (the gaps
    // between buildings are resolved, as the model was validated).
    // ------------------------------------------------------------------------------------------------
    std::vector<std::shared_ptr<GeoMapf>> UWK, UWF; // per layer: the blocking factor and the floor of the shade
    const float uw_res = [&]() { float t = std::max(0.0f, std::min(1.0f, (layers_dx[0] - 2.0f) / 3.0f)); return t * t * (3.0f - 2.0f * t); }();
    if (uw_res > 0.0f && (urban_wake < 0.999f || urban_wake_floor > 0.001f)) {
        for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
            GeoMapf* mi = DEM[i].get(); GeoMapf* m0 = URB_H.get();
            std::shared_ptr<GeoMapf> k = mi->GetCopySP1(), f = mi->GetCopySP0();
            bool any = false;
            for (int r = 0; r < mi->nrRows(); r++) {
                for (int c = 0; c < mi->nrCols(); c++) {
                    float y = mi->north() + (r + 0.5f) * mi->cellSizeY();
                    float x = mi->west() + (c + 0.5f) * mi->cellSizeX();
                    int r0 = std::max(0, std::min(m0->nrRows() - 1, static_cast<int>((y - m0->north()) / m0->cellSizeY())));
                    int c0 = std::max(0, std::min(m0->nrCols() - 1, static_cast<int>((x - m0->west()) / m0->cellSizeX())));
                    float lp = URB_LP->data[r0][c0], H = URB_H->data[r0][c0];
                    if (!(lp > 0.05f) || !(H >= 1.0f)) continue;
                    float t = std::min(1.0f, (lp - 0.05f) / 0.10f);
                    float fade = uw_res * t * t * (3.0f - 2.0f * t);
                    float z = layers_z[i];
                    float fl = z <= H ? urban_wake_floor : urban_wake_floor + (1.0f - urban_wake_floor) * std::min(1.0f, (z - H) / H);
                    k->data[r][c] = 1.0f - fade * (1.0f - urban_wake);
                    //(above twice the building height no floor: the shade of the terrain stays as it was there)
                    f->data[r][c] = z > 2.0f * H ? 0.0f : fade * fl;
                    any = true;
                }
            }
            if (!any) { UWK.clear(); UWF.clear(); break; }
            UWK.push_back(k); UWF.push_back(f);
        }
        if (UWK.size() != layers_z.size()) { UWK.clear(); UWF.clear(); }
    }

    for (int iterz = 0; iterz < n_iters_sweepshadow; iterz++) {

        for (int i = static_cast<int>(layers_z.size()) - 1; i > -1; i--) {
        //for each direaction (combine 2 adjecent directions as well in the sweep to optimize for diagonal movement at the same time)

            for (int iter = 0; iter < 1; iter++) {
                auto do_shadow_progress = [&](int r, int c, float vx, float vy, float dx) {
                    // 1. Calculate the local reference velocity magnitude
                    float U_ref = std::max(1e-3f, std::sqrt(vx * vx + vy * vy));

                    // 2. Fetch slopes and upstream shadows
                    float slope_x = fw_slopex(i, r, c);
                    float slope_y = fw_slopey(i, r, c);
                    float dz_x = slope_x * dx;
                    float dz_y = slope_y * dx;

                    float shadowfax_upstream_x = vx > 0.0f? getvoxelmasked(SHADE,i,r,c,i,r,c-1) : getvoxelmasked(SHADE,i,r,c,i,r,c+1);
                    float shadowfax_upstream_y = vy > 0.0f? getvoxelmasked(SHADE,i,r,c,i,r-1,c) : getvoxelmasked(SHADE,i,r,c,i,r+1,c);
                    float shadowfax_upstream_z_x = dz_x * vx < 0.0f? getvoxelmaskedzerob(SHADE,i,r,c,i-1,r,c) : getvoxelmasked(SHADE,i,r,c,i+1,r,c);
                    float shadowfax_upstream_z_y = dz_y * vy < 0.0f? getvoxelmaskedzerob(SHADE,i,r,c,i-1,r,c) : getvoxelmasked(SHADE,i,r,c,i+1,r,c);

                    float vx_l = -vy; float vy_l = vx;
                    float vx_r = vy;  float vy_r = -vx;
                    float shadowfax_upstream_l = (std::fabs(vx_l) *(vx_l > 0.0f? getvoxelmasked(SHADE,i,r,c,i,r,c-1) : getvoxelmasked(SHADE,i,r,c,i,r,c+1)) + std::fabs(vy_l)* (vy_l > 0.0f? getvoxelmasked(SHADE,i,r,c,i,r-1,c) : getvoxelmasked(SHADE,i,r,c,i,r+1,c)))/(std::fabs(vx_l) + std::fabs(vy_l));
                    float shadowfax_upstream_r = (std::fabs(vx_r) *(vx_r > 0.0f? getvoxelmasked(SHADE,i,r,c,i,r,c-1) : getvoxelmasked(SHADE,i,r,c,i,r,c+1)) + std::fabs(vy_r)* (vy_r >  0.0f? getvoxelmasked(SHADE,i,r,c,i,r-1,c) : getvoxelmasked(SHADE,i,r,c,i,r+1,c)))/(std::fabs(vx_r) + std::fabs(vy_r));

                    float bbfax_upstream_x = (vx > 0.0f? getvoxelmasked(BBF,i,r,c,i,r,c-1) : getvoxelmasked(BBF,i,r,c,i,r,c+1));
                    float bbfax_upstream_y = (vy > 0.0f? getvoxelmasked(BBF,i,r,c,i,r-1,c) : getvoxelmasked(BBF,i,r,c,i,r+1,c));
                    float bbfax_upstream_z_x = (dz_x * vx < 0.0f? getvoxelmasked(BBF,i,r,c,i-1,r,c) : getvoxelmasked(BBF,i,r,c,i+1,r,c));
                    float bbfax_upstream_z_y = (dz_y * vy < 0.0f? getvoxelmasked(BBF,i,r,c,i-1,r,c) : getvoxelmasked(BBF,i,r,c,i+1,r,c));

                    float inflow_lat = COSTF[i]->data[r][c];
                    float inflow_z = SINTF[i]->data[r][c];
                    float w_lat = std::max(1e-6f, std::fabs(vx) + std::fabs(vy));
                    float w_vert = std::max(1e-6f, std::fabs(dz_x) + std::fabs(dz_y));


                    // --- NEW: PHYSICALLY BASED TERRAIN SEPARATION ---
                    // Calculate the directional gradient of the terrain strictly along the wind vector
                    float directional_slope = (vx * slope_x + vy * slope_y) / U_ref;

                    // Dynamic critical slope: Lowers at high wind speeds (flow separates easier due to inertia)
                    // Base is 0.32 (~18 degrees). Decreases by 0.01 per m/s of wind speed.
                    float critical_slope = std::max(0.0f,0.25f - (0.02f * U_ref));
                    critical_slope = std::max(0.05f, std::min(0.32f, critical_slope)); // Clamp to realistic aerodynamic bounds

                    float separation_severity = (-directional_slope - critical_slope) / -directional_slope;
                    float terrain_shadow = 1.0f; // 1.0 means no shadow
                    // If slope is negative (downhill) and steeper than the critical threshold, flow separates
                    if (directional_slope < 0 && i == 0) { //-critical_slope
                        // "the fraction out of total thats over the angle should be the relative applied shading"
                        // Interpret "total" as the directional slope. This normalizes severity.
                        // Generate shadow deficit based on severity and your input coefficient
                        terrain_shadow = 1.0f - velocity_deficit_coefficient  *(1.0f- std::exp(- (separation_severity * velocity_deficit_angle_strength)));
                        terrain_shadow = std::min(1.0f,std::max(0.25f, terrain_shadow)); // Cap max wake deficit at 75%
                    }else {
                        terrain_shadow = 0.0f;
                    }

                    if (i == 0) {
                        sx->data[r][c] = slope_x;
                    }
                    if (i == 0) {
                        sy->data[r][c] = slope_y;
                    }
                    if (i == 0) {
                        sdir->data[r][c] = separation_severity;
                    }
                    if (i == 0) {
                        seperation->data[r][c] = terrain_shadow;
                    }
                    shadowfax_upstream_z_x = dz_x * vx < 0.0f? (terrain_shadow * shadowfax_upstream_x + (1.0f-terrain_shadow) * shadowfax_upstream_z_x) : shadowfax_upstream_z_x;
                    shadowfax_upstream_z_y = dz_y * vy < 0.0f? (terrain_shadow * shadowfax_upstream_y + (1.0f-terrain_shadow) * shadowfax_upstream_z_y) : shadowfax_upstream_z_y;

                    // 3. Calculate Base Advected Shadow (from buildings and upstream obstacles)
                    // POROSITY: a porous building cell (gaps the grid does not resolve, fwbuildings.h) blocks once,
                    // where the wind enters it, and its blockage is in its own shadow already: the cells after it do not
                    // count it again (a solid obstacle, porosity 0, as before)
                    float pu_x = 0.0f, pu_y = 0.0f, pu_zx = 0.0f, pu_zy = 0.0f, p_self = 0.0f;
                    if (!POR.empty()) {
                        p_self = POR[i]->data[r][c];
                        pu_x = (vx > 0.0f? getvoxelmasked(POR,i,r,c,i,r,c-1) : getvoxelmasked(POR,i,r,c,i,r,c+1));
                        pu_y = (vy > 0.0f? getvoxelmasked(POR,i,r,c,i,r-1,c) : getvoxelmasked(POR,i,r,c,i,r+1,c));
                        pu_zx = (dz_x * vx < 0.0f? getvoxelmasked(POR,i,r,c,i-1,r,c) : getvoxelmasked(POR,i,r,c,i+1,r,c));
                        pu_zy = (dz_y * vy < 0.0f? getvoxelmasked(POR,i,r,c,i-1,r,c) : getvoxelmasked(POR,i,r,c,i+1,r,c));
                    }
                    //(URBAN WAKES: the blockage of the buildings weakened where they are in the roughness already)
                    const float uwk = UWK.empty() ? 1.0f : UWK[i]->data[r][c];
                    auto upf = [uwk](float bbf, float por) { return por > 0.0f ? 1.0f : 1.0f - uwk * bbf; };
                    float shadowfax_advected = inflow_lat * (std::fabs(vx) * shadowfax_upstream_x * upf(bbfax_upstream_x,pu_x) + std::fabs(vy) * shadowfax_upstream_y* upf(bbfax_upstream_y,pu_y))/w_lat
                                             + inflow_z * (std::fabs(dz_x) * shadowfax_upstream_z_x * upf(bbfax_upstream_z_x,pu_zx) + std::fabs(dz_y) * shadowfax_upstream_z_y* upf(bbfax_upstream_z_y,pu_zy))/w_vert;

                    // Combine the advected shadow with local building blockage
                    float bbf_self = BBF[i]->data[r][c];
                    float bbf_block = p_self > 0.0f ? std::max(0.0f, bbf_self - std::max(bbfax_upstream_x, bbfax_upstream_y)) : bbf_self;
                    float combined_shadow = shadowfax_advected * (1.0f - uwk * bbf_block);

                    // --- WAKE-MIX: wake recovery by turbulent mixing with neighbouring air (replaces fixed decay) ---
                    // Along the sweep (step dx in m) the shadow diffuses as dS/dx = (K/U) * Laplacian(S), with eddy diffusivity
                    // K = c * kappa^2 * U * z / ln(z/z0_ref) (log-layer u* times mixing length). U cancels -> speed independent.
                    // Recovery needs undisturbed air nearby: small obstacles (only lowest layer shaded) recover quickly from the layer
                    // above; tall obstacles/terrain shade many layers and recover slowly -> wake length grows ~linearly with height.
                    // c = 4 * wake_diffusion_rate / 0.25 (code default 0.25 -> c = 4: e-fold recovery ~10 H behind a 2.5 m obstacle).
                    // Raise -wake_diffusion_rate for shorter wakes, lower it for longer wakes.
                    float shadowfax_new = combined_shadow;
                    float bbf_up_max = std::max(bbf_self, std::max(bbfax_upstream_x, bbfax_upstream_y));
                    if (bbf_up_max < 0.1f) {
                        float c_mix = std::max(0.0f, 4.0f * wake_diffusion_rate / 0.25f);
                        const float kappa2 = 0.41f * 0.41f;
                        float z_c = std::max(0.5f, layers_z[i]);
                        float ln_z = std::max(1.0f, std::log(z_c / ref_roughness_length));
                        float K_over_U = c_mix * kappa2 * z_c / ln_z;                          // [m]
                        //(high up, above the layers of the obstacles that were validated, the mixing length stops
                        // growing with height (Blackadar): the wake of a mountain lasts longer there)
                        if (z_c > 20.0f) K_over_U *= std::max(0.25f, 20.0f / z_c);
                        // lateral (cross-wind) mixing: explicit diffusion, neighbours dx apart, step dx -> beta = K/(U dx)
                        float beta_lat = std::min(0.45f, K_over_U / std::max(1e-3f, dx));
                        shadowfax_new = combined_shadow + beta_lat * (0.5f * (shadowfax_upstream_l + shadowfax_upstream_r) - combined_shadow);
                        // vertical mixing with the layers above and below (layer distance in m)
                        int n_layers_s = static_cast<int>(layers_z.size());
                        if (i + 1 < n_layers_s) {
                            float dz_up = std::max(0.5f, layers_z[i + 1] - layers_z[i]);
                            float beta_up = std::min(0.45f, K_over_U * dx / (dz_up * dz_up));
                            float s_up = getvoxelmasked(SHADE, i, r, c, i + 1, r, c);
                            shadowfax_new += beta_up * (s_up - shadowfax_new);
                        }
                        if (i > 0) {
                            float dz_dn = std::max(0.5f, layers_z[i] - layers_z[i - 1]);
                            float beta_dn = std::min(0.45f, K_over_U * dx / (dz_dn * dz_dn));
                            float s_dn = getvoxelmasked(SHADE, i, r, c, i - 1, r, c);
                            shadowfax_new += beta_dn * (s_dn - shadowfax_new);
                        }
                    }

                    if (!UWF.empty()) shadowfax_new = std::max(shadowfax_new, UWF[i]->data[r][c]); // URBAN WAKES: floor
                    SHADE[i]->data[r][c] = std::max(0.0f, std::min(1.0f, std::min(SHADE[i]->data[r][c], shadowfax_new)));
                };

                float dx = layers_dx[i];
                GeoMapf* map = DEM[i].get(); //our reference domain for this layer
                for (int r = 0; r < map->nrRows(); r++) {
                    for (int c = 0; c < map->nrCols(); c++) {

                        int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                        int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                        //sample reference velocity here
                        float vx = VEL_HIGH_X->data[r_vel][c_vel];
                        float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                        //look in direction opposite to sweep direction
                        //if velocity doesnt have a negative dot product to sweep direction
                        if (vx > 0.0f && vy > 0.0f) {
                            do_shadow_progress(r,c,vx,vy,dx);
                        }
                    }
                }
                for (int r = map->nrRows()-1; r > -1; r--) {
                    for (int c = 0; c < map->nrCols(); c++) {
                        int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                        int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                        //sample reference velocity here
                        float vx = VEL_HIGH_X->data[r_vel][c_vel];
                        float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                        //look in direction opposite to sweep direction
                        //if velocity doesnt have a negative dot product to sweep direction
                        if (vx > 0.0f && vy <= 0.0f) {
                            do_shadow_progress(r,c,vx,vy,dx);
                        }
                    }
                }
                for (int r = 0; r < map->nrRows(); r++) {
                    for (int c = map->nrCols()-1; c > -1 ; c--) {
                        int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                        int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                        //sample reference velocity here
                        float vx = VEL_HIGH_X->data[r_vel][c_vel];
                        float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                        //look in direction opposite to sweep direction
                        //if velocity doesnt have a negative dot product to sweep direction
                        if (vx <= 0.0f && vy > 0.0f) {
                            do_shadow_progress(r,c,vx,vy,dx);
                        }
                    }
                }
                for (int r = map->nrRows()-1; r > -1; r--) {
                    for (int c = map->nrCols()-1; c > -1 ; c--) {
                        int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                        int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                        //sample reference velocity here
                        float vx = VEL_HIGH_X->data[r_vel][c_vel];
                        float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                        //look in direction opposite to sweep direction
                        //if velocity doesnt have a negative dot product to sweep direction
                        if (vx <= 0.0f && vy <= 0.0f) {
                            do_shadow_progress(r,c,vx,vy,dx);
                        }
                    }
                }
            }

        }
    }

    if (output_test)
    {
        writeRaster(*seperation,"seperation.tif");
        writeRaster(*sx,"sx.tif");
        writeRaster(*sy,"sy.tif");
        writeRaster(*sdir,"sdir.tif");
        writeRaster(*DEM[0],"sdem.tif");

        for (int i = 0; i < static_cast<int>(SHADE.size()); i++) {
            writeRaster(*SHADE[i], "shadow_" + std::to_string(i) + ".tif");
        }

        for (int i = 0; i < static_cast<int>(BBF.size()); i++) {
            writeRaster(*BBF[i], "bbf_" + std::to_string(i) + ".tif");
        }

    }

    //and estimate roughness attached to these grid scales.
    //roughness length is about one tenth of the high variations in the landscape
    //for each layer
    for (int i = static_cast<int>(layers_z.size()) - 1; i > -1; i--) {
        float dx = layers_dx[i];
        int scale = layers_pxlatscale[i];
        GeoMapf* map = DEM[i].get(); //our reference domain for this layer
        for (int r = 0; r < map->nrRows(); r++) {
            for (int c = 0; c < map->nrCols(); c++) {

                // Roughness of the surface: the roughness map, or from Manning's n (the earlier profile: n x 25)
                float rl_n;
                if (bc_profile_mode == 0) rl_n = N[i]->data[r][c] * 25.0f; // Correlation: 0.2 Manning -> 15m roughness
                else if (!Z0L.empty()) rl_n = Z0L[i]->data[r][c];
                else rl_n = FWRoughnessFromManning(N[i]->data[r][c]);
                if (!std::isfinite(rl_n) || rl_n <= 0.0f) rl_n = 0.05f;

                // Roughness from building height
                float rl_bh; { float Hu, du, z0b, au; urban_sample(i, r, c, Hu, du, z0b, au); rl_bh = z0b; } // URBAN: Macdonald z0 (was 0.1*MAXBH)

                // Roughness from sub-grid topography
                float rl_topo = 0.0f;
                float mean_dem = 0.0f;
                float mean_sq_dem = 0.0f;
                int count = 0;
                for (int dr = 0; dr < scale; ++dr) {
                    for (int dc = 0; dc < scale; ++dc) {
                        int r_fine = r * scale + dr;
                        int c_fine = c * scale + dc;
                        if (r_fine < in_DEM->nrRows() && c_fine < in_DEM->nrCols()) {
                            float dem_val = in_DEM->data[r_fine][c_fine];
                            mean_dem += dem_val;
                            mean_sq_dem += dem_val * dem_val;
                            count++;
                        }
                    }
                }
                if (count > 1) {
                    mean_dem /= count;
                    // Prevent NaN from floating point inaccuracies when variance is near zero
                    float variance = mean_sq_dem / count - mean_dem * mean_dem;
                    float std_dev = std::sqrt(std::max(0.0f, variance));
                    rl_topo = std_dev * 0.1f;
                }

                // Combine roughness lengths, capping at a reasonable maximum
                RL[i]->data[r][c] = std::min(15.0f, rl_n + rl_bh + rl_topo);
            }
        }

        // Apply 9x9 window average smoothing to roughness length to avoid blocky transitions
        GeoMapf* rl_map = RL[i].get();
        GeoMapf* rl_temp = rl_map->GetCopy0();
        int rows = rl_map->nrRows();
        int cols = rl_map->nrCols();
        //9x9 cells (-4..4), in the terrain factor profile at most 150 m: a coarse cell is not smoothed over a kilometre
        //(the radius from the finest cell size, the same number of cells on every level, as before)
        const int rad = bc_profile_mode == 0 ? 4 : std::max(0, std::min(4, (int)(std::lround(150.0f / std::max(1e-3f, layers_dx[0])))));
        //(roughness lengths average as their logarithm: the wind follows ln z0, a little forest in grass is not a forest)
        const bool log_avg = bc_profile_mode != 0;
        if (log_avg) {
            for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) rl_map->data[r][c] = std::log(std::max(1e-4f, rl_map->data[r][c]));
        }

        ParallelOrSerialFor(0, rows, [&](int r) {
            for (int c = 0; c < cols; c++) {
                float sum = 0.0f;
                int count = 0;
                for (int dc = -rad; dc <= rad; dc++) {
                    int cc = c + dc;
                    if (cc >= 0 && cc < cols) {
                        sum += rl_map->data[r][cc];
                        count++;
                    }
                }
                rl_temp->data[r][c] = sum / (float)count;
            }
        });

        ParallelOrSerialFor(0, rows, [&](int r) {
            for (int c = 0; c < cols; c++) {
                float sum = 0.0f;
                int count = 0;
                for (int dr = -rad; dr <= rad; dr++) {
                    int rr = r + dr;
                    if (rr >= 0 && rr < rows) {
                        sum += rl_temp->data[rr][c];
                        count++;
                    }
                }
                rl_map->data[r][c] = sum / (float)count;
            }
        });
        if (log_avg) {
            for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) rl_map->data[r][c] = std::exp(rl_map->data[r][c]);
        }
        delete rl_temp;
    }
    if (output_test) {
        writeRaster(*RL[0],"rl_0.tif");
    }

    // 6. Internal Boundary Layer (IBL) Friction Propagation
    // We advect a velocity multiplier (PROF) downstream. This allows wind at 2m to
    // speed up over water and slow down over forests gradually, propagating upward.

    // Define the reference roughness length for the input wind field.
    float z0_ref_input = ref_roughness_length;
    float z0_rl_disappear = 2.5f;
    // the roughness the reference wind was measured over (the terrain factor; the earlier profile uses z0_ref_input)
    const float bc_z0 = bc_ref_roughness > 0.0f ? bc_ref_roughness : 0.05f;
    // Calculate the log term for the reference input velocity (denominator for PROF)
    float log_ref_input_denom = std::log(std::max(ref_wind_height, z0_ref_input * 1.5f) / z0_ref_input);


    ///TODO:
    //Monin-Obukhov stability corrections
    //relevant for low wind speed events,
    //where therman instability is influential for the profile shape.
    //need thermal parameters to estimate this well

    // Initialize the profile multiplier for each cell based on its local roughness length.
    // This creates a spatially varying initial state for the advection scheme.
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = PROF[i].get();
        float z = layers_z[i];

        ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
            for (int c = 0; c < map->nrCols(); c++) {
                // Use the local roughness length (z0) for this cell.
                float rl = RL[i]->data[r][c];
                float prof_terrain = FWProfileMultiplier(z, std::max(1e-4f, RL[i]->data[r][c]), ref_wind_height, bc_z0);
                if ( z > z0_rl_disappear*RL[i]->data[r][c] ) {
                    rl = ref_roughness_length;
                }else {
                    float fac = std::max(0.0f,std::min(1.0f,(z)/(z0_rl_disappear*RL[i]->data[r][c])));
                    rl = fac * ref_roughness_length + (1.0f-fac)*RL[i]->data[r][c];
                }

                float z0_local = std::max(0.001f, rl);

                // Log-law numerator: based on current layer height (z) and local roughness.
                float z_eff = std::max(z, z0_local * 1.5f);
                float log_at_z_local_num = std::log(z_eff / z0_local);
                float prof_log = bc_profile_mode == 0 ? log_at_z_local_num / std::max(1e-6f, log_ref_input_denom) : prof_terrain;

                // Sample reference velocity magnitude to evaluate wind speed regime
                int r_vel = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((map->north() + r * map->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((map->west() + c * map->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                float vx_ref = VEL_HIGH_X->data[r_vel][c_vel];
                float vy_ref = VEL_HIGH_Y->data[r_vel][c_vel];
                float u_ref = std::sqrt(vx_ref * vx_ref + vy_ref * vy_ref);

                // For hurricane wind speeds, strong atmospheric mixing flattens vertical profile
                // Linear/flatter profile: starts at 1.0 at reference height and grows mildly with height
                float prof_linear = 1.0f + 0.20f * std::max(0.0f, z - ref_wind_height) / std::max(50.0f, z + 50.0f);

                // Smoothly blend between log profile (normal winds <= 17 m/s) and flat profile (hurricane >= 33 m/s)
                float w_hurr = std::max(0.0f, std::min(1.0f, (u_ref - 17.0f) / 16.0f));
                w_hurr = w_hurr * w_hurr * (3.0f - 2.0f * w_hurr); // Smoothstep

                float prof_final = (1.0f - w_hurr) * prof_log + w_hurr * prof_linear;
                prof_final *= urban_factor(i, r, c, z); // URBAN: displacement height + canopy profile (1 without buildings)
                PROF[i]->data[r][c] = std::max(0.2f, std::min(2.5f, prof_final));
            }
        });

        if (output_test) writeRaster(*RL[i],"rl_"+to_string<int>(i)+".tif");
        if (output_test) writeRaster(*PROF[i],"profmult_"+to_string<int>(i)+".tif");
    }

    // OUTER WAKE: the equilibrium target of every layer, so the layer below can see how far the wind above it is still
    // below its own equilibrium (the wake of an island or a forest in the flow above). The layers go from the top down.
    std::vector<std::shared_ptr<GeoMapf>> TGT;
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) TGT.push_back(PROF[i]->GetCopySP());
    for (int iter = 0; iter < 2; iter++) {
        for (int i = static_cast<int>(layers_z.size()) - 1; i > -1; i--) {
            GeoMapf* map = PROF[i].get();
            float dx = layers_dx[i];
            float z = layers_z[i];

            auto do_prof_progress = [&](int r, int c, float vx, float vy) {
                float U_mag = std::fabs(vx) + std::fabs(vy);

                if (U_mag < 1e-6f) return; // Prevent division by zero

                // 1. Get advected upstream multiplier
                float prof_up_x = vx > 0.0f ? getvoxelmasked(PROF, i, r, c, i, r, c - 1) : getvoxelmasked(PROF, i, r, c, i, r, c + 1);
                float prof_up_y = vy > 0.0f ? getvoxelmasked(PROF, i, r, c, i, r - 1, c) : getvoxelmasked(PROF, i, r, c, i, r + 1, c);
                float prof_advected = (std::fabs(vx) * prof_up_x + std::fabs(vy) * prof_up_y) / U_mag;

                // 2. Calculate local TARGET equilibrium multiplier based on local roughness.
                float rl_t = RL[i]->data[r][c]; // FW-R1: same z0 blending as the PROF initialisation above
                if (z > z0_rl_disappear * rl_t) { rl_t = ref_roughness_length; } else { float fac_t = std::max(0.0f, std::min(1.0f, z / (z0_rl_disappear * rl_t))); rl_t = fac_t * ref_roughness_length + (1.0f - fac_t) * rl_t; }
                float z0_local = std::max(0.001f, rl_t);
                float z_eff = std::max(z, z0_local * 1.5f);
                float log_at_z_local_num = std::log(z_eff / z0_local);

                // Target profile multiplier: log(z / z0_local) / log(ref_wind_height / z0_ref_input), or the terrain
                // factor of EN 1991-1-4 for the local roughness
                float target_prof = bc_profile_mode == 0 ? log_at_z_local_num / std::max(1e-6f, log_ref_input_denom)
                                                         : FWProfileMultiplier(z, std::max(1e-4f, RL[i]->data[r][c]), ref_wind_height, bc_z0);

                float u_ref = std::sqrt(vx * vx + vy * vy);
                float prof_linear = 1.0f + 0.20f * std::max(0.0f, z - ref_wind_height) / std::max(50.0f, z + 50.0f);
                float w_hurr = std::max(0.0f, std::min(1.0f, (u_ref - 17.0f) / 16.0f));
                w_hurr = w_hurr * w_hurr * (3.0f - 2.0f * w_hurr);
                target_prof = (1.0f - w_hurr) * target_prof + w_hurr * prof_linear;
                target_prof *= urban_factor(i, r, c, z); // URBAN
                target_prof = std::max(0.2f, std::min(2.5f, target_prof)); // Clamp physical extremes
                TGT[i]->data[r][c] = target_prof;
                // OUTER WAKE: where the wind of the layer above is still below its equilibrium (it has crossed rougher
                // land or a mountain upstream: the wake of an island over the sea), the equilibrium of this layer is
                // lower by the same ratio: the deficit of the flow above mixes down to the surface. Only deficits (at
                // most 1), in equilibrium the ratio is 1 and nothing changes. Only above 20 m: the layers near the
                // ground keep their own wakes (of buildings and terrain), as validated.
                if (ibl_outer_coupling > 0.0f && z > 20.0f && i + 1 < static_cast<int>(layers_z.size())) {
                    float p_up = getvoxelmasked(PROF, i, r, c, i + 1, r, c), t_up = getvoxelmasked(TGT, i, r, c, i + 1, r, c);
                    if (t_up > 1e-3f && p_up > 0.0f) {
                        float d_up = std::max(0.3f, std::min(1.0f, p_up / t_up));
                        target_prof *= std::pow(d_up, ibl_outer_coupling);
                    }
                }

                // 3. Calculate relaxation factor (how fast the wind adapts to the new surface).
                // IBL grows at a ~1:10 slope. Higher layers require vastly more fetch to adjust.
                // Over smooth surfaces (the sea) the new internal boundary layer grows slower (Elliott 1958:
                // delta = 0.28 z0^0.2 x^0.8), so a layer high up keeps the wind of the land upstream much longer: the
                // fetch at which the new layer reaches z (the longer of the two)
                float z0_ibl = std::max(1e-4f, RL[i]->data[r][c]);
                float x_ibl = std::pow(z / (0.28f * std::pow(z0_ibl, 0.2f)), 1.25f);
                float adjustment_length = std::max(10.0f, std::max(50.0f * z, x_ibl));
                float relaxation_factor = 1.0f - std::exp(-dx / adjustment_length);

                // 4. Blend the advected wind profile with the local terrain's target profile
                PROF[i]->data[r][c] = prof_advected * (1.0f - relaxation_factor) + target_prof * relaxation_factor;
            };

            // Perform sweeps in all 4 quadrants to follow the wind vector
            for (int r_s = 0; r_s < map->nrRows(); r_s++) {
                for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                    int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                    int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[r_vel][c_vel];
                    float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                    if (vx > 0.0f && vy > 0.0f) do_prof_progress(r_s, c_s, vx, vy);
                }
            }
            for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
                for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                    int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                    int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[r_vel][c_vel];
                    float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                    if (vx > 0.0f && vy <= 0.0f) do_prof_progress(r_s, c_s, vx, vy);
                }
            }
            for (int r_s = 0; r_s < map->nrRows(); r_s++) {
                for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                    int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                    int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[r_vel][c_vel];
                    float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                    if (vx <= 0.0f && vy > 0.0f) do_prof_progress(r_s, c_s, vx, vy);
                }
            }
            for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
                for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                    int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                    int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[r_vel][c_vel];
                    float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                    if (vx <= 0.0f && vy <= 0.0f) do_prof_progress(r_s, c_s, vx, vy);
                }
            }
        }
    }

    // Construct the Initial Velocity Field (V0)
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = ux_initial[i].get();
        float dx = layers_dx[i];
        ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
            for (int c = 0; c < map->nrCols(); c++) {
                if (BBF[i]->data[r][c] > 0.9f) {
                    ux_initial[i]->data[r][c] = 0.0f;
                    uy_initial[i]->data[r][c] = 0.0f;
                    uz_initial[i]->data[r][c] = 0.0f;
                } else {
                    int r_vel = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((map->north() + r * map->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                    int c_vel = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((map->west() + c * map->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                    float vx_ref = VEL_HIGH_X->data[r_vel][c_vel];
                    float vy_ref = VEL_HIGH_Y->data[r_vel][c_vel];

                    float shade_factor = SHADE[i]->data[r][c];
                    float prof_factor = PROF[i]->data[r][c];

                    float u0_x = vx_ref * shade_factor * prof_factor;
                    float u0_y = vy_ref * shade_factor * prof_factor;
                    float u0_mag = std::sqrt(u0_x * u0_x + u0_y * u0_y);

                    // Smoothly limit extreme/supersonic velocities entering the solver
                    // Preserves wind direction while softly compressing unphysical extremes
                    const float V_SOFT_LIMIT = 65.0f; // m/s (~234 km/h)
                    const float V_MAX_CAP = 90.0f;    // Asymptotic upper ceiling (~324 km/h)
                    if (u0_mag > V_SOFT_LIMIT) {
                        float excess = u0_mag - V_SOFT_LIMIT;
                        float max_excess = V_MAX_CAP - V_SOFT_LIMIT;
                        float limited_mag = V_SOFT_LIMIT + max_excess * std::tanh(excess / max_excess);
                        float scale = limited_mag / u0_mag;
                        u0_x *= scale;
                        u0_y *= scale;
                    }

                    ux_initial[i]->data[r][c] = u0_x;
                    uy_initial[i]->data[r][c] = u0_y;

                    // The initial vertical velocity MUST be zero for a diagnostic model.
                    // This creates the mass imbalance that the potential solver is designed to fix.
                    uz_initial[i]->data[r][c] = 0.0f;
                }
            }
        });
    }

   //now, we want to add rotors
   //first do a sweep in the direction of the Uref (1 sweep for each cascade is enough)
   //make a map with the distance along the Uref direction of the wake
   //assume wake starts if shade < 0.5 or so (define a threshold constant)
   //in the sweep, distance is 0 if no wake, otherwise, increase by dx for every cell
   //as long as the shadow is there.
   //if building fraction is greater than 0.5, have 0 as distance (no wake)
   //and afterward it starts again
    const float WAKE_SHADOW_THRESHOLD = 0.5f;
    const float WAKE_BUILDING_THRESHOLD = 0.5f;

    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = WAKE_DIST[i].get();
        float dx = layers_dx[i];

        auto do_wake_dist_progress = [&](int r, int c, float vx, float vy) {
            if (SHADE[i]->data[r][c] < WAKE_SHADOW_THRESHOLD && BBF[i]->data[r][c] < WAKE_BUILDING_THRESHOLD) {
                float u_mag = std::fabs(vx) + std::fabs(vy);
                if (u_mag > 1e-6f) {
                    float dist_up_x = vx > 0.0f ? getvoxelmasked(WAKE_DIST, i, r, c, i, r, c - 1) : getvoxelmasked(WAKE_DIST, i, r, c, i, r, c + 1);
                    float dist_up_y = vy > 0.0f ? getvoxelmasked(WAKE_DIST, i, r, c, i, r - 1, c) : getvoxelmasked(WAKE_DIST, i, r, c, i, r + 1, c);
                    float advected_dist = (std::fabs(vx) * dist_up_x + std::fabs(vy) * dist_up_y) / u_mag;
                    WAKE_DIST[i]->data[r][c] = advected_dist + dx;
                    // ROTOR: carry the source building height downstream
                    float h_up_x = vx > 0.0f ? getvoxelmasked(WAKE_H, i, r, c, i, r, c - 1) : getvoxelmasked(WAKE_H, i, r, c, i, r, c + 1);
                    float h_up_y = vy > 0.0f ? getvoxelmasked(WAKE_H, i, r, c, i, r - 1, c) : getvoxelmasked(WAKE_H, i, r, c, i, r + 1, c);
                    WAKE_H[i]->data[r][c] = (std::fabs(vx) > 1e-6f ? (std::fabs(vy) > 1e-6f ? std::max(h_up_x, h_up_y) : h_up_x) : h_up_y);
                } else {
                    WAKE_DIST[i]->data[r][c] = 0.0f;
                    WAKE_H[i]->data[r][c] = 0.0f;
                }
            } else {
                WAKE_DIST[i]->data[r][c] = 0.0f;
                // ROTOR: building cells are the wake source; store their height
                WAKE_H[i]->data[r][c] = (BBF[i]->data[r][c] >= WAKE_BUILDING_THRESHOLD) ? MAXBH[i]->data[r][c] : 0.0f;
            }
        };

        // Sweeps for WAKE_DIST
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx > 0.0f && vy > 0.0f) do_wake_dist_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx > 0.0f && vy <= 0.0f) do_wake_dist_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx <= 0.0f && vy > 0.0f) do_wake_dist_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx <= 0.0f && vy <= 0.0f) do_wake_dist_progress(r_s, c_s, vx, vy);
            }
        }
    }


    //also do a sweep for lateral distance within the wakes
    //so in a sweep direction 90 degrees rotated (perpendicular)
    //do the same distance tracking with the same conditions
    //and consider building presence
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = WAKE_LAT_DIST[i].get();
        float dx = layers_dx[i];

        auto do_wake_lat_dist_progress = [&](int r, int c, float vx, float vy) {
            if (SHADE[i]->data[r][c] < WAKE_SHADOW_THRESHOLD && BBF[i]->data[r][c] < WAKE_BUILDING_THRESHOLD) {
                float pvx = -vy;
                float pvy = vx;
                float u_mag = std::fabs(pvx) + std::fabs(pvy);
                if (u_mag > 1e-6f) {
                    float dist_up_x = pvx > 0.0f ? getvoxelmasked(WAKE_LAT_DIST, i, r, c, i, r, c - 1) : getvoxelmasked(WAKE_LAT_DIST, i, r, c, i, r, c + 1);
                    float dist_up_y = pvy > 0.0f ? getvoxelmasked(WAKE_LAT_DIST, i, r, c, i, r - 1, c) : getvoxelmasked(WAKE_LAT_DIST, i, r, c, i, r + 1, c);
                    float advected_dist = (std::fabs(pvx) * dist_up_x + std::fabs(pvy) * dist_up_y) / u_mag;
                    WAKE_LAT_DIST[i]->data[r][c] = advected_dist + dx;
                } else {
                    WAKE_LAT_DIST[i]->data[r][c] = 0.0f;
                }
            } else {
                WAKE_LAT_DIST[i]->data[r][c] = 0.0f;
            }
        };

        // Sweeps for WAKE_LAT_DIST
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx > 0.0f && pvy > 0.0f) do_wake_lat_dist_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx > 0.0f && pvy < 0.0f) do_wake_lat_dist_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx < 0.0f && pvy > 0.0f) do_wake_lat_dist_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx < 0.0f && pvy < 0.0f) do_wake_lat_dist_progress(r_s, c_s, vx, vy);
            }
        }
    }


    //now sweep in the opposite direction, and create a new map
    //this way, we can
    //sweep into the wake regions the maximum distance
    //and finally we can know where we are relatively
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = WAKE_DIST_MAX[i].get();
        // Initialize WAKE_DIST_MAX with WAKE_DIST
        for(int r = 0; r < map->nrRows(); r++) {
            for(int c = 0; c < map->nrCols(); c++) {
                WAKE_DIST_MAX[i]->data[r][c] = WAKE_DIST[i]->data[r][c];
            }
        }

        auto do_wake_dist_max_progress = [&](int r, int c, float vx, float vy) {
            if (WAKE_DIST[i]->data[r][c] > 1e-6f) { // only propagate within a wake
                float u_mag = std::fabs(vx) + std::fabs(vy);
                if (u_mag > 1e-6f) {
                    float dist_down_x = vx > 0.0f ? getvoxelmasked(WAKE_DIST_MAX, i, r, c, i, r, c + 1) : getvoxelmasked(WAKE_DIST_MAX, i, r, c, i, r, c - 1);
                    float dist_down_y = vy > 0.0f ? getvoxelmasked(WAKE_DIST_MAX, i, r, c, i, r + 1, c) : getvoxelmasked(WAKE_DIST_MAX, i, r, c, i, r - 1, c);
                    float advected_max_dist = (std::fabs(vx) * dist_down_x + std::fabs(vy) * dist_down_y) / u_mag;
                    WAKE_DIST_MAX[i]->data[r][c] = std::max(WAKE_DIST_MAX[i]->data[r][c], advected_max_dist);
                }
            } else {
                WAKE_DIST_MAX[i]->data[r][c] = 0.0f;
            }
        };

        // Reverse sweeps for WAKE_DIST_MAX
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx > 0.0f && vy > 0.0f) do_wake_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx > 0.0f && vy < 0.0f) do_wake_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx < 0.0f && vy > 0.0f) do_wake_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                if (vx < 0.0f && vy < 0.0f) do_wake_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
    }


    //also do this reverse sweep for the lateral distance
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = WAKE_LAT_DIST_MAX[i].get();
        // Initialize WAKE_LAT_DIST_MAX with WAKE_LAT_DIST
        for(int r = 0; r < map->nrRows(); r++) {
            for(int c = 0; c < map->nrCols(); c++) {
                WAKE_LAT_DIST_MAX[i]->data[r][c] = WAKE_LAT_DIST[i]->data[r][c];
            }
        }

        auto do_wake_lat_dist_max_progress = [&](int r, int c, float vx, float vy) {
            if (WAKE_LAT_DIST[i]->data[r][c] > 1e-6f) { // only propagate within a wake
                float pvx = -vy;
                float pvy = vx;
                float u_mag = std::fabs(pvx) + std::fabs(pvy);
                if (u_mag > 1e-6f) {
                    float dist_down_x = pvx > 0.0f ? getvoxelmasked(WAKE_LAT_DIST_MAX, i, r, c, i, r, c + 1) : getvoxelmasked(WAKE_LAT_DIST_MAX, i, r, c, i, r, c - 1);
                    float dist_down_y = pvy > 0.0f ? getvoxelmasked(WAKE_LAT_DIST_MAX, i, r, c, i, r + 1, c) : getvoxelmasked(WAKE_LAT_DIST_MAX, i, r, c, i, r - 1, c);
                    float advected_max_dist = (std::fabs(pvx) * dist_down_x + std::fabs(pvy) * dist_down_y) / u_mag;
                    WAKE_LAT_DIST_MAX[i]->data[r][c] = std::max(WAKE_LAT_DIST_MAX[i]->data[r][c], advected_max_dist);
                }
            } else {
                WAKE_LAT_DIST_MAX[i]->data[r][c] = 0.0f;
            }
        };

        // Reverse sweeps for WAKE_LAT_DIST_MAX
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx > 0.0f && pvy > 0.0f) do_wake_lat_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx > 0.0f && pvy < 0.0f) do_wake_lat_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx < 0.0f && pvy > 0.0f) do_wake_lat_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
        for (int r_s = 0; r_s < map->nrRows(); r_s++) {
            for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r_s * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c_s * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                float vx = VEL_HIGH_X->data[r_vel][c_vel];
                float vy = -VEL_HIGH_Y->data[r_vel][c_vel]; // FW-R1: sweeps index rows (+vy = southward = +row); VEL_HIGH_Y is north-positive
                float pvx = -vy; float pvy = vx;
                if (pvx < 0.0f && pvy < 0.0f) do_wake_lat_dist_max_progress(r_s, c_s, vx, vy);
            }
        }
    }



    //finally we have maps for each cascade for
    //wake space distance
    //wake space maximum distance
    //wake space lateral distance
    //wake space maximum lateral distance
    if (output_test)
    {
        for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
            writeRaster(*WAKE_DIST[i], "wakedist_" + to_string<int>(i) + ".tif");
            writeRaster(*WAKE_LAT_DIST[i], "wakelatdist_" + to_string<int>(i) + ".tif");
            writeRaster(*WAKE_DIST_MAX[i], "wakedistmax_" + to_string<int>(i) + ".tif");
            writeRaster(*WAKE_LAT_DIST_MAX[i], "wakelatdistmax_" + to_string<int>(i) + ".tif");
        }
    }


    //Run our flow equations in 3d
    //in topography following coordinates
    //with varying lateral and vertical grid cell size (both coarser as you go up
    //potential flow with turbulence tracking and energy/loss advection
    //first assume perfect flow lateral to terrain,
    //which means potential function only varies laterally
    //solve potential flow on coursest top layer, then pre-assume solution for other layers
    //but interpolated to somewhat higher resolution
    //then final solve in 3d which will require lots fewer iterations


    // ------------------------------------------------------------------------------------------------
    // ROTOR (rotor_strength > 0): Roeckle (1990) / QUIC-URB-type building cavity and wake in the first guess.
    // Uses wake distance d behind the building (WAKE_DIST) and source building height H (WAKE_H).
    // Cavity length Lr = 1.5 H (cube-like; per-building W and L are not available here).
    //   cavity  (d/Lr)^2 + (z/H)^2 < 1    : u = -s * u_free * (1 - (d/Lr)^2)    (reversed flow)
    //   wake    (d/(3Lr))^2 + (z/H)^2 < 1 : u =  u_free * (1 - s * (Lr/d)^1.5)  (recovering deficit, only if slower)
    // u_free = reference wind * profile multiplier. The mass-consistent solve then adjusts the surroundings.
    // ------------------------------------------------------------------------------------------------
    if (rotor_strength > 0.0f) {
        const float s_rot = 0.5f * rotor_strength;
        for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
            GeoMapf* map = ux_initial[i].get();
            float z = layers_z[i];
            ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
                for (int c = 0; c < map->nrCols(); c++) {
                    float d = WAKE_DIST[i]->data[r][c];
                    float H = WAKE_H[i]->data[r][c];
                    if (d <= 0.0f || H <= 0.5f || z >= H || BBF[i]->data[r][c] > 0.9f) continue;
                    float Lr = 1.5f * H;
                    float zz = z / H;
                    float ell_c = (d / Lr) * (d / Lr) + zz * zz;
                    if (ell_c >= 1.0f) continue;
                    int r_vel = std::max(0,std::min(VEL_HIGH_X->nrRows()-1,static_cast<int>(((map->north() + r * map->cellSizeY())-VEL_HIGH_X->north())/VEL_HIGH_X->cellSizeY())));
                    int c_vel = std::max(0,std::min(VEL_HIGH_X->nrCols()-1,static_cast<int>(((map->west() + c * map->cellSizeX())-VEL_HIGH_X->west())/VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[r_vel][c_vel], vy = VEL_HIGH_Y->data[r_vel][c_vel]; // north-positive (solver convention)
                    float vmag = std::sqrt(vx * vx + vy * vy);
                    if (vmag < 1e-3f) continue;
                    float ex = vx / vmag, ey = vy / vmag;
                    float u_now = ux_initial[i]->data[r][c] * ex + uy_initial[i]->data[r][c] * ey;
                    // Near-wake recirculation cavity attenuation (only within 1.0*Lr behind building)
                    float cav_env = 1.0f - ell_c;
                    float u_target = u_now * (1.0f - std::min(0.65f, s_rot * cav_env));
                    if (u_target >= u_now) continue;
                    ux_initial[i]->data[r][c] = u_target * ex;
                    uy_initial[i]->data[r][c] = u_target * ey;
                }
            });
        }
        std::cout << "Building rotors applied (strength " << rotor_strength << ")" << std::endl;
    }

    // ------------------------------------------------------------------------------------------------
    // MOMENTUM-SIMPLE (when n_iters_momentum > 0):
    //   1. Fast 2-pass coupled SIMPLE outer loop: Pass 0 solves the baseline 3D mass-consistent
    //      potential flow; then 2 outer SIMPLE passes alternate resolution-independent physical-scale
    //      terrain momentum relaxation with fast incremental 3D Poisson projections (<= 30 SOR iters).
    //   2. Physical-distance terrain stencil (O(1) per cell, independent of grid spacing dx) resolves:
    //      - Convex escarpment crest separation bubble (BUBBLE_CORE & BUBBLE_TAIL) with streamline
    //        upward displacement speedup at z ~ 5-6 m (Layer 1) over the near-surface bubble (Layer 0).
    //      - Windward foot stagnation high-pressure deceleration ahead of steep cliffs (S_STAG).
    //      - Far-lee wake pressure drag & delayed reattachment downstream of steep drops (S_LEE).
    //   3. Incremental Poisson projection uses an enhanced vertical-to-horizontal weight ratio so
    //      near-surface momentum decelerations deflect streamlines vertically (dw = -d(dphi)/dz')
    //      instead of being cancelled out horizontally when dx << dz.
    // ------------------------------------------------------------------------------------------------
    const int n_simple_outer = (n_iters_momentum > 0) ? 2 : 0;
    const int n_mom_inner = (n_simple_outer > 0) ? std::max(1, std::min(15, (n_iters_momentum + 1) / 2)) : 0;
    const int n_proj_passes = (n_iters_momentum > 0) ? (1 + n_simple_outer) : 1;

    std::vector<std::shared_ptr<GeoMapf>> W_TERR, DT_ACC, PGF_X, PGF_Y, U_MAX_PASS0, UX_PRE_MOM, UY_PRE_MOM, UZ_PRE_MOM, UX_PRE_PROJ, UY_PRE_PROJ, U_EQ_X, U_EQ_Y, C_FORM, W_SEP;

    for (int proj_pass = 0; proj_pass < n_proj_passes; proj_pass++) {
    // 3. Initialization: Initialize the potential field (PSI) to 0 for each pass.
    // In pass 0, PSI solves for the full potential flow; in pass >= 1, ux_initial/uy_initial
    // hold ONLY the momentum velocity increment (du_mom, dv_mom), so PSI solves directly for the
    // incremental potential delta_phi (identically 0 around buildings where du_mom == 0).
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = PSI[i].get();
        for (int r = 0; r < map->nrRows(); r++) {
            for (int c = 0; c < map->nrCols(); c++) {
                PSI[i]->data[r][c] = 0.0f;
            }
        }
        // MULTIGRID: pass 0 starts from the bilinearly interpolated coarse-level potential
        if (proj_pass == 0 && psi_start != nullptr && i < static_cast<int>(psi_start->size()) && (*psi_start)[i]) {
            GeoMapf* pc = (*psi_start)[i].get();
            const int nrc = pc->nrRows(), ncc = pc->nrCols();
            ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
                for (int c = 0; c < map->nrCols(); c++) {
                    double x = map->west() + (c + 0.5) * map->cellSizeX();
                    double y = map->north() + (r + 0.5) * map->cellSizeY();
                    double fc = (x - pc->west()) / pc->cellSizeX() - 0.5;
                    double fr = (y - pc->north()) / pc->cellSizeY() - 0.5;
                    int c0 = static_cast<int>(std::floor(fc)), r0 = static_cast<int>(std::floor(fr));
                    float wc = static_cast<float>(fc - c0), wr = static_cast<float>(fr - r0);
                    auto g = [&](int rr, int cc) {
                        rr = std::max(0, std::min(nrc - 1, rr)); cc = std::max(0, std::min(ncc - 1, cc));
                        float v = pc->data[rr][cc]; return std::isfinite(v) ? v : 0.0f;
                    };
                    PSI[i]->data[r][c] = (1.0f - wr) * ((1.0f - wc) * g(r0, c0) + wc * g(r0, c0 + 1))
                                       + wr * ((1.0f - wc) * g(r0 + 1, c0) + wc * g(r0 + 1, c0 + 1));
                }
            });
        }
    }
    if (proj_pass == 0 && output_test) {
        writeRaster(*PSI[PSI.size()-1],"psitemp.tif");

        writeRaster(*PSI[0],"psitempb.tif");
    }

    int top_layer = static_cast<int>(PSI.size())-1;
     // 4. Main Iterative Solver: Red-Black Gauss-Seidel with Over-relaxation
     float omega = 1.7f; // Over-relaxation factor (must be > 1.0 for acceleration)

     const float sor_rel_tol = (proj_pass == 0) ? 1e-5f : 2e-4f; // IMPROV-1: stop when max|dphi| < tol * max|phi|
     const int mg_iters_fine = (mg_fine_iters > 0) ? mg_fine_iters : std::max(40, n_iters_flow / 4);
     const int max_sor_iters = (proj_pass == 0) ? ((psi_start != nullptr) ? std::min(n_iters_flow, mg_iters_fine) : n_iters_flow) : std::max(15, std::min(30, n_iters_flow / 8)); // MULTIGRID: fewer fine iterations when warm-started
     int sor_iters_done = 0; float sor_last_rel = 0.0f;
     // IMPROV-1b: adaptive over-relaxation (Hageman & Young). Every 10 iterations the observed convergence rate
     // lambda of the max update is used to estimate the Jacobi spectral radius and the optimal omega.
     // Safeguards: omega clamped to [1.5, 1.97]; on divergence omega falls back to 1.7.
     float sor_prev_check = -1.0f; int sor_bad_checks = 0;
     for (int iter = 0; iter < max_sor_iters; iter++) {
         float sor_max_dphi = 0.0f, sor_max_phi = 0.0f; sor_iters_done = iter + 1;
         // Two passes: one for "white" cells (r+c is even), one for "black" cells (r+c is odd).
         // This allows for safe parallelization as a cell's neighbors in one pass are from the other color.
         for (int color = 0; color < 2; color++) {
             for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
                 GeoMapf* map = PSI[i].get();
                 float dx = layers_dx[i];
                 float dy = layers_dx[i]; // Assuming square cells
                 float dz = layers_dz[i];

                 std::vector<float> sor_row_dphi(map->nrRows(), 0.0f), sor_row_phi(map->nrRows(), 0.0f); // IMPROV-1: per-row maxima (race-free)
                 ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
                        for (int c = 0; c < map->nrCols(); c++) {
                            if ((r + c) % 2 != color) continue; // Process only cells of the current color

                            // Pin potential at one corner to make the solution unique
                            if (i == top_layer && r == 0 && c == 0) {
                                PSI[i]->data[r][c] = 0.0f;
                                continue;
                            }

                            // Get neighbor potential values
                            float phi_e = getvoxelmasked(PSI, i, r, c, i, r, c + 1); // East
                            float phi_w = getvoxelmasked(PSI, i, r, c, i, r, c - 1); // West
                            float phi_n = getvoxelmasked(PSI, i, r, c, i, r - 1, c); // North
                            float phi_s = getvoxelmasked(PSI, i, r, c, i, r + 1, c); // South
                            float phi_u = getvoxelmasked(PSI, i, r, c, i + 1, r, c); // Up
                            float phi_d = getvoxelmasked(PSI, i, r, c, i - 1, r, c); // Down

                            // Handle lateral boundary conditions (Neumann: d(phi)/dn = 0 for correction potential)
                            if (c == 0)                   phi_w = phi_e;
                            if (c == map->nrCols() - 1)   phi_e = phi_w;
                            if (r == 0)                   phi_n = phi_s;
                            if (r == map->nrRows() - 1)   phi_s = phi_n;
                            if (i == 0)                   phi_d = PSI[i]->data[r][c];
                            if (i == top_layer)           phi_u = PSI[i]->data[r][c];

                            if (BLOCK_BUILDINGS) {
                                float bbf_e = getvoxelmasked(BBF, i, r, c, i, r, c + 1);
                                float bbf_w = getvoxelmasked(BBF, i, r, c, i, r, c - 1);
                                float bbf_n = getvoxelmasked(BBF, i, r, c, i, r - 1, c);
                                float bbf_s = getvoxelmasked(BBF, i, r, c, i, r + 1, c);
                                float bbf_u = getvoxelmasked(BBF, i, r, c, i + 1, r, c);
                                float bbf_d = getvoxelmaskedzerob(BBF, i, r, c, i - 1, r, c);

                                if (bbf_e > 0.9f) phi_e = PSI[i]->data[r][c];
                                if (bbf_w > 0.9f) phi_w = PSI[i]->data[r][c];
                                if (bbf_n > 0.9f) phi_n = PSI[i]->data[r][c];
                                if (bbf_s > 0.9f) phi_s = PSI[i]->data[r][c];
                                if (bbf_u > 0.9f) phi_u = PSI[i]->data[r][c];
                                if (bbf_d > 0.9f) phi_d = PSI[i]->data[r][c];
                            }

                            // Calculate Divergence of Initial Velocity Field (V0)
                            float u0_e = getvoxelmasked(ux_initial, i, r, c, i, r, c + 1);
                            float u0_w = getvoxelmasked(ux_initial, i, r, c, i, r, c - 1);
                            float v0_n = getvoxelmasked(uy_initial, i, r, c, i, r - 1, c);
                            float v0_s = getvoxelmasked(uy_initial, i, r, c, i, r + 1, c);
                            float w0_u = getvoxelmasked(uz_initial, i, r, c, i + 1, r, c);
                            float w0_d = getvoxelmasked(uz_initial, i, r, c, i - 1, r, c);

                            // Standard Cartesian divergence terms
                            float div_cartesian = (u0_e - u0_w) / (2.0f * dx) +      // d(u)/dx
                                                  (v0_n - v0_s) / (2.0f * dy) +      // d(v)/dy (y decreases as r increases)
                                                  (w0_u - w0_d) / (2.0f * dz);      // d(w)/dz

                            // --- Metric terms for topography-following coordinates ---
                            // These terms account for the vertical flux induced by horizontal flow over sloped terrain.
                            // This is crucial for capturing pressure effects from topography.

                            // Get values from layers above and below, applying boundary conditions
                            int i_up = (i == top_layer) ? i : i + 1;
                            int i_down = (i == 0) ? i : i - 1;

                            int r_up = r;
                            int c_up = c;
                            int r_down = r;
                            int c_down = c;

                            if (i > 0 && layers_scaledown[i] == 3) {
                                r_down = r * 3;
                                c_down = c * 3;
                            }
                            if (i < top_layer && layers_scaledown[i+1] == 3) {
                                r_up = r / 3;
                                c_up = c / 3;
                            }


                            // Term 1: -d(u * slope_x)/dz, with safe boundary handling
                            float slope_x_u = fw_slopex(i_up, r_up, c_up);
                            float u0_up = getvoxelmasked(ux_initial, i, r, c, i_up, r, c);
                            float slope_x_d = fw_slopex(i_down, r_down, c_down);
                            float u0_down = getvoxelmasked(ux_initial, i, r, c, i_down, r, c);
                            float metric_term_x = (u0_up * slope_x_u - u0_down * slope_x_d) / (2.0f * dz);

                            // Term 2: -d(v * slope_y)/dz, with safe boundary handling
                            float slope_y_u = -fw_slopey(i_up, r_up, c_up); // FW-R1: north-positive slope
                            float v0_up = getvoxelmasked(uy_initial, i, r, c, i_up, r, c);
                            float slope_y_d = -fw_slopey(i_down, r_down, c_down); // FW-R1: north-positive slope
                            float v0_down = getvoxelmasked(uy_initial, i, r, c, i_down, r, c);
                            float metric_term_y = (v0_up * slope_y_u - v0_down * slope_y_d) / (2.0f * dz);

                            float divergence = div_cartesian - metric_term_x - metric_term_y;

                            // --- BUILDING BLOCKAGE EFFECTS ---
                            float bbf_e = getvoxelmasked(BBF, i, r, c, i, r, c + 1);
                            float bbf_w = getvoxelmasked(BBF, i, r, c, i, r, c - 1);
                            float bbf_n = getvoxelmasked(BBF, i, r, c, i, r - 1, c);
                            float bbf_s = getvoxelmasked(BBF, i, r, c, i, r + 1, c);
                            float bbf_u = getvoxelmasked(BBF, i, r, c, i + 1, r, c);
                            float bbf_d = getvoxelmaskedzerob(BBF, i, r, c, i - 1, r, c);

                            float p_e = 1.0f, p_w = 1.0f, p_n = 1.0f, p_s = 1.0f, p_u = 1.0f, p_d = 1.0f;

                            if (BLOCK_BUILDINGS) {
                                // Enforce Neumann boundary condition: d(phi)/dn = 0 (since U_initial . n is 0 at solid walls)
                                if (bbf_e > 0.9f) {
                                    phi_e = PSI[i]->data[r][c];
                                }
                                if (bbf_w > 0.9f) {
                                    phi_w = PSI[i]->data[r][c];
                                }
                                if (bbf_n > 0.9f) {
                                    phi_n = PSI[i]->data[r][c];
                                }
                                if (bbf_s > 0.9f) {
                                    phi_s = PSI[i]->data[r][c];
                                }
                                if (bbf_u > 0.9f) phi_u = PSI[i]->data[r][c]; // No vertical flow through ceiling/roof
                                if (bbf_d > 0.9f) phi_d = PSI[i]->data[r][c]; // No vertical flow through floor
                            } else {
                                // Variable Porosity
                                float bbf_c = BBF[i]->data[r][c];
                                auto to_theta = [](float bbf) { return std::max(0.001f, 1.0f - 0.1f* bbf); };
                                float theta_c = to_theta(bbf_c);
                                float theta_e = to_theta(bbf_e);
                                float theta_w = to_theta(bbf_w);
                                float theta_n = to_theta(bbf_n);
                                float theta_s = to_theta(bbf_s);
                                float theta_u = to_theta(bbf_u);
                                float theta_d = to_theta(bbf_d);

                                auto h_mean = [](float a, float b) {
                                    if (a + b < 1e-9f) return 0.0f;
                                    return 2.0f * a * b / (a + b);
                                };
                                p_e = h_mean(theta_c, theta_e);
                                p_w = h_mean(theta_c, theta_w);
                                p_n = h_mean(theta_c, theta_n);
                                p_s = h_mean(theta_c, theta_s);
                                p_u = h_mean(theta_c, theta_u);
                                p_d = h_mean(theta_c, theta_d);
                            }

                            // --- Transformed Laplacian for Terrain-Following Coordinates ---
                            // The standard Laplacian weights (w_x, w_y, w_z) must be modified
                            // to account for the non-orthogonal grid.

                            float w_x = 1.0f / (dx * dx);
                            float w_y = 1.0f / (dy * dy);
                            // In incremental momentum passes (proj_pass >= 1), boost vertical weight so near-surface
                            // separation and stagnation divergence deflects streamlines vertically (dw = -d(dphi)/dz')
                            // rather than erasing horizontal momentum perturbations when dx << dz.
                            float alpha_eff = (proj_pass == 0) ? alpha_sq : std::max(alpha_sq, 8.0f * (dz * dz) / std::max(1e-4f, dx * dx));
                            float w_z = alpha_eff * 1.0f / (dz * dz);

                            // Get local slopes for the metric terms in the Laplacian
                            float slope_x = fw_slopex(i, r, c);
                            float slope_y = -fw_slopey(i, r, c); // FW-R1: north-positive slope (matches v, phi_n - phi_s)

                            // --- Cross-derivative terms using only axial neighbors ---
                            // Approximate diagonal phi values by averaging axial neighbors.
                            // This respects the limitations of getvoxelmasked.
                            float phi_ue = 0.5f * (phi_u + phi_e); float phi_uw = 0.5f * (phi_u + phi_w);
                            float phi_de = 0.5f * (phi_d + phi_e); float phi_dw = 0.5f * (phi_d + phi_w);
                            float phi_un = 0.5f * (phi_u + phi_n); float phi_us = 0.5f * (phi_u + phi_s);
                            float phi_dn = 0.5f * (phi_d + phi_n); float phi_ds = 0.5f * (phi_d + phi_s);

                            // Add metric terms to the numerator and denominator
                            // The full Laplacian term for the cross-derivative is -2 * slope_x * d2(phi)/dx'dz'
                            // Our finite difference approximation for d2(phi)/dx'dz' is (phi_ue - phi_uw - phi_de + phi_dw) / (4*dx*dz).
                            // The sign is inverted here so it can be cleanly subtracted in the numerator.
                            float cross_term_x = 2.0f * slope_x * (phi_ue - phi_uw - phi_de + phi_dw) / (4.0f * dx * dz);
                            float cross_term_y = 2.0f * slope_y * (phi_un - phi_us - phi_dn + phi_ds) / (4.0f * dy * dz);

                            float numer = w_x * (p_e * phi_e + p_w * phi_w) +
                                          w_y * (p_n * phi_n + p_s * phi_s) +
                                          w_z * (p_u * phi_u + p_d * phi_d) * (1.0f + slope_x * slope_x + slope_y * slope_y) -
                                          cross_term_x - cross_term_y - divergence;

                            float denom = (p_e + p_w) * w_x + (p_n + p_s) * w_y + (p_u + p_d) * w_z * (1.0f + slope_x * slope_x + slope_y * slope_y);

                            float phi_new = numer / denom;

                            //forces stability but limits output variability
                            //float max_neighbor = std::max({phi_e, phi_w, phi_n, phi_s, phi_u, phi_d});
                            //float min_neighbor = std::min({phi_e, phi_w, phi_n, phi_s, phi_u, phi_d});
                            //phi_new = std::max(min_neighbor, std::min(max_neighbor, phi_new));

                            if (std::isnormal(phi_new)) {
                                // This clamping step was preventing the solver from creating necessary pressure peaks (local maxima/minima).
                                // Removing it is essential for the solver to function correctly.
                               float phi_old_sor = PSI[i]->data[r][c];
                               PSI[i]->data[r][c] = (1.0f - omega) * phi_old_sor + omega * phi_new;
                               sor_row_dphi[r] = std::max(sor_row_dphi[r], std::fabs(PSI[i]->data[r][c] - phi_old_sor)); // IMPROV-1
                               sor_row_phi[r] = std::max(sor_row_phi[r], std::fabs(PSI[i]->data[r][c]));
                            }
                        }
                    });
                 for (int rr = 0; rr < map->nrRows(); rr++) { sor_max_dphi = std::max(sor_max_dphi, sor_row_dphi[rr]); sor_max_phi = std::max(sor_max_phi, sor_row_phi[rr]); } // IMPROV-1
                 if ( iter < 5 && color == 1) {
                     if (output_test) {
                         writeRaster(*PSI[i], "psi_bottom_" +to_string<int>(i) + "_"+ to_string<int>(iter) + ".tif");
                     }
                 }
             }
         }

         sor_last_rel = sor_max_dphi / std::max(1e-12f, sor_max_phi); // IMPROV-1: convergence test
         if (iter >= 20 && sor_last_rel < sor_rel_tol) { break; }
         if (iter >= 20 && (iter % 10) == 0) { // IMPROV-1b
             if (sor_prev_check > 0.0f && sor_max_dphi > 0.0f) {
                 float lambda = std::pow(sor_max_dphi / sor_prev_check, 0.1f);
                 if (lambda < 1.0f) {
                     sor_bad_checks = 0;
                     float rhoj2 = (lambda + omega - 1.0f) * (lambda + omega - 1.0f) / std::max(1e-6f, lambda * omega * omega);
                     if (rhoj2 > 0.0f && rhoj2 < 1.0f) {
                         float omega_opt = 2.0f / (1.0f + std::sqrt(1.0f - rhoj2));
                         omega = std::max(1.5f, std::min(1.97f, 0.5f * omega + 0.5f * omega_opt));
                     }
                 } else if (++sor_bad_checks >= 2) { omega = 1.7f; sor_bad_checks = 0; }
             }
             sor_prev_check = sor_max_dphi;
         }
     }
     std::cout << "SOR iterations: " << sor_iters_done << "  omega: " << omega << "  final max|dphi|/max|phi|: " << sor_last_rel << std::endl; // IMPROV-1
    if (output_test) {
        for (int i = 0; i < static_cast<int>(PSI.size());i++)
        {
            writeRaster(*PSI[i], "psi_bottom_" + to_string<int>(i) +"_final.tif");
        }
    }
    // 5. Final Velocity Recovery
     for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
         GeoMapf* map = PSI[i].get();
         float dx = layers_dx[i];
         float dy = layers_dx[i]; // Assuming square cells
         float dz = layers_dz[i];

         ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
            for (int c = 0; c < map->nrCols(); c++) {
                float phi_e = getvoxelmasked(PSI, i, r, c, i, r, c + 1);
                float phi_w = getvoxelmasked(PSI, i, r, c, i, r, c - 1);
                float phi_n = getvoxelmasked(PSI, i, r, c, i, r - 1, c);
                float phi_s = getvoxelmasked(PSI, i, r, c, i, r + 1, c);
                float phi_u = getvoxelmasked(PSI, i, r, c, i + 1, r, c);
                float phi_d = getvoxelmasked(PSI, i, r, c, i - 1, r, c);

                if (c == 0)                   phi_w = phi_e;
                if (c == map->nrCols() - 1)   phi_e = phi_w;
                if (r == 0)                   phi_n = phi_s;
                if (r == map->nrRows() - 1)   phi_s = phi_n;
                if (i == 0)                   phi_d = phi_u;
                if (i == top_layer)           phi_u = phi_d;
                if (BLOCK_BUILDINGS) {
                    const float phi_c = PSI[i]->data[r][c];
                    if (getvoxelmasked(BBF, i, r, c, i, r, c + 1) > 0.9f) phi_e = phi_c;
                    if (getvoxelmasked(BBF, i, r, c, i, r, c - 1) > 0.9f) phi_w = phi_c;
                    if (getvoxelmasked(BBF, i, r, c, i, r - 1, c) > 0.9f) phi_n = phi_c;
                    if (getvoxelmasked(BBF, i, r, c, i, r + 1, c) > 0.9f) phi_s = phi_c;
                    if (getvoxelmasked(BBF, i, r, c, i + 1, r, c) > 0.9f) phi_u = phi_c;
                    if (getvoxelmaskedzerob(BBF, i, r, c, i - 1, r, c) > 0.9f) phi_d = phi_c;
                }

                // --- Transformed Gradient for Velocity Recovery ---
                // The gradient operator must also be transformed to match the solver's coordinate system.
                float slope_x = fw_slopex(i, r, c);
                float slope_y = -fw_slopey(i, r, c); // FW-R1: north-positive slope (matches v, phi_n - phi_s)

                // Partial derivatives of phi in computational space (x', y', z')
                float dphi_dx_prime = (phi_e - phi_w) / (2.0f * dx);
                float dphi_dy_prime = (phi_n - phi_s) / (2.0f * dy); // Corrected sign for y-axis (y decreases as r increases)
                float dphi_dz_prime = (phi_u - phi_d) / (2.0f * dz);

                // Physical velocity corrections include metric terms
                float grad_phi_x = dphi_dx_prime - slope_x * dphi_dz_prime;
                float grad_phi_y = dphi_dy_prime - slope_y * dphi_dz_prime;
                // The physical vertical velocity (w) is the sum of the initial guess (0) and the correction.
                // The correction for w in terrain-following coordinates is more complex than just dphi_dz_prime,
                // but for the final velocity, we add the full terrain-following effect.

                if (proj_pass == 0) {
                    ux[i]->data[r][c] = ux_initial[i]->data[r][c] - grad_phi_x;
                    uy[i]->data[r][c] = uy_initial[i]->data[r][c] - grad_phi_y;
                    // The final vertical velocity is the terrain-following component plus the pressure-driven vertical correction.
                    uz[i]->data[r][c] = (ux[i]->data[r][c] * slope_x + uy[i]->data[r][c] * slope_y) - dphi_dz_prime;
                } else {
                    // Incremental projection recovery: weight correction by smoothstepped terrain mask m
                    // and use the same transformed gradient (grad_phi_x, grad_phi_y) as pass 0.
                    float m = std::min(1.0f, W_TERR[i]->data[r][c] / 0.20f);
                    m = m * m * (3.0f - 2.0f * m); // 0 in wakes/buildings, 1 on open terrain
                    float du_corr = m * (ux_initial[i]->data[r][c] - grad_phi_x);
                    float dv_corr = m * (uy_initial[i]->data[r][c] - grad_phi_y);
                    float un_p = UX_PRE_MOM[i]->data[r][c] + du_corr;
                    float vn_p = UY_PRE_MOM[i]->data[r][c] + dv_corr;
                    float u_p_mag = std::sqrt(un_p * un_p + vn_p * vn_p);
                    float u_cap = U_MAX_PASS0[i]->data[r][c];
                    if (u_p_mag > u_cap && u_p_mag > 1e-6f) {
                        float sc = u_cap / u_p_mag;
                        un_p *= sc;
                        vn_p *= sc;
                        du_corr = un_p - UX_PRE_MOM[i]->data[r][c];
                        dv_corr = vn_p - UY_PRE_MOM[i]->data[r][c];
                    }
                    ux[i]->data[r][c] = un_p;
                    uy[i]->data[r][c] = vn_p;
                    uz[i]->data[r][c] = UZ_PRE_MOM[i]->data[r][c] + (du_corr * slope_x + dv_corr * slope_y) - m * dphi_dz_prime;
                }

                if (BBF[i]->data[r][c] > 0.9f) {
                    ux[i]->data[r][c] = 0.0f;
                    uy[i]->data[r][c] = 0.0f;
                    uz[i]->data[r][c] = 0.0f;
                }
            }
        });
     }

    // ------------------------------------------------------------------------------------------------
    // MOMENTUM-SIMPLE (optional, n_iters_momentum > 0):
    //   Runs on each outer pass proj_pass = 0 .. n_simple_outer - 1, followed by the next pass's
    //   incremental mass-consistency Poisson projection.
    // ------------------------------------------------------------------------------------------------
    if (n_iters_momentum > 0 && proj_pass < n_simple_outer) {
        const int nL = static_cast<int>(layers_z.size());
        const float kap = von_karman_constant;
        const float cfl_mom = 0.45f;
        const float nu_max = 50.0f; // [m2/s] cap on eddy viscosity

        if (proj_pass == 0) {
            // Precompute resolution-independent physical-distance terrain separation & pressure features once on DEM[0]
            GeoMapf* dem0 = DEM[0].get();
            const int nr0 = dem0->nrRows(), nc0 = dem0->nrCols();
            const float dx0 = std::max(0.05f, layers_dx[0]);
            std::shared_ptr<GeoMapf> BUBBLE_CORE = dem0->GetCopySP0();
            std::shared_ptr<GeoMapf> BUBBLE_TAIL = dem0->GetCopySP0();
            std::shared_ptr<GeoMapf> S_STAG      = dem0->GetCopySP0();
            std::shared_ptr<GeoMapf> S_LEE       = dem0->GetCopySP0();
            std::shared_ptr<GeoMapf> TOPO_MASK0  = dem0->GetCopySP0();

            auto sample_dem0 = [&](int r, int c, float dx_m, float dy_m) -> float {
                // dx_m > 0 is east (+col), dy_m > 0 is north (-row)
                float fc = static_cast<float>(c) + dx_m / dx0;
                float fr = static_cast<float>(r) - dy_m / dx0;
                int c0 = std::max(0, std::min(nc0 - 1, static_cast<int>(std::round(fc))));
                int r0 = std::max(0, std::min(nr0 - 1, static_cast<int>(std::round(fr))));
                return dem0->data[r0][c0];
            };

            ParallelOrSerialFor(0, nr0, [&](int r) {
                for (int c = 0; c < nc0; c++) {
                    BUBBLE_CORE->data[r][c] = 0.0f;
                    BUBBLE_TAIL->data[r][c] = 0.0f;
                    S_STAG->data[r][c] = 0.0f;
                    S_LEE->data[r][c] = 0.0f;
                    TOPO_MASK0->data[r][c] = 0.0f;

                    int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((dem0->north() + r * dem0->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                    int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((dem0->west() + c * dem0->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                    float vx_ref = VEL_HIGH_X->data[rv][cv], vy_ref = VEL_HIGH_Y->data[rv][cv];
                    float vmag_ref = std::sqrt(vx_ref * vx_ref + vy_ref * vy_ref);
                    if (vmag_ref < 1e-3f) continue;
                    float ex = vx_ref / vmag_ref, ey = vy_ref / vmag_ref;

                    // Sample DEM at physical distances along wind (-20..+28 m) and cross-wind (-6..+6 m)
                    float z_0   = dem0->data[r][c];
                    float z_m6  = sample_dem0(r, c, -6.0f * ex, -6.0f * ey);
                    float z_m10 = sample_dem0(r, c, -10.0f * ex, -10.0f * ey);
                    float z_m15 = sample_dem0(r, c, -15.0f * ex, -15.0f * ey);
                    float z_m20 = sample_dem0(r, c, -20.0f * ex, -20.0f * ey);
                    float z_p6  = sample_dem0(r, c,  6.0f * ex,  6.0f * ey);
                    float z_p12 = sample_dem0(r, c, 12.0f * ex, 12.0f * ey);
                    float z_p18 = sample_dem0(r, c, 18.0f * ex, 18.0f * ey);
                    float z_p24 = sample_dem0(r, c, 24.0f * ex, 24.0f * ey);
                    float z_p28 = sample_dem0(r, c, 28.0f * ex, 28.0f * ey);
                    float z_l6  = sample_dem0(r, c, -6.0f * ey,  6.0f * ex);
                    float z_r6  = sample_dem0(r, c,  6.0f * ey, -6.0f * ex);

                    float dz_max_local = std::max({
                        std::fabs(z_0 - z_m10), std::fabs(z_p12 - z_0),
                        std::fabs(z_p6 - z_m6), std::fabs(z_l6 - z_r6)
                    });
                    float s_up6   = (z_0 - z_m6) / 6.0f;
                    float s_up10  = (z_0 - z_m10) / 10.0f;
                    float s_up15  = (z_0 - z_m15) / 15.0f;
                    float s_up_max = std::max({s_up6, s_up10, s_up15});
                    float s_dn6   = (z_p6 - z_0) / 6.0f;
                    float s_dn12  = (z_p12 - z_0) / 12.0f;
                    float s_dn_min = std::min(s_dn6, s_dn12);

                    // 1) Convex escarpment crest separation source (sharp break from steep windward rise to flat plateau)
                    float dz_up_rise = z_0 - std::min({z_m10, z_m15, z_m20});
                    float break_angle = s_up_max - std::max(-0.10f, s_dn_min);
                    if (s_up_max > 0.28f && dz_up_rise > 2.2f && s_dn_min < 0.22f && break_angle > 0.25f) {
                        float sev_slope = std::min(1.0f, (s_up_max - 0.28f) / 0.55f);
                        float sev_break = std::min(1.0f, (break_angle - 0.25f) / 0.55f);
                        float sev_h     = std::min(1.0f, (dz_up_rise - 2.0f) / 5.0f);
                        float crest_src = std::sqrt(sev_slope * sev_break) * sev_h;
                        BUBBLE_CORE->data[r][c] = crest_src;
                        BUBBLE_TAIL->data[r][c] = crest_src;
                    }

                    // 2) Windward foot stagnation (adverse pressure gradient ahead of a steep cliff face)
                    float z_ahead_max = std::max({z_p12, z_p18, z_p24, z_p28});
                    float dz_ahead = z_ahead_max - z_0;
                    float s_ahead = std::max({(z_p12 - z_0) / 12.0f, (z_p18 - z_0) / 18.0f, (z_p24 - z_0) / 24.0f, (z_p28 - z_0) / 28.0f});
                    // Active at the foot & lower-middle windward approach where elevation is still well below the crest
                    if (dz_ahead > 2.2f && s_ahead > 0.22f && dz_up_rise < 0.65f * (dz_ahead + dz_up_rise)) {
                        float f_h = std::min(1.0f, (dz_ahead - 2.2f) / 6.0f);
                        float f_s = std::min(1.0f, (s_ahead - 0.22f) / 0.35f);
                        float f_foot = std::max(0.0f, std::min(1.0f, 1.0f - dz_up_rise / std::max(3.0f, 0.85f * (dz_ahead + dz_up_rise))));
                        S_STAG->data[r][c] = f_h * f_s * f_foot;
                    }

                    // 3) Steep leeward drop wake source (downhill drop > 2.2 m over 10-20 m upwind)
                    float dz_lee_drop = std::max({z_m10, z_m15, z_m20}) - z_0;
                    float s_down_min = std::min({s_up6, s_up10, s_up15});
                    if (s_down_min < -0.22f && dz_lee_drop > 2.0f) {
                        float f_drop = std::min(1.0f, (dz_lee_drop - 2.0f) / 5.5f);
                        float f_steep = std::min(1.0f, (-s_down_min - 0.22f) / 0.45f);
                        S_LEE->data[r][c] = f_drop * f_steep;
                    }

                    // Active terrain mask (1 where local or nearby elevation change exceeds ~0.4 m)
                    float w_topo = std::max(0.0f, std::min(1.0f, (dz_max_local - 0.25f) / 0.75f));
                    w_topo = std::max({w_topo, BUBBLE_CORE->data[r][c], S_STAG->data[r][c], S_LEE->data[r][c]});
                    TOPO_MASK0->data[r][c] = w_topo;
                }
            });

            // Advect BUBBLE_CORE (L = 18 m), BUBBLE_TAIL (L = 55 m), S_LEE (L = 48 m), and TOPO_MASK0 (L = 45 m)
            // downstream along the reference wind vector via 2 fast quadrant sweeps.
            auto sweep_terr_fields = [&](int r, int c, float vx, float vy) {
                float u_mag = std::fabs(vx) + std::fabs(vy);
                if (u_mag < 1e-6f) return;
                auto adv_val = [&](GeoMapf* F, float L_decay, float lat_mix) {
                    float fx = (vx > 0.0f && c > 0) ? F->data[r][c - 1] : ((vx < 0.0f && c < nc0 - 1) ? F->data[r][c + 1] : 0.0f);
                    float fy = (vy > 0.0f && r > 0) ? F->data[r - 1][c] : ((vy < 0.0f && r < nr0 - 1) ? F->data[r + 1][c] : 0.0f);
                    float f_up = (std::fabs(vx) * fx + std::fabs(vy) * fy) / u_mag;
                    if (lat_mix > 0.0f && r > 0 && r < nr0 - 1 && c > 0 && c < nc0 - 1) {
                        float f_lat = 0.25f * (F->data[r][c - 1] + F->data[r][c + 1] + F->data[r - 1][c] + F->data[r + 1][c]);
                        f_up = (1.0f - lat_mix) * f_up + lat_mix * f_lat;
                    }
                    float decay = std::exp(-dx0 / L_decay);
                    F->data[r][c] = std::max(F->data[r][c], f_up * decay);
                };
                adv_val(BUBBLE_CORE.get(), 18.0f, 0.12f);
                adv_val(BUBBLE_TAIL.get(), 55.0f, 0.15f);
                adv_val(S_LEE.get(),       48.0f, 0.15f);
                adv_val(TOPO_MASK0.get(),  45.0f, 0.20f);
            };
            for (int sw = 0; sw < 2; sw++) {
                for (int r = 0; r < nr0; r++) for (int c = 0; c < nc0; c++) {
                    int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((dem0->north() + r * dem0->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                    int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((dem0->west() + c * dem0->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                    if (vx > 0.0f && vy > 0.0f) sweep_terr_fields(r, c, vx, vy);
                }
                for (int r = nr0 - 1; r >= 0; r--) for (int c = 0; c < nc0; c++) {
                    int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((dem0->north() + r * dem0->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                    int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((dem0->west() + c * dem0->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                    if (vx > 0.0f && vy <= 0.0f) sweep_terr_fields(r, c, vx, vy);
                }
                for (int r = 0; r < nr0; r++) for (int c = nc0 - 1; c >= 0; c--) {
                    int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((dem0->north() + r * dem0->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                    int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((dem0->west() + c * dem0->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                    if (vx <= 0.0f && vy > 0.0f) sweep_terr_fields(r, c, vx, vy);
                }
                for (int r = nr0 - 1; r >= 0; r--) for (int c = nc0 - 1; c >= 0; c--) {
                    int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((dem0->north() + r * dem0->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                    int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((dem0->west() + c * dem0->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                    float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                    if (vx <= 0.0f && vy <= 0.0f) sweep_terr_fields(r, c, vx, vy);
                }
            }

            for (int i = 0; i < nL; i++) {
                W_TERR.push_back(ux[i]->GetCopySP0());
                DT_ACC.push_back(ux[i]->GetCopySP0());
                PGF_X.push_back(ux[i]->GetCopySP0());
                PGF_Y.push_back(ux[i]->GetCopySP0());
                U_MAX_PASS0.push_back(ux[i]->GetCopySP0());
                UX_PRE_MOM.push_back(ux[i]->GetCopySP0());
                UY_PRE_MOM.push_back(ux[i]->GetCopySP0());
                UZ_PRE_MOM.push_back(ux[i]->GetCopySP0());
                UX_PRE_PROJ.push_back(ux[i]->GetCopySP0());
                UY_PRE_PROJ.push_back(ux[i]->GetCopySP0());
                U_EQ_X.push_back(ux[i]->GetCopySP0());
                U_EQ_Y.push_back(ux[i]->GetCopySP0());
                C_FORM.push_back(ux[i]->GetCopySP0());
                W_SEP.push_back(ux[i]->GetCopySP0());

                GeoMapf* map = ux[i].get();
                const int nr = map->nrRows(), nc = map->nrCols();
                const float dx = layers_dx[i];
                const float z = layers_z[i];

                // Save Pass-0 baseline velocity field once
                ParallelOrSerialFor(0, nr, [&](int r) {
                    for (int c = 0; c < nc; c++) {
                        UX_PRE_MOM[i]->data[r][c] = ux[i]->data[r][c];
                        UY_PRE_MOM[i]->data[r][c] = uy[i]->data[r][c];
                        UZ_PRE_MOM[i]->data[r][c] = uz[i]->data[r][c];
                        DT_ACC[i]->data[r][c] = 0.0f;
                        U_EQ_X[i]->data[r][c] = ux[i]->data[r][c];
                        U_EQ_Y[i]->data[r][c] = uy[i]->data[r][c];
                        C_FORM[i]->data[r][c] = 0.0f;
                        W_SEP[i]->data[r][c] = 0.0f;
                        W_TERR[i]->data[r][c] = 0.0f;
                        PGF_X[i]->data[r][c] = 0.0f;
                        PGF_Y[i]->data[r][c] = 0.0f;
                        U_MAX_PASS0[i]->data[r][c] = std::sqrt(ux[i]->data[r][c] * ux[i]->data[r][c] + uy[i]->data[r][c] * uy[i]->data[r][c]);
                    }
                });

                // Restrict terrain momentum to the near-surface boundary layer (z <= 25 m, i.e., layers 0..3)
                if (z > 25.0f) continue;

                // Build a building-wake exclusion map BWAKE for this layer
                std::shared_ptr<GeoMapf> BWAKE = ux[i]->GetCopySP0();
                ParallelOrSerialFor(0, nr, [&](int r) {
                    for (int c = 0; c < nc; c++) {
                        float bh_max = WAKE_H[i]->data[r][c];
                        for (int dr = -2; dr <= 2; dr++) {
                            int rr = std::max(0, std::min(nr - 1, r + dr));
                            for (int dc = -2; dc <= 2; dc++) {
                                int cc = std::max(0, std::min(nc - 1, c + dc));
                                bh_max = std::max(bh_max, MAXBH[i]->data[rr][cc]);
                            }
                        }
                        BWAKE->data[r][c] = bh_max;
                    }
                });

                auto sweep_bwake = [&](int r, int c, float vx, float vy) {
                    float u_mag = std::fabs(vx) + std::fabs(vy);
                    if (u_mag < 1e-6f) return;
                    float h_x = (vx > 0.0f && c > 0) ? BWAKE->data[r][c - 1] : ((vx < 0.0f && c < nc - 1) ? BWAKE->data[r][c + 1] : 0.0f);
                    float h_y = (vy > 0.0f && r > 0) ? BWAKE->data[r - 1][c] : ((vy < 0.0f && r < nr - 1) ? BWAKE->data[r + 1][c] : 0.0f);
                    float h_adv = (std::fabs(vx) * h_x + std::fabs(vy) * h_y) / u_mag;
                    if (h_adv > 0.2f) {
                        float decay = std::exp(-dx / std::max(6.0f, 15.0f * h_adv));
                        BWAKE->data[r][c] = std::max(BWAKE->data[r][c], h_adv * decay);
                    }
                };
                for (int sw = 0; sw < 2; sw++) {
                    for (int r = 0; r < nr; r++) for (int c = 0; c < nc; c++) {
                        int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((map->north() + r * map->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                        int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((map->west() + c * map->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                        float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                        if (vx > 0.0f && vy > 0.0f) sweep_bwake(r, c, vx, vy);
                    }
                    for (int r = nr - 1; r >= 0; r--) for (int c = 0; c < nc; c++) {
                        int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((map->north() + r * map->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                        int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((map->west() + c * map->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                        float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                        if (vx > 0.0f && vy <= 0.0f) sweep_bwake(r, c, vx, vy);
                    }
                    for (int r = 0; r < nr; r++) for (int c = nc - 1; c >= 0; c--) {
                        int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((map->north() + r * map->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                        int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((map->west() + c * map->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                        float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                        if (vx <= 0.0f && vy > 0.0f) sweep_bwake(r, c, vx, vy);
                    }
                    for (int r = nr - 1; r >= 0; r--) for (int c = nc - 1; c >= 0; c--) {
                        int rv = std::max(0, std::min(VEL_HIGH_X->nrRows() - 1, static_cast<int>(((map->north() + r * map->cellSizeY()) - VEL_HIGH_X->north()) / VEL_HIGH_X->cellSizeY())));
                        int cv = std::max(0, std::min(VEL_HIGH_X->nrCols() - 1, static_cast<int>(((map->west() + c * map->cellSizeX()) - VEL_HIGH_X->west()) / VEL_HIGH_X->cellSizeX())));
                        float vx = VEL_HIGH_X->data[rv][cv], vy = -VEL_HIGH_Y->data[rv][cv];
                        if (vx <= 0.0f && vy <= 0.0f) sweep_bwake(r, c, vx, vy);
                    }
                }

                // Compute W_TERR, physical separation equilibrium target U_EQ, form-drag coefficient C_FORM,
                // vertical separation displacement W_SEP, and baseline upwind convective acceleration ADV0.
                ParallelOrSerialFor(0, nr, [&](int r) {
                    for (int c = 0; c < nc; c++) {
                        int r0 = std::max(0, std::min(nr0 - 1, static_cast<int>(((map->north() + (r + 0.5) * map->cellSizeY()) - dem0->north()) / dem0->cellSizeY())));
                        int c0 = std::max(0, std::min(nc0 - 1, static_cast<int>(((map->west() + (c + 0.5) * map->cellSizeX()) - dem0->west()) / dem0->cellSizeX())));

                        float bw = BWAKE->data[r][c];
                        float w_bldg = 1.0f;
                        if (BBF[i]->data[r][c] > 0.05f || MAXBH[i]->data[r][c] > 0.1f) {
                            w_bldg = 0.0f;
                        } else if (bw > 0.2f) {
                            float z_over_h = z / bw;
                            w_bldg = std::max(0.0f, std::min(1.0f, (z_over_h - 3.5f) / 2.0f));
                        }
                        float w_terr = w_bldg * TOPO_MASK0->data[r0][c0];
                        W_TERR[i]->data[r][c] = w_terr;

                        float u0 = ux[i]->data[r][c], v0 = uy[i]->data[r][c];
                        float u0_mag = std::sqrt(u0 * u0 + v0 * v0);

                        float bub_core = BUBBLE_CORE->data[r0][c0];
                        float bub_tail = BUBBLE_TAIL->data[r0][c0];
                        float s_stag   = S_STAG->data[r0][c0];
                        float s_lee    = S_LEE->data[r0][c0];

                        // Target equilibrium velocity multiplier mu_eq from non-hydrostatic terrain physics:
                        // - Layer 0 (z <= 3 m): strong leading-edge separation bubble deceleration at crest (bub_core),
                        //   plateau boundary-layer deficit (bub_tail), windward foot stagnation (s_stag), and far-lee wake (s_lee).
                        // - Layer 1 (3 < z <= 8 m): upward streamline displacement speedup over the crest separation bubble
                        //   (+0.18 * bub_core), windward foot stagnation (-0.20 * s_stag), and leeward wake (-0.28 * s_lee).
                        // - Layer 2 (8 < z <= 15 m): mild leeward wake deficit (-0.12 * s_lee).
                        float mu_eq = 1.0f;
                        float c_form_val = 0.0f;
                        float w_sep_val = 0.0f;
                        if (z <= 3.0f) {
                            float mu_crest = 1.0f - 0.56f * bub_core - 0.20f * std::max(0.0f, bub_tail - 0.5f * bub_core);
                            float mu_stag  = 1.0f - 0.28f * s_stag;
                            float shade_c  = SHADE[i]->data[r][c];
                            float lee_extra = std::max(0.0f, 0.55f * s_lee - (1.0f - shade_c));
                            float mu_lee   = 1.0f - 0.65f * lee_extra;
                            mu_eq = std::max(0.18f, std::min({mu_crest, mu_stag, mu_lee}));
                            c_form_val = 0.14f * std::max({bub_core, 0.7f * bub_tail, s_stag, s_lee});
                            w_sep_val  = 0.35f * bub_core * u0_mag;
                        } else if (z <= 8.0f) {
                            float mu_disp = 1.0f + 0.18f * bub_core;
                            float mu_stag = 1.0f - 0.20f * s_stag;
                            float mu_lee  = 1.0f - 0.28f * s_lee;
                            mu_eq = std::max(0.35f, mu_disp * std::min(mu_stag, mu_lee));
                            c_form_val = 0.12f * std::max({bub_core, s_stag, s_lee});
                            w_sep_val  = 0.20f * bub_core * u0_mag;
                        } else if (z <= 15.0f) {
                            mu_eq = std::max(0.65f, 1.0f - 0.12f * s_lee - 0.08f * s_stag);
                            c_form_val = 0.08f * std::max(s_lee, s_stag);
                        }

                        U_EQ_X[i]->data[r][c] = mu_eq * u0;
                        U_EQ_Y[i]->data[r][c] = mu_eq * v0;
                        C_FORM[i]->data[r][c] = w_terr * c_form_val;
                        W_SEP[i]->data[r][c]  = w_terr * w_sep_val;
                        U_MAX_PASS0[i]->data[r][c] = std::max(1.06f, mu_eq + 0.05f) * u0_mag;

                        if (r > 0 && c > 0 && r < nr - 1 && c < nc - 1 && BBF[i]->data[r][c] <= 0.9f) {
                            auto solid = [&](int r2, int c2) { return BBF[i]->data[r2][c2] > 0.9f; };
                            auto nbx = [&](int r2, int c2, float self) { return solid(r2, c2) ? self : ux[i]->data[r2][c2]; };
                            auto nby = [&](int r2, int c2, float self) { return solid(r2, c2) ? self : uy[i]->data[r2][c2]; };
                            float u0e = nbx(r, c + 1, u0), u0w = nbx(r, c - 1, u0);
                            float u0n = nbx(r - 1, c, u0), u0s = nbx(r + 1, c, u0);
                            float v0e = nby(r, c + 1, v0), v0w = nby(r, c - 1, v0);
                            float v0n = nby(r - 1, c, v0), v0s = nby(r + 1, c, v0);
                            float du0dx = u0 > 0.0f ? (u0 - u0w) / dx : (u0e - u0) / dx;
                            float dv0dx = u0 > 0.0f ? (v0 - v0w) / dx : (v0e - v0) / dx;
                            float du0dy = v0 > 0.0f ? (u0 - u0s) / dx : (u0n - u0) / dx;
                            float dv0dy = v0 > 0.0f ? (v0 - v0s) / dx : (v0n - v0) / dx;
                            float adv0_x = u0 * du0dx + v0 * du0dy;
                            float adv0_y = u0 * dv0dx + v0 * dv0dy;
                            // Non-hydrostatic pressure gradient force PGF_0: balances baseline advection plus
                            // adverse/favorable pressure gradient driving flow toward the separation equilibrium U_EQ.
                            const float inv_L_pgf = 1.0f / 8.0f; // [1/m] characteristic non-hydrostatic pressure scale
                            PGF_X[i]->data[r][c] = adv0_x + w_terr * u0_mag * inv_L_pgf * (U_EQ_X[i]->data[r][c] - u0);
                            PGF_Y[i]->data[r][c] = adv0_y + w_terr * u0_mag * inv_L_pgf * (U_EQ_Y[i]->data[r][c] - v0);
                        }
                    }
                });
            }
        } else {
            // SIMPLE pressure-gradient update from the incremental Poisson projection potential delta_phi:
            // Uses accumulated pseudo-time DT_ACC advanced during the preceding inner momentum sweep.
            const float alpha_p = 0.08f;
            for (int i = 0; i < nL; i++) {
                if (layers_z[i] > 25.0f) continue;
                GeoMapf* map = ux[i].get();
                const int nr = map->nrRows(), nc = map->nrCols();
                ParallelOrSerialFor(0, nr, [&](int r) {
                    for (int c = 0; c < nc; c++) {
                        float w_terr = W_TERR[i]->data[r][c];
                        if (w_terr <= 1e-3f) continue;
                        float dt_char = std::max(0.25f, DT_ACC[i]->data[r][c]);
                        DT_ACC[i]->data[r][c] = 0.0f;
                        float du_proj = ux[i]->data[r][c] - UX_PRE_PROJ[i]->data[r][c];
                        float dv_proj = uy[i]->data[r][c] - UY_PRE_PROJ[i]->data[r][c];
                        PGF_X[i]->data[r][c] += alpha_p * w_terr * (du_proj / dt_char);
                        PGF_Y[i]->data[r][c] += alpha_p * w_terr * (dv_proj / dt_char);
                    }
                });
            }
        }

        std::vector<std::shared_ptr<GeoMapf>> UXN, UYN;
        for (int i = 0; i < nL; i++) {
            UXN.push_back(ux[i]->GetCopySP0()); UYN.push_back(ux[i]->GetCopySP0());
        }
        for (int it = 0; it < n_mom_inner; it++) {
            for (int i = 0; i < nL; i++) {
                if (layers_z[i] > 25.0f) continue;
                GeoMapf* map = ux[i].get();
                const int nr = map->nrRows(), nc = map->nrCols();
                const float dx = layers_dx[i];
                const float dx_eff = std::max(dx, 1.0f); // Resolution-independent physical advection step scale
                const float z = std::max(0.5f, layers_z[i]);
                const float dz_up = (i + 1 < nL) ? std::max(0.5f, layers_z[i + 1] - layers_z[i]) : std::max(0.5f, layers_dz[i]);
                const float dz_dn = (i > 0) ? std::max(0.5f, layers_z[i] - layers_z[i - 1]) : z;
                ParallelOrSerialFor(0, nr, [&](int r) {
                    for (int c = 0; c < nc; c++) {
                        float u = ux[i]->data[r][c], v = uy[i]->data[r][c];
                        UXN[i]->data[r][c] = u; UYN[i]->data[r][c] = v;
                        if (r == 0 || c == 0 || r == nr - 1 || c == nc - 1) continue; // lateral boundaries fixed
                        if (BBF[i]->data[r][c] > 0.9f) continue;                      // solid
                        float w_terr = W_TERR[i]->data[r][c];
                        if (w_terr <= 1e-3f) continue;                                // skip inside building wakes & flat ground

                        auto solid = [&](int r2, int c2) { return BBF[i]->data[r2][c2] > 0.9f; };
                        auto nbx = [&](int r2, int c2, float self) { return solid(r2, c2) ? self : ux[i]->data[r2][c2]; };
                        auto nby = [&](int r2, int c2, float self) { return solid(r2, c2) ? self : uy[i]->data[r2][c2]; };
                        float ue = nbx(r, c + 1, u), uw = nbx(r, c - 1, u);
                        float un = nbx(r - 1, c, u), us = nbx(r + 1, c, u);
                        float ve = nby(r, c + 1, v), vw = nby(r, c - 1, v);
                        float vn = nby(r - 1, c, v), vs = nby(r + 1, c, v);
                        // first-order upwind advection (y is north-positive, row r-1 = north)
                        float dudx = u > 0.0f ? (u - uw) / dx_eff : (ue - u) / dx_eff;
                        float dvdx = u > 0.0f ? (v - vw) / dx_eff : (ve - v) / dx_eff;
                        float dudy = v > 0.0f ? (u - us) / dx_eff : (un - u) / dx_eff;
                        float dvdy = v > 0.0f ? (v - vs) / dx_eff : (vn - v) / dx_eff;
                        float adv_u = u * dudx + v * dudy;
                        float adv_v = u * dvdx + v * dvdy;
                        // terrain pressure gradient force (updated by SIMPLE outer loop)
                        float dBdx = PGF_X[i]->data[r][c];
                        float dBdy = PGF_Y[i]->data[r][c];
                        // eddy viscosity nu = kappa * u* * z, u* from the log law with local roughness
                        float Umag = std::sqrt(u * u + v * v);
                        float z0 = std::max(0.0002f, RL[i]->data[r][c]);
                        float lnz = std::max(1.0f, std::log(std::max(z, 1.5f * z0) / z0));
                        float ustar = kap * Umag / lnz;
                        float nu = std::min(nu_max, kap * ustar * z);

                        // Apply viscous diffusion & form drag relative to the local equilibrium velocity U_EQ
                        float ueq_c = U_EQ_X[i]->data[r][c], veq_c = U_EQ_Y[i]->data[r][c];
                        float du_c = u - ueq_c, dv_c = v - veq_c;
                        auto nbx_eq = [&](int r2, int c2, float self) { return solid(r2, c2) ? self : U_EQ_X[i]->data[r2][c2]; };
                        auto nby_eq = [&](int r2, int c2, float self) { return solid(r2, c2) ? self : U_EQ_Y[i]->data[r2][c2]; };
                        float du_e = ue - nbx_eq(r, c + 1, ueq_c), du_w = uw - nbx_eq(r, c - 1, ueq_c);
                        float du_n = un - nbx_eq(r - 1, c, ueq_c), du_s = us - nbx_eq(r + 1, c, ueq_c);
                        float dv_e = ve - nby_eq(r, c + 1, veq_c), dv_w = vw - nby_eq(r, c - 1, veq_c);
                        float dv_n = vn - nby_eq(r - 1, c, veq_c), dv_s = vs - nby_eq(r + 1, c, veq_c);

                        float uu = (i + 1 < nL) ? getvoxelmasked(ux, i, r, c, i + 1, r, c) : u;
                        float vu = (i + 1 < nL) ? getvoxelmasked(uy, i, r, c, i + 1, r, c) : v;
                        float ud = (i > 0) ? getvoxelmasked(ux, i, r, c, i - 1, r, c) : u;
                        float vd = (i > 0) ? getvoxelmasked(uy, i, r, c, i - 1, r, c) : v;
                        float uequ = (i + 1 < nL) ? getvoxelmasked(U_EQ_X, i, r, c, i + 1, r, c) : ueq_c;
                        float vequ = (i + 1 < nL) ? getvoxelmasked(U_EQ_Y, i, r, c, i + 1, r, c) : veq_c;
                        float ueqd = (i > 0) ? getvoxelmasked(U_EQ_X, i, r, c, i - 1, r, c) : ueq_c;
                        float veqd = (i > 0) ? getvoxelmasked(U_EQ_Y, i, r, c, i - 1, r, c) : veq_c;
                        float du_u = (i + 1 < nL && getvoxelmasked(BBF, i, r, c, i + 1, r, c) > 0.9f) ? du_c : (uu - uequ);
                        float dv_u = (i + 1 < nL && getvoxelmasked(BBF, i, r, c, i + 1, r, c) > 0.9f) ? dv_c : (vu - vequ);
                        float du_d = (i > 0 && getvoxelmasked(BBF, i, r, c, i - 1, r, c) > 0.9f) ? du_c : (ud - ueqd);
                        float dv_d = (i > 0 && getvoxelmasked(BBF, i, r, c, i - 1, r, c) > 0.9f) ? dv_c : (vd - veqd);

                        float lap_u_h = (du_e + du_w + du_n + du_s - 4.0f * du_c) / (dx_eff * dx_eff);
                        float lap_v_h = (dv_e + dv_w + dv_n + dv_s - 4.0f * dv_c) / (dx_eff * dx_eff);
                        float dzm = 0.5f * (dz_up + dz_dn);
                        float lap_u_z = ((du_u - du_c) / dz_up - (i > 0 ? (du_c - du_d) / dz_dn : 0.0f)) / dzm;
                        float lap_v_z = ((dv_u - dv_c) / dz_up - (i > 0 ? (dv_c - dv_d) / dz_dn : 0.0f)) / dzm;

                        // Upward separation velocity advection (-w_sep * d(du)/dz) + separation/roughness form drag
                        float w_sep = W_SEP[i]->data[r][c];
                        float vadv_u = (i > 0 && w_sep > 0.0f) ? (w_sep * (du_c - du_d) / dz_dn) : 0.0f;
                        float vadv_v = (i > 0 && w_sep > 0.0f) ? (w_sep * (dv_c - dv_d) / dz_dn) : 0.0f;

                        float c_form = C_FORM[i]->data[r][c];
                        float drag_coef = c_form * Umag;
                        if (i == 0) {
                            float Cd = (kap / lnz) * (kap / lnz);
                            drag_coef += Cd * Umag / std::max(0.5f, layers_dz[0]);
                        }

                        float rhs_u = -adv_u - vadv_u + dBdx + nu * (lap_u_h + lap_u_z) - drag_coef * du_c;
                        float rhs_v = -adv_v - vadv_v + dBdy + nu * (lap_v_h + lap_v_z) - drag_coef * dv_c;
                        // local pseudo-time step for stability (scaled with dx_eff for resolution invariance)
                        float inv_dt = (std::fabs(u) + std::fabs(v)) / dx_eff + w_sep / dz_dn + nu * (4.0f / (dx_eff * dx_eff) + 2.0f / (dz_up * dz_dn)) + drag_coef + 1e-6f;
                        float dt = (w_terr * cfl_mom) / inv_dt;
                        DT_ACC[i]->data[r][c] += dt;
                        float un_new = u + dt * rhs_u, vn_new = v + dt * rhs_v;
                        // Enforce neighborhood speed ceiling
                        float u_new_mag = std::sqrt(un_new * un_new + vn_new * vn_new);
                        float u_cap = U_MAX_PASS0[i]->data[r][c];
                        if (u_new_mag > u_cap && u_new_mag > 1e-6f) {
                            float sc = u_cap / u_new_mag;
                            un_new *= sc;
                            vn_new *= sc;
                        }
                        if (std::isfinite(un_new) && std::isfinite(vn_new)) { UXN[i]->data[r][c] = un_new; UYN[i]->data[r][c] = vn_new; }
                    }
                });
            }
            // Jacobi update across active layers simultaneously using ParallelOrSerialFor (C3)
            for (int i = 0; i < nL; i++) {
                if (layers_z[i] > 25.0f) continue;
                const int nr = ux[i]->nrRows(), nc = ux[i]->nrCols();
                ParallelOrSerialFor(0, nr, [&](int r) {
                    for (int c = 0; c < nc; c++) {
                        ux[i]->data[r][c] = UXN[i]->data[r][c];
                        uy[i]->data[r][c] = UYN[i]->data[r][c];
                    }
                });
            }
        }
        // Set ux_initial/uy_initial to ONLY the momentum velocity change (du_mom, dv_mom) for the next
        // pass's incremental Poisson projection (nabla^2(delta_phi) = div(du_mom, dv_mom, 0)),
        // and store UX_PRE_PROJ/UY_PRE_PROJ to extract -grad(delta_phi) after the projection.
        for (int i = 0; i < nL; i++) {
            GeoMapf* map = ux[i].get();
            ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
                for (int c = 0; c < map->nrCols(); c++) {
                    UX_PRE_PROJ[i]->data[r][c] = ux[i]->data[r][c];
                    UY_PRE_PROJ[i]->data[r][c] = uy[i]->data[r][c];
                    if (BBF[i]->data[r][c] > 0.9f || layers_z[i] > 25.0f) {
                        ux_initial[i]->data[r][c] = 0.0f;
                        uy_initial[i]->data[r][c] = 0.0f;
                        uz_initial[i]->data[r][c] = 0.0f;
                        continue;
                    }
                    float du = ux[i]->data[r][c] - UX_PRE_MOM[i]->data[r][c];
                    float dv = uy[i]->data[r][c] - UY_PRE_MOM[i]->data[r][c];
                    ux_initial[i]->data[r][c] = du;
                    uy_initial[i]->data[r][c] = dv;
                    uz_initial[i]->data[r][c] = 0.0f;
                }
            });
        }
        if (proj_pass == n_simple_outer - 1) {
            std::cout << "SIMPLE momentum relaxation complete (" << n_simple_outer << " passes x " << n_mom_inner << " iters)" << std::endl;
        }
    }
    } // end MOMENTUM-SIMPLE pass loop

    // Turbulence (TKE) Production, Propagation, and Dissipation
    // This is done after the main velocity field is calculated.

    // 1. TKE Production
    // Turbulence is primarily produced by shear and interaction with surface roughness.
    // Here, we'll use a simplified production model where TKE is generated based on
    // the local roughness length and the square of the wind speed.
    const float C_mu = 0.09f; // Empirical constant for TKE production

    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = TKE[i].get();
        ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
            for (int c = 0; c < map->nrCols(); c++) {
                // --- TKE Production from Shear ---
                // TKE_prod = l^2 * (dU/dz)^2, where l is mixing length and dU/dz is shear.

                // 1. Calculate vertical wind shear (dU/dz)
                float vel_mag_up = 0.0f;
                if (i < static_cast<int>(layers_z.size()) - 1) {
                    float ux_up = getvoxelmasked(ux, i, r, c, i + 1, r, c);
                    float uy_up = getvoxelmasked(uy, i, r, c, i + 1, r, c);
                    vel_mag_up = std::sqrt(ux_up * ux_up + uy_up * uy_up);
                }

                float vel_mag_current = std::sqrt(ux[i]->data[r][c] * ux[i]->data[r][c] + uy[i]->data[r][c] * uy[i]->data[r][c]);
                float delta_U = std::fabs(vel_mag_up - vel_mag_current);
                float delta_Z = (i < static_cast<int>(layers_z.size()) - 1) ? (layers_z[i+1] - layers_z[i]) : layers_dz[i];
                float shear = delta_U / std::max(1e-3f, delta_Z);

                // 2. Calculate mixing length (l)
                // l = k * z in the surface layer, where k is Von Karman constant.
                // We cap it to avoid excessive values high up.
                float z_eff = layers_z[i]; // Effective height for this layer
                float mixing_length = von_karman_constant * z_eff;

                // 3. Calculate TKE production
                // The formula is C_mu * l^2 * (dU/dz)^2, which is dimensionally correct (m^2/s^2).
                float tke_prod = C_mu * mixing_length * mixing_length * shear * shear;
                // Free-shear Kelvin-Helmholtz TKE production in separated escarpment crest & lee wakes
                if (i <= 1 && vel_mag_up > 1.25f * vel_mag_current) {
                    float dv_sep = vel_mag_up - vel_mag_current;
                    float tke_kh = 0.16f * dv_sep * dv_sep;
                    if (std::isfinite(tke_kh)) tke_prod = std::max(tke_prod, tke_kh);
                }
                // IMPROV-3: surface-layer TKE from friction velocity, k = u*^2 / sqrt(C_mu), u* = kappa |U| / ln(z/z0),
                // faded out over the lowest ~200 m (surface layer). Shear production above is kept as a lower bound.
                {
                    float z0_k = std::max(0.0002f, RL[i]->data[r][c]);
                    float z_k = std::max(z_eff, 1.5f * z0_k);
                    float ustar = von_karman_constant * vel_mag_current / std::max(0.1f, std::log(z_k / z0_k));
                    float fade = std::max(0.0f, 1.0f - z_eff / 200.0f);
                    float tke_surf = fade * ustar * ustar / std::sqrt(C_mu);
                    if (std::isfinite(tke_surf)) tke_prod = std::max(tke_prod, tke_surf);
                }
                TKE[i]->data[r][c] = tke_prod;
            }
        });
    }

    // 2. TKE Propagation and Dissipation (Sweep)
    // Similar to the shadow sweep, we advect and decay TKE downstream, driven by the calculated wind field.
    for (int iter = 0; iter < n_iters_turb; iter++) {
        for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
            GeoMapf* map = TKE[i].get();
            float dx = layers_dx[i];

            auto do_tke_progress = [&](int r, int c) {
                float vx = ux[i]->data[r][c];
                float vy = -uy[i]->data[r][c]; // FW-R1: row-direction velocity for the row-indexed sweep

                // Get upstream TKE values from lateral and vertical neighbors
                float tke_up_x = vx > 0.0f ? getvoxelmasked(TKE, i, r, c, i, r, c - 1) : getvoxelmasked(TKE, i, r, c, i, r, c + 1);
                float tke_up_y = vy > 0.0f ? getvoxelmasked(TKE, i, r, c, i, r - 1, c) : getvoxelmasked(TKE, i, r, c, i, r + 1, c);
                float tke_up_z = getvoxelmaskedzerob(TKE, i, r, c, i - 1, r, c); // Turbulence generally comes from below

                // Weighted average of upstream TKE based on wind direction
                float total_vel = std::fabs(vx) + std::fabs(vy);
                if (total_vel < 1e-6f) {
                    return; // Skip advection if velocity is zero to prevent division by zero
                }
                float tke_advected = (std::fabs(vx) * tke_up_x + std::fabs(vy) * tke_up_y) / std::max(1e-6f, total_vel);

                // Add vertical contribution (mixing from below)
                float vert_mix_factor = 0.1f;
                tke_advected = (1.0f - vert_mix_factor) * tke_advected + vert_mix_factor * tke_up_z;

                // Dissipation: TKE decays over distance. Use a similar exponential decay as the wake.
                float decay_factor = std::exp(-wake_diffusion_rate * dx * 0.5f); // Use a slightly different rate for TKE
                float tke_new = tke_advected * decay_factor;

                // The current cell's TKE is the max of its own production and the advected/dissipated TKE from upstream.
                TKE[i]->data[r][c] = std::max(TKE[i]->data[r][c], tke_new);
            };

            // Perform sweeps in all 4 quadrants
            for (int r_s = 0; r_s < map->nrRows(); r_s++) { // Top-left to bottom-right
                for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                    if (ux[i]->data[r_s][c_s] > 0.0f && -uy[i]->data[r_s][c_s] > 0.0f) do_tke_progress(r_s, c_s);
                }
            }
            for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) { // Bottom-left to top-right
                for (int c_s = 0; c_s < map->nrCols(); c_s++) {
                    if (ux[i]->data[r_s][c_s] > 0.0f && -uy[i]->data[r_s][c_s] < 0.0f) do_tke_progress(r_s, c_s);
                }
            }
            for (int r_s = 0; r_s < map->nrRows(); r_s++) { // Top-right to bottom-left
                for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                    if (ux[i]->data[r_s][c_s] < 0.0f && -uy[i]->data[r_s][c_s] > 0.0f) do_tke_progress(r_s, c_s);
                }
            }
            for (int r_s = map->nrRows() - 1; r_s > -1; r_s--) { // Bottom-right to top-left
                for (int c_s = map->nrCols() - 1; c_s > -1; c_s--) {
                    if (ux[i]->data[r_s][c_s] < 0.0f && -uy[i]->data[r_s][c_s] < 0.0f) do_tke_progress(r_s, c_s);
                }
            }
        }
    }

     // 7. Estimate Dynamic Pressure
     // From Bernoulli's principle, dynamic pressure P = 0.5 * rho * |U|^2
     // We assume rho (air density) is constant, so we calculate P/rho.
     float rho_air = 1.225f; // Standard air density at sea level, kg/m^3
     out_P.clear();
     for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
         GeoMapf* map = ux[i].get();
         out_P.push_back(map->GetCopySP0());
         ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
             for (int c = 0; c < map->nrCols(); c++) {
                 float vel_x = ux[i]->data[r][c];
                 float vel_y = uy[i]->data[r][c];
                 float vel_z = uz[i]->data[r][c];
                 float vel_sq = vel_x * vel_x + vel_y * vel_y + vel_z * vel_z;
                 out_P[i]->data[r][c] = 0.5f * rho_air * vel_sq;
             }
         });
     }


    // 8. Estimate Wind Gusts from TKE
    // Gust speed = Mean speed + n * sigma, where sigma is the std dev of velocity fluctuations.
    // TKE = 0.5 * (sigma_u^2 + sigma_v^2 + sigma_w^2). Assuming isotropic turbulence, TKE ~= 1.5 * sigma_u^2.
    // So, sigma_u ~= sqrt(TKE / 1.5). We'll use a gust factor of ~2-3.
    out_gust.clear();
    for (int i = 0; i < static_cast<int>(layers_z.size()); i++) {
        GeoMapf* map = ux[i].get();
        out_gust.push_back(map->GetCopySP0());
        ParallelOrSerialFor(0, map->nrRows(), [&](int r) {
            for (int c = 0; c < map->nrCols(); c++) {
                float mean_vel_mag = std::sqrt(ux[i]->data[r][c] * ux[i]->data[r][c] + uy[i]->data[r][c] * uy[i]->data[r][c] + uz[i]->data[r][c] * uz[i]->data[r][c]);
                float tke_val = TKE[i]->data[r][c];
                float sigma = std::sqrt(std::max(0.0f, tke_val / 1.5f));
                float gust_addition = 2.5f * sigma; // Gust factor of 2.5
                out_gust[i]->data[r][c] = mean_vel_mag + gust_addition;
            }
        });
    }




     // MULTIGRID: hand this level's potential to the finer level (coarse levels run without momentum passes,
     // so PSI here is the potential of the mass-consistent solve)
     if (psi_out != nullptr) {
         psi_out->clear();
         for (int i = 0; i < static_cast<int>(PSI.size()); i++) psi_out->push_back(std::shared_ptr<GeoMapf>(PSI[i]->GetCopy()));
     }

     //and output the final grids
     out_velx.clear();
     out_vely.clear();
     out_velz.clear();
     for(int i = 0; i < static_cast<int>(layers_z.size()); i++)
     {
         out_velx.push_back(ux[i]);
         out_vely.push_back(uy[i]);
         out_velz.push_back(uz[i]);
     }

     return 0;

}



#endif