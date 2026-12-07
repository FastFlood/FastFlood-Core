//
// Created by basti on 09/07/2026.
//

#ifndef FWCALLMODEL_H
#define FWCALLMODEL_H

#include "fwmodelinput.h"
#include "../../model/fastwind/fastwind.h"
#include "../../model/fastwind/fwbuildings.h"
#include <fstream>

inline int FWCallModel(FWInputs &input, bool output_test = false)
{
    if(!input.DEM) return -1;

    FF::coutI << "Run FastWind Model " << std::endl;

    //define variables in which output is going to be stored in 3d
    std::vector<std::shared_ptr<GeoMapf>>  out_velx;
    std::vector<std::shared_ptr<GeoMapf>>  out_vely;
    std::vector<std::shared_ptr<GeoMapf>>  out_velz;
    std::vector<std::shared_ptr<GeoMapf>>  out_gust;
    std::vector<std::shared_ptr<GeoMapf>>  out_p;

    if(!input.VX || !input.VY)
    {
        FF::coutE << "Error: No velocity boundary condition (VX/VY) set. Use -d_vxbcond and -d_vybcond." << std::endl;
        return -1;
    } else if (std::abs(input.angle) > 1e-5f) {
        float angle_rad = input.angle * M_PI / 180.0;
        float cos_a = std::cos(angle_rad);
        float sin_a = std::sin(angle_rad);

        for(int r = 0; r < input.VX->nrRows(); r++)
        {
            for(int c = 0; c < input.VX->nrCols(); c++)
            {
                float vx_orig = input.VX->data[r][c];
                float vy_orig = input.VY->data[r][c];

                // Rotate the velocity vector
                input.VX->data[r][c] = vx_orig * cos_a - vy_orig * sin_a;
                input.VY->data[r][c] = vx_orig * sin_a + vy_orig * cos_a;
            }
        }
        input.angle = 0.0f;
    }
    if (!input.DEM) {
        FF_ERROR(  "Can not run fast wind model without DEM");
        return -1;
    }
    if (!input.BH) {
        FF_ERROR(  "Can not run fast wind model without Building Height");
        return -1;
    }
    if (!input.MANNING) {
        FF_ERROR(  "Can not run fast wind model without Surface Roughness");
        return -1;
    }
    if (!input.VX) {
        FF_ERROR(  "Can not run fast wind model without VX condition");
        return -1;
    }
    if (!input.VY) {
        FF_ERROR(  "Can not run fast wind model without VY condition");
        return -1;
    }

    if (input.layers_z.empty()) {
        input.layers_z = {2, 6, 12, 20, 50, 100, 200, 500};
    }
    if (input.layers_scale.empty()) {
        input.layers_scale = {1, 1, 1, 3, 3, 9, 27, 81};
    }

    // roughness multiplier (-mult_man): applied to a copy so repeated scenario runs do not compound
    std::shared_ptr<GeoMapf> man_use = input.MANNING;
    if (std::fabs(input.mult_man - 1.0) > 1e-9) {
        man_use = std::shared_ptr<GeoMapf>(input.MANNING->GetCopy());
        for (int r = 0; r < man_use->nrRows(); r++) for (int c = 0; c < man_use->nrCols(); c++) {
            if (!pcr::isMV(man_use->data[r][c])) man_use->data[r][c] = static_cast<float>(man_use->data[r][c] * input.mult_man);
        }
        FF::coutI << "Applied roughness multiplier " << input.mult_man << std::endl;
    }
    // the roughness length of every cell (the multiplier applies to it as well); without one the model takes it from
    // Manning's n
    std::shared_ptr<GeoMapf> z0_use = input.Z0;
    if (z0_use && std::fabs(input.mult_man - 1.0) > 1e-9) {
        z0_use = std::shared_ptr<GeoMapf>(input.Z0->GetCopy());
        for (int r = 0; r < z0_use->nrRows(); r++) for (int c = 0; c < z0_use->nrCols(); c++) {
            if (!pcr::isMV(z0_use->data[r][c])) z0_use->data[r][c] = static_cast<float>(z0_use->data[r][c] * input.mult_man);
        }
    }
    // the boundary condition: a wind over land, at 10 m for downloaded data (ERA5-Land, forecasts), over open land
    float ref_height = input.ref_wind_height.value_or(input.bc_downloaded ? 10.0f : 2.0f);
    float ref_z0 = input.bc_ref_roughness.value_or(0.05f);
    // downloaded boundary conditions (ERA5-Land, corrected with stations over land) are the wind over the land of the
    // area: their roughness is the typical roughness of its land (the mean of ln z0 over the cells that are not water),
    // so the land keeps the wind of the boundary condition on average and the sea gets more
    if (!input.bc_ref_roughness.has_value() && input.bc_downloaded && z0_use) {
        double sl = 0.0;
        long n = 0;
        for (int r = 0; r < z0_use->nrRows(); r++) for (int c = 0; c < z0_use->nrCols(); c++) {
            float v = z0_use->data[r][c];
            if (pcr::isMV(v) || !std::isfinite(v) || v <= 0.005f) continue;   // water, snow (0.003) and no data
            sl += std::log(v);
            n++;
        }
        if (n > 0) ref_z0 = std::max(0.03f, std::min(1.0f, (float)(std::exp(sl / n))));
    }
    FF::coutI << "[FastWind] Boundary condition: the wind at " << ref_height << " m over a roughness of " << ref_z0 << " m"
              << (input.bc_profile_mode == 0 ? " (earlier roughness profile)" : " (terrain factor EN 1991-1-4)") << std::endl;

    // buildings: obstacles where the grid resolves them, else part of the urban canopy (fwbuildings.h)
    FWBuildingOptions bopt;
    bopt.resolve_dx = input.urban_resolve_dx;
    bopt.max_building_area = input.urban_max_building_area;
    bopt.plan_fraction = input.urban_plan_fraction;
    FWBuildingSplit bsplit = FWSplitBuildings(input.BH.get(), input.BH_DATA.get(), input.bh_gridded, bopt, input.LU.get());
    if (bsplit.split) {
        FF::coutI << "[FastWind] Buildings at " << input.DEM->cellSizeX() << " m: " << bsplit.n_obstacle << " as obstacles, "
                  << bsplit.n_canopy << " as urban canopy (roughness, displacement, canopy profile)"
                  << (input.bh_gridded ? ", gridded heights with a mean plan fraction of " + std::to_string(bsplit.mean_plan) +
                                         (bsplit.plan_from_lu ? " (from the built-up land use)" : " (from the building cells)") : std::string()) << std::endl;
    }
    if (bsplit.split && bsplit.plan && bsplit.height) {
        double sh = 0.0, sp = 0.0;
        long nb = 0;
        for (int r = 0; r < bsplit.plan->nrRows(); r++) for (int c = 0; c < bsplit.plan->nrCols(); c++) {
            float p = bsplit.plan->data[r][c];
            if (p > 0.0f && p < 1.0f) { sh += bsplit.height->data[r][c]; sp += p; nb++; }
        }
        if (nb > 0) FF::coutI << "[FastWind] Urban canopy: " << nb << " cells, mean building height " << sh / nb << " m, mean plan fraction " << sp / nb << std::endl;
    }
    GeoMapf * bh_model = bsplit.obstacles ? bsplit.obstacles.get() : input.BH.get();
    // the obstacles whose gaps the grid does not resolve: porous (fwbuildings.h)
    std::shared_ptr<GeoMapf> porosity = FWBuildingPorosity(bh_model, 2.0f, input.urban_porosity_cells, input.urban_porosity);
    if (porosity) {
        size_t np = 0, nb = 0;
        double sum = 0.0;
        for (int r = 0; r < porosity->nrRows(); r++) for (int c = 0; c < porosity->nrCols(); c++) {
            if (bh_model->data[r][c] > 2.0f) nb++;
            if (porosity->data[r][c] > 0.0f) { np++; sum += porosity->data[r][c]; }
        }
        if (np > 0) FF::coutI << "[FastWind] Building cells next to gaps the grid does not resolve: " << np << " of " << nb << " porous, mean porosity " << sum / np << std::endl;
    }

    // run the fast wind model
    int ret = FastWind(input.DEM.get(),bh_model,
        man_use.get(),
        input.layers_z,
        input.layers_scale,
        input.VX.get(),input.VY.get(),
        out_velx,out_vely,out_velz,out_p,out_gust, output_test,
        input.n_iters_sweepshadow.value_or(6),
        ref_height,
        input.n_iters_flow.value_or(250),
        input.n_iters_turb.value_or(3),
        input.velocity_deficit_coefficient.value_or(0.5f),
        input.velocity_deficit_angle_strength.value_or(1.0f),
        input.wake_diffusion_rate.value_or(0.25f),
        input.alpha_sq.value_or(0.1f),
        0.25f, 0.41f,
        input.n_iters_momentum.value_or(0),   // momentum step off unless -momentum / -n_iters_momentum
        input.rotor_strength.value_or(0.5f),
        input.urban_displacement.value_or(1.0f),
        input.urban_canopy.value_or(1.0f),
        input.urban_radius.value_or(100.0f),
        input.turbines.empty() ? nullptr : &input.turbines,
        input.mg_levels.value_or(3),          // multigrid on (3 levels) unless -mg_levels 0/1
        input.mg_fine_iters.value_or(0),
        nullptr, nullptr,
        z0_use.get(), ref_z0, input.bc_profile_mode,
        bsplit.split ? bsplit.plan.get() : nullptr,
        bsplit.split ? bsplit.height.get() : nullptr,
        porosity.get(),
        input.urban_wake, input.urban_wake_floor);

    // the layers inside a building (no air): the wind on its roof
    if (ret >= 0 && input.roof_output) {
        FWRoofOutput({&out_velx, &out_vely, &out_velz, &out_gust, &out_p}, input.layers_z, bh_model, porosity.get());
    }

    // WINDMILLS: hub-height wind (2 rotor diameters upstream, so it includes the wakes of other turbines
    // but not the own rotor) and an actuator-disk power estimate, written to windmills_power.csv
    if (ret >= 0 && !input.turbines.empty() && !out_velx.empty()) {
        auto sample = [&](const std::shared_ptr<GeoMapf>& m, double x, double y) -> float {
            int r = static_cast<int>((y - m->north()) / m->cellSizeY()), c = static_cast<int>((x - m->west()) / m->cellSizeX());
            if (r < 0 || c < 0 || r >= m->nrRows() || c >= m->nrCols()) return NAN;
            float v = m->data[r][c]; return pcr::isMV(v) ? NAN : v;
        };
        std::ofstream csv("windmills_power.csv");
        csv << "name,x,y,hub_height,rotor_radius,ct,u_hub_ms,power_kw\n";
        double total_kw = 0.0;
        for (const FWTurbine& t : input.turbines) {
            float wx = sample(input.VX, t.x, t.y), wy = sample(input.VY, t.x, t.y);
            float wm = std::sqrt(wx * wx + wy * wy);
            double xs = t.x, ys = t.y;
            if (wm > 1e-3f) { xs -= 4.0 * t.rotor_radius * wx / wm; ys -= 4.0 * t.rotor_radius * wy / wm; }
            // interpolate |u| between the layers that bracket the hub height
            const std::vector<float>& lz = input.layers_z;
            size_t k = 0; while (k + 1 < lz.size() && lz[k + 1] < t.hub_height) k++;
            size_t k2 = std::min(k + 1, lz.size() - 1);
            auto spd = [&](size_t l) { float a = sample(out_velx[l], xs, ys), b = sample(out_vely[l], xs, ys); return std::sqrt(a * a + b * b); };
            float u1 = spd(k), u2 = spd(k2);
            float w = (k2 == k || lz[k2] <= lz[k]) ? 0.0f : std::max(0.0f, std::min(1.0f, (t.hub_height - lz[k]) / (lz[k2] - lz[k])));
            float u = (1.0f - w) * u1 + w * u2;
            float ct = std::max(0.0f, std::min(0.95f, t.ct));
            float a = 0.5f * (1.0f - std::sqrt(1.0f - ct));
            float cp = 4.0f * a * (1.0f - a) * (1.0f - a);
            double p_kw = 0.0;
            if (std::isfinite(u) && u >= t.cut_in && u <= t.cut_out) {
                p_kw = 0.5 * 1.225 * M_PI * t.rotor_radius * t.rotor_radius * cp * u * u * u / 1000.0;
                if (t.rated_power_kw > 0.0f) p_kw = std::min(p_kw, (double)t.rated_power_kw);
            }
            total_kw += p_kw;
            csv << t.name << "," << t.x << "," << t.y << "," << t.hub_height << "," << t.rotor_radius << "," << t.ct << "," << u << "," << p_kw << "\n";
        }
        FF::coutI << "[FastWind] Windmills: total estimated power " << total_kw / 1000.0 << " MW (see windmills_power.csv)" << std::endl;
    }

    input.fw_ret_VX = out_velx;
    input.fw_ret_VY = out_vely;
    input.fw_ret_VZ = out_velz;
    input.fw_ret_GUST = out_gust;
    input.fw_ret_P = out_p;

    if (out_velx.size() > 0) {
        input.fw_ret_VX_2m = out_velx[0];
        input.fw_ret_VY_2m = out_vely[0];
        input.fw_ret_VZ_2m = out_velz[0];
        input.fw_ret_GUST_2m = out_gust[0];
        input.fw_ret_P_2m = out_p[0];
    }
    if (out_velx.size() > 1) {
        input.fw_ret_VX_8m = out_velx[1];
        input.fw_ret_VY_8m = out_vely[1];
        input.fw_ret_VZ_8m = out_velz[1];
        input.fw_ret_GUST_8m = out_gust[1];
        input.fw_ret_P_8m = out_p[1];
    }
    if (out_velx.size() > 2) {
        input.fw_ret_VX_20m = out_velx[2];
        input.fw_ret_VY_20m = out_vely[2];
        input.fw_ret_VZ_20m = out_velz[2];
        input.fw_ret_GUST_20m = out_gust[2];
        input.fw_ret_P_20m = out_p[2];
    }
    if (out_velx.size() > 3) {
        input.fw_ret_VX_100m = out_velx[3];
        input.fw_ret_VY_100m = out_vely[3];
        input.fw_ret_VZ_100m = out_velz[3];
        input.fw_ret_GUST_100m = out_gust[3];
        input.fw_ret_P_100m = out_p[3];
    }

     return ret;
}
#endif //FWCALLMODEL_H
