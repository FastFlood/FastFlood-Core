#ifndef FULLFLOOD_MMSOLVE_H
#define FULLFLOOD_MMSOLVE_H

/*
 * @brief
 * This function does the actual HLL solver for momentum and mass transfer terms
 * but specifically only for one gridcell boundary. Give it the current cell properties, and
 * the neighbor to look at, and it will fill the hll vector thats appropriate (depending on ca and ca2, the directionality indicators)
 * these contain the x and y momentum transfers.
 * h_add will be incremented for the new height change rate.
 * it will also fill the center balancing term fx_center and fy_center,
 * and it will fill the slope, to track the average slope in a direction (sx_av and sy_av)
 * NOTE: this function is carefully crafted so that it gives identical results (but opposite),
 * when called from pixel r1,c1 to r,c as opposed to from r,c to r1,c1.
 * this means its strictly mass conserving, and we can parallalize our scheme, although it requires
 * we do all calculations for each cell edge double, this still wins out in the end
 *
 *
 *
 */

/*
 * @brief
 * Indices in flowstates of the stored edge flux for one side of a cell (used with sdt, when a neighbor skips timesteps).
 * ca is the direction (1 = x, 2 = y), side is +1 or -1.
 * i_m: mass flux into the cell per unit edge length (m2/s)
 * i_y, i_z: normal and tangential momentum flux of the HLL solver (same value seen from both sides, so not sign flipped)
 * i_s: water surface slope term as used in sx_av/sy_av (also the same seen from both sides)
 * All values are averaged over the full side of the cell that writes them, so a coarse neighbor of three fine cells
 * holds the mean over its side.
 */
inline void GetFluxStoreSlots(int ca, int side, int &i_m, int &i_y, int &i_z, int &i_s)
{
    if(ca == 1)
    {
        if(side == 1)
        {
            i_m = 24; i_y = 25; i_z = 26; i_s = 40;
        }else
        {
            i_m = 21; i_y = 22; i_z = 23; i_s = 38;
        }
    }else
    {
        if(side == 1)
        {
            i_m = 30; i_y = 31; i_z = 32; i_s = 45;
        }else
        {
            i_m = 27; i_y = 28; i_z = 29; i_s = 43;
        }
    }
}

//clear the stored edge fluxes of one side of a cell, before the cell computes that side again
inline void ResetFluxStoreSide(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c, int ca, int side)
{
    int i_m, i_y, i_z, i_s;
    GetFluxStoreSlots(ca,side,i_m,i_y,i_z,i_s);
    flowstates[l][i_m]->data[r][c] = 0.0;
    flowstates[l][i_y]->data[r][c] = 0.0;
    flowstates[l][i_z]->data[r][c] = 0.0;
    flowstates[l][i_s]->data[r][c] = 0.0;
}

//open boundary, normal depth: the slope of the terrain inwards from an edge cell, a least-squares fit of the lowest
//elevation (the cell and its two neighbours across the transect) along a transect of max(500 m, 20 cells), at most 2 km,
//17 samples. (dro, dco): the direction out of the domain. Range 1e-5 to 0.1; 1e-3 when the transect is too short.
inline float FFOpenEdgeSlope(GeoMapf * Z, int r, int c, int dro, int dco, float dx)
{
    const float adx = std::max(1e-3f,std::fabs(dx));
    const float L = std::min(2000.0f,std::max(500.0f,20.0f * adx));
    const int M = 16;
    const int step = std::max(1,(int)std::lround(L/(M * adx)));
    const int rows = Z->nrRows();
    const int cols = Z->nrCols();
    double zs[M + 1];
    double ss[M + 1];
    int n = 0;
    for(int k = 0; k <= M; k++)
    {
        int rr = r - dro * k * step;
        int cc = c - dco * k * step;
        if(rr < 0 || cc < 0 || rr >= rows || cc >= cols)
        {
            break;
        }
        double zmin = 1e30;
        for(int j = -1; j <= 1; j++)
        {
            int r3 = rr + dco * j;
            int c3 = cc + dro * j;
            if(r3 >= 0 && c3 >= 0 && r3 < rows && c3 < cols)
            {
                float zz = Z->data[r3][c3];
                if(!pcr::isMV(zz) && zz > -99995.0f)
                {
                    zmin = std::min(zmin,(double)zz);
                }
            }
        }
        if(zmin >= 1e29)
        {
            break;
        }
        zs[n] = zmin;
        ss[n] = (double)(k * step) * adx;
        n++;
    }
    if(n < 4)
    {
        return 1e-3f;
    }
    double ms = 0.0, mz = 0.0;
    for(int k = 0; k < n; k++) { ms += ss[k]; mz += zs[k]; }
    ms /= n; mz /= n;
    double sxx = 0.0, sxz = 0.0;
    for(int k = 0; k < n; k++) { sxx += (ss[k] - ms) * (ss[k] - ms); sxz += (ss[k] - ms) * (zs[k] - mz); }
    double sl = sxx > 1e-12? sxz/sxx : 1e-3;
    if(!std::isfinite(sl))
    {
        sl = 1e-3;
    }
    return (float)std::max(1e-5,std::min(0.1,sl));
}

