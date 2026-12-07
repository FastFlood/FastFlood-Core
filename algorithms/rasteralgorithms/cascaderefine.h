#ifndef CASCADEREFINE_H
#define CASCADEREFINE_H

#include "map/map.h"
#include <array>
#include <limits>
#include "fastflood/upscale.h"
#include "fastflood/oceanfill.h"


#define ARTIFICIAL_FLOW_BASE_ITERS 5

inline void UpscaleArtificialFlow(GeoMapf * DEM,
                            GeoMapf * H,
                            int iter,
                            float couranti, bool do_stable = false)
{


    //then the diffusive max wave
    GeoMapf *map = H;
    GeoMapf *map2 = DEM->GetCopy0();

    GeoMapf *qxml = DEM->GetCopy0();
    GeoMapf *qyml = DEM->GetCopy0();
    GeoMapf *qxmr = DEM->GetCopy0();
    GeoMapf *qymr = DEM->GetCopy0();


    const float coeff_boundary = 0.5;


    float dx = DEM->cellSizeX();

    GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
    {
        for(int c = 0; c < DEM->data.nr_cols();c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                map->data[r][c] = (!pcr::isMV(H->data[r][c]))? H->Drc : 0.0;
                map2->data[r][c] = map->data[r][c];
            }
        }
    });

    GetTPool().waitext();

    //std::cout <<  H << " " << DEM << " " << iter << " " << couranti << " start itersations " << std::endl;

    for(int i = 0; i < iter; i++)
    {
        //writeRaster(*H,"h_" + to_string<int>(i)+".tif");

        float courant = couranti;

        float fac_sourcelimit = 1.0;//std::max(0.0,std::min(1.0,0.2  * (5.0 - (((float)(iter)) - (float)(i)))));
        int ramp_steps = std::min(6, iter / 2);
        if(ramp_steps > 0 && i >= iter - ramp_steps)
        {
            fac_sourcelimit= 1.0;
            float in = (float)(i - (iter - ramp_steps) + 1);
            courant = couranti * ((1.0f - in/(float)ramp_steps)*1.0f) + (in/(float)ramp_steps) * 0.25f * couranti;
            FF::cout << "iter " << i << " " << courant << "  " << fac_sourcelimit <<  std::endl;
        }
        {
            GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
            {


                float sl;
                float dem,dem_xl,dem_xr,dem_yl,dem_yr;
                float h, h_xl, h_xr, h_yl, h_yr;
                float hn, qmax_xr,qmax_xl,qmax_yl,qmax_yr,signx,signy,vx,vy,qx,qy,sxl,syl,sxr,syr;
                bool mv_xl,mv_xr,mv_yl,mv_yr;
                float qmaxx, qmaxy;

                for(int c = DEM->data.nr_cols() -1; c > -1 ;c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {

                        //reset variables
                        hn = 0.0;
                        qmax_xr = 0.0;
                        qmax_xl = 0.0;
                        qmax_yl = 0.0;
                        qmax_yr = 0.0;
                        signx = 0.0;
                        signy = 0.0;
                        vx = 0.0;
                        vy = 0.0;
                        qx = 0.0;
                        qy = 0.0;
                        sxl = 0.0;
                        syl = 0.0;
                        sxr = 0.0;
                        syr = 0.0;
                        mv_xl = false;
                        mv_xr = false;
                        mv_yl = false;
                        mv_yr = false;

                        dem =DEM->data[r][c];

                        //slope
                        if(c > 0)
                        {
                            dem_xl = pcr::isMV(DEM->data[r][c-1])?dem:DEM->data[r][c-1];
                        }else {
                            dem_xl = dem;
                        }
                        if(c < DEM->nrCols()-1)
                        {
                            dem_xr = pcr::isMV(DEM->data[r][c+1])?dem:DEM->data[r][c+1];
                        }else {
                            dem_xr = dem;
                        }
                        if(r > 0)
                        {
                            dem_yl = pcr::isMV(DEM->data[r-1][c])?dem:DEM->data[r-1][c];
                        }else {
                            dem_yl = dem;
                        }
                        if(r < DEM->nrRows()-1)
                        {
                            dem_yr = pcr::isMV(DEM->data[r+1][c])?dem:DEM->data[r+1][c];
                        }else {
                            dem_yr = dem;

                        }

                        h = map->Drc;

                        if(c > 0)
                        {
                            h_xl = pcr::isMV(map->data[r][c-1])? coeff_boundary*h:map->data[r][c-1];
                        }else {
                            h_xl = coeff_boundary*h;
                        }
                        if(c < DEM->nrCols()-1)
                        {
                            h_xr = pcr::isMV(map->data[r][c+1])?coeff_boundary*h:map->data[r][c+1];
                        }else {
                            h_xr = coeff_boundary*h;
                        }
                        if(r > 0)
                        {
                            h_yl = pcr::isMV(map->data[r-1][c])?coeff_boundary*h:map->data[r-1][c];
                        }else {
                            h_yl = coeff_boundary*h;
                        }
                        if(r < DEM->nrRows()-1)
                        {
                            h_yr = pcr::isMV(map->data[r+1][c])?coeff_boundary*h:map->data[r+1][c];
                        }else {
                            h_yr = coeff_boundary*h;
                        }


                        sxl = -((h_xl +dem_xl)-(h+dem));
                        syl = -((h_yl +dem_yl)-(h+dem));
                        sxr = -((h_xr +dem_xr)-(h+dem));
                        syr = -((h_yr +dem_yr)-(h+dem));


                        float sxz = (dem_xr)-(dem_xl);
                        float syz = (dem_yr)-(dem_yl);
                        //velocity
                        sl = std::max(0.0f,sxl) + std::max(0.0f,syl) + std::max(0.0f,sxr) + std::max(0.0f,syr);
                        float slz = std::sqrt(sxz*sxz + syz*syz);
                        //for large grid cell sizes, we dont move flash flood waters in slopy terrain so much
                        float fac_slope = 1.0;//std::min(std::min(1.0f,std::max(0.0f,((dx-40.0f)/80.0f))),10.0f * (h/slz));


                        //flux limiter: separate Courant transport from flat-surface equilibrium bound
                        qmax_xl = 0.5f * std::max(0.0f, sxl);
                        qmax_xr = 0.5f * std::max(0.0f, sxr);
                        qmax_yl = 0.5f * std::max(0.0f, syl);
                        qmax_yr = 0.5f * std::max(0.0f, syr);

                        //change height
                        float inv_sl = 1.0f / std::max(1e-12f, sl);
                        qxml->data[r][c] = std::min(courant * h, qmax_xl) * (std::max(0.0f, sxl) * inv_sl);
                        qxmr->data[r][c] = std::min(courant * h, qmax_xr) * (std::max(0.0f, sxr) * inv_sl);
                        qyml->data[r][c] = std::min(courant * h, qmax_yl) * (std::max(0.0f, syl) * inv_sl);
                        qymr->data[r][c] = std::min(courant * h, qmax_yr) * (std::max(0.0f, syr) * inv_sl);

                    }
                }
            });

            GetTPool().waitext();

            GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
            {

                for(int c = DEM->data.nr_cols() -1; c > -1 ;c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        float qxl = qxml->data[r][c];
                        float qyl = qyml->data[r][c];
                        float qxr = qxmr->data[r][c];
                        float qyr = qymr->data[r][c];
                        map2->data[r][c] = std::max(0.0f,map->data[r][c] - qxl - qyl - qxr - qyr);

                        if(c > 0)
                        {
                            map2->data[r][c] += qxmr->data[r][c-1];
                        }
                        if(c < DEM->nrCols() -1)
                        {
                            map2->data[r][c] += qxml->data[r][c+1];
                        }

                        if(r > 0)
                        {
                            map2->data[r][c] += qymr->data[r-1][c];
                        }
                        if(r < DEM->nrRows() -1)
                        {
                            map2->data[r][c] += qyml->data[r+1][c];
                        }

                    }
                }
            });

            GetTPool().waitext();

        }

        GeoMapf* temp = map2;
        map2 = map;
        map = temp;
        /*GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                map->data[r][c] = map2->data[r][c];
            }
        });*/

    }

    if(map2 != H)
    {
        delete map2;
    }else
    {
        GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                H->data[r][c] = map->data[r][c];
            }
        });
        GetTPool().waitext();
        delete map;
    }
    delete qxml;
    delete qyml;
    delete qxmr;
    delete qymr;
}

