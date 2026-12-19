#ifndef FULLFLOOD_3CASCHELPER_H
#define FULLFLOOD_3CASCHELPER_H


template<typename F>
void ForEach3CascEdge(double _dt,float _dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, int r2, int c2, int l2, int dx, int dy, bool include_edge, const F & lambda,int ca, int ca2, int r0, int c0)
{
   //check
    //FF::cout << "for reach edge " << r2 << "  " << c2 << "  "<<  l2 << " " << std::endl;
    if(r2 < 0 || c2 <0 || r2 >= flowstates[l2][0]->nrRows() || c2 >= flowstates[l2][0]->nrCols())
    {
        return;
    }
    bool do_this = true;

    if(r2+dy > -1 && c2+dx > -1 && r2+dy < flowstates[l2][0]->Rows() && c2+dx < flowstates[l2][0]->Cols())
    {
        if(pcr::isMV(flowstates[l2][0]->data[r2+dy][c2+dx]) && !include_edge)
        {
            do_this=false;
        }
    }
     if(do_this)
     {
        if(flowstates[l2][2]->data[r2][c2] > 0.5 && l < flowstates.size() -1)
        {
            //do the edges in the specific direction
            ForEach3CascEdge(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1 + dy-dx, c2*3+1 +dx-dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2, r0*3+1, c0*3+1);
            ForEach3CascEdge(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1 + dy   , c2*3+1 +dx   , l2+1,dx,dy,include_edge, (lambda),ca, ca2, r0*3+1, c0*3+1);
            ForEach3CascEdge(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1 + dy+dx, c2*3+1 +dx+dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2, r0*3+1, c0*3+1);

        }else
        {
            if(r2+dy > -1 && c2+dx > -1 && r2+dy < flowstates[l2][0]->Rows() && c2+dx < flowstates[l2][0]->Cols())
            {
                //only do the corners once
                if(std::abs(r2 - r0) == std::abs(c2-c0))
                {
                    //if(dx == 0)
                    {
                        lambda(r2,c2,l2,_dx,ca, ca2);
                    }
                }else
                {
                    lambda(r2,c2,l2,_dx,ca, ca2);
                }
            }else if(include_edge)
            {
               //get z's, h's, v's
                if(std::abs(r2 - r0) == std::abs(c2-c0))
                {
                    //if(dx == 0)
                    {
                        lambda(r2,c2,l2,_dx,ca, ca2);
                    }
                }else
                {
                    lambda(r2,c2,l2,_dx,ca, ca2);
                }
            }
        }
    }

}

template<typename F>
void ForEach3CascEdgeP(double _dt,float _dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, int r2, int c2, int l2, bool include_edge, const F & lambda)
{
    std::vector<int> dxi = {1,-1,0,0};
    std::vector<int> dyi = {0,0,1,-1};
    std::vector<int> cai = {1,1,2,2};
    std::vector<int> ca2i = {1,-1,1,-1};

    if(!(flowstates[l2][2]->data[r2][c2] > 0.5 && l < flowstates.size() -1))
    {
        lambda(r2,c2,l2,_dx,0,0);
        return;
    }

    for(int i = 0; i < 4; i++)
    {
        int dx = dxi[i];
        int dy = dyi[i];
        int ca = cai[i];
        int ca2 = ca2i[i];


        bool do_this = true;

        if(r2+dy > -1 && c2+dx > -1 && r2+dy < flowstates[l2][0]->Rows() && c2+dx < flowstates[l2][0]->Cols())
        {
            if(pcr::isMV(flowstates[l2][0]->data[r2+dy][c2+dx]) && !include_edge)
            {
                do_this=false;
            }
        }
         if(do_this)
         {
             if(flowstates[l2][2]->data[r2][c2] > 0.5 && l < flowstates.size() -1)
             {
                 //do the edges in the specific direction
                 ForEach3CascEdge(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1 + dy-dx, c2*3+1 +dx-dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2, r*3+1, c*3+1);
                 ForEach3CascEdge(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1 + dy   , c2*3+1 +dx   , l2+1,dx,dy,include_edge, (lambda),ca, ca2, r*3+1, c*3+1);
                 ForEach3CascEdge(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1 + dy+dx, c2*3+1 +dx+dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2, r*3+1, c*3+1);

             }else
             {
                 if(r2+dy > -1 && c2+dx > -1 && r2+dy < flowstates[l2][0]->Rows() && c2+dx < flowstates[l2][0]->Cols())
                 {
                     lambda(r2,c2,l2,_dx,ca, ca2);
                 }else if(include_edge)
                 {
                    //get z's, h's, v's
                    lambda(r2,c2,l2,_dx,ca, ca2);
                 }

             }
         }

    }
}


