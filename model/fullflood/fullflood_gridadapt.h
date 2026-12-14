#ifndef FULLFLOOD_GRIDADAPT_H
#define FULLFLOOD_GRIDADAPT_H

#include <algorithm>

//a subgrid is only removed when the water height is below this fraction of the refinement threshold
//(hysteresis, using the same threshold for both made cells switch back and forth, every switch being a small shock)
static const float FF_COARSEN_FACTOR = 0.5f;

/*
 * @brief
 * Find the water level eta for which sum(max(0, eta - z_i)) equals vol, for n cells of equal area.
 * vol is in units of water height times the area of one cell. The array z is sorted in place.
 * Used to spread the water of a coarse cell over its subcells as one flat water surface.
 */
inline float GetLevelForVolume(float * z, int n, float vol)
{
    if(n <= 0)
    {
        return 0.0;
    }
    std::sort(z, z + n);
    double z_sum = 0.0;
    for(int k = 0; k < n; k++)
    {
        //with the lowest k+1 cells wet, the volume is (k+1)*eta - sum(z)
        z_sum += z[k];
        double eta = (vol + z_sum)/((double)(k+1));
        if(k == n-1 || eta <= z[k+1])
        {
            return (float)(eta);
        }
    }
    return z[n-1];
}

/*
 * @brief
 * Water depth of every finest pixel inside coarse leaf cells (R27, R9 and R3), for the output.
 * A coarse cell has one water height for its whole area. Writing that height to all its pixels gave square patches of
 * equal depth on a varying bed (most visible in deep rivers, which can stay coarse), and wet pixels on the higher parts.
 * Here the water of a coarse cell is spread over its pixels below one water surface with the same volume: the volume is
 * the cell height times the number of pixels inside the grid, spread over the pixels with a valid bed level.
 * The surface has the slope of the water surface between the cell and its wet neighbors. In a lake or a slow deep river
 * that is (nearly) flat, as when the cell is refined (see CheckSubGridDo). On a slope with thin sheet flow it follows
 * the terrain, so the depth stays about uniform: a flat level put all the water of such a cell in its lowest pixels.
 * Thin water (below 5 cm) keeps the depth of the cell on all its pixels, as before: on rough slopes the surface slope
 * estimated from the neighbors is not reliable enough, and gathered the water of a cell in a few pixels (up to 0.3 m of
 * false depth in a steep test). Between 5 and 30 cm both are blended. Cells of cached supercells are included, their leaves hold the rebuilt state
 * (see MaterializeSuperCellCache). Pixels of finest (R1) leaves, and missing values, get -1.
 * This only changes the output, not the state of the model.
 */