inline void UpscaleArtificialFlowCulverts(GeoMapf * DEM,
                            GeoMapf * H,
                            int iter,
                            float couranti, bool do_stable = false,
                            GeoMapf * culvid = nullptr,
                            const std::vector<float>& culvert_q = {},
                            const std::vector<float>& culvert_fraction = {},
                            const std::vector<float>& culverts_source_row = {},
                            const std::vector<float>& culverts_source_col = {},
                            const std::vector<float>& culverts_target_row = {},
                            const std::vector<float>& culverts_target_col = {})
{


    //then the diffusive max wave
    GeoMapf *map = H;
    GeoMapf *map2 = DEM->GetCopy0();

    GeoMapf *qxml = DEM->GetCopy0();
    GeoMapf *qyml = DEM->GetCopy0();
    GeoMapf *qxmr = DEM->GetCopy0();
    GeoMapf *qymr = DEM->GetCopy0();
    GeoMapf *qculv_map = DEM->GetCopy0();
    GeoMapf *qculv_target_map = DEM->GetCopy0();


    const float coeff_boundary = 0.5;


    float dx = DEM->cellSizeX();

    GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
    {
        for(int c = 0; c < DEM->data.nr_cols();c++)
        {
            if(!pcr::isMV(DEM->data[r][c]))
            {
                map->data[r][c] = (!pcr::isMV(H->data[r][c]))? H->Drc : 0.0;
                map2->data[r][c] = map->data[r][c];
                qculv_map->data[r][c] = 0.0;
                qculv_target_map->data[r][c] = 0.0;
            }
        }
    });

    GetTPool().waitext();

    std::cout <<  H << " " << DEM << " " << iter << " " << couranti << " start iterations " << std::endl;

    for(int i = 0; i < iter; i++)
    {
        float courant = couranti;

        float fac_sourcelimit = 1.0;//std::max(0.0,std::min(1.0,0.2  * (5.0 - (((float)(iter)) - (float)(i)))));
        int ramp_steps = std::min(6, iter / 2);
        if(ramp_steps > 0 && i >= iter - ramp_steps)
        {
            fac_sourcelimit= 1.0;
            float in = (float)(i - (iter - ramp_steps) + 1);
            courant = couranti * ((1.0f - in/(float)ramp_steps)*1.0f) + (in/(float)ramp_steps) * 0.25f * couranti;
            FF::cout << "iter " << i << " " << courant << "  " << fac_sourcelimit <<  std::endl;
        }
        {
            GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
            {
                float sl;
                float dem,dem_xl,dem_xr,dem_yl,dem_yr;
                float h, h_xl, h_xr, h_yl, h_yr;
                float hn, qmax_xr,qmax_xl,qmax_yl,qmax_yr,signx,signy,vx,vy,qx,qy,sxl,syl,sxr,syr;
                bool mv_xl,mv_xr,mv_yl,mv_yr;
                float qmaxx, qmaxy;

                for(int c = DEM->data.nr_cols() -1; c > -1 ;c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {

                        //reset variables
                        hn = 0.0;
                        qmax_xr = 0.0;
                        qmax_xl = 0.0;
                        qmax_yl = 0.0;
                        qmax_yr = 0.0;
                        signx = 0.0;
                        signy = 0.0;
                        vx = 0.0;
                        vy = 0.0;
                        qx = 0.0;
                        qy = 0.0;
                        sxl = 0.0;
                        syl = 0.0;
                        sxr = 0.0;
                        syr = 0.0;
                        mv_xl = false;
                        mv_xr = false;
                        mv_yl = false;
                        mv_yr = false;

                        dem =DEM->data[r][c];

                        //slope
                        if(c > 0)
                        {
                            dem_xl = pcr::isMV(DEM->data[r][c-1])?dem:DEM->data[r][c-1];
                        }else {
                            dem_xl = dem;
                        }
                        if(c < DEM->nrCols()-1)
                        {
                            dem_xr = pcr::isMV(DEM->data[r][c+1])?dem:DEM->data[r][c+1];
                        }else {
                            dem_xr = dem;
                        }
                        if(r > 0)
                        {
                            dem_yl = pcr::isMV(DEM->data[r-1][c])?dem:DEM->data[r-1][c];
                        }else {
                            dem_yl = dem;
                        }
                        if(r < DEM->nrRows()-1)
                        {
                            dem_yr = pcr::isMV(DEM->data[r+1][c])?dem:DEM->data[r+1][c];
                        }else {
                            dem_yr = dem;

                        }

                        h = map->Drc;

                        if(c > 0)
                        {
                            h_xl = pcr::isMV(map->data[r][c-1])? coeff_boundary*h:map->data[r][c-1];
                        }else {
                            h_xl = coeff_boundary*h;
                        }
                        if(c < DEM->nrCols()-1)
                        {
                            h_xr = pcr::isMV(map->data[r][c+1])?coeff_boundary*h:map->data[r][c+1];
                        }else {
                            h_xr = coeff_boundary*h;
                        }
                        if(r > 0)
                        {
                            h_yl = pcr::isMV(map->data[r-1][c])?coeff_boundary*h:map->data[r-1][c];
                        }else {
                            h_yl = coeff_boundary*h;
                        }
                        if(r < DEM->nrRows()-1)
                        {
                            h_yr = pcr::isMV(map->data[r+1][c])?coeff_boundary*h:map->data[r+1][c];
                        }else {
                            h_yr = coeff_boundary*h;
                        }


                        sxl = -((h_xl +dem_xl)-(h+dem));
                        syl = -((h_yl +dem_yl)-(h+dem));
                        sxr = -((h_xr +dem_xr)-(h+dem));
                        syr = -((h_yr +dem_yr)-(h+dem));


                        float sxz = (dem_xr)-(dem_xl);
                        float syz = (dem_yr)-(dem_yl);
                        //velocity
                        sl = std::max(0.0f,sxl) + std::max(0.0f,syl) + std::max(0.0f,sxr) + std::max(0.0f,syr);
                        float slz = std::sqrt(sxz*sxz + syz*syz);
                        //for large grid cell sizes, we dont move flash flood waters in slopy terrain so much
                        float fac_slope = 1.0;//std::min(std::min(1.0f,std::max(0.0f,((dx-40.0f)/80.0f))),10.0f * (h/slz));


                        //flux limiter: separate Courant transport from flat-surface equilibrium bound
                        qmax_xl = 0.5f * std::max(0.0f, sxl);
                        qmax_xr = 0.5f * std::max(0.0f, sxr);
                        qmax_yl = 0.5f * std::max(0.0f, syl);
                        qmax_yr = 0.5f * std::max(0.0f, syr);

                        //change height
                        float inv_sl = 1.0f / std::max(1e-12f, sl);
                        qxml->data[r][c] = std::min(courant * h, qmax_xl) * (std::max(0.0f, sxl) * inv_sl);
                        qxmr->data[r][c] = std::min(courant * h, qmax_xr) * (std::max(0.0f, sxr) * inv_sl);
                        qyml->data[r][c] = std::min(courant * h, qmax_yl) * (std::max(0.0f, syl) * inv_sl);
                        qymr->data[r][c] = std::min(courant * h, qmax_yr) * (std::max(0.0f, syr) * inv_sl);

                        float q_culv = 0.0f;
                        if (culvid != nullptr && (int)culvid->data[r][c] >= 0)
                        {
                            int idc = (int)culvid->data[r][c];
                            if (r == (int)culverts_source_row[idc] && c == (int)culverts_source_col[idc])
                            {
                                q_culv = 0.5 * h * (culvert_fraction[idc] / 100.0f);
                                float cell_area = dx * std::abs(DEM->cellSizeY());
                                float q_limit = (culvert_q[idc] * 60.0f) / std::max(1e-6f, cell_area);
                                if (q_culv > q_limit)
                                {
                                    q_culv = q_limit;
                                }
                            }
                        }
                        qculv_map->data[r][c] = q_culv;

                    }
                }
            });

            GetTPool().waitext();
            //culverts, with physically bounded flows: per iteration the culvert takes (besides its capacity, q_limit above)
            // - at most what makes the water levels at the inlet and the outlet equal (the means over their 3x3 cells),
            // - at most what raises the outlet to the normal depth of the culvert's capacity flow over the outlet (Manning,
            //   3 cells wide, the ground slope there): the outlet never stands as a bump above its surroundings,
            // - at most 10% of the water around the inlet, drawn from the 3x3 inlet cells in proportion to their depth:
            //   only a subtle dip at the inflow point.
            //The takes go through the flux limiter below with the other outflows; the outlet then gets exactly what was
            //taken (culvert_takes), over its 3x3 cells in equal parts.
            std::vector<std::vector<std::array<float,3>>> culvert_takes(culvert_q.size());
            for (size_t idc = 0; idc < culvert_q.size(); idc++)
            {
                const int r_src = (int)culverts_source_row[idc], c_src = (int)culverts_source_col[idc];
                const int r_tgt = (int)culverts_target_row[idc], c_tgt = (int)culverts_target_col[idc];
                if(r_src < 0 || c_src < 0 || r_src >= DEM->nrRows() || c_src >= DEM->nrCols()) continue;
                //(the culvert that took the water at this inlet, see culvid)
                if(culvid == nullptr || (int)culvid->data[r_src][c_src] != (int)idc) continue;
                float q = qculv_map->data[r_src][c_src];
                qculv_map->data[r_src][c_src] = 0.0f;
                if(!(q > 0.0f) || r_tgt < 0 || c_tgt < 0 || r_tgt >= DEM->nrRows() || c_tgt >= DEM->nrCols()) continue;
                auto around = [&](int r0, int c0, auto && f)
                {
                    for(int dr = -1; dr <= 1; dr++)
                    {
                        for(int dc = -1; dc <= 1; dc++)
                        {
                            const int rn = r0 + dr, cn = c0 + dc;
                            if(rn < 0 || cn < 0 || rn >= DEM->nrRows() || cn >= DEM->nrCols() || pcr::isMV(DEM->data[rn][cn])) continue;
                            f(rn,cn,DEM->data[rn][cn],pcr::isMV(map->data[rn][cn])? 0.0f : std::max(0.0f,map->data[rn][cn]));
                        }
                    }
                };
                int n_in = 0, n_out = 0;
                double l_in = 0.0, h_in = 0.0, l_out = 0.0, z_out = 0.0;
                float z_min = std::numeric_limits<float>::max(), z_max = -std::numeric_limits<float>::max();
                around(r_src,c_src,[&](int, int, float z, float h){ n_in++; l_in += z + h; h_in += h; });
                around(r_tgt,c_tgt,[&](int, int, float z, float h){ n_out++; l_out += z + h; z_out += z; z_min = std::min(z_min,z); z_max = std::max(z_max,z); });
                if(n_in == 0 || n_out == 0 || !(h_in > 0.0)) continue;
                l_in /= n_in; l_out /= n_out; z_out /= n_out;
                //(equal levels at most)
                q = std::min(q,(float)std::max(0.0,0.5 * (l_in - l_out)/(1.0/n_in + 1.0/n_out)));
                //(the outlet at most at the normal depth of the capacity flow)
                const double slope = std::min(0.1,std::max(0.001,(double)(z_max - z_min)/(2.0 * std::fabs(dx))));
                const double h_q = std::pow(std::max(0.0f,culvert_q[idc]) * 0.035/(3.0 * std::fabs(dx) * std::sqrt(slope)),0.6);
                q = std::min(q,(float)std::max(0.0,n_out * (z_out + h_q - l_out)));
                //(a subtle dip at the inlet)
                q = std::min(q,(float)(0.1 * h_in));
                if(!(q > 0.0f)) continue;
                around(r_src,c_src,[&](int rn, int cn, float, float h)
                {
                    if(!(h > 0.0f)) return;
                    const float t = q * (float)(h/h_in);
                    qculv_map->data[rn][cn] += t;
                    culvert_takes[idc].push_back({(float)(rn * DEM->nrCols() + cn),t,0.0f});
                });
            }
            //(the total take of every cell before the flux limiter, to know which part of each take went through)
            for(auto & tk : culvert_takes)
            {
                for(auto & e : tk)
                {
                    const int idx = (int)e[0];
                    e[2] = qculv_map->data[idx / DEM->nrCols()][idx % DEM->nrCols()];
                }
            }

            GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
            {
                for(int c = 0; c < DEM->data.nr_cols();c++)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        qculv_target_map->data[r][c] = 0.0;

                        float qxl = qxml->data[r][c];
                        float qyl = qyml->data[r][c];
                        float qxr = qxmr->data[r][c];
                        float qyr = qymr->data[r][c];
                        float q_c = qculv_map->data[r][c];
                        float h = map->data[r][c];

                        float q_total = qxl + qyl + qxr + qyr + q_c;
                        if (q_total > h && q_total > 1e-12f)
                        {
                            float factor = h / q_total;
                            qxml->data[r][c] = qxl * factor;
                            qyml->data[r][c] = qyl * factor;
                            qxmr->data[r][c] = qxr * factor;
                            qymr->data[r][c] = qyr * factor;
                            qculv_map->data[r][c] = q_c * factor;
                        }
                    }
                }
            });

            GetTPool().waitext();

            //culvert outflow: what the inlet cells gave after the flux limiter, over the outlet cell and its 8 neighbours
            for (size_t idc = 0; idc < culvert_takes.size(); idc++)
            {
                if(culvert_takes[idc].empty()) continue;
                float q = 0.0f;
                for(const auto & e : culvert_takes[idc])
                {
                    const int idx = (int)e[0];
                    const float now = qculv_map->data[idx / DEM->nrCols()][idx % DEM->nrCols()];
                    q += (e[2] > 0.0f)? e[1] * std::min(1.0f,now/e[2]) : 0.0f;
                }
                const int r_tgt = (int)culverts_target_row[idc], c_tgt = (int)culverts_target_col[idc];
                int n_out = 0;
                for(int pass = 0; pass < 2; pass++)
                {
                    for(int dr = -1; dr <= 1; dr++)
                    {
                        for(int dc = -1; dc <= 1; dc++)
                        {
                            const int rn = r_tgt + dr, cn = c_tgt + dc;
                            if(rn < 0 || cn < 0 || rn >= DEM->nrRows() || cn >= DEM->nrCols() || pcr::isMV(DEM->data[rn][cn])) continue;
                            if(pass == 0) n_out++;
                            else qculv_target_map->data[rn][cn] += q/n_out;
                        }
                    }
                    if(n_out == 0) break;
                }
            }
            GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
            {

                for(int c = DEM->data.nr_cols() -1; c > -1 ;c--)
                {
                    if(!pcr::isMV(DEM->data[r][c]))
                    {
                        float qxl = qxml->data[r][c];
                        float qyl = qyml->data[r][c];
                        float qxr = qxmr->data[r][c];
                        float qyr = qymr->data[r][c];
                        float q_c = qculv_map->data[r][c];
                        map2->data[r][c] = std::max(0.0f,map->data[r][c] - qxl - qyl - qxr - qyr - q_c);



                        if(c > 0)
                        {
                            map2->data[r][c] += qxmr->data[r][c-1];
                        }
                        if(c < DEM->nrCols() -1)
                        {
                            map2->data[r][c] += qxml->data[r][c+1];
                        }

                        if(r > 0)
                        {
                            map2->data[r][c] += qymr->data[r-1][c];
                        }
                        if(r < DEM->nrRows() -1)
                        {
                            map2->data[r][c] += qyml->data[r+1][c];
                        }

                        map2->data[r][c] += qculv_target_map->data[r][c];

                    }
                }
            });

            GetTPool().waitext();

        }

        GeoMapf* temp = map2;
        map2 = map;
        map = temp;
        /*GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                map->data[r][c] = map2->data[r][c];
            }
        });*/

    }

    if(map2 != H)
    {
        delete map2;
    }else
    {
        GetTPool().parallel_for(0,DEM->nrRows(),[&](int r)
        {
            for(int c = 0; c < DEM->data.nr_cols();c++)
            {
                H->data[r][c] = map->data[r][c];
            }
        });
        GetTPool().waitext();
        delete map;
    }
    delete qxml;
    delete qyml;
    delete qxmr;
    delete qymr;
    delete qculv_map;
    delete qculv_target_map;
}
#include "iogdal.h"