template<typename F>
void ForEach3CascNeighborCachedSuperCells(double _dt,float _dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, int r2, int c2, int l2, int dx, int dy, bool include_edge, const F & lambda,int ca, int ca2)
{
   //check
   //FF::cout << "MinDTnb  " << r2 << " " << c2 << " " << l2 <<std::endl;
   if(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->Rows() && c2 < flowstates[l2][0]->Cols())
   {
    if(!pcr::isMV(flowstates[l2][0]->data[r2][c2]) || include_edge)
    {
        //check if this neighbor is part of a cache pixel
        if(flowstates[0][17] != nullptr)
        {
            //number of level-l2 cells along one side of a level-0 supercell, used to find the supercell index
            //(was 3^(l2-1), which pointed at the wrong supercell for every level)
            int div = std::max(1,(int)std::pow(3,l2));
            int rb = r2/div;
            int cb = c2/div;

            if(rb < flowstates[0][17]->nrRows() && cb < flowstates[0][17]->nrCols())
            {
                if(flowstates[0][17]->data[rb][cb] > 0.5f)
                {
                    lambda(rb,cb,0,_dx*div,ca, ca2);
                    return;
                }
            }
        }
        //check if we have the a neighbor which is in another superpixel, that is not subgridded
        bool do_super = false;
        int r2_ll = r2/3;
        int c2_ll = c2/3;
        if(l2 > 0 )
        {
            do_super = flowstates[l2-1][2]->data[r2_ll][c2_ll] < 0.5;
        }
        if(do_super) //should we use the supergrid for this neighbor
        {
          ForEach3CascNeighbor(_dt,_dx*3.0,flowstates,r,c,l, (r2/3), (c2/3), l2-1,dx,dy, include_edge, (lambda),ca, ca2);
        }
        //is the neighbor not subgridded, or are we in the last grid
        else if(!(flowstates[l2][2]->data[r2][c2] > 0.5)  || !(l2 < flowstates.size()-1))
        {
          //call lambda
          lambda(r2,c2,l2,_dx,ca, ca2);
        }else{ //if the neighbor is further subgridded
          //call this same function three times, for each neighboring sub-pixel at the boundary
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy+dx, c2*3+1-dx+dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2);
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy   , c2*3+1-dx,    l2+1,dx,dy,include_edge, (lambda),ca, ca2);
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy-dx, c2*3+1-dx-dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2);
        }
    }
   }else if(include_edge)
   {
      //get z's, h's, v's
      lambda(r2,c2,l2,_dx,ca, ca2);
   }

}