inline void MomentumFluxGet(double tglob, int l, int r, int c, float _dt, float dx, std::vector<std::vector<GeoMapf *>> &flowstates,
                            bool do_ocean, float ocean_level,float h,float vx,float vy,float z,float n,
                            float &fx_center /*out*/,float &fy_center /*out*/,
                            float &h_add/*out*/, LSMVector3 & hll_x1 /*out*/, LSMVector3 & hll_x2 /*out*/, LSMVector3 & hll_y1 /*out*/, LSMVector3 & hll_y2 /*out*/,
                            float & sx_av /*out*/, float & sy_av /*out*/,

                            int r2, int c2, int l2, float dy, int ca, int ca2)
{



    //is the neighboring cell dormatn due to sdt, then use the

    float dxh = 0.5*(std::fabs(dy) + std::fabs(dx));
    float dx_w = std::min(std::fabs(dy),std::fabs(dx));
    //do mass and momentum calculations
    int dim0 = flowstates[l2][0]->Cols();
    int dim1 = flowstates[l2][0]->Rows();
    int x = c2;
    int y = r2;
    const int gy_x1 = std::min(dim1-(int)(1),std::max((int)(0),(int)(y)));
    const int gx_x1 = std::min(dim0-(int)(1),std::max((int)(0),(int)(x)));

    //does this neighbor have a timestep?
    if(flowstates[l][21] != nullptr)
    {
        if(!(r2 >= dim1 || r2 < 0 || c2 >= dim0 || c2 < 0))
        {
            //if not, use the cache here
            float dt_other = flowstates[l2][13]->data[r2][c2];
            int r_base =r2;
            int c_base =c2;
            if(flowstates[0][17] != nullptr)
            {
                int l_c = l2;
                while(l_c > 0)
                {
                    r_base /= 3;
                    c_base /= 3;
                    l_c -= 1;
                }

                //only a cached supercell carries the timestep for all of its subcells
                //for a normal (refined) supercell, the R27 timestep value is stale, and the subcell itself must be used
                if(r_base < flowstates[0][17]->nrRows() && c_base < flowstates[0][17]->nrCols())
                {
                    if(flowstates[0][17]->data[r_base][c_base] > 0.5f)
                    {
                        dt_other = flowstates[0][13]->data[r_base][c_base];
                    }
                }
            }
            if(dt_other < 1e-12f)
            {
                //the neighbor skips this timestep: reuse the edge flux it computed for its own last timestep,
                //so both sides apply the same flux rate (mass conservative)
                //we read the side of the neighbor that faces this cell
                //(previously the values were stored per unit of the writing cell size and sign flipped, so across a
                //level interface 3, 9 or 27 times too much or too little volume was moved, and momentum flux and slope
                //switched sign depending on which cell wrote last)
                int i_m, i_y, i_z, i_s;
                GetFluxStoreSlots(ca,-ca2,i_m,i_y,i_z,i_s);

                float m_in = -flowstates[l2][i_m]->data[r2][c2]; //mass flux into this cell per unit edge length (m2/s)
                float f_y = flowstates[l2][i_y]->data[r2][c2];
                float f_z = flowstates[l2][i_z]->data[r2][c2];
                float s_e = flowstates[l2][i_s]->data[r2][c2];

                h_add += dx_w * m_in * _dt/std::max(1e-12f,dx);

                //hydrostatic reconstruction source term for this side (see below, it depends on this cell, so it is
                //not part of the stored flux)
                float f_hr_e = 0.0;
                float z_nb_e = flowstates[l2][0]->data[r2][c2];
                if(!pcr::isMV(z_nb_e))
                {
                    float h_star_e = std::max(0.0f,h - std::max(0.0f,z_nb_e - z));
                    f_hr_e = 0.5f * GRAV * (h*h - h_star_e*h_star_e);
                }

                if(ca==1)
                {
                    sx_av += dx_w*s_e;
                    if(ca2 == 1)
                    {
                        hll_x2.y = hll_x2.y+ dx_w * (f_y + f_hr_e);
                        hll_x2.z = hll_x2.z+ dx_w * f_z;
                    }else
                    {
                        hll_x1.y = hll_x1.y+ dx_w * (f_y + f_hr_e);
                        hll_x1.z = hll_x1.z+ dx_w * f_z;
                    }
                }else if(ca == 2)
                {
                    sy_av += dx_w*s_e;
                    if(ca2 == 1)
                    {
                        hll_y2.y = hll_y2.y+ dx_w * (f_y + f_hr_e);
                        hll_y2.z = hll_y2.z+ dx_w * f_z;
                    }else
                    {
                        hll_y1.y = hll_y1.y+ dx_w * (f_y + f_hr_e);
                        hll_y1.z = hll_y1.z+ dx_w * f_z;
                    }
                }

                //keep our own stored value for this edge consistent, in case the neighbor later reuses ours
                int j_m, j_y, j_z, j_s;
                GetFluxStoreSlots(ca,ca2,j_m,j_y,j_z,j_s);
                float w_e = dx_w/std::max(1e-12f,dx);
                flowstates[l][j_m]->data[r][c] += w_e * m_in;
                flowstates[l][j_y]->data[r][c] += w_e * f_y;
                flowstates[l][j_z]->data[r][c] += w_e * f_z;
                flowstates[l][j_s]->data[r][c] += w_e * s_e;
                float haddrep = m_in;
                if((r == 688 && c== 591 && l ==3) || (r2 == 688 && c2== 591 && l2 ==3))
                {
                   // FF::cout << "fsolve_nodt " << r << " " << c << " " << l << " loc2: " << r2 << " " << c2 << " " << l2 << " hadd :" <<  haddrep<< " dx " << dx << " " << dy << " " << dx_w << std::endl;
                }
                return;
            }
        }
    }

    //is this cell an edge subcell of a cached supercell (it then computes the flux for the whole supercell)
    int rb_self = 0;
    int cb_self = 0;
    bool is_cache_self = IsInCachedSuperCell(flowstates,l,r,c,rb_self,cb_self);
    FFCacheBlockState cbs_self;
    if(is_cache_self)
    {
        cbs_self = GetCacheBlockState(flowstates,rb_self,cb_self,tglob,true);
    }

    float z_x1 = flowstates[l2][0]->data[gy_x1][gx_x1];
    float h_x1 = flowstates[l2][4]->data[gy_x1][gx_x1];
    float vx_x1 = flowstates[l2][5]->data[gy_x1][gx_x1];
    float vy_x1 = flowstates[l2][6]->data[gy_x1][gx_x1];

    //is the neighbor a subcell of a cached supercell? Then its state is rebuilt from the supercell state
    //(level and velocity shift, moved back in time with local timestepping), so it is the same state that the cached
    //supercell uses for this edge itself
    int rb_x1 = 0;
    int cb_x1 = 0;
    bool is_cache_x1 = false;
    FFCacheBlockState cbs_x1;
    if(!(r2 >= dim1 || r2 < 0 || c2 >= dim0 || c2 < 0))
    {
        is_cache_x1 = IsInCachedSuperCell(flowstates,l2,r2,c2,rb_x1,cb_x1);
    }

    float dtlo = _dt;
    if(is_cache_x1)
    {
        cbs_x1 = GetCacheBlockState(flowstates,rb_x1,cb_x1,tglob,true);
        GetCacheLeafState(flowstates,l2,r2,c2,cbs_x1,h_x1,vx_x1,vy_x1);
    }else
    {
        if(flowstates[l2][13] != nullptr)
        {
            dtlo = std::max(dtlo,flowstates[l2][13]->data[gy_x1][gx_x1]);
        }

        //potentiall go back in time a bit for the neigbor:
        if(flowstates[l][21] != nullptr)
        {
            if(r2 > -1 && r2 < flowstates[l2][0]->nrRows() && c2 > -1 && c2 < flowstates[l2][0]->nrCols())
            {
                float dt_frac_r = std::min(1.0,std::max(0.0,(flowstates[l2][12]->data[r2][c2]-tglob))/std::max(1e-12f,flowstates[l2][34]->data[r2][c2]));
                h_x1 = std::max(0.0f,h_x1-flowstates[l2][34]->data[r2][c2] * flowstates[l2][14]->data[r2][c2] * dt_frac_r);
                vx_x1 -= flowstates[l2][34]->data[r2][c2]*flowstates[l2][15]->data[r2][c2] * dt_frac_r;
                vy_x1 -= flowstates[l2][34]->data[r2][c2]*flowstates[l2][16]->data[r2][c2] * dt_frac_r;
            }

        }
    }


    //neighbors outside the grid are the open boundary
    //(the test used to be r2 < 1 and r2+1 >= dim, which also treated the first and last row and column of every level
    //as outside, so fluxes at the edge differed per side)
    //open boundary (outside the grid, or a missing value without ocean): zero-gradient outflow
    //the cell outside is a copy of this cell (same bed level, depth and velocity), but the velocity across the edge can
    //only point outwards. The normal HLL flux then lets water leave as it arrives, without pulling it out.
    //(it used to drain every edge cell with h^2 dt/(dx n), up to a quarter of its water per timestep, regardless of the
    //flow. Next to a deep river this drew the water down and accelerated it, which made the timestep of the whole model
    //collapse as soon as water reached the edge)
    bool is_open_edge = false;
    if(pcr::isMV(z_x1) || r2 >= dim1 || r2 < 0 || c2 >= dim0 || c2 < 0)
    {
        bool outside = (r2 >= dim1 || r2 < 0 || c2 >= dim0 || c2 < 0);
        if(!outside && do_ocean)
        {
            z_x1 = z;
            h_x1 = std::max(0.0f,ocean_level - z);
            vx_x1 = 0.0;
            vy_x1 = 0.0;

        }else
        {
            //normal depth: the cell outside continues the terrain slope inwards from the edge (FFOpenEdgeSlope), and holds
            //the normal depth of the outflow of this cell per unit width, between 0 and the depth of this cell, with the
            //velocity that carries that outflow. The water leaves as uniform flow would; the zero-gradient edge it replaces
            //(a copy of this cell) had no slope to drive the outflow, so the water piled up behind the edge
            is_open_edge = true;
            int dro = (ca == 2)? ca2 : 0;
            int dco = (ca == 1)? ca2 : 0;
            float sb = FFOpenEdgeSlope(flowstates[l][0],r,c,dro,dco,dx);
            float nb = std::max(1e-4f,(pcr::isMV(n) || !std::isfinite(n))? 0.03f : n);
            float un = (ca == 1? vx : vy) * ((float)(ca2));
            float qn = h * std::max(0.0f,un);
            float hnorm = qn > 0.0f? std::pow(nb * qn/std::sqrt(sb),0.6f) : 0.0f;
            float hb = std::max(0.0f,std::min(h,hnorm));
            float ub = hb > 1e-6f? qn/hb : 0.0f;
            z_x1 = z - sb * std::fabs(dx);
            h_x1 = hb;
            if(ca == 1)
            {
                vx_x1 = ((float)(ca2)) * ub;
                vy_x1 = vy;
            }else
            {
                vy_x1 = ((float)(ca2)) * ub;
                vx_x1 = vx;
            }
        }
    }


    float zc_x1 = z_x1 < -99995? z : z_x1;

    float h_corr_x1 =  std::max(0.0f,(h_x1 - std::max(0.0f,z - zc_x1)));
    float h_corr_x1b =  std::max(0.0f,(h - std::max(0.0f,zc_x1-z)));

    //safety limit: no velocity that crosses more than one cell per timestep
    //(this was 0.25 cell per timestep, which already capped real velocities above a courant number of 0.25,
    //and slowed down wetting fronts)
    //a cached supercell steps with its own (much larger) timestep, its cell is the whole supercell
    float dxh_v = dxh;
    if(is_cache_self)
    {
        dxh_v = std::max(dxh_v,std::fabs(dx) * ((float)(std::pow(3.0,l))));
    }
    float vmax = 1.0 * dxh_v/std::max(1e-6f,std::max(dtlo,_dt));

    vx_x1 = std::min(vmax,std::max(-vmax,vx_x1));
    vy_x1 = std::min(vmax,std::max(-vmax,vy_x1));
    float zh = z + h;
    float zh_x1 =std::min(1.0f,h_x1/std::max(0.0001f,h)) * (zc_x1 + h_x1) + (1.0f-std::min(1.0f,h_x1/std::max(0.0001f,h)))*std::min(zh,zc_x1 + h_x1);

    float sx_zh_x1 =((float)(ca2))*std::min((float)(0.5),std::max((float)(-0.5),(float)((zh_x1-zh)/dxh)));

    float sx_zh = std::min(1.0f,std::max(-1.0f,sx_zh_x1));

    float vxh = vx;
    float vyh = vy;

    vxh = std::min(vmax,std::max(-vmax,vx));
    vyh = std::min(vmax,std::max(-vmax,vy));


    if(ca == 2)
    {
        float temp = vy_x1;
        vy_x1 = vx_x1;
        vx_x1= temp;

        temp = vyh;
        vyh = vxh;
        vxh = temp;
    }

    LSMVector3 hll_x1h;

    if(ca2 == 1)
    {
        hll_x1h = z_x1 < -99995? LSMVector3(0.0,0.0,0.0):F_HLL2FL(h_corr_x1b,vxh,vyh,h_corr_x1,vx_x1,vy_x1);
    }else{
        hll_x1h = z_x1 < -99995? LSMVector3(0.0,0.0,0.0):F_HLL2FL(h_corr_x1,vx_x1,vy_x1,h_corr_x1b,vxh,vyh);
    }

    //fluxes are positive in direction of

    //positivity limit per edge: at most a quarter of the water of a cell leaves through one side per timestep, so with
    //four sides a cell can not go below zero (0.125 was more restrictive than needed and slowed down wetting fronts)
    float C = 0.25;
    //this makes our scheme strictly mass conserving, but requires still a quite low timestep
    //what we can do though is make this bigger if we have homogeneous flow conditions
    //check the in and outflow of the neighbors
    //



    float tx = _dt/(dx);
    float flux_edge = std::max(-h * C,(float)(-h * sqrt(h) *_dt*  sqrt(h)/(dxh*(0.001+n))));
    float flux_x1 = (float)(tx*(- ((float)(ca2))*hll_x1h.x));

    //positivity limit, over the timestep of this cell
    //(the flux used to be scaled to the larger timestep of the neighbor before limiting. With local timestepping the two
    //cells of an edge then limited the same edge differently, which lost several percent of the water at courant 0.5)
    //outflow is limited by the depth of this cell, inflow by the depth of the neighbor, so both cells of an edge of
    //equal size apply the same limit. (Tested alternatives: limiting only outflow created water, since each cell
    //computes the edge flux itself; scaling the inflow limit with dy/dx lost water with local timestepping)
    //the water of an edge subcell of a cached supercell is the water of the whole supercell (one water level), so it
    //is limited by the water behind it along the supercell (a row of 3^l subcells of at least the mean wet depth).
    //Both cells of an edge compute this limit in the same way.
    float h_lim = h;
    float h_lim_x1 = h_x1;
    if(is_cache_self)
    {
        h_lim = std::max(h,cbs_self.heff) * ((float)(std::pow(3.0,l)));
    }
    if(is_cache_x1)
    {
        h_lim_x1 = std::max(h_x1,cbs_x1.heff) * ((float)(std::pow(3.0,l2)));
    }
    //the limits are rates, each over the timestep and the size of the cell that is drained, so that both cells of an edge
    //apply exactly the same flux, also when their timesteps or sizes differ (with local timestepping, and in particular next to a cached
    //supercell with its much larger timestep. Limiting the height over the own timestep of each cell clipped the
    //inflow into the cell with the larger timestep, while the other cell kept sending the full flux, which lost water)
    float dt_x1 = _dt;
    if(flowstates[l][21] != nullptr && !(r2 >= dim1 || r2 < 0 || c2 >= dim0 || c2 < 0))
    {
        float dt_nb = is_cache_x1? flowstates[0][13]->data[rb_x1][cb_x1] : flowstates[l2][13]->data[r2][c2];
        if(dt_nb > 1e-12f)
        {
            dt_x1 = dt_nb;
        }
    }
    //the inflow limit is the water of the neighbor, converted to a height of this cell with the ratio of the cell sizes
    //(the flux is a height change of this cell, a coarse neighbor holds more water per unit of edge length)
    float rate_x1 = flux_x1/std::max(1e-12f,(float)(_dt));
    float size_ratio = std::fabs(dy)/std::max(1e-12f,std::fabs(dx));
    rate_x1 = std::max(-h_lim * C/std::max(1e-12f,(float)(_dt)),std::min(h_lim_x1 * size_ratio * C/std::max(1e-12f,dt_x1),rate_x1));
    flux_x1 = rate_x1 * _dt;

    if(is_open_edge)
    {
        //no inflow through the open boundary
        flux_x1 = std::min(0.0f,flux_x1);

        //track the volume that leaves through the open boundary, for the mass balance in the step log
        //(each cell only writes its own value, so this is safe in the parallel loop)
        if(flowstates[l].size() > 51 && flowstates[l][51] != nullptr)
        {
            flowstates[l][51]->data[r][c] += -dx_w * flux_x1 * dx;
            //outflow of the last step of this cell, needed when that step is partly undone (local timestepping)
            if(flowstates[l].size() > 52 && flowstates[l][52] != nullptr)
            {
                flowstates[l][52]->data[r][c] += -dx_w * flux_x1 * dx;
            }
        }
    }
    int edges = ((z_x1 < -99995)?1:0);

    bool edge = (z_x1 < -99995);
    float hold = h;
    h_add += 1.0*dx_w *(flux_x1);

    if((r == 688 && c== 591 && l ==3) || (r2 == 688 && c2== 591 && l2 ==3))
    {
        //FF::cout << "fsolve " << r << " " << c << " " << l << " loc2: " << r2 << " " << c2 << " " << l2 << " h:" <<  h << " vx "<< vxh <<  " " << vyh << " hx1:" << h_x1 << " vx1: " << vx_x1 << " " << vy_x1 << " dt: " << _dt << " there:" << flowstates[l][12]->data[r][c] << " "  << tglob << "  dhdt"  <<  flowstates[l][14]->data[r][c] << "  frac:" << std::min(1.0,std::max(0.0,(flowstates[l][12]->data[r][c]-tglob))/std::max(1e-12f,flowstates[l][34]->data[r][c])) << "  ha_add " << flux_x1/_dt << " " << flux_nb/_dt <<  "  dx " << dx << " "  << dy << "  " << dx_w << std::endl;

    }
    float f_centre = 0.5 * GRAV*((z+h) - (z<zc_x1?std::min(zc_x1,z + h) : std::min(z,zc_x1 + h_x1)))*(h_corr_x1 + h_corr_x1b);

    //hydrostatic reconstruction source term (Audusse et al., 2004), added to the normal momentum flux of this face
    //the HLL flux is computed with the reconstructed depth h* of this cell (h_corr_x1b), so its pressure is 0.5 g h*^2.
    //This term restores the pressure of the full depth, 0.5 g h^2, on the side of this cell. With it, water at rest
    //stays at rest on any terrain, and a cell next to higher ground (a bank, a valley side, a wall) is no longer
    //pushed towards it. Without it, water piled up against banks and spread laterally too much.
    float f_hr = 0.5f * GRAV * (h*h - h_corr_x1b*h_corr_x1b);

    if(ca==1)
    {
      fx_center += dx_w * f_centre;

      if(ca2 == 1)
      {
        sx_av += dx_w*sx_zh;
        hll_x2.y = hll_x2.y+ dx_w * (hll_x1h.y + f_hr);
        hll_x2.z = hll_x2.z+ dx_w * hll_x1h.z;
      }else{
        sx_av += dx_w*sx_zh;
        hll_x1.y = hll_x1.y+dx_w * (hll_x1h.y + f_hr);
        hll_x1.z = hll_x1.z+dx_w * hll_x1h.z;
      }
    }else if(ca == 2)
    {
      fy_center += dx_w * f_centre;
      if(ca2 == 1)
      {
        sy_av += dx_w*sx_zh;
        hll_y2.y = hll_y2.y+dx_w * (hll_x1h.y + f_hr);
        hll_y2.z = hll_y2.z+dx_w * hll_x1h.z;
      }else{
        sy_av += dx_w*sx_zh;
        hll_y1.y = hll_y1.y+dx_w * (hll_x1h.y + f_hr);
        hll_y1.z = hll_y1.z+dx_w * hll_x1h.z;
      }
    }

    //store the flux over this edge, so that a neighbor that skips a timestep can reuse it (see the start of this function)
    //each cell only writes its own slots, which removes the race where both cells of an edge wrote the same value
    //in the same parallel sweep. Values are averaged over the full side of this cell (weight dx_w/dx).
    if(flowstates[l][21] != nullptr)
    {
        int i_m, i_y, i_z, i_s;
        GetFluxStoreSlots(ca,ca2,i_m,i_y,i_z,i_s);
        float w_e = dx_w/std::max(1e-12f,dx);

        //flux_x1 is a height change of this cell over _dt, convert to a flux per unit edge length (m2/s)
        flowstates[l][i_m]->data[r][c] += w_e * flux_x1 * dx/std::max(1e-12f,_dt);
        flowstates[l][i_y]->data[r][c] += w_e * hll_x1h.y;
        flowstates[l][i_z]->data[r][c] += w_e * hll_x1h.z;
        flowstates[l][i_s]->data[r][c] += w_e * sx_zh;
    }


}

