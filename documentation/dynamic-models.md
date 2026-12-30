# Dynamic models: multiphase flows, coastal waves, RANS wind and the experimental multi-hazard system

The dynamic models simulate how a flow, a wave or a wind field develops in time or settles to a steady state. They
complement the rapid hazard models (FastFlood, FastSlide, FastWind and the others), which stay unchanged. Every
picture on this page is from a run on the real lidar of the steep island in the example data
(`data/examples/data/island_dem.tif`, 20 m cells). The pictures are made by `test/test_docdynamic.cc`
(`FH_DOC_DYNAMIC=documentation/image/dynamic test_suite --gtest_filter=DocDynamic*`).

| Model | Tool and script function | Command line | Code |
| --- | --- | --- | --- |
| Debris flows, mudflows, rock avalanches | `SimulateDebrisFlow` | | `model/multiphase/` |
| Dynamic landslide runout | `SimulateLandslideDynamic` | | `model/multiphase/` |
| Coastal waves, surge and run-up | `SimulateCoastalWaves` | | `model/multiphase/` |
| Steady wind field (RANS) | `SimulateWindRANS` | `fastwind -dynamic` | `model/fastwind/rans/` |
| Multi-hazard (experimental) | `ExperimentalMultiHazard`, `Experimental::MultiHazard` | | `experimental/multihazard/` |
| Live multi-hazard from scripts (experimental) | `Experimental::SimulationStart`, `...Run`, `...Release`, ... | | `experimental/multihazard/mhtools.cpp` |
| Wind gusts, LES (experimental) | `ExperimentalWindGusts`, `Experimental::WindGusts` | | `experimental/multihazard/mhgusts.h` |

In the application they are under **Models > Live simulations**, next to *Flood live*: the debris flow, landslide runout,
coastal waves and wind field (RANS) as buttons, and the experimental models in the menu with the flask. On a
phone they are on the page *Hazards*. The form of a dynamic model shows *Dynamic, GPU* when it can run on the GPU, and the
experimental ones carry an *Experimental* badge. In the FastWind form, the category *Dynamic mode* switches the model to
the RANS solver (`-dynamic`).

The debris flow, the landslide runout and the coastal waves run **live** from their forms, like *Flood live*: the flow is
on the map while the model runs, with play, pause, a step, a slower speed, the velocity as arrows, the time slider over
what has been computed, and the results as layers when it is done or stopped. The maps to show are chips in the
simulation panel: the flow depth (the water depth and the surface elevation for the coast), the velocity, the peak
depth and the solid fraction. In a script, the tools run to the end as before (`SimulationStart("SimulateDebrisFlow",
...)` runs one live).

Every one has an example script that runs with the example data alone: **Script > Examples > Dynamic models**
(`data/examples/scripts/Dynamic models/`).

The times are for two CPU cores without a GPU; with a GPU, the wind and the flows run several times faster.

| Script | What it does | Time (2 CPU cores) |
| --- | --- | --- |
| 01_debris_flow_island | a debris flow from the head of a valley of the island, with erosion | 30 s |
| 02_landslide_runout_island | the factor of safety of a saturated island, the runout of the cells that fail | 35 s |
| 03_coastal_waves_island | a shelf made around the island, then surge and waves running up its coast | 100 s |
| 04_wind_rans_and_gusts | the RANS wind over the ridges, and the gusts of an LES box nested in it | 15 min |
| 05_multihazard_storm_island | rain, landslides, wind, trees and boulders in one storm | 15 min |
| 06_live_multihazard_scripted | a live model run minute by minute, with a slope released, boulders, a pier, rain and wind changed | 2.5 min |
| 07_mudflow_down_the_valley | a mudflow from an inflow into the valley, against clear water | 3 min |

## The multiphase flow solver

One solver carries clear water, hyperconcentrated flows, debris flows and dense landslides, in the way of the two-phase
model of Pudasaini (2012): water and solids have their own velocity, with a drag between them. Without solids it solves the
shallow water equations. Each cell holds the depth h, the velocity of the mixture (hu and hv), the difference in velocity
between solids and water, the solid volume hs (the solid fraction is α = hs / h) and the pore pressure hr (r is the pore
pressure relative to the bed-normal load).

