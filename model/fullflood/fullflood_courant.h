#ifndef FULLFLOOD_COURANT_H
#define FULLFLOOD_COURANT_H

//the cell that limits the timestep, for the step log
struct FFDtLimit
{
    double dt = 1e30;   //timestep required by this cell (s)
    int l = -1;         //level (0 = R27)
    int r = -1;         //row and column at that level
    int c = -1;
    float h = 0.0;      //water height (m)
    float v = 0.0;      //flow velocity (m/s)
};

//the user minimum timestep (dt_min) may raise the timestep for speed, but never beyond this effective courant number
//(an explicit 2D scheme is stable up to about 0.5, the minimum timestep used to override the courant condition completely)
static const double FF_MAX_COURANT = 0.5;

inline void SetMinDT3Casc(double tglob, double dttot, double _dt,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, double dtmin, double dtleft, float * ref_sp = nullptr)
{
    //FF::cout << "MinDT  " << r << " " << c << " " << l <<std::endl;

    if(!(r > -1 && c > -1 && r < flowstates[l][0]->nrRows() && c < flowstates[l][0]->nrCols()))
    {
        return;
    }

    bool is_cache = false;

    if(l == 0 && flowstates[l][17] != nullptr)
    {
        if(flowstates[l][17]->data[r][c] > 0.5f)
        {
            is_cache = true;
        }
    }

   if(!is_cache && flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
   {
    double dtmin = _dt;
      for(int r2 = 0; r2 < 3; r2++)
      {
          for (int c2 = 0; c2 < 3; c2++)
          {
              SetMinDT3Casc(tglob,dttot,_dt,flowstates, r * 3 + r2,c*3 + c2, l+1,dtmin,dtleft,ref_sp);
          }
      }

      return ;

   }else{

    //do calculations here

    bool has_neighbor_dt = false;
    bool has_self_dt = tglob + 1.0 * _dt > (flowstates[l][12]->data[r][c]);

    auto dtlambda = [&](int r2,int c2,int l2,float dy, int ca, int ca2)
    {
        if(!(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->nrRows() && c2 < flowstates[l2][0]->nrCols()))
        {
            return;
        }

        //is this cell active itself?
        bool has_self_dt_nb = tglob + 1.0 * _dt > (flowstates[l2][12]->data[r2][c2]);
        if(has_self_dt_nb)
        {
            has_neighbor_dt = true;
        }
    };

    ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r,c+1,l,1,0,false, dtlambda,5,0);
    ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r,c-1,l,-1,0,false, dtlambda,5,0);
    ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r+1,c,l,0,1,false, dtlambda,6,0);
    ForEach3CascNeighborCachedSuperCells(_dt,1,flowstates, r, c, l, r-1,c,l,0,-1,false, dtlambda,6,0);

    //(a cached supercell is also recomputed each time a neighbor steps, like any other cell. Letting it skip these steps,
    //with its neighbors reusing its stored edge fluxes in between, was tested: small neighbor cells then receive the same
    //flux for the whole, much larger, timestep of the supercell without any pressure feedback, and fill up or drain far
    //too much, which made the coupling oscillate. The update of a cached supercell is cheap, and its large timestep still
    //saves time where all its neighbors are slow as well)
    float t_initialguess = flowstates[l][13]->data[r][c];
    if(has_self_dt)
    {
        flowstates[l][13]->data[r][c] = std::min(dttot,std::max((double)dtmin,std::min(dttot - tglob,(double)flowstates[l][13]->data[r][c])));
        *ref_sp = 1.0;
    }else if(has_neighbor_dt)
    {
        //catch up to the time this cell already reached, but never with more than its stable (courant) timestep,
        //which was just calculated in GetMinDT3Casc (t_initialguess). If water arrived in the meantime, the stable
        //timestep is smaller: the cell is then moved back to tglob and steps only the stable timestep.
        //(before, the full catch-up step was taken, and a cell next to a deep river took in river water over a far
        //too long timestep)
        double dt_catchup = std::max(dtmin,std::min(dttot-tglob,(double)flowstates[l][12]->data[r][c]) - std::min(dttot,tglob));
        flowstates[l][13]->data[r][c] = std::min(dt_catchup,std::max(dtmin,(double)t_initialguess));
        *ref_sp = 1.0;
    }else
    {
        flowstates[l][13]->data[r][c] = 0.0;
    }

    if((r == 15 && c== 15 && l ==0) || (r == 15 && c== 15 && l ==0))
    {
        //FF::cout << "TIMESTEP CALC FIN SET "<< r << " "<< c << " "<< flowstates[l][13]->data[r][c] << " tglob: " << tglob  << " dttot " << dttot << " tg " << t_initialguess << std::endl;

    }


    //flowstates[l][13]->data[r][c] = std::min(dtmin,dtleft);

    //FF::cout << "timestep final: " << tglob << "  " << _dt << "  " <<  flowstates[l][12]->data[r][c] << " " <<  flowstates[l][13]->data[r][c]  << "  " << has_self_dt << " " << has_neighbor_dt << std::endl;
    //flowstates[l][47]->data[r][c] = flowstates[l][13]->data[r][c];

    return ;
   }

  return ;
}