inline double GetDHDT(float rain,float h_rate)
{
    return rain + h_rate;
}
/*
 * @brief
 * kinematic wave velocity of thin flow: Manning with the water surface slope, directed down that slope
 * sx_av and sy_av hold the sum of the face slopes of the water surface (see MomentumFluxGet), (eta_x2 - eta_x1)/dx,
 * which is twice the central gradient
 */
inline LSMVector2 GetKinematicVelocity(float n, float hn, float sx_av, float sy_av)
{
    float gx = 0.5f * sx_av;
    float gy = 0.5f * sy_av;
    float s = std::sqrt(gx*gx + gy*gy);
    if(!(hn > 0.0f) || !(s > 1e-9f))
    {
        return LSMVector2(0.0f,0.0f);
    }
    float v = std::pow(hn,(float)(2.0/3.0)) * std::sqrt(s)/(0.001f+n);
    return LSMVector2(-v * gx/s,-v * gy/s);
}

/*
 * @brief
 * weight of the kinematic velocity for a cell with new water height hn and size dx
 * the base blend applies to water thinner than min(0.1, 0.01 dx), as before.
 * with kinematic_frac > 0 (option -dynkinematicrunoff), flow thinner than kinematic_frac * dx is fully kinematic,
 * with a linear transition up to twice that depth, so there is no jump in velocity when the depth crosses the limit
 */
