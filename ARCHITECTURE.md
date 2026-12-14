# Architecture of FastHazard

This describes how the code is organised and the ideas behind it. Read it before a larger change.

## Philosophy

1. **Everything is a script function.** Every action of the interface (opening data, styles, tools, models,
   simulations, projects, the 3D view) is a function of the scripting language. The interface runs a line of script
   for it, which is logged in the console. So every workflow can be repeated, automated, tested (`fh -run`) and used by
   the agent, and there is one implementation for the interface, scripts and tests.
2. **Tools are registered once.** A tool (`common/registry/toolregistry.h`) describes its parameters and runs on a
   context; it appears in the Tools tab with a form, as a script function (`ScriptRegisterTool`), in the help, and in
   the Runs panel when it runs. Models are tools too.
3. **The kernel does not know the interface.** Models (`model/`), algorithms (`algorithms/`, `geospatial/`) and the
   scripting library (`scripting/`) build into the command-line programs without any graphics. The application
   (`visualization/`, `app/fh`) is a layer on top.
4. **Data is in a catalog.** Maps, vectors and tables that are loaded or made are items of the data catalog
   (`common/registry/datacatalog.h`), referred to by name in scripts, tools and layers.
5. **Few dependencies.** GDAL/PROJ, curl, OpenSSL and OpenGL; everything else is header-only and in `external/`.
   New code uses what is there (GDAL for formats and networks, nlohmann json, Dear ImGui).
6. **Documented, readable code.** Every file starts with what it does; the style is in styleguide.md. Help pages are
   data (`data/docs/*.json`) next to the descriptions that functions register themselves.

## Modules

| Folder | What | Depends on |
|--------|------|------------|
| `common/` | definitions, errors, the registries: tools, data catalog, documentation | util |
| `util/` | small helpers: platform (paths, clipboard, console, crash reports, settings), authentication | |
| `math/` | numerics: optimisation, splines, quantiles | |
| `geospatial/` | maps (`GeoMapf`), shapes, projections and coordinate transforms | GDAL, PROJ |
| `io/` | reading and writing rasters, vectors, tables, PMTiles | GDAL |
| `algorithms/` | raster algorithms (hydrology, filters, resampling, statistics), soil physics | geospatial |
| `model/` | the hazard models (`fastflood`, `fullflood`, `fastwind`, ...) and the preparation of their inputs | algorithms |
| `web/` | downloads of datasets and tiles, cloud optimized GeoTIFF | curl |
| `scripting/` | the AngelScript engine, the preprocessor and the script library (maps, vectors, statistics, `Field3D`, ...) | all of the above |
| `app/` | the command-line programs of every model and the main program of the application | |
| `visualization/` | the application: window, map widget, layers, shaders, the interface (`ui/`), its script functions | Dear ImGui, OpenGL |
| `test/` | unit, feature, smoke and application tests | GoogleTest |
| `cmake/`, `tools/` | build helpers, release and documentation tools | |

## The application

- `app/fh/main.cpp` starts the window (`visualization/windowmanager.cpp`, `FFUIWindow`). The map is drawn by the map
  widget (`widgets/mapwidget*.cpp`, layers in `layers/`, shaders in `shaders/`); the interface is drawn after it with
  Dear ImGui by `FHShell` (`ui/fhshell.*`).
- `FHShell` is split over files by subject: `fhshell.cpp` (ribbon, status bar), the panels in parts that share
  `fhpanelsshared.h` (`fhpanels.cpp` drawers, tool list and catalog; `fhpanelsform.cpp` tool forms;
  `fhpanelsreference.cpp` reference and script editor; `fhpanelsruns.cpp` runs, simulation and console;
  `fhpanelsaccount.cpp` account, settings and search; `fhpanelslayers.cpp` layers and attribute table;
  `fhpanelsdata.cpp` datasets, climate, files, projects and custom options), `fhlayertools.cpp` (layer menu, profile, editing), `fhmeasure.cpp` (measuring, shortcuts,
  clipboard), `fhselection.cpp`, `fhservices.cpp`, `fhsimhistory.cpp`, `fhfield3dview.cpp`, `fhagentpanel.cpp`,
  `fhprobe.cpp`, `fhexport.cpp`, `fhhelp.cpp`, `fhadaptation.cpp`.
