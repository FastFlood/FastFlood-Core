//
// Created by basti on 09/07/2026.
//

#ifndef FWMODELINPUTS_H
#define FWMODELINPUTS_H

#include "../common/defines.h"
#include "cl/clargparser.h"
#include "map/map.h"
#include "../util/stringutil.h"
#include <memory>
#include <optional>
#include "globalffdataconstants.h"
#include "shape/shapefile.h"
#include "../../model/fastwind/fwturbine.h"


typedef struct FWInputs
{

  std::shared_ptr<GeoMapf> BH = nullptr;
  std::shared_ptr<GeoMapf> DEM = nullptr;
  std::shared_ptr<GeoMapf> DEMNOSHAPES = nullptr;
  std::shared_ptr<GeoMapf> LU = nullptr;
  std::shared_ptr<GeoMapf> MANNING = nullptr;
  // the roughness length of every cell (m): from the land use, -rl, or Manning's n (FWRoughnessFromManning)
  std::shared_ptr<GeoMapf> Z0 = nullptr;
  // the building heights as downloaded or read, before adaptations, barriers and windmills changed them
  std::shared_ptr<GeoMapf> BH_DATA = nullptr;
  bool bh_gridded = false;                 // gridded building heights (no single buildings)
  bool bc_downloaded = false;              // the boundary condition is a downloaded 10 m wind over land
  std::optional<float> bc_ref_roughness;   // the roughness that wind was measured over (default 0.05 m, open land)
  int bc_profile_mode = 1;                 // 1 terrain factor of EN 1991-1-4, 0 the earlier profile (-legacy_roughness)
  bool roof_output = true;                 // layers inside a building get the wind on its roof
  float urban_resolve_dx = 5.0f;           // finer: every building is an obstacle
  float urban_max_building_area = 25000.0f;
  float urban_plan_fraction = 0.35f;
  float urban_porosity = 1.0f;             // multiplier on the porosity of buildings with unresolved gaps (0: solid)
  float urban_porosity_cells = 6.0f;       // the gap width (cells) from which a gap is resolved
  float urban_wake = 0.5f;                 // blockage of buildings that are in the roughness already (1: full)
  float urban_wake_floor = 0.5f;           // the lowest shade in the urban canopy there (0: none)

  std::shared_ptr<GeoMapf> VX = nullptr;
  std::shared_ptr<GeoMapf> VY = nullptr;
  std::shared_ptr<GeoMapf> VZ = nullptr;

  double mult_man = 1.0;
  double mult_vcond = 1.0;

  std::optional<int> n_iters_sweepshadow;
  std::optional<float> ref_wind_height;
  std::optional<int> n_iters_flow;
  std::optional<int> n_iters_turb;
  std::optional<float> velocity_deficit_coefficient;
  std::optional<float> velocity_deficit_angle_strength;
  std::optional<float> wake_diffusion_rate;
  std::optional<float> alpha_sq;
  std::optional<int> n_iters_momentum;
  std::optional<float> rotor_strength;
  std::optional<float> urban_displacement;
  std::optional<float> urban_canopy;
  std::optional<float> urban_radius;
  std::vector<FWTurbine> turbines;
  std::optional<int> mg_levels;
  std::optional<int> mg_fine_iters;

  float angle = 0.0;
  bool angle_is_max = false;

  std::shared_ptr<GeoMapf> VTOTAL = nullptr;
  std::shared_ptr<GeoMapf> GUST = nullptr;
  std::shared_ptr<GeoMapf> P = nullptr;

  std::vector<float> layers_z = {2.0f, 6.0f, 12.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f};
  std::vector<int> layers_scale = {1, 1, 1, 3, 3, 9, 27, 81};

  std::vector<std::shared_ptr<GeoMapf>> fw_ret_VX;
  std::vector<std::shared_ptr<GeoMapf>> fw_ret_VY;
  std::vector<std::shared_ptr<GeoMapf>> fw_ret_VZ;
  std::vector<std::shared_ptr<GeoMapf>> fw_ret_GUST;
  std::vector<std::shared_ptr<GeoMapf>> fw_ret_P;
  std::vector<std::shared_ptr<GeoMapf>> fw_ret_V_max;

  std::shared_ptr<GeoMapf> fw_ret_VX_2m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VY_2m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VZ_2m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_GUST_2m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_P_2m = nullptr;

  std::shared_ptr<GeoMapf> fw_ret_VX_8m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VY_8m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VZ_8m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_GUST_8m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_P_8m = nullptr;

  std::shared_ptr<GeoMapf> fw_ret_VX_20m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VY_20m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VZ_20m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_GUST_20m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_P_20m = nullptr;

  std::shared_ptr<GeoMapf> fw_ret_VX_100m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VY_100m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_VZ_100m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_GUST_100m = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_P_100m = nullptr;

  // For autohazard, to store the maximum of the total velocity magnitude
  std::shared_ptr<GeoMapf> fw_ret_V_2m_max = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_V_8m_max = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_V_20m_max = nullptr;
  std::shared_ptr<GeoMapf> fw_ret_V_100m_max = nullptr;

  std::string ff_input_out_dir = "";
  std::string ff_input_token = "";
  double return_period = 50.0;
  bool has_clim_scenario = false;
  std::string auto_climate_scenario = "";
  std::string auto_climate_period = "2080";
  std::string auto_climate_quantile = "50";
  std::string customurl = "";
  std::shared_ptr<GeoMapf> climate_factor_map = nullptr;

  FWInputs()
  {

  }
  // Copy constructor
  FWInputs(const FWInputs& other)
  {
      this->operator=(other);
  }

  // Assignment operator
  FWInputs& operator=(const FWInputs& other) {
      if (this == &other) return *this;

      BH = other.BH ? std::make_shared<GeoMapf>(*other.BH) : nullptr;
      DEM = other.DEM ? std::make_shared<GeoMapf>(*other.DEM) : nullptr;
      DEMNOSHAPES = other.DEMNOSHAPES ? std::make_shared<GeoMapf>(*other.DEMNOSHAPES) : nullptr;
      LU = other.LU ? std::make_shared<GeoMapf>(*other.LU) : nullptr;
      MANNING = other.MANNING ? std::make_shared<GeoMapf>(*other.MANNING) : nullptr;
      Z0 = other.Z0 ? std::make_shared<GeoMapf>(*other.Z0) : nullptr;
      BH_DATA = other.BH_DATA ? std::make_shared<GeoMapf>(*other.BH_DATA) : nullptr;
      bh_gridded = other.bh_gridded;
      bc_downloaded = other.bc_downloaded;
      bc_ref_roughness = other.bc_ref_roughness;
      bc_profile_mode = other.bc_profile_mode;
      roof_output = other.roof_output;
      urban_resolve_dx = other.urban_resolve_dx;
      urban_max_building_area = other.urban_max_building_area;
      urban_plan_fraction = other.urban_plan_fraction;
      urban_porosity = other.urban_porosity;
      urban_porosity_cells = other.urban_porosity_cells;
      urban_wake = other.urban_wake;
      urban_wake_floor = other.urban_wake_floor;

      VX = other.VX ? std::make_shared<GeoMapf>(*other.VX) : nullptr;
      VY = other.VY ? std::make_shared<GeoMapf>(*other.VY) : nullptr;
      VZ = other.VZ ? std::make_shared<GeoMapf>(*other.VZ) : nullptr;

      mult_man = other.mult_man;
      mult_vcond = other.mult_vcond;

      n_iters_sweepshadow = other.n_iters_sweepshadow;
      ref_wind_height = other.ref_wind_height;
      n_iters_flow = other.n_iters_flow;
      n_iters_turb = other.n_iters_turb;
      velocity_deficit_coefficient = other.velocity_deficit_coefficient;
      velocity_deficit_angle_strength = other.velocity_deficit_angle_strength;
      wake_diffusion_rate = other.wake_diffusion_rate;
      alpha_sq = other.alpha_sq;
      n_iters_momentum = other.n_iters_momentum;
      rotor_strength = other.rotor_strength;
      urban_displacement = other.urban_displacement;
      urban_canopy = other.urban_canopy;
      urban_radius = other.urban_radius;
      turbines = other.turbines;
      mg_levels = other.mg_levels;
      mg_fine_iters = other.mg_fine_iters;

      angle = other.angle;
      angle_is_max = other.angle_is_max;

      VTOTAL = other.VTOTAL ? std::make_shared<GeoMapf>(*other.VTOTAL) : nullptr;
      GUST = other.GUST ? std::make_shared<GeoMapf>(*other.GUST) : nullptr;
      P = other.P ? std::make_shared<GeoMapf>(*other.P) : nullptr;

      layers_z = other.layers_z;
      layers_scale = other.layers_scale;

      fw_ret_VX.clear();
      for (const auto& m : other.fw_ret_VX) fw_ret_VX.push_back(m ? std::make_shared<GeoMapf>(*m) : nullptr);
      fw_ret_VY.clear();
      for (const auto& m : other.fw_ret_VY) fw_ret_VY.push_back(m ? std::make_shared<GeoMapf>(*m) : nullptr);
      fw_ret_VZ.clear();
      for (const auto& m : other.fw_ret_VZ) fw_ret_VZ.push_back(m ? std::make_shared<GeoMapf>(*m) : nullptr);
      fw_ret_GUST.clear();
      for (const auto& m : other.fw_ret_GUST) fw_ret_GUST.push_back(m ? std::make_shared<GeoMapf>(*m) : nullptr);
      fw_ret_P.clear();
      for (const auto& m : other.fw_ret_P) fw_ret_P.push_back(m ? std::make_shared<GeoMapf>(*m) : nullptr);
      fw_ret_V_max.clear();
      for (const auto& m : other.fw_ret_V_max) fw_ret_V_max.push_back(m ? std::make_shared<GeoMapf>(*m) : nullptr);

      fw_ret_VX_2m = other.fw_ret_VX_2m ? std::make_shared<GeoMapf>(*other.fw_ret_VX_2m) : nullptr;
      fw_ret_VY_2m = other.fw_ret_VY_2m ? std::make_shared<GeoMapf>(*other.fw_ret_VY_2m) : nullptr;
      fw_ret_VZ_2m = other.fw_ret_VZ_2m ? std::make_shared<GeoMapf>(*other.fw_ret_VZ_2m) : nullptr;
      fw_ret_GUST_2m = other.fw_ret_GUST_2m ? std::make_shared<GeoMapf>(*other.fw_ret_GUST_2m) : nullptr;
      fw_ret_P_2m = other.fw_ret_P_2m ? std::make_shared<GeoMapf>(*other.fw_ret_P_2m) : nullptr;

      fw_ret_VX_8m = other.fw_ret_VX_8m ? std::make_shared<GeoMapf>(*other.fw_ret_VX_8m) : nullptr;
      fw_ret_VY_8m = other.fw_ret_VY_8m ? std::make_shared<GeoMapf>(*other.fw_ret_VY_8m) : nullptr;
      fw_ret_VZ_8m = other.fw_ret_VZ_8m ? std::make_shared<GeoMapf>(*other.fw_ret_VZ_8m) : nullptr;
      fw_ret_GUST_8m = other.fw_ret_GUST_8m ? std::make_shared<GeoMapf>(*other.fw_ret_GUST_8m) : nullptr;
      fw_ret_P_8m = other.fw_ret_P_8m ? std::make_shared<GeoMapf>(*other.fw_ret_P_8m) : nullptr;

      fw_ret_VX_20m = other.fw_ret_VX_20m ? std::make_shared<GeoMapf>(*other.fw_ret_VX_20m) : nullptr;
      fw_ret_VY_20m = other.fw_ret_VY_20m ? std::make_shared<GeoMapf>(*other.fw_ret_VY_20m) : nullptr;
      fw_ret_VZ_20m = other.fw_ret_VZ_20m ? std::make_shared<GeoMapf>(*other.fw_ret_VZ_20m) : nullptr;
      fw_ret_GUST_20m = other.fw_ret_GUST_20m ? std::make_shared<GeoMapf>(*other.fw_ret_GUST_20m) : nullptr;
      fw_ret_P_20m = other.fw_ret_P_20m ? std::make_shared<GeoMapf>(*other.fw_ret_P_20m) : nullptr;

      fw_ret_VX_100m = other.fw_ret_VX_100m ? std::make_shared<GeoMapf>(*other.fw_ret_VX_100m) : nullptr;
      fw_ret_VY_100m = other.fw_ret_VY_100m ? std::make_shared<GeoMapf>(*other.fw_ret_VY_100m) : nullptr;
      fw_ret_VZ_100m = other.fw_ret_VZ_100m ? std::make_shared<GeoMapf>(*other.fw_ret_VZ_100m) : nullptr;
      fw_ret_GUST_100m = other.fw_ret_GUST_100m ? std::make_shared<GeoMapf>(*other.fw_ret_GUST_100m) : nullptr;
      fw_ret_P_100m = other.fw_ret_P_100m ? std::make_shared<GeoMapf>(*other.fw_ret_P_100m) : nullptr;

      fw_ret_V_2m_max = other.fw_ret_V_2m_max ? std::make_shared<GeoMapf>(*other.fw_ret_V_2m_max) : nullptr;
      fw_ret_V_8m_max = other.fw_ret_V_8m_max ? std::make_shared<GeoMapf>(*other.fw_ret_V_8m_max) : nullptr;
      fw_ret_V_20m_max = other.fw_ret_V_20m_max ? std::make_shared<GeoMapf>(*other.fw_ret_V_20m_max) : nullptr;
      fw_ret_V_100m_max = other.fw_ret_V_100m_max ? std::make_shared<GeoMapf>(*other.fw_ret_V_100m_max) : nullptr;

      angle = other.angle;

      ff_input_token = other.ff_input_token ;
      ff_input_out_dir = other.ff_input_out_dir;
      return_period = other.return_period;
      has_clim_scenario = other.has_clim_scenario;
      auto_climate_scenario = other.auto_climate_scenario;
      auto_climate_period = other.auto_climate_period;
      auto_climate_quantile = other.auto_climate_quantile;
      customurl = other.customurl;
      climate_factor_map = other.climate_factor_map ? std::make_shared<GeoMapf>(*other.climate_factor_map) : nullptr;
      return *this;
  }

  } FWInputs;



#endif //FWMODELINPUTS_H