template<typename F>
void ForEach3CascNeighborCached(double _dt,float _dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, int r2, int c2, int l2, int dx, int dy, bool include_edge, const F & lambda,int ca, int ca2)
{
   //check
   //FF::cout << "MinDTnb  " << r2 << " " << c2 << " " << l2 <<std::endl;
   if(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->Rows() && c2 < flowstates[l2][0]->Cols())
   {
    if(!pcr::isMV(flowstates[l2][0]->data[r2][c2]) || include_edge)
    {
        //check if this neighbor is part of a cache pixel
        if(flowstates[0][17] != nullptr)
        {
            //number of level-l2 cells along one side of a level-0 supercell, used to find the supercell index
            //(was 3^(l2-1), which pointed at the wrong supercell for every level)
            int div = std::max(1,(int)std::pow(3,l2));
            int rb = r2/div;
            int cb = c2/div;

            if(rb < flowstates[0][17]->nrRows() && cb < flowstates[0][17]->nrCols())
            {
                if(flowstates[0][17]->data[rb][cb] > 0.5f)
                {
                    ForEach3CascNeighbor(_dt,_dx*((float)(div)),flowstates,r,c,l, rb, cb, 0 /*l0*/,dx,dy, include_edge, (lambda),ca, ca2);
                    return;
                }
            }
        }
        //check if we have the a neighbor which is in another superpixel, that is not subgridded
        bool do_super = false;
        int r2_ll = r2/3;
        int c2_ll = c2/3;
        if(l2 > 0 )
        {
            do_super = flowstates[l2-1][2]->data[r2_ll][c2_ll] < 0.5;
        }
        if(do_super) //should we use the supergrid for this neighbor
        {
          ForEach3CascNeighbor(_dt,_dx*3.0,flowstates,r,c,l, (r2/3), (c2/3), l2-1,dx,dy, include_edge, (lambda),ca, ca2);
        }
        //is the neighbor not subgridded, or are we in the last grid
        else if(!(flowstates[l2][2]->data[r2][c2] > 0.5)  || !(l2 < flowstates.size()-1))
        {
          //call lambda
          lambda(r2,c2,l2,_dx,ca, ca2);
        }else{ //if the neighbor is further subgridded
          //call this same function three times, for each neighboring sub-pixel at the boundary
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy+dx, c2*3+1-dx+dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2);
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy   , c2*3+1-dx,    l2+1,dx,dy,include_edge, (lambda),ca, ca2);
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy-dx, c2*3+1-dx-dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2);
        }
    }
   }else if(include_edge)
   {
      //get z's, h's, v's
      lambda(r2,c2,l2,_dx,ca, ca2);
   }

}

template<typename F>
void ForEach3CascNeighbor(double _dt,float _dx,std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, int r2, int c2, int l2, int dx, int dy, bool include_edge, const F & lambda,int ca, int ca2)
{
   //check
   //FF::cout << "MinDTnb  " << r2 << " " << c2 << " " << l2 <<std::endl;
   if(r2 > -1 && c2 > -1 && r2 < flowstates[l2][0]->Rows() && c2 < flowstates[l2][0]->Cols())
   {
    if(!pcr::isMV(flowstates[l2][0]->data[r2][c2]) || include_edge)
    {
        //check if we have the a neighbor which is in another superpixel, that is not subgridded
        bool do_super = false;
        int r2_ll = r2/3;
        int c2_ll = c2/3;
        if(l2 > 0 )
        {
            do_super = flowstates[l2-1][2]->data[r2_ll][c2_ll] < 0.5;
        }
        if(do_super) //should we use the supergrid for this neighbor
        {
          ForEach3CascNeighbor(_dt,_dx*3.0,flowstates,r,c,l, (r2/3), (c2/3), l2-1,dx,dy, include_edge, (lambda),ca, ca2);
        }
        //is the neighbor not subgridded, or are we in the last grid
        else if(!(flowstates[l2][2]->data[r2][c2] > 0.5)  || !(l2 < flowstates.size()-1))
        {
          //call lambda
          lambda(r2,c2,l2,_dx,ca, ca2);
        }else{ //if the neighbor is further subgridded
          //call this same function three times, for each neighboring sub-pixel at the boundary
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy+dx, c2*3+1-dx+dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2);
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy   , c2*3+1-dx,    l2+1,dx,dy,include_edge, (lambda),ca, ca2);
          ForEach3CascNeighbor(_dt,_dx/3.0,flowstates,r,c,l, r2*3+1-dy-dx, c2*3+1-dx-dy, l2+1,dx,dy,include_edge, (lambda),ca, ca2);
        }
    }
   }else if(include_edge)
   {
      //get z's, h's, v's
      lambda(r2,c2,l2,_dx,ca, ca2);
   }

}

template<typename F>
void ForEachSubCell(int r, int c, int l, std::vector<std::vector<GeoMapf *>> &flowstates,float dx, const F & lambda)
{
    if(!(r > -1 && c > -1 && r < flowstates[l][0]->nrRows() && c < flowstates[l][0]->nrCols()))
    {
        return;
    }
   if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
   {
      for(int r2 = 0; r2 < 3; r2++)
      {
          for (int c2 = 0; c2 < 3; c2++)
          {
              ForEachSubCell(r * 3 + r2,c*3 + c2, l+1,flowstates,dx/3.0,lambda);
          }
      }

      return;

   }else{

       lambda(r,c,l,flowstates,dx);
   }



}