inline GeoMapf * CascadeRefine(   GeoMapf * wh_lr,
                                GeoMapf * dem_hr,
                                int quality,
                                bool has_ocean =false,
                                float ocean_level = 0.0,
                                bool do_wave = false,
                                float wave_h = 0.0f,
                                float wave_freq = 0.0f,
                                GeoMapf * manning_hr = nullptr
)
{
    //writeRaster(*dem_hr,"whdem_hr.tif");
    //writeRaster(*wh_lr,"wh_lr.tif");
    float dx = wh_lr->CellSizeXApproximateMeters();
    float dx2 = dem_hr->CellSizeXApproximateMeters();

    std::cout << "cascade refine " << wh_lr << " " << dem_hr << " " << dx << "  " << dx2 << std::endl;
    double ratio = dx/std::max(1e-6f,dx2);
    std::vector<GeoMapf *> dems;
    std::vector<GeoMapf *> whs;

    GeoMapf* dem_last = dem_hr;
    dems.push_back(dem_hr);
    whs.push_back(dem_last->GetCopy0());
    if(ratio <= 2.0)
    {

    }else
    {
        while(ratio > 3.0)
        {

            GeoMapf*dem_n =dem_last->GetCopy0Cascade(2);
            CreateMapCascadeMin( dem_last,dem_n,2);
            //CreateMapCascadeAvg( dem_last,dem_n,2);

            dems.insert(dems.begin(),dem_n);
            whs.insert(whs.begin(),dem_n->GetCopy0());
            ratio = ratio / 2.0;
            dem_last=dem_n;

        }
    }

    for(int i = 0; i < dems.size(); i++)
    {
        //writeRaster(*dems[i], "dem_test_"+to_string<int>(i)+".tif");
        //resample input
        if(i == 0)
        {
            WarpMapToTarget({whs[i]},{wh_lr},"nearest");

        }else
        {


            GetTPool().parallel_for(0,whs[i]->nrRows(),[&](int r) {
                    for(int c = 0; c < whs[i]->Cols(); c++)
                    {
                        if(!pcr::isMV(dems[i]->data[r][c]))
                        {
                            int r2 = std::max(0,std::min(whs[i-1]->Rows()-1,r/2));
                            int c2 = std::max(0,std::min(whs[i-1]->Cols()-1,c/2));
                            whs[i]->data[r][c] = whs[i-1]->data[r2][c2];
                        }else
                        {
                            whs[i]->data[r][c] = 0.f;
                        }
                    }
            });
            GetTPool().waitext();
        }

        float dxi = dems[i]->CellSizeXApproximateMeters();


        //writeRaster(*whs[i], "wh_test_"+to_string<int>(i)+".tif");
        UpscaleArtificialFlow(dems[i],whs[i],
                              ARTIFICIAL_FLOW_BASE_ITERS + quality * 1 + (i ==dems.size()-1?15:std::max(3,i*2))+(i ==dems.size()-2?15:0),
                              std::min(i ==dems.size()-1 ? 0.25: 0.25,0.5 / (dxi > 50.0f?std::sqrt(1.0f+(dxi-50.0f)/50.0f):1.0f)),
                              i==dems.size()-1? true:false);

    }

    //last DEM is always the one provided as the input arg, and not owned here
    for(int i = 0; i < dems.size()-1; i++)
    {
        delete dems[i];
    }

    for(int i = 0; i < whs.size() - 1; i++)
    {
        delete whs[i];
    }
    //delete all except final wh map

    //writeRaster(*whs[whs.size()-1],"wh_lr2.tif");

    //return this

    if(has_ocean || do_wave)
    {
        GeoMapf * WHO = nullptr;
        if(do_wave)
        {
            GeoMapf * N = manning_hr;
            bool created_n = false;
            if(N == nullptr || N->nrRows() != dem_hr->nrRows() || N->nrCols() != dem_hr->nrCols())
            {
                N = dem_hr->GetCopy0();
                for(int r = 0; r < N->nrRows(); r++)
                {
                    for(int c = 0; c < N->nrCols(); c++)
                    {
                        if(!pcr::isMV(N->data[r][c]))
                        {
                            N->data[r][c] = 0.03f;
                        }
                    }
                }
                created_n = true;
            }
            WHO = do_fill_ocean_wave_decay(dem_hr, N, wave_h, wave_freq, ocean_level, 40, 1.35f);
            if(created_n)
            {
                delete N;
            }
        }
        else
        {
            WHO = do_fill_ocean(dem_hr, ocean_level, 40);
        }

        if(WHO != nullptr)
        {
            GeoMapf * map = whs[whs.size()-1];
            GetTPool().parallel_for(0,map->nrRows(),[&](int r) {
                    for(int c = 0; c < map->Cols(); c++)
                    {
                        if(!pcr::isMV(map->data[r][c]))
                        {
                            map->data[r][c] = std::max(map->data[r][c],WHO->data[r][c]);
                        }
                    }
            });
            GetTPool().waitext();
            delete WHO;
        }
    }
    return whs[whs.size()-1];
}