```latex
\partial_t (\rho h) + \nabla \cdot (\rho h\mathbf{u}) = \rho_b E, \qquad
\partial_t (\rho h\mathbf{u}) + \nabla \cdot (\rho h\mathbf{u}\mathbf{u}) + \cos^4\!\theta\, \nabla \tfrac12 \rho g K h^2 = -\rho g h \cos^2\!\theta\, \nabla z - \boldsymbol{\tau}
```

The two momentum equations of Pudasaini are solved as one for the mixture and one for the difference between the phases. The drag
is equal and opposite, so it is not in the first equation: the mixture keeps its momentum, and its waves and time
step do not depend on the drag.

- **Two velocities.** The slope of the depth and the friction do not act the same on water and solids, and the drag brings
  them back together. Friction and drag are solved together, implicitly. Water can flow on where the solids stop.
  `two_phase = false` gives one velocity. `virtual_mass = true` adds the water that has to speed up with the solids; it changes little.
- **Wave speeds.** They follow from the pressure of the mixture, c² = g h K cos⁴θ, with the bounds of Einfeldt. K is 1 for
  water. Grains hold each other and push sideways with 1 − sin φ of the weight they carry (Jaky).
- **Slopes.** Depth and momentum are along the horizontal, so solids get the cosines above (Hergarten and Robl). Water keeps a level
  surface and has none; from a solid fraction of 0.4 they count in full.
- **Fluxes.** HLLC fluxes carry the solids and the pore pressure on the contact wave. The bed is continuous between
  cells (Kurganov and Petrova), so a steep lidar bed has no stair steps that hold a flow back. Reconstruction is
  second order (MC limiter on the surface and velocities, minmod on the fractions), and time stepping is two-stage
  Heun. Depths stay positive by scaling the fluxes out of each cell.
- **Friction.** The friction is implicit, so it never limits the time step. Water has Manning friction, weighted by the
  fluid fraction. Solids have μ(I) Coulomb friction on the weight that their contacts carry, and slow down with the square
  of their speed over a bed as rough as they are. A flow that friction can hold stops exactly, and a deposit at rest stays at rest.
- **Viscous stresses.** Mud drags on the bed with its yield stress and 3 η u / h, and shears along the flow (all terms of
  Pudasaini 2012, also the one from the gradient of the solid fraction). `viscous = false` leaves the stresses along the flow out.
- **Pore pressure.** At rest it follows from the solid fraction: the water, with its clay and silt, carries part of the grains. A pressure above
  that (`pore_pressure` above 1) leaks away in the time h²/D, with optional dilatancy.
- **Erosion.** `erosion` takes the bed with the stress of the flow above the strength of the bed, divided by the momentum the soil has to get:
  E = c (τ − τ_bed) / (ρ_bed u) (Iverson 2012, Pudasaini and Fischer 2020). A faster flow erodes less at the same stress, so it does not run away. A stress reaches
  0.1 m deep per kPa (Frank and others 2015). With c = 0.1 the rate is a few cm/s, as in the flume of the USGS and at Illgraben. The older growth
  E = k h |u| (`entrainment`, McDougall and Hungr) is there too. It grows without end on a deep bed.
- **Blocks.** Material that is not broken up yet keeps its shape: its strength takes away from the push sideways (Pudasaini and Mergili 2024).
  `broken` is 1 for loose material and 0 for a block. With a `rock_strength` it breaks where the ground bends it upwards with more than that. Each
  part of a block still follows the slope below it, so a block does not turn or bridge a gap.
- **Speed.** Only 16 × 16 tiles that hold material (plus a ring around them) are computed, so a debris flow on a large
  grid costs what its footprint costs.
- **GPU.** The same step, water and solids, runs as compute kernels (OpenGL 4.3 or WebGPU) in single precision (`model/multiphase/mpsolver_gpu.h`),
  with the bed relative to its lowest cell so the depths of a high catchment keep their precision. The tools take
  `gpu = auto|on|off`. With `auto` they use a hardware GPU and otherwise the CPU: a software GPU (llvmpipe, lavapipe,
  SwiftShader, the Microsoft basic renderer) runs the kernels on the CPU, slower than the CPU solvers, so only `on`
  uses one. Tested: a lake at rest stays at rest on the GPU, a debris
  flow with entrainment and an inflow follows the CPU, and so do the drag, the friction of the sources and the open sea. The
  multi-hazard model runs its flow on the GPU when there is no wind, no bodies and no structures, and the rain and the
  slopes on the CPU. The dispersive waves and the wave makers of the coast run on the CPU.

