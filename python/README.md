# FastHazard for Python

The tools, data and maps of FastHazard in Python: maps and shapes that work with numpy, matplotlib, rasterio and
geopandas, every tool of the program by its name (terrain, hydrology, GIS, statistics, the hazard models), the data
sources of FastHazard and catalogs of satellite data, and pictures of maps to save or to show in a notebook.

```python
import fasthazard as fh

dem = fh.read("dem.tif")                         # a Map (any raster GDAL reads); fh.read("roads.gpkg"): Shapes
dem.values                                       # numpy array (float32, missing values NaN); dem.array: no copy
dem.transform, dem.crs, dem.bounds               # rasterio transform, WKT, (west, south, east, north)

slope = fh.tools.Slope(dem=dem)                  # every tool by its id: fh.tools.list("flow"), help(fh.tools.Slope)
fh.plot(slope, cmap="Spectral", relief=dem, title="Slope").save("slope.png")
slope                                            # in Jupyter: a picture

m = fh.from_numpy(array, transform, "EPSG:32631")    # from numpy (or fh.from_rasterio(dataset))
gdf = fh.read("buildings.gpkg").to_geopandas()      # geopandas; fh.from_geopandas(gdf); shapes.__geo_interface__

fh.login()                                           # the FastHazard data and the hazard models (see Credentials)
dem = fh.fetch("elevation", (5.9, 50.8, 6.1, 50.95)) # Copernicus 30 m for an area (lon/lat)
items = fh.stac.search("earth-search", "sentinel-2-l2a", (5.9, 50.8, 6.1, 50.95), "2025-06-01/2025-07-01", max_cloud=20)
red = fh.stac.load(items[0]["key"], "red", (5.9, 50.8, 6.1, 50.95))

soil = fh.tools.ModelSoil(dem=dem)                  # the data of the hazard models for the area of a map: ModelLandUse,
t50 = fh.tools.ExtremeTemperature(dem=dem, return_period=50)  # ModelSoilMoisture, ExtremeWind, WindChange, ExtremeHail, ...

sc = fh.tools.TsunamiScenario(lon=141.0, lat=38.3, return_period=500)            # the earthquake of 500 years
src = fh.tools.TsunamiSource(dem=dem, lon=141.9, lat=38.1, mw=8.8, sea_depth=2000)  # floor_change, sea_surface
t = fh.tools.AutoHazardTsunami(...)                 # FastTsunami for an area (fh.tools.help(fh.tools.AutoHazardTsunami))
loads = fh.tools.StructureLoads(structures=fh.read("levees.geojson"), dem=dem, depth=wh, vx=vx, vy=vy, table="loads.csv")

wind = fh.tools.WindField(dem=dem, buildings=heights, speed=25, angle=45, layers="2,10,50", layer_scales="1,1,3")
# the 3D wind field of FastWind: per layer u_<z>m, v_<z>m, w_<z>m, gust_<z>m, pressure_<z>m

# the building blocks of the hazard models, each on maps of your own
fs = fh.tools.SlopeStability(dem=dem, soil_depth=1.5, cohesion=2, friction=30, saturation=0.8)   # safety, failure_depth
dn = fh.tools.NewmarkDisplacement(dem=dem, safety=fs["safety"], pga=0.3)            # co-seismic: displacement (cm)
run = fh.tools.FlowDebrisFast(dem=dem, solids=fs["failure_depth"])                  # height, velocity, deposit
sd = fh.tools.SoilDepth(dem=dem)                                                    # SeismicAmplification, GreenAndAmpt,
utci = fh.tools.UTCI(temperature_map=ta, tmrt_map=tmrt, wind=2, humidity=50)        # FlowKinematic, PET, FireRiskIndex,
noise = fh.tools.NoiseRayTrace(dem=dem, sources=emission, buildings=heights)        # MeanRadiantTemperature, PoissonSolve
```