inline float GetKinematicWeight(float hn, float dx, float kinematic_frac)
{
    float threshold = std::min(0.1f,0.01f * dx);
    float kinfac = 0.0f;
    if(hn < threshold)
    {
        kinfac = std::max(0.0f,(threshold - hn) / (0.025f * dx));
    }
    if(kinematic_frac > 0.0f)
    {
        float h_kin = kinematic_frac * dx;
        kinfac = std::max(kinfac,std::min(1.0f,std::max(0.0f,(2.0f * h_kin - hn)/std::max(1e-9f,h_kin))));
    }
    return std::min(1.0f,kinfac);
}

inline LSMVector2 GetDUDTAddTerms(float hn, float sx_av, float sy_av,float _dt)
{
    return LSMVector2(- 0.5 * GRAV *hn*sx_av * _dt,- 0.5 * GRAV *hn*sy_av * _dt);
}
inline LSMVector2 GetDUDTNScale(float n, float hn, float dx, double _dt, float vx, float vy, float sx_av, float sy_av)
{
    float qxn = vx*hn;
    float qyn = vy*hn;
    float vsq = sqrt((float)(vx * vx + vy * vy));
    float nsq1 = (0.001+n)*(0.001+n)*GRAV/std::max(0.01f,pow((float)(hn),(float)(4.0/3.0)));
    float nsq = nsq1*vsq*_dt;

    float vxn = (float)((qxn/(1.0f+nsq)))/std::max(0.01f,(float)(hn));
    float vyn = (float)((qyn/(1.0f+nsq)))/std::max(0.01f,(float)(hn));

    float threshold = std::min(0.1f,0.01f * dx);
    if(hn < threshold)
    {
        float kinfac = std::max(0.0f,(threshold - hn) / (0.025f * dx));
        float acc_eff = (vxn -vx)/std::max(0.0001,_dt);

        float v_kin = (sx_av>0.0f?1.0f:-1.0f) * hn * sqrt(hn) * sqrt(std::max(0.0f,sx_av>0.0f?sx_av:-sx_av))/(0.001f+n);

        vxn = kinfac * v_kin + vxn*(1.0f-kinfac);
    }

    if(hn < threshold)
    {
        float kinfac = std::max(0.0f,(threshold - hn) / (0.025f * dx));
        float acc_eff = (vyn -vy)/std::max(0.0001,_dt);

        float v_kin = (sy_av>0.0f?1.0f:-1.0f) * hn * sqrt(hn) * sqrt(std::max(0.0f,sy_av>0.0f?sy_av:-sy_av))/(0.001f+n);

        vyn = kinfac * v_kin + vyn*(1.0f-kinfac);
    }

    return LSMVector2(vxn/vx, vyn/vy);
}
//h^(4/3) of the friction term (one function, so that GetDUDT and the batch update of fullflood_leafpath.h use the
//same power function)
inline float GetDUDTPow43(float hn)
{
    return pow((float)(hn),(float)(4.0/3.0));
}

inline LSMVector2 GetDUDT(float n, float h, float hn, float dx, double _dt, float vx, float vy, LSMVector3 hll_x1, LSMVector3 hll_x2, LSMVector3 hll_y1, LSMVector3 hll_y2, float sx_av, float sy_av, float fx_center, float fy_center, float kinematic_frac = 0.0f)
{
    float tx = _dt/dx;
    //pressure and bed slope are both in the (hydrostatically reconstructed) face fluxes now, see MomentumFluxGet
    //(the term - 0.5 * GRAV *hn*sx_av * _dt used to be added here as well, which counted the pressure gradient twice)
    float qxn = h * vx - (tx/dx)*(hll_x2.y - hll_x1.y) - (tx/dx)*(hll_y2.z - hll_y1.z);
    float qyn = h * vy - (tx/dx)*(hll_x2.z - hll_x1.z) - (tx/dx)*(hll_y2.y - hll_y1.y);

    float vsq = sqrt((float)(vx * vx + vy * vy));
    float nsq1 = (0.001+n)*(0.001+n)*GRAV/std::max(0.01f,GetDUDTPow43(hn));
    float nsq = nsq1*vsq*_dt;

    //desingularised velocity from discharge (Kurganov & Petrova, 2007)
    //this equals q/h for h above eps_h, and goes smoothly to zero for very thin water,
    //instead of q/0.01 which gave velocity spikes at wet/dry fronts. eps_h is kept small (0.1 mm), a larger value
    //(1 cm was tested) slows down wetting fronts
    const float eps_h = 0.0001f;
    float hn_d = std::max(0.0f,(float)(hn));
    float h4 = hn_d*hn_d*hn_d*hn_d;
    float h_div = std::sqrt(h4 + std::max(h4,eps_h*eps_h*eps_h*eps_h))/(1.41421356f * std::max(1e-12f,hn_d));
    float vxn = 0.0;
    float vyn = 0.0;
    if(hn_d > 1e-12f)
    {
        vxn = (float)((qxn/(1.0f+nsq)))/h_div;
        vyn = (float)((qyn/(1.0f+nsq)))/h_div;
    }

    //thin flow moves towards the kinematic wave velocity (Manning with the water surface slope)
    //(the kinematic velocity used to be h^1.5 sqrt(S)/n instead of h^(2/3) sqrt(S)/n, and pointed up the water surface
    //slope instead of down, so this blend acted as an extra brake on all thin flow)
    float kinfac = GetKinematicWeight(hn,dx,kinematic_frac);
    if(kinfac > 0.0f)
    {
        LSMVector2 v_kin = GetKinematicVelocity(n,hn,sx_av,sy_av);
        vxn = kinfac * v_kin.x + vxn*(1.0f-kinfac);
        vyn = kinfac * v_kin.y + vyn*(1.0f-kinfac);
    }

    vxn = std::min(25.0f,std::max(-25.0f,vxn));
    vyn = std::min(25.0f,std::max(-25.0f,vyn));
    if(!std::isnormal(vxn))
    {
        vxn = 0.0;
    }
    if(!std::isnormal(vyn))
    {
        vyn = 0.0;
    }

    return LSMVector2((vxn-vx)/_dt, (vyn-vy)/_dt);

}


