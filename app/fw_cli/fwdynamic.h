#ifndef FWDYNAMIC_H
#define FWDYNAMIC_H

// fastwind -dynamic: the steady RANS solver (model/fastwind/rans) instead of the fast solver, for one wind (a boundary
// condition, a scenario or a forecast hour): the wind over the terrain and around the buildings with k-epsilon
// turbulence. It writes the same outputs as the fast solver (-vxyzout, -vtotout, -gout, -pout at the layers).

#include "fwmodelinput.h"
#include "../../model/fastwind/rans/fwransmaps.h"
#include "cl/clargparser.h"
#if FF_HAS_FULLFLOOD_GPU || FH_HAS_WEBGPU
#include "../../common/gpu/fhcompute_devices.h"
#include <cctype>
#endif

inline int FWCallDynamic(ArgParser & parser, FWInputs & input)
{
    if(!input.DEM) { FF::coutE << "[FastWind] -dynamic: no elevation model" << std::endl; return -1; }
    if(!input.VX || !input.VY) { FF::coutE << "[FastWind] -dynamic: no wind boundary condition (VX/VY)" << std::endl; return -1; }
    //the wind of the boundary condition (turned by -angle as the fast solver does): its mean over the map
    double ca = std::cos(input.angle * M_PI / 180.0), sa = std::sin(input.angle * M_PI / 180.0);
    double sx = 0, sy = 0; long n = 0;
    for(int r = 0; r < input.VX->nrRows(); r++) for(int c = 0; c < input.VX->nrCols(); c++)
    {
        float a = input.VX->data[r][c], b = input.VY->data[r][c];
        if(pcr::isMV(a) || pcr::isMV(b) || !std::isfinite(a) || !std::isfinite(b)) continue;
        sx += a * ca - b * sa; sy += a * sa + b * ca; n++;
    }
    if(n == 0) { FF::coutE << "[FastWind] -dynamic: the boundary condition has no values" << std::endl; return -1; }
    sx /= n; sy /= n;
    fwrans::RansParams P;
    P.speed = std::max(0.5,std::hypot(sx,sy));
    double d = std::atan2(-sx,-sy) * 180.0 / M_PI;      // where the wind comes from (VX east, VY north)
    P.direction = d < 0? d + 360.0 : d;
    P.ref_height = input.ref_wind_height.value_or(10.0f);
    int coarsen = 1;
    if(parser.IsArgSet("dynamic_grid"))
    {
        coarsen = std::max(1,parser.GetValueI("dynamic_grid",0));
        P.max_iterations = std::max(50,parser.GetValueI("dynamic_grid",1));
    }
    FF::coutI << "[FastWind] Dynamic (RANS): " << P.speed << " m/s from " << P.direction << " degrees at " << P.ref_height << " m" << std::endl;
    fwrans::RansOnMaps run;
    //the GPU (builds with one: fastwind_gpu, the app): -dynamic_gpu auto|on|off
    std::string gpu = parser.IsArgSet("dynamic_gpu")? parser.GetValue("dynamic_gpu",0) : std::string("auto");
#if FF_HAS_FULLFLOOD_GPU || FH_HAS_WEBGPU
    std::unique_ptr<fhcompute::Device> dev;
    if(gpu != "off")
    {
        run.gpu = [&](const std::function<bool(fhcompute::Device &, std::string &)> & f, std::string & err)
        {
            if(!dev) dev = fhcompute::MakeDevice(fhcompute::Api::Auto,err);
            if(!dev) return false;
            // auto: not on a software GPU such as llvmpipe, which is slower than the CPU solver
            if(gpu != "on")
            {
                std::string d = dev->GetInfo().device;
                for(char & ch : d) ch = (char)(std::tolower((unsigned char)(ch)));
                for(const char * k : {"llvmpipe","lavapipe","softpipe","swiftshader","software","basic render"})
                    if(d.find(k) != std::string::npos) { err = "only a software GPU (" + dev->GetInfo().device + "), slower than the CPU"; return false; }
            }
            return f(*dev,err);
        };
    }
#endif
    run.gpu_required = gpu == "on";
    auto log = [](const std::string & l) { FF::coutI << "[FastWind] " << l << std::endl; };
    if(!run.Run(input.DEM.get(),input.BH.get(),input.Z0.get(),P,coarsen,nullptr,log))
    {
        FF::coutE << "[FastWind] -dynamic: " << run.error << std::endl;
        return -1;
    }
    FF::coutI << "[FastWind] " << (run.converged? "Converged" : "Not fully converged") << " after " << run.s.iterations << " iterations (residual "
              << run.s.residual << ", divergence " << run.s.MaxDivergence() << ")" << std::endl;
    if(input.layers_z.empty()) input.layers_z = {2.0f, 6.0f, 12.0f, 20.0f, 50.0f, 100.0f, 200.0f, 500.0f};
    input.fw_ret_VX.clear(); input.fw_ret_VY.clear(); input.fw_ret_VZ.clear(); input.fw_ret_GUST.clear(); input.fw_ret_P.clear(); input.fw_ret_V_max.clear();
    for(float h : input.layers_z)
    {
        fwrans::RansOnMaps::Level L = run.At(h);
        std::shared_ptr<GeoMapf> p(L.speed->GetCopy());
        for(int r = 0; r < p->nrRows(); r++) for(int c = 0; c < p->nrCols(); c++)
        {
            float v = p->data[r][c];
            if(!pcr::isMV(v)) p->data[r][c] = 0.5f * 1.225f * v * v;     // dynamic pressure, Pa
        }
        input.fw_ret_VX.push_back(std::shared_ptr<GeoMapf>(L.east.release()));
        input.fw_ret_VY.push_back(std::shared_ptr<GeoMapf>(L.north.release()));
        input.fw_ret_VZ.push_back(std::shared_ptr<GeoMapf>(L.up.release()));
        input.fw_ret_GUST.push_back(std::shared_ptr<GeoMapf>(L.gust.release()));
        input.fw_ret_V_max.push_back(std::shared_ptr<GeoMapf>(L.speed.release()));
        input.fw_ret_P.push_back(p);
    }
    return 0;
}

#endif // FWDYNAMIC_H
