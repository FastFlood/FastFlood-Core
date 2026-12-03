#ifndef FHDISTANCE_H
#define FHDISTANCE_H

/*
 * Jump flooding on the GPU when there is one (else on the CPU), for the tools. The methods of the distance transforms
 * are in griddistance.h; FHJumpFloodGpu (fhkernel.cpp) runs the passes of jump flooding in a compute shader with the
 * GPU context of the kernels.
 */

#include <vector>
#include <string>
#include "../algorithms/rasteralgorithms/griddistance.h"

// jump flooding on the GPU: nearest: per cell the index of the nearest target it knows (-1 none); steps: the steps of
// the passes; false with err when there is no GPU
bool FHJumpFloodGpu(const std::vector<int> & nearest, int rows, int cols, double dx, double dy, const std::vector<int> & steps,
                    std::vector<int> & out, std::string & err);

namespace fhdist
{

// jump flooding; gpu: on the GPU when there is one (device: "GPU", or "CPU" with the reason); nearest: the index
// (r * C + c) of the nearest target of every cell (-1 when there are no targets); returns the distance (1e30 when
// there are no targets)
inline std::vector<float> JumpFlood(const std::vector<char> & target, int R, int C, double dx, double dy, bool gpu,
                                    std::vector<int> & nearest, std::string & device)
{
    size_t N = (size_t)(R) * (size_t)(C);
    nearest.assign(N,-1);
    for(size_t i = 0; i < N; i++) if(target[i]) nearest[i] = (int)(i);
    device = "CPU";
    if(gpu && N < (size_t)(2147483647))
    {
        std::vector<int> out;
        std::string err;
        if(FHJumpFloodGpu(nearest,R,C,dx,dy,griddist::JumpSteps(R,C),out,err))
        {
            nearest.swap(out);
            device = "GPU";
            return griddist::NearestDistance(nearest,R,C,dx,dy);
        }
        device = "CPU (" + err + ")";
    }
    return griddist::JumpFloodCpu(nearest,R,C,dx,dy);
}

} // namespace fhdist

#endif // FHDISTANCE_H