- Script functions of the interface are in `uiscriptapi.h`. They run on the thread of the script and call into the
  window with `UIInvoke` (`uicommands.h`), which runs a function on the interface thread and waits for it. The window
  fills the hooks of `UIScriptHost` in `setupScriptHost`.
- Commands: `FFUIWindow::Command` runs a line of script through `FHCommandRunner` and logs it in `CommandLog`.
- Projects (`fhproject.cpp`), web services (`fhwebservices.h`), the agent (`fhagent.h`), 3D fields (`fhfield3d.h`) and
  coordinate systems (`ui/fhcrs.h`) keep their logic apart from their panels, so they can be tested without a window.

- Work in the background (downloads, sign in, lookups) runs with `FHRunInBackground` (`common/threading/background.h`):
  a thread per task as before, but an exception is caught and reported instead of ending the program, the tasks are
  counted, and the end of the program stops new ones. Results go back to the window with `UIPost`.

## Shared building blocks

Use these instead of writing another copy:

- **Priority flood** (filling, draining, the order of cells from the outlets up): `algorithms/rasteralgorithms/priorityflood.h`.
- **Distance transforms** (exact, fast sweeping, jump flooding, the nearest target of every cell):
  `algorithms/rasteralgorithms/griddistance.h`; jump flooding on the GPU in `visualization/fhdistance.h`.
- **Numbers from text** without exceptions (options, attributes, settings): `TryParseNumber`, `TryParseWholeNumber`,
  `NumberOr` in `util/textnumber.h`.
- **The data of the hazard models** (land use, soil, the climate extremes and their change, the COG urls, the area of a
  map in longitude and latitude, the reading of scenario, period and quantile): `model/fastmodeldata/`
  (`fastmodeldata.h`, `fastmodelclimate.h`, `fastmodel<hazard>.h`). The command lines, the tools
  (`visualization/fhmodeldatatools.h`, so scripts and Python) use the same functions; the data key is `FHDataToken`
  (`visualization/fhdatatoken.h`).

## Scripts

`scripting/scriptmanager.h` registers the library in the engine. Every extension in `scripting/extensions/` has a
`Register...` function and documents its functions (the help collects them). The preprocessor
(`scriptpreprocessor.h`) turns file names into values. Arrays have methods with a capital letter
(`InsertLast`, `Resize`, `Find`).

## Adding something

- **A tool**: register it in a `Register...Tools` function with its parameters and a description; it is then in the
  interface, in scripts and in the help. Add a test in `test/test_tools.cc` or an application test in `test/app`.
- **A script function**: register it in the extension of its subject with a description; for the interface in
  `uiscriptapi.h` with a hook of `UIScriptHost`.
- **A panel**: a method of `FHShell` in a file of its subject, called from `FHShell::Frame`; actions go through
  `m_Window->Command(...)` so they are scripts as well.
- **Documentation**: the description at registration, and for more (examples, sections) a page in
  `data/docs/functions.json`; then `node tools/docs/embed_docs.mjs`.

## Security and secrets

No secrets are in the repository. The programs need no key to run. `util/keytoken.h` makes the data token of a key:
with the salt of the official builds (`util/authsecrets.h`, given by the private repository FastFlood-Core-Private,
found by CMake as `FH_PRIVATE_DIR`), else by asking the authentication service. The application signs in to the
account (`util/session.h`) and uses its session token.
`tools/release/check_secrets.py` checks the files; `tools/git-hooks/pre-commit` keeps secrets, private files and large
files out of commits.
