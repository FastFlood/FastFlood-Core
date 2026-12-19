#ifndef FSMODELINPUT_H
#define FSMODELINPUT_H


#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../util/stringutil.h"
#include <memory>
#include "globalffdataconstants.h"
#include "shape/shapefile.h"

struct FSInputs
{
    std::shared_ptr<GeoMapf> DEM = nullptr;
    std::shared_ptr<GeoMapf> DEMNOSHAPES = nullptr;
    std::shared_ptr<GeoMapf> RAIN = nullptr;
    std::shared_ptr<GeoMapf> INFILTRATION = nullptr;
    std::shared_ptr<GeoMapf> KSATORG = nullptr;
    std::shared_ptr<GeoMapf> THETAS = nullptr;
    std::shared_ptr<GeoMapf> SOILCLAY = nullptr;
    std::shared_ptr<GeoMapf> SOILSILT = nullptr;
    std::shared_ptr<GeoMapf> SOILSAND = nullptr;
    std::shared_ptr<GeoMapf> SOILORGANIC = nullptr;
    std::shared_ptr<GeoMapf> SOILGRAVEL = nullptr;
    std::shared_ptr<GeoMapf> LU = nullptr;
    std::shared_ptr<GeoMapf> MANNING = nullptr;
    std::shared_ptr<GeoMapf> SM = nullptr;
    std::shared_ptr<GeoMapf> FLOOD_WH = nullptr;
    std::shared_ptr<GeoMapf> SOURCES_SH = nullptr;
    std::shared_ptr<GeoMapf> SOURCES_FH = nullptr;
    std::shared_ptr<GeoMapf> SOURCES_SIFA = nullptr;
    std::shared_ptr<GeoMapf> SOURCES_SDENS = nullptr;
    std::shared_ptr<GeoMapf> SOURCES_SRS = nullptr;

    // Landslide specific maps
    std::shared_ptr<GeoMapf> COH = nullptr;
    std::shared_ptr<GeoMapf> IFA = nullptr;
    std::shared_ptr<GeoMapf> BFA = nullptr;
    std::shared_ptr<GeoMapf> DENS = nullptr;
    std::shared_ptr<GeoMapf> THETA = nullptr;
    std::shared_ptr<GeoMapf> PGA = nullptr;
    std::shared_ptr<GeoMapf> SD = nullptr;
    std::shared_ptr<GeoMapf> FORCED_SD = nullptr;
    std::shared_ptr<GeoMapf> LSSUS = nullptr;

    std::shared_ptr<ShapeFile> SD_ADAPT = nullptr;
    std::shared_ptr<ShapeFile> SD_ADAPT_ADD = nullptr;

    // Scalar values (used when map is not supplied)
    double val_coh = 10.0;
    double val_ifa = 0.5;
    double val_bfa = 0.16;  // radians (about 9.2 degrees)
    double val_dens = 2000.0;
    double val_man = 0.1;      // Manning roughness of the runout without -man or land use (s/m^(1/3))
    double val_theta = 0.3;
    double val_pga = 0.0;
    double val_sd = 1.0;

    // Multipliers for rapid calibration
    double mult_coh = 1.0;
    double mult_ifa = 1.0;
    double mult_sd = 1.0;
    //the depth that can fail as a multiple of the regional soil depth of the rapid calibration (SoilGrids)
    double ref_sd_scale = 3.0;
    double mult_bfa = 1.0;
    double mult_sus = 1.0;

    //runout: apparent friction from the volume and drop of the landslides (see GetRunoutApparentFriction), used when no basal
    //friction angle is given (or bfa auto)
    bool bfa_auto = true;
    //runout: number of pulses, each over the terrain with the deposits of the earlier ones (see FSCallModel)
    int runout_pulses = 3;
    //runout: turbulent friction coefficient of the Voellmy rheology with the apparent friction (m/s2)
    float runout_xi = 500.0f;
    //runout: depressions less deep than this (m) do not capture material
    float runout_pit_depth = 0.5f;
    //runout: number of steps that spread the deposits over the flow (reach about the square root, in cells)
    int runout_spread_iters = 64;
    float runout_packing = 0.6f;      // see FSRunoutInputs::packing


    double sus_mult = 0.025;  //this is internal only

    std::string ff_input_out_dir = "";
    std::string ff_input_token = "";

    bool do_initial_stability = false;
    bool do_arcsoildepth = false;
    bool do_arcstability = false;
    bool do_arcrunout = false;

