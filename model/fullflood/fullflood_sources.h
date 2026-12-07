#ifndef FULLFLOOD_SOURCES_H
#define FULLFLOOD_SOURCES_H

#include <vector>
#include <algorithm>
#include <cmath>

/*
 * Discharge boundary conditions (river inflows) arrive in the RAIN map as a single cell with a very high
 * intensity (Q * 3.6e6 / dx^2 mm/h). For the steady model this is fine, but in the dynamic model such a cell
 * receives all the water without any momentum, builds a mound of tens of meters and spreads radially, instead
 * of filling the river.
 *
 * Here these cells are detected automatically and their discharge is moved to a separate source map,
 * spread over a cross-section of the valley:
 *  - flow direction: the regional downslope direction of the monotonic dem around the point.
 *    The local dem often correlates poorly with the river direction, the monotonic (flow-routable) dem does not.
 *    Simply averaging the gradient over a region does not work in a valley: the two valley sides cancel, and a
 *    point slightly off the thalweg then gets a cross-valley direction. Instead, on rings around the point
 *    (a regional radius and half of it), the lowest monotonic dem cell is where the thalweg leaves the ring
 *    downstream. The direction is the average of the directions to these points, the slope follows from the
 *    lowest point on the upstream half and on the downstream half of the ring.
 *  - cross-section: a line of cells through the point, perpendicular to that direction.
 *  - spreading: the water level is found at which manning conveyance over the connected wet part of the
 *    cross-section carries Q at the regional slope (normal flow). Every cell receives its conveyance share of Q.
 *    So a narrow valley gets a narrow and deep inflow, a wide flat valley a wide and shallow one.
 * When the region is flat (no usable direction), the discharge is spread over a small disk instead.
 */

//rainfall intensity (mm/h) above the local background, above which a cell is a discharge boundary condition
//no real rainfall reaches this intensity, so this only picks up river inflows
static const float FF_SRC_RAIN_THRESHOLD = 1000.0f;

//maximum half width of the cross-section, in cells
static const int FF_SRC_MAX_HALFWIDTH = 50;

//the cross-section reaches at least this distance (m) to each side, or 3 estimated river widths if larger
//(how far the water actually spreads follows from the normal flow water level and the terrain)
static const double FF_SRC_MIN_HALFWIDTH_M = 1000.0;

//regional window for the flow direction, in cells (minimum and maximum radius)
static const int FF_SRC_DIR_RMIN = 5;
static const int FF_SRC_DIR_RMAX = 50;

//minimum slope used for the normal flow estimate
static const double FF_SRC_MIN_SLOPE = 1e-4;

//estimate of river width from discharge (hydraulic geometry, w = a * Q^0.5, typical a ~ 4)
inline double FFSourceEstimateWidth(double q)
{
    return 4.0 * std::sqrt(std::max(0.0,q));
}

/*
 * @brief
 * Find the water level at which normal flow (manning) through the given cross-section carries q.
 * z, n and w are the bed level, manning and flow width of the cells along the cross-section, in order.
 * Only the contiguous wet part of the cross-section around i_low is used.
 * Fills k with the conveyance per cell (zero for dry or unconnected cells) and returns the water level.
 */