/*
 * @brief
 * Stable timestep of a cached supercell (dynamic subgrid cache).
 * The water of the supercell responds as a whole to its edge fluxes, so the length scale is the supercell, not its
 * edge subcells. For a fully wet supercell of uniform depth this is the normal courant condition with the supercell size.
 * In general, the wet area A_wet takes in the flux over all wet edge faces, with speed |u| + sqrt(g h) and width w:
 * dt = courant * 4 * A_wet / sum(s * w)
 * Where the edge is deeper than the mean wet depth of the supercell (for example a channel on the edge of a shallow
 * floodplain), the pressure reacts faster on the momentum of the shallow water, which is accounted for with the factor
 * sqrt(h/h_mean).
 * In stream mode the depth of an edge subcell responds to the volume V of the supercell as dh = h dV/V, so there
 * dt = courant * 4 * V / sum(s * w * h)
 */
inline double GetCachedSuperCellDT(double tglob,double courant, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c)
{
    FFCacheBlockState bs = GetCacheBlockState(flowstates,r,c,tglob,false);
    double a_wet = ((double)(bs.fw)) * flowstates[0][18]->data[r][c];
    if(!(a_wet > 0.0))
    {
        return _dt;
    }

    double sum_sw = 0.0;
    ForEach3CascEdgeP(_dt,dx,flowstates,r,c,0,r,c,0,true,[&](int r2e,int c2e,int l2e,float dye, int cae, int ca2e)
    {
        if(cae == 0)
        {
            return;
        }
        if(!(r2e > -1 && c2e > -1 && r2e < flowstates[l2e][0]->nrRows() && c2e < flowstates[l2e][0]->nrCols()))
        {
            return;
        }
        if(pcr::isMV(flowstates[l2e][0]->data[r2e][c2e]))
        {
            return;
        }
        float hs, vxs, vys;
        GetCacheLeafState(flowstates,l2e,r2e,c2e,bs,hs,vxs,vys);

        auto nblambda = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
        {
            //outside the grid or missing value: the open boundary copies the edge subcell
            float hn = hs;
            float vxn = vxs;
            float vyn = vys;
            if(r3 > -1 && c3 > -1 && r3 < flowstates[l3][0]->nrRows() && c3 < flowstates[l3][0]->nrCols())
            {
                if(!pcr::isMV(flowstates[l3][0]->data[r3][c3]))
                {
                    int rb3 = 0;
                    int cb3 = 0;
                    if(IsInCachedSuperCell(flowstates,l3,r3,c3,rb3,cb3))
                    {
                        FFCacheBlockState bs3 = GetCacheBlockState(flowstates,rb3,cb3,tglob,false);
                        GetCacheLeafState(flowstates,l3,r3,c3,bs3,hn,vxn,vyn);
                    }else
                    {
                        hn = flowstates[l3][4]->data[r3][c3];
                        vxn = flowstates[l3][5]->data[r3][c3];
                        vyn = flowstates[l3][6]->data[r3][c3];
                    }
                }
            }
            float hp = std::max(0.0f,std::max(hs,hn));
            if(!(hp > 0.0f))
            {
                return;
            }
            float vp = std::min(50.0f,std::max(std::sqrt(vxs*vxs + vys*vys),std::sqrt(vxn*vxn + vyn*vyn)));
            float sp = vp + std::sqrt(9.81f * hp);
            float w = std::min(std::fabs(dye),std::fabs(dyn));
            if(bs.stream)
            {
                //only the depth of the edge subcell itself follows the volume (a dry edge subcell stays dry)
                sum_sw += sp * w * hs;
            }else
            {
                sum_sw += sp * w * std::max(1.0f,std::sqrt(hp/std::max(0.001f,bs.heff)));
            }
        };
        int ddx = cae == 1? ca2e : 0;
        int ddy = cae == 2? ca2e : 0;
        ForEach3CascNeighbor(_dt,dye,flowstates, r2e, c2e, l2e, r2e + ddy,c2e + ddx,l2e,ddx,ddy,true, nblambda,cae,ca2e);
    });

    if(!(sum_sw > 0.0))
    {
        return _dt;
    }
    if(bs.stream)
    {
        double vol = ((double)(bs.hbar)) * flowstates[0][18]->data[r][c];
        return std::min((double)(_dt),courant * 4.0 * vol/sum_sw);
    }
    return std::min((double)(_dt),courant * 4.0 * a_wet/sum_sw);
}

