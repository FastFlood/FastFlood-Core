#ifndef FFGPU_SOLVER_H
#define FFGPU_SOLVER_H

/*
 * GPU solver of the dynamic flood model (FullFlood)
 *
 * Runs the outer timesteps of a FullFlood model on the GPU with OpenGL compute shaders (see ffgpu_shaders.h for the
 * kernels and the scheme). The model is set up as for the CPU (FF_FULLFLOODT: inputs, discharge sources, culverts,
 * reservoirs, storm water drainage), then:
 *
 *   FFGpuFlood gpu;
 *   gpu.Init(state,options,err);                  // uploads the inputs and the initial state, once
 *   gpu.Step(state,dt,courant,dt_min,err);        // one outer timestep (any number of sub-steps on the GPU)
 *   gpu.Download(state,true,true);                // only when results are needed: into the return arrays of the state
 *   gpu.DownloadStructures(state);                // culvert and reservoir results
 *
 * The state, the inputs and the results stay on the GPU. A step only reads back the control block (a few numbers: time,
 * sub-steps, mass balance) once per outer step, and a single number per batch of sub-steps to know when the outer step
 * is done.
 *
 * Differences with the CPU solver: the GPU computes every wet cell at the finest resolution with one timestep for all
 * cells (the CPU uses coarser cells where the flow is simple, local timesteps and caches of calm areas), so it gives the
 * results of the CPU solver with full refinement. The channels (the 1D kinematic wave in rivers) stay on the CPU: once per
 * outer step the water height of the cells along the channels is read from the GPU, the channels exchange water with them
 * and route their water (the same code as the CPU solver, as with full refinement), and the changed heights are written
 * back. Only the cells along the channels are transferred.
 */

#include "../../../common/defines.h"

#if FF_HAS_FULLFLOOD_GPU

#include <vector>
#include <string>
#include <memory>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <sstream>
#include <cstddef>
#include <queue>
#include <map>
#include "ffgpu_device.h"
#include "ffgpu_shaders.h"
#include "../../../common/gpu/fhcompute_devices.h"
#if FH_HAS_WEBGPU
#include "ffgpu_wgsl.h"
#endif

struct FFGpuCtrl
{
    double t = 0.0;
    double t_end = 0.0;
    double dt = 0.0;
    double dtlast = 1e6;
    double dtmin = 0.0;
    double courant = 0.1;
    double time_sec = 0.0;
    double stat_dtmin = 1e6;
    double stat_dtmax = 0.0;
    double stat_out = 0.0;
    double stat_storage = 0.0;
    double stat_qedge = 0.0;
    double stat_drain = 0.0;
    double stat_cells = 0.0;
    uint32_t dtbits = 0;
    uint32_t cur = 0;
    uint32_t parity = 0;
    uint32_t gen = 1;
    uint32_t done = 0;
    uint32_t pending = 0;
    uint32_t iters = 0;
    uint32_t count0 = 0;
    uint32_t count1 = 0;
    uint32_t sub = 0;       // subgrid levels: the sub-step within a group of sub-steps
};
static_assert(sizeof(FFGpuCtrl) == 152,"FFGpuCtrl must match the layout of Ctrl in the shaders");

// the control block as the WGSL of WebGPU has it (ffgpu_wgsl.h: single precision, there is no double in WebGPU)
struct FFGpuCtrlF
{
    float t, t_end, dt, dtlast, dtmin, courant, time_sec, stat_dtmin, stat_dtmax, stat_out, stat_storage, stat_qedge, stat_drain, stat_cells;
    uint32_t dtbits, cur, parity, gen, done, pending, iters, count0, count1, sub;
};
static_assert(sizeof(FFGpuCtrlF) == 96,"FFGpuCtrlF must match the layout of Ctrl in the WGSL");

struct FFGpuOptions
{
    bool exact = false;     // the terms that the CPU computes in double precision also in double on the GPU
    bool verbose = true;    // a line per outer step in the log
    bool local_timestep = false;   // local timestepping as the CPU solver (when the model has do_sdt); off by default, see Init
    int subgrid = 0;        // the subgrid solver: cells of N x N pixels of the elevation model, the base level (0: automatic, about
                            // 60 m cells; 1: off, the fine solver of the same terms as the CPU); depths and velocities are given
                            // on the pixels
    bool adaptive = true;   // finer tiles along streams, in rough terrain (towns, walls) and at sources (down to about 5 m cells)
    double load = 0.9;      // the part of the time the solver keeps the GPU busy (1: all of it); the rest is free for the
                            // drawing of the interface, which stays smooth on large domains. The work goes in slices of a
                            // few milliseconds with a pause after each (see Step)
    double slice_ms = 8.0;  // the length of a slice of work on the GPU
};

class FFGpuFlood
{
    enum Kernel { KStep = 0, KMark, KFinish, KActivate, KArgs, KOutputs, KReduce, KCulverts, KDrains, KReservoirs, KGather, KChanSet, KChanOutputs, KSetDt, KStepSdt, KCopySdt, KResetTimes, KSGStep, KSGFine, KSGMark, KSGActivate, KCount };

    std::unique_ptr<fhcompute::Device> m_Dev;     // the GPU (common/gpu/fhcompute.h: OpenGL 4.3 or WebGPU)
    FFGpuContextInfo m_Info;
    fhcompute::Kernel m_Prog[KCount] = {};
    bool m_FloatCtrl = false;                      // the control block in single precision (WebGPU)
    bool m_Ready = false;

    int m_Rows = 0, m_Cols = 0, m_N = 0, m_TX = 0, m_TY = 0, m_NT = 0;
    float m_Dx = 0.0f;       // cell size of the finest level, as the CPU solver passes it
    float m_Dxs = 0.0f;      // |cell size| of the elevation model
    float m_DxOut = 0.0f;    // cell size of the elevation model (outputs)
    double m_SumRain = 0.0, m_SumSrc = 0.0;
    int m_LastIters = 16;
    double m_Load = 0.9;        // see FFGpuOptions::load
    double m_SliceMs = 8.0;
    int m_SliceIters = 0;       // sub-steps that fit in a slice (0: not known yet)
    FFGpuCtrl m_C;

    // buffers
    uint32_t m_Static = 0, m_State = 0, m_CtrlB = 0, m_List = 0, m_Tile = 0, m_Args = 0, m_Part = 0, m_OutA = 0, m_OutB = 0;
    uint32_t m_Culv = 0, m_Zone = 0, m_ZPix = 0, m_CulvOut = 0, m_SIdx = 0, m_SCap = 0, m_STot = 0, m_Drain = 0, m_Res = 0, m_ROff = 0, m_RPix = 0;
    int m_NCulv = 0, m_NSdc = 0, m_NDrainGroups = 0, m_NRes = 0;

    // channels: the channel cells (3 x 3 cells of the elevation model each) and the cells of the outputs
    struct ChanCell
    {
        int r = 0, c = 0;        // cell of the channel grid
        int first = 0, n = 0;    // its cells of the elevation model in m_ChanPix
    };
    std::vector<ChanCell> m_Chan;
    std::vector<int> m_ChanPix;       // cells of the elevation model next to the channels (exchange)
    std::vector<float> m_ChanVal;     // their water height
    std::vector<int> m_ChanOutPix;    // cells of the elevation model with channel depth (outputs)
    std::vector<float> m_ChanOutFrac; // fraction of the channel depth in each of them
    std::vector<float> m_ChanOutVal;  // water height and discharge of the channel there
    uint32_t m_CIdx = 0, m_CVal = 0, m_COIdx = 0, m_COVal = 0, m_CH = 0;
    // local timestepping (do_sdt of the model): times and rates of every cell, stored edge fluxes, times of the tiles
    bool m_Sdt = false;
    uint32_t m_Aux = 0, m_AuxN = 0, m_Flux = 0, m_TT = 0;
    bool m_Channels = false;
    // subgrid: the coarse grid, its static values, state, sorted fine elevations, sills of the faces, sums of fine depths
    int m_SG = 1;                // 1: off
    int m_SGBase = 1, m_SGMin = 1, m_SGTX = 0, m_SGNT = 0, m_NB = 0, m_NC = 0;
    uint32_t m_SGStatic = 0, m_SGState = 0, m_SGG = 0, m_SGSum = 0, m_SGBT = 0, m_SGList = 0, m_SGStamp = 0, m_SGFR = 0;

    double m_Seconds = 0.0;
    std::string m_Log;

    // (the buffers, kernels and dispatches go through the device: fhcompute.h)
    uint32_t Buffer(size_t bytes, const void * data) { return m_Dev->CreateBuffer(std::max<size_t>(bytes,16),data); }
    void Read(uint32_t b, size_t offset, size_t bytes, void * out) { m_Dev->Read(b,offset,bytes,out); }
    void Write(uint32_t b, size_t offset, size_t bytes, const void * data) { m_Dev->Write(b,offset,bytes,data); }
    void Clear(uint32_t b) { m_Dev->Clear(b); }
    void Bind(int slot, uint32_t b) { m_Dev->Bind(slot,b); }
    void Barrier() { m_Dev->Barrier(); }

    void SetI(Kernel k, const char * name, int v) { m_Dev->SetInt(m_Prog[k],name,v); }
    void SetF(Kernel k, const char * name, float v) { m_Dev->SetFloat(m_Prog[k],name,v); }
    void SetAll(const char * name, int v) { for(int k = 0; k < KCount; k++) SetI((Kernel)(k),name,v); }
    void SetAllF(const char * name, float v) { for(int k = 0; k < KCount; k++) SetF((Kernel)(k),name,v); }

    void Acquire() { if(m_Dev) m_Dev->Begin(); }
    void Release() { if(m_Dev) m_Dev->End(); }

    // the control block to and from the GPU (in the layout of the shaders: double for OpenGL, float for WebGPU)
    void WriteCtrl()
    {
        if(!m_FloatCtrl)
        {
            Write(m_CtrlB,0,sizeof(FFGpuCtrl),&m_C);
            return;
        }
        FFGpuCtrlF f;
        f.t = (float)(m_C.t); f.t_end = (float)(m_C.t_end); f.dt = (float)(m_C.dt); f.dtlast = (float)(m_C.dtlast); f.dtmin = (float)(m_C.dtmin);
        f.courant = (float)(m_C.courant); f.time_sec = (float)(m_C.time_sec); f.stat_dtmin = (float)(std::min(m_C.stat_dtmin,3.0e38));
        f.stat_dtmax = (float)(m_C.stat_dtmax); f.stat_out = (float)(m_C.stat_out); f.stat_storage = (float)(m_C.stat_storage);
        f.stat_qedge = (float)(m_C.stat_qedge); f.stat_drain = (float)(m_C.stat_drain); f.stat_cells = (float)(m_C.stat_cells);
        f.dtbits = m_C.dtbits; f.cur = m_C.cur; f.parity = m_C.parity; f.gen = m_C.gen; f.done = m_C.done; f.pending = m_C.pending;
        f.iters = m_C.iters; f.count0 = m_C.count0; f.count1 = m_C.count1; f.sub = m_C.sub;
        Write(m_CtrlB,0,sizeof(f),&f);
    }
    void ReadCtrl()
    {
        if(!m_FloatCtrl)
        {
            Read(m_CtrlB,0,sizeof(FFGpuCtrl),&m_C);
            return;
        }
        FFGpuCtrlF f;
        Read(m_CtrlB,0,sizeof(f),&f);
        m_C.t = f.t; m_C.t_end = f.t_end; m_C.dt = f.dt; m_C.dtlast = f.dtlast; m_C.dtmin = f.dtmin; m_C.courant = f.courant;
        m_C.time_sec = f.time_sec; m_C.stat_dtmin = f.stat_dtmin; m_C.stat_dtmax = f.stat_dtmax; m_C.stat_out = f.stat_out;
        m_C.stat_storage = f.stat_storage; m_C.stat_qedge = f.stat_qedge; m_C.stat_drain = f.stat_drain; m_C.stat_cells = f.stat_cells;
        m_C.dtbits = f.dtbits; m_C.cur = f.cur; m_C.parity = f.parity; m_C.gen = f.gen; m_C.done = f.done; m_C.pending = f.pending;
        m_C.iters = f.iters; m_C.count0 = f.count0; m_C.count1 = f.count1; m_C.sub = f.sub;
    }
    uint32_t ReadCtrlDone()
    {
        uint32_t done = 0;
        Read(m_CtrlB,m_FloatCtrl? offsetof(FFGpuCtrlF,done) : offsetof(FFGpuCtrl,done),4,&done);
        return done;
    }