inline double FFSourceNormalLevel(const std::vector<double> &z, const std::vector<double> &n, const std::vector<double> &w,
                                  int i_low, double slope, double q, std::vector<double> &k)
{
    int nc = (int)(z.size());
    k.assign(nc,0.0);
    if(nc == 0)
    {
        return 0.0;
    }

    //conveyance based discharge for a given water level
    auto q_at = [&](double eta, bool fill)
    {
        double q_tot = 0.0;
        if(fill)
        {
            k.assign(nc,0.0);
        }
        if(!(eta > z[i_low]))
        {
            return 0.0;
        }
        //grow from the lowest cell towards both sides while the cells are below the water level
        int i_lo = i_low;
        int i_hi = i_low;
        while(i_lo - 1 >= 0 && eta > z[i_lo-1])
        {
            i_lo --;
        }
        while(i_hi + 1 < nc && eta > z[i_hi+1])
        {
            i_hi ++;
        }
        for(int i = i_lo; i <= i_hi; i++)
        {
            double h = eta - z[i];
            double ki = w[i] * std::pow(h,5.0/3.0)/std::max(0.01,n[i]);
            if(fill)
            {
                k[i] = ki;
            }
            q_tot += ki * std::sqrt(slope);
        }
        return q_tot;
    };

    //bracket the water level, then bisection
    double eta_lo = z[i_low];
    double eta_hi = z[i_low] + 1.0;
    int n_expand = 0;
    while(q_at(eta_hi,false) < q && n_expand < 20)
    {
        eta_hi = z[i_low] + 2.0 * (eta_hi - z[i_low]);
        n_expand ++;
    }
    for(int iter = 0; iter < 60; iter++)
    {
        double eta_mid = 0.5*(eta_lo + eta_hi);
        if(q_at(eta_mid,false) < q)
        {
            eta_lo = eta_mid;
        }else
        {
            eta_hi = eta_mid;
        }
    }
    q_at(eta_hi,true);
    return eta_hi;
}

/*
 * @brief
 * Detect discharge boundary conditions in RAIN (mm/h), remove them from RAIN and spread them into SRC (mm/h),
 * see the description at the top of this file.
 * DEM is the dem used by the flow model (cross-section), DEMMONO the monotonic dem (flow direction),
 * MAN the manning map. dx is the cell size in meters. Returns the number of detected boundary conditions.
 */