inline double GetMinDT3Casc(double tglob,double courant, double _dt,float dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, double dtmin, double dtleft, float * ref_tnextmin, FFDtLimit * lim = nullptr)
{
  //FF::cout << "MinDT  " << r << " " << c << " " << l <<std::endl;
    if(!(r > -1 && c > -1 && r < flowstates[l][0]->nrRows() && c < flowstates[l][0]->nrCols()))
    {
        return _dt;
    }

    //
    bool is_cache = false;

    if(l == 0 && flowstates[l][17] != nullptr)
    {
        if(flowstates[l][17]->data[r][c] > 0.5f)
        {
            is_cache = true;
        }
    }

   if(!is_cache && flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
   {

       if(l == 0)
       {

       }

      //the minimum over the subcells is tracked separately, the user minimum timestep (dtmin) is passed on unchanged
      //(this used to pass the running minimum, which started at the full outer timestep, as minimum timestep to the
      //subcells. The first subcell of every refined cell then took one step over the whole remaining outer step, which
      //gave a regular 3x3 pattern of oscillations)
      double dt_sub_min = _dt;
      for(int r2 = 0; r2 < 3; r2++)
      {
          for (int c2 = 0; c2 < 3; c2++)
          {
              double dtminh = GetMinDT3Casc(tglob,courant, _dt,dx/ 3.0,flowstates, r * 3 + r2,c*3 + c2, l+1,dtmin,dtleft, ref_tnextmin, lim);
              dt_sub_min = std::min(dtminh,dt_sub_min);
          }
      }

      return dt_sub_min;

   }else{

    double dt_req_final = _dt;
    //do calculations here
    if((r == 688 && c== 591 && l ==3)  || (r == 687 && c== 591 && l ==3))
    {

        //FF::cout << "start dt is  " << dt_req_final <<std::endl;
    }
    auto dtlambda = [&](int r2,int c2,int l2,float dy, int ca, int ca2)
    {
        if(!(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->nrRows() && c2 < flowstates[l2][0]->nrCols()))
        {
            return;
        }
        float z = flowstates[l][0]->data[r][c];
        float z_x1 = z;

        float h = flowstates[l][4]->data[r][c];

        float h_x1 = h;

        float vx = flowstates[l][5]->data[r][c];

        float vy = flowstates[l][6]->data[r][c];


        if(pcr::isMV(z))
        {
          h = 0;
          vx= 0;
          vy = 0;
        }

        float vh = 0.0;
        if(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->Rows() && c2 < flowstates[l2][0]->Cols() )
        {
          z_x1 = flowstates[l2][0]->data[r2][c2];
          h_x1 = flowstates[l2][4]->data[r2][c2];
          vh = flowstates[l2][ca]->data[r2][c2];

          //subcell of a cached supercell: rebuild its current state
          int rb2 = 0;
          int cb2 = 0;
          if(IsInCachedSuperCell(flowstates,l2,r2,c2,rb2,cb2))
          {
              FFCacheBlockState bs2 = GetCacheBlockState(flowstates,rb2,cb2,tglob,false);
              float vxc, vyc;
              GetCacheLeafState(flowstates,l2,r2,c2,bs2,h_x1,vxc,vyc);
              vh = ca == 5? vxc : vyc;
          }
        }


        float vmax = 50.0;

        //the fastest signal crossing this face is the flow velocity plus the gravity wave celerity sqrt(g*h)
        //we use the deeper of both cells, a wave from the deeper cell travels into the shallower one
        //(previously g*h was used instead of sqrt(g*h), which overestimates the timestep for shallow water by up to 10x
        //and underestimates it for deep water by 3-4x)
        float h_wave = std::max(0.0f,std::max(h,h_x1));
        float c_wave = std::sqrt(9.81f * h_wave);

        float v_self = std::min(vmax,(float)std::sqrt(vx*vx + vy * vy));
        float v_nb = std::min(vmax,std::fabs(vh));
        float s_wave = std::max(v_self,v_nb) + c_wave;

        //the length scale is the size of this cell only
        //(previously the average with the neighbor size was used, so a fine cell next to a coarse cell got a timestep
        //that was 2x too large for a single level jump, and up to 14x for a R1 cell next to a R27 cell)
        double dt_req = courant * dx/( std::min(1000.0f,std::max(0.01f,s_wave)));
        dt_req_final = std::min(dt_req_final,dt_req);



        if((r == 688 && c== 591 && l ==3)  || (r == 687 && c== 591 && l ==3) || (r2 == 688 && c2== 591 && l2 ==3))
        {
            //FF::cout << "TIMESTEP CALC "<< std::endl;
            //FF::cout << "fsolve " << r << " " << c << " " << l << " loc2: " << r2 << " " << c2 << " " << l2 << " h:" <<  h << " hx1:" << h_x1 << " dt: " << dt_req <<  "  dtnow:L " << dt_req_final << std::endl;

        }


    };

    if(!is_cache)
    {
        //the neighbors are the actual cells along each edge (subcells of a cached supercell are rebuilt in dtlambda)
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c+1,l,1,0,false, dtlambda,5,0);
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r,c-1,l,-1,0,false, dtlambda,5,0);
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r+1,c,l,0,1,false, dtlambda,6,0);
        ForEach3CascNeighbor(_dt,dx,flowstates, r, c, l, r-1,c,l,0,-1,false, dtlambda,6,0);
    }else
    {
        dt_req_final = std::min(dt_req_final,GetCachedSuperCellDT(tglob,courant,_dt,dx,flowstates,r,c));
    }

    //apply the user minimum timestep, but never beyond an effective courant number of FF_MAX_COURANT
    //(dt_req_final already includes the courant number, dt_req_final/courant is the timestep at courant 1)
    double dt_floor = std::min(dtmin, FF_MAX_COURANT * dt_req_final/std::max(1e-6,courant));
    dt_req_final = std::max(dt_floor,dt_req_final);

    //remember the cell with the smallest timestep (step log)
    if(lim != nullptr && dt_req_final < lim->dt)
    {
        lim->dt = dt_req_final;
        lim->l = l;
        lim->r = r;
        lim->c = c;
        lim->h = flowstates[l][4]->data[r][c];
        lim->v = std::sqrt(flowstates[l][5]->data[r][c]*flowstates[l][5]->data[r][c] + flowstates[l][6]->data[r][c]*flowstates[l][6]->data[r][c]);
        if(is_cache)
        {
            //mean wet depth and velocity shift of the cached supercell
            lim->h = GetCacheBlockState(flowstates,r,c,tglob,false).heff;
        }
    }

    //potentially set this value
    if(flowstates[l][21] != nullptr)
    {
        double dtleftn = std::max(0.0,(_dt)- flowstates[l][12]->data[r][c]);
        flowstates[l][13]->data[r][c] = std::min(dtleftn,dt_req_final);

        if((r == 15 && c== 15 && l ==0) || (r == 15 && c== 15 && l ==0))
        {
            //FF::cout << "TIMESTEP CALC FIN  "<< r << " "<< c << " "<< flowstates[l][13]->data[r][c] << " dtmin " << dtmin << " there "<< flowstates[l][12]->data[r][c] << " _dt " << _dt <<  " dtleft " << dtleftn << std::endl;

        }



        if(ref_tnextmin != nullptr){
            //earliest time reached by any cell of the supercell (this is compared with tglob, so it must be a time;
            //it used to be the smallest timestep, a duration, so dry supercells were not stepped until the end of
            //the outer step and most of their rainfall was lost)
            *ref_tnextmin = std::min(flowstates[l][12]->data[r][c],*ref_tnextmin);
        }

        //FF::cout << "timestep " << tglob << "  " << dtleft << " " << dtleftn  << "  "  <<  flowstates[l][12]->data[r][c] << " " <<  flowstates[l][13]->data[r][c] << "  " << dt_req_final << " " << dx << "  "  << dtleft << std::endl;
        //flowstates[l][47]->data[r][c] = dt_req_final;

        //flowstates[l][47]->data[r][c] = flowstates[l][12]->data[r][c];
    }

    return dt_req_final;
   }

  return _dt;
}
#endif