    // the water height and velocity of the finest cells from the cascading grid of the CPU state (as its output loop)
    static void CascadeState(FF_FULLFLOODT & S, int r, int c, float & h, float & vx, float & vy)
    {
        h = S.FlowH->data[r][c];
        vx = S.FlowUX->data[r][c];
        vy = S.FlowUY->data[r][c];
        auto add = [&](GeoMapf * H, GeoMapf * X, GeoMapf * Y, int f)
        {
            int ri = r/f, ci = c/f;
            if(H != nullptr && ri < H->nrRows() && ci < H->nrCols())
            {
                h += H->data[ri][ci];
                vx += X->data[ri][ci];
                vy += Y->data[ri][ci];
            }
        };
        add(S.R3FlowH,S.R3FlowUX,S.R3FlowUY,3);
        add(S.R9FlowH,S.R9FlowUX,S.R9FlowUY,9);
        add(S.R27FlowH,S.R27FlowUX,S.R27FlowUY,27);
        if(pcr::isMV(h) || !std::isfinite(h)) h = 0.0f;
        if(pcr::isMV(vx) || !std::isfinite(vx)) vx = 0.0f;
        if(pcr::isMV(vy) || !std::isfinite(vy)) vy = 0.0f;
    }

    void DispatchIndirect(Kernel k)
    {
        m_Dev->DispatchIndirect(m_Prog[k],m_Args,0);
        Barrier();
    }
    void Dispatch(Kernel k, uint32_t groups)
    {
        if(groups == 0)
        {
            return;
        }
        //(work groups in two dimensions: at most 65535 per dimension)
        m_Dev->Dispatch(m_Prog[k],std::min<uint32_t>(groups,65535u),(groups + 65534u)/65535u,1);
        Barrier();
    }

public:
    // water volume in the channels (m3)
    static double ChannelVolume(FF_FULLFLOODT & S)
    {
        double v = 0.0;
        if(S.do_channels && S.R3CHANNELH != nullptr)
        {
            double dx_chan = 3.0 * std::fabs(S.DEM->cellSizeX());
            for(int r = 0; r < S.R3CHANNELH->nrRows(); r++)
            {
                for(int c = 0; c < S.R3CHANNELH->nrCols(); c++)
                {
                    if(!pcr::isMV(S.R3CHANNELLDD->data[r][c]) && S.R3CHANNELW->data[r][c] > 1e-12f)
                    {
                        v += S.R3CHANNELW->data[r][c] * S.R3CHANNELH->data[r][c] * dx_chan;
                    }
                }
            }
        }
        return v;
    }

private:
    // the channels for one outer step (flow_1D2DKinematic, as with full refinement): exchange with the cells around them
    // (their water height read from the GPU and written back), then the kinematic wave along the channels on the CPU
    void Channels(FF_FULLFLOODT & S, double _dt)
    {
        int n = (int)(m_ChanPix.size());
        if(n > 0)
        {
            Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_CIdx); Bind(4,m_CVal);
            SetI(KGather,"u_count",n);
            SetI(KGather,"u_mode",0);
            Dispatch(KGather,(uint32_t)((n + 255)/256));
            Read(m_CVal,0,(size_t)(n) * 4,m_ChanVal.data());
        }
        float dx_chan = (float)(3.0 * S.DEM->cellSizeX());
        GeoMapf * CW = S.R3CHANNELW;
        GeoMapf * CD = S.R3CHANNELD;
        GeoMapf * CHH = S.R3CHANNELH;
        GeoMapf * CS = S.R3SLOPE;
        for(const ChanCell & cc : m_Chan)
        {
            int r = cc.r, c = cc.c;
            float h_surf_av = 0.0;
            float n_pix = 0.0;
            float dx_h = dx_chan;
            dx_h = dx_h/3.0;
            for(int k = 0; k < cc.n; k++)
            {
                h_surf_av += m_ChanVal[cc.first + k];
                n_pix += 1.0;
            }
            h_surf_av = h_surf_av/std::max(1e-12f,n_pix);
            if(!(n_pix > 1e-12))
            {
                continue;
            }
            float vol_excess = std::max(0.0f,CW->data[r][c] * (CHH->data[r][c] - CD->data[r][c]) * dx_chan);
            float vol_room = std::max(0.0f,CW->data[r][c] * (CD->data[r][c] - CHH->data[r][c]) * dx_chan);
            if(vol_room > 1e-12f)
            {
                float vol = h_surf_av * n_pix * dx_h * dx_h;
                float vel = (std::pow(h_surf_av,2.0/3.0) * std::sqrt(std::max(0.001,CS->data[r][c] * 0.5 + h_surf_av/dx_chan))/0.03);
                float frac_max = vol_room/std::max(1e-12f,vol);
                float frac_in = std::min(1.0f,std::max(0.0f,std::min(frac_max,(float)(vel * _dt/dx_h))));
                for(int k = 0; k < cc.n; k++)
                {
                    m_ChanVal[cc.first + k] *= (1.0 - frac_in);
                }
                CHH->data[r][c] += (frac_in * vol)/std::max(1e-12f,CW->data[r][c] * dx_chan);
                CHH->data[r][c] = std::min(CHH->data[r][c],CD->data[r][c]);
            }
            if(vol_excess > 1e-12f)
            {
                float height_add = vol_excess/std::max(1e-12f,n_pix * dx_h * dx_h);
                for(int k = 0; k < cc.n; k++)
                {
                    m_ChanVal[cc.first + k] += height_add;
                }
                CHH->data[r][c] = std::min(CHH->data[r][c],CD->data[r][c]);
            }
        }
        if(n > 0)
        {
            Write(m_CVal,0,(size_t)(n) * 4,m_ChanVal.data());
            Barrier();
            Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_CIdx); Bind(4,m_CVal);
            SetI(KGather,"u_mode",1);
            Dispatch(KGather,(uint32_t)((n + 255)/256));
        }
        //routing along the channels (the CPU function of the model)
        FlowKinematic(S.R3CHANNELLDD,S.R3SLOPE,S.R3CHANNELW,S.chan_manning,S.R3CHANNELH,S.R3CHANNELHN,_dt,dx_chan,S.R3CHANNELALPHA,S.R3CHANNELQN,S.R3CHANNELINFIL);
        for(int r = 0; r < S.R3CHANNELLDD->nrRows(); r++)
        {
            for(int c = 0; c < S.R3CHANNELLDD->nrCols(); c++)
            {
                S.R3CHANNELH->data[r][c] = S.R3CHANNELHN->data[r][c];
            }
        }
    }

    // the channel water height and discharge in the cells with channel depth (the output loop of the CPU step)
    void ChannelOutputs(FF_FULLFLOODT & S)
    {
        int n = (int)(m_ChanOutPix.size());
        if(n == 0)
        {
            return;
        }
        for(int k = 0; k < n; k++)
        {
            int p = m_ChanOutPix[k];
            int ri = (p/m_Cols)/3, ci = (p % m_Cols)/3;
            float frac = m_ChanOutFrac[k];
            float channelq = FHChannelLeavesModel(S.R3CHANNELLDD,ri,ci)? S.R3CHANNELQN->data[ri][ci] : 0.0f;
            m_ChanOutVal[k * 2] = S.R3CHANNELH->data[ri][ci] * frac;
            m_ChanOutVal[k * 2 + 1] = frac * channelq;
        }
        Write(m_COVal,0,m_ChanOutVal.size() * 4,m_ChanOutVal.data());
        Barrier();
        Bind(3,m_COIdx); Bind(4,m_COVal); Bind(5,m_CH);
        SetI(KChanSet,"u_count",n);
        Dispatch(KChanSet,(uint32_t)((n + 255)/256));
    }

public:
    FFGpuFlood() = default;
    FFGpuFlood(const FFGpuFlood &) = delete;
    FFGpuFlood & operator=(const FFGpuFlood &) = delete;

    ~FFGpuFlood()
    {
        if(!m_Dev)
        {
            return;
        }
        Acquire();
        for(fhcompute::Kernel & p : m_Prog)
        {
            if(p != 0) m_Dev->DestroyKernel(p);
            p = 0;
        }
        uint32_t bufs[] = {m_Static,m_State,m_CtrlB,m_List,m_Tile,m_Args,m_Part,m_OutA,m_OutB,m_Culv,m_Zone,m_ZPix,m_CulvOut,m_SIdx,m_SCap,m_STot,m_Drain,m_Res,m_ROff,m_RPix,
                           m_CIdx,m_CVal,m_COIdx,m_COVal,m_CH,m_Aux,m_AuxN,m_Flux,m_TT,m_SGStatic,m_SGState,m_SGG,m_SGSum,m_SGBT,m_SGList,m_SGStamp,m_SGFR};
        for(uint32_t b : bufs)
        {
            if(b != 0) m_Dev->DestroyBuffer(b);
        }
        Release();
        m_Dev.reset();
    }

    const FFGpuContextInfo & Info() const { return m_Info; }
    const std::string & Log() const { return m_Log; }
    double Seconds() const { return m_Seconds; }

    // can the GPU run this model (empty when it can)
    static std::string CanRun(const FF_FULLFLOODT & S)
    {
        if(S.DEM == nullptr)
        {
            return "the model is not set up";
        }
        return "";
    }

    // uploads the inputs, the initial state and the structures; the context is made here