Pictures are drawn by FastHazard on the processor, without a window or graphics card, so they also work on servers and
in notebooks. Colours: the gradients of FastHazard (`fh.colormaps()`) or any matplotlib colormap. For matplotlib
figures of your own: `plt.imshow(m.values, extent=m.extent)`.

## Credentials

The data of FastHazard and the hazard models need an account (fastflood.org); open data (STAC catalogs, OpenStreetMap,
the files of others on the web) do not.

```python
fh.login()                          # the first of: FH_KEY (or FASTHAZARD_KEY) in the environment, a key kept with keyring,
                                    # the session remembered on this computer (signed in in the program); else it asks
fh.login(user="me@example.com")     # the account: the password is asked (never shown); remember=True keeps the session
                                    # in the credential store of the system, shared with the program
fh.login(key, remember=True)        # a key, kept with keyring (pip install fasthazard[keyring])
fh.credentials.status()             # signed in, as who, from where: never the key
fh.logout()                         # this session; logout(forget=True) also what is kept on this computer
fh.credentials.copernicus(client_id="...")      # Copernicus Data Space (the secret is asked), for this process
```

- **Servers, CI, containers**: the environment, `FH_KEY` (a secret of the CI, never in the code).
- **Notebooks and scripts others read**: `fh.login()` without the key; it asks, or uses what this computer has.
- **Your own computer**: sign in once in the program, or `fh.login(user=..., remember=True)`: the session is in the
  credential store of the system (Windows Credential Manager, macOS Keychain, the Secret Service on Linux).

The package never prints a key or password, puts it in a repr or an error, or writes it to a file itself.

## Building

The package is an optional target of the main CMake project (`FH_PYTHON`, off by default; it changes nothing else).

```
cmake -S . -B build-py -DCMAKE_BUILD_TYPE=Release -DFH_PYTHON=ON
cmake --build build-py --target fasthazard_core
PYTHONPATH=build-py/python python python/tests/test_fasthazard.py
```

A wheel of this computer: `pip wheel ./python -w dist` (scikit-build-core runs the same CMake). The wheel holds the
module, the libraries it needs (GDAL, PROJ, curl, ...), the data of PROJ, a font, and the programs of the hazard models
(`FH_PYTHON_PROGRAMS`), so it needs nothing else installed.

Wheels for Windows, Linux and macOS: the workflow `python/ci/wheels.yml` (copy it to `.github/workflows/`; run it by hand, or with a tag v*)
builds them for CPython 3.9 to 3.13 in the environments of the packages of the program (MinGW on Windows, Ubuntu 22.04
on Linux: glibc 2.35 and later, Homebrew on macOS 14 and later, Apple silicon), tests every wheel and keeps them as
artifacts (with a tag also in the release). For the data of PROJ the build takes `FH_PYTHON_PROJ_DATA`, else the
environment variable PROJ_DATA, else the PROJ data that CMake found (`FH_PROJ_DATA_DIR`: the system's PROJ, or
`external/dist` of FastFlood-Core-Private in an official build): proj.db must be that of the PROJ library the module uses.

pybind11 (BSD licence) is in `external/pybind11`, headers only.

## Publishing (not yet)

The package is ready to be public, without an upload to a package index yet. `python/ci/wheels.yml` (copy it to
`.github/workflows/`) builds the wheels, then checks them (`python/ci/check_wheels.py`: the version of
`common/version.h`, the metadata, platform tags an index takes, the licence and notices in the wheel, nothing that looks
like a key or the secrets folder; `twine check`) and keeps them with their SHA-256 as the artifact `python-package`;
a tag `v*` also adds them to the release. Wheels only: the source is the whole repository, a source distribution of
`python/` alone can not build.

When it goes public: a project on PyPI with a trusted publisher (GitHub Actions, no token in the repository), and a job
after `check` with `pypa/gh-action-pypi-publish` on the artifact `python-package`, for tags only.