![A debris flow over time on the island](image/dynamic/debris_flow_island.png)

*A 3 m release on the head of a valley (debris flow material, 1 m of erodible bed), every 15 s for its first minute
(it comes to rest within it), with its peak depth and speed; zoomed to where it went. In the tests, 18,000 m³ released grows to 97,000 m³ by entrainment and runs out about 1.2 km in
600 s; the run takes 7 s.*

### What the grains set

You give what the material is made of. The model works out how it behaves (`model/multiphase/mpgrains.h`):

| From | Follows | After |
| --- | --- | --- |
| solid fraction, clay and silt | how much of the weight the water carries at rest | buoyancy in a slurry |
| solid fraction, clay and silt | how many grains touch: none below 20% of coarse grains, all above 40%. Only those rub | contact network |
| size and share of clay and silt | yield stress, 1 / size² | Flatt and Bowen 2006 |
| the same, and the larger grains | viscosity | Krieger and Dougherty 1959, O'Brien and Julien 1988, Chateau and others 2008 |
| grain size | drag between water and solids | Ferguson and Church, Richardson and Zaki, Ergun |
| grain size | a drag on the solids with the square of their speed: the bed is as rough as the grains | law of the wall |
| all sizes | how fast excess pore pressure leaks away: permeability over the viscosity of the muddy water, times the stiffness of the soil | Kozeny and Carman, George and Iverson 2014 |

This is why mud runs further than gravel. In water with much clay, the larger grains float and hardly rub, so a mudflow with a friction angle of 22°
runs on over a slope of a few degrees. Only its yield stress stops it. You can set each of these by hand: `viscosity`, `yield_stress`, `pore_diffusivity`.

Maps can take the place of one value: `solid_fraction_map`, `friction_map`, `cohesion_map`, `grain_size_map`, `fines_map`, `density_map` and
`broken_map`. The properties move with the solids, and mix where flows meet. Runs with maps other than the friction are on the CPU.

### Materials

| Material | Solid fraction | Friction angle (degrees) | Grain size (m) | Clay and silt | Pore pressure (× at rest) |
| --- | --- | --- | --- | --- | --- |
| debris flow | 0.60 | 30 | 0.01 | 10% of 0.02 mm | 1.48, nearly liquefied |
| mudflow | 0.45 | 22 | 0.0005 | 60% of 0.005 mm | 1 |
| granular (dry) | 0.60 | 32 | 0.05 | | 0 |
| rock avalanche | 0.62 | 25 | 0.3 | | 0 |
| landslide (saturated soil) | 0.58 | 28 | 0.002 | 20% of 0.01 mm | 1, with a cohesion of 2 kPa |
| water | 0 | | | | |

### In a script, step by step

`FlowDebris` moves water and solids for a time with the same solver, from maps to maps: the depth and velocity of each, and
the friction angle (radians), grain size and density of the solids. The friction angle moves with the solids. Grain size
and density are one value for the whole flow, the mean of the maps by the amount of solids. FastSlide has its own rapid
runout, `FlowDebrisFast`.

### Source areas

Besides a map of released material and an inflow hydrograph at a point, a debris flow starts from **source areas**:
polygons, drawn on the map in the form (*Draw a source area*) or from a vector file, each with the depth of its fluid
(`fluid_depth`, m), of its solids (`solid_depth`, m) and its basal friction angle (`friction_angle`, degrees; 0: that of
the material). The two depths give the depth and the solid fraction of the released mixture. A friction angle of a
source moves with its material: the solver carries the friction with the mass, from the cell the material comes from,
and the friction of a cell is that of the material in it (a mixture of sources gets the mean, weighted with their
depths). Material from the inflow, the entrained bed and sources without an angle has the friction of the material
chosen.

## Coastal waves and run-up

The sea is filled from the edges up to the still-water level of tide plus surge (only the water connected to an edge:
lakes behind the coast stay dry). The boundaries:

- **The wave edge** (`edge`; auto: the edge with the most sea). In a zone along it, a wavelength wide (`zone_width`),
  the water is made to follow the waves of the height, period and direction given, on the level with the tide: the
  waves enter there, and what comes back from the coast is taken up in the same zone.
- **The other edges with sea** take up the waves that reach them (`absorbing_edges`, on by default): a zone at the still
  level, at most a quarter of the map wide across from the waves, and at the sides only when the map is at least eight
  zones wide (a narrow strip would lose its waves to them). Off: they are walls, and waves reflect from them.
