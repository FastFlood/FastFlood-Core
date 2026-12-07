//
// Created by basti on 09/07/2026.
//

#ifndef FWOUTPUT_H
#define FWOUTPUT_H

#include "cl/clargparser.h"
#include "fwmodelinput.h"
#include "map/map.h"
#include "../io/ffio.h"
#include "../ffoutput.h"

#include <cmath>
#include <string>

// Helper to insert a suffix before the file extension
inline std::string insert_suffix(const std::string& filepath, const std::string& suffix) {
    size_t dot_pos = filepath.find_last_of(".");
    if (dot_pos == std::string::npos || dot_pos == 0) {
        // No extension or file starts with a dot, just append
        return filepath + suffix;
    }
    return filepath.substr(0, dot_pos) + suffix + filepath.substr(dot_pos);
}

// Helper to format layer height as string (e.g. 2 -> "2m", 6 -> "6m", etc.)
inline std::string format_layer_height(float z) {
    if (std::floor(z) == z) {
        return std::to_string(static_cast<int>(z)) + "m";
    } else {
        std::string s = std::to_string(z);
        s.erase(s.find_last_not_of('0') + 1, std::string::npos);
        if (!s.empty() && s.back() == '.') s.pop_back();
        return s + "m";
    }
}

inline int FWOutputResults(ArgParser &parser, FWInputs & input)
{
  FF_INFO("Write FastWind Output files");

  std::string format = parser.IsArgSet("cog") ? "COG" : "GTIFF";
  bool do_proj = false;
  GeoProjection p = GeoProjection::GetGeneric();
  if(parser.IsArgSet("pseudomercator"))
  {
    do_proj = true;
    p = GeoProjection::GetFromEPSG(3857);
  }

  std::string outdir = input.ff_input_out_dir;

  if(parser.IsArgSet("dout") && input.DEM)
      writeRasterProjected(*input.DEM, outdir + parser.GetValue("dout", 0), format, -1, true, do_proj, p);

  if(parser.IsArgSet("bhout") && input.BH)
    writeRasterProjected(*input.BH, outdir + parser.GetValue("bhout", 0), format, -1, true, do_proj, p);

  // Fallback to legacy fields if vector outputs are empty
  if (input.fw_ret_VX.empty() && input.fw_ret_VX_2m) {
      input.fw_ret_VX.push_back(input.fw_ret_VX_2m);
      if (input.fw_ret_VX_8m) input.fw_ret_VX.push_back(input.fw_ret_VX_8m);
      if (input.fw_ret_VX_20m) input.fw_ret_VX.push_back(input.fw_ret_VX_20m);
      if (input.fw_ret_VX_100m) input.fw_ret_VX.push_back(input.fw_ret_VX_100m);
  }
  if (input.fw_ret_VY.empty() && input.fw_ret_VY_2m) {
      input.fw_ret_VY.push_back(input.fw_ret_VY_2m);
      if (input.fw_ret_VY_8m) input.fw_ret_VY.push_back(input.fw_ret_VY_8m);
      if (input.fw_ret_VY_20m) input.fw_ret_VY.push_back(input.fw_ret_VY_20m);
      if (input.fw_ret_VY_100m) input.fw_ret_VY.push_back(input.fw_ret_VY_100m);
  }
  if (input.fw_ret_VZ.empty() && input.fw_ret_VZ_2m) {
      input.fw_ret_VZ.push_back(input.fw_ret_VZ_2m);
      if (input.fw_ret_VZ_8m) input.fw_ret_VZ.push_back(input.fw_ret_VZ_8m);
      if (input.fw_ret_VZ_20m) input.fw_ret_VZ.push_back(input.fw_ret_VZ_20m);
      if (input.fw_ret_VZ_100m) input.fw_ret_VZ.push_back(input.fw_ret_VZ_100m);
  }
  if (input.fw_ret_GUST.empty() && input.fw_ret_GUST_2m) {
      input.fw_ret_GUST.push_back(input.fw_ret_GUST_2m);
      if (input.fw_ret_GUST_8m) input.fw_ret_GUST.push_back(input.fw_ret_GUST_8m);
      if (input.fw_ret_GUST_20m) input.fw_ret_GUST.push_back(input.fw_ret_GUST_20m);
      if (input.fw_ret_GUST_100m) input.fw_ret_GUST.push_back(input.fw_ret_GUST_100m);
  }
  if (input.fw_ret_P.empty() && input.fw_ret_P_2m) {
      input.fw_ret_P.push_back(input.fw_ret_P_2m);
      if (input.fw_ret_P_8m) input.fw_ret_P.push_back(input.fw_ret_P_8m);
      if (input.fw_ret_P_20m) input.fw_ret_P.push_back(input.fw_ret_P_20m);
      if (input.fw_ret_P_100m) input.fw_ret_P.push_back(input.fw_ret_P_100m);
  }
  if (input.fw_ret_V_max.empty() && input.fw_ret_V_2m_max) {
      input.fw_ret_V_max.push_back(input.fw_ret_V_2m_max);
      if (input.fw_ret_V_8m_max) input.fw_ret_V_max.push_back(input.fw_ret_V_8m_max);
      if (input.fw_ret_V_20m_max) input.fw_ret_V_max.push_back(input.fw_ret_V_20m_max);
      if (input.fw_ret_V_100m_max) input.fw_ret_V_max.push_back(input.fw_ret_V_100m_max);
  }

  if (input.layers_z.empty()) {
      input.layers_z = {2.0f, 6.0f, 12.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f};
  }
  size_t num_layers = input.layers_z.size();

  // Define a helper lambda to calculate and write total velocity magnitude (Vtot)
  auto calculate_and_write_vtot = [&](std::shared_ptr<GeoMapf> vx, std::shared_ptr<GeoMapf> vy, std::shared_ptr<GeoMapf> vz, const std::string& base_path, const std::string& suffix) {
      if (vx && vy && vz) {
          std::shared_ptr<GeoMapf> vtot = vx->GetCopySP0();
          for (int r = 0; r < vtot->nrRows(); ++r) {
              for (int c = 0; c < vtot->nrCols(); ++c) {
                  float val_x = vx->data[r][c];
                  float val_y = vy->data[r][c];
                  float val_z = vz->data[r][c];
                  if (!pcr::isMV(val_x) && !pcr::isMV(val_y) && !pcr::isMV(val_z)) {
                      vtot->data[r][c] = std::sqrt(val_x * val_x + val_y * val_y + val_z * val_z);
                  } else {
                      pcr::setMV(vtot->data[r][c]);
                  }
              }
          }
          writeRasterProjected(*vtot, outdir + insert_suffix(base_path, suffix), format, -1, true, do_proj, p);
      }
  };

  if(parser.IsArgSet("autohazard"))
  {
      // For autohazard, output maximums for each layer.
      if(parser.IsArgSet("vxyzout")) {
          std::string base_path = parser.GetValue("vxyzout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_VX.size() && input.fw_ret_VX[i]) {
                  writeRasterProjected(*input.fw_ret_VX[i], outdir + insert_suffix(base_path, "_vx_" + h_str + "_max"), format, -1, true, do_proj, p);
              }
              if (i < input.fw_ret_VY.size() && input.fw_ret_VY[i]) {
                  writeRasterProjected(*input.fw_ret_VY[i], outdir + insert_suffix(base_path, "_vy_" + h_str + "_max"), format, -1, true, do_proj, p);
              }
              if (i < input.fw_ret_VZ.size() && input.fw_ret_VZ[i]) {
                  writeRasterProjected(*input.fw_ret_VZ[i], outdir + insert_suffix(base_path, "_vz_" + h_str + "_max"), format, -1, true, do_proj, p);
              }
          }
      }

      if(parser.IsArgSet("gout")) {
          std::string base_path = parser.GetValue("gout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_GUST.size() && input.fw_ret_GUST[i]) {
                  writeRasterProjected(*input.fw_ret_GUST[i], outdir + insert_suffix(base_path, "_" + h_str + "_max"), format, -1, true, do_proj, p);
              }
          }
          if (!input.fw_ret_GUST.empty() && input.fw_ret_GUST[0]) {
              writeRasterProjected(*input.fw_ret_GUST[0], outdir + base_path, format, -1, true, do_proj, p);
          }
      }

      if(parser.IsArgSet("pout")) {
          std::string base_path = parser.GetValue("pout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_P.size() && input.fw_ret_P[i]) {
                  writeRasterProjected(*input.fw_ret_P[i], outdir + insert_suffix(base_path, "_" + h_str + "_max"), format, -1, true, do_proj, p);
              }
          }
          if (!input.fw_ret_P.empty() && input.fw_ret_P[0]) {
              writeRasterProjected(*input.fw_ret_P[0], outdir + base_path, format, -1, true, do_proj, p);
          }
      }

      if(parser.IsArgSet("vtotout")) {
          std::string base_path = parser.GetValue("vtotout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_V_max.size() && input.fw_ret_V_max[i]) {
                  writeRasterProjected(*input.fw_ret_V_max[i], outdir + insert_suffix(base_path, "_" + h_str + "_max"), format, -1, true, do_proj, p);
              }
          }
          if (!input.fw_ret_V_max.empty() && input.fw_ret_V_max[0]) {
              writeRasterProjected(*input.fw_ret_V_max[0], outdir + base_path, format, -1, true, do_proj, p);
          }
      }
  } else {
      if(parser.IsArgSet("vxyzout")) {
          std::string base_path = parser.GetValue("vxyzout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_VX.size() && input.fw_ret_VX[i]) {
                  writeRasterProjected(*input.fw_ret_VX[i], outdir + insert_suffix(base_path, "_vx_" + h_str), format, -1, true, do_proj, p);
              }
              if (i < input.fw_ret_VY.size() && input.fw_ret_VY[i]) {
                  writeRasterProjected(*input.fw_ret_VY[i], outdir + insert_suffix(base_path, "_vy_" + h_str), format, -1, true, do_proj, p);
              }
              if (i < input.fw_ret_VZ.size() && input.fw_ret_VZ[i]) {
                  writeRasterProjected(*input.fw_ret_VZ[i], outdir + insert_suffix(base_path, "_vz_" + h_str), format, -1, true, do_proj, p);
              }
          }
      }

      if(parser.IsArgSet("gout")) {
          std::string base_path = parser.GetValue("gout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_GUST.size() && input.fw_ret_GUST[i]) {
                  writeRasterProjected(*input.fw_ret_GUST[i], outdir + insert_suffix(base_path, "_" + h_str), format, -1, true, do_proj, p);
              }
          }
          if (!input.fw_ret_GUST.empty() && input.fw_ret_GUST[0]) {
              writeRasterProjected(*input.fw_ret_GUST[0], outdir + base_path, format, -1, true, do_proj, p);
          }
      }

      if(parser.IsArgSet("pout")) {
          std::string base_path = parser.GetValue("pout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_P.size() && input.fw_ret_P[i]) {
                  writeRasterProjected(*input.fw_ret_P[i], outdir + insert_suffix(base_path, "_" + h_str), format, -1, true, do_proj, p);
              }
          }
          if (!input.fw_ret_P.empty() && input.fw_ret_P[0]) {
              writeRasterProjected(*input.fw_ret_P[0], outdir + base_path, format, -1, true, do_proj, p);
          }
      }

      if(parser.IsArgSet("vtotout")) {
          std::string base_path = parser.GetValue("vtotout", 0);
          for (size_t i = 0; i < num_layers; ++i) {
              std::string h_str = format_layer_height(input.layers_z[i]);
              if (i < input.fw_ret_VX.size() && i < input.fw_ret_VY.size() && i < input.fw_ret_VZ.size()) {
                  calculate_and_write_vtot(input.fw_ret_VX[i], input.fw_ret_VY[i], input.fw_ret_VZ[i], base_path, "_" + h_str);
              }
          }
          if (!input.fw_ret_VX.empty() && !input.fw_ret_VY.empty() && !input.fw_ret_VZ.empty()) {
              calculate_and_write_vtot(input.fw_ret_VX[0], input.fw_ret_VY[0], input.fw_ret_VZ[0], base_path, "");
          }
      }
  }

  return 0;
}
#endif //FWOUTPUT_H