//water level of the leaf cell that holds pixel (rp,cp), and the centre of that leaf (pixel units). false when outside the
//grid, missing or dry
inline bool GetLeafLevelAtPixel(std::vector<std::vector<GeoMapf *>> &flowstates, int rp, int cp, float &eta, float &xc, float &yc)
{
    int nl = (int)(flowstates.size());
    GeoMapf * DEM = flowstates[nl-1][0];
    if(rp < 0 || cp < 0 || rp > DEM->Rows()-1 || cp > DEM->Cols()-1)
    {
        return false;
    }
    int size = 1;
    for(int i = 0; i < nl-1; i++)
    {
        size *= 3;
    }
    int l = 0;
    while(true)
    {
        int r = rp/size;
        int c = cp/size;
        if(r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
        {
            return false;
        }
        if(flowstates[l][2]->data[r][c] > 0.5f && l < nl-1)
        {
            l++;
            size /= 3;
            continue;
        }
        float z = flowstates[l][0]->data[r][c];
        float h = flowstates[l][4]->data[r][c];
        if(pcr::isMV(z) || !(h > 0.0f))
        {
            return false;
        }
        eta = z + h;
        xc = ((float)(c)) * size + 0.5f * size;
        yc = ((float)(r)) * size + 0.5f * size;
        return true;
    }
}

inline void ReconstructCoarseLeafDepthRec(std::vector<std::vector<GeoMapf *>> &flowstates, GeoMapf * mOUT, int r, int c, int l, std::vector<float> &zbuf)
{
    int nl = (int)(flowstates.size());
    if(r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
    {
        return;
    }
    if(flowstates[l][2]->data[r][c] > 0.5f && l < nl-1)
    {
        for(int r2 = 0; r2 < 3; r2++)
        {
            for (int c2 = 0; c2 < 3; c2++)
            {
                ReconstructCoarseLeafDepthRec(flowstates,mOUT,r * 3 + r2,c*3 + c2,l+1,zbuf);
            }
        }
        return;
    }
    if(l >= nl-1)
    {
        return;
    }

    //pixels of this leaf at the finest level
    GeoMapf * DEM = flowstates[nl-1][0];
    int size = 1;
    for(int i = l; i < nl-1; i++)
    {
        size *= 3;
    }
    int r0 = r * size;
    int c0 = c * size;
    int r1 = std::min(r0 + size,DEM->Rows());
    int c1 = std::min(c0 + size,DEM->Cols());
    if(r0 >= r1 || c0 >= c1)
    {
        return;
    }

    float h = flowstates[l][4]->data[r][c];
    int n_in = (r1-r0)*(c1-c0);

    //slope of the water surface (m per pixel), from the wet neighbors on both sides, or one side
    float gx = 0.0f;
    float gy = 0.0f;
    float xc = ((float)(c0)) + 0.5f * size;
    float yc = ((float)(r0)) + 0.5f * size;
    if(h > 0.0f && !pcr::isMV(flowstates[l][0]->data[r][c]))
    {
        float eta_c = flowstates[l][0]->data[r][c] + h;
        int rm = r0 + size/2;
        int cm = c0 + size/2;
        float e1, e2, x1, x2, y1, y2;
        bool w1 = GetLeafLevelAtPixel(flowstates,rm,c0-1,e1,x1,y1);
        bool w2 = GetLeafLevelAtPixel(flowstates,rm,c0+size,e2,x2,y2);
        if(w1 && w2)
        {
            gx = (e2 - e1)/std::max(1.0f,x2 - x1);
        }else if(w1)
        {
            gx = (eta_c - e1)/std::max(1.0f,xc - x1);
        }else if(w2)
        {
            gx = (e2 - eta_c)/std::max(1.0f,x2 - xc);
        }
        w1 = GetLeafLevelAtPixel(flowstates,r0-1,cm,e1,x1,y1);
        w2 = GetLeafLevelAtPixel(flowstates,r0+size,cm,e2,x2,y2);
        if(w1 && w2)
        {
            gy = (e2 - e1)/std::max(1.0f,y2 - y1);
        }else if(w1)
        {
            gy = (eta_c - e1)/std::max(1.0f,yc - y1);
        }else if(w2)
        {
            gy = (e2 - eta_c)/std::max(1.0f,y2 - yc);
        }
        if(!std::isfinite(gx))
        {
            gx = 0.0f;
        }
        if(!std::isfinite(gy))
        {
            gy = 0.0f;
        }
    }

    //bed level relative to the sloping water surface, the level below follows from the volume
    zbuf.clear();
    double z_sum = 0.0;
    float z_max = -1e30f;
    for(int rp = r0; rp < r1; rp++)
    {
        for(int cp = c0; cp < c1; cp++)
        {
            float z = DEM->data[rp][cp];
            if(!pcr::isMV(z))
            {
                float zr = z - gx * (((float)(cp)) + 0.5f - xc) - gy * (((float)(rp)) + 0.5f - yc);
                zbuf.push_back(zr);
                z_sum += zr;
                z_max = std::max(z_max,zr);
            }
        }
    }
    int n = (int)(zbuf.size());
    if(n == 0)
    {
        return;
    }
    if(!(h > 0.0f) || pcr::isMV(h))
    {
        for(int rp = r0; rp < r1; rp++)
        {
            for(int cp = c0; cp < c1; cp++)
            {
                if(!pcr::isMV(DEM->data[rp][cp]))
                {
                    mOUT->data[rp][cp] = 0.0f;
                }
            }
        }
        return;
    }

    //flat level with the same volume, all pixels wet (no sorting needed), otherwise only the lowest ones
    double vol = ((double)(h)) * ((double)(n_in));
    float w_rec = std::min(1.0f,std::max(0.0f,(h - 0.05f)/0.25f));
    double eta = (vol + z_sum)/((double)(n));
    if(eta < z_max)
    {
        eta = GetLevelForVolume(zbuf.data(),n,(float)(vol));
    }
    for(int rp = r0; rp < r1; rp++)
    {
        for(int cp = c0; cp < c1; cp++)
        {
            float z = DEM->data[rp][cp];
            if(!pcr::isMV(z))
            {
                float zr = z - gx * (((float)(cp)) + 0.5f - xc) - gy * (((float)(rp)) + 0.5f - yc);
                float h_px = (float)(std::max(0.0,eta - ((double)(zr))));
                mOUT->data[rp][cp] = w_rec * h_px + (1.0f - w_rec) * h;
            }
        }
    }
}

inline void ReconstructCoarseLeafDepth(std::vector<std::vector<GeoMapf *>> &flowstates, GeoMapf * mOUT)
{
    for(int r = 0; r < mOUT->Rows(); r++)
    {
        for(int c = 0; c < mOUT->Cols(); c++)
        {
            mOUT->data[r][c] = -1.0f;
        }
    }
    #pragma omp parallel for schedule(monotonic:dynamic,1)
    for(int r = 0; r < flowstates[0][0]->Rows(); r++)
    {
        std::vector<float> zbuf;
        zbuf.reserve(729);
        for(int c = 0; c < flowstates[0][0]->Cols(); c++)
        {
            ReconstructCoarseLeafDepthRec(flowstates,mOUT,r,c,0,zbuf);
        }
    }
}

inline float GetMaxWaterHeightNB(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l)
{
  if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
  {
    return 0.0;
  }
 if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
    {
        float maxh = 0.0;
        for(int r2 = 0; r2 < 3; r2++)
        {
            for (int c2 = 0; c2 < 3; c2++)
            {
                maxh = std::max(maxh,GetMaxWaterHeightNB(flowstates,r * 3 + r2,c*3 + c2,l+1));
            }
        }
        return maxh;
    }else{

        bool do_super = false;
        int r2_ll = r/3;
        int c2_ll = c/3;
        if(l > 0 )
        {
            do_super = flowstates[l-1][2]->data[r2_ll][c2_ll] < 0.5;
        }

        //should we check the supergrid cell?
        if(do_super)
        {
          return GetMaxWaterHeightNB(flowstates,r2_ll,c2_ll,l-1);

        }else{

          if(r > -1 && c> 0 && r < flowstates[l][4]->Rows() && c < flowstates[l][4]->Cols())
          {
            return flowstates[l][4]->data[r][c];

          }else{
            return 0.0;
          }

        }
    }
    //backup, never reached
    return 0.0;

}

inline int GetMaxSubGridLevel(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l)
{
    if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
    {
      return l;
    }
    if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
    {
        int maxl = l;
        for(int r2 = 0; r2 < 3; r2++)
        {
            for (int c2 = 0; c2 < 3; c2++)
            {
                maxl = std::max(maxl,GetMaxSubGridLevel(flowstates,r * 3 + r2,c*3 + c2,l+1));
            }
        }
        return maxl;
    }else{
      return l;
    }
}

//smooth deep water may stay coarse (see IsSmoothDeepWater): limits for the water surface and velocity
//curvature of the water surface (second difference between neighbors, m) below which a coarse cell represents it well
static const float FF_SMOOTH_CURV = 0.02f;
//water depth relative to the terrain relief inside the cell (max minus mean bed level of the subcells)
static const float FF_SMOOTH_RELIEF = 3.0f;
//minimum depth (m) for smooth deep water
static const float FF_SMOOTH_HMIN = 0.5f;
//maximum froude number, faster flow keeps the refinement on depth
static const float FF_SMOOTH_FROUDE = 0.7f;

/*
 * @brief
 * Mean state of a cell at level l: its own values when it is a leaf, the mean over its 3x3 subcells when it is refined
 * one level (water height averaged, velocity weighted by water height, as when the subgrid is removed).
 * Returns false when the cell is outside the grid, missing, coarser (its parent is a leaf), refined more than one level,
 * or part of a cached supercell. eta is the water surface, the bed level of level l plus the mean water height.
 */
inline bool GetCellMeanState(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, float &h, float &eta, float &vx, float &vy)
{
    if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
    {
        return false;
    }
    if(pcr::isMV(flowstates[l][0]->data[r][c]) || pcr::isMV(flowstates[l][2]->data[r][c]))
    {
        return false;
    }
    //the parent must be refined, otherwise this cell does not exist as a leaf or a refined cell
    if(l > 0)
    {
        if(!(flowstates[l-1][2]->data[r/3][c/3] > 0.5f))
        {
            return false;
        }
    }
    if(flowstates[0][17] != nullptr)
    {
        int sc = 1;
        for(int i = 0; i < l; i++)
        {
            sc *= 3;
        }
        if(flowstates[0][17]->data[r/sc][c/sc] > 0.5f)
        {
            return false;
        }
    }

    if(!(flowstates[l][2]->data[r][c] > 0.5f) || l >= ((int)flowstates.size())-1)
    {
        h = flowstates[l][4]->data[r][c];
        vx = flowstates[l][5]->data[r][c];
        vy = flowstates[l][6]->data[r][c];
        eta = flowstates[l][0]->data[r][c] + h;
        return true;
    }

    float h_sum = 0.0;
    float qx = 0.0;
    float qy = 0.0;
    int n = 0;
    for(int r2 = 0; r2 < 3; r2++)
    {
        for (int c2 = 0; c2 < 3; c2++)
        {
            int r3 = r*3 + r2;
            int c3 = c*3 + c2;
            if(r3 > flowstates[l+1][0]->Rows()-1 || c3 > flowstates[l+1][0]->Cols()-1)
            {
                return false;
            }
            if(pcr::isMV(flowstates[l+1][0]->data[r3][c3]) || flowstates[l+1][2]->data[r3][c3] > 0.5f)
            {
                return false;
            }
            float hs = flowstates[l+1][4]->data[r3][c3];
            h_sum += hs;
            qx += hs * flowstates[l+1][5]->data[r3][c3];
            qy += hs * flowstates[l+1][6]->data[r3][c3];
            n++;
        }
    }
    h = h_sum/((float)(n));
    vx = qx/std::max(1e-12f,h_sum);
    vy = qy/std::max(1e-12f,h_sum);
    eta = flowstates[l][0]->data[r][c] + h;
    return true;
}

/*
 * @brief
 * Is the water in this cell (level l, its mean state given) deep and smooth enough to be computed at level l,
 * instead of being refined because of its depth?
 * Refining on depth alone puts every deep river at the finest level, where the gravity wave speed sqrt(g h) gives the
 * smallest timesteps of the model, while a deep river with a smooth surface is represented just as well by coarser
 * cells, with a 3 or 9 times larger timestep and 9 or 81 times fewer cells.
 * Conditions, for this cell and its four neighbors at the same level:
 * - water deeper than FF_SMOOTH_HMIN and FF_SMOOTH_RELIEF times the relief of the bed inside the cell, so all subcells
 *   are wet and the water depth varies little between them (no wet-dry fronts)
 * - surface curvature (second difference across the cell, both directions) below fac * FF_SMOOTH_CURV
 * - neighbor velocity within fac * (20% + 0.05 m/s) of this cell, and a froude number below FF_SMOOTH_FROUDE
 * fac is 1 for the decision not to refine, 0.5 for removing a subgrid, so cells do not switch back and forth
 */
inline bool IsSmoothDeepWater(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l, float h, float eta, float vx, float vy, float fac)
{
    if(pcr::isMV(flowstates[l][1]->data[r][c]))
    {
        return false;
    }
    float relief = std::max(0.0f,flowstates[l][1]->data[r][c] - flowstates[l][0]->data[r][c]);
    if(!(h > FF_SMOOTH_HMIN) || h < FF_SMOOTH_RELIEF * relief)
    {
        return false;
    }
    float v = std::sqrt(vx*vx + vy*vy);
    if(v > FF_SMOOTH_FROUDE * std::sqrt(9.81f * h))
    {
        return false;
    }

    float eta_nb[4];
    int dr[4] = {0,0,1,-1};
    int dc[4] = {1,-1,0,0};
    for(int i = 0; i < 4; i++)
    {
        float h2, eta2, vx2, vy2;
        int r2 = r + dr[i];
        int c2 = c + dc[i];
        if(!GetCellMeanState(flowstates,r2,c2,l,h2,eta2,vx2,vy2))
        {
            return false;
        }
        float relief2 = pcr::isMV(flowstates[l][1]->data[r2][c2])? 1e6f : std::max(0.0f,flowstates[l][1]->data[r2][c2] - flowstates[l][0]->data[r2][c2]);
        if(!(h2 > FF_SMOOTH_HMIN) || h2 < FF_SMOOTH_RELIEF * relief2)
        {
            return false;
        }
        float dvx = vx2 - vx;
        float dvy = vy2 - vy;
        if(std::sqrt(dvx*dvx + dvy*dvy) > fac * (0.2f * v + 0.05f))
        {
            return false;
        }
        eta_nb[i] = eta2;
    }
    float curv_x = std::fabs(eta_nb[0] + eta_nb[1] - 2.0f * eta);
    float curv_y = std::fabs(eta_nb[2] + eta_nb[3] - 2.0f * eta);
    if(curv_x > fac * FF_SMOOTH_CURV || curv_y > fac * FF_SMOOTH_CURV)
    {
        return false;
    }
    return true;
}

/*
 * @brief
 * For a refined cell with only leaf subcells: is the water inside smooth enough to remove the subgrid (see
 * IsSmoothDeepWater, with the stricter tolerance)? The subcell surface minus its mean slope must also be within half the
 * curvature limit, and the subcell velocities within half the velocity tolerance of their mean.
 */
inline bool IsSmoothDeepSubGrid(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l)
{
    float h, eta, vx, vy;
    if(!GetCellMeanState(flowstates,r,c,l,h,eta,vx,vy))
    {
        return false;
    }
    float v = std::sqrt(vx*vx + vy*vy);
    float eta_s[3][3];
    for(int r2 = 0; r2 < 3; r2++)
    {
        for (int c2 = 0; c2 < 3; c2++)
        {
            int r3 = r*3 + r2;
            int c3 = c*3 + c2;
            float hs = flowstates[l+1][4]->data[r3][c3];
            if(!(hs > 0.0f))
            {
                return false;
            }
            eta_s[r2][c2] = flowstates[l+1][0]->data[r3][c3] + hs;
            float dvx = flowstates[l+1][5]->data[r3][c3] - vx;
            float dvy = flowstates[l+1][6]->data[r3][c3] - vy;
            if(std::sqrt(dvx*dvx + dvy*dvy) > 0.5f * (0.2f * v + 0.05f))
            {
                return false;
            }
        }
    }
    //mean slope of the subcell surface, the residual is what a coarse cell can not represent
    float gx = 0.0;
    float gy = 0.0;
    float em = 0.0;
    for(int i = 0; i < 3; i++)
    {
        gx += (eta_s[i][2] - eta_s[i][0])/6.0f;
        gy += (eta_s[2][i] - eta_s[0][i])/6.0f;
        for(int j = 0; j < 3; j++)
        {
            em += eta_s[i][j]/9.0f;
        }
    }
    for(int i = 0; i < 3; i++)
    {
        for(int j = 0; j < 3; j++)
        {
            float res = eta_s[i][j] - (em + gx * ((float)(j-1)) + gy * ((float)(i-1)));
            if(std::fabs(res) > 0.5f * FF_SMOOTH_CURV)
            {
                return false;
            }
        }
    }
    return IsSmoothDeepWater(flowstates,r,c,l,h,eta,vx,vy,0.5f);
}

//n_refined (optional) counts the cells that were refined
//with balance_only, cells are only refined to keep at most one level difference with their neighbors
inline void CheckSubGridDo(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates,float courant, int r, int c, int l, float scale_req =1.0, int * n_refined = nullptr, bool balance_only = false, bool smooth_coarse = false)
{

    //only if this is not a cache-active gridcell



  if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
  {
    return;
  }
  if(l >= flowstates.size()-1)
  {
    return;
  }
   if(pcr::isMV(flowstates[l][2]->data[r][c]))
   {
    return;
   }

   if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
   {
      for(int r2 = 0; r2 < 3; r2++)
      {
          for (int c2 = 0; c2 < 3; c2++)
          {
              CheckSubGridDo(_dt,dx / 3.0,flowstates,courant,r * 3 + r2,c*3 + c2,l+1, scale_req, n_refined, balance_only, smooth_coarse);
          }
      }
   }else if(l+1 < flowstates.size())
   {

        int max_c1 = GetMaxSubGridLevel(flowstates,r,c+1,l);
        max_c1 = std::max(max_c1,GetMaxSubGridLevel(flowstates,r,c-1,l));
        max_c1 = std::max(max_c1,GetMaxSubGridLevel(flowstates,r+1,c,l));
        max_c1 = std::max(max_c1,GetMaxSubGridLevel(flowstates,r-1,c,l));
      //ratio of flow height vs pixel size
      //at least max level of neighbors - 1
       //FF::cout << "sga  " << l << " " << flowstates[l][4]->data[r][c] << " " << 27.0/dx << " " << dx << std::endl;
      //check max neighbor flow height

      float h_c1 = GetMaxWaterHeightNB(flowstates,r,c+1,l);
      h_c1 = std::max(h_c1,GetMaxWaterHeightNB(flowstates,r,c-1,l));
      h_c1 = std::max(h_c1,GetMaxWaterHeightNB(flowstates,r+1,c,l));
      h_c1 = std::max(h_c1,GetMaxWaterHeightNB(flowstates,r-1,c,l));


      //FF::cout << "DO NOT activate sub-grid, wh "<< std::max(h_c1,flowstates[l][4]->data[r][c]) << " crit "  << (flowstates[l][11]->data[r][c] * scale_req/std::sqrt(dx)) << " " << scale_req/std::sqrt(dx) << " " << scale_req << " " << flowstates[l][11]->data[r][c] << "  lreq "<< (max_c1 > l +1) <<std::endl;


      bool do_refine_wh = std::max(h_c1,flowstates[l][4]->data[r][c]) > (std::min(std::min(1.0f,(0.05f * scale_req + 0.35f) * 10.0f / dx),flowstates[l][11]->data[r][c] * scale_req/std::sqrt(dx)));
      //deep water with a smooth surface and velocity is computed well at this level (see IsSmoothDeepWater)
      if(do_refine_wh && smooth_coarse)
      {
          float hs, etas, vxs, vys;
          if(GetCellMeanState(flowstates,r,c,l,hs,etas,vxs,vys))
          {
              if(IsSmoothDeepWater(flowstates,r,c,l,hs,etas,vxs,vys,1.0f))
              {
                  do_refine_wh = false;
              }
          }
      }
      if(balance_only)
      {
          do_refine_wh = false;
      }
      if(do_refine_wh || max_c1 > l +1) //(3.0/std::sqrt(dx))
      {
          if(n_refined != nullptr)
          {
              (*n_refined) ++;
          }

        //FF::cout << "activate sub-grid, wh "<< std::max(h_c1,flowstates[l][4]->data[r][c]) << " crit "  << (flowstates[l][11]->data[r][c] * scale_req/std::sqrt(dx)) << " " << scale_req/std::sqrt(dx) << " " << scale_req << " " << flowstates[l][11]->data[r][c] << "  lreq "<< (max_c1 > l +1) <<std::endl;
        //activate sub-grid


        float h = flowstates[l][4]->data[r][c];
        float vx = flowstates[l][5]->data[r][c];
        float vy = flowstates[l][6]->data[r][c];
        flowstates[l][4]->data[r][c] = 0;
        flowstates[l][5]->data[r][c] = 0;
        flowstates[l][6]->data[r][c] = 0;
        flowstates[l][7]->data[r][c] = 0;
        flowstates[l][8]->data[r][c] = 0;
        flowstates[l][9]->data[r][c] = 0;

        flowstates[l][2]->data[r][c] = 1.0;

        //spread the volume of the coarse cell over the subcells as one flat water level
        //(copying h to every subcell made the water surface follow the terrain inside the cell,
        //which was released as a pressure and velocity shock right after refinement)
        //the volume counts all subcells inside the grid, as in the averaging when the subgrid is removed again
        float z_sub[9];
        int n_sub = 0;
        int n_in = 0;
        for(int r2 = 0; r2 < 3; r2++)
        {
            for (int c2 = 0; c2 < 3; c2++)
            {
               int r3 = r*3 + r2;
               int c3 = c*3 + c2;
               if(r3 > -1 && c3 > -1 && r3 < flowstates[l+1][4]->Rows() && c3 < flowstates[l+1][4]->Cols())
               {
                   n_in ++;
                   if(!pcr::isMV(flowstates[l+1][0]->data[r3][c3]))
                   {
                       z_sub[n_sub] = flowstates[l+1][0]->data[r3][c3];
                       n_sub ++;
                   }
               }
            }
        }
        float eta_sub = GetLevelForVolume(z_sub,n_sub,h * ((float)(n_in)));

        for(int r2 = 0; r2 < 3; r2++)
        {
            for (int c2 = 0; c2 < 3; c2++)
            {
               int r3 = r*3 + r2;
               int c3 = c*3 + c2;

               if(r3 > -1 && c3 > -1 && r3 < flowstates[l+1][4]->Rows() && c3 < flowstates[l+1][4]->Cols())
               {
                float h_sub = 0.0;
                if(!pcr::isMV(flowstates[l+1][0]->data[r3][c3]))
                {
                    h_sub = std::max(0.0f,eta_sub - flowstates[l+1][0]->data[r3][c3]);
                }
                //same velocity in all wet subcells, so the momentum of the coarse cell is kept
                float vx_sub = h_sub > 0.0f? vx : 0.0f;
                float vy_sub = h_sub > 0.0f? vy : 0.0f;
                flowstates[l+1][4]->data[r3][c3] = h_sub;
                flowstates[l+1][5]->data[r3][c3] = vx_sub;
                flowstates[l+1][6]->data[r3][c3] = vy_sub;
                flowstates[l+1][7]->data[r3][c3] = h_sub;
                flowstates[l+1][8]->data[r3][c3] = vx_sub;
                flowstates[l+1][9]->data[r3][c3] = vy_sub;
               }
            }
        }

      }
   }

}
static inline void FlowSubgriddify(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates,float courant = 0.1, float scale_req =1.0, bool smooth_coarse = false)
{
    //detect when we want to do subgridding
    //strong gradient in flow surface?
    //strong discharge?


    GeoMapf * DEM = flowstates[0][0];
    for(int r = 0; r < DEM->nrRows(); r++)
    {
        for (int c = 0; c < DEM->nrCols(); c++)
        {
            if(flowstates[0][17] != nullptr)
            {
                if(flowstates[0][17]->data[r][c] > 0.5)
                {
                    continue;
                }
            }

            if(!pcr::isMV(DEM->data[r][c]))
            {
                //for all pixels in this supergrid pixel
                CheckSubGridDo(_dt,dx,flowstates,courant,r,c,0, scale_req, nullptr, false, smooth_coarse);
            }
        }
    }

    //a refinement can leave a jump of more than one level with a coarser neighbor that was already visited in this sweep,
    //so repeat sweeps that only restore the one-level balance until nothing changes
    for(int pass = 0; pass < (int)(flowstates.size()); pass++)
    {
        int n_refined = 0;
        for(int r = 0; r < DEM->nrRows(); r++)
        {
            for (int c = 0; c < DEM->nrCols(); c++)
            {
                if(flowstates[0][17] != nullptr)
                {
                    if(flowstates[0][17]->data[r][c] > 0.5)
                    {
                        continue;
                    }
                }
                if(!pcr::isMV(DEM->data[r][c]))
                {
                    CheckSubGridDo(_dt,dx,flowstates,courant,r,c,0, scale_req,&n_refined,true);
                }
            }
        }
        if(n_refined == 0)
        {
            break;
        }
    }

    //detect when we dont want subgridding any longer
}

inline bool HasSubGrid(std::vector<std::vector<GeoMapf *>> &flowstates, int r, int c, int l)
{
 if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
  {
    return false;
  }

  if(flowstates[l][2]->data[r][c] > 0.5)
   {
    return true;
   }else{
    return false;
   }
}

inline void CheckSubGridRemove(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates,float courant, int r, int c, int l,float scale_req, bool smooth_coarse = false)
{

  if(r < 0 || c < 0 || r > flowstates[l][0]->Rows()-1 || c > flowstates[l][0]->Cols()-1)
  {
    return;
  }
  if(l > flowstates.size()-1)
  {
    return;
  }
   if(pcr::isMV(flowstates[l][2]->data[r][c]))
   {
    return;
   }
   if(flowstates[l][2]->data[r][c] < 0.5)
   {
    return;
   }

   if(flowstates[l][2]->data[r][c] > 0.5f && l < flowstates.size()-1)
   {
      bool has_any_subgrid = false;
      for(int r2 = 0; r2 < 3; r2++)
      {
          for (int c2 = 0; c2 < 3; c2++)
          {

              CheckSubGridRemove(_dt,dx / 3.0,flowstates,courant,r * 3 + r2,c*3 + c2,l+1,scale_req,smooth_coarse);
              has_any_subgrid = has_any_subgrid || HasSubGrid(flowstates,r * 3 + r2,c*3 + c2,l+1);
          }
      }

      if(!has_any_subgrid)
      {
        //try to see if we need to remove this subgrid?

        int max_c1 = GetMaxSubGridLevel(flowstates,r,c+1,l);
        max_c1 = std::max(max_c1,GetMaxSubGridLevel(flowstates,r,c-1,l));
        max_c1 = std::max(max_c1,GetMaxSubGridLevel(flowstates,r+1,c,l));
        max_c1 = std::max(max_c1,GetMaxSubGridLevel(flowstates,r-1,c,l));

        float h_c1 = GetMaxWaterHeightNB(flowstates,r,c+1,l);
        h_c1 = std::max(h_c1,GetMaxWaterHeightNB(flowstates,r,c-1,l));
        h_c1 = std::max(h_c1,GetMaxWaterHeightNB(flowstates,r+1,c,l));
        h_c1 = std::max(h_c1,GetMaxWaterHeightNB(flowstates,r-1,c,l));


        bool do_remove = !(std::max(h_c1,flowstates[l][4]->data[r][c]) > FF_COARSEN_FACTOR * (std::min(std::min(1.0f,(0.05f * scale_req + 0.35f) * 10.0f / dx),flowstates[l][11]->data[r][c] * scale_req/std::sqrt(dx))) || max_c1 > l +1); //(3.0/std::sqrt(dx))

        //deep water with a smooth surface and velocity goes back to this level as well (see IsSmoothDeepWater)
        if(!do_remove && smooth_coarse && !(max_c1 > l +1))
        {
            do_remove = IsSmoothDeepSubGrid(flowstates,r,c,l);
        }

        if(do_remove)
        {

            //remove it
            flowstates[l][2]->data[r][c] = 0;

            //get average flow properties
            float h_av = 0.0; //flowstates[l][4]->data[r][c];
            float vx_av = 0.0; //flowstates[l][5]->data[r][c];
            float vy_av = 0.0; //flowstates[l][6]->data[r][c];

            float h_n = 0;

            for(int r2 = 0; r2 < 3; r2++)
            {
                for (int c2 = 0; c2 < 3; c2++)
                {
                  int r3 =  r * 3 + r2;
                  int c3 = c*3 + c2;

                  if(r3 > -1 && c3 > -1 && r3 < flowstates[l+1][4]->Rows() && c3 < flowstates[l+1][4]->Cols())
                  {

                    //velocities are weighted by water height, so momentum is kept and dry subcells do not dilute it
                    h_n += 1.0;
                    h_av +=flowstates[l+1][4]->data[r3][c3];
                    vx_av +=flowstates[l+1][4]->data[r3][c3] * flowstates[l+1][5]->data[r3][c3];
                    vy_av +=flowstates[l+1][4]->data[r3][c3] * flowstates[l+1][6]->data[r3][c3];

                    flowstates[l+1][4]->data[r3][c3] = 0.0;
                    flowstates[l+1][5]->data[r3][c3] = 0.0;
                    flowstates[l+1][6]->data[r3][c3] = 0.0;
                    flowstates[l+1][7]->data[r3][c3] = 0.0;
                    flowstates[l+1][8]->data[r3][c3] = 0.0;
                    flowstates[l+1][9]->data[r3][c3] = 0.0;

                  }
                }
            }


            vx_av = vx_av/std::max(1e-12f,h_av);
            vy_av = vy_av/std::max(1e-12f,h_av);
            h_av = h_av/std::max(1.0f,h_n);

            flowstates[l][4]->data[r][c] = h_av;
            flowstates[l][5]->data[r][c] = vx_av;
            flowstates[l][6]->data[r][c] = vy_av;
            flowstates[l][7]->data[r][c] = h_av;
            flowstates[l][8]->data[r][c] = vx_av;
            flowstates[l][9]->data[r][c] = vy_av;
        }
      }
   }

}

static inline void FlowUnSubgriddify(double _dt,float dx, std::vector<std::vector<GeoMapf *>> &flowstates,float courant = 0.1, float scale_req = 1.0, bool smooth_coarse = false)
{
    //detect when we want to do subgridding
    //strong gradient in flow surface?
    //strong discharge?


    GeoMapf * DEM = flowstates[0][0];
    for(int r = 0; r < DEM->nrRows(); r++)
    {
        for (int c = 0; c < DEM->nrCols(); c++)
        {
            if(flowstates[0][17] != nullptr)
            {
                if(flowstates[0][17]->data[r][c] > 0.5)
                {
                    continue;
                }
            }
            if(!pcr::isMV(DEM->data[r][c]))
            {
                //for all pixels in this supergrid pixel
                CheckSubGridRemove(_dt,dx,flowstates,courant,r,c,0,scale_req,smooth_coarse);
            }
        }
    }



}

#endif