    bool do_darcsoildepth = false;
    bool do_darcstability = false;
    bool do_darcrunout = false;

    bool do_soildepth = false;
    bool do_stability = false;
    bool do_runout = false;
    bool do_erosion = false;
    bool do_depressions = true;
    bool do_cal_runout = false;
    bool do_cal_fos = false;
    bool do_seismic = false;

    bool usehydro = false;
    float rain = 0.0f;
    float shape = 1.0f;
    float duration = 24.0;

    float val_arcsd = 0.0;
    float val_arcst = 0.05;
    float val_arcru = 0.0;
    std::shared_ptr<GeoMapf> ARCSD = nullptr;
    std::shared_ptr<GeoMapf> ARCST = nullptr;
    std::shared_ptr<GeoMapf> ARCRU = nullptr;

    std::shared_ptr<GeoMapf> fs_ret_FH = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_SD = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_VX = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_VY = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_DEP = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_FOS = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_FAILURE = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_HMAX = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_VMAX = nullptr;
    std::shared_ptr<GeoMapf> fs_ret_EROSION = nullptr;

    FSInputs()
    {

    }
    // Copy constructor
    FSInputs(const FSInputs& other) {
        *this = other;
    }

    // Assignment operator
    FSInputs& operator=(const FSInputs& other) {
        if (this == &other) return *this;

        DEM = other.DEM ? std::make_shared<GeoMapf>(*other.DEM) : nullptr;
        DEMNOSHAPES = other.DEMNOSHAPES ? std::make_shared<GeoMapf>(*other.DEMNOSHAPES) : nullptr;
        RAIN = other.RAIN ? std::make_shared<GeoMapf>(*other.RAIN) : nullptr;
        MANNING = other.MANNING ? std::make_shared<GeoMapf>(*other.MANNING) : nullptr;
        INFILTRATION = other.INFILTRATION ? std::make_shared<GeoMapf>(*other.INFILTRATION) : nullptr;
        KSATORG = other.KSATORG ? std::make_shared<GeoMapf>(*other.KSATORG) : nullptr;
        THETAS = other.THETAS ? std::make_shared<GeoMapf>(*other.THETAS) : nullptr;
        SOILCLAY = other.SOILCLAY ? std::make_shared<GeoMapf>(*other.SOILCLAY) : nullptr;
        SOILSILT = other.SOILSILT ? std::make_shared<GeoMapf>(*other.SOILSILT) : nullptr;
        SOILSAND = other.SOILSAND ? std::make_shared<GeoMapf>(*other.SOILSAND) : nullptr;
        SOILORGANIC = other.SOILORGANIC ? std::make_shared<GeoMapf>(*other.SOILORGANIC) : nullptr;
        SOILGRAVEL = other.SOILGRAVEL ? std::make_shared<GeoMapf>(*other.SOILGRAVEL) : nullptr;
        LU = other.LU ? std::make_shared<GeoMapf>(*other.LU) : nullptr;
        SM = other.SM ? std::make_shared<GeoMapf>(*other.SM) : nullptr;
        FLOOD_WH = other.FLOOD_WH ? std::make_shared<GeoMapf>(*other.FLOOD_WH) : nullptr;
        SOURCES_SH = other.SOURCES_SH ? std::make_shared<GeoMapf>(*other.SOURCES_SH) : nullptr;
        SOURCES_FH = other.SOURCES_FH ? std::make_shared<GeoMapf>(*other.SOURCES_FH) : nullptr;
        SOURCES_SIFA = other.SOURCES_SIFA ? std::make_shared<GeoMapf>(*other.SOURCES_SIFA) : nullptr;
        SOURCES_SDENS = other.SOURCES_SDENS ? std::make_shared<GeoMapf>(*other.SOURCES_SDENS) : nullptr;
        SOURCES_SRS = other.SOURCES_SRS ? std::make_shared<GeoMapf>(*other.SOURCES_SRS) : nullptr;
        fs_ret_FH = other.fs_ret_FH ? std::make_shared<GeoMapf>(*other.fs_ret_FH) : nullptr;
        fs_ret_SD = other.fs_ret_SD ? std::make_shared<GeoMapf>(*other.fs_ret_SD) : nullptr;
        fs_ret_VX = other.fs_ret_VX ? std::make_shared<GeoMapf>(*other.fs_ret_VX) : nullptr;
        fs_ret_VY = other.fs_ret_VY ? std::make_shared<GeoMapf>(*other.fs_ret_VY) : nullptr;
        fs_ret_DEP = other.fs_ret_DEP ? std::make_shared<GeoMapf>(*other.fs_ret_DEP) : nullptr;
        fs_ret_FOS = other.fs_ret_FOS ? std::make_shared<GeoMapf>(*other.fs_ret_FOS) : nullptr;
        fs_ret_FAILURE = other.fs_ret_FAILURE ? std::make_shared<GeoMapf>(*other.fs_ret_FAILURE) : nullptr;
        fs_ret_HMAX = other.fs_ret_HMAX ? std::make_shared<GeoMapf>(*other.fs_ret_HMAX) : nullptr;
        fs_ret_VMAX = other.fs_ret_VMAX ? std::make_shared<GeoMapf>(*other.fs_ret_VMAX) : nullptr;
        fs_ret_EROSION = other.fs_ret_EROSION ? std::make_shared<GeoMapf>(*other.fs_ret_EROSION) : nullptr;

        COH = other.COH ? std::make_shared<GeoMapf>(*other.COH) : nullptr;
        IFA = other.IFA ? std::make_shared<GeoMapf>(*other.IFA) : nullptr;
        BFA = other.BFA ? std::make_shared<GeoMapf>(*other.BFA) : nullptr;
        DENS = other.DENS ? std::make_shared<GeoMapf>(*other.DENS) : nullptr;
        THETA = other.THETA ? std::make_shared<GeoMapf>(*other.THETA) : nullptr;
        PGA = other.PGA ? std::make_shared<GeoMapf>(*other.PGA) : nullptr;
        SD = other.SD ? std::make_shared<GeoMapf>(*other.SD) : nullptr;
        FORCED_SD = other.FORCED_SD ? std::make_shared<GeoMapf>(*other.FORCED_SD) : nullptr;
        LSSUS = other.LSSUS ? std::make_shared<GeoMapf>(*other.LSSUS) : nullptr;

        SD_ADAPT = other.SD_ADAPT ? std::shared_ptr<ShapeFile>(new ShapeFile(*other.SD_ADAPT)) : nullptr;
        SD_ADAPT_ADD = other.SD_ADAPT_ADD ? std::shared_ptr<ShapeFile>(new ShapeFile(*other.SD_ADAPT_ADD)) : nullptr;

        ARCSD = other.ARCSD ? std::make_shared<GeoMapf>(*other.ARCSD) : nullptr;
        ARCST = other.ARCST ? std::make_shared<GeoMapf>(*other.ARCST) : nullptr;
        ARCRU = other.ARCRU ? std::make_shared<GeoMapf>(*other.ARCRU) : nullptr;

        ff_input_out_dir = other.ff_input_out_dir;
        ff_input_token = other.ff_input_token;
        val_arcsd = other.val_arcsd;
        val_arcst = other.val_arcst;
        val_arcru = other.val_arcru;
        val_coh = other.val_coh;
        val_ifa = other.val_ifa;
        val_bfa = other.val_bfa;
        val_dens = other.val_dens;
        val_man = other.val_man;
        val_theta = other.val_theta;
        val_pga = other.val_pga;
        val_sd = other.val_sd;
        mult_coh = other.mult_coh;
        mult_ifa = other.mult_ifa;
        mult_sd = other.mult_sd;
        ref_sd_scale = other.ref_sd_scale;
        mult_bfa = other.mult_bfa;
        bfa_auto = other.bfa_auto;
        runout_pulses = other.runout_pulses;
        runout_xi = other.runout_xi;
        runout_pit_depth = other.runout_pit_depth;
        runout_spread_iters = other.runout_spread_iters;
        runout_packing = other.runout_packing;

        do_soildepth = other.do_soildepth;
        do_stability = other.do_stability;
        do_runout = other.do_runout;
        do_erosion = other.do_erosion;
        do_cal_runout = other.do_cal_runout;
        do_cal_fos = other.do_cal_fos;

        do_initial_stability = other.do_initial_stability;
        mult_sus = other.mult_sus;

        sus_mult = other.sus_mult;
        do_depressions = other.do_depressions;
        usehydro = other.usehydro;
        rain = other.rain;
        shape = other.shape;
        duration = other.duration;
        do_seismic  = other.do_seismic;


        return *this;

    }
};



#endif // FSMODELINPUT_H
