#ifndef CLIMODELINPUTS_H
#define CLIMODELINPUTS_H

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../util/stringutil.h"
#include <memory>
#include <algorithm>
#include <cmath>
#include "globalffdataconstants.h"
#include "../model/fastflood/fastfloodoptions.h"

typedef struct BoundaryCondition
{
    double lat = 0.0;
    double lng = 0.0;
    int r = -1;
    int c = -1;
    double drainage_area = 0;
    double discharge = 0;
    double factor_block = 1.0;
    double rain_added = 0.0;   // what FFPrepFinalize added to the rain map at (r,c) for this discharge (mm/h)
} BoundaryCondition;

typedef struct FFInputs
{
    // the settings of the model of this run (-man_cscprof, -backwater, ...: ffprepoptions.h), shared by the copies of
    // the inputs that the run makes (calibration, process feeds)
    std::shared_ptr<FastFloodOptions> ff_options = std::make_shared<FastFloodOptions>();
    // the hydrology of the run over the area (applyhydrology.h): mean depths in mm over the duration; with the results
    // of the model the water balance of the run (ffwaterbalance.h)
    struct Hydrology
    {
        bool set = false;
        double rain_mm = 0.0, infiltration_mm = 0.0, runoff_mm = 0.0, recharge_mm = 0.0, drainage_mm = 0.0;
        double area_km2 = 0.0, saturated_pct = -1.0;
    } hydrology;


    std::shared_ptr<GeoMapf> DEM = nullptr;
    std::shared_ptr<GeoMapf> RAIN = nullptr;
    std::shared_ptr<GeoMapf> MANNING = nullptr;
    std::shared_ptr<GeoMapf> INFILTRATION = nullptr;
    std::shared_ptr<GeoMapf> SWDCAP = nullptr;
    std::shared_ptr<GeoMapf> THETAS = nullptr;
    std::shared_ptr<GeoMapf> SOILCLAY = nullptr;
    std::shared_ptr<GeoMapf> SOILSILT = nullptr;
    std::shared_ptr<GeoMapf> SOILSAND = nullptr;
    std::shared_ptr<GeoMapf> SOILORGANIC = nullptr;
    std::shared_ptr<GeoMapf> SOILGRAVEL = nullptr;
    std::shared_ptr<GeoMapf> LU = nullptr;
    std::shared_ptr<GeoMapf> CHDEM = nullptr;
    //change of the dem by the river profile filter (dfriver: bridges and other obstacles removed from the river beds),
    //applied to the dem of the dynamic model (the burned waterways of CHDEM only steer the flow directions)
    std::shared_ptr<GeoMapf> DEMRIVERDELTA = nullptr;
    //the depth of the estimated bathymetry (m, 0 outside the permanent water), see FFPrepBathymetry
    std::shared_ptr<GeoMapf> BATHDEPTH = nullptr;
    //the cross section area of the estimated river bed (m2) at its water cells: the 1D channels carry only the rest
    std::shared_ptr<GeoMapf> BATHAREA = nullptr;
    //mapped waterways (1: an OpenStreetMap river or canal, or the permanent water of the bathymetry estimate; 0 elsewhere):
    //these get a water level in the pre-distribution also below its drainage area threshold, see FFPrepWaterwayMask
    std::shared_ptr<GeoMapf> WATERWAY = nullptr;
    std::shared_ptr<GeoMapf> USERDEPR = nullptr;   //cells the user lowered (elevation shapes): 1, else 0
    std::shared_ptr<GeoMapf> SM = nullptr;
    std::shared_ptr<GeoMapf> CHDMULT = nullptr;
    std::shared_ptr<GeoMapf> WHREFINE = nullptr;
    std::shared_ptr<GeoMapf> DEMREFINE = nullptr;
    std::shared_ptr<GeoMapf> MANNINGREFINE = nullptr;
    std::shared_ptr<GeoMapf> FPL = nullptr;
    std::shared_ptr<GeoMapf> BCONDWHMAP = nullptr;
    std::shared_ptr<GeoMapf> GradX1 = nullptr;
    std::shared_ptr<GeoMapf> GradX2 = nullptr;
    std::shared_ptr<GeoMapf> GradY1 = nullptr;
    std::shared_ptr<GeoMapf> GradY2 = nullptr;
    std::shared_ptr<GeoMapf> Q1 = nullptr;

    std::shared_ptr<GeoMapf> DEMNOSHAPES = nullptr;
    std::shared_ptr<GeoMapf> DA_SOURCE_PIX = nullptr;
    std::shared_ptr<GeoMapf> DEMMON = nullptr;

    std::string ff_input_token = "";

    double mult_runoff =1.0;
    bool do_calrepout = false;
    std::string filename_calrepout = "calibration_report.csv";

    int noqfregion_rmin = -1;
    int noqfregion_cmin = -1;
    int noqfregion_rmax = -1;
    int noqfregion_cmax = -1;

    bool do_ksattopout = false;
    std::string filename_ksattop = "ksattop.tif";

    int pressureiters = 0;
    bool sim = false;
    bool dynamic = false;
    int use_gpu = 0;          //dynamic model on the GPU (fastflood_gpu, option -gpu)
    int gpu_device = -1;      //GPU to use (-gpudevice, -1: the default one)
    int gpu_exact = 0;        //double precision where the CPU uses it (-gpuexact)
    int gpu_lts = 0;          //local timestepping on the GPU (-gpults)
    int gpu_subgrid = 0;      //subgrid cells of N x N on the GPU, the base size (-gpusubgrid N, 0: automatic, 1: off)
    int gpu_uniform = 0;      //no finer tiles along streams and in towns (-gpuuniform)
    double whinitial = 0.0;
    bool whinitial_set = false;
    float time_total =1.0;
    int count_report = 30;
    double scale_sg_req = 1.0;
    int do_cache = 1;
    int do_sdt = 1;
    int do_cache_limited_momentum = 0;
    double cache_sens = 1.0;
    double kinematic_frac = 0.0;
    int do_depth_refine = 0;

    bool do_wave = false;
    double wave_h = 0.0;
    double wave_freq = 1.0;
    // the waves raised by the wind at the coast (-d_wave, -wavewind; ffprepwave.h), reported with the results
    struct Waves
    {
        bool set = false;
        double wind_ms = 0.0, from_deg = -1.0;   // the wind over the sea and the direction it comes from (-1: not known)
        double fetch_km = 0.0, depth_m = 0.0;    // the fetch and its mean depth
        bool fetch_open = false;                 // the fetch reached the edge of the bathymetry: at least this long
        double offshore_h = 0.0, period_s = 0.0; // the waves at the end of the fetch
        double coast_depth_m = 0.0;              // the depth where the waves enter the model (0: not known)
        double coast_h = 0.0, setup_m = 0.0;     // the waves that enter, after breaking, and the rise of the sea they cause
    } waves;

    bool do_bath = false;
    double bath_gradient = 0.15;
    double bath_distance = 300.0;

    bool dt_set = false;
    double dt = 1.0;
    bool dtmin_set = false;
    double dtmin = 0.1;

    double swd_eff = 1.0;
    bool swd_set = false;
    double swd_setval = 1.0;
    //storm water drainage as an explicit sink of the dynamic model instead of extra infiltration (set by the dynamic
    //model before the hydrology is applied), with the drainage capacity per cell (mm/h)
    bool swd_explicit = false;
    std::shared_ptr<GeoMapf> SWDRATE = nullptr;

    float timeslice = -1;
    float ds_5 = 10.0;
    double wh_threshold= 0.25;
    double mult_inf = 1.0;
    double mult_sm =1.0;
    double sm_offset = 0.00;     //added to the relative soil moisture (after mult_sm): keeps the runoff of the design events at the
                                //level before the saturation excess change (-sm_offset, 0 for none)
    double mult_man = 1.0;
    bool do_calibrate = false;
    std::string calibrate_method = "brute";
    bool cal_man = true;
    int cal_man_variations = 5;
    double cal_man_min = 0.5;
    double cal_man_max = 1.5;
    bool cal_inf = true;
    int cal_inf_variations = 5;
    double cal_inf_min = 0.5;
    double cal_inf_max = 1.5;
    bool cal_chan = false;
    int cal_chan_variations = 1;
    double cal_chan_min = 0.5;
    double cal_chan_max = 1.5;
    bool cal_conc = false;
    int cal_conc_variations = 1;
    double cal_conc_min = 0.5;
    double cal_conc_max = 1.5;

    std::shared_ptr<GeoMapf> KSATORG = nullptr;

    std::shared_ptr<GeoMapf>ff_cal_WH = nullptr;
    std::shared_ptr<GeoMapf>ff_cal_FE = nullptr;
    std::shared_ptr<GeoMapf>ff_cal_Q = nullptr;

    bool do_inf = false;
    bool do_dinf = false;
    bool do_sm = false;
    bool do_dsm = false;
    bool has_inf_map = false;
    bool has_sm_map = false;
    double sm_sv = 0.0;
    double inf_sv = 0.0;

    bool do_whout =false;
    bool do_vout = false;
    bool do_qout = false;
    std::string name_qout = "q.tif";
    std::string name_vout = "v.tif";
    std::string name_whout = "flood.tif";

    float dxorg = 1.0;
    float csc = 1.0;
    float dx = 1.0;

    bool do_refine = false;
    bool is_dynamic =false;
    bool use_openmp = false;
    unsigned int n_threads = 0;

    float raf = 0.75;
    float duration = 3.0;

    float value_rainfall = 30.0;
    float clim_rain_mult = 1.0;
    float clim_sea_level_rise = 0.0f;

    float man_chan = 0.03;

    float conc_mult = 1.0;

    bool nowater= false;

    bool has_channels = false;
    bool do_chan_wh = true;
    bool do_qbase = false;
    float qbase_val = 0.0;
    std::vector<float> vals_discharge_cond = {};
    std::vector<float> r_discharge_cond = {};
    std::vector<float> c_discharge_cond = {};
    std::vector<float> vals_da_cond = {};
    std::vector<float> r_da_cond = {};
    std::vector<float> c_da_cond = {};
    std::vector<BoundaryCondition> list_bcond = {};

    std::vector<float> reservoir_qmax = {};
    std::vector<float> reservoir_points = {};
    std::vector<float> reservoir_slengths = {};
    std::vector<float> reservoir_ptype = {};
    std::vector<float> reservoir_incap = {};
    std::vector<float> reservoir_capacity = {};
    std::vector<float> reservoir_qtot = {};
    std::vector<float> reservoir_volume_out = {};

    std::vector<float> culvert_r1 = {};
    std::vector<float> culvert_c1 = {};
    std::vector<float> culvert_r2 = {};
    std::vector<float> culvert_c2 = {};
    std::vector<float> culvert_eff = {};
    std::vector<float> culvert_qmax = {};
    std::vector<float> culvert_qtot = {};
    std::vector<float> culvert_qmaxmodel = {};

    std::string ff_input_out_dir = "";
    int accuracy_setting = 5;

    int quality_p = 4.0;
    float delta = 0.001;
    float diffusivity_coefficient = 0.1;
    float shape = 1.0;
    bool rain_was_not_map = false;

    bool do_depr_compensate = false;
    bool do_ocean_boundary = false;
    double ocean_boundary_value = 0.0;

    bool do_flow =true;
    bool isLUDef =false;

    std::shared_ptr<GeoMapf>ff_ret_WH = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_VXD = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_VYD = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_QD = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_Q = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_QB = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_Q2 = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_VX = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_VY = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_VAVG = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_L = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_B = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_SS = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_CHW = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_CHH = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_CHDA = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_WHMAX = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_WHREF = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_VMAX = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_AT = nullptr;
    std::shared_ptr<GeoMapf>ff_ret_RUNOFF = nullptr;


    std::shared_ptr<GeoMapf>ff_precalib_MAN = nullptr;
    std::shared_ptr<GeoMapf>ff_precalib_INF = nullptr;

    std::vector<std::vector<float>> TimeSeries;
    std::vector<float> TimeSeries_t;
    std::vector<float> TimeSeries_q;

    FFInputs()
    {

    }
    // Copy constructor
    FFInputs(const FFInputs& other) {
        *this = other;
    }

    // Assignment operator
    FFInputs& operator=(const FFInputs& other) {
        if (this == &other) return *this;

        // Deep copy all shared_ptr members
        DEM = other.DEM ? std::make_shared<GeoMapf>(*other.DEM) : nullptr;
        RAIN = other.RAIN ? std::make_shared<GeoMapf>(*other.RAIN) : nullptr;
        MANNING = other.MANNING ? std::make_shared<GeoMapf>(*other.MANNING) : nullptr;
        INFILTRATION = other.INFILTRATION ? std::make_shared<GeoMapf>(*other.INFILTRATION) : nullptr;
        THETAS = other.THETAS ? std::make_shared<GeoMapf>(*other.THETAS) : nullptr;
        SOILCLAY = other.SOILCLAY ? std::make_shared<GeoMapf>(*other.SOILCLAY) : nullptr;
        SOILSILT = other.SOILSILT ? std::make_shared<GeoMapf>(*other.SOILSILT) : nullptr;
        SOILSAND = other.SOILSAND ? std::make_shared<GeoMapf>(*other.SOILSAND) : nullptr;
        SOILORGANIC = other.SOILORGANIC ? std::make_shared<GeoMapf>(*other.SOILORGANIC) : nullptr;
        SOILGRAVEL = other.SOILGRAVEL ? std::make_shared<GeoMapf>(*other.SOILGRAVEL) : nullptr;
        LU = other.LU ? std::make_shared<GeoMapf>(*other.LU) : nullptr;
        CHDEM = other.CHDEM ? std::make_shared<GeoMapf>(*other.CHDEM) : nullptr;
        DEMRIVERDELTA = other.DEMRIVERDELTA ? std::make_shared<GeoMapf>(*other.DEMRIVERDELTA) : nullptr;
        BATHDEPTH = other.BATHDEPTH ? std::make_shared<GeoMapf>(*other.BATHDEPTH) : nullptr;
        BATHAREA = other.BATHAREA ? std::make_shared<GeoMapf>(*other.BATHAREA) : nullptr;
        WATERWAY = other.WATERWAY ? std::make_shared<GeoMapf>(*other.WATERWAY) : nullptr;
        USERDEPR = other.USERDEPR ? std::make_shared<GeoMapf>(*other.USERDEPR) : nullptr;
        SM = other.SM ? std::make_shared<GeoMapf>(*other.SM) : nullptr;
        DEMMON = other.DEMMON ? std::make_shared<GeoMapf>(*other.DEMMON) : nullptr;
        CHDMULT = other.CHDMULT ? std::make_shared<GeoMapf>(*other.CHDMULT) : nullptr;
        WHREFINE = other.WHREFINE ? std::make_shared<GeoMapf>(*other.WHREFINE) : nullptr;
        DEMREFINE = other.DEMREFINE ? std::make_shared<GeoMapf>(*other.DEMREFINE) : nullptr;
        MANNINGREFINE = other.MANNINGREFINE ? std::make_shared<GeoMapf>(*other.MANNINGREFINE) : nullptr;
        FPL = other.FPL ? std::make_shared<GeoMapf>(*other.FPL) : nullptr;
        BCONDWHMAP = other.BCONDWHMAP ? std::make_shared<GeoMapf>(*other.BCONDWHMAP) : nullptr;
        list_bcond = other.list_bcond;

        SWDCAP = other.SWDCAP ? std::make_shared<GeoMapf>(*other.SWDCAP) : nullptr;

        DEMNOSHAPES = other.DEMNOSHAPES? std::make_shared<GeoMapf>(*other.DEMNOSHAPES) : nullptr;
        DA_SOURCE_PIX = other.DA_SOURCE_PIX ? std::make_shared<GeoMapf>(*other.DA_SOURCE_PIX) : nullptr;
        do_calrepout = other.do_calrepout;
        filename_calrepout = other.filename_calrepout;

        isLUDef = other.isLUDef;
        ff_input_token = other.ff_input_token;

        do_whout = other.do_whout;
        do_vout = other.do_vout;
        do_qout = other.do_qout;
        name_qout = other.name_qout;
        name_vout = other.name_vout;
        name_whout = other.name_whout;

        sim = other.sim;
        dynamic = other.dynamic;
        use_gpu = other.use_gpu;
        gpu_device = other.gpu_device;
        gpu_exact = other.gpu_exact;
        gpu_lts = other.gpu_lts;
        gpu_subgrid = other.gpu_subgrid;
        gpu_uniform = other.gpu_uniform;
        whinitial = other.whinitial;
        whinitial_set = other.whinitial_set;
        time_total = other.time_total;
        count_report = other.count_report;
        scale_sg_req = other.scale_sg_req;
        do_cache = other.do_cache;
        do_sdt = other.do_sdt;
        do_cache_limited_momentum = other.do_cache_limited_momentum;
        cache_sens = other.cache_sens;
        kinematic_frac = other.kinematic_frac;
        do_depth_refine = other.do_depth_refine;
        KSATORG = other.KSATORG ? std::make_shared<GeoMapf>(*other.KSATORG) : nullptr;

        GradX1 = other.GradX1 ? std::make_shared<GeoMapf>(*other.GradX1) : nullptr;
        GradX2 = other.GradX2 ? std::make_shared<GeoMapf>(*other.GradX2) : nullptr;
        GradY1 = other.GradY1 ? std::make_shared<GeoMapf>(*other.GradY1) : nullptr;
        GradY2 = other.GradY2 ? std::make_shared<GeoMapf>(*other.GradY2) : nullptr;
        Q1 = other.Q1 ? std::make_shared<GeoMapf>(*other.Q1) : nullptr;

        dt_set = other.dt_set;
        dt = other.dt;
        dtmin_set = other.dtmin_set;
        dtmin = other.dtmin;
        pressureiters = other.pressureiters;


        swd_eff = other.swd_eff;
        swd_set = other.swd_set;
        swd_setval = other.swd_setval;
        swd_explicit = other.swd_explicit;
        SWDRATE = other.SWDRATE ? std::make_shared<GeoMapf>(*other.SWDRATE) : nullptr;

        do_calibrate = other.do_calibrate;
        calibrate_method = other.calibrate_method;
        cal_man = other.cal_man;
        cal_man_variations = other.cal_man_variations;
        cal_man_min = other.cal_man_min;
        cal_man_max = other.cal_man_max;
        cal_inf = other.cal_inf;
        cal_inf_variations = other.cal_inf_variations;
        cal_inf_min = other.cal_inf_min;
        cal_inf_max = other.cal_inf_max;
        cal_chan = other.cal_chan;
        cal_chan_variations = other.cal_chan_variations;
        cal_chan_min = other.cal_chan_min;
        cal_chan_max = other.cal_chan_max;
        cal_conc = other.cal_conc;
        cal_conc_variations = other.cal_conc_variations;
        cal_conc_min = other.cal_conc_min;
        cal_conc_max = other.cal_conc_max;

        ff_cal_WH = other.ff_cal_WH ? std::make_shared<GeoMapf>(*other.ff_cal_WH) : nullptr;
        ff_cal_FE = other.ff_cal_FE ? std::make_shared<GeoMapf>(*other.ff_cal_FE) : nullptr;
        ff_cal_Q = other.ff_cal_Q ? std::make_shared<GeoMapf>(*other.ff_cal_Q) : nullptr;

        dx = other.dx;

        mult_runoff = other.mult_runoff;

        do_inf = other.do_inf;
        do_dinf = other.do_dinf;
        do_sm = other.do_sm;
        do_dsm = other.do_dsm;
        has_inf_map = other.has_inf_map;
        has_sm_map = other.has_sm_map;
        sm_sv = other.sm_sv;
        inf_sv = other.inf_sv;


        ds_5 = other.ds_5;
        do_refine = other.do_refine;
        is_dynamic = other.is_dynamic;
        use_openmp = other.use_openmp;
        n_threads = other.n_threads;

        raf = other.raf;
        duration = other.duration;

        value_rainfall = other.value_rainfall;
        clim_rain_mult = other.clim_rain_mult;
        clim_sea_level_rise = other.clim_sea_level_rise;

        man_chan = other.man_chan;

        conc_mult = other.conc_mult;

        nowater = other.nowater;

        timeslice = other.timeslice;
        has_channels = other.has_channels;
        do_chan_wh = other.do_chan_wh;
        do_qbase = other.do_qbase;
        qbase_val = other.qbase_val;
        vals_discharge_cond = other.vals_discharge_cond;
        r_discharge_cond = other.r_discharge_cond;
        c_discharge_cond = other.c_discharge_cond;
        vals_da_cond = other.vals_da_cond;
        r_da_cond = other.r_da_cond;
        c_da_cond = other.c_da_cond;

        ff_input_out_dir = other.ff_input_out_dir;
        ff_options = other.ff_options;
        hydrology = other.hydrology;
        accuracy_setting = other.accuracy_setting;

        quality_p = other.quality_p;
        delta = other.delta;
        diffusivity_coefficient = other.diffusivity_coefficient;
        shape = other.shape;
        rain_was_not_map = other.rain_was_not_map;

        do_depr_compensate = other.do_depr_compensate;
        do_ocean_boundary = other.do_ocean_boundary;
        ocean_boundary_value = other.ocean_boundary_value;

        do_flow = other.do_flow;

        culvert_r1 = other.culvert_r1;
        culvert_c1 = other.culvert_c1;
        culvert_r2 = other.culvert_r2;
        culvert_c2 = other.culvert_c2;
        culvert_eff = other.culvert_eff;
        culvert_qmax = other.culvert_qmax;
        culvert_qtot = other.culvert_qtot;
        culvert_qmaxmodel = other.culvert_qmaxmodel;

        reservoir_qmax = other.reservoir_qmax;
        reservoir_points = other.reservoir_points;
        reservoir_slengths = other.reservoir_slengths;
        reservoir_ptype = other.reservoir_ptype;
        reservoir_incap = other.reservoir_incap;
        reservoir_capacity = other.reservoir_capacity;
        reservoir_qtot = other.reservoir_qtot;
        reservoir_volume_out = other.reservoir_volume_out;

        mult_sm = other.mult_sm;
        sm_offset = other.sm_offset;

        dxorg = other.dxorg;
        csc = other.csc;
        ff_ret_WH = other.ff_ret_WH ? std::make_shared<GeoMapf>(*other.ff_ret_WH) : nullptr;
        ff_ret_VXD = other.ff_ret_VXD ? std::make_shared<GeoMapf>(*other.ff_ret_VXD) : nullptr;
        ff_ret_VYD = other.ff_ret_VYD ? std::make_shared<GeoMapf>(*other.ff_ret_VYD) : nullptr;
        ff_ret_QD = other.ff_ret_QD ? std::make_shared<GeoMapf>(*other.ff_ret_QD) : nullptr;
        ff_ret_Q = other.ff_ret_Q ? std::make_shared<GeoMapf>(*other.ff_ret_Q) : nullptr;
        ff_ret_QB = other.ff_ret_QB ? std::make_shared<GeoMapf>(*other.ff_ret_QB) : nullptr;
        ff_ret_Q2 = other.ff_ret_Q2 ? std::make_shared<GeoMapf>(*other.ff_ret_Q2) : nullptr;
        ff_ret_VX = other.ff_ret_VX ? std::make_shared<GeoMapf>(*other.ff_ret_VX) : nullptr;
        ff_ret_VY = other.ff_ret_VY ? std::make_shared<GeoMapf>(*other.ff_ret_VY) : nullptr;
        ff_ret_VAVG = other.ff_ret_VAVG ? std::make_shared<GeoMapf>(*other.ff_ret_VAVG) : nullptr;
        ff_ret_L = other.ff_ret_L ? std::make_shared<GeoMapf>(*other.ff_ret_L) : nullptr;
        ff_ret_B = other.ff_ret_B ? std::make_shared<GeoMapf>(*other.ff_ret_B) : nullptr;
        ff_ret_SS = other.ff_ret_SS ? std::make_shared<GeoMapf>(*other.ff_ret_SS) : nullptr;
        ff_ret_CHW = other.ff_ret_CHW ? std::make_shared<GeoMapf>(*other.ff_ret_CHW) : nullptr;
        ff_ret_CHH = other.ff_ret_CHH ? std::make_shared<GeoMapf>(*other.ff_ret_CHH) : nullptr;
        ff_ret_CHDA = other.ff_ret_CHDA ? std::make_shared<GeoMapf>(*other.ff_ret_CHDA) : nullptr;
        ff_ret_WHMAX = other.ff_ret_WHMAX ? std::make_shared<GeoMapf>(*other.ff_ret_WHMAX) : nullptr;
        ff_ret_WHREF = other.ff_ret_WHREF ? std::make_shared<GeoMapf>(*other.ff_ret_WHREF) : nullptr;
        ff_ret_VMAX = other.ff_ret_VMAX ? std::make_shared<GeoMapf>(*other.ff_ret_VMAX) : nullptr;
        ff_ret_AT = other.ff_ret_AT ? std::make_shared<GeoMapf>(*other.ff_ret_AT) : nullptr;
        ff_ret_RUNOFF = other.ff_ret_RUNOFF  ? std::make_shared<GeoMapf>(*other.ff_ret_RUNOFF) : nullptr;

        do_wave = other.do_wave;
        wave_h = other.wave_h;
        wave_freq = other.wave_freq;
        waves = other.waves;

        do_bath = other.do_bath;
        bath_gradient = other.bath_gradient;
        bath_distance = other.bath_distance;

        TimeSeries = other.TimeSeries;
        TimeSeries_t = other.TimeSeries_t;
        TimeSeries_q = other.TimeSeries_q;


        do_ksattopout = other.do_ksattopout;
        filename_ksattop = other.filename_ksattop;

        return *this;
    }

} FFInputs;