private:
    // the cells of the subgrid solver: the level of every tile (the base level of the options, finer along streams, in
    // rough terrain such as towns and walls, and at sources), the blocks, and per cell the storage, sills and slope
    void SetupSubgrid(FF_FULLFLOODT & S, const FFGpuOptions & opt)
    {
        GeoMapf * DEM = S.DEM;
        const float BIG = 3.0e38f;
        const int K = 32;    // levels of the tables of cells larger than 16 x 16 pixels (SGK in the shaders)
        double dxp = std::fabs(DEM->cellSizeX());
        auto pow2floor = [](double v){ int p = 1; while(p * 2 <= v) p *= 2; return p; };
        //the base level: chosen, or about 60 m cells; the finest level: about 5 m (never finer than the pixels)
        int Nbase = opt.subgrid > 1? pow2floor(std::min(128,opt.subgrid)) : std::max(2,std::min(16,pow2floor(60.0/dxp)));
        while(Nbase > 1 && (m_Rows < 2 * Nbase || m_Cols < 2 * Nbase)) Nbase /= 2;
        int Nmin = opt.adaptive? std::min(Nbase,std::max(1,pow2floor(5.0/dxp))) : Nbase;
        m_SGBase = Nbase;
        m_SGMin = Nmin;
        const int F = 16 * Nbase;
        m_SGTX = (m_Cols + F - 1)/F;
        int TY = (m_Rows + F - 1)/F;
        m_SGNT = m_SGTX * TY;
        auto zf = [&](int r, int c) -> float
        {
            if(r < 0 || c < 0 || r >= m_Rows || c >= m_Cols) return BIG;
            float z = DEM->data[r][c];
            return pcr::isMV(z)? BIG : z;
        };
        auto val = [](GeoMapf * mp, int r, int c)
        {
            if(mp == nullptr) return 0.0f;
            float v = mp->data[r][c];
            return (pcr::isMV(v) || !std::isfinite(v))? 0.0f : v;
        };

        //the level of every tile
        std::vector<int> lev((size_t)(m_SGNT),Nbase);
        std::string why;
        if(Nmin < Nbase)
        {
            //upstream area (D8 over the depression-filled terrain: priority flood)
            size_t np = (size_t)(m_Rows) * m_Cols;
            std::vector<int> to(np,-1), order;
            order.reserve(np);
            std::vector<float> zfill(np,BIG);
            std::vector<char> seen(np,0);
            typedef std::pair<float,int> QE;
            std::priority_queue<QE,std::vector<QE>,std::greater<QE>> pq;
            const int dr8[8] = {-1,-1,-1,0,0,1,1,1}, dc8[8] = {-1,0,1,-1,1,-1,0,1};
            for(int r = 0; r < m_Rows; r++)
            {
                for(int c = 0; c < m_Cols; c++)
                {
                    float z = zf(r,c);
                    if(z >= BIG) continue;
                    bool edge = r == 0 || c == 0 || r == m_Rows - 1 || c == m_Cols - 1;
                    for(int k = 0; k < 8 && !edge; k++) edge = zf(r + dr8[k],c + dc8[k]) >= BIG;
                    if(edge)
                    {
                        size_t i = (size_t)(r) * m_Cols + c;
                        zfill[i] = z;
                        seen[i] = 1;
                        pq.push({z,(int)(i)});
                    }
                }
            }
            while(!pq.empty())
            {
                QE q = pq.top();
                pq.pop();
                order.push_back(q.second);
                int r = q.second/m_Cols, c = q.second % m_Cols;
                for(int k = 0; k < 8; k++)
                {
                    int r2 = r + dr8[k], c2 = c + dc8[k];
                    float z = zf(r2,c2);
                    if(z >= BIG) continue;
                    size_t j = (size_t)(r2) * m_Cols + c2;
                    if(seen[j]) continue;
                    seen[j] = 1;
                    zfill[j] = std::max(z,q.first + 1e-5f);
                    to[j] = q.second;
                    pq.push({zfill[j],(int)(j)});
                }
            }
            std::vector<float> acc(np,1.0f);
            for(size_t k = order.size(); k-- > 0;)
            {
                int i = order[k];
                if(to[i] >= 0) acc[(size_t)(to[i])] += acc[(size_t)(i)];
            }
            //per tile: the largest upstream area, the roughness of the terrain (99% of the pixels differ less than this
            //from the mean of their neighbors: walls, levees and buildings, not hills; a levee line is about 1% of the
            //pixels of a tile), sources
            int nforced = 0;
            std::vector<char> forced((size_t)(m_SGNT),0);
            auto force_pixel = [&](int p)
            {
                if(p < 0 || p >= m_Rows * m_Cols) return;
                int t = ((p/m_Cols)/F) * m_SGTX + (p % m_Cols)/F;
                forced[(size_t)(t)] = 1;
            };
            for(int p : m_ChanPix) force_pixel(p);
            for(const std::vector<int> & rp : S.reservoirpixels) for(int p : rp) force_pixel(p);
            for(int r = 0; r < m_Rows; r++) for(int c = 0; c < m_Cols; c++) if(val(S.SRC,r,c) > 0.0f) force_pixel(r * m_Cols + c);
            int nstream = 0, nrough = 0;
            for(int ty = 0; ty < TY; ty++)
            {
                for(int tx = 0; tx < m_SGTX; tx++)
                {
                    int t = ty * m_SGTX + tx;
                    double amax = 0.0;
                    std::vector<float> rough;
                    for(int r = ty * F; r < std::min(m_Rows,(ty + 1) * F); r++)
                    {
                        for(int c = tx * F; c < std::min(m_Cols,(tx + 1) * F); c++)
                        {
                            float z = zf(r,c);
                            if(z >= BIG) continue;
                            amax = std::max(amax,(double)(acc[(size_t)(r) * m_Cols + c]));
                            double s = 0.0; int n = 0;
                            for(int k = 0; k < 8; k++)
                            {
                                float z2 = zf(r + dr8[k],c + dc8[k]);
                                if(z2 < BIG) { s += z2; n++; }
                            }
                            if(n > 0) rough.push_back((float)(std::fabs(z - s/n)));
                        }
                    }
                    float r90 = 0.0f;
                    if(!rough.empty())
                    {
                        size_t q = (size_t)(0.99 * (rough.size() - 1));
                        std::nth_element(rough.begin(),rough.begin() + (long)(q),rough.end());
                        r90 = rough[q];
                    }
                    double area_km2 = amax * dxp * dxp/1e6;
                    //the cell size wanted (m)
                    double want = 1e9;
                    if(area_km2 >= 10.0) want = std::min(want,10.0);
                    else if(area_km2 >= 1.0) want = std::min(want,20.0);
                    else if(area_km2 >= 0.1) want = std::min(want,40.0);
                    if(want < 1e9) nstream++;
                    double wr = r90 >= 1.0f? 10.0 : (r90 >= 0.5f? 20.0 : (r90 >= 0.25f? 40.0 : 1e9));
                    if(wr < 1e9) nrough++;
                    want = std::min(want,wr);
                    if(forced[(size_t)(t)])
                    {
                        want = 0.0;
                        nforced++;
                    }
                    int n = want >= 1e9? Nbase : pow2floor(std::max(1.0,want/dxp));
                    lev[(size_t)(t)] = std::max(Nmin,std::min(Nbase,n));
                }
            }
            //neighboring tiles at most one level apart
            bool changed = true;
            while(changed)
            {
                changed = false;
                for(int t = 0; t < m_SGNT; t++)
                {
                    int tx = t % m_SGTX, ty = t/m_SGTX;
                    int nmin = lev[(size_t)(t)];
                    if(tx > 0) nmin = std::min(nmin,lev[(size_t)(t - 1)]);
                    if(tx < m_SGTX - 1) nmin = std::min(nmin,lev[(size_t)(t + 1)]);
                    if(ty > 0) nmin = std::min(nmin,lev[(size_t)(t - m_SGTX)]);
                    if(ty < TY - 1) nmin = std::min(nmin,lev[(size_t)(t + m_SGTX)]);
                    if(lev[(size_t)(t)] > 2 * nmin)
                    {
                        lev[(size_t)(t)] = 2 * nmin;
                        changed = true;
                    }
                }
            }
            why = std::to_string(nstream) + " tiles with streams, " + std::to_string(nrough) + " rough (towns, walls), " + std::to_string(nforced) + " with sources or channels";
        }

        //the blocks: 16 x 16 cells, a tile of level N has (Nbase/N)^2 of them
        std::vector<uint32_t> bt((size_t)(m_SGNT) * 4,0);
        std::vector<uint32_t> blocks;
        size_t gpos = 0;
        std::vector<size_t> szoff, sfoff;
        for(int t = 0; t < m_SGNT; t++)
        {
            int N = lev[(size_t)(t)];
            int bps = Nbase/N;
            bt[(size_t)(t) * 4] = (uint32_t)(N);
            bt[(size_t)(t) * 4 + 1] = (uint32_t)(blocks.size()/4);
            bt[(size_t)(t) * 4 + 2] = (uint32_t)(bps);
            for(int by = 0; by < bps; by++)
            {
                for(int bx = 0; bx < bps; bx++)
                {
                    size_t sz = (size_t)(256) * (N > 16? 4 * K : 2 * N * N);
                    size_t sf = (size_t)(256) * 4 * N;
                    blocks.push_back((uint32_t)(t));
                    blocks.push_back((uint32_t)(bx) | ((uint32_t)(by) << 16));
                    blocks.push_back((uint32_t)(gpos));
                    blocks.push_back((uint32_t)(gpos + sz));
                    gpos += sz + sf;
                }
            }
        }
        m_NB = (int)(blocks.size()/4);
        m_NC = m_NB * 256;
        std::vector<float> g(gpos,BIG);
        //the cell of a pixel (host version of CellAt), and the first pixel and level of a cell
        auto cell_at = [&](int fx, int fy, int & N) -> int
        {
            if(fx < 0 || fy < 0 || fx >= m_Cols || fy >= m_Rows) return -1;
            int tx = fx/F, ty = fy/F;
            size_t t = (size_t)(ty) * m_SGTX + tx;
            N = (int)(bt[t * 4]);
            int bps = (int)(bt[t * 4 + 2]);
            int lx = (fx - tx * F)/N, ly = (fy - ty * F)/N;
            int b = (int)(bt[t * 4 + 1]) + (ly/16) * bps + lx/16;
            return b * 256 + (ly % 16) * 16 + lx % 16;
        };
        auto cell_info = [&](int ci, int & N, int & fx0, int & fy0, size_t & szb, size_t & sfb)
        {
            int b = ci/256, local = ci % 256;
            size_t t = blocks[(size_t)(b) * 4];
            N = (int)(bt[t * 4]);
            int tx = (int)(t) % m_SGTX, ty = (int)(t)/m_SGTX;
            int bx = (int)(blocks[(size_t)(b) * 4 + 1] & 0xffffu), by = (int)(blocks[(size_t)(b) * 4 + 1] >> 16);
            fx0 = tx * F + (bx * 16 + local % 16) * N;
            fy0 = ty * F + (by * 16 + local/16) * N;
            szb = blocks[(size_t)(b) * 4 + 2] + (size_t)(local) * (N > 16? 4 * K : 2 * N * N);
            sfb = blocks[(size_t)(b) * 4 + 3] + (size_t)(local) * 4 * N;
        };

        //per cell: static values, slope of the terrain and its bumps, and the spill heights of its pixels
        std::vector<float> st((size_t)(m_NC) * 4,0.0f), sm((size_t)(m_NC) * 4,0.0f);
        std::vector<char> valid((size_t)(m_NC),0);
        std::vector<float> spill((size_t)(m_Rows) * m_Cols,BIG);
        for(int ci = 0; ci < m_NC; ci++)
        {
            int N, fx0, fy0;
            size_t szb, sfb;
            cell_info(ci,N,fx0,fy0,szb,sfb);
            int m = N * N;
            double n = 0.0, rain = 0.0, src = 0.0;
            float zmin = BIG;
            double sx = 0, sy = 0, sz = 0, sxx = 0, syy = 0, sxz = 0, syz = 0, sxy = 0; int cnt = 0;
            for(int k = 0; k < m; k++)
            {
                int r = fy0 + k/N, c = fx0 + k % N;
                float z = zf(r,c);
                if(z >= BIG) continue;
                zmin = std::min(zmin,z);
                n += val(S.MAN,r,c);
                rain += val(S.RAIN,r,c);
                src += val(S.SRC,r,c);
                double x = ((k % N) + 0.5)/N - 0.5, y = ((k/N) + 0.5)/N - 0.5;
                sx += x; sy += y; sz += z; sxx += x * x; syy += y * y; sxy += x * y; sxz += x * z; syz += y * z; cnt++;
            }
            if(cnt == 0)
            {
                st[(size_t)(ci) * 4] = -3.0e38f;
                continue;
            }
            valid[(size_t)(ci)] = 1;
            st[(size_t)(ci) * 4] = zmin;
            st[(size_t)(ci) * 4 + 1] = (float)(n/cnt);
            st[(size_t)(ci) * 4 + 2] = (float)(rain/m);
            st[(size_t)(ci) * 4 + 3] = (float)(src/m);
            double gx = 0.0, gy = 0.0;
            if(cnt >= 3)
            {
                double mx = sx/cnt, my = sy/cnt, mz = sz/cnt;
                double cxx = sxx/cnt - mx * mx, cyy = syy/cnt - my * my, cxy = sxy/cnt - mx * my, cxz = sxz/cnt - mx * mz, cyz = syz/cnt - my * mz;
                double det = cxx * cyy - cxy * cxy;
                if(std::fabs(det) > 1e-12)
                {
                    gx = (cxz * cyy - cyz * cxy)/det;
                    gy = (cyz * cxx - cxz * cxy)/det;
                }
            }
            double rmin = 1e30, rmax = -1e30;
            for(int k = 0; k < m; k++)
            {
                int r = fy0 + k/N, c = fx0 + k % N;
                float z = zf(r,c);
                if(z >= BIG) continue;
                double res = z - (gx * (((k % N) + 0.5)/N - 0.5) + gy * (((k/N) + 0.5)/N - 0.5));
                rmin = std::min(rmin,res);
                rmax = std::max(rmax,res);
            }
            sm[(size_t)(ci) * 4 + 1] = (float)(gx);
            sm[(size_t)(ci) * 4 + 2] = (float)(gy);
            sm[(size_t)(ci) * 4 + 3] = (float)(std::max(0.0,rmax - rmin));
            //spill heights (cells up to 16 x 16 pixels; the large cells are where nothing happens): the lowest height on
            //a path from the main pool to the pixel; the main pool is, of the lowest pixel of the cell and of each
            //quarter, the one that reaches the most pixels at a low height
            if(N == 1 || N > 16)
            {
                for(int k = 0; k < m; k++)
                {
                    int r = fy0 + k/N, c = fx0 + k % N;
                    if(r < m_Rows && c < m_Cols) spill[(size_t)(r) * m_Cols + c] = zf(r,c);
                }
                continue;
            }
            std::vector<int> cand;
            for(int qd = 0; qd < 5; qd++)
            {
                int lowq = -1;
                for(int k = 0; k < m; k++)
                {
                    int kr = k/N, kc = k % N;
                    if(qd > 0 && ((kr < N/2) != ((qd - 1)/2 == 0) || (kc < N/2) != ((qd - 1) % 2 == 0))) continue;
                    float z = zf(fy0 + kr,fx0 + kc);
                    if(z < BIG && (lowq < 0 || z < zf(fy0 + lowq/N,fx0 + lowq % N))) lowq = k;
                }
                if(lowq >= 0 && std::find(cand.begin(),cand.end(),lowq) == cand.end()) cand.push_back(lowq);
            }
            std::vector<float> best((size_t)(m)), keep;
            double best_score = 1e300;
            for(int seed : cand)
            {
                std::fill(best.begin(),best.end(),BIG);
                std::priority_queue<std::pair<float,int>,std::vector<std::pair<float,int>>,std::greater<std::pair<float,int>>> q;
                best[(size_t)(seed)] = zf(fy0 + seed/N,fx0 + seed % N);
                q.push({best[(size_t)(seed)],seed});
                while(!q.empty())
                {
                    std::pair<float,int> e = q.top();
                    q.pop();
                    if(e.first > best[(size_t)(e.second)]) continue;
                    int kr = e.second/N, kc = e.second % N;
                    const int nr[4] = {0,0,1,-1}, nc[4] = {1,-1,0,0};
                    for(int d = 0; d < 4; d++)
                    {
                        int r2 = kr + nr[d], c2 = kc + nc[d];
                        if(r2 < 0 || c2 < 0 || r2 >= N || c2 >= N) continue;
                        float z = zf(fy0 + r2,fx0 + c2);
                        if(z >= BIG) continue;
                        float v = std::max(e.first,z);
                        int j = r2 * N + c2;
                        if(v < best[(size_t)(j)])
                        {
                            best[(size_t)(j)] = v;
                            q.push({v,j});
                        }
                    }
                }
                double score = 0.0;
                for(int k = 0; k < m; k++)
                {
                    float z = zf(fy0 + k/N,fx0 + k % N);
                    if(z < BIG && best[(size_t)(k)] < BIG) score += (double)(best[(size_t)(k)] - z);
                }
                if(score < best_score)
                {
                    best_score = score;
                    keep = best;
                }
            }
            for(int k = 0; k < m; k++)
            {
                int r = fy0 + k/N, c = fx0 + k % N;
                if(r < m_Rows && c < m_Cols && zf(r,c) < BIG) spill[(size_t)(r) * m_Cols + c] = std::max(zf(r,c),keep[(size_t)(k)]);
            }
        }

        //the storage of every cell: pairs of spill height and elevation sorted (up to 16 x 16 pixels), or a table of
        //levels (level, volume per area, conveyance, wet fraction) at the quantiles of the pixel heights
        for(int ci = 0; ci < m_NC; ci++)
        {
            if(!valid[(size_t)(ci)]) continue;
            int N, fx0, fy0;
            size_t szb, sfb;
            cell_info(ci,N,fx0,fy0,szb,sfb);
            int m = N * N;
            std::vector<std::pair<float,float>> sp;
            for(int k = 0; k < m; k++)
            {
                int r = fy0 + k/N, c = fx0 + k % N;
                float z = zf(r,c);
                if(z >= BIG) continue;
                sp.push_back({spill[(size_t)(r) * m_Cols + c],z});
            }
            std::sort(sp.begin(),sp.end());
            if(N <= 16)
            {
                for(size_t k = 0; k < sp.size(); k++)
                {
                    g[szb + 2 * k] = sp[k].first;
                    g[szb + 2 * k + 1] = sp[k].second;
                }
                continue;
            }
            float prev = -BIG;
            for(int k = 0; k < K; k++)
            {
                size_t q = (size_t)((double)(k) * (sp.size() - 1)/(K - 1));
                float eta = std::max(sp[q].first,prev + 1e-4f);
                prev = eta;
                double vol = 0.0, conv = 0.0;
                int wet = 0;
                for(const auto & p : sp)
                {
                    if(p.first <= eta && eta > p.second)
                    {
                        vol += eta - p.second;
                        conv += std::pow(eta - p.second,5.0/3.0);
                        wet++;
                    }
                }
                g[szb + 4 * k] = eta;
                g[szb + 4 * k + 1] = (float)(vol/m);
                g[szb + 4 * k + 2] = (float)(conv/m);
                g[szb + 4 * k + 3] = (float)(wet)/(float)(m);
            }
        }

        //the sills of the faces: per pixel along the face the higher of the two pixels across it, a ridge just behind a
        //pixel (cells of 4 x 4 pixels and more), and the spill heights of both pixels; a missing pixel blocks when the
        //cell on the other side is there, at the edge of the model the own pixel counts. The same for both cells.
        auto band = [&](int r0, int c0, int dr, int dc, int Nc) -> float
        {
            float z0 = zf(r0,c0);
            if(z0 >= BIG) return BIG;
            float mz = z0;
            if(Nc >= 4)
            {
                float z1 = zf(r0 + dr,c0 + dc), z2 = zf(r0 + 2 * dr,c0 + 2 * dc);
                if(z1 < BIG && z2 < BIG && z1 > z0 && z1 > z2) mz = z1;
            }
            return mz;
        };
        auto spl = [&](int r, int c) -> float
        {
            if(r < 0 || c < 0 || r >= m_Rows || c >= m_Cols) return -BIG;
            float v = spill[(size_t)(r) * m_Cols + c];
            return v < BIG? v : -BIG;
        };
        auto sill = [&](int rs, int cs, int drs, int dcs, int Ns, int ro, int co, int dro, int dco) -> float
        {
            int No = 1;
            int co_cell = cell_at(co,ro,No);
            bool other = co_cell >= 0 && valid[(size_t)(co_cell)];
            float zs = band(rs,cs,drs,dcs,Ns);
            if(zs >= BIG) return BIG;
            float zo = other? band(ro,co,dro,dco,No) : BIG;
            float s = zo >= BIG? (other? BIG : zs) : std::max(zs,zo);
            if(s >= BIG) return s;
            s = std::max(s,spl(rs,cs));
            if(other) s = std::max(s,spl(ro,co));
            return s;
        };
        for(int ci = 0; ci < m_NC; ci++)
        {
            if(!valid[(size_t)(ci)]) continue;
            int N, fx0, fy0;
            size_t szb, sfb;
            cell_info(ci,N,fx0,fy0,szb,sfb);
            for(int k = 0; k < N; k++)
            {
                //east, west, south, north
                g[sfb + k] = sill(fy0 + k,fx0 + N - 1,0,-1,N,fy0 + k,fx0 + N,0,1);
                g[sfb + N + k] = sill(fy0 + k,fx0,0,1,N,fy0 + k,fx0 - 1,0,-1);
                g[sfb + 2 * N + k] = sill(fy0 + N - 1,fx0 + k,-1,0,N,fy0 + N,fx0 + k,1,0);
                g[sfb + 3 * N + k] = sill(fy0,fx0 + k,1,0,N,fy0 - 1,fx0 + k,-1,0);
            }
        }

        //the spill heights on the pixel grid (the fourth value of its static data, the inflow, is not used by the
        //subgrid solver: the inflow is in the cells)
        {
            std::vector<float> fs((size_t)(m_N) * 4);
            for(int r = 0; r < m_Rows; r++)
            {
                for(int c = 0; c < m_Cols; c++)
                {
                    size_t i = (size_t)(r) * m_Cols + c;
                    float z = DEM->data[r][c];
                    bool mv = pcr::isMV(z);
                    fs[i * 4] = mv? -3.0e38f : z;
                    fs[i * 4 + 1] = val(S.MAN,r,c);
                    fs[i * 4 + 2] = val(S.RAIN,r,c);
                    fs[i * 4 + 3] = mv? 0.0f : (spill[i] < BIG? spill[i] : z);
                }
            }
            Write(m_Static,0,fs.size() * 4,fs.data());
        }

        //the buffers
        bt.insert(bt.end(),blocks.begin(),blocks.end());
        m_SGStatic = Buffer(st.size() * 4,st.data());
        m_SGState = Buffer((size_t)(m_NC) * 2 * 16,nullptr);
        m_SGG = Buffer(g.size() * 4,g.data());
        m_SGSum = Buffer(sm.size() * 4,sm.data());
        m_SGBT = Buffer(bt.size() * 4,bt.data());
        m_SGList = Buffer((size_t)(m_NB) * 2 * 4,nullptr);
        m_SGStamp = Buffer((size_t)(m_NB) * 4,nullptr);
        m_SGFR = Buffer((size_t)(m_NC) * 4 * 16,nullptr);
        //levels: the finest steps every sub-step, level l every 2^l sub-steps with 2^l times the time step
        int lmax = 0;
        while((Nmin << (lmax + 1)) <= Nbase) lmax++;
        SetI(KFinish,"u_lmax",lmax);
        if(m_NB > m_NT)
        {
            //the outflow of every block
            m_Dev->DestroyBuffer(m_Part);
            m_Part = Buffer((size_t)(m_NB) * 4 * 8,nullptr);
        }
        SetI(KReduce,"u_ntiles",std::max(m_NT,m_NB));
        for(Kernel k : {KSGStep,KSGFine,KSGMark,KSGActivate})
        {
            SetI(k,"u_ntiles",m_NB);
            SetI(k,"u_n",m_NC);
            SetF(k,"u_dx",m_Dx);
            SetI(k,"u_F",F);
            SetI(k,"u_TX",m_SGTX);
            SetI(k,"u_ntt",m_SGNT);
            SetI(k,"u_fcols",m_Cols);
            SetI(k,"u_frows",m_Rows);
            SetI(k,"u_fn",m_N);
            SetI(k,"u_nmin",Nmin);
            SetI(k,"u_lts",0);
        }
        SetI(KOutputs,"u_all",1);
        //the cells from the pixel state, then the pixels from the cells (water at one level per cell)
        BindFine();
        SetI(KSGFine,"u_mode",2);
        Dispatch(KSGFine,(uint32_t)(m_NB));
        SetI(KSGFine,"u_mode",0);
        Dispatch(KSGFine,(uint32_t)(m_NB));

        //what it became
        std::map<int,int> count;
        for(int t = 0; t < m_SGNT; t++) count[lev[(size_t)(t)]]++;
        std::string levels;
        for(const auto & kv : count)
        {
            levels += (levels.empty()? "" : ", ") + std::to_string(kv.second) + " x " + std::to_string(kv.first) + "x" + std::to_string(kv.first);
        }
        int nvalid = 0;
        for(char v : valid) nvalid += v;
        double mb = ((double)(m_NC) * 64.0 + (double)(g.size()) * 4.0)/(1024.0 * 1024.0);
        m_Log += "Subgrid: base " + std::to_string(Nbase) + "x" + std::to_string(Nbase) + (Nmin < Nbase? ", finest " + std::to_string(Nmin) + "x" + std::to_string(Nmin) : std::string()) + ", tiles of " + std::to_string((int)(F * dxp + 0.5)) + " m: " + levels + "; " + std::to_string(nvalid) + " cells for " + std::to_string(m_N) + " pixels, " + std::to_string((int)(mb + 0.5)) + " MB more\n";
        if(!why.empty())
        {
            m_Log += "Finer tiles: " + why + "\n";
        }
        if(Nbase >= 64)
        {
            m_Log += "Warning: cells of " + std::to_string(Nbase) + " x " + std::to_string(Nbase) + " pixels where nothing refines them: flow paths and small barriers there are coarse\n";
        }
    }

    void BindFine()
    {
        Bind(0,m_SGStatic); Bind(1,m_SGState); Bind(2,m_CtrlB); Bind(3,m_SGG); Bind(4,m_State); Bind(5,m_SGSum); Bind(6,m_Static); Bind(7,m_SGBT);
    }

