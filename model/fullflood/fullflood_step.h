#ifndef FULLFLOOD_STEP_H
#define FULLFLOOD_STEP_H

#include <cstdio>
#include <string>

//statistics over the active cells (leaves) of the cascading grid, for the step log
struct FFLeafStats
{
    double n[4] = {0.0,0.0,0.0,0.0};    //active cells per level (R27, R9, R3, R1)
    double area[4] = {0.0,0.0,0.0,0.0}; //area per level (m2)
    double n_cached = 0.0;              //cells frozen inside cached supercells
    double area_cached = 0.0;           //area of cached supercells (m2)
    double n_cache_super = 0.0;         //number of cached supercells
    double storage = 0.0;               //2D water volume (m3)
    double outflow = 0.0;               //open boundary outflow volume during the step (m3)
};

/*
 * @brief
 * Walk the cascading grid below (l,r,c) and collect the leaf statistics.
 * Cached supercells hold their water in the supercell itself, their (frozen) subcells only count for resolution.
 * The cost is one visit per active cell, similar to the output loop.
 */
inline void FullFloodLeafStats(std::vector<std::vector<GeoMapf *>> &flowstates, int l, int r, int c, double dx_l, bool in_cache, float h_cache, FFLeafStats &st)
{
    if(r < 0 || c < 0 || r >= flowstates[l][0]->nrRows() || c >= flowstates[l][0]->nrCols())
    {
        return;
    }
    //boundary outflow can be written by any cell that computed fluxes in this step (also edge cells of cached supercells)
    if(flowstates[l].size() > 51 && flowstates[l][51] != nullptr)
    {
        st.outflow += flowstates[l][51]->data[r][c];
    }
    if(pcr::isMV(flowstates[l][0]->data[r][c]))
    {
        return;
    }
    if(l == 0 && flowstates[0][17] != nullptr)
    {
        if(flowstates[0][17]->data[r][c] > 0.5f)
        {
            in_cache = true;
            h_cache = flowstates[0][4]->data[r][c];
            st.n_cache_super += 1.0;
        }
    }
    if(flowstates[l][2]->data[r][c] > 0.5f && l < (int)(flowstates.size())-1)
    {
        for(int r2 = 0; r2 < 3; r2++)
        {
            for(int c2 = 0; c2 < 3; c2++)
            {
                FullFloodLeafStats(flowstates,l+1,r*3+r2,c*3+c2,dx_l/3.0,in_cache,h_cache,st);
            }
        }
        return;
    }
    double a = dx_l * dx_l;
    int li = std::min(3,l);
    st.n[li] += 1.0;
    st.area[li] += a;
    //(the subcells of cached supercells hold their rebuilt state, see MaterializeSuperCellCache)
    if(in_cache)
    {
        st.n_cached += 1.0;
        st.area_cached += a;
    }
    st.storage += flowstates[l][4]->data[r][c] * a;
}

//collect the leaf statistics over the whole domain
inline FFLeafStats FullFloodDomainStats(std::vector<std::vector<GeoMapf *>> &flowstates, double dx_r27)
{
    FFLeafStats st;
    for(int r = 0; r < flowstates[0][0]->nrRows(); r++)
    {
        for(int c = 0; c < flowstates[0][0]->nrCols(); c++)
        {
            FullFloodLeafStats(flowstates,0,r,c,dx_r27,false,0.0f,st);
        }
    }
    return st;
}

//the water balance of the last step as a row of the series "Water balance" (common/ffrun.h): what the program reports
//every step and the live simulation shows
inline FFSeriesRow FFWaterBalanceRow(const FF_FULLFLOODT::WaterBalance & wb)
{
    FFSeriesRow r = {{"Time (h)",wb.time_h},{"Inflow (m3/s)",wb.q_in},{"Outflow (m3/s)",wb.q_out},
                     {"Rain and inflow (m3)",wb.inflow_m3},{"Outflow (m3)",wb.outflow_m3},{"On land (m3)",wb.storage_m3},
                     {"In channels (m3)",wb.channel_m3},{"In reservoirs (m3)",wb.reservoir_m3},{"Drained (m3)",wb.drained_m3},
                     {"Balance error (%)",wb.error_pct}};
    if(wb.wet_km2 >= 0.0)
    {
        r.push_back({"Flooded area (km2)",wb.wet_km2});
        r.push_back({"Deepest water (m)",wb.max_depth_m});
    }
    return r;
}