/*
 * @brief
 * Dynamic subgrid cache of a supercell (on-the-fly subgrid)
 *
 * A cached supercell keeps the water surface and velocity pattern its subcells had when the cache was made.
 * During the cache, only two things evolve for the whole supercell:
 *  - a uniform water level shift dl (all wet subcells rise or fall together)
 *  - a uniform velocity shift (dux,duy) (added to the velocity of all wet subcells)
 * Every subcell stores a shift threshold s, its water height is then h = max(0, dl + tx x + ty y - s).
 * tx and ty tilt the level shift over the supercell (x and y the position of the subcell relative to the centre of the
 * supercell, in units of the supercell size, so tx is the change of the level shift from the west to the east edge).
 * The tilt follows the slope of the water surface around the supercell (see AdaptCacheTilt). Without it, the shift was
 * the same everywhere, and when the water surface slope of a river changed during a cache, the edges of the supercell
 * no longer matched the water level of their neighbors: steps in the water level on the supercell edges.
 * Only the largest connected body of water in the supercell takes part in the shift (the pool). Water that is not
 * connected to it (a puddle, a pond behind a dike) is frozen at its depth, otherwise water entering the pool on one side
 * would instantly raise these as well, and the supercell would act as one big reservoir.
 * For a subcell of the pool, s = -h0 (so h = h0 + dl).
 * For a dry subcell next to the pool, s is the height of its bed above the water level of that neighbor, so it gets wet
 * when the level rises above its bed. A dry subcell not next to the pool is never reached (s = FF_CACHE_SBLOCKED).
 * A frozen subcell has s = FF_CACHE_SBLOCKED, its depth in [8] and FF_CACHE_FROZEN in [9].
 * The total volume is then a known, monotone function of dl (the subgrid storage curve, including wetting and drying of
 * single subcells), and the subcells can be rebuilt exactly at any time (for neighbors, output and when the cache is released).
 *
 * Storage while cached (level 0 maps of the supercell, the new value is written by the solver, then copied):
 * [4]/[7] mean water height (volume/valid area), [5]/[8] and [6]/[9] the velocity shift, [53]/[54] the level shift,
 * [55]/[56] the wet area fraction at the current level shift, [58]/[59] the tilt tx/ty, [60] the number of successive
 * checks with a step in water level over the edge, [18] the valid area (m2), [19] and [49] the largest level
 * and velocity shift for which the cache stays valid, [20] the level shift at the last cache check, [57] the largest rate
 * of level change for which the cache stays valid (m/s)
 * Storage of the subcells while cached: [7] shift threshold s, [8] and [9] velocity when the cache was made.
 * Their [4],[5],[6] are rebuilt after each outer timestep (for output, grid adaptation and the channel exchange).
 *
 * Stream mode (flag [17] = 2, the mode above has flag 1)
 * In steep, friction-dominated flow (streams and sheet flow on slopes) a rising or falling discharge does not shift the water
 * level uniformly: the depth follows the discharge, as in Manning's equation (h ~ q^0.6). A stream-mode cache scales the
 * pattern instead: with scale factor a (1 when the cache is made), every subcell of the pool has unit discharge a * q0,
 * water height h0 * a^0.6 and velocity u0 * a^0.4. The volume of the pool is then S * a^0.6 (S the pool volume when the
 * cache was made), so a follows exactly from the volume. The wet area stays as it was.
 * Storage differences with the level mode: [53]/[54] hold the scale factor a, [49] holds S, [19] the largest allowed change
 * of a, [57] the largest allowed rate of change of a (1/s), and the subcells store h0 in [7] (0 for dry subcells).
 */

//water height above which a subcell counts as wet for the supergrid cache
static const float FF_CACHE_HWET = 0.000001f;

//shift threshold of a dry subcell that can not be reached by the water of the cached supercell
static const float FF_CACHE_SBLOCKED = 1.0e6f;

//marker of a frozen subcell (water not connected to the pool of the cached supercell)
static const float FF_CACHE_FROZEN = 1.0e30f;

//exponent of the water height with discharge in stream mode (Manning, wide channel: h ~ q^(3/5))
static const float FF_CACHE_STREAM_P = 0.6f;

//is cached supercell (r,c) in stream mode
inline bool IsCacheStreamMode(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c)
{
    return flowstates[0][17]->data[r][c] > 1.5f;
}

