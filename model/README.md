# model: the hazard models

One folder per model, each with a main function that takes maps and parameters and returns maps, without any
interface: `fastflood` (steady state floods), `fullflood` (dynamic floods, CPU and the GPU solver in
`fullflood_gpu`), `fastslide`, `fastwind` (terrain and building following layers, multigrid), `fastheat`,
`fasthail`, `fastdrought`, `fastcoast`, `fasterosion`, `fastnoise`, `fastwildfire`, `fastrisk`.
`fastmodeldata/` and `inputprepare/` gather and prepare inputs (elevation, land use, soils, rainfall);
`floodmodelcalls.h` calls the flood models with downloaded data; `simulation.h` runs models step by step for the live
simulations of the application (with history).

Models are made available as tools (`common/registry/toolregistry.h`), as command-line programs (`app/`) and as script
functions, from the same code. Calibrations and the scientific background are in `documentation/`.
