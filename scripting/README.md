# scripting: the scripting language

AngelScript (`external/angelscript`) with the library of FastHazard.

- `scriptengine.*`, `scriptmanager.*`: the engine and the registration of the library; scripts compile and run on
  threads of their own (`scriptthread.h`).
- `scriptpreprocessor.h`: file names as values (`slope.tif = Slope(dem.tif);`), includes.
- `extensions/`: the library by subject: maps and map algebra (`scriptmap.h`, `scriptgeoalgorithms.h`), vectors
  (`scriptvector.*`), tables, statistics and matrices (`scriptstats.*`), 3D fields (`scriptfield3d.*`: the `Field3D`
  type, NetCDF/HDF5/Zarr/COG import and export, voxelizing, interpolation, slices and transects), files and IO, the
  data catalog and tools (`scriptregistry.h`), models, the web, threads.
- Every function is registered with a description, which the help and the agent use.

Notes for script writers: arrays have methods with a capital letter (`InsertLast`, `Resize`, `Find`, `SortAsc`);
`length()` gives the size. `Assert(condition, message)` stops a script with an error (tests).