//is subcell (l,r,c) of a cached supercell frozen (see above)
inline bool IsCacheLeafFrozen(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c)
{
    return flowstates[l][9]->data[r][c] > 0.5f * FF_CACHE_FROZEN;
}

//state of a cached supercell at a given time
struct FFCacheBlockState
{
    float hbar = 0.0; //mean water height over the valid area (m)
    float dl = 0.0;   //water level shift since the cache was made (m)
    float dux = 0.0;  //velocity shift since the cache was made (m/s)
    float duy = 0.0;
    float fw = 0.0;   //wet area fraction at this level shift
    float heff = 0.0; //mean water height over the wet area (m)
    float tx = 0.0;   //tilt of the level shift over the supercell (m from the west to the east edge, level mode)
    float ty = 0.0;   //(m from the north to the south edge)
    bool stream = false; //stream mode: dl holds the scale factor (see above)
};

//position of cell (l,r,c) relative to the centre of supercell (rb,cb), in units of the supercell size
//(-0.5 to 0.5 inside the supercell)
inline void GetCacheRelPos(int l, int r, int c, int rb, int cb, float &xr, float &yr)
{
    int p = 1;
    for(int i = 0; i < l; i++)
    {
        p *= 3;
    }
    xr = (((float)(c)) + 0.5f)/((float)(p)) - ((float)(cb)) - 0.5f;
    yr = (((float)(r)) + 0.5f)/((float)(p)) - ((float)(rb)) - 0.5f;
}

//tilt of the level shift at subcell (l,r,c) of supercell (rb,cb)
inline float GetCacheTiltAt(float tx, float ty, int l, int r, int c, int rb, int cb)
{
    if(tx == 0.0f && ty == 0.0f)
    {
        return 0.0f;
    }
    float xr, yr;
    GetCacheRelPos(l,r,c,rb,cb,xr,yr);
    return tx * xr + ty * yr;
}

//does this set of maps hold the tilt of cached supercells (and the count of edge steps, see FlowGridUnCachify)
inline bool HasCacheTilt(std::vector<std::vector<GeoMapf *>> &flowstates)
{
    return flowstates[0].size() > 60 && flowstates[0][58] != nullptr && flowstates[0][59] != nullptr && flowstates[0][60] != nullptr;
}

//is the cell (l,r,c) inside a cached supercell, and which one (rb,cb at level 0)
inline bool IsInCachedSuperCell(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c, int &rb, int &cb)
{
    if(flowstates[0][17] == nullptr || r < 0 || c < 0)
    {
        return false;
    }
    int div = 1;
    for(int i = 0; i < l; i++)
    {
        div *= 3;
    }
    rb = r/div;
    cb = c/div;
    if(rb >= flowstates[0][17]->nrRows() || cb >= flowstates[0][17]->nrCols())
    {
        return false;
    }
    return flowstates[0][17]->data[rb][cb] > 0.5f;
}

/*
 * @brief
 * Get the state of cached supercell (rb,cb).
 * With rollback (local timestepping), the part of its last timestep that lies beyond tglob is undone linearly,
 * in the same way as for normal cells. The level shift follows from the change in volume over the wet area.
 */
inline FFCacheBlockState GetCacheBlockState(std::vector<std::vector<GeoMapf *>> &flowstates, int rb, int cb, double tglob, bool rollback)
{
    FFCacheBlockState s;
    s.hbar = flowstates[0][4]->data[rb][cb];
    s.dux = flowstates[0][5]->data[rb][cb];
    s.duy = flowstates[0][6]->data[rb][cb];
    s.dl = flowstates[0][53]->data[rb][cb];
    s.fw = flowstates[0][55]->data[rb][cb];
    s.stream = IsCacheStreamMode(flowstates,rb,cb);
    if(!s.stream && HasCacheTilt(flowstates))
    {
        s.tx = flowstates[0][58]->data[rb][cb];
        s.ty = flowstates[0][59]->data[rb][cb];
    }

    if(rollback && flowstates[0][21] != nullptr)
    {
        float dt_frac_r = std::min(1.0,std::max(0.0,(flowstates[0][12]->data[rb][cb]-tglob))/std::max(1e-12f,flowstates[0][34]->data[rb][cb]));
        float dtl = flowstates[0][34]->data[rb][cb];
        float dh = dtl * flowstates[0][14]->data[rb][cb] * dt_frac_r;
        s.hbar = std::max(0.0f,s.hbar - dh);
        if(s.stream)
        {
            //pool volume S * a^p, so da = dV/(p S a^(p-1))
            float S = std::max(1e-12f,flowstates[0][49]->data[rb][cb]);
            float a = std::max(1e-6f,s.dl);
            float dvda = FF_CACHE_STREAM_P * S * std::pow(a,FF_CACHE_STREAM_P - 1.0f);
            s.dl = std::max(0.0f,a - dh * flowstates[0][18]->data[rb][cb]/std::max(1e-12f,dvda));
        }else
        {
            s.dl = s.dl - dh/std::max(0.001f,s.fw);
        }
        s.dux -= dtl * flowstates[0][15]->data[rb][cb] * dt_frac_r;
        s.duy -= dtl * flowstates[0][16]->data[rb][cb] * dt_frac_r;
    }
    s.heff = s.hbar/std::max(0.001f,s.fw);
    return s;
}