- **The land and the edges without sea** are walls; the water runs up and floods the land, and nothing leaves the map.

**Missing sea bed.** An elevation model often has no data over the sea (a lidar of the land). With `fill_bathymetry`
(*Fill missing elevation with an assumed sea bed*), the cells without data get a bed that falls away from the nearest
cell with data at `bathymetry_slope` (0.02: 2 m every 100 m), from the height of that cell (or the sea level, if lower),
down to `bathymetry_depth` below the sea level. Without it, such a map has no sea, and the error says so.
 For wind waves, the shallow-water solver is extended to a
one-layer non-hydrostatic model in hyperbolic (relaxed) form (Escalante, Dumbser and Castro 2019). It adds two
advected fields and needs no pressure solve. The dispersive terms are on only in a band of water deep enough and not
breaking (Kennedy's criterion); breaking cells and the swash are plain shallow water.

![Waves running up the island's shore](image/dynamic/coastal_waves_island.png)

*Waves of 1.5 m and 40 s (long enough for 20 m cells) from the open sea on the island's south-east coast, dispersive in
water of 1 m and more. The lidar has no bathymetry, so the sea bed is an
assumed shelf sloping 1:30 from the shore to 15 m. The last panel is the depth of water on land at the highest run-up.*

## Dynamic FastWind: the RANS wind field

`SimulateWindRANS` and `fastwind -dynamic` solve the steady Reynolds-averaged flow over the terrain and around
buildings, with k–ε turbulence and log-law wall functions on the rough ground. The neutral surface layer of Richards
and Hoxey flows in.

- **Grid.** The grid follows the terrain (Gal-Chen), so the first layer is the same height above the ground
  everywhere. Layers are thin at the ground and grow by 12% per layer up to 40 m. The lowest layer is a tenth of the
  column width (1 to 10 m), because much thinner layers slow the iteration down. Buildings are blocked cells.
- **Stability on steep terrain.** The pressure force is the exact transpose of the divergence. The local pseudo-time
  step includes the slope of the layers. Terrain steeper than 0.5 (rise over run) is smoothed for the solver only. A
  calm margin of 6 columns surrounds the map, and the outflow carries exactly the inflow.
- **Iteration.** The solver uses artificial compressibility (Chorin) with a local pseudo-time step and the pressure
  from the new velocities. A grid twice as coarse is solved first and starts the fine one (no buildings).
- **GPU.** The same iteration runs as compute kernels (OpenGL 4.3, or WebGPU) in single precision. The GPU follows
  the CPU step for step (tested), and the CPU is used when there is no GPU. In the tool, choose `gpu = auto|on|off`. On
  the command line, `fastwind_gpu` and the app have the GPU, chosen with `-dynamic_gpu auto|on|off`.

```text
fastwind -sim -dem dem.tif -man 0.05 -vxbcond 10 -vybcond 0 -vtotout wind.tif -dynamic
fastwind_gpu ... -dynamic -dynamic_grid 2 3000 -dynamic_gpu on   # half the columns, at most 3000 iterations, on the GPU
```

![The RANS wind over the island's ridges](image/dynamic/wind_rans_island.png)

*15 m/s from the west at 10 m: faster on the ridges and in the gaps between them, slow and turbulent in the lee
valleys, turned along the valleys.*

Tested: the log law over flat ground, a 37% speed-up over a hill, the calm lee of a building, the ridges of the island
faster than its valleys, and the command line with the usual outputs at the layer heights.

## The multi-hazard system (experimental)

The experimental system couples the dynamic models on one grid, each part on its own clock. Its names, parameters and
results may still change. It lives apart from the established models: `experimental/`, namespace
`fhexp::multihazard`, tools starting with `Experimental` (in scripts also `Experimental::…`), and the CMake option
`FH_EXPERIMENTAL`, which is on by default except in the browser build. Rigid bodies use
[Jolt Physics](https://github.com/jrouwe/JoltPhysics) (MIT), in `external/jolt`.

| Part | Clock | What it does |
| --- | --- | --- |
| Flow | every step, active tiles only | the multiphase solver: rain runoff, debris flows and landslides as one mixture |
| Rain and infiltration | every 5 s | rain and ponded water fill the pores of the soil; the rest runs off |
| Slopes | every 2 min | changed cells checked with the infinite slope; a cell under a factor of safety of 1 fails, its soil joins the flow and the bed is lowered; then the cells around it are checked again, until all that is left stands |
| Wind | every 10 min | the RANS field for the wind of that time, with the roughness of the trees still standing; its stress drives the water every step |
| Trees | each wind update, each slope check | a field, not bodies: trees fall where the gust or the flow passes the resistance of the root plate; trees falling into water become logs |
| Bodies | sub-steps of 1/60 s | boulders, logs and cars with Jolt, with buoyancy and drag from the flow; the momentum they take is taken from the flow |

**How failures become landslides.** This is the iterative failure method (van den Bout et al. 2018). A cell that fails
leaves a scarp. Next to it the steepest side of a cell counts instead of its mean slope, so the soil around it can fail
in turn, and the landslide grows until what is left stands.

**The soil.** It has its full depth up to 40 degrees and thins to 0.3 m at 70 degrees. A cell that would fail before anything
happened has no soil, because a slope that stands now is stable as it is. If that is more than 10% of the land, the cohesion is
too low for the terrain and the log says so: the steepest slopes could then never fail. The cohesion varies by 30%, in weak
and strong spots of about 40 m, so the size of the landslides does not follow the size of the cells.
A map of the soil depth (`soil_depth_map`) takes the place of the one depth.

![Rain triggers landslides on the island](image/dynamic/multihazard_rain_landslides.png)

*An intense storm of 200 mm/h for 20 minutes on soils already wet: the lowest factor of safety, the soil that failed,
the flow at three times, and the paths of the boulders that the failures released. In the tests, the failed slopes
are 5 degrees steeper than the island's average, and nothing fails without rain.*

![A storm throws trees on the ridges](image/dynamic/multihazard_windthrow.png)

*20 m/s from the west over a forest of 20 m trees, assumed everywhere because there is no canopy map of the island.
The gusts at the crowns throw the trees on the exposed ridges and spare the sheltered valleys; in the tests, on a
quarter of this area, 61% of the trees fall on the highest tenth of the ground and 5% on the lowest tenth.*

Tested against physics: a ball rolls down an incline at 5/7 g sin θ, a log drifts at the speed of the river, and a
car stays in 15 cm of slow water. The same car floats in 80 cm of still water and is carried off in 40 cm at 3 m/s.
The momentum a body takes is what the flow loses. Wind blowing over a lake sets up its surface within 4% of the
balance τ / (ρgh), and rain, failures, infiltration and outflow conserve the volume.

### A storm over time

The rain and the wind can change during the run. The argument `storm` holds a row per moment: minutes, rain (mm/h), wind
(m/s) and the direction the wind comes from. The rain of a row falls until the next one, the wind goes gradually from row
to row, and the run ends at the last row:

```
Experimental::MultiHazard(dem, processes: "landslides,wind,trees",
                          storm: "0,10,12,60; 60,45,28,75; 180,0,15,180", canopy: canopy, folder: "storm");
```

In the form of the model it is a strip to draw on. Start from a shower, a winter storm or a hurricane with its eye, then
drag the points of the wind and the tops of the rain, or type the numbers. When the run is done, **Play** shows the frames
with the same strip under them: the rain, the wind, the soil that failed so far, and a mark for everything that happened.
A click on the strip goes to that time, and a click on an event also to its place. The strip comes from `curves` and
`events` in `history.json`, which other tools can write too (`algorithms/animation/animation.h`).

### Bodies blocking the flow, structures and their forces

Bodies and structures in the water block a share of their cells. The flow loses momentum in proportion to the blocked
share: a contraction loss K = Cd φ / (1 − φ)². For bodies this counts only what their own drag does not already take,
and the momentum lost goes to them. Buildings are walls of the flow. Bridge piers, decks and barriers are boxes that
block between their base and top, so a deck above the water does not block it. Every structure records:

- the force of the water on it: the pressure on the walls of buildings, and the momentum taken in the cells of other
  structures;
- the impacts of the bodies on it: their change of momentum while they touch it;
- the bodies held against it (a jam), with their volume.

Tested: still water behind a wall pushes on it with ½ρgh² per metre (within 3%). In a 52 m wide river, 60 logs drift
into a bridge of nine piers: 12 jam against it and raise the water upstream by 17 cm.

![Logs jam at a bridge and raise the water](image/dynamic/multihazard_log_jam.png)

### A running model controlled from a script

`Experimental::SimulationStart` sets up a model and returns its id. `Experimental::SimulationRun(id, until)` runs it on
and returns the events since the last call. In between, the script can act on the model or read from it:

| Function | What it does |
| --- | --- |
| `SimulationRelease(id, x, y, radius, depth, solid_fraction)` | releases the ground around a point as a landslide |
| `SimulationBreach(id, x1, y1, x2, y2, width, bottom)` | lowers the bed along a line: a dam, levee or dike breach |
| `SimulationBarrier(id, x1, y1, x2, y2, width, height)` | raises the bed along a line: a wall or sandbags |
| `SimulationInflow(id, x, y, discharge, duration, solid_fraction)` | adds water or debris flowing in at a point |
| `SimulationSetRain(id, rain, duration)`, `SimulationSetWind(id, speed, direction)` | change the rain and the wind from now on |
| `SimulationAddBoulder`, `SimulationAddLog`, `SimulationAddCar`, `SimulationAddStructure` | add bodies and structures |
| `SimulationField(id, name)` | a live map: depth, velocity, solids, bed, bed_change, fos, wetness, wind_speed, gust, trees_fallen, blocked, released, max_depth, max_velocity, solids_at_peak (the solid fraction at the moment of the peak depth) |
| `SimulationBodyState`, `SimulationBodyPaths`, `SimulationImpacts`, `SimulationEvents` | the bodies, the forces on the structures, the events |
| `SimulationStop(id)` | ends the model |

All of them are in the namespace `Experimental`. Scripts poll for events: there are no callbacks yet.

### Gusts: a lattice Boltzmann LES nested in the RANS wind

`Experimental::WindGusts` resolves the gusts in a box aligned with the wind, using a D3Q19 lattice Boltzmann
large-eddy simulation with the Smagorinsky model.

- **Driving.** The RANS profile and turbulence flow in at the upwind face of the box. Synthetic turbulence comes from
  random Fourier modes.
- **Ground.** A wall model applies the stress of the log law on the ground. A grid of tens of metres cannot resolve
  the surface layer, and a no-slip wall would slow the whole box down. Buildings are bounce-back blocks.
- **Results.** At 10 m: the mean wind, the gust (the largest 3 s mean), the gust factor and the turbulence intensity.

Tested:

- The lattice gives the exact laminar profile over a wall (within 2%).
- Behind a block of buildings the wind is slower and more turbulent than in the open.
- Over rough flat ground the gust factor is 1.30, with a turbulence intensity of 13%. Over real open ground both are
  higher (about 1.45 and 20%): at cells of 10 to 25 m the smaller eddies are damped. Take the gusts as a lower bound
  until the grid is finer.

![Gusts over the island's ridges](image/dynamic/gusts_les_island.png)

Not yet built: callbacks on events in scripts, and the gust mode on the GPU.

## Scripting

Every tool above is also a script function with the same parameters (see the tool reference). For example:

```cpp
Map@ dem = LoadMap("island_dem.tif");
SimulateWindRANS(dem, null, null, 15, 270, "10,50");
Experimental::MultiHazard(dem, "landslides,bodies", 1200, 200);
```

## Animations

Every dynamic model saves its frames (`frames`, `folder`), with the terrain they ran on. **Play** on the results card,
or **History** in the Results group of the Models tab, plays them on the map: on a soft hillshade of the terrain, with the
legend. **Export animation…** in the player writes them as the map shows them:

- **GIF**, built in: plays everywhere (slides, chats, web pages). Every frame has its own palette with dithering, and
  only what changed since the last frame is written, so a map where only the water moves stays small: the 21 frames of
  the debris flow below are 330 kB at 960 pixels.
- **MP4** (H.264) or **WebM** (VP9), with the ffmpeg of the computer: FastHazard runs it as a separate program and does
  not link to it. It is found on the PATH or in the usual places (Homebrew, winget, apt), or set its place in
  Settings, Animations.

The view is fitted to where the frames have values, with room around it. The time and a title go on the frames. You
choose the frames (and every n-th), the speed and the width. Esc stops a recording.

From scripts:

```
// the frames of a dynamic run as a GIF and as a video
SimulationAnimation(folder, "debris.gif", 6, 960, "Debris flow on the island");
SimulationAnimation(folder, "debris.mp4", 6, 1280, "Debris flow on the island");
```

![The debris flow of the example as an animation](image/dynamic/debris_flow_island_animation.gif)