inline int SpreadDischargeSources(GeoMapf * DEM, GeoMapf * DEMMONO, GeoMapf * MAN, GeoMapf * RAIN, GeoMapf * SRC, double dx)
{
    if(DEM == nullptr || DEMMONO == nullptr || RAIN == nullptr || SRC == nullptr)
    {
        return 0;
    }

    int rows = DEM->nrRows();
    int cols = DEM->nrCols();
    double cell_area = dx * dx;

    auto inside = [&](int r, int c)
    {
        return r > -1 && c > -1 && r < rows && c < cols && !pcr::isMV(DEM->data[r][c]) && !pcr::isMV(DEMMONO->data[r][c]);
    };

    //first detect, then spread, so spreading one source does not influence the detection of another
    std::vector<int> src_r;
    std::vector<int> src_c;
    std::vector<double> src_q;

    for(int r = 0; r < rows; r++)
    {
        for(int c = 0; c < cols; c++)
        {
            if(!inside(r,c) || pcr::isMV(RAIN->data[r][c]))
            {
                continue;
            }
            float rain = RAIN->data[r][c];
            if(rain < FF_SRC_RAIN_THRESHOLD)
            {
                continue;
            }

            //background rainfall: median of the 8 neighbors
            std::vector<float> nb;
            for(int dr = -1; dr <= 1; dr++)
            {
                for(int dc = -1; dc <= 1; dc++)
                {
                    if(dr == 0 && dc == 0)
                    {
                        continue;
                    }
                    if(inside(r+dr,c+dc) && !pcr::isMV(RAIN->data[r+dr][c+dc]))
                    {
                        nb.push_back(RAIN->data[r+dr][c+dc]);
                    }
                }
            }
            float bg = 0.0;
            if(nb.size() > 0)
            {
                std::sort(nb.begin(),nb.end());
                bg = nb[nb.size()/2];
            }
            float excess = rain - bg;
            if(excess < FF_SRC_RAIN_THRESHOLD)
            {
                continue;
            }

            src_r.push_back(r);
            src_c.push_back(c);
            src_q.push_back(((double)excess)/3600000.0 * cell_area); //m3/s
            RAIN->data[r][c] = bg;
        }
    }

    for(int i = 0; i < (int)(src_r.size()); i++)
    {
        int r0 = src_r[i];
        int c0 = src_c[i];
        double q = src_q[i];
        double width_est = FFSourceEstimateWidth(q);

        //regional flow direction from the monotonic dem, at a radius of about 10 river widths and half of that
        int rw = std::max(FF_SRC_DIR_RMIN,std::min(FF_SRC_DIR_RMAX,(int)(std::ceil(10.0 * width_est/dx))));
        int radii[2] = {rw, std::max(3,rw/2)};

        //a source where the river leaves the domain is not an inflow: all cells around it inside the domain are higher.
        //This happens where a river splits upstream of the domain edge and every branch gets the discharge of the
        //drainage area above the split. The steady model routes such a source straight out of the domain, the dynamic
        //model would push it into the domain against the flow (doubling the inflow of a split river), so it is left out.
        {
            bool is_outlet = true;
            int n_ring = 0;
            double z0 = DEMMONO->data[r0][c0];
            for(int ir = 0; ir < 2 && is_outlet; ir++)
            {
                int rad = radii[ir];
                for(int r = r0 - rad; r <= r0 + rad && is_outlet; r++)
                {
                    for(int c = c0 - rad; c <= c0 + rad; c++)
                    {
                        double dist = std::sqrt((double)((r-r0)*(r-r0) + (c-c0)*(c-c0)));
                        if(std::fabs(dist - (double)(rad)) > 0.5 || !inside(r,c))
                        {
                            continue;
                        }
                        n_ring++;
                        if(DEMMONO->data[r][c] < z0 - 1e-6)
                        {
                            is_outlet = false;
                            break;
                        }
                    }
                }
            }
            if(is_outlet && n_ring > 0)
            {
                FF::cout << "discharge boundary at " << r0 << " " << c0 << " q: " << q << " m3/s lies where the river leaves the domain, not added as inflow" << std::endl;
                continue;
            }
        }
        double dir_r_sum = 0.0;
        double dir_c_sum = 0.0;
        double slope_sum = 0.0;
        double slope_n = 0.0;
        for(int ir = 0; ir < 2; ir++)
        {
            int rad = radii[ir];

            //lowest cell on the ring: where the thalweg leaves downstream
            int r_low = -1;
            int c_low = -1;
            double z_low = 1e30;
            for(int r = r0 - rad; r <= r0 + rad; r++)
            {
                for(int c = c0 - rad; c <= c0 + rad; c++)
                {
                    double dist = std::sqrt((double)((r-r0)*(r-r0) + (c-c0)*(c-c0)));
                    if(std::fabs(dist - (double)(rad)) > 0.5 || !inside(r,c))
                    {
                        continue;
                    }
                    if(DEMMONO->data[r][c] < z_low)
                    {
                        z_low = DEMMONO->data[r][c];
                        r_low = r;
                        c_low = c;
                    }
                }
            }
            if(r_low < 0)
            {
                continue;
            }
            double u_r = (double)(r_low - r0);
            double u_c = (double)(c_low - c0);
            double u_l = std::max(1e-12,std::sqrt(u_r*u_r + u_c*u_c));
            u_r /= u_l;
            u_c /= u_l;

            //lowest cell on the upstream half of the ring: where the thalweg enters
            double z_up = 1e30;
            for(int r = r0 - rad; r <= r0 + rad; r++)
            {
                for(int c = c0 - rad; c <= c0 + rad; c++)
                {
                    double dist = std::sqrt((double)((r-r0)*(r-r0) + (c-c0)*(c-c0)));
                    if(std::fabs(dist - (double)(rad)) > 0.5 || !inside(r,c))
                    {
                        continue;
                    }
                    if((r-r0)*u_r + (c-c0)*u_c < 0.0)
                    {
                        z_up = std::min(z_up,(double)(DEMMONO->data[r][c]));
                    }
                }
            }
            double drop = 0.0;
            double length = 0.0;
            if(z_up < 1e29)
            {
                drop = z_up - z_low;
                length = 2.0 * rad * dx;
            }else
            {
                //no upstream side (domain edge), use the point itself
                drop = DEMMONO->data[r0][c0] - z_low;
                length = rad * dx;
            }
            if(drop > 0.0)
            {
                dir_r_sum += u_r;
                dir_c_sum += u_c;
                slope_sum += drop/length;
                slope_n += 1.0;
            }
        }
        double g_mag = std::sqrt(dir_r_sum*dir_r_sum + dir_c_sum*dir_c_sum);
        double slope = std::max(FF_SRC_MIN_SLOPE,slope_sum/std::max(1.0,slope_n));

        //cells of the cross-section, in order across the valley
        std::vector<int> cs_r;
        std::vector<int> cs_c;
        std::vector<double> cs_z;
        std::vector<double> cs_n;
        std::vector<double> cs_w;
        int i_center = 0;

        bool flat = slope_n < 0.5 || g_mag < 1e-6;
        if(!flat)
        {
            //downslope direction (in row/col space), and the direction perpendicular to it
            double d_r = dir_r_sum/g_mag;
            double d_c = dir_c_sum/g_mag;
            double p_r = -d_c;
            double p_c = d_r;

            //step one cell at a time along the major axis of the perpendicular direction,
            //each cell then represents a flow width of dx/m (between dx and dx*sqrt(2))
            double m = std::max(std::fabs(p_r),std::fabs(p_c));
            double w_cell = dx/std::max(1e-6,m);
            int half = std::min(FF_SRC_MAX_HALFWIDTH,std::max(2,(int)(std::ceil(std::max(FF_SRC_MIN_HALFWIDTH_M,3.0 * width_est)/w_cell))));

            std::vector<int> side_r[2];
            std::vector<int> side_c[2];
            for(int s = 0; s < 2; s++)
            {
                double sign = s == 0? -1.0 : 1.0;
                for(int k = 1; k <= half; k++)
                {
                    int r = r0 + (int)(std::round(sign * k * p_r/m));
                    int c = c0 + (int)(std::round(sign * k * p_c/m));
                    if(!inside(r,c))
                    {
                        break;
                    }
                    side_r[s].push_back(r);
                    side_c[s].push_back(c);
                }
            }
            //assemble: negative side reversed, center, positive side
            for(int k = (int)(side_r[0].size()) - 1; k > -1; k--)
            {
                cs_r.push_back(side_r[0][k]);
                cs_c.push_back(side_c[0][k]);
            }
            i_center = (int)(cs_r.size());
            cs_r.push_back(r0);
            cs_c.push_back(c0);
            for(int k = 0; k < (int)(side_r[1].size()); k++)
            {
                cs_r.push_back(side_r[1][k]);
                cs_c.push_back(side_c[1][k]);
            }
            for(int k = 0; k < (int)(cs_r.size()); k++)
            {
                cs_w.push_back(w_cell);
            }
        }else
        {
            //no usable direction, use a disk around the point
            int rd = std::max(1,std::min(FF_SRC_MAX_HALFWIDTH,(int)(std::ceil(0.5 * width_est/dx))));
            for(int r = r0 - rd; r <= r0 + rd; r++)
            {
                for(int c = c0 - rd; c <= c0 + rd; c++)
                {
                    if((r-r0)*(r-r0) + (c-c0)*(c-c0) <= rd*rd && inside(r,c))
                    {
                        cs_r.push_back(r);
                        cs_c.push_back(c);
                        cs_w.push_back(dx);
                    }
                }
            }
        }

        for(int k = 0; k < (int)(cs_r.size()); k++)
        {
            cs_z.push_back(DEM->data[cs_r[k]][cs_c[k]]);
            float n_here = MAN != nullptr? MAN->data[cs_r[k]][cs_c[k]] : 0.05f;
            cs_n.push_back(pcr::isMV(n_here)? 0.05 : (double)(n_here));
        }

        std::vector<double> k_cell;
        double eta = 0.0;
        if(!flat)
        {
            //start from the lowest cell close to the given point (points are often a cell or two off the thalweg)
            int i_low = i_center;
            for(int k = std::max(0,i_center - 2); k <= std::min((int)(cs_z.size()) - 1,i_center + 2); k++)
            {
                if(cs_z[k] < cs_z[i_low])
                {
                    i_low = k;
                }
            }
            eta = FFSourceNormalLevel(cs_z,cs_n,cs_w,i_low,slope,q,k_cell);
        }else
        {
            //disk: no connectivity along a line, every cell below the common level takes part
            //sort by bed level and treat as one cross-section from low to high
            std::vector<int> order(cs_z.size());
            for(int k = 0; k < (int)(order.size()); k++)
            {
                order[k] = k;
            }
            std::sort(order.begin(),order.end(),[&](int a, int b){return cs_z[a] < cs_z[b];});
            std::vector<double> z_s, n_s, w_s, k_s;
            for(int k = 0; k < (int)(order.size()); k++)
            {
                z_s.push_back(cs_z[order[k]]);
                n_s.push_back(cs_n[order[k]]);
                w_s.push_back(cs_w[order[k]]);
            }
            eta = FFSourceNormalLevel(z_s,n_s,w_s,0,slope,q,k_s);
            k_cell.assign(cs_z.size(),0.0);
            for(int k = 0; k < (int)(order.size()); k++)
            {
                k_cell[order[k]] = k_s[k];
            }
        }

        double k_sum = 0.0;
        int n_wet = 0;
        for(int k = 0; k < (int)(k_cell.size()); k++)
        {
            k_sum += k_cell[k];
            if(k_cell[k] > 0.0)
            {
                n_wet ++;
            }
        }

        if(k_sum <= 0.0)
        {
            //fallback, keep the source in the original cell
            SRC->data[r0][c0] += (float)(q * 3600000.0/cell_area);
            FF::cout << "discharge boundary at " << r0 << " " << c0 << " q: " << q << " m3/s could not be spread, kept as point source" << std::endl;
            continue;
        }

        for(int k = 0; k < (int)(k_cell.size()); k++)
        {
            if(k_cell[k] > 0.0)
            {
                double q_k = q * k_cell[k]/k_sum;
                SRC->data[cs_r[k]][cs_c[k]] += (float)(q_k * 3600000.0/cell_area);
            }
        }

        FF::cout << "discharge boundary at " << r0 << " " << c0 << " q: " << q << " m3/s, regional slope: " << slope
                 << (flat? " (flat, spread over disk)" : "") << ", spread over " << n_wet << " cells"
                 << ", normal water level: " << eta << std::endl;
    }

    return (int)(src_r.size());
}