//rebuild water height and velocity of subcell (l,r,c) of a cached supercell with state s
inline void GetCacheLeafState(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c, const FFCacheBlockState &s, float &h, float &vx, float &vy)
{
    if(IsCacheLeafFrozen(flowstates,l,r,c))
    {
        h = flowstates[l][8]->data[r][c];
        vx = 0.0;
        vy = 0.0;
        return;
    }
    if(s.stream)
    {
        //stream mode: depth h0 a^p, velocity u0 a^(1-p), so the unit discharge is a q0
        float a = std::max(0.0f,s.dl);
        float h0 = flowstates[l][7]->data[r][c];
        h = h0 > 0.0f? h0 * std::pow(a,FF_CACHE_STREAM_P) : 0.0f;
        if(h > 0.0f)
        {
            float fu = std::pow(a,1.0f - FF_CACHE_STREAM_P);
            vx = std::min(25.0f,std::max(-25.0f,flowstates[l][8]->data[r][c] * fu));
            vy = std::min(25.0f,std::max(-25.0f,flowstates[l][9]->data[r][c] * fu));
        }else
        {
            vx = 0.0;
            vy = 0.0;
        }
        return;
    }
    float tilt = 0.0f;
    if(s.tx != 0.0f || s.ty != 0.0f)
    {
        int p = 1;
        for(int i = 0; i < l; i++)
        {
            p *= 3;
        }
        tilt = GetCacheTiltAt(s.tx,s.ty,l,r,c,r/p,c/p);
    }
    h = std::max(0.0f,s.dl + tilt - flowstates[l][7]->data[r][c]);
    if(h > 0.0f)
    {
        vx = std::min(25.0f,std::max(-25.0f,flowstates[l][8]->data[r][c] + s.dux));
        vy = std::min(25.0f,std::max(-25.0f,flowstates[l][9]->data[r][c] + s.duy));
    }else
    {
        vx = 0.0;
        vy = 0.0;
    }
}

/*
 * @brief
 * Lists of a cached supercell, made once per outer timestep by the solver (see FFCacheSCListBuild):
 *  - sub: its subcells, in the order of ForEachSubCell, each with its range of faces
 *  - faces: per subcell the faces with a higher subcell of the same supercell (the terrain force, see
 *    DoMassMomentumCachedSuperCell), in the order of ForEach3CascNeighbor
 *  - edges: its edge subcells, in the order of ForEach3CascEdgeP, each with its range of targets
 *  - targets: per edge subcell the neighbors outside the supercell, in the order of ForEach3CascNeighbor
 * They only depend on the grid, the caches and the elevation, which do not change during an outer timestep. Going through
 * the lists gives the same calls in the same order as the recursive functions, without the search.
 */
struct FFCacheItem
{
    int r;
    int c;
    int l;
    float dy;
    int ca;
    int ca2;
    int i0;
    int i1;
};

struct FFCacheSCList
{
    bool valid = false;
    std::vector<FFCacheItem> sub;
    std::vector<FFCacheItem> faces;
    std::vector<FFCacheItem> edges;
    std::vector<FFCacheItem> targets;
};

//the lists of the cached supercells of one outer timestep (FFSolverWork::cache, fullflood_svsolve.h)
struct FFCacheLists
{
    //only set by the solver while the lists are valid
    bool active = false;
    float dx = 0.0;
    int nr = 0;
    int nc = 0;
    std::vector<FFCacheSCList> sc;
};