//mass and momentum update of a single active cell
inline void DoMassMomentum3CascCalcCached(double tglob, double courant, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l,
                                   bool do_ocean, float ocean_level, float rain_fac, float src_fac = 1.0f, float kinematic_frac = 0.0f)
{
    if(!(r < flowstates[l][0]->nrRows() && c < flowstates[l][0]->nrCols()))
    {
        return;
    }
    LSMVector3 hll_x1;
    LSMVector3 hll_y1;
    LSMVector3 hll_x2;
    LSMVector3 hll_y2;

    float h_add = 0.0;
    float fx_center = 0.0;
    float fy_center= 0.0;
    float sx_av = 0.0;
    float sy_av = 0.0;

    float z = flowstates[l][0]->data[r][c];
    float h = flowstates[l][4]->data[r][c];
    float vx = flowstates[l][5]->data[r][c];
    float vy = flowstates[l][6]->data[r][c];
    float n = flowstates[l][3]->data[r][c];

    if(flowstates[l][21] != nullptr)
    {
        //potentially go back in time?
        float dt_frac_r = std::min(1.0,std::max(0.0,(flowstates[l][12]->data[r][c]-tglob))/std::max(1e-12f,flowstates[l][34]->data[r][c]));
        h = std::max(0.0f, h - flowstates[l][34]->data[r][c]* flowstates[l][14]->data[r][c] * dt_frac_r);
        vx -= flowstates[l][34]->data[r][c]*flowstates[l][15]->data[r][c] * dt_frac_r;
        vy -= flowstates[l][34]->data[r][c]*flowstates[l][16]->data[r][c] * dt_frac_r;

        //boundary outflow diagnostics: the undone part of the last step also undoes its boundary outflow,
        //then start counting the outflow of this step
        if(flowstates[l].size() > 52 && flowstates[l][51] != nullptr && flowstates[l][52] != nullptr)
        {
            flowstates[l][51]->data[r][c] -= flowstates[l][52]->data[r][c] * dt_frac_r;
            flowstates[l][52]->data[r][c] = 0.0;
        }
    }

    auto mmlambda = [tglob, l, r,c,_dt,dx,  &flowstates,&fx_center, do_ocean, ocean_level, &fy_center, h,vx,vy,z,n,&h_add,&hll_x1,&hll_y1, &hll_x2, &hll_y2, &sx_av, &sy_av](int r2,int c2,int l2,float dy, int ca, int ca2)
    {

        //call the actual function
        MomentumFluxGet(tglob, l, r, c, _dt, dx, flowstates,
                        do_ocean, ocean_level, h, vx, vy, z, n,
                        fx_center , fy_center ,
                        h_add, hll_x1 , hll_x2 , hll_y1 , hll_y2 ,
                        sx_av , sy_av ,
                        r2, c2, l2, dy, ca, ca2);
    };


    //this cell rewrites its stored edge fluxes (see MomentumFluxGet), so first clear the sides it computes now
    if(flowstates[l][21] != nullptr)
    {
        ResetFluxStoreSide(flowstates,l,r,c,1,1);
        ResetFluxStoreSide(flowstates,l,r,c,1,-1);
        ResetFluxStoreSide(flowstates,l,r,c,2,1);
        ResetFluxStoreSide(flowstates,l,r,c,2,-1);
    }

    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c+1,l,1,0,true, mmlambda,1,1);
    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c-1,l,-1,0,true, mmlambda,1,-1);
    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r+1,c,l,0,1,true, mmlambda,2,1);
    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r-1,c,l,0,-1,true, mmlambda,2,-1);

    sx_av = sx_av/dx;
    sy_av = sy_av/dx;
    h_add = h_add/dx;

    //rainfall plus discharge boundary conditions
    double raindhdt = GetCellSourceRate(flowstates,l,r,c,rain_fac,src_fac);
    double dhdt = GetDHDT(raindhdt, h_add/(_dt));

    //and alter the values
    double hn = h + dhdt * _dt;
    hn= std::min(1e4,std::max(0.0,hn));
    if(!std::isfinite(hn))
    {
        hn =0.0;
    }

    LSMVector2 dudt = GetDUDT(n,h,hn, dx,_dt,vx,vy,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,fx_center,fy_center,kinematic_frac);

    float vxn = vx + _dt * dudt.x;
    float vyn = vy + _dt * dudt.y;

    //write output
    flowstates[l][7]->data[r][c] = hn;
    flowstates[l][8]->data[r][c] = vxn;
    flowstates[l][9]->data[r][c] = vyn;

    if(flowstates[l][21] != nullptr)
    {
        flowstates[l][35]->data[r][c] = dhdt;
        flowstates[l][36]->data[r][c] = dudt.x;
        flowstates[l][37]->data[r][c] = dudt.y;
    }
}

/*
 * @brief
 * One timestep of a cached supercell in stream mode (see GetCacheBlockState): the pattern of the pool scales with the
 * discharge. Only the mass balance is solved: the HLL fluxes of the edge subcells (shared with the neighbors, so mass is
 * conserved exactly) plus the rain and discharge sources of all subcells. The new volume gives the scale factor directly,
 * a = ((V - V_frozen)/S)^(1/p), and with it the depth and velocity of every subcell. The velocities follow the discharge as
 * in steady, friction-dominated flow, so no momentum equation is needed: the supercell behaves as a non-linear reservoir
 * whose outflow grows with its storage, with the spatial detail of the fine solution.
 */
inline void DoMassCachedSuperCellStream(double tglob, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, const FFCacheLists * cache, int r, int c,
                                        bool do_ocean, float ocean_level, float rain_fac, float src_fac, float dt_frac_r, const FFCacheBlockState &bs)
{
    bool sdt = flowstates[0][21] != nullptr;
    const FFCacheSCList * scl = GetCacheSCList(cache,r,c,dx);
    double a_valid = flowstates[0][18]->data[r][c];
    double vol = ((double)(bs.hbar)) * a_valid;

    //sources, frozen water and the pool volume at a = 1
    double src = 0.0;
    double vol_frozen = 0.0;
    double S = 0.0;
    ForEachSubCellL(scl,r,c,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        if(pcr::isMV(flowstates[l2][0]->data[r2][c2]))
        {
            return;
        }
        if(sdt && flowstates[l2].size() > 52 && flowstates[l2][51] != nullptr && flowstates[l2][52] != nullptr)
        {
            flowstates[l2][51]->data[r2][c2] -= flowstates[l2][52]->data[r2][c2] * dt_frac_r;
            flowstates[l2][52]->data[r2][c2] = 0.0;
        }
        double a = dy*dy;
        src += a * GetCellSourceRate(flowstates,l2,r2,c2,rain_fac,src_fac);
        if(IsCacheLeafFrozen(flowstates,l2,r2,c2))
        {
            vol_frozen += a * flowstates[l2][8]->data[r2][c2];
        }else
        {
            S += a * std::max(0.0f,flowstates[l2][7]->data[r2][c2]);
        }
    });

    //edge fluxes (mass only)
    double dvol = 0.0;
    int k_edge = 0;
    ForEach3CascEdgePL(scl,_dt,dx,flowstates,r,c,[&](int r2e,int c2e,int l2e,float dye, int cae, int ca2e){
        const int ke = k_edge++;
        if(cae == 0)
        {
            return;
        }
        if(!(r2e > -1 && c2e > -1 && r2e < flowstates[l2e][0]->nrRows() && c2e < flowstates[l2e][0]->nrCols()))
        {
            return;
        }
        float z = flowstates[l2e][0]->data[r2e][c2e];
        if(pcr::isMV(z))
        {
            return;
        }
        if(sdt)
        {
            ResetFluxStoreSide(flowstates,l2e,r2e,c2e,cae,ca2e);
        }
        float h, vx, vy;
        GetCacheLeafState(flowstates,l2e,r2e,c2e,bs,h,vx,vy);
        float n = flowstates[l2e][3]->data[r2e][c2e];
        LSMVector3 hll_x1;
        LSMVector3 hll_y1;
        LSMVector3 hll_x2;
        LSMVector3 hll_y2;
        float h_add = 0.0;
        float fx_center = 0.0;
        float fy_center = 0.0;
        float sx_av = 0.0;
        float sy_av = 0.0;
        auto mmlambda = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
        {
            MomentumFluxGet(tglob, l2e, r2e, c2e, _dt, dye, flowstates,
                            do_ocean, ocean_level, h, vx, vy, z, n,
                            fx_center, fy_center,
                            h_add, hll_x1, hll_x2, hll_y1, hll_y2,
                            sx_av, sy_av,
                            r3, c3, l3, dyn, ca, ca2);
        };
        int ddx = cae == 1? ca2e : 0;
        int ddy = cae == 2? ca2e : 0;
        ForEachCacheEdgeTarget(scl,ke,_dt,dye,flowstates,r2e,c2e,l2e,ddx,ddy,mmlambda,cae,ca2e);
        dvol += ((double)(h_add)) * dye;
    });

    double vol_new = vol + dvol + src * _dt;
    if(!std::isfinite(vol_new))
    {
        vol_new = vol;
    }
    vol_new = std::max(vol_frozen,vol_new);
    float a_new = 0.0;
    if(S > 1e-12)
    {
        a_new = (float)(std::pow((vol_new - vol_frozen)/S,1.0/FF_CACHE_STREAM_P));
    }
    float hbar_new = (float)(vol_new/std::max(1e-12,a_valid));

    flowstates[0][7]->data[r][c] = hbar_new;
    flowstates[0][8]->data[r][c] = 0.0;
    flowstates[0][9]->data[r][c] = 0.0;
    flowstates[0][54]->data[r][c] = a_new;
    flowstates[0][56]->data[r][c] = flowstates[0][55]->data[r][c];
    if(sdt)
    {
        flowstates[0][35]->data[r][c] = (hbar_new - bs.hbar)/_dt;
        flowstates[0][36]->data[r][c] = 0.0;
        flowstates[0][37]->data[r][c] = 0.0;
        flowstates[0][33]->data[r][c] = tglob + _dt;
        flowstates[0][46]->data[r][c] = _dt;
    }
}

//weight of the own discharge of a cached supercell in the limited momentum update, the rest is the mean discharge of
//its neighbors (de Almeida et al., 2012, 2013: theta between 0.7 and 1, 1 is the plain local inertial scheme)
static const double FF_CACHE_LIM_THETA = 0.8;

/*
 * @brief
 * water height and velocity of a leaf cell at time tglob: the rebuilt state for a subcell of a cached supercell,
 * otherwise the current state with the part of its last timestep beyond tglob undone (as in MomentumFluxGet).
 * returns false outside the grid or for missing values
 */
