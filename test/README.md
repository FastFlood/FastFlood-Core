# Tests

| Label | What | Runs |
|-------|------|------|
| unit | functions and classes (`test_*.cc`, GoogleTest, one program `test_suite`) | `ctest -L unit` |
| feature | larger features with synthetic data: models, tools, scripting, simulations | `ctest -L feature` |
| smoke | every program starts (`-help`) and refuses to run without a key (`_nokey`) | `ctest -L smoke` |
| app | scripts in the application (`test/app/*.as.in`, `fh -run`), with screenshots in `<build>/test_output` | `ctest -L app` (`FH_TEST_APP=ON`, needs a display) |
| key | a model with the data services (needs `FH_TEST_KEY`) | `ctest -L key` |

`cmake --build <build> --target check` runs all, `check_unit`, `check_app`, ... one label.

## Writing tests

- Synthetic data: `test/test_helpers.h` (`FHTestValley`, `FHTestBowl`, `FHTestPolygons`, ...) and the example data in
  `data/examples/data`. Output goes to `FHTestDir(name)`.
- The command-line programs: `FHTestRunCLI` runs the main function of a program in the test.
- Application tests are scripts: `Assert(condition, "message")` stops with exit code 1; `MapScreenshot` keeps an image
  to look at. `@FH_TEST_DATA_DIR@` and `@FH_TEST_APP_OUT@` are filled in by CMake.
- Tests do not use the network; parsers of network answers (web services, the agent, STAC, AWS, S3, forecasts, sensors) are tested with answers in the test.
- `test_analysis.cc`: kernels, parallel helpers, calibration, ensembles, machine learning, class tables, design storms,
  DEM conditioning, visibility, networks, portfolios and the PyTorch data files.
- `test_gis.cc`: the GIS tools (sun and shadows, landforms, flow networks, streams, surfaces, imagery, networks,
  vectors, series of maps) and the classic geoprocessing tools, on synthetic data with known answers.
- `test_filters.cc` (`ImageFilters`): the image functions of `visualization/fhimagefilters.h` (filters, morphology,
  edges, detection of lines, circles and boxes, gap filling, shape from shading, segmentation, the spectral angle
  mapper, bands of files) on small synthetic images with known answers; also streaming in blocks (`fhstream.h`: exact
  results with blend=none, no seams with blend=smooth, bands in and out), `RemoteSensing` (indices, cloud masks, change, flood
  extent, co-registration, time series), `HazardTerrain` (breaching, culverts, landslide susceptibility), `Tables` (CSV,
  spreadsheets, SQL, statistics, attributes), `VectorStyle` (style text, SVG icons) and `Benchmarks` (times of the main
  functions on larger maps, printed).
- App tests `app_imagery` (the image functions and bands of files as in the help) and `app_vectorstyles` (dashes, fill
  patterns, outlines and icons drawn on the map, with a screenshot).
- `test_docimages.cc` (`DocImages`): every function of the scripting language that makes maps or shapes is called by an
  example script on the example data; the script must run, and its inputs and results are drawn
  (`docimage.h`: colour ramps, classes, relief, shapes). Pictures and examples go to
  `<build>/test_output/doc_images`; `FH_DOC_IMAGES=Name,Name` runs only these functions. To put them into the help:
  `node tools/docs/import_doc_images.mjs <build>/test_output/doc_images && node tools/docs/embed_docs.mjs` (pictures in
  `data/docs/images/examples`, a section "Example" in `data/docs/functions.json`). Inputs and values per function are
  in `Overrides()` of the test, for functions that need other inputs than the defaults to show something meaningful.
- PROJ: the tests look for `proj.db` in `FH_PROJ_DATA_DIR`, found by CMake: the PROJ of the system, or `external/dist`
  of FastFlood-Core-Private in an official build. When that copy is from another PROJ version than the one the
  programs link (Linux, macOS), set `PROJ_DATA` to the `proj` folder of that PROJ (for example `/usr/share/proj`), or
  projections fail depending on the order of the tests.