//lists of cached supercell (r,c) with supercell size dx, or nullptr when there are none (then use the recursive functions;
//cache nullptr: outside a solve)
inline const FFCacheSCList * GetCacheSCList(const FFCacheLists * cache, int r, int c, float dx)
{
    if(cache == nullptr)
    {
        return nullptr;
    }
    const FFCacheLists &cl = *cache;
    if(!cl.active || dx != cl.dx || r < 0 || c < 0 || r >= cl.nr || c >= cl.nc)
    {
        return nullptr;
    }
    const FFCacheSCList &s = cl.sc[r * cl.nc + c];
    return s.valid? &s : nullptr;
}

inline void FFCacheSCListBuild(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, float dx, FFCacheSCList &s)
{
    s.valid = false;
    s.sub.clear();
    s.faces.clear();
    s.edges.clear();
    s.targets.clear();
    if(flowstates[0][17] == nullptr || !(flowstates[0][17]->data[r][c] > 0.5f) || !(flowstates[0][2]->data[r][c] > 0.5f && 0 < flowstates.size()-1))
    {
        return;
    }

    ForEachSubCell(r,c,0,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
        FFCacheItem it = {r2,c2,l2,dy,0,0,(int)(s.faces.size()),0};
        float z = flowstates[l2][0]->data[r2][c2];
        if(!pcr::isMV(z))
        {
            //(the same conditions as the terrain force in DoMassMomentumCachedSuperCell)
            auto rec = [&](int r3,int c3,int l3,float dyn, int ca, int ca2)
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
                s.faces.push_back({r3,c3,l3,dyn,ca,ca2,0,0});
            };
            ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2,c2+1,l2,1,0,false, rec,1,1);
            ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2,c2-1,l2,-1,0,false, rec,1,-1);
            ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2+1,c2,l2,0,1,false, rec,2,1);
            ForEach3CascNeighbor(0.0,dy,flowstates, r2, c2, l2, r2-1,c2,l2,0,-1,false, rec,2,-1);
        }
        it.i1 = (int)(s.faces.size());
        s.sub.push_back(it);
    });

    ForEach3CascEdgeP(0.0,dx,flowstates, r, c, 0, r,c,0,true,[&](int r2e,int c2e,int l2e,float dye, int cae, int ca2e){
        //(the edge subcells that are skipped in DoMassMomentumCachedSuperCell are left out)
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
        FFCacheItem it = {r2e,c2e,l2e,dye,cae,ca2e,(int)(s.targets.size()),0};
        int ddx = cae == 1? ca2e : 0;
        int ddy = cae == 2? ca2e : 0;
        ForEach3CascNeighbor(0.0,dye,flowstates, r2e, c2e, l2e, r2e + ddy,c2e + ddx,l2e,ddx,ddy,true, [&](int r3,int c3,int l3,float dyn, int ca, int ca2){
            s.targets.push_back({r3,c3,l3,dyn,ca,ca2,0,0});
        },cae,ca2e);
        it.i1 = (int)(s.targets.size());
        s.edges.push_back(it);
    });
    s.valid = true;
}

//ForEachSubCell of a cached supercell, through its list when there is one
template<typename F>
inline void ForEachSubCellL(const FFCacheSCList * s, int r, int c, std::vector<std::vector<GeoMapf *>> &flowstates, float dx, const F & lambda)
{
    if(s == nullptr)
    {
        ForEachSubCell(r,c,0,flowstates,dx,lambda);
        return;
    }
    for(const FFCacheItem &it : s->sub)
    {
        lambda(it.r,it.c,it.l,flowstates,it.dy);
    }
}

//ForEach3CascEdgeP of a cached supercell, through its list when there is one (then only the edge subcells that are used)
template<typename F>
inline void ForEach3CascEdgePL(const FFCacheSCList * s, double _dt, float dx, std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, const F & lambda)
{
    if(s == nullptr)
    {
        ForEach3CascEdgeP(_dt,dx,flowstates, r, c, 0, r,c,0,true,lambda);
        return;
    }
    for(const FFCacheItem &it : s->edges)
    {
        lambda(it.r,it.c,it.l,it.dy,it.ca,it.ca2);
    }
}

