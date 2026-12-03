# visualization: the application

The window, the map and the interface of FastHazard. See ARCHITECTURE.md for how it fits together.

| Part | Files |
|------|-------|
| window, events, commands, script host | `windowmanager.*`, `graphicsmanager.h`, `commandrunner.h`, `uicommands.h` |
| script functions of the interface | `uiscriptapi.h` (and the registrations at the end of `windowmanager.cpp`) |
| map widget, 3D terrain | `widgets/mapwidget*.cpp`, `fhterrain.h` |
| layers: rasters (streamed), vectors, tiles, PMTiles, images, vector fields | `layers/geo/` |
| shaders | `shaders/` |
| the interface (ribbon, panels, dialogs, editor) | `ui/` (FHShell, Dear ImGui) |
| tools of the application: GIS, hydrology, terrain, statistics, interpolation, rivers | `fhgistools.h`, `fhhydrotools.h`, `fhterraintools.h`, `fhstatstools.h`, `fhinterpolation.h`, `fhrivertools.h` |
| cloud optimized GeoTIFFs (mosaics of any size, compression, overviews, tiling scheme) and PMTiles (vector and raster, zoom ranges per input) | `fhtiletools.h` |
| parallel scripting (ParallelMap, MapStream, ensembles, calibration) and GPU kernels | `fhparallel.h`, `fhkernel.h`, `fhkernel.cpp` |
| machine learning inside the program, and PyTorch through the Python of the computer | `fhml.h`, `fhmltools.h`, `fhtorch.h` (and `data/ml/fh_torch.py`) |
| online data: STAC catalogs, AWS open data, forecasts, live sensors; portfolios of addresses | `fhopendata.h`, `fhsensors.h`, `fhportfolio.h`, `fhopendataapi.h`, `ui/fhopendataui.cpp` |
| class tables, DEM conditioning, design storms, visibility, networks | `fhreclass.h`, `fhdemcondition.h`, `fhdesignstorm.h`, `fhvisibility.h`, `fhnetwork.h` |
| projects | `fhproject.cpp` |
| web services (WMS, WMTS, WFS, OGC API Features, ArcGIS REST) | `fhwebservices.h`, `ui/fhservices.cpp` |
| the agent (Claude, OpenAI, Gemini, Mistral) | `fhagent.h`, `ui/fhagentpanel.cpp` |
| 3D fields | `fhfield3d.h`, `ui/fhfield3dview.cpp` (own OpenGL rendering into a framebuffer) |
| coordinate systems | `ui/fhcrs.h` |
| selection, measuring, shortcuts, clipboard | `ui/fhselection.cpp`, `ui/fhmeasure.cpp`, `ui/fhshortcuts.h`, `../util/platform/fhclipboard.*` |
| simulation history | `ui/fhsimhistory.cpp`, `../model/simulation.h` |
| datasets of FastHazard, climate, stations | `fhdatasources.h`, `fhclimate.h`, `fhstations.h` |

Rules: actions of the interface run as script commands (`m_Window->Command`), so they are logged and repeatable; GL
state changed outside the map (3D field view) is restored before Dear ImGui draws; logic that can be tested without a
window (parsers, project files, the agent protocol) is kept out of the panels.