/*
 * @brief
 * Volume conserving 3x coarsening of a source map (mm/h): every coarse cell gets the sum over its valid
 * subcells divided by 9, so the total volume per second stays the same at each level.
 */
inline void CreateMap3CascadeSum(GeoMapf * FINE, GeoMapf * COARSE)
{
    for(int r = 0; r < COARSE->nrRows(); r++)
    {
        for(int c = 0; c < COARSE->nrCols(); c++)
        {
            double sum = 0.0;
            for(int r2 = 0; r2 < 3; r2++)
            {
                for(int c2 = 0; c2 < 3; c2++)
                {
                    int r3 = r*3 + r2;
                    int c3 = c*3 + c2;
                    if(r3 < FINE->nrRows() && c3 < FINE->nrCols() && !pcr::isMV(FINE->data[r3][c3]))
                    {
                        sum += FINE->data[r3][c3];
                    }
                }
            }
            COARSE->data[r][c] = (float)(sum/9.0);
        }
    }
}

//total source rate (m/s water height) of rainfall and discharge sources for a cell in the flowstates structure
inline double GetCellSourceRate(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c, float rain_fac, float src_fac)
{
    double rate = rain_fac * flowstates[l][10]->data[r][c]/(3600000.0);
    if(flowstates[l].size() > 50 && flowstates[l][50] != nullptr)
    {
        rate += src_fac * flowstates[l][50]->data[r][c]/(3600000.0);
    }
    return rate;
}

#endif // FULLFLOOD_SOURCES_H