inline bool GetLeafStateAtTime(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c, double tglob, float &h, float &vx, float &vy)
{
    if(!(r > -1 && c > -1 && r < flowstates[l][0]->nrRows() && c < flowstates[l][0]->nrCols()))
    {
        return false;
    }
    if(pcr::isMV(flowstates[l][0]->data[r][c]))
    {
        return false;
    }
    int rb = 0;
    int cb = 0;
    if(IsInCachedSuperCell(flowstates,l,r,c,rb,cb))
    {
        FFCacheBlockState bs = GetCacheBlockState(flowstates,rb,cb,tglob,true);
        GetCacheLeafState(flowstates,l,r,c,bs,h,vx,vy);
        return true;
    }
    h = flowstates[l][4]->data[r][c];
    vx = flowstates[l][5]->data[r][c];
    vy = flowstates[l][6]->data[r][c];
    if(flowstates[l][21] != nullptr)
    {
        float dt_frac = std::min(1.0,std::max(0.0,(flowstates[l][12]->data[r][c]-tglob))/std::max(1e-12f,flowstates[l][34]->data[r][c]));
        h = std::max(0.0f,h - flowstates[l][34]->data[r][c] * flowstates[l][14]->data[r][c] * dt_frac);
        vx -= flowstates[l][34]->data[r][c] * flowstates[l][15]->data[r][c] * dt_frac;
        vy -= flowstates[l][34]->data[r][c] * flowstates[l][16]->data[r][c] * dt_frac;
    }
    return true;
}

/*
 * @brief
 * One timestep of a cached supercell (r,c) (dynamic subgrid cache, see GetCacheBlockState).
 * The equations are those of the active cells, summed over all subcells, under the constraint that the subcells keep
 * their water surface and velocity pattern and only shift together:
 * - mass: the HLL fluxes of the subcells along the edge of the supercell (computed by the same solver as for active cells)
 *   plus the rain and discharge sources of all subcells. The level shift then follows exactly from the new volume.
 * - momentum: the same edge fluxes, plus the hydrostatic reconstruction terms on the faces between subcells inside the
 *   supercell (the force of the terrain on the water), plus the implicit Manning friction of every subcell with its own
 *   depth and velocity. The HLL fluxes between the subcells themselves cancel in the sum (what leaves one subcell enters
 *   its neighbor), so they are not needed. For water at rest the terrain force cancels the pressure on the edge exactly,
 *   just as it does for the active cells (well-balanced).
 * The force on the supercell is divided over its subcells in proportion to their water height (like a pressure gradient
 * or gravity), before the friction of each subcell is applied. The resulting momentum gives the new velocity shift.
 * The cost is one pass over the edge subcells and a few cheap passes over all subcells, with the timestep of the
 * supercell instead of that of its smallest subcell.
 *
 * With limited_momentum, the momentum of the supercell follows the local inertial approximation (as in LISFLOOD-FP,
 * Bates et al., 2010) inside the supercell: the water surface pressure on the edge faces, the terrain force and friction.
 * The pressure on an edge face is that of the mean water level of both sides, over the higher bed (so water at rest
 * stays at rest). The edge mass fluxes stay the HLL fluxes shared with the neighbors, so mass is conserved exactly in
 * both cases. Two additions keep a cached supercell in step with the active cells around it:
 * - advection through the edge: the momentum carried by the HLL mass flux of every edge face, with the velocity of the
 *   upwind side. Without it, a cached supercell in a river lost the momentum the flow carries in (bends, junctions),
 *   and its velocity drifted away from its neighbors, visible as jumps in discharge on the supercell edges.
 * - the weighting of de Almeida et al. (2012): the discharge of the supercell is the weighted mean of its own discharge
 *   (FF_CACHE_LIM_THETA) and the mean discharge of the cells just outside its edges, per direction. The local inertial
 *   scheme has no numerical diffusion, and in deep water with little friction neighboring supercells (each a single
 *   large cell for the momentum) oscillated against each other, a checkerboard in the discharge.
 */
