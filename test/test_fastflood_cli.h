#ifndef FH_TEST_FASTFLOOD_CLI_H
#define FH_TEST_FASTFLOOD_CLI_H

// the headers of the FastFlood program (app/ff_cli/fastflood_cmd.cpp), in its order, before MainCLIFunc
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <thread>
#include <mutex>
#include <optional>
#include <vector>
#include <string>
#include <filesystem>
#include "util/platform/executablepath.h"
#include "common/defines.h"
#include "common/fferror.h"
#include "external/Eigen/Core"
#include "io/csv.h"
#include "io/ffio.h"
#include "app/climodelinputs.h"
#if FF_HAS_OMP
#include "omp.h"
#endif
#include "json/json.hpp"
#include "map/map.h"
#include "util/stringutil.h"
#include "util/listhelpers.h"
#include "io/iogdal.h"
#include "geospatial/map/algorithms.h"
#include "filter/dtmfilter.h"
#include "shape/shapefile.h"
#include "io/iogdalshape.h"
#include "algorithms/rasteralgorithms/rasterize.h"
#include "algorithms/rasteralgorithms/rasterreduce.h"
#include "web/demdownload.h"
#include "web/glbdownload.h"
#include "web/gendownload.h"
#include "algorithms/rasteralgorithms/precipitationalg.h"
#include "web/download.h"
#include "fastflood/fastflood.h"
#include "fullflood/fullflood.h"
#include "app/ffoptions.h"
#include "io/iorunfile.h"
#include "math/spline.h"
#include "util/auth.h"
#include "app/ffinputprepare.h"
#include "app/clicallmodel.h"
#include "app/ffoutput.h"
#include "proj.h"
#include "app/mainclifunc.h"

#endif // FH_TEST_FASTFLOOD_CLI_H
