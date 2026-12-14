#ifndef FHKERNEL_H
#define FHKERNEL_H

/*
 * Kernel: cell by cell expressions on maps, on the GPU (an OpenGL compute shader made from the expression) or, when
 * there is no GPU, on all cores of the CPU (the expression evaluated on rows of cells at a time).
 *
 *  Kernel("out = dem > 100 && !(water > 0) ? 1 : 0", {dem, water}, "dem, water")
 *  Kernel("h = max(h + 0.25 * (h[1,0] + h[-1,0] + h[0,1] + h[0,-1] - 4 * h), 0)", {h}, "h", "iterations=100")
 *
 * The language:
 *  - statements "name = expression" separated by ; or new lines; the outputs are the maps that are assigned (an input
 *    map that is assigned is updated, a new name is a new map); Kernel returns out, or the last assigned map
 *  - numbers, + - * / % ^ (power), < <= > >= == != (1 or 0), && || !, c ? a : b, ( )
 *  - a map at a neighbour: name[dx,dy] (dx: columns to the right, dy: rows down), at the edges the nearest cell
 *  - x, y (the center of the cell in the coordinates of the maps), col, row, cellsize, iter (0, 1, ...), mv (missing)
 *  - functions: abs sqrt exp log log10 sin cos tan asin acos atan atan2 sinh cosh tanh floor ceil round sign min max
 *    pow clamp hypot if(c,a,b) ismv(v) fill(v,d) (d where v is missing)
 *  - missing values are NaN in the expression; a result that is not a number is missing
 * Options: iterations=N (neighbours read the values of the previous iteration), gpu=auto|on|off, and name=value for
 * other constants.
 */

#include <string>
#include <vector>
#include <map>
#include <memory>
#include <cmath>
#include <thread>
#include <atomic>
#include <functional>
#include <sstream>
#include <algorithm>
#include <cctype>
#include <cstring>
#include <mutex>
#include <limits>
#include "../geospatial/map/map.h"

struct FHKernelResult
{
    std::vector<std::string> names;      // the assigned maps, in the order of their first assignment
    std::vector<GeoMapf *> maps;
    std::string last;                    // the map of the last statement
    std::string device;                  // GPU or CPU
    std::string error;
    std::string warning;
};

// runs a kernel; maps and names: the input maps; options: iterations=, gpu=auto|on|off, other name=value constants
FHKernelResult FHRunKernel(const std::string & code, const std::vector<const GeoMapf *> & maps, const std::vector<std::string> & names,
                           const std::map<std::string,std::string> & options, const std::function<bool()> & cancelled = nullptr);

// where kernels run: "GPU", or "CPU (the reason)"
std::string FHKernelDevice();

namespace fhcompute { class Device; }

// runs work of its own on the GPU of the kernels (the same device, made once, locked while f runs): f(device, err)
// returns false with err when it cannot; false with err also when there is no GPU
bool FHWithGpu(const std::function<bool(fhcompute::Device &, std::string &)> & f, std::string & err);
// the same for gpu = "auto" of the dynamic models: a software GPU (llvmpipe, lavapipe, SwiftShader, the Microsoft basic
// renderer) runs the kernels on the CPU, slower than the CPU solvers themselves, so it is skipped (err says so)
bool FHWithFastGpu(const std::function<bool(fhcompute::Device &, std::string &)> & f, std::string & err);
bool FHIsSoftwareGpu(const std::string & device_name);

#endif // FHKERNEL_H