inline void DoMassMomentumCachedSuperCell(double tglob, double courant, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, const FFCacheLists * cache, int r, int c,
                                          bool do_ocean, float ocean_level, float rain_fac, float src_fac, bool limited_momentum = false)
{
    bool sdt = flowstates[0][21] != nullptr;
    const FFCacheSCList * scl = GetCacheSCList(cache,r,c,dx);
    float dt_frac_r = 0.0;
    if(sdt)
    {
        //is this supercell stepping now?
        if(!(flowstates[0][13]->data[r][c] > 1e-12f))
        {
            return;
        }
        _dt = flowstates[0][13]->data[r][c];
        dt_frac_r = std::min(1.0,std::max(0.0,(flowstates[0][12]->data[r][c]-tglob))/std::max(1e-12f,flowstates[0][34]->data[r][c]));
    }

    //state at tglob (the part of the last timestep beyond tglob is undone)
    FFCacheBlockState bs = GetCacheBlockState(flowstates,r,c,tglob,true);
    if(bs.stream)
    {
        DoMassCachedSuperCellStream(tglob,_dt,dx,flowstates, cache,r,c,do_ocean,ocean_level,rain_fac,src_fac,dt_frac_r,bs);
        return;
    }
    double a_valid = flowstates[0][18]->data[r][c];
    double vol = ((double)(bs.hbar)) * a_valid;

    //pass over all subcells: momentum, sources, lowest shift threshold, and the terrain force inside the supercell
    double mx = 0.0;
    double my = 0.0;
    double src = 0.0;
    double fx_in = 0.0;
    double fy_in = 0.0;
    double s_min = 1e30;
    double a_wet = 0.0;
    double vol_frozen = 0.0;
    int k_sub = 0;
    ForEachSubCellL(scl,r,c,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){

        const int ks = k_sub++;
        float z = flowstates[l2][0]->data[r2][c2];
        if(pcr::isMV(z))
        {
            return;
        }

        //the undone part of the last step also undoes its boundary outflow (edge subcells)
        if(sdt && flowstates[l2].size() > 52 && flowstates[l2][51] != nullptr && flowstates[l2][52] != nullptr)
        {
            flowstates[l2][51]->data[r2][c2] -= flowstates[l2][52]->data[r2][c2] * dt_frac_r;
            flowstates[l2][52]->data[r2][c2] = 0.0;
        }

        double a = dy*dy;
        //(rain on frozen and dry subcells goes to the pool)
        src += a * GetCellSourceRate(flowstates,l2,r2,c2,rain_fac,src_fac);
        if(IsCacheLeafFrozen(flowstates,l2,r2,c2))
        {
            //frozen water does not move, and takes no part in the forces
            vol_frozen += a * flowstates[l2][8]->data[r2][c2];
            return;
        }
        s_min = std::min(s_min,(double)(flowstates[l2][7]->data[r2][c2]));

        float h, vx, vy;
        GetCacheLeafState(flowstates,l2,r2,c2,bs,h,vx,vy);
        if(!(h > 0.0f))
        {
            return;
        }
        a_wet += a;
        mx += a * h * vx;
        my += a * h * vy;

        //hydrostatic reconstruction term (see MomentumFluxGet) on the faces with a higher subcell inside the supercell
        //(faces on the edge of the supercell are part of the edge fluxes)
        auto f_in = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
        {
            int rb3 = 0;
            int cb3 = 0;
            if(!IsInCachedSuperCell(flowstates,l3,r3,c3,rb3,cb3) || rb3 != r || cb3 != c)
            {
                return;
            }
            float z3 = flowstates[l3][0]->data[r3][c3];
            if(pcr::isMV(z3) || !(z3 > z))
            {
                return;
            }
            float h_star = std::max(0.0f,h - (z3 - z));
            float f_hr = 0.5f * GRAV * (h*h - h_star*h_star);
            float dx_w = std::min(std::fabs(dy),std::fabs(dyn));
            if(ca == 1)
            {
                fx_in += -((float)(ca2)) * dx_w * f_hr;
            }else
            {
                fy_in += -((float)(ca2)) * dx_w * f_hr;
            }
        };
        if(scl != nullptr)
        {
            //only the faces with a higher subcell of this supercell (see FFCacheSCListBuild)
            const FFCacheItem &it = scl->sub[ks];
            for(int i = it.i0; i < it.i1; i++)
            {
                const FFCacheItem &f = scl->faces[i];
                f_in(f.r,f.c,f.l,f.dy,f.ca,f.ca2);
            }
        }else
        {
            ForEach3CascNeighbor(_dt,dy,flowstates, r2, c2, l2, r2,c2+1,l2,1,0,false, f_in,1,1);
            ForEach3CascNeighbor(_dt,dy,flowstates, r2, c2, l2, r2,c2-1,l2,-1,0,false, f_in,1,-1);
            ForEach3CascNeighbor(_dt,dy,flowstates, r2, c2, l2, r2+1,c2,l2,0,1,false, f_in,2,1);
            ForEach3CascNeighbor(_dt,dy,flowstates, r2, c2, l2, r2-1,c2,l2,0,-1,false, f_in,2,-1);
        }
    });

    //edge fluxes, computed by the edge subcells with the solver of the active cells
    double dvol = 0.0;
    double fx_e = 0.0;
    double fy_e = 0.0;
    //limited momentum: advection through the edge, and the discharge on both sides of the edge, per side
    //(index 0 west, 1 east, 2 north, 3 south: unit discharge times face length of the cells just outside and of the
    //edge subcells, and the face length)
    double fx_adv = 0.0;
    double fy_adv = 0.0;
    double q_side[4] = {0.0,0.0,0.0,0.0};
    double q_side_in[4] = {0.0,0.0,0.0,0.0};
    double w_side[4] = {0.0,0.0,0.0,0.0};
    int k_edge = 0;
    ForEach3CascEdgePL(scl,_dt,dx,flowstates,r,c,[&](int r2e,int c2e,int l2e,float dye, int cae, int ca2e){

        const int ke = k_edge++;
        if(cae == 0)
        {
            return;
        }
        if(!(r2e > -1 && c2e > -1 && r2e < flowstates[l2e][0]->nrRows() && c2e < flowstates[l2e][0]->nrCols()))
        {
            return;
        }
        float z = flowstates[l2e][0]->data[r2e][c2e];
        if(pcr::isMV(z))
        {
            return;
        }
        if(sdt)
        {
            ResetFluxStoreSide(flowstates,l2e,r2e,c2e,cae,ca2e);
        }

        float h, vx, vy;
        GetCacheLeafState(flowstates,l2e,r2e,c2e,bs,h,vx,vy);
        float n = flowstates[l2e][3]->data[r2e][c2e];

        LSMVector3 hll_x1;
        LSMVector3 hll_y1;
        LSMVector3 hll_x2;
        LSMVector3 hll_y2;
        float h_add = 0.0;
        float fx_center = 0.0;
        float fy_center = 0.0;
        float sx_av = 0.0;
        float sy_av = 0.0;

        bool frozen_e = IsCacheLeafFrozen(flowstates,l2e,r2e,c2e);
        auto mmlambda = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
        {
            float h_add_before = h_add;
            MomentumFluxGet(tglob, l2e, r2e, c2e, _dt, dye, flowstates,
                            do_ocean, ocean_level, h, vx, vy, z, n,
                            fx_center, fy_center,
                            h_add, hll_x1, hll_x2, hll_y1, hll_y2,
                            sx_av, sy_av,
                            r3, c3, l3, dyn, ca, ca2);
            if(!limited_momentum || frozen_e)
            {
                return;
            }

            //state of the cell on the other side of this face
            float h_n = 0.0f;
            float vx_n = 0.0f;
            float vy_n = 0.0f;
            bool has_n = GetLeafStateAtTime(flowstates,l3,r3,c3,tglob,h_n,vx_n,vy_n);

            //advection: discharge through this face (into the supercell positive) times the upwind velocity
            double q_face = ((double)(h_add - h_add_before)) * dye/std::max(1e-12,_dt);
            float vx_up = vx;
            float vy_up = vy;
            if(q_face > 0.0 && has_n)
            {
                vx_up = vx_n;
                vy_up = vy_n;
            }
            fx_adv += q_face * vx_up;
            fy_adv += q_face * vy_up;

            //discharge on both sides of the face, along its direction (dry cells count as zero)
            if(has_n)
            {
                int side = ca == 1? (ca2 < 0? 0 : 1) : (ca2 < 0? 2 : 3);
                double dx_w = std::min(std::fabs(dye),std::fabs(dyn));
                q_side[side] += dx_w * h_n * (ca == 1? vx_n : vy_n);
                q_side_in[side] += dx_w * h * (ca == 1? vx : vy);
                w_side[side] += dx_w;
            }
        };
        int ddx = cae == 1? ca2e : 0;
        int ddy = cae == 2? ca2e : 0;
        ForEachCacheEdgeTarget(scl,ke,_dt,dye,flowstates,r2e,c2e,l2e,ddx,ddy,mmlambda,cae,ca2e);

        //h_add is the height change of the edge subcell times its size, so this is a volume
        dvol += ((double)(h_add)) * dye;
        //forces as in GetDUDT (positive side subtracts, negative side adds), not for frozen water
        if(!IsCacheLeafFrozen(flowstates,l2e,r2e,c2e))
        {
            if(!limited_momentum)
            {
                fx_e += (hll_x1.y - hll_x2.y) + (hll_y1.z - hll_y2.z);
                fy_e += (hll_x1.z - hll_x2.z) + (hll_y1.y - hll_y2.y);
            }else
            {
                //local inertial: pressure of the mean water level on the face, plus the reconstruction term of this side
                //(the same split as in MomentumFluxGet, so that water at rest gives no force)
                auto prlambda = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
                {
                    float z_n = z;
                    float h_n = h;
                    if(r3 > -1 && c3 > -1 && r3 < flowstates[l3][0]->nrRows() && c3 < flowstates[l3][0]->nrCols())
                    {
                        float z3 = flowstates[l3][0]->data[r3][c3];
                        if(!pcr::isMV(z3))
                        {
                            z_n = z3;
                            int rb3 = 0;
                            int cb3 = 0;
                            if(IsInCachedSuperCell(flowstates,l3,r3,c3,rb3,cb3))
                            {
                                float vx3, vy3;
                                FFCacheBlockState bs3 = GetCacheBlockState(flowstates,rb3,cb3,tglob,true);
                                GetCacheLeafState(flowstates,l3,r3,c3,bs3,h_n,vx3,vy3);
                            }else
                            {
                                h_n = flowstates[l3][4]->data[r3][c3];
                                if(sdt)
                                {
                                    float dt_frac_n = std::min(1.0,std::max(0.0,(flowstates[l3][12]->data[r3][c3]-tglob))/std::max(1e-12f,flowstates[l3][34]->data[r3][c3]));
                                    h_n = std::max(0.0f,h_n - flowstates[l3][34]->data[r3][c3] * flowstates[l3][14]->data[r3][c3] * dt_frac_n);
                                }
                            }
                        }else if(do_ocean)
                        {
                            h_n = std::max(0.0f,ocean_level - z);
                        }
                    }
                    float z_f = std::max(z,z_n);
                    float level_f = (h > 0.0f && h_n > 0.0f)? 0.5f * ((z + h) + (z_n + h_n)) : (h > 0.0f? z + h : z_n + h_n);
                    float h_f = std::max(0.0f,std::min(level_f - z_f,std::max(z + h,z_n + h_n) - z_f));
                    float h_star = std::max(0.0f,h - std::max(0.0f,z_n - z));
                    float f_n = 0.5f * GRAV * h_f * h_f + 0.5f * GRAV * (h*h - h_star*h_star);
                    float dx_w = std::min(std::fabs(dye),std::fabs(dyn));
                    if(ca == 1)
                    {
                        fx_e += -((float)(ca2)) * dx_w * f_n;
                    }else
                    {
                        fy_e += -((float)(ca2)) * dx_w * f_n;
                    }
                };
                ForEachCacheEdgeTarget(scl,ke,_dt,dye,flowstates,r2e,c2e,l2e,ddx,ddy,prlambda,cae,ca2e);
            }
        }
    });

    //new volume and level shift
    double vol_new = vol + dvol + src * _dt;
    if(!std::isfinite(vol_new))
    {
        vol_new = vol;
    }
    //the frozen water stays, so the pool can not hold less than nothing
    vol_new = std::max(vol_frozen,vol_new);
    double vol_pool = std::max(0.0,vol - vol_frozen);
    double vol_pool_new = std::max(0.0,vol_new - vol_frozen);
    float dl_guess = a_wet > 0.0? bs.dl + (float)((vol_pool_new - vol_pool)/a_wet) : (float)(s_min);
    float dl_new = SolveCacheLevelShift(flowstates, cache,r,c,dx,vol_pool_new,dl_guess,s_min,a_valid,bs.tx,bs.ty);

    //momentum: forces divided over the subcells by water height, then the implicit friction of each subcell
    double fx = fx_e + fx_in;
    double fy = fy_e + fy_in;
    if(limited_momentum)
    {
        fx += fx_adv;
        fy += fy_adv;

        //weighting with the neighbor discharge (de Almeida et al., 2012), as a change of momentum spread like the forces
        //the weighting compares the discharge on both sides of each edge face, the edge subcells with the cells just
        //outside. (Comparing the mean discharge of the whole supercell with that of the cells around it was tested: in a
        //river valley the edges lie on the floodplain while the mean includes the channel, and the weighting then
        //pulled every supercell towards the floodplain discharge, 5 times larger depth errors than without it)
        //a side without valid faces (domain edge, missing values) does not take part
        if(a_valid > 1e-12)
        {
            double dqx = 0.0;
            double dqy = 0.0;
            for(int side = 0; side < 4; side++)
            {
                if(w_side[side] > 0.0)
                {
                    double dq = 0.5 * (q_side[side] - q_side_in[side])/w_side[side];
                    if(side < 2)
                    {
                        dqx += dq;
                    }else
                    {
                        dqy += dq;
                    }
                }
            }
            double qbx = mx/a_valid;
            double qby = my/a_valid;
            //the weight applies per stable timestep of the supercell: a supercell that catches up with a neighbor takes
            //many short steps, and a fixed weight per step coupled them so strongly that it caused oscillations of its own
            double u_b = std::sqrt(qbx*qbx + qby*qby)/std::max(0.01,(double)(bs.hbar));
            double dt_ref = courant * dx/(std::sqrt(GRAV * std::max(0.01f,bs.heff)) + u_b);
            double w_th = (1.0 - FF_CACHE_LIM_THETA) * std::min(1.0,_dt/std::max(1e-6,dt_ref));
            double dmx = w_th * dqx * a_valid;
            double dmy = w_th * dqy * a_valid;
            //(as a force over this timestep, so it is spread over the subcells in the same way)
            fx += dmx/std::max(1e-12,_dt);
            fy += dmy/std::max(1e-12,_dt);
        }
    }
    double mx_new = 0.0;
    double my_new = 0.0;
    double px0 = 0.0;
    double py0 = 0.0;
    double a_wet_new = 0.0;
    ForEachSubCellL(scl,r,c,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){

        if(pcr::isMV(flowstates[l2][0]->data[r2][c2]))
        {
            return;
        }
        float hn = std::max(0.0f,dl_new + GetCacheTiltAt(bs.tx,bs.ty,l2,r2,c2,r,c) - flowstates[l2][7]->data[r2][c2]);
        if(!(hn > 0.0f))
        {
            return;
        }
        double a = dy*dy;
        a_wet_new += a;
        px0 += a * hn * flowstates[l2][8]->data[r2][c2];
        py0 += a * hn * flowstates[l2][9]->data[r2][c2];

        float h, vx, vy;
        GetCacheLeafState(flowstates,l2,r2,c2,bs,h,vx,vy);
        if(!(h > 0.0f) || !(vol_pool > 1e-9))
        {
            return;
        }
        double w = h/vol_pool;
        double qx = h * vx + _dt * fx * w;
        double qy = h * vy + _dt * fy * w;

        float n = flowstates[l2][3]->data[r2][c2];
        float vsq = std::sqrt(vx*vx + vy*vy);
        float nsq = (0.001f+n)*(0.001f+n)*GRAV/std::max(0.01f,(float)(std::pow(hn,4.0f/3.0f))) * vsq * _dt;

        mx_new += a * qx/(1.0 + nsq);
        my_new += a * qy/(1.0 + nsq);
    });

    float dux_new = 0.0;
    float duy_new = 0.0;
    if(vol_pool_new > 1e-9)
    {
        dux_new = (float)((mx_new - px0)/vol_pool_new);
        duy_new = (float)((my_new - py0)/vol_pool_new);
    }
    if(!std::isfinite(dux_new))
    {
        dux_new = 0.0;
    }
    if(!std::isfinite(duy_new))
    {
        duy_new = 0.0;
    }
    dux_new = std::min(25.0f,std::max(-25.0f,dux_new));
    duy_new = std::min(25.0f,std::max(-25.0f,duy_new));

    float hbar_new = (float)(vol_new/std::max(1e-12,a_valid));

    //write the new state (copied to the current state at the end of the sub-step)
    flowstates[0][7]->data[r][c] = hbar_new;
    flowstates[0][8]->data[r][c] = dux_new;
    flowstates[0][9]->data[r][c] = duy_new;
    flowstates[0][54]->data[r][c] = dl_new;
    flowstates[0][56]->data[r][c] = (float)(a_wet_new/std::max(1e-12,a_valid));

    if(sdt)
    {
        flowstates[0][35]->data[r][c] = (hbar_new - bs.hbar)/_dt;
        flowstates[0][36]->data[r][c] = (dux_new - bs.dux)/_dt;
        flowstates[0][37]->data[r][c] = (duy_new - bs.duy)/_dt;

        flowstates[0][33]->data[r][c] = tglob + _dt;
        flowstates[0][46]->data[r][c] = _dt;
    }
}