inline int parse_args(ArgParser &parser,int argc, const char ** argv)
{
    int parse_success = parser.Parse(argc,argv);
    return parse_success;
}

inline std::shared_ptr<GeoMapf> LoadFFInputMap(std::string file)
{

    FF::coutI << "Load file " << file << std::endl;

    return std::shared_ptr<GeoMapf>(load_map(file));

}


//reads map names from cmd_args
//puts them into g_in_maps at the appropriate location
inline int load_maps(ArgParser &parser, FFInputs &inputs)
{
    //read input maps

#if FF_HAS_GDAL
    //elevation
    if(parser.IsArgSet("dem"))
    {
        inputs.DEM = LoadFFInputMap(parser.GetValue("dem",0));
        if(!inputs.DEM)
        {
            FFLastError() = "Error while reading dem raster: " + parser.GetValue("dem",0);
            return -1;
        }
    }
    //Land Cover
    if(parser.IsArgSet("man") && ! parser.IsNumber("man",0))
    {
        inputs.MANNING = LoadFFInputMap(parser.GetValue("man",0));
        if(!inputs.MANNING )
        {
            FFLastError() = "Error while reading man raster: " + parser.GetValue("man",0);
            return -1;
        }
    }
    //Rainfall
    if(parser.IsArgSet("rain") && ! parser.IsNumber("rain",0))
    {
        inputs.RAIN = LoadFFInputMap(parser.GetValue("rain",0));
        if(!inputs.RAIN)
        {
            FF::cout << "rain raster can not be read, will try to read csv file instead" << std::endl;
            //FFLastError() = "Error while reading rain raster: " + parser.GetValue("rain",0);
            //return -1;
        }
    }
    //Infiltration
    if(parser.IsArgSet("inf") && ! parser.IsNumber("inf",0))
    {
        inputs.INFILTRATION = LoadFFInputMap(parser.GetValue("inf",0));
        if(!inputs.INFILTRATION )
        {
            FFLastError() = "Error while reading infil raster: " + parser.GetValue("inf",0);
            return -1;
        }

    }
    //Infiltration
    if(parser.IsArgSet("sm") && ! parser.IsNumber("sm",0))
    {
        inputs.SM = LoadFFInputMap(parser.GetValue("sm",0));
        if(!inputs.SM)
        {
            FFLastError() = "Error while reading sm raster: " + parser.GetValue("sm",0);
            return -1;
        }
    }
    if(parser.IsArgSet("mult_chan") && ! parser.IsNumber("mult_chan",0))
    {
        inputs.CHDMULT = LoadFFInputMap(parser.GetValue("mult_chan",0));
        if(!inputs.CHDMULT)
        {
            FFLastError() = "Error while reading channel dimension multiplier raster: " + parser.GetValue("mult_chan",0);
            return -1;
        }
    }
    if(parser.IsArgSet("refine"))
    {
        if(parser.GetValue("refine",1) != "<whout>")
        {
            inputs.WHREFINE = LoadFFInputMap(parser.GetValue("refine",1));
            if(!inputs.WHREFINE)
            {
                FFLastError() = "Error while reading input water height for refinement: " + parser.GetValue("refine",1);
                return -1;
            }
        }

        inputs.DEMREFINE = LoadFFInputMap(parser.GetValue("refine",0));
        if(!inputs.WHREFINE)
        {
            FFLastError() = "Error while reading input dem for refinement: " + parser.GetValue("refine",0);
            return -1;
        }

    }


#endif
    return 0;
}


inline std::shared_ptr<GeoMapf> GetMainReturnMap(FFInputs &input)
{
    std::shared_ptr<GeoMapf> ref = nullptr;
    if(input.DEM != nullptr)
    {
        ref = input.DEM;
    }



    if(ref == nullptr)
    {
        return nullptr;
    }else
    {    FF::cout << "Domain reference map found (csx, csy, cols, rows):" << ref->cellSizeX() << "  " << ref->cellSizeY() << " " << ref->nrCols() << " " << ref->nrRows() <<std::endl;
        FF::cout << "Domain CRS: " << ref->projectionstring() <<std::endl;
        return ref->GetCopySP0();
    }

}



inline void clear_maps()
{

}










#endif // CLIMODELINPUTS_H