extern "C"
{

inline void EMSCRIPTEN_KEEPALIVE do_algo_fullflood_step_onstate(FF_FULLFLOODT &FULLFLOOD,float _dt, float courant, float dt_min, float courant_forced, int steps_per_history, float scale_req, bool use_openmp =true, bool do_flow = true)
{
    //FF::cout << "step fullflood"  <<std::endl; (see the step log at the end of this function)

    float dx = FULLFLOOD.DEM->cellSizeX();
    if(dt_min < 0.0)
    {
        dt_min = 1.0 * dx/10.0;
    }

  std::vector<std::vector<GeoMapf*>> flowstates =
  {
      //[0]->DEM
      //[1]->DEMM
      //[2]->SGA
      //[3]->MAN
      //[4]->H
      //[5]->U
      //[6]->V
      //[7]->HN
      //[8]->UN
      //[9]->VN
      //[10]->RAIN
      //[11]->Crit

      //[12]->T
      //[13]->DT

      //[12]->SGHOx1 //super grid original height
      //[13]->SGUXOx1 //super grid original x-vel
      //[14]->SGUYOx1 //super grid original y-vel

      //[12]->SGHOx2 //super grid original height
      //[13]->SGUXOx2 //super grid original x-vel
      //[14]->SGUYOx2 //super grid original y-vel

      //[12]->SGHOy1 //super grid original height
      //[13]->SGUXOy1 //super grid original x-vel
      //[14]->SGUYOy1 //super grid original y-vel

      //[12]->SGHOy2 //super grid original height
      //[13]->SGUXOy2 //super grid original x-vel
      //[14]->SGUYOy2 //super grid original y-vel

      //[15]->SGFHLx1 //super grid height flux limiting factor
      //[16]->R27SGFUXLx1 //super grid x-vel flux limiting factor
      //[17]->R27SGFUYLx1 //super grid y-vel flux limiting factor
      //[18]->R27SGFAYx1 //super-grid active
      //[19]->R27SGFAXx1 //super-grid active
      //[20]->R27SGFMXx1 //super-grid active
      //[21]->R27SGFMYx1 //super-grid active

      //[22]->SGFHLx2 //super grid height flux limiting factor
      //[23]->R27SGFUXLx2 //super grid x-vel flux limiting factor
      //[24]->R27SGFUYLx2 //super grid y-vel flux limiting factor
      //[25]->R27SGFAYx2 //super-grid active
      //[26]->R27SGFAXx2 //super-grid active
      //[27]->R27SGFMXx2 //super-grid active
      //[28]->R27SGFMYx2 //super-grid active

      //[29]->SGFHLy1 //super grid height flux limiting factor
      //[30]->R27SGFUXLy1 //super grid x-vel flux limiting factor
      //[31]->R27SGFUYLy1 //super grid y-vel flux limiting factor
      //[32]->R27SGFAYy1 //super-grid active
      //[33]->R27SGFAXy1 //super-grid active
      //[34]->R27SGFMXy1 //super-grid active
      //[35]->R27SGFMYy1 //super-grid active

      //[36]->SGFHLy2 //super grid height flux limiting factor
      //[37]->R27SGFUXLy2 //super grid x-vel flux limiting factor
      //[38]->R27SGFUYLy2 //super grid y-vel flux limiting factor
      //[39]->R27SGFAYy2 //super-grid active
      //[40]->R27SGFAXy2 //super-grid active
      //[41]->R27SGFMXy2 //super-grid active
      //[42]->R27SGFMYy2 //super-grid active



    {

     FULLFLOOD.R27DEM,
     FULLFLOOD.R27DEMM,
     FULLFLOOD.R27SGA,
     FULLFLOOD.R27MAN,
     FULLFLOOD.R27FlowH,
     FULLFLOOD.R27FlowUX,
     FULLFLOOD.R27FlowUY,
     FULLFLOOD.R27FlowHN,
     FULLFLOOD.R27FlowUXN,
     FULLFLOOD.R27FlowUYN,
     FULLFLOOD.R27RAIN,
     FULLFLOOD.R27CRIT,

     FULLFLOOD.R27FlowT, //12
     FULLFLOOD.R27FlowDT,

     FULLFLOOD.R27DHDT, //14
     FULLFLOOD.R27DUXDT,
     FULLFLOOD.R27DUYDT,


     FULLFLOOD.R27SGCA, //17
     FULLFLOOD.R27SGHO,
     FULLFLOOD.R27SGUXO,
     FULLFLOOD.R27SGUYO,

    FULLFLOOD.R27HLLX1X, //21
    FULLFLOOD.R27HLLX1Y,
    FULLFLOOD.R27HLLX1Z,
    FULLFLOOD.R27HLLX2X,
    FULLFLOOD.R27HLLX2Y,
    FULLFLOOD.R27HLLX2Z,
    FULLFLOOD.R27HLLY1X,
    FULLFLOOD.R27HLLY1Y,
    FULLFLOOD.R27HLLY1Z,
    FULLFLOOD.R27HLLY2X,
    FULLFLOOD.R27HLLY2Y,
    FULLFLOOD.R27HLLY2Z,

    FULLFLOOD.R27FlowTN,      //33
    FULLFLOOD.R27FlowDTL,

    FULLFLOOD.R27DHDTN, //35
    FULLFLOOD.R27DUXDTN,
    FULLFLOOD.R27DUYDTN,

    FULLFLOOD.R27SAVX1X, //38
    FULLFLOOD.R27SAVX1Y,
    FULLFLOOD.R27SAVX2X,
    FULLFLOOD.R27SAVX2Y,
    FULLFLOOD.R27SAVY1X,
    FULLFLOOD.R27SAVY1Y,
    FULLFLOOD.R27SAVY2X,
    FULLFLOOD.R27SAVY2Y,
    FULLFLOOD.R27FlowDTLN, //46
    FULLFLOOD.R27FlowDTC,
    FULLFLOOD.FlowTSUPERMINNEXT, // 48
    FULLFLOOD.R27SGWF, // 49 super grid cache largest allowed velocity shift
    FULLFLOOD.R27SRC, // 50 discharge boundary conditions (mm/h equivalent)
    FULLFLOOD.R27BOUT, // 51 open boundary outflow volume during this step (m3)
    FULLFLOOD.R27BOUTL, // 52 open boundary outflow volume of the last timestep of each cell (m3)
    FULLFLOOD.R27SGDL, // 53 super grid cache level shift (see GetCacheBlockState)
    FULLFLOOD.R27SGDLN, // 54 new value
    FULLFLOOD.R27SGFA, // 55 super grid cache wet area fraction
    FULLFLOOD.R27SGFAN, // 56 new value
    FULLFLOOD.R27SGRM, // 57 super grid cache largest allowed rate of level change
    FULLFLOOD.R27SGTX, // 58 super grid cache tilt of the level shift (x)
    FULLFLOOD.R27SGTY, // 59 super grid cache tilt of the level shift (y)
    FULLFLOOD.R27SGSS // 60 super grid cache successive checks with a step over the edge

      },

    {FULLFLOOD.R9DEM,FULLFLOOD.R9DEMM,FULLFLOOD.R9SGA,FULLFLOOD.R9MAN,
     FULLFLOOD.R9FlowH,FULLFLOOD.R9FlowUX,FULLFLOOD.R9FlowUY,
     FULLFLOOD.R9FlowHN,FULLFLOOD.R9FlowUXN,FULLFLOOD.R9FlowUYN,
     FULLFLOOD.R9RAIN,FULLFLOOD.R9CRIT,
     FULLFLOOD.R9FlowT, FULLFLOOD.R9FlowDT,
     FULLFLOOD.R9DHDT,
     FULLFLOOD.R9DUXDT,
     FULLFLOOD.R9DUYDT,
     nullptr,
     nullptr,
     nullptr,
     nullptr,

     FULLFLOOD.R9HLLX1X, //21
     FULLFLOOD.R9HLLX1Y,
     FULLFLOOD.R9HLLX1Z,
     FULLFLOOD.R9HLLX2X,
     FULLFLOOD.R9HLLX2Y,
     FULLFLOOD.R9HLLX2Z,
     FULLFLOOD.R9HLLY1X,
     FULLFLOOD.R9HLLY1Y,
     FULLFLOOD.R9HLLY1Z,
     FULLFLOOD.R9HLLY2X,
     FULLFLOOD.R9HLLY2Y,
     FULLFLOOD.R9HLLY2Z,

     FULLFLOOD.R9FlowTN,      //33
     FULLFLOOD.R9FlowDTL,

     FULLFLOOD.R9DHDTN, //35
     FULLFLOOD.R9DUXDTN,
     FULLFLOOD.R9DUYDTN,

     FULLFLOOD.R9SAVX1X, //38
     FULLFLOOD.R9SAVX1Y,
     FULLFLOOD.R9SAVX2X,
     FULLFLOOD.R9SAVX2Y,
     FULLFLOOD.R9SAVY1X,
     FULLFLOOD.R9SAVY1Y,
     FULLFLOOD.R9SAVY2X,
     FULLFLOOD.R9SAVY2Y,

     FULLFLOOD.R9FlowDTLN, //46
     FULLFLOOD.R9FlowDTC,
     nullptr, // 48
     nullptr, // 49
     FULLFLOOD.R9SRC, // 50
     FULLFLOOD.R9BOUT, // 51
     FULLFLOOD.R9BOUTL, // 52
     nullptr,nullptr,nullptr,nullptr,nullptr, // 53-57
     nullptr,nullptr,nullptr // 58-60
      },

    {FULLFLOOD.R3DEM,FULLFLOOD.R3DEMM,FULLFLOOD.R3SGA,FULLFLOOD.R3MAN,
     FULLFLOOD.R3FlowH,FULLFLOOD.R3FlowUX,FULLFLOOD.R3FlowUY,
     FULLFLOOD.R3FlowHN,FULLFLOOD.R3FlowUXN,FULLFLOOD.R3FlowUYN,
     FULLFLOOD.R3RAIN,FULLFLOOD.R3CRIT,
     FULLFLOOD.R3FlowT, FULLFLOOD.R3FlowDT,
     FULLFLOOD.R3DHDT,
     FULLFLOOD.R3DUXDT,
     FULLFLOOD.R3DUYDT,
     nullptr,
     nullptr,
     nullptr,
     nullptr,

     FULLFLOOD.R3HLLX1X, //21
     FULLFLOOD.R3HLLX1Y,
     FULLFLOOD.R3HLLX1Z,
     FULLFLOOD.R3HLLX2X,
     FULLFLOOD.R3HLLX2Y,
     FULLFLOOD.R3HLLX2Z,
     FULLFLOOD.R3HLLY1X,
     FULLFLOOD.R3HLLY1Y,
     FULLFLOOD.R3HLLY1Z,
     FULLFLOOD.R3HLLY2X,
     FULLFLOOD.R3HLLY2Y,
     FULLFLOOD.R3HLLY2Z,

     FULLFLOOD.R3FlowTN,      //33
     FULLFLOOD.R3FlowDTL,

     FULLFLOOD.R3DHDTN, //35
     FULLFLOOD.R3DUXDTN,
     FULLFLOOD.R3DUYDTN,

     FULLFLOOD.R3SAVX1X, //38
     FULLFLOOD.R3SAVX1Y,
     FULLFLOOD.R3SAVX2X,
     FULLFLOOD.R3SAVX2Y,
     FULLFLOOD.R3SAVY1X,
     FULLFLOOD.R3SAVY1Y,
     FULLFLOOD.R3SAVY2X,
     FULLFLOOD.R3SAVY2Y,

     FULLFLOOD.R3FlowDTLN, //46
     FULLFLOOD.R3FlowDTC,
     nullptr, // 48
     nullptr, // 49
     FULLFLOOD.R3SRC, // 50
     FULLFLOOD.R3BOUT, // 51
     FULLFLOOD.R3BOUTL, // 52
     nullptr,nullptr,nullptr,nullptr,nullptr, // 53-57
     nullptr,nullptr,nullptr // 58-60
      },

    {FULLFLOOD.DEM,
     FULLFLOOD.DEM,
     FULLFLOOD.SGA,
     FULLFLOOD.MAN,

     FULLFLOOD.FlowH, //4
     FULLFLOOD.FlowUX, //5
     FULLFLOOD.FlowUY, //6

     FULLFLOOD.FlowHN, //7
     FULLFLOOD.FlowUXN, //8
     FULLFLOOD.FlowUYN, //9

     FULLFLOOD.RAIN, //10
     FULLFLOOD.CRIT, //11

     FULLFLOOD.FlowT, //12
     FULLFLOOD.FlowDT, //13

     FULLFLOOD.DHDT, //14
     FULLFLOOD.DUXDT, //15
     FULLFLOOD.DUYDT, //16

     nullptr,
     nullptr,
     nullptr,
     nullptr,

     FULLFLOOD.HLLX1X, //21
     FULLFLOOD.HLLX1Y, //22
     FULLFLOOD.HLLX1Z, //23

     FULLFLOOD.HLLX2X, //24
     FULLFLOOD.HLLX2Y, //25
     FULLFLOOD.HLLX2Z, //26

     FULLFLOOD.HLLY1X, //27
     FULLFLOOD.HLLY1Y, //28
     FULLFLOOD.HLLY1Z, //29

     FULLFLOOD.HLLY2X, //30
     FULLFLOOD.HLLY2Y, //31
     FULLFLOOD.HLLY2Z, //32

     FULLFLOOD.FlowTN, //33
     FULLFLOOD.FlowDTL,//34

     FULLFLOOD.DHDTN, //35
     FULLFLOOD.DUXDTN, //36
     FULLFLOOD.DUYDTN, //37

     FULLFLOOD.SAVX1X, //38
     FULLFLOOD.SAVX1Y,
     FULLFLOOD.SAVX2X, //40
     FULLFLOOD.SAVX2Y,
     FULLFLOOD.SAVY1X, //42
     FULLFLOOD.SAVY1Y,
     FULLFLOOD.SAVY2X, //44
     FULLFLOOD.SAVY2Y,

     FULLFLOOD.FlowDTLN, //46
     FULLFLOOD.FlowDTC,
     nullptr, // 48
     nullptr, // 49
     FULLFLOOD.SRC, // 50
     FULLFLOOD.BOUT, // 51
     FULLFLOOD.BOUTL, // 52
     nullptr,nullptr,nullptr,nullptr,nullptr, // 53-57
     nullptr,nullptr,nullptr // 58-60
      },
  };




  if(FULLFLOOD.step == 0)
  {
      FF::cout << "Resolutions - R27: " << FULLFLOOD.R27DEM->nrRows() << " " << FULLFLOOD.R27DEM->nrCols() <<std::endl;
      FF::cout << "Resolutions - R9: " << FULLFLOOD.R9DEM->nrRows() << " " << FULLFLOOD.R9DEM->nrCols() <<std::endl;
      FF::cout << "Resolutions - R3: " << FULLFLOOD.R3DEM->nrRows() << " " << FULLFLOOD.R3DEM->nrCols() <<std::endl;
      FF::cout << "Resolutions - R1: " << FULLFLOOD.DEM->nrRows() << " " << FULLFLOOD.DEM->nrCols() <<std::endl;
  }

  double dx_r27 = 27.0 * std::fabs(FULLFLOOD.DEM->cellSizeX());

  //mass balance: storage at the start of the simulation (2D water and channel water)
  auto channel_volume = [&FULLFLOOD]()
  {
      double v = 0.0;
      if(FULLFLOOD.do_channels && FULLFLOOD.R3CHANNELH != nullptr)
      {
          double dx_chan = 3.0 * std::fabs(FULLFLOOD.DEM->cellSizeX());
          for(int r = 0; r < FULLFLOOD.R3CHANNELH->nrRows(); r++)
          {
              for(int c = 0; c < FULLFLOOD.R3CHANNELH->nrCols(); c++)
              {
                  if(!pcr::isMV(FULLFLOOD.R3CHANNELLDD->data[r][c]) && FULLFLOOD.R3CHANNELW->data[r][c] > 1e-12f)
                  {
                      v += FULLFLOOD.R3CHANNELW->data[r][c] * FULLFLOOD.R3CHANNELH->data[r][c] * dx_chan;
                  }
              }
          }
      }
      return v;
  };
  if(!FULLFLOOD.mb_init)
  {
      FFLeafStats st0 = FullFloodDomainStats(flowstates,dx_r27);
      FULLFLOOD.mb_storage0 = st0.storage + channel_volume();
      FULLFLOOD.mb_storage_prev = FULLFLOOD.mb_storage0;
      FULLFLOOD.mb_init = true;
  }

  //reset the boundary outflow maps for this step
  for(int l = 0; l < (int)(flowstates.size()); l++)
  {
      if(flowstates[l].size() > 51 && flowstates[l][51] != nullptr)
      {
          for(int r = 0; r < flowstates[l][51]->nrRows(); r++)
          {
              for(int c = 0; c < flowstates[l][51]->nrCols(); c++)
              {
                  flowstates[l][51]->data[r][c] = 0.0;
              }
          }
      }
  }
  double rain_total_before = FULLFLOOD.rain_total;

  //calculate rainfall factor
  float rain_fac = 0.0;
  float dur_half = 0.5 * FULLFLOOD.duration;
  float time_hour = FULLFLOOD.time_sec/3600.0;

  //TODO: implement shape
  if (time_hour < FULLFLOOD.duration)
  {
      rain_fac = 1.0;
  }else
  {
      rain_fac = 0.0;
  }

  //FF::cout << "rain curve " << rain_fac<< std::endl;

  //discharge boundary conditions (see fullflood_sources.h) are ramped up at the start (using the middle of this step),
  //and by default continue for the whole simulation, independent of the rainfall duration
  float src_fac = 1.0;
  if(FULLFLOOD.src_ramp_time > 0.0)
  {
      src_fac = std::min(1.0,(FULLFLOOD.time_sec + 0.5 * _dt)/FULLFLOOD.src_ramp_time);
  }
  if(!FULLFLOOD.src_continuous)
  {
      src_fac = src_fac * rain_fac;
  }

  //FF::cout << "Flow SubGriddify " << 27.0 * FULLFLOOD.DEM->cellSizeX() << " "  << FULLFLOOD.DEM->cellSizeX() <<std::endl;
  //only touches active cells
  FlowSubgriddify(_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,courant,scale_req,FULLFLOOD.refine_smooth_coarse);

  //cache changes in this step (for the step log)
  int n_cache_new = 0;
  int n_cache_released = 0;
  std::vector<char> cache_before;
  if(FULLFLOOD.do_cache && FULLFLOOD.R27SGCA != nullptr)
  {
      cache_before.resize(FULLFLOOD.R27SGCA->nrRows() * FULLFLOOD.R27SGCA->nrCols());
      for(int r = 0; r < FULLFLOOD.R27SGCA->nrRows(); r++)
      {
          for(int c = 0; c < FULLFLOOD.R27SGCA->nrCols(); c++)
          {
              cache_before[r * FULLFLOOD.R27SGCA->nrCols() + c] = FULLFLOOD.R27SGCA->data[r][c] > 0.5f? 1 : 0;
          }
      }
  }

  //dynamic subgrid cache (see fullflood_cache.h), checked every outer timestep
  //first release the caches that are no longer valid, then make new ones where the last timestep showed that the
  //subcells evolve as one
  if(FULLFLOOD.do_cache && FULLFLOOD.R27SGCA != nullptr && do_flow)
  {
      //caching sensitivity (option -dyncachingsens): scales all cache tolerances, 2 caches twice as easily (and releases
      //later), 0.5 is twice as strict
      double cache_crit_make = FULLFLOOD.cache_rel_change_crit * FULLFLOOD.cache_sens;
      double cache_crit_release = FULLFLOOD.cache_rel_uncache_crit * FULLFLOOD.cache_sens;
      FlowGridUnCachify(_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,FULLFLOOD.Cache_HOLD,FULLFLOOD.Cache_UXOLD,FULLFLOOD.Cache_UYOLD,courant,scale_req,cache_crit_release,FULLFLOOD.do_ocean,FULLFLOOD.ocean_level,rain_fac,cache_crit_make);
      FlowGridCachify(_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,FULLFLOOD.Cache_HOLD,FULLFLOOD.Cache_UXOLD,FULLFLOOD.Cache_UYOLD,courant,scale_req,cache_crit_make,FULLFLOOD.do_ocean,FULLFLOOD.ocean_level,rain_fac);
  }

  if(cache_before.size() > 0)
  {
      for(int r = 0; r < FULLFLOOD.R27SGCA->nrRows(); r++)
      {
          for(int c = 0; c < FULLFLOOD.R27SGCA->nrCols(); c++)
          {
              bool now = FULLFLOOD.R27SGCA->data[r][c] > 0.5f;
              bool before = cache_before[r * FULLFLOOD.R27SGCA->nrCols() + c] > 0;
              if(now && !before)
              {
                  n_cache_new ++;
              }
              if(!now && before)
              {
                  n_cache_released ++;
              }
          }
      }
  }

   FULLFLOOD.step = FULLFLOOD.step +1;
  if((FULLFLOOD.step % 10 == 0 ) && do_flow)
  {
    //only touches active cells
    FlowUnSubgriddify(_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,courant,scale_req,FULLFLOOD.refine_smooth_coarse);
  }
  //FF::cout << "Flow Core Kernel " << std::endl;
  if(FULLFLOOD.do_channels)
  {
    //Touches all 1D cells in R3
    //and all active cells with channel in them
      /*writeRaster(*FULLFLOOD.R3CHANNELLDD,"ldd3.tif");
      writeRaster(*FULLFLOOD.R3CHANNELW,"lddw3.tif");
      writeRaster(*FULLFLOOD.R3CHANNELD,"lddd3.tif");
      writeRaster(*FULLFLOOD.R3SLOPE,"ldds3.tif");
      writeRaster(*FULLFLOOD.R3CHANNELH,"lddh3.tif");*/
    flow_1D2DKinematic(_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),3.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,FULLFLOOD.R3CHANNELLDD, FULLFLOOD.R3CHANNELW, FULLFLOOD.R3CHANNELD, FULLFLOOD.R3SLOPE, FULLFLOOD.R3CHANNELH, FULLFLOOD.R3CHANNELHN, FULLFLOOD.R3CHANNELALPHA, FULLFLOOD.R3CHANNELQN,FULLFLOOD.R3CHANNELINFIL,nullptr,nullptr,nullptr,nullptr,courant, dt_min,courant_forced,FULLFLOOD.chan_manning);

    //the channel exchange works on the (rebuilt) subcells, take its changes into the cached supercells
    if(FULLFLOOD.do_cache)
    {
        FlowGridCacheFold(27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates);
    }

  }

  //culverts, reservoirs and storm water drainage (see fullflood_structures.h), on the (rebuilt) subcells as the
  //channel exchange
  FULLFLOOD.drain_step = 0.0;
  if((FULLFLOOD.do_culverts || FULLFLOOD.do_reservoirs || FULLFLOOD.do_stormdrains) && do_flow)
  {
      FlowStructures(_dt,std::fabs(FULLFLOOD.DEM->cellSizeX()),flowstates,FULLFLOOD);
      if(FULLFLOOD.do_cache)
      {
          FlowGridCacheFold(27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates);
      }
  }
  //FF::cout << "do 2d steps" <<std::endl;
  FFSolveStats solve_stats;

#ifdef FASTFLOOD_WASM
  if(use_openmp)
  {
      flow_saintvenantdtandflow3Casc(FULLFLOOD.time_sec,_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,nullptr,nullptr,nullptr,nullptr,courant, dt_min,courant_forced,FULLFLOOD.do_ocean,FULLFLOOD.ocean_level,rain_fac,do_flow,src_fac,FULLFLOOD.cache_limited_momentum,FULLFLOOD.kinematic_frac);
  }else
  {
      flow_saintvenantdtandflow3Casc_threadpool(FULLFLOOD.time_sec,_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,FULLFLOOD.SolverWork(),nullptr,nullptr,nullptr,nullptr,courant, dt_min,courant_forced,FULLFLOOD.do_ocean,FULLFLOOD.ocean_level,rain_fac,do_flow,src_fac,&solve_stats,FULLFLOOD.cache_limited_momentum,FULLFLOOD.kinematic_frac);
  }
#else
  flow_saintvenantdtandflow3Casc_threadpool(FULLFLOOD.time_sec,_dt,27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates,FULLFLOOD.SolverWork(),nullptr,nullptr,nullptr,nullptr,courant, dt_min,courant_forced,FULLFLOOD.do_ocean,FULLFLOOD.ocean_level,rain_fac,do_flow,src_fac,&solve_stats,FULLFLOOD.cache_limited_momentum,FULLFLOOD.kinematic_frac);
#endif
  //FF::cout << "Convert For Visualize " <<std::endl;

  FULLFLOOD.time_sec += _dt;

  //rebuild the subcells of cached supercells, for the output below, the grid adaptation and the next cache check
  if(FULLFLOOD.do_cache)
  {
      FlowGridCacheMaterialize(27.0 * FULLFLOOD.DEM->cellSizeX(),flowstates);
  }

  //convert the cascading structure to full raster output

  FULLFLOOD.WHMax_History = {};
  FULLFLOOD.VxMax_History = {};
  FULLFLOOD.VyMax_History = {};

  float qout = 0.0;
  //water depth of the pixels in coarse cells, as a flat water level instead of one depth for the whole cell
  if(FULLFLOOD.OutH != nullptr)
  {
      ReconstructCoarseLeafDepth(flowstates,FULLFLOOD.OutH);
  }

  //the pixels are done in parallel (per row). The sums (outflow and rainfall volume) are done afterwards in the order of
  //the pixels, from the contribution of each pixel, so they are the same as when summed in one loop
  //(flag 1: outflow of a channel outlet, 2: outflow over the edge of the domain, 4: rainfall volume)
  std::vector<float> & out_qchan = FULLFLOOD.SolverWork().out_qchan;
  std::vector<float> & out_qedge = FULLFLOOD.SolverWork().out_qedge;
  std::vector<double> & out_rain = FULLFLOOD.SolverWork().out_rain;
  std::vector<unsigned char> & out_flag = FULLFLOOD.SolverWork().out_flag;
  size_t n_out = (size_t)(FULLFLOOD.DEM->Rows()) * (size_t)(FULLFLOOD.FlowH->Cols());
  out_qchan.resize(n_out);
  out_qedge.resize(n_out);
  out_rain.resize(n_out);
  out_flag.assign(n_out,0);

  GetTPool().parallel_for(0,FULLFLOOD.DEM->Rows(),[&](int r) {
    for (int c = 0; c < FULLFLOOD.DEM->Cols(); c++) {

                  int index = r* FULLFLOOD.FlowH->Cols() + c;

                if (!pcr::isMV(FULLFLOOD.DEM->data[r][c])) {

                  float ratio_cache = 1.0;


                  float critreq =1.0;
                  float dtc = 0.0;

                  float dth = 0.0;
                  if(FULLFLOOD.FlowDT != nullptr)
                  {
                      dth = FULLFLOOD.FlowDT->data[r][c];
                      dtc += FULLFLOOD.FlowT->data[r][c];
                  }
                  float level = 0;
                  float channelh = 0.0;
                  float channelfrac = 0.0;
                  float channelq = 0.0;

                    float h = FULLFLOOD.FlowH->data[r][c];
                    float h_2d = h;
                    float vx = FULLFLOOD.FlowUX->data[r][c];
                    float vy = FULLFLOOD.FlowUY->data[r][c];

                    int r_ip = r/3;
                    int c_ip = c/3;
                    if(r_ip > -1 && c_ip > -1 && r_ip < FULLFLOOD.R3FlowH->nrRows() && c_ip < FULLFLOOD.R3FlowH->nrCols())
                    {
                        critreq = FULLFLOOD.R3CRIT->data[r_ip][c_ip];
                        if(FULLFLOOD.FlowDT != nullptr)
                        {
                            dtc += FULLFLOOD.R3FlowT->data[r_ip][c_ip];
                        }
                        h += FULLFLOOD.R3FlowH->data[r_ip][c_ip];
                        h_2d += FULLFLOOD.R3FlowH->data[r_ip][c_ip];
                        vx += FULLFLOOD.R3FlowUX->data[r_ip][c_ip];
                        vy += FULLFLOOD.R3FlowUY->data[r_ip][c_ip];

                        if(FULLFLOOD.do_channels)
                        {
                            //(the outflow of the channels where they leave the model: at the edge; at an end inside the
                            //model the water stays, see FlowKinematic)
                            if(FHChannelLeavesModel(FULLFLOOD.R3CHANNELLDD,r_ip,c_ip))
                            {
                                channelq =FULLFLOOD.R3CHANNELQN->data[r_ip][c_ip];
                                out_qchan[index] = FULLFLOOD.R3CHANNELQN->data[r_ip][c_ip];
                                out_flag[index] |= 1;
                            }
                            channelh = FULLFLOOD.R3CHANNELH->data[r_ip][c_ip];
                            channelfrac = std::min(1.0f,FULLFLOOD.CHANNELD->data[r][c]/std::max(1e-12f,FULLFLOOD.R3CHANNELD->data[r_ip][c_ip]));
                        }
                        if(FULLFLOOD.R3SGA->data[r_ip][c_ip] > 0.5)
                        {
                          level = 10;
                          if(FULLFLOOD.FlowDT != nullptr)
                          {
                              dth = FULLFLOOD.R3FlowDT->data[r_ip][c_ip];
                          }
                        }

                        if(FULLFLOOD.do_channels)
                        {
                            h = h + FULLFLOOD.R3CHANNELH->data[r_ip][c_ip] * channelfrac;
                        }
                    }
                    r_ip = r/9;
                    c_ip = c/9;
                    if(r_ip > -1 && c_ip > -1 && r_ip < FULLFLOOD.R9FlowH->nrRows() && c_ip < FULLFLOOD.R9FlowH->nrCols())
                    {

                        if(FULLFLOOD.FlowDT != nullptr)
                        {
                            dtc += FULLFLOOD.R9FlowT->data[r_ip][c_ip];
                        }
                        h += FULLFLOOD.R9FlowH->data[r_ip][c_ip];
                        h_2d += FULLFLOOD.R9FlowH->data[r_ip][c_ip];
                        vx += FULLFLOOD.R9FlowUX->data[r_ip][c_ip];
                        vy += FULLFLOOD.R9FlowUY->data[r_ip][c_ip];
                        if(FULLFLOOD.R9SGA->data[r_ip][c_ip] > 0.5 && level < 9 )
                        {
                          level = 1;
                          if(FULLFLOOD.FlowDT != nullptr)
                          {
                              dth = FULLFLOOD.R9FlowDT->data[r_ip][c_ip];
                          }
                        }
                    }

                    float is_cache = 0.0;

                    r_ip = r/27;
                    c_ip = c/27;
                    if(r_ip > -1 && c_ip > -1 && r_ip < FULLFLOOD.R27FlowH->nrRows() && c_ip < FULLFLOOD.R27FlowH->nrCols())
                    {

                        if(FULLFLOOD.do_cache)
                        {

                            if(FULLFLOOD.R27SGCA != nullptr)
                            {
                               is_cache = FULLFLOOD.R27SGCA->data[r_ip][c_ip];
                            }
                        }

                        if(is_cache)
                        {
                            //cached supercell: the subcells hold their rebuilt state (see MaterializeSuperCellCache),
                            //the supercell values are the mean water height and the velocity shift, not part of a pixel
                        }else
                        {
                            h += FULLFLOOD.R27FlowH->data[r_ip][c_ip];
                            h_2d += FULLFLOOD.R27FlowH->data[r_ip][c_ip];
                            vx += FULLFLOOD.R27FlowUX->data[r_ip][c_ip];
                            vy += FULLFLOOD.R27FlowUY->data[r_ip][c_ip];
                        }
                        if(FULLFLOOD.FlowDT != nullptr)
                        {
                            dtc += FULLFLOOD.R27FlowT->data[r_ip][c_ip];
                        }
                        if(FULLFLOOD.R27SGA->data[r_ip][c_ip] > 0.5 && level < 0.9 )
                        {
                          level = 0.5;
                          if(FULLFLOOD.FlowDT != nullptr)
                          {
                              dth = FULLFLOOD.R27FlowDT->data[r_ip][c_ip];

                          }
                        }
                    }

                    //pixel of a coarse leaf: the depth below its flat water level (the channel water stays as it is)
                    if(FULLFLOOD.OutH != nullptr)
                    {
                        float h_px = FULLFLOOD.OutH->data[r][c];
                        if(h_px >= 0.0f)
                        {
                            h = h - h_2d + h_px;
                            if(!(h_px > 0.0f))
                            {
                                vx = 0.0f;
                                vy = 0.0f;
                            }
                        }
                    }

                    FULLFLOOD.WHMax->data[r][c] = std::max(FULLFLOOD.WHMax->data[r][c],h);
                    if(FULLFLOOD.do_channels)
                    {
                        FULLFLOOD.QCHMax->data[r][c] = std::max(  FULLFLOOD.QCHMax->data[r][c],FULLFLOOD.CHANNELD->data[r][c] * channelfrac);
                    }

                    //peak velocity, only where the water is deeper than 1 cm (velocities in the thin water of a wetting front
                    //are not meaningful), with the velocity components at that moment
                    float v_mag = std::sqrt(vx*vx+vy*vy);
                    if(h > 0.01f && v_mag > FULLFLOOD.VMax->data[r][c])
                    {
                        FULLFLOOD.VMax->data[r][c] = v_mag;
                        if(FULLFLOOD.VXAtMax != nullptr)
                        {
                            FULLFLOOD.VXAtMax->data[r][c] = vx;
                            FULLFLOOD.VYAtMax->data[r][c] = vy;
                        }
                    }

                    //discharge of the cell (m3/s): water height times the velocity magnitude times the cell width, plus the
                    //channel discharge (as the steady model; |vx| + |vy| was used before, up to 41% too much for diagonal flow)
                    float q_cell = h * dx * v_mag + channelfrac * channelq;
                    if(FULLFLOOD.QMax != nullptr)
                    {
                        FULLFLOOD.QMax->data[r][c] = std::max(FULLFLOOD.QMax->data[r][c],q_cell);
                    }

                    //arrival time in hours since the start of the simulation, the end of the outer step in which the
                    //water first exceeds the flood threshold (time_sec is already advanced here). 0 means the water never arrived.
                    if(h > FULLFLOOD.at_threshold)
                    {
                        if(FULLFLOOD.ArrivalTime->data[r][c] == 0.0f)
                        {
                            FULLFLOOD.ArrivalTime->data[r][c] = std::max(1e-6f,(float)(FULLFLOOD.time_sec/3600.0));
                        }
                    }

                  if(!pcr::isMV(FULLFLOOD.FlowH->data[r][c]))
                  {

                    //the channel water height is already included in h (see above), so it is not added a second time
                    if(FULLFLOOD.ret != nullptr)
                    {
                        FULLFLOOD.ret[index] =h;
                    }

                    if(FULLFLOOD.retvx != nullptr)
                    {
                        FULLFLOOD.retvx[index] = vx;//;//channelh;
                        FULLFLOOD.retvy[index] = vy;//;//channelh;


                        if(FULLFLOOD.do_cache )
                        {
                            if(is_cache)
                            {
                                //FF::cout << "export ratio cache: "  << ratio_cache << " " << r_ip << "  " << c_ip << " " << FULLFLOOD.R27FlowH->data[r_ip][c_ip] << " " << std::max(1e-12f,FULLFLOOD.R27SGHO->data[r_ip][c_ip]) << "  "  << h <<  "  " << FULLFLOOD.R27FlowH->data[r_ip][c_ip]/std::max(1e-12f,FULLFLOOD.R27SGHO->data[r_ip][c_ip]) << std::endl;

                                if(std::isnan(h) || !std::isfinite(h) || std::isnan(vx) || !std::isfinite(vx)|| std::isnan(vy) || !std::isfinite(vy))
                                {
                                    //FF::cout << "export ratio cache NAN found : "  << ratio_cache << " " << FULLFLOOD.R27FlowH->data[r_ip][c_ip] << " " << std::max(1e-12f,FULLFLOOD.R27SGHO->data[r_ip][c_ip]) << "  "  << h <<  std::endl;
                                }
                            }
                            FULLFLOOD.retq[index] = q_cell;
                        }else
                        {
                            FULLFLOOD.retq[index] = q_cell;
                        }
                    }
                    //total rainfall volume over this outer step, for the mass balance
                    out_rain[index] = (rain_fac * FULLFLOOD.RAIN->data[r][c] + src_fac * FULLFLOOD.SRC->data[r][c])/(3600000.0) * _dt * dx * dx;
                    out_flag[index] |= 4;

                    //return pointers can be missing (for example when called from a script)
                    if(FULLFLOOD.ret_at != nullptr)
                    {
                        FULLFLOOD.ret_at[index] =FULLFLOOD.ArrivalTime->data[r][c];
                    }
                    if(FULLFLOOD.ret_hmax != nullptr)
                    {
                        FULLFLOOD.ret_hmax[index] =FULLFLOOD.WHMax->data[r][c];
                    }
                    if(FULLFLOOD.ret_vmax != nullptr)
                    {
                        FULLFLOOD.ret_vmax[index] =FULLFLOOD.VMax->data[r][c];
                    }
                    if(FULLFLOOD.ret_qmax != nullptr && FULLFLOOD.QMax != nullptr)
                    {
                        FULLFLOOD.ret_qmax[index] = FULLFLOOD.QMax->data[r][c];
                    }
                    if(FULLFLOOD.ret_vxmax != nullptr && FULLFLOOD.ret_vymax != nullptr && FULLFLOOD.VXAtMax != nullptr)
                    {
                        FULLFLOOD.ret_vxmax[index] = FULLFLOOD.VXAtMax->data[r][c];
                        FULLFLOOD.ret_vymax[index] = FULLFLOOD.VYAtMax->data[r][c];
                    }

                    //are we at model edge, or at mv edge?
                    if(r == 0 || r == FULLFLOOD.DEM->nrRows()-1 || c == 0 || c == FULLFLOOD.DEM->nrCols()-1)
                    {
                        out_qedge[index] = h* std::fabs(vx) * dx + h* std::fabs(vy) * dx;
                        out_flag[index] |= 2;
                    }else
                    {
                        if(OUTORMV(FULLFLOOD.DEM,r-1,c)||
                                OUTORMV(FULLFLOOD.DEM,r+1,c)||
                                OUTORMV(FULLFLOOD.DEM,r,c+1)||
                                OUTORMV(FULLFLOOD.DEM,r,c-1))
                        {
                            out_qedge[index] = h* std::fabs(vx) * dx + h* std::fabs(vy) * dx;
                            out_flag[index] |= 2;
                        }
                    }


                  }else if(FULLFLOOD.ret != nullptr){
                    pcr::setMV(FULLFLOOD.ret[index]);
                  }
                }else if(FULLFLOOD.ret != nullptr){
                    pcr::setMV(FULLFLOOD.ret[index]);
                  }
            }
  });

  //the sums, in the order of the pixels
  for(size_t i = 0; i < n_out; i++)
  {
      unsigned char f = out_flag[i];
      if(f == 0)
      {
          continue;
      }
      if(f & 1)
      {
          qout += out_qchan[i];
      }
      if(f & 4)
      {
          FULLFLOOD.rain_total += out_rain[i];
      }
      if(f & 2)
      {
          qout += out_qedge[i];
      }
  }

  FULLFLOOD.qout = qout;
#ifdef FASTFLOOD_WASM
    emscripten_run_script("increment_progress_fullflood()");
#endif

    //step log: one line per outer step, columns separated by spaces, every line starts with [ffdyn] so it is easy to grep
    //(this replaces the line "FastFlood Full hours/VOl/RAIN/MB/RefRa")
    FFLeafStats st = FullFloodDomainStats(flowstates,dx_r27);
    double v_chan = channel_volume();
    double q_chan_out = 0.0;
    if(FULLFLOOD.do_channels && FULLFLOOD.R3CHANNELQN != nullptr)
    {
        for(int r = 0; r < FULLFLOOD.R3CHANNELLDD->nrRows(); r++)
        {
            for(int c = 0; c < FULLFLOOD.R3CHANNELLDD->nrCols(); c++)
            {
                if(FHChannelLeavesModel(FULLFLOOD.R3CHANNELLDD,r,c) && FULLFLOOD.R3CHANNELW->data[r][c] > 1e-12f)
                {
                    q_chan_out += FULLFLOOD.R3CHANNELQN->data[r][c];
                }
            }
        }
    }

    //mass balance (m3): inflow = rain and discharge boundary conditions, outflow = open boundary and channel outlets
    double step_in = FULLFLOOD.rain_total - rain_total_before;
    //(the water drained by the storm water drainage leaves the model as well)
    double step_out = st.outflow + q_chan_out * _dt + FULLFLOOD.drain_step;
    FULLFLOOD.mb_in += step_in;
    FULLFLOOD.mb_out += step_out;
    //water held by reservoirs is part of the storage
    double v_res = 0.0;
    for(size_t i = 0; i < FULLFLOOD.reservoircvols.size(); i++)
    {
        v_res += FULLFLOOD.reservoircvols[i];
    }
    double storage = st.storage + v_chan + v_res;
    //(relative to all water in the model: the inflow plus the water at the start; a run that starts with water and has
    //no inflow, such as a lake or a dam break, no longer divides by zero)
    double mb_err = 100.0 * (FULLFLOOD.mb_in - (storage - FULLFLOOD.mb_storage0) - FULLFLOOD.mb_out)/std::max(1e-9,FULLFLOOD.mb_in + FULLFLOOD.mb_storage0);
    //storage change relative to inflow: goes to zero when a steady state develops (without inflow: relative to the storage)
    double dsdt_pct = 100.0 * (storage - FULLFLOOD.mb_storage_prev)/std::max(1e-9,step_in > 1e-6 * storage? step_in : storage);
    FULLFLOOD.mb_storage_prev = storage;
    {
        FF_FULLFLOODT::WaterBalance & wb = FULLFLOOD.balance;
        wb.time_h = FULLFLOOD.time_sec/3600.0;
        wb.inflow_m3 = FULLFLOOD.mb_in;
        wb.outflow_m3 = FULLFLOOD.mb_out;
        wb.drained_m3 = FULLFLOOD.drain_total;
        wb.storage_m3 = st.storage;
        wb.channel_m3 = v_chan;
        wb.reservoir_m3 = v_res;
        wb.q_in = step_in/std::max(1e-9,(double)_dt);
        wb.q_out = step_out/std::max(1e-9,(double)_dt);
        wb.error_pct = mb_err;
        if(FULLFLOOD.OutH != nullptr)
        {
            const double cell = std::fabs((double)FULLFLOOD.OutH->cellSizeX() * FULLFLOOD.OutH->cellSizeY());
            size_t wet = 0;
            float hmax = 0.0f;
            for(int r = 0; r < FULLFLOOD.OutH->nrRows(); r++)
            {
                for(int c = 0; c < FULLFLOOD.OutH->nrCols(); c++)
                {
                    float h = FULLFLOOD.OutH->data[r][c];
                    if(pcr::isMV(h) || !std::isfinite(h)) continue;
                    if(h > 0.1f) wet++;
                    hmax = std::max(hmax,h);
                }
            }
            wb.wet_km2 = (double)wet * cell/1.0e6;
            wb.max_depth_m = hmax;
        }
    }

    //grid and timestep statistics
    double dx1 = std::fabs(FULLFLOOD.DEM->cellSizeX());
    double n_leaves = st.n[0] + st.n[1] + st.n[2] + st.n[3];
    double area_tot = st.area[0] + st.area[1] + st.area[2] + st.area[3];
    double dx_eff = std::sqrt(area_tot/std::max(1.0,n_leaves));                          //cell size if all active cells were equal
    double n_compute = n_leaves - st.n_cached + st.n_cache_super;                         //a cached supercell is computed as one cell
    double upd_per_cell = solve_stats.cell_updates/std::max(1.0,n_compute);               //timesteps taken by an average cell
    double dt_cell = upd_per_cell > 0.0? _dt/upd_per_cell : 0.0;                          //average timestep of a cell
    double dt_mean = solve_stats.iterations > 0? _dt/solve_stats.iterations : 0.0;        //average global sub-step
    double gain = solve_stats.cell_updates > 0.0? (area_tot/(dx1*dx1)) * solve_stats.iterations/solve_stats.cell_updates : 0.0; //cell updates saved compared to all R1 cells at every sub-step
    double cache_pct = 100.0 * st.area_cached/std::max(1e-9,area_tot);

    char lvl[64];
    std::snprintf(lvl,sizeof(lvl),"%.0f/%.0f/%.0f/%.0f",100.0*st.area[0]/std::max(1e-9,area_tot),100.0*st.area[1]/std::max(1e-9,area_tot),
                  100.0*st.area[2]/std::max(1e-9,area_tot),100.0*st.area[3]/std::max(1e-9,area_tot));

    if(FULLFLOOD.step == 1)
    {
        FF::cout << "[ffdyn] columns: step | time (h) | sub-steps | smallest and mean global sub-step (s) | mean timestep of a cell (s) | timesteps per cell"
                 << " | gain (cell updates saved vs all R1 cells at every sub-step) | effective cell size (m) | area % at R27/R9/R3/R1"
                 << " | cached supercells | % of area cached | new and released caches | 2D and channel storage (m3) | inflow and outflow (m3/s)"
                 << " | storage change % of inflow (0 = steady state) | mass balance error % of cumulative inflow"
                 << " | cell that limits the timestep: resolution (m), R1 row/col, water height (m), velocity (m/s)" << std::endl;
    }
    if(FULLFLOOD.step % 20 == 1)
    {
        char head[640];
        std::snprintf(head,sizeof(head),"[ffdyn] %5s %7s %6s %9s %9s %9s %8s %7s %8s %15s %6s %6s %5s %5s %11s %11s %9s %9s %8s %8s %6s %11s %7s %7s",
                      "step","time_h","iters","dtmin_s","dtmean_s","dtcell_s","upd/cel","gain_x","dxeff_m","lvl%27/9/3/1",
                      "cache","cach%","+new","-rel","stor2d_m3","storch_m3","qin_m3s","qout_m3s","dSdt%","mberr%",
                      "lim_dx","lim_r1,c1","lim_h","lim_v");
        FF::cout << head << std::endl;
    }
    //location of the cell that limits the timestep, converted to the finest (R1) grid so it can be found in the output maps
    char limrc[64];
    double lim_dx = 0.0;
    if(solve_stats.lim.l > -1)
    {
        int lfac = 1;
        for(int i = solve_stats.lim.l; i < 3; i++)
        {
            lfac *= 3;
        }
        lim_dx = dx1 * lfac;
        std::snprintf(limrc,sizeof(limrc),"%d,%d",solve_stats.lim.r * lfac + lfac/2,solve_stats.lim.c * lfac + lfac/2);
    }else
    {
        std::snprintf(limrc,sizeof(limrc),"-");
    }

    char line[640];
    std::snprintf(line,sizeof(line),"[ffdyn] %5d %7.3f %6d %9.3g %9.3g %9.3g %8.1f %7.1f %8.1f %15s %6.0f %6.1f %5d %5d %11.4g %11.4g %9.4g %9.4g %8.2f %8.3f %6.0f %11s %7.3f %7.3f",
                  FULLFLOOD.step, FULLFLOOD.time_sec/3600.0, solve_stats.iterations,
                  solve_stats.iterations > 0? solve_stats.dt_min : 0.0, dt_mean, dt_cell, upd_per_cell, gain, dx_eff, lvl,
                  st.n_cache_super, cache_pct, n_cache_new, n_cache_released,
                  st.storage, v_chan, step_in/_dt, step_out/_dt, dsdt_pct, mb_err,
                  lim_dx, limrc, solve_stats.lim.h, solve_stats.lim.v);
    FF::cout << line << std::endl;
}




}
#endif

