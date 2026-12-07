# algorithms

Raster algorithms used by the models, tools and scripts: hydrology (drain directions, accumulation, catchments,
filling), terrain (slope, filters, DTM filtering), resampling and warping, rasterizing, statistics of maps
(`rasteralgorithms/`), filters (`filter/`) and soil physics (`soil/`). Functions take and return `GeoMapf`; large loops
use OpenMP.