//neighbors of edge subcell k of a cached supercell (ForEach3CascNeighbor with include_edge), through its list when there is one
template<typename F>
inline void ForEachCacheEdgeTarget(const FFCacheSCList * s, int k, double _dt, float dye, std::vector<std::vector<GeoMapf *>> &flowstates, int r2e, int c2e, int l2e, int ddx, int ddy, const F & lambda, int cae, int ca2e)
{
    if(s == nullptr)
    {
        ForEach3CascNeighbor(_dt,dye,flowstates, r2e, c2e, l2e, r2e + ddy,c2e + ddx,l2e,ddx,ddy,true, lambda,cae,ca2e);
        return;
    }
    const FFCacheItem &e = s->edges[k];
    for(int i = e.i0; i < e.i1; i++)
    {
        const FFCacheItem &t = s->targets[i];
        lambda(t.r,t.c,t.l,t.dy,t.ca,t.ca2);
    }
}

/*
 * @brief
 * Level shift of cached supercell (r,c) of which the pool holds volume vol (m3, without the frozen water): the inverse of
 * the storage curve V(dl) = sum of area * max(0, dl - s) over all subcells.
 * V is piecewise linear and convex in dl, Newton iterations converge in one or two steps when no subcell changes
 * between wet and dry, and the result is then exact. s_min is the lowest shift threshold of the subcells.
 * With a tilt (tx,ty), the threshold of each subcell is lowered by its tilt (see GetCacheLeafState).
 */
inline float SolveCacheLevelShift(std::vector<std::vector<GeoMapf *>> &flowstates, const FFCacheLists * cache, int r, int c, float dx, double vol, float dl_guess, double s_min, double a_valid, float tx = 0.0f, float ty = 0.0f)
{
    if(vol <= 0.0 || s_min > 0.5 * FF_CACHE_SBLOCKED)
    {
        return (float)(std::min(s_min,0.0));
    }
    bool tilted = tx != 0.0f || ty != 0.0f;
    const FFCacheSCList * scl = GetCacheSCList(cache,r,c,dx);
    if(tilted)
    {
        //lowest threshold including the tilt
        double s_min_t = 1e30;
        ForEachSubCellL(scl,r,c,flowstates,dx,[&](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
            if(!pcr::isMV(flowstates[l2][0]->data[r2][c2]))
            {
                double s = flowstates[l2][7]->data[r2][c2];
                if(s < 0.5 * FF_CACHE_SBLOCKED)
                {
                    s_min_t = std::min(s_min_t,s - GetCacheTiltAt(tx,ty,l2,r2,c2,r,c));
                }
            }
        });
        if(s_min_t < 1e29)
        {
            s_min = s_min_t;
        }
    }

    double dl = std::max((double)(dl_guess),s_min);
    for(int iter = 0; iter < 50; iter++)
    {
        double v = 0.0;
        double a = 0.0;
        ForEachSubCellL(scl,r,c,flowstates,dx,[&v,&a,dl,tilted,tx,ty,r,c](int r2, int c2, int l2, std::vector<std::vector<GeoMapf *>> &flowstates,float dy){
            if(!pcr::isMV(flowstates[l2][0]->data[r2][c2]))
            {
                double s = flowstates[l2][7]->data[r2][c2];
                if(tilted)
                {
                    s -= GetCacheTiltAt(tx,ty,l2,r2,c2,r,c);
                }
                if(dl > s)
                {
                    v += dy*dy * (dl - s);
                    a += dy*dy;
                }
            }
        });
        if(a <= 0.0)
        {
            //below the lowest subcell, start just above it
            dl = s_min + vol/std::max(1e-12,a_valid);
            continue;
        }
        double dl_new = dl + (vol - v)/a;
        bool done = std::fabs(dl_new - dl) <= 1e-7 * (1.0 + std::fabs(dl));
        dl = dl_new;
        if(done)
        {
            break;
        }
    }
    return (float)(dl);
}

//copy the new state of a cached supercell to its current state (end of a solver sub-step)
inline void CopyCacheBlockNewState(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c)
{
    flowstates[0][53]->data[r][c] = flowstates[0][54]->data[r][c];
    flowstates[0][55]->data[r][c] = flowstates[0][56]->data[r][c];
}

#endif // FULLFLOOD_3CASCHELPER_H