public:

    bool Init(FF_FULLFLOODT & S, const FFGpuOptions & opt, std::string & err)
    {
        m_Load = std::clamp(opt.load,0.1,1.0);
        m_SliceMs = std::clamp(opt.slice_ms,1.0,100.0);
        std::string why = CanRun(S);
        if(!why.empty())
        {
            err = "GPU solver: " + why;
            return false;
        }
        //the GPU: OpenGL 4.3 where it has compute shaders, else WebGPU (fhcompute_devices.h; FH_COMPUTE=opengl|webgpu)
        m_Dev = fhcompute::MakeDevice(fhcompute::Api::Auto,err);
        if(!m_Dev)
        {
            err = "GPU solver: " + err;
            return false;
        }
        Acquire();
        if(m_Dev->GetApi() == fhcompute::Api::OpenGL)
        {
            m_Info = FFGpuQueryContext();
        }else
        {
            const fhcompute::Info & di = m_Dev->GetInfo();
            m_Info = FFGpuContextInfo();
            m_Info.renderer = di.device;
            m_Info.version = di.api;
            m_Info.compute = true;
            m_Info.max_ssbo_mb = (int)(di.max_buffer_bytes >> 20);
            m_FloatCtrl = true;
        }
        if(!m_Info.compute)
        {
            err = "The GPU (" + m_Info.renderer + ", OpenGL " + m_Info.version + ") has no compute shaders (OpenGL 4.3 is needed)";
            Release();
            return false;
        }
        m_Log = m_FloatCtrl? "GPU: " + m_Info.renderer + " through " + m_Info.version + "\n" : FFGpuReport(FFGpuListDevices(),&m_Info);
        int req = FFGpuRequestedDevice();
        if(req >= 0)
        {
            std::vector<FFGpuDeviceInfo> devs = FFGpuListDevices();
            if(req < (int)(devs.size()))
            {
                std::string want = devs[req].vendor;
                std::string have = m_Info.vendor + " " + m_Info.renderer;
                std::transform(want.begin(),want.end(),want.begin(),::tolower);
                std::transform(have.begin(),have.end(),have.begin(),::tolower);
                if(have.find(want) == std::string::npos)
                {
                    m_Log += "Warning: GPU " + std::to_string(req) + " (" + devs[req].name + ") was asked, OpenGL uses " + m_Info.renderer + "\n";
                }
            }
        }

        //kernels: the GLSL of OpenGL, or its WGSL for WebGPU (ffgpu_wgsl.h, made by tools/gpu/make_wgsl.py, single precision)
        const bool ex = opt.exact && !m_FloatCtrl;
        if(opt.exact && m_FloatCtrl)
        {
            m_Log += "Note: WebGPU has no double precision, the exact terms (-gpuexact) are computed in single precision\n";
        }
        if(m_Dev->GetApi() == fhcompute::Api::OpenGL)
        {
            std::string srcs[KCount] = {ffgpu::KernelStep(ex),ffgpu::KernelMark(ex),ffgpu::KernelFinish(ex),ffgpu::KernelActivate(ex),ffgpu::KernelArgs(ex),
                                        ffgpu::KernelOutputs(ex),ffgpu::KernelReduce(ex),ffgpu::KernelCulverts(ex),ffgpu::KernelDrains(ex),ffgpu::KernelReservoirs(ex),
                                        ffgpu::KernelGather(ex),ffgpu::KernelChanSet(ex),ffgpu::KernelChanOutputs(ex),
                                        ffgpu::KernelSetDt(ex),ffgpu::KernelStepSdt(ex),ffgpu::KernelCopySdt(ex),ffgpu::KernelResetTimes(ex),
                                        ffgpu::KernelSGStep(ex),ffgpu::KernelSGFine(ex),ffgpu::KernelSGMark(ex),ffgpu::KernelSGActivate(ex)};
            for(int k = 0; k < KCount; k++)
            {
                fhcompute::KernelSource src;
                src.label = "GPU solver kernel " + std::to_string(k);
                src.glsl = srcs[k];
                m_Prog[k] = m_Dev->CreateKernel(src,err);
                if(m_Prog[k] == 0)
                {
                    Release();
                    return false;
                }
            }
        }else
        {
#if FH_HAS_WEBGPU
            static_assert(sizeof(ffgpu::kWgslKernels) / sizeof(ffgpu::kWgslKernels[0]) == KCount,"ffgpu_wgsl.h has a kernel per FFGpuFlood::Kernel");
            for(int k = 0; k < KCount; k++)
            {
                const ffgpu::WgslKernel & wk = ffgpu::kWgslKernels[k];
                fhcompute::KernelSource src;
                src.label = std::string("GPU solver kernel ") + wk.name;
                src.wgsl = ffgpu::WgslSource(wk);
                src.params_binding = wk.params_binding;
                std::stringstream ps(wk.params);
                std::string t;
                while(std::getline(ps,t,','))
                {
                    size_t c = t.find(':');
                    if(c == std::string::npos) continue;
                    fhcompute::Param p;
                    p.name = t.substr(0,c);
                    p.type = t[c + 1] == 'i'? fhcompute::Param::Type::Int : (t[c + 1] == 'u'? fhcompute::Param::Type::UInt : fhcompute::Param::Type::Float);
                    src.params.push_back(p);
                }
                m_Prog[k] = m_Dev->CreateKernel(src,err);
                if(m_Prog[k] == 0)
                {
                    Release();
                    return false;
                }
            }
#else
            err = "GPU solver: this build has no WebGPU";
            Release();
            return false;
#endif
        }

        //the grid
        GeoMapf * DEM = S.DEM;
        m_Rows = DEM->nrRows();
        m_Cols = DEM->nrCols();
        m_N = m_Rows * m_Cols;
        m_TX = (m_Cols + 15)/16;
        m_TY = (m_Rows + 15)/16;
        m_NT = m_TX * m_TY;
        //the cell size of the finest level as the CPU solver derives it (27 dx, divided by 3 for every level)
        float d = (float)(27.0 * DEM->cellSizeX());
        for(int l = 0; l < 3; l++)
        {
            d = (float)(d/3.0);
        }
        m_Dx = d;
        m_Dxs = (float)(std::fabs(DEM->cellSizeX()));
        m_DxOut = (float)(DEM->cellSizeX());

        //memory
        double need_mb = ((double)(m_N) * (16.0 + 32.0 + 16.0 + 8.0 + (S.do_sdt? 128.0 : 0.0)) + (double)(m_NT) * (4.0 * 3.0 + 24.0))/(1024.0 * 1024.0);
        m_Log += "Grid " + std::to_string(m_Cols) + " x " + std::to_string(m_Rows) + " (" + std::to_string(m_NT) + " tiles), GPU memory " + std::to_string((int)(need_mb + 0.5)) + " MB\n";
        double largest_mb = (double)(m_N) * 32.0/(1024.0 * 1024.0);
        if(m_Info.max_ssbo_mb > 0 && largest_mb > (double)(m_Info.max_ssbo_mb))
        {
            err = "The grid is too large for one storage buffer of this GPU (" + std::to_string((int)(largest_mb)) + " MB, at most " + std::to_string(m_Info.max_ssbo_mb) + " MB), use tiles for large areas";
            Release();
            return false;
        }
        if(m_Info.memory_free_mb > 0.0 && need_mb > 0.95 * m_Info.memory_free_mb)
        {
            err = "The model needs " + std::to_string((int)(need_mb)) + " MB on the GPU, " + std::to_string((int)(m_Info.memory_free_mb)) + " MB is free (use tiles for large areas)";
            Release();
            return false;
        }

        //inputs: elevation (missing values marked), roughness, rain (mm/h) and discharge sources (mm/h)
        std::vector<float> st((size_t)(m_N) * 4);
        std::vector<float> w((size_t)(m_N) * 8,0.0f);
        std::vector<float> oa((size_t)(m_N) * 4,0.0f);
        std::vector<float> ob((size_t)(m_N) * 2,0.0f);
        double storage0 = 0.0;
        m_SumRain = 0.0;
        m_SumSrc = 0.0;
        auto val = [](GeoMapf * m, int r, int c)
        {
            if(m == nullptr) return 0.0f;
            float v = m->data[r][c];
            return (pcr::isMV(v) || !std::isfinite(v))? 0.0f : v;
        };
        for(int r = 0; r < m_Rows; r++)
        {
            for(int c = 0; c < m_Cols; c++)
            {
                size_t i = (size_t)(r) * m_Cols + c;
                float z = DEM->data[r][c];
                bool mv = pcr::isMV(z);
                st[i * 4] = mv? -3.0e38f : z;
                st[i * 4 + 1] = val(S.MAN,r,c);
                st[i * 4 + 2] = val(S.RAIN,r,c);
                st[i * 4 + 3] = val(S.SRC,r,c);
                if(mv)
                {
                    continue;
                }
                m_SumRain += S.RAIN != nullptr && !pcr::isMV(S.RAIN->data[r][c])? (double)(S.RAIN->data[r][c]) : 0.0;
                m_SumSrc += S.SRC != nullptr && !pcr::isMV(S.SRC->data[r][c])? (double)(S.SRC->data[r][c]) : 0.0;
                float h, vx, vy;
                CascadeState(S,r,c,h,vx,vy);
                w[i * 4] = h; w[i * 4 + 1] = vx; w[i * 4 + 2] = vy;
                size_t j = ((size_t)(m_N) + i) * 4;
                w[j] = h; w[j + 1] = vx; w[j + 2] = vy;
                storage0 += (double)(h) * (double)(m_Dx) * (double)(m_Dx);
                oa[i * 4] = val(S.WHMax,r,c);
                oa[i * 4 + 1] = val(S.VMax,r,c);
                oa[i * 4 + 2] = val(S.VXAtMax,r,c);
                oa[i * 4 + 3] = val(S.VYAtMax,r,c);
                ob[i * 2] = val(S.QMax,r,c);
                ob[i * 2 + 1] = val(S.ArrivalTime,r,c);
            }
        }
        m_Static = Buffer(st.size() * sizeof(float),st.data());
        m_State = Buffer(w.size() * sizeof(float),w.data());
        m_OutA = Buffer(oa.size() * sizeof(float),oa.data());
        m_OutB = Buffer(ob.size() * sizeof(float),ob.data());
        st.clear(); st.shrink_to_fit();
        w.clear(); w.shrink_to_fit();
        m_C = FFGpuCtrl();
        m_CtrlB = Buffer(sizeof(FFGpuCtrl),nullptr);
        WriteCtrl();
        m_List = Buffer((size_t)(m_NT) * 2 * 4,nullptr);
        m_Tile = Buffer((size_t)(m_NT) * 4,nullptr);
        uint32_t args[4] = {0,1,1,0};
        m_Args = Buffer(sizeof(args),args);
        m_Part = Buffer((size_t)(m_NT) * 4 * 8,nullptr);
        //local timestepping, as the model is set up (the CPU solver with do_sdt)
        //(it skips the tiles that are ahead in time; it only saves work on large areas where a few cells limit the
        //timestep, and costs two extra passes per sub-step, so it is an option)
        //the subgrid solver: off with 1, otherwise the base level (0: automatic) and the levels per tile
        m_SG = opt.subgrid == 1 || m_Rows < 8 || m_Cols < 8? 1 : 2;
        m_Sdt = S.do_sdt && opt.local_timestep && m_SG <= 1;
        if(m_Sdt)
        {
            m_Aux = Buffer((size_t)(m_N) * 2 * 16,nullptr);
            m_AuxN = Buffer((size_t)(m_N) * 2 * 16,nullptr);
            m_Flux = Buffer((size_t)(m_N) * 4 * 16,nullptr);
            m_TT = Buffer((size_t)(m_NT) * 4,nullptr);
            m_Log += "Local timestepping: every cell steps with its own timestep\n";
        }else
        {
            m_Aux = Buffer(16,nullptr);
            m_TT = Buffer((size_t)(m_NT) * 4,nullptr);
        }

        //culverts: the inlet and outlet zones (finest cells within the zone radius, sorted, without missing values)
        std::vector<float> cv;
        std::vector<int> zone, zpix;
        if(S.do_culverts)
        {
            auto zone_cells = [&](int r0, int c0, int rad)
            {
                for(int dr = -rad; dr <= rad; dr++)
                {
                    for(int dc = -rad; dc <= rad; dc++)
                    {
                        if(dr * dr + dc * dc > rad * rad) continue;
                        int r = r0 + dr, c = c0 + dc;
                        if(r < 0 || c < 0 || r >= m_Rows || c >= m_Cols || pcr::isMV(DEM->data[r][c])) continue;
                        zpix.push_back(r * m_Cols + c);
                    }
                }
            };
            for(size_t k = 0; k < S.CULVERT_Q.size(); k++)
            {
                cv.push_back(S.CULVERT_Q[k]);
                cv.push_back(S.CULVERT_FRAC[k]);
                zone.push_back((int)(zpix.size()));
                zone_cells(S.CULVERT_RSI[k],S.CULVERT_CSI[k],FF_CULVERT_ZONE_IN);
                zone.push_back((int)(zpix.size()));
                zone.push_back((int)(zpix.size()));
                zone_cells(S.CULVERT_RT[k],S.CULVERT_CT[k],FF_CULVERT_ZONE_OUT);
                zone.push_back((int)(zpix.size()));
            }
        }
        m_NCulv = (int)(cv.size()/2);
        std::vector<float> co((size_t)(m_NCulv) * 2,0.0f);
        for(int k = 0; k < m_NCulv; k++)
        {
            if(k < (int)(S.CULVERT_QTOT.size())) co[k * 2] = S.CULVERT_QTOT[k];
            if(k < (int)(S.CULVERT_QMAXMODEL.size())) co[k * 2 + 1] = S.CULVERT_QMAXMODEL[k];
        }
        m_Culv = Buffer(cv.size() * 4,cv.data());
        m_Zone = Buffer(zone.size() * 4,zone.data());
        m_ZPix = Buffer(zpix.size() * 4,zpix.data());
        m_CulvOut = Buffer(co.size() * 4,co.data());

        //storm water drainage: the cells with a capacity
        std::vector<int> sidx;
        std::vector<float> scap, stot;
        if(S.do_stormdrains && S.SDC != nullptr)
        {
            for(int r = 0; r < m_Rows; r++)
            {
                for(int c = 0; c < m_Cols; c++)
                {
                    float cap = S.SDC->data[r][c];
                    if(pcr::isMV(cap) || !(cap > 0.0f) || pcr::isMV(DEM->data[r][c])) continue;
                    sidx.push_back(r * m_Cols + c);
                    scap.push_back(cap);
                    stot.push_back(S.SDCTOT != nullptr? val(S.SDCTOT,r,c) : 0.0f);
                }
            }
        }
        m_NSdc = (int)(sidx.size());
        m_NDrainGroups = (m_NSdc + 255)/256;
        m_SIdx = Buffer(sidx.size() * 4,sidx.data());
        m_SCap = Buffer(scap.size() * 4,scap.data());
        m_STot = Buffer(stot.size() * 4,stot.data());
        m_Drain = Buffer((size_t)(std::max(1,m_NDrainGroups)) * 8,nullptr);

        //reservoirs: the cells of every reservoir (sorted, unique, without missing values)
        std::vector<float> rv;
        std::vector<int> roff, rpix;
        if(S.do_reservoirs)
        {
            size_t nres = std::min(S.reservoircvols.size(),S.reservoirpixels.size());
            for(size_t k = 0; k < nres; k++)
            {
                rv.push_back(S.reservoirvols[k]);
                rv.push_back(S.reservoircvols[k]);
                rv.push_back(k < S.reservoirpassvols.size()? S.reservoirpassvols[k] : 0.0f);
                rv.push_back(k < S.reservoirinflow.size()? S.reservoirinflow[k] : 0.0f);
                roff.push_back((int)(rpix.size()));
                std::vector<int> px = S.reservoirpixels[k];
                std::sort(px.begin(),px.end());
                px.erase(std::unique(px.begin(),px.end()),px.end());
                for(int p : px)
                {
                    if(p >= 0 && p < m_N && !pcr::isMV(DEM->data[p/m_Cols][p % m_Cols]))
                    {
                        rpix.push_back(p);
                    }
                }
            }
        }
        m_NRes = (int)(rv.size()/4);
        roff.push_back((int)(rpix.size()));
        m_Res = Buffer(rv.size() * 4,rv.data());
        m_ROff = Buffer(roff.size() * 4,roff.data());
        m_RPix = Buffer(rpix.size() * 4,rpix.data());

        //channels: the channel cells and their cells of the elevation model (as the exchange of flow_1D2DKinematic with
        //full refinement), and the cells with channel depth for the outputs
        m_Channels = S.do_channels && S.R3CHANNELLDD != nullptr && S.R3CHANNELW != nullptr && S.R3CHANNELD != nullptr && S.R3CHANNELH != nullptr;
        if(m_Channels)
        {
            GeoMapf * LDD = S.R3CHANNELLDD;
            for(int r = 0; r < LDD->nrRows(); r++)
            {
                for(int c = 0; c < LDD->nrCols(); c++)
                {
                    if(pcr::isMV(LDD->data[r][c]) || !(S.R3CHANNELW->data[r][c] > 1e-12f) || !(S.R3CHANNELD->data[r][c] > 1e-12f))
                    {
                        continue;
                    }
                    ChanCell cc;
                    cc.r = r;
                    cc.c = c;
                    cc.first = (int)(m_ChanPix.size());
                    for(int r2 = 0; r2 < 3; r2++)
                    {
                        for(int c2 = 0; c2 < 3; c2++)
                        {
                            int r1 = r * 3 + r2, c1 = c * 3 + c2;
                            if(r1 < m_Rows && c1 < m_Cols && !pcr::isMV(DEM->data[r1][c1]))
                            {
                                m_ChanPix.push_back(r1 * m_Cols + c1);
                            }
                        }
                    }
                    cc.n = (int)(m_ChanPix.size()) - cc.first;
                    m_Chan.push_back(cc);
                }
            }
            if(S.CHANNELD != nullptr && S.R3CHANNELD != nullptr)
            {
                for(int r = 0; r < m_Rows; r++)
                {
                    for(int c = 0; c < m_Cols; c++)
                    {
                        int ri = r/3, ci = c/3;
                        if(pcr::isMV(DEM->data[r][c]) || ri >= S.R3CHANNELD->nrRows() || ci >= S.R3CHANNELD->nrCols())
                        {
                            continue;
                        }
                        float d = S.CHANNELD->data[r][c];
                        if(pcr::isMV(d) || !(d > 0.0f))
                        {
                            continue;
                        }
                        m_ChanOutPix.push_back(r * m_Cols + c);
                        m_ChanOutFrac.push_back(std::min(1.0f,d/std::max(1e-12f,S.R3CHANNELD->data[ri][ci])));
                    }
                }
            }
            m_ChanVal.assign(m_ChanPix.size(),0.0f);
            m_ChanOutVal.assign(m_ChanOutPix.size() * 2,0.0f);
            m_CIdx = Buffer(m_ChanPix.size() * 4,m_ChanPix.data());
            m_CVal = Buffer(m_ChanPix.size() * 4,nullptr);
            m_COIdx = Buffer(m_ChanOutPix.size() * 4,m_ChanOutPix.data());
            m_COVal = Buffer(m_ChanOutVal.size() * 4,nullptr);
            m_CH = Buffer((size_t)(m_N) * 8,nullptr);
            m_Log += "Channels: " + std::to_string(m_Chan.size()) + " channel cells (routed on the CPU, " + std::to_string(m_ChanPix.size()) + " cells exchanged per step)\n";
            //the water in the channels at the start is part of the storage
            storage0 += ChannelVolume(S);
        }else
        {
            m_CH = Buffer(16,nullptr);
        }

        //constants
        SetAll("u_cols",m_Cols);
        SetAll("u_rows",m_Rows);
        SetAll("u_tx",m_TX);
        SetAll("u_ntiles",m_NT);
        SetAll("u_n",m_N);
        SetAllF("u_dx",m_Dx);
        SetAllF("u_dxs",m_Dxs);
        SetAll("u_ocean",S.do_ocean? 1 : 0);
        SetAllF("u_oceanlevel",S.ocean_level);
        SetAllF("u_kin",S.kinematic_frac);
        SetAllF("u_atthr",S.at_threshold);
        SetI(KCulverts,"u_nculv",m_NCulv);
        SetI(KDrains,"u_nsdc",m_NSdc);
        SetI(KReduce,"u_ndrain",m_NDrainGroups);
        SetAll("u_haschan",m_Channels? 1 : 0);
        SetAll("u_lts",m_Sdt? 1 : 0);
        SetI(KOutputs,"u_all",0);
        if(m_SG > 1)
        {
            SetupSubgrid(S,opt);
        }

        if(!S.mb_init)
        {
            S.mb_storage0 = storage0;
            S.mb_storage_prev = storage0;
            S.mb_init = true;
        }
        std::string gerr;
        if(m_Dev->TakeError(gerr))
        {
            err = gerr + " while setting up the GPU solver (out of GPU memory?)";
            Release();
            return false;
        }
        m_Ready = true;
        Release();
        return true;
    }

    // one outer timestep of length _dt (as do_algo_fullflood_step_onstate)
    bool Step(FF_FULLFLOODT & S, double _dt, double courant, double dt_min, std::string & err)
    {
        if(!m_Ready)
        {
            err = "The GPU solver is not set up";
            return false;
        }
        auto t0 = std::chrono::steady_clock::now();
        Acquire();
        if(dt_min < 0.0)
        {
            dt_min = 1.0 * ((float)(S.DEM->cellSizeX()))/10.0;
        }
        //the minimum timestep of the model goes with the cell size: the coarse cells of the subgrid solver
        if(m_SG > 1)
        {
            dt_min = dt_min * (double)(m_SGMin);
        }
        //rain and discharge sources (as the CPU step)
        float rain_fac = (S.time_sec/3600.0) < S.duration? 1.0f : 0.0f;
        float src_fac = 1.0f;
        if(S.src_ramp_time > 0.0)
        {
            src_fac = (float)(std::min(1.0,(S.time_sec + 0.5 * _dt)/S.src_ramp_time));
        }
        if(!S.src_continuous)
        {
            src_fac = src_fac * rain_fac;
        }
        SetAllF("u_rainfac",rain_fac);
        SetAllF("u_srcfac",src_fac);

        //the control block of this outer step
        m_C.t = 0.0;
        m_C.t_end = _dt;
        m_C.dt = 0.0;
        m_C.dtlast = 1e6;
        m_C.dtmin = dt_min;
        m_C.courant = courant;
        m_C.time_sec = S.time_sec + _dt;
        m_C.stat_dtmin = 1e6;
        m_C.stat_dtmax = 0.0;
        m_C.stat_out = m_C.stat_storage = m_C.stat_qedge = m_C.stat_drain = m_C.stat_cells = 0.0;
        float big = 3.0e38f;
        std::memcpy(&m_C.dtbits,&big,4);
        m_C.done = 0;
        m_C.sub = 0;
        m_C.pending = 0;
        m_C.iters = 0;
        m_C.count0 = 0;
        m_C.count1 = 0;
        WriteCtrl();
        Clear(m_Part);
        if(m_Sdt)
        {
            //the local time of all cells and tiles starts at 0 (as the CPU solver resets FlowT at an outer step)
            Clear(m_TT);
            Bind(5,m_Aux);
            Dispatch(KResetTimes,(uint32_t)((m_N + 255)/256));
        }
        Barrier();

        //channels (exchange with the cells along them and routing on the CPU), before the structures as on the CPU
        if(m_Channels)
        {
            Channels(S,_dt);
        }

        //structures (culverts, storm water drainage, reservoirs), before the flow as on the CPU
        if((S.do_culverts || S.do_reservoirs || S.do_stormdrains) && _dt > 0.0)
        {
            if(m_NCulv > 0)
            {
                Bind(0,m_Static); Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_Culv); Bind(4,m_Zone); Bind(5,m_ZPix); Bind(6,m_CulvOut);
                SetF(KCulverts,"u_sdt",(float)(_dt));
                Dispatch(KCulverts,1);
            }
            if(m_NSdc > 0)
            {
                Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_SIdx); Bind(4,m_SCap); Bind(5,m_STot); Bind(6,m_Drain);
                SetF(KDrains,"u_sdt",(float)(_dt));
                Dispatch(KDrains,(uint32_t)(m_NDrainGroups));
            }
            if(m_NRes > 0)
            {
                Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_Res); Bind(4,m_ROff); Bind(5,m_RPix);
                SetF(KReservoirs,"u_sdt",(float)(_dt));
                Dispatch(KReservoirs,(uint32_t)(m_NRes));
            }
        }

        //subgrid: what the channels and structures changed on the fine grid goes into the coarse cells
        const bool sg = m_SG > 1;
        if(sg && (m_Channels || ((S.do_culverts || S.do_reservoirs || S.do_stormdrains) && _dt > 0.0)))
        {
            BindFine();
            SetI(KSGFine,"u_mode",1);
            Dispatch(KSGFine,(uint32_t)(m_NB));
        }

        //active tiles, the timestep of the state, the first sub-step
        const Kernel kact = sg? KSGActivate : KActivate;
        const Kernel kmark = sg? KSGMark : KMark;
        const uint32_t bstat = sg? m_SGStatic : m_Static;
        const uint32_t bstate = sg? m_SGState : m_State;
        const uint32_t blist = sg? m_SGList : m_List;
        const uint32_t bstamp = sg? m_SGStamp : m_Tile;
        Bind(0,bstat); Bind(1,bstate); Bind(2,m_CtrlB); Bind(3,blist); Bind(4,bstamp);
        Dispatch(kact,(uint32_t)(sg? m_NB : m_NT));
        Bind(5,m_Args);
        Dispatch(KArgs,1);
        SetI(kmark,"u_mode",0);
        if(sg)
        {
            Bind(4,m_SGStamp); Bind(5,m_SGG); Bind(6,m_SGBT);
        }else
        {
            Bind(4,m_Tile); Bind(5,m_Aux); Bind(6,m_TT);
        }
        DispatchIndirect(kmark);
        Bind(5,m_Args);
        Dispatch(KFinish,1);
        SetI(kmark,"u_mode",1);

        //the sub-steps, in batches, without transfers until the outer step is done; with a load below 1 the batches are
        //slices of a few milliseconds, each followed by a pause (the read of the control block waits for the GPU, so the
        //time of a slice is the time the GPU worked), which leaves the GPU to the interface for the rest of the time
        int batch = std::max(4,m_LastIters + 2);
        const bool throttle = m_Load < 0.999;
        if(throttle && m_SliceIters > 0)
        {
            batch = std::min(batch,m_SliceIters);
        }
        int total = 0;
        auto t_slice = std::chrono::steady_clock::now();
        while(true)
        {
            for(int k = 0; k < batch; k++)
            {
                if(sg)
                {
                    //the coarse cells, with the storage and conveyance of their fine cells
                    Bind(0,m_SGStatic); Bind(1,m_SGState); Bind(2,m_CtrlB); Bind(3,m_SGList); Bind(4,m_Part); Bind(5,m_SGG); Bind(6,m_SGBT); Bind(7,m_SGFR);
                    DispatchIndirect(KSGStep);
                    Bind(4,m_SGStamp);
                    DispatchIndirect(KSGMark);
                }else if(m_Sdt)
                {
                    //which cells step (FFLeafSetDT), mass and momentum, copy of the new values (FFLeafCopy)
                    Bind(0,m_Static); Bind(2,m_CtrlB); Bind(3,m_List); Bind(4,m_Part); Bind(5,m_Aux); Bind(6,m_TT);
                    DispatchIndirect(KSetDt);
                    Bind(1,m_State); Bind(6,m_AuxN); Bind(7,m_Flux);
                    DispatchIndirect(KStepSdt);
                    Bind(7,m_TT);
                    DispatchIndirect(KCopySdt);
                    Bind(4,m_Tile); Bind(6,m_TT);
                    DispatchIndirect(KMark);
                }else
                {
                    Bind(4,m_Part);
                    DispatchIndirect(KStep);
                    Bind(4,m_Tile); Bind(5,m_Aux); Bind(6,m_TT);
                    DispatchIndirect(KMark);
                }
                Bind(5,m_Args);
                Dispatch(KFinish,1);
            }
            total += batch;
            uint32_t done = 0;
            done = ReadCtrlDone();
            if(throttle)
            {
                double busy = std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now() - t_slice).count();
                //(the sub-steps per slice, from this batch)
                if(busy > 0.05)
                {
                    int fit = std::max(1,(int)(batch * m_SliceMs/busy));
                    m_SliceIters = m_SliceIters <= 0? fit : std::max(1,(m_SliceIters + fit)/2);
                }
                double pause = std::min(50.0,busy * (1.0 - m_Load)/m_Load);
                if(pause > 0.2)
                {
                    //(the context is let go during the pause, so the interface has the GPU to itself)
                    m_Dev->Flush();
                    std::this_thread::sleep_for(std::chrono::microseconds((long long)(pause * 1000.0)));
                }
                t_slice = std::chrono::steady_clock::now();
            }
            if(done != 0)
            {
                break;
            }
            if(total > 10000000)
            {
                err = "The GPU solver did not finish the timestep";
                Release();
                return false;
            }
            batch = std::max(8,batch/2);
            if(throttle && m_SliceIters > 0)
            {
                batch = std::max(1,std::min(batch,m_SliceIters));
            }
        }

        //outputs and the sums of the mass balance (with the water of the channels)
        if(m_Channels)
        {
            ChannelOutputs(S);
        }
        if(sg)
        {
            //the fine grid from the coarse cells (depth at the level of the cell, velocity by the conveyance of the fine
            //cells), then the outputs of all fine tiles
            BindFine();
            SetI(KSGFine,"u_mode",0);
            Dispatch(KSGFine,(uint32_t)(m_NB));
        }
        Bind(0,m_Static); Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_List); Bind(4,m_Part); Bind(6,m_OutA); Bind(7,m_OutB);
        if(sg)
        {
            Bind(5,m_CH);
            Dispatch(KOutputs,(uint32_t)(m_NT));
        }else
        {
            Bind(5,m_Args);
            Dispatch(KArgs,1);
            Bind(5,m_CH);
            DispatchIndirect(KOutputs);
        }
        if(m_Channels && !m_ChanOutPix.empty())
        {
            Bind(1,m_State); Bind(2,m_CtrlB); Bind(3,m_COIdx); Bind(5,m_CH); Bind(6,m_OutA); Bind(7,m_OutB);
            SetI(KChanOutputs,"u_count",(int)(m_ChanOutPix.size()));
            Dispatch(KChanOutputs,(uint32_t)((m_ChanOutPix.size() + 255)/256));
        }
        Bind(2,m_CtrlB); Bind(4,m_Part); Bind(5,m_Drain);
        SetI(KReduce,"u_ndrain",(S.do_stormdrains && m_NSdc > 0)? m_NDrainGroups : 0);
        Dispatch(KReduce,1);
        ReadCtrl();
        double v_res = 0.0;
        if(m_NRes > 0)
        {
            std::vector<float> rv((size_t)(m_NRes) * 4);
            Read(m_Res,0,rv.size() * 4,rv.data());
            for(int k = 0; k < m_NRes; k++)
            {
                v_res += rv[k * 4 + 1];
            }
        }
        std::string gerr;
        bool failed = m_Dev->TakeError(gerr);
        Release();
        if(failed)
        {
            err = gerr + " in the GPU solver";
            return false;
        }
        m_LastIters = (int)(m_C.iters);

        //the model state and the mass balance (as the CPU step)
        S.time_sec += _dt;
        S.step = S.step + 1;
        //outflow of the channels at their outlets
        double q_chan_out = 0.0;
        if(m_Channels)
        {
            for(const ChanCell & cc : m_Chan)
            {
                //(only where the channels leave the model: at the edge; at an end inside it the water stays)
                if(FHChannelLeavesModel(S.R3CHANNELLDD,cc.r,cc.c))
                {
                    q_chan_out += S.R3CHANNELQN->data[cc.r][cc.c];
                }
            }
        }
        S.qout = (float)(m_C.stat_qedge + q_chan_out);
        float dxo = m_DxOut;
        double step_in = (rain_fac * m_SumRain + src_fac * m_SumSrc)/3600000.0 * _dt * dxo * dxo;
        S.rain_total += step_in;
        S.drain_step = m_C.stat_drain;
        S.drain_total += m_C.stat_drain;
        double step_out = m_C.stat_out + q_chan_out * _dt + S.drain_step;
        S.mb_in += step_in;
        S.mb_out += step_out;
        double storage = m_C.stat_storage + v_res + (m_Channels? ChannelVolume(S) : 0.0);
        double mb_err = 100.0 * (S.mb_in - (storage - S.mb_storage0) - S.mb_out)/std::max(1e-9,S.mb_in);
        double dsdt = 100.0 * (storage - S.mb_storage_prev)/std::max(1e-9,step_in);
        S.mb_storage_prev = storage;
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        m_Seconds += secs;
        double active = m_C.iters > 0? 100.0 * m_C.stat_cells/((double)(m_C.iters) * (double)(sg? m_NB : m_NT) * 256.0) : 0.0;
        char line[512];
        std::snprintf(line,sizeof(line),"[ffgpu] %5d %8.3f h  sub-steps %5u  dt %.4f-%.4f s  active %5.1f%%  storage %.4g m3  in %.4g out %.4g m3/s  dS %.1f%%  mb %.3f%%  %.0f ms",
                      S.step,S.time_sec/3600.0,m_C.iters,m_C.stat_dtmin,m_C.stat_dtmax,active,storage,step_in/std::max(1e-9,_dt),step_out/std::max(1e-9,_dt),dsdt,mb_err,secs * 1000.0);
        m_Log = line;
        return true;
    }

    // the results into the return arrays of the state (state: water height, velocity, discharge; peaks: maxima and
    // arrival time) and into its maps
    void Download(FF_FULLFLOODT & S, bool state, bool peaks)
    {
        if(!m_Ready)
        {
            return;
        }
        Acquire();
        GeoMapf * DEM = S.DEM;
        float dx = m_DxOut;
        if(state)
        {
            std::vector<float> w((size_t)(m_N) * 4);
            Read(m_State,(size_t)(m_C.parity) * m_N * 16,w.size() * 4,w.data());
            for(int r = 0; r < m_Rows; r++)
            {
                for(int c = 0; c < m_Cols; c++)
                {
                    size_t i = (size_t)(r) * m_Cols + c;
                    if(pcr::isMV(DEM->data[r][c]))
                    {
                        if(S.ret != nullptr) pcr::setMV(S.ret[i]);
                        continue;
                    }
                    float h = w[i * 4], vx = w[i * 4 + 1], vy = w[i * 4 + 2];
                    if(S.ret != nullptr) S.ret[i] = h;
                    if(S.retvx != nullptr) S.retvx[i] = vx;
                    if(S.retvy != nullptr) S.retvy[i] = vy;
                    if(S.retq != nullptr) S.retq[i] = h * dx * std::sqrt(vx * vx + vy * vy);
                }
            }
            //the water of the channels, as in the output loop of the CPU step
            for(size_t k = 0; k < m_ChanOutPix.size(); k++)
            {
                size_t i = (size_t)(m_ChanOutPix[k]);
                if(S.ret != nullptr) S.ret[i] += m_ChanOutVal[k * 2];
                if(S.retq != nullptr) S.retq[i] += m_ChanOutVal[k * 2 + 1];
            }
        }
        if(peaks)
        {
            std::vector<float> oa((size_t)(m_N) * 4), ob((size_t)(m_N) * 2);
            Read(m_OutA,0,oa.size() * 4,oa.data());
            Read(m_OutB,0,ob.size() * 4,ob.data());
            for(int r = 0; r < m_Rows; r++)
            {
                for(int c = 0; c < m_Cols; c++)
                {
                    size_t i = (size_t)(r) * m_Cols + c;
                    if(pcr::isMV(DEM->data[r][c]))
                    {
                        continue;
                    }
                    if(S.WHMax != nullptr) S.WHMax->data[r][c] = oa[i * 4];
                    if(S.VMax != nullptr) S.VMax->data[r][c] = oa[i * 4 + 1];
                    if(S.VXAtMax != nullptr) S.VXAtMax->data[r][c] = oa[i * 4 + 2];
                    if(S.VYAtMax != nullptr) S.VYAtMax->data[r][c] = oa[i * 4 + 3];
                    if(S.QMax != nullptr) S.QMax->data[r][c] = ob[i * 2];
                    if(S.ArrivalTime != nullptr) S.ArrivalTime->data[r][c] = ob[i * 2 + 1];
                    if(S.ret_hmax != nullptr) S.ret_hmax[i] = oa[i * 4];
                    if(S.ret_vmax != nullptr) S.ret_vmax[i] = oa[i * 4 + 1];
                    if(S.ret_vxmax != nullptr) S.ret_vxmax[i] = oa[i * 4 + 2];
                    if(S.ret_vymax != nullptr) S.ret_vymax[i] = oa[i * 4 + 3];
                    if(S.ret_qmax != nullptr) S.ret_qmax[i] = ob[i * 2];
                    if(S.ret_at != nullptr) S.ret_at[i] = ob[i * 2 + 1];
                }
            }
            if(S.QCHMax != nullptr && S.CHANNELD != nullptr)
            {
                for(size_t k = 0; k < m_ChanOutPix.size(); k++)
                {
                    int p = m_ChanOutPix[k];
                    int r = p/m_Cols, c = p % m_Cols;
                    S.QCHMax->data[r][c] = std::max(S.QCHMax->data[r][c],S.CHANNELD->data[r][c] * m_ChanOutFrac[k]);
                }
            }
        }
        Release();
    }

    // culvert and reservoir results and the storm water drainage totals into the state
    void DownloadStructures(FF_FULLFLOODT & S)
    {
        if(!m_Ready)
        {
            return;
        }
        Acquire();
        if(m_NCulv > 0)
        {
            std::vector<float> co((size_t)(m_NCulv) * 2);
            Read(m_CulvOut,0,co.size() * 4,co.data());
            for(int k = 0; k < m_NCulv; k++)
            {
                if(k < (int)(S.CULVERT_QTOT.size())) S.CULVERT_QTOT[k] = co[k * 2];
                if(k < (int)(S.CULVERT_QMAXMODEL.size())) S.CULVERT_QMAXMODEL[k] = co[k * 2 + 1];
            }
        }
        if(m_NRes > 0)
        {
            std::vector<float> rv((size_t)(m_NRes) * 4);
            Read(m_Res,0,rv.size() * 4,rv.data());
            for(int k = 0; k < m_NRes; k++)
            {
                if(k < (int)(S.reservoircvols.size())) S.reservoircvols[k] = rv[k * 4 + 1];
                if(k < (int)(S.reservoirinflow.size())) S.reservoirinflow[k] = rv[k * 4 + 3];
            }
        }
        if(m_NSdc > 0 && S.SDCTOT != nullptr)
        {
            std::vector<int> idx((size_t)(m_NSdc));
            std::vector<float> tot((size_t)(m_NSdc));
            Read(m_SIdx,0,idx.size() * 4,idx.data());
            Read(m_STot,0,tot.size() * 4,tot.data());
            for(int k = 0; k < m_NSdc; k++)
            {
                S.SDCTOT->data[idx[k]/m_Cols][idx[k] % m_Cols] = tot[k];
            }
        }
        Release();
    }
};

#endif // FF_HAS_FULLFLOOD_GPU
#endif // FFGPU_SOLVER_H