inline GeoMapf * CascadeRefineCulverts(   GeoMapf * wh_lr,
                                GeoMapf * dem_hr,
                                int quality,
                                bool has_ocean =false,
                                float ocean_level = 0.0,
                                int n_culvert = 0,
                                float * culvert_q = 0,
                                float * culvert_fraction = 0,
                                float * culverts_source_row = 0,
                                float * culverts_source_col = 0,
                                float * culverts_target_row = 0,
                                float * culverts_target_col = 0,
                                bool do_wave = false,
                                float wave_h = 0.0f,
                                float wave_freq = 0.0f,
                                GeoMapf * manning_hr = nullptr
)
{
    std::cout << "cascade refine " << wh_lr << " " << dem_hr << std::endl;
    float dx = wh_lr->CellSizeXApproximateMeters();
    float dx2 = dem_hr->CellSizeXApproximateMeters();

    double ratio = dx/std::max(1e-6f,dx2);
    std::vector<GeoMapf *> dems;
    std::vector<GeoMapf *> whs;
    std::vector<GeoMapf *> culvids;

    std::vector<std::vector<float>> list_culverts_q;
    std::vector<std::vector<float>> list_culverts_fraction;
    std::vector<std::vector<float>> list_culverts_source_row;
    std::vector<std::vector<float>> list_culverts_source_col;
    std::vector<std::vector<float>> list_culverts_target_row;
    std::vector<std::vector<float>> list_culverts_target_col;

    GeoMapf* dem_last = dem_hr;
    dems.push_back(dem_hr);
    whs.push_back(dem_last->GetCopy0());
    if(ratio <= 2.0)
    {

    }else
    {
        while(ratio > 3.0)
        {

            GeoMapf*dem_n =dem_last->GetCopy0Cascade(2);
            CreateMapCascadeMin( dem_last,dem_n,2);
            //CreateMapCascadeAvg( dem_last,dem_n,2);

            dems.insert(dems.begin(),dem_n);
            whs.insert(whs.begin(),dem_n->GetCopy0());
            ratio = ratio / 2.0;
            dem_last=dem_n;

        }
    }

    // Allocate and populate culvid maps and culvert properties lists for each resolution
    culvids.resize(dems.size());
    list_culverts_q.resize(dems.size());
    list_culverts_fraction.resize(dems.size());
    list_culverts_source_row.resize(dems.size());
    list_culverts_source_col.resize(dems.size());
    list_culverts_target_row.resize(dems.size());
    list_culverts_target_col.resize(dems.size());

    for(size_t i = 0; i < dems.size(); i++)
    {
        culvids[i] = dems[i]->GetCopy0();
        
        double ratio_r = (double)dems[i]->Rows() / (double) wh_lr->Rows();
        double ratio_c = (double)dems[i]->Cols() / (double)  wh_lr->Cols();

        std::cout << "ratio's culvert map "<< ratio_c << " " << ratio_r << std::endl;

        std::vector<float> res_q;
        std::vector<float> res_fraction;
        std::vector<float> res_source_row;
        std::vector<float> res_source_col;
        std::vector<float> res_target_row;
        std::vector<float> res_target_col;

        std::vector<std::vector<int>> src_map(dems[i]->Rows(), std::vector<int>(dems[i]->Cols(), -1));

        for(int j = 0; j < n_culvert; j++)
        {
            float q = culvert_q[j];
            float fraction = culvert_fraction[j];
            float diff_r = culverts_target_row[j] - culverts_source_row[j];
            float diff_c = culverts_target_col[j] - culverts_source_col[j];

            int r_src_new = std::max(0, std::min((int)(culverts_source_row[j] * ratio_r), dems[i]->Rows() - 1));
            int c_src_new = std::max(0, std::min((int)(culverts_source_col[j] * ratio_c), dems[i]->Cols() - 1));

            int r_tgt_new = std::max(0, std::min((int)(culverts_target_row[j] * ratio_r), dems[i]->Rows() - 1));
            int c_tgt_new = std::max(0, std::min((int)(culverts_target_col[j] * ratio_c), dems[i]->Cols() - 1));

            // Ensure the target is at least 1 pixel removed in the original direction
            if (diff_r > 0.0f) {
                r_tgt_new = std::max(r_tgt_new, r_src_new + 1);
            } else if (diff_r < 0.0f) {
                r_tgt_new = std::min(r_tgt_new, r_src_new - 1);
            }

            if (diff_c > 0.0f) {
                c_tgt_new = std::max(c_tgt_new, c_src_new + 1);
            } else if (diff_c < 0.0f) {
                c_tgt_new = std::min(c_tgt_new, c_src_new - 1);
            }

            r_tgt_new = std::max(0, std::min(r_tgt_new, dems[i]->Rows() - 1));
            c_tgt_new = std::max(0, std::min(c_tgt_new, dems[i]->Cols() - 1));

            // Overwrite collision at source only if new q is higher
            int existing_id = src_map[r_src_new][c_src_new];
            if (existing_id >= 0)
            {
                if (q > res_q[existing_id])
                {
                    res_q[existing_id] = q;
                    res_fraction[existing_id] = fraction;
                    res_source_row[existing_id] = (float)r_src_new;
                    res_source_col[existing_id] = (float)c_src_new;
                    res_target_row[existing_id] = (float)r_tgt_new;
                    res_target_col[existing_id] = (float)c_tgt_new;
                }
            }
            else
            {
                int new_id = res_q.size();
                res_q.push_back(q);
                res_fraction.push_back(fraction);
                res_source_row.push_back((float)r_src_new);
                res_source_col.push_back((float)c_src_new);
                res_target_row.push_back((float)r_tgt_new);
                res_target_col.push_back((float)c_tgt_new);
                src_map[r_src_new][c_src_new] = new_id;
            }
        }

        // Fill culvid map for this resolution
        for (int r = 0; r < dems[i]->Rows(); r++) {
            for (int c = 0; c < dems[i]->Cols(); c++) {
                culvids[i]->data[r][c] = -1.0;
            }
        }

        for (size_t k = 0; k < res_q.size(); k++) {
            int r_s = (int)res_source_row[k];
            int c_s = (int)res_source_col[k];
            int r_t = (int)res_target_row[k];
            int c_t = (int)res_target_col[k];
            culvids[i]->data[r_s][c_s] = (float)k;
            culvids[i]->data[r_t][c_t] = (float)k;
        }

        list_culverts_q[i] = res_q;
        list_culverts_fraction[i] = res_fraction;
        list_culverts_source_row[i] = res_source_row;
        list_culverts_source_col[i] = res_source_col;
        list_culverts_target_row[i] = res_target_row;
        list_culverts_target_col[i] = res_target_col;
    }

    for(int i = 0; i < dems.size(); i++)
    {
        writeRaster(*dems[i], "dem_test_"+to_string<int>(i)+".tif");
        writeRaster(*culvids[i], "culvid_test_"+to_string<int>(i)+".tif");
        //resample input
        if(i == 0)
        {
            WarpMapToTarget({whs[i]},{wh_lr},"nearest");

        }else
        {


            GetTPool().parallel_for(0,whs[i]->nrRows(),[&](int r) {
                    for(int c = 0; c < whs[i]->Cols(); c++)
                    {
                        if(!pcr::isMV(dems[i]->data[r][c]))
                        {
                            int r2 = std::max(0,std::min(whs[i-1]->Rows()-1,r/2));
                            int c2 = std::max(0,std::min(whs[i-1]->Cols()-1,c/2));
                            whs[i]->data[r][c] = whs[i-1]->data[r2][c2];
                        }else
                        {
                            whs[i]->data[r][c] = 0.f;
                        }
                    }
            });
            GetTPool().waitext();
        }

        float dxi = dems[i]->CellSizeXApproximateMeters();

        writeRaster(*whs[i], "wh_test_"+to_string<int>(i)+".tif");
        UpscaleArtificialFlowCulverts(dems[i],whs[i],
                              ARTIFICIAL_FLOW_BASE_ITERS + quality * 1 + (i ==dems.size()-1?15:std::max(3,i*2))+(i ==dems.size()-2?15:0),
                              std::min(i ==dems.size()-1 ? 0.25: 0.25,0.5 / (dxi > 50.0f?std::sqrt(1.0f+(dxi-50.0f)/50.0f):1.0f)),
                              i==dems.size()-1? true:false,
                              culvids[i],
                              list_culverts_q[i],
                              list_culverts_fraction[i],
                              list_culverts_source_row[i],
                              list_culverts_source_col[i],
                              list_culverts_target_row[i],
                              list_culverts_target_col[i]
                              );

    }

    //last DEM is always the one provided as the input arg, and not owned here
    for(int i = 0; i < dems.size()-1; i++)
    {
        delete dems[i];
    }

    for(int i = 0; i < whs.size() - 1; i++)
    {
        delete whs[i];
    }
    //delete all except final wh map

    for(size_t i = 0; i < culvids.size(); i++)
    {
        delete culvids[i];
    }

    //return this

    if(has_ocean || do_wave)
    {
        GeoMapf * WHO = nullptr;
        if(do_wave)
        {
            GeoMapf * N = manning_hr;
            bool created_n = false;
            if(N == nullptr || N->nrRows() != dem_hr->nrRows() || N->nrCols() != dem_hr->nrCols())
            {
                N = dem_hr->GetCopy0();
                for(int r = 0; r < N->nrRows(); r++)
                {
                    for(int c = 0; c < N->nrCols(); c++)
                    {
                        if(!pcr::isMV(N->data[r][c]))
                        {
                            N->data[r][c] = 0.03f;
                        }
                    }
                }
                created_n = true;
            }
            WHO = do_fill_ocean_wave_decay(dem_hr, N, wave_h, wave_freq, ocean_level, 40, 1.35f);
            if(created_n)
            {
                delete N;
            }
        }
        else
        {
            WHO = do_fill_ocean(dem_hr, ocean_level, 40);
        }

        if(WHO != nullptr)
        {
            GeoMapf * map = whs[whs.size()-1];
            GetTPool().parallel_for(0,map->nrRows(),[&](int r) {
                    for(int c = 0; c < map->Cols(); c++)
                    {
                        if(!pcr::isMV(map->data[r][c]))
                        {
                            map->data[r][c] = std::max(map->data[r][c],WHO->data[r][c]);
                        }
                    }
            });
            GetTPool().waitext();
            delete WHO;
        }
    }
    return whs[whs.size()-1];
}

#endif // CASCADEREFINE_H