inline void DoMassMomentum3CascCalc(double tglob,double courant, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l,
                             bool do_ocean, float ocean_level, float rain_fac, float kinematic_frac = 0.0f)
{
    LSMVector3 hll_x1;
    LSMVector3 hll_y1;
    LSMVector3 hll_x2;
    LSMVector3 hll_y2;

    float h_add = 0.0;
    float fx_center = 0.0;
    float fy_center= 0.0;
    float sx_av = 0.0;
    float sy_av = 0.0;

    float z = flowstates[l][0]->data[r][c];
    float h = flowstates[l][4]->data[r][c];
    float vx = flowstates[l][5]->data[r][c];
    float vy = flowstates[l][6]->data[r][c];
    float n = flowstates[l][3]->data[r][c];


    auto mmlambda = [tglob,l, r,c,_dt,dx,  &flowstates,&fx_center, do_ocean, ocean_level, &fy_center, h,vx,vy,z,n,&h_add,&hll_x1,&hll_y1, &hll_x2, &hll_y2, &sx_av, &sy_av](int r2,int c2,int l2,float dy, int ca, int ca2)
    {
        //call the actual function
        MomentumFluxGet(tglob, l, r, c, _dt, dx, flowstates,
                        do_ocean, ocean_level, h, vx, vy, z, n,
                        fx_center , fy_center ,
                        h_add, hll_x1 , hll_x2 , hll_y1 , hll_y2 ,
                        sx_av , sy_av ,
                        r2, c2, l2, dy, ca, ca2);
    };

    //pass function pointer instead of lamba for wider access

    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c+1,l,1,0,true, mmlambda,1,1);
    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c-1,l,-1,0,true, mmlambda,1,-1);
    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r+1,c,l,0,1,true, mmlambda,2,1);
    ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r-1,c,l,0,-1,true, mmlambda,2,-1);

    sx_av = sx_av/dx;
    sy_av = sy_av/dx;
    h_add = h_add/dx;


    //now finally get dh/dt and dux/dy and duy/dt
    float dhdt = GetDHDT((rain_fac * flowstates[l][10]->data[r][c]/(3600000.0)), h_add/(_dt));

    //and alter the values
    float hn = h + dhdt * _dt;
    hn= std::min(1e4f,std::max(0.0f,hn));
    if(!std::isfinite(hn))
    {
        hn =0.0;
    }

    LSMVector2 dudt = GetDUDT(n,h,hn, dx,_dt,vx,vy,hll_x1,hll_x2,hll_y1,hll_y2,sx_av,sy_av,fx_center,fy_center,kinematic_frac);

    float vxn = vx + _dt * dudt.x;
    float vyn = vy + _dt * dudt.y;

    //write output
    flowstates[l][7]->data[r][c] = hn;
    flowstates[l][8]->data[r][c] = vxn;
    flowstates[l][9]->data[r][c] = vyn;
}

/*
 * @brief
 * for the current pixel, solve the new height and velocities, by calling the flux solver function for each edge,
 * and each other gridcell along that edge (could be multiple due to the cascading grid)
 *
 */

inline void DoMassMomentum3Casc(double tglob, double courant, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, const FFCacheLists * cache, int r, int c, int l, bool do_ocean, float ocean_level, float rain_fac, float src_fac = 1.0f, bool cache_limited_momentum = false, float kinematic_frac = 0.0f)
{

  if(!(r>-1 && c > -1 && r < flowstates[l][0]->Rows() && c < flowstates[l][0]->Cols()))
  {
    return;
  }

  if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
  {
      bool is_cache = false;
      if(l == 0 && flowstates[l][17] != nullptr)
      {
          is_cache = flowstates[l][17]->data[r][c] > 0.5f;
      }

      if(is_cache)
      {
          //cached supercell, one update for the whole supercell
          DoMassMomentumCachedSuperCell(tglob,courant,_dt,dx,flowstates, cache,r,c,do_ocean,ocean_level,rain_fac,src_fac,cache_limited_momentum);
      }else
      {
          //or do all
          for(int r2 = 0; r2 < 3; r2++)
          {
              for (int c2 = 0; c2 < 3; c2++)
              {
                  DoMassMomentum3Casc(tglob,courant,_dt,dx/ 3.0,flowstates, cache, r * 3 + r2,c*3 + c2, l+1, do_ocean, ocean_level, rain_fac, src_fac, cache_limited_momentum, kinematic_frac);
              }
          }
      }

  }else{

      //check if we do a timestep here now
      if(flowstates[0][21] != nullptr)
      {
          bool do_thiscell = flowstates[l][13]->data[r][c] > 1e-12f;
          if(!do_thiscell)
          {
              return;
          }
          _dt = flowstates[l][13]->data[r][c];
      }

      DoMassMomentum3CascCalcCached(tglob,courant,_dt,dx,flowstates, r,c, l, do_ocean, ocean_level, rain_fac,src_fac,kinematic_frac);

      //set TN and DTL
      if(flowstates[0][21] != nullptr)
      {
          flowstates[l][33]->data[r][c] = tglob + flowstates[l][13]->data[r][c];
          flowstates[l][46]->data[r][c] = flowstates[l][13]->data[r][c];
      }
  }
}


#endif
