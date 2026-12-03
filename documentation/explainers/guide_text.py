"""
Step-by-step explanatory text for the illustrated guide in each CLI document.

Every model guide has the same rhythm so non-specialists can follow it:
  intro      - what the model does, in one or two plain sentences
  terms      - the handful of words the guide relies on, defined before they are used
  steps      - one idea per step:  idea (one sentence) -> build-up -> how to read the figure -> how the model uses it
  summary    - the steps chained together, in the order the model runs them

Markers like (1), (2) refer to the numbered circles in the figures.
"""

GUIDE = {
# =============================================================================
"fastflood": {
"intro": (
    "FastFlood estimates where water ends up during and after heavy rain, and how deep and fast it flows there. "
    "To do that it has to answer three questions for every grid cell of the map: how much of the rain becomes "
    "runoff, where that runoff travels, and what depth and speed it reaches. This guide walks through those "
    "questions one at a time."),
"terms": [
    ("Catchment", "All the land that drains to one point, such as a river crossing or a street corner."),
    ("Runoff", "Rain that does not soak into the ground and flows over the surface instead."),
    ("Infiltration", "Rain soaking into the soil. Its rate is given in millimetres per hour (mm/h)."),
    ("Discharge", "The amount of water passing a point each second (m³/s)."),
    ("Manning's n", "A number for surface roughness: smooth asphalt ≈ 0.015, grass ≈ 0.03, forest ≈ 0.1."),
    ("Peak of threat", "The worst moment of the event at a location — for example the highest water level."),
],
"steps": [
    {"fig": "fastflood_01_where_rain_goes", "title": "Follow a raindrop",
     "idea": "Not every drop of rain causes flooding: most of it is stored or soaks away, and only the remainder runs off.",
     "body": [
        "Imagine a storm over a hilly catchment with a town at the bottom. When a raindrop lands, it can go one of "
        "three ways. It can soak into the soil, it can be caught in a small hollow in the ground, or — if the soil is "
        "already full or sealed by pavement — it starts to flow downhill over the surface.",
        "Surface flow from many cells joins up along valleys and gutters, enters streams, and when the streams cannot "
        "carry it all, spills onto the low land next to them. That spill-over is what we call a flood.",
     ],
     "read": [
        "Follow the numbers from left to right: rain (1), soaking into the soil (2), storage in a hollow (3), "
        "runoff down the slope (4), the stream channel (5) and the flooded houses on the plain (6).",
        "The bluish layer just below the surface is soil that has already taken up water.",
     ],
     "model": "FastFlood performs exactly this bookkeeping on every grid cell, using maps of rainfall, soil, land cover and elevation."},

    {"fig": "fastflood_02_infiltration", "title": "How fast can the soil drink?",
     "idea": "Soil absorbs water quickly at first and then ever more slowly; once rain falls faster than the soil can take it, runoff begins.",
     "body": [
        "Think of pouring water onto a dry sponge: at first it disappears instantly, but as the sponge fills up it "
        "takes water more slowly. Soil behaves the same way. Dry soil below the wet layer 'sucks' water downward "
        "(this pull is called suction). As the wet layer grows thicker, that pull weakens.",
        "Eventually the soil can only take water at a steady rate set by how permeable it is — the saturated "
        "conductivity, K_sat. Sand lets water through quickly; clay very slowly. Whenever the rain intensity is "
        "higher than what the soil can absorb, the surplus stays on the surface and becomes runoff.",
     ],
     "read": [
        "Panel A shows a soil column: a saturated layer on top (1) and the dry soil below that still pulls water in (2).",
        "Panel B shows the absorption rate during a steady 30 mm/h storm. The dashed line is the rain.",
        "Sand (yellow) absorbs everything. Loam (green) keeps up for an hour, then falls behind — the blue area is "
        "its runoff. Clay (red) falls behind within minutes (3).",
     ],
     "model": "FastFlood uses the Green-Ampt equation shown in the figure, with soil texture and K_sat taken from global soil maps (or your own; see -ksatout)."},

    {"fig": "fastflood_03_contributing_area", "title": "Water takes time to travel",
     "idea": "In a short storm, water from the far corners of a catchment is still on its way when the rain stops, so the flood peak is lower.",
     "body": [
        "Runoff does not arrive at a river crossing all at once. Water that falls close by arrives within minutes; "
        "water from the far edge of the catchment may take hours. If the storm is long, eventually water from "
        "everywhere arrives at the same time and the flow reaches its maximum, the 'steady state'.",
        "If the storm is short, it ends before the distant water arrives. The peak is then made up of water from "
        "only part of the catchment, and is lower than the steady-state value.",
     ],
     "read": [
        "Panel A colours the catchment by travel time: dark blue near the outlet arrives first (1), the light outer "
        "zones arrive last (2).",
        "Panel B shows what fraction of the full steady-state flow is reached, depending on how long the storm is "
        "compared with the travel time (x = 1 means the storm lasts as long as the water needs to travel).",
        "The catchment shape (b) matters: compact, fan-shaped catchments collect water faster than long, narrow ones (3).",
     ],
     "model": "FastFlood first computes the steady-state flow everywhere, then scales it down cell by cell with this factor, using each cell's flow length and velocity."},

    {"fig": "fastflood_04_flow_to_depth", "title": "From flowing water to flood depth",
     "idea": "The same amount of water is a fast, shallow sheet on a steep slope but a slow, deep flood on flat land.",
     "body": [
        "Once we know how much water flows through a cell, we need its depth. Water on a steep slope accelerates, "
        "so it can pass through in a thin layer. On flat ground it slows down and has to pile up to pass the same "
        "amount. Rough surfaces such as forest slow it further and make it deeper.",
        "This relation is Manning's equation. When the depth in a stream channel exceeds its banks, the extra water "
        "spreads sideways across the floodplain until it finds a level; low hollows fill up to the point where they overflow.",
     ],
     "read": [
        "Panel A: for each slope, depth rises with discharge. The numbers at the right are flow speeds — 7 m/s on "
        "the steep slope, under 2 m/s on the flat one (1).",
        "Panel B: the stream overflows and water spreads across the floodplain to the houses (2); an isolated hollow "
        "fills up to its spill level (3).",
     ],
     "model": "FastFlood combines Manning depths with a flow-width estimate from the terrain, then fills hydraulic depressions. The results are the depth (-whout), velocity (-vout) and discharge (-qout) maps."},
],
"summary": [
    "Rainfall is applied to every cell (design storm, forecast or radar).",
    "Infiltration and depression storage are subtracted to find the runoff.",
    "Runoff is routed downhill and collected into flow paths and channels.",
    "The steady-state flow is corrected for storm duration.",
    "Flow is converted to depth and velocity; channels overflow onto the floodplain.",
    "The highest depth and speed at each cell — the peak of threat — are written to the output maps.",
]},

# =============================================================================
"fastslide": {
"intro": (
    "FastSlide estimates where slopes may fail during heavy rain or an earthquake, and how far the material travels "
    "once it breaks loose. The core idea is a tug of war between forces that pull soil downhill and forces that "
    "hold it in place."),
"terms": [
    ("Factor of safety (FS)", "Holding forces divided by pulling forces. FS above 1 means stable; below 1 means the slope fails."),
    ("Cohesion", "The 'glue' that binds soil: clay particles and plant roots. Measured in kPa."),
    ("Friction angle", "How steep a pile of the dry soil could stand; higher for sand and gravel."),
    ("Pore-water pressure", "The pressure of water filling the gaps between soil grains. It pushes the grains apart."),
    ("Run-out", "The path and distance travelled by the material after a slope fails."),
],
"steps": [
    {"fig": "fastslide_01_slope_forces", "title": "A tug of war on every slope",
     "idea": "A slope stays in place as long as friction and cohesion are stronger than the downhill pull of gravity.",
     "body": [
        "Picture a block of soil sitting on a tilted surface. Gravity pulls it straight down, and part of that pull "
        "acts along the slope, trying to slide it downhill. The steeper the slope, the larger that part.",
        "Two things hold the block back: cohesion (roots and clay acting as glue) and friction between the grains, "
        "which is larger when the grains are pressed together more firmly. We compare the two with the factor of "
        "safety, FS: holding forces divided by pulling forces.",
        "Water is the key to most landslides. Water in the soil pushes the grains apart, so they press together less "
        "and friction drops. The same slope that is safe when dry can fail when saturated.",
     ],
     "read": [
        "Panel A: the weight W (1) has a downslope part (red); friction and cohesion act upslope at the base (green, 2); "
        "water pressure in the blue saturated layer pushes upward on the soil (3).",
        "Panel B: FS for dry, half-saturated and fully saturated soil. Where each curve crosses FS = 1 is the steepest "
        "slope that soil can stand: 43° dry, but only 26° when saturated.",
     ],
     "model": "FastSlide evaluates this 'infinite slope' equation in every cell, using terrain slope, soil depth, cohesion, friction angle and the modelled water table (-fosout)."},

    {"fig": "fastslide_02_rain_trigger", "title": "Why landslides often happen after the rain peak",
     "idea": "The danger depends on the groundwater level in the slope, which keeps rising for hours after the heaviest rain.",
     "body": [
        "Rain soaks into the soil and percolates down until it reaches less permeable bedrock. There it builds up into "
        "a perched water table that rises within the soil layer.",
        "This build-up takes time, and draining it takes even longer. As a result the groundwater — and so the danger — "
        "typically peaks some hours after the most intense rainfall.",
     ],
     "read": [
        "Panel A is the rainfall (1). Panel B is the groundwater level as a share of the soil depth (2). Panel C is the factor of safety.",
        "FS drops as the groundwater rises and dips below 1 slightly after the rain peak (3); the dotted line marks "
        "the rain peak, the red dashed line the moment of failure.",
     ],
     "model": "FastSlide follows the water table through the storm and keeps the lowest FS of the event — the peak of threat."},

    {"fig": "fastslide_03_hillslope_stability", "title": "Where on a hillside failure begins",
     "idea": "Danger is highest where steepness and wet soil coincide, which is usually the steep middle part of a slope.",
     "body": [
        "Along a hillside several things change at once. Near the crest the slope is gentle and the soil thin and "
        "relatively dry. Halfway down the slope is at its steepest. At the foot the soil is thick and wet, but the "
        "ground is nearly flat.",
        "Only where a steep angle meets wet soil does FS drop below 1. Earthquakes add a sideways shaking force, which "
        "can push otherwise stable slopes past the threshold.",
     ],
     "read": [
        "Panel A colours the soil by FS (red = unstable); the dashed blue line is the water table. The chart underneath "
        "plots FS along the slope; the shaded band is where it falls below 1.",
        "Markers: crest (1), steep mid-slope where failure starts (2), foot of the slope (3).",
        "Panel B shows how shaking (peak ground acceleration, in fractions of g) lowers FS on three slopes.",
     ],
     "model": "Every cell is assessed independently, so this pattern emerges automatically from the terrain and soil maps."},

    {"fig": "fastslide_04_runout", "title": "How far does the material go?",
     "idea": "Once released, the material speeds up while the ground is steeper than its friction angle and slows down and deposits where it is flatter.",
     "body": [
        "A landslide that breaks loose turns into a flowing mass of soil, water and rocks. On steep ground gravity wins "
        "and the flow accelerates. Friction with the bed and internal turbulence act as brakes.",
        "Where the terrain flattens, the brakes win: the flow slows, spreads and drops its load. Houses in that "
        "deposition zone are hit by fast-moving debris and then buried.",
     ],
     "read": [
        "Panel A: the release zone (1), the track where the flow accelerates (2) and the deposit (3) just upslope of the houses. "
        "The dashed 'energy line' is a quick rule of thumb for how far the debris can reach.",
        "Panel B: the speed of the flow front. The peak speed sets the impact pressure on buildings (½ρv²).",
     ],
     "model": "FastSlide routes the released volume downslope with a friction-and-drag balance, producing maximum depth (-hmaxout), speed (-vmaxout) and deposition (-depout)."},
],
"summary": [
    "Terrain, soil depth and soil strength define each cell's stability before any rain.",
    "A design storm raises the water table in the soil.",
    "The factor of safety is evaluated through the storm; its minimum is kept.",
    "Cells with FS < 1 release material.",
    "That material is routed downslope until it stops, giving debris depth, speed and deposits.",
]},

# =============================================================================
"fastdrought": {
"intro": (
    "Drought is not a single bad day: it is a shortfall that builds up over weeks and months. FastDrought measures "
    "that shortfall, compares it with what is normal for the location, and follows it from start to finish as an event."),
"terms": [
    ("Precipitation (P)", "Rain and snow, in millimetres per month."),
    ("Evaporative demand (PET)", "How much water the sun, heat, dry air and wind could evaporate if water were available."),
    ("Water balance (D)", "P minus PET. Negative means more water could leave than arrives."),
    ("SPEI", "Standardised Precipitation-Evapotranspiration Index: how unusual this month's balance is for this place. 0 is normal, −2 is extreme."),
    ("Root zone", "The top layer of soil where plant roots take up water."),
],
"steps": [
    {"fig": "fastdrought_01_water_balance", "title": "A water budget, month by month",
     "idea": "Rain is income, evaporation is spending, and the soil is a savings account that runs dry if spending keeps winning.",
     "body": [
        "Every month, rain adds water to the land. At the same time the atmosphere 'asks' for water: sunshine, heat, "
        "dry air and wind all increase evaporation and plant transpiration. That demand is called potential "
        "evapotranspiration, PET.",
        "The difference D = P − PET tells whether the month added or removed water. In many climates D is negative "
        "every summer; that alone is not a drought. Plants survive on water stored in the soil, but only the part "
        "between 'full' (field capacity) and the wilting point is usable.",
     ],
     "read": [
        "Panel A: rain (1) and evaporative demand (2) acting on the root-zone 'bucket' (3).",
        "Panel B: a typical dry-summer climate. Blue bars are rain, orange bars demand; the black line is the balance "
        "D, and the shaded area is the normal summer deficit (4).",
     ],
     "model": "FastDrought uses monthly P and PET climatologies and soil moisture to compute D for every cell."},

    {"fig": "fastdrought_02_spei_transform", "title": "Is this year unusual? The SPEI",
     "idea": "SPEI compares this year's balance with the local history and turns it into a score that means the same thing everywhere.",
     "body": [
        "A deficit of 100 mm is normal in a desert and catastrophic in a rainforest, so raw millimetres cannot be "
        "compared between places. Instead we ask: how often has it been this dry here before?",
        "We do that in three steps. First, we describe the local history with a fitted curve. Second, we read off the "
        "probability of a value this low or lower. Third, we express that probability as a number of standard "
        "deviations from normal — the SPEI.",
     ],
     "read": [
        "Panel A: 40 years of history for this month (bars) and the fitted log-logistic curve (1). The red line is this year.",
        "Panel B: reading off the probability. Only 6% of years were this dry (2).",
        "Panel C: that 6% corresponds to SPEI = −1.6, a severe drought (3).",
     ],
     "model": "FastDrought fits the three-parameter log-logistic distribution per cell and writes SPEI maps (-speiout)."},

    {"fig": "fastdrought_03_theory_of_runs", "title": "When does a drought start and end?",
     "idea": "A drought event is an unbroken run of months below SPEI = −1; its length, total shortfall and worst month describe it.",
     "body": [
        "Month-to-month SPEI values move up and down. To speak of a drought event we need a rule for its start and "
        "end. The 'theory of runs' uses a threshold, here SPEI = −1: the event starts in the first month below it and "
        "ends when SPEI climbs back above it.",
        "Three numbers then describe the event: its duration in months, its severity (how far below the threshold it "
        "went in total) and its peak intensity (the worst single month).",
     ],
     "read": [
        "Bars show monthly SPEI over six years; the coloured bands mark moderate, severe and extreme drought.",
        "The dark bars are drought months. For the main event: onset (1), duration (2), and peak intensity (3). The red "
        "shaded area is the severity.",
     ],
     "model": "FastDrought maps duration (-durout), total deficit (-defout) and peak SPEI, and lists the 20 worst events in a table (-tableout)."},

    {"fig": "fastdrought_04_soil_buffer_scenarios", "title": "Crop drought, climate change and adaptation",
     "idea": "Soil water softens a weather drought before crops feel it, and scenarios show how warming or adaptation shift the same event.",
     "body": [
        "A dry spell in the weather (meteorological drought) does not hit plants at full strength immediately, because "
        "the soil still holds water. The drought crops actually experience (agricultural drought) is therefore milder "
        "and shorter.",
        "The same calculation can be repeated with changed conditions: warmer temperatures raise evaporative demand, "
        "less rain lowers supply, while irrigation or mulching move the balance the other way.",
     ],
     "read": [
        "Panel A: meteorological SPEI (orange) and agricultural SPEI (green) for one drought year; the green shading is "
        "what the soil buffer absorbed (1).",
        "Panel B: the peak SPEI of the same event under different scenarios (2). Red dots make the drought worse, green dots milder.",
     ],
     "model": "Use -deltatt, -rainmult, -irrigation, -evapreduction and -retention to run these scenarios; -speideltaout and -benefitout map the change."},
],
"summary": [
    "Monthly rain and evaporative demand give the water balance for each cell.",
    "The balance is accumulated and compared with local history to give SPEI.",
    "Runs of months below SPEI = −1 are identified as drought events.",
    "Soil moisture converts weather drought into crop drought.",
    "Scenarios and adaptation measures adjust the balance; the changes are mapped.",
]},

# =============================================================================
"fastheat": {
"intro": (
    "How hot a summer afternoon feels depends much more on sunshine and hot surfaces than on air temperature alone. "
    "FastHeat calculates, for every spot on the map, how much heat a person standing there receives and how "
    "stressful that is. This guide builds that up from the basic physics."),
"terms": [
    ("Short-wave radiation", "Sunlight: direct from the sun, scattered by the sky, or reflected by surfaces."),
    ("Long-wave radiation", "Invisible heat glow given off by every warm object: the sky, the ground, walls, people."),
    ("Mean radiant temperature (Tmrt)", "All the radiation reaching your body, expressed as one temperature."),
    ("Sky view factor (SVF)", "The share of the sky you can see from a point: 1 in an open field, near 0 in a narrow alley."),
    ("PET / UTCI", "'Felt temperature' indices that combine air temperature, radiation, humidity and wind."),
    ("Urban heat island (UHI)", "The extra warmth of a city compared with the surrounding countryside."),
],
"steps": [
    {"fig": "fastheat_01_radiation_budget", "title": "Heat reaches you from every direction",
     "idea": "A person in the sun absorbs seven streams of radiation; adding them up gives the mean radiant temperature.",
     "body": [
        "Air temperature describes the air, but your body also exchanges heat by radiation. Standing in the sun you "
        "receive sunlight directly, sunlight scattered by the sky, and sunlight reflected off the pavement and walls. "
        "On top of that, every warm surface glows with invisible heat: the sky, the walls, and above all the "
        "sun-baked ground under your feet.",
        "Adding all seven streams and converting them to an equivalent temperature gives the mean radiant temperature, "
        "Tmrt. In full sun on asphalt Tmrt can be 25–30 °C above the air temperature.",
     ],
     "read": [
        "Panel A: yellow arrows are sunlight streams (1–4), red arrows heat glow (5–7). Each number matches a colour in panel B.",
        "Panel B: the absorbed radiation in three places. In the sun, Tmrt is 61 °C; in building shade 31 °C; under a "
        "tree 34 °C. Shade removes stream 1 and also cools the ground, which shrinks stream 6.",
     ],
     "model": "FastHeat computes these streams with the SOLWEIG approach, using the sun's position, shadows from buildings and trees, and surface type (-tmrtout)."},

    {"fig": "fastheat_02_sky_view_factor", "title": "How much sky can you see?",
     "idea": "The share of visible sky controls how much sunlight comes in by day and how much heat can escape at night.",
     "body": [
        "Stand in a wide avenue and look up: you see almost the whole sky. In a narrow alley between tall buildings you "
        "see only a strip. That share is the sky view factor, SVF.",
        "Low SVF has two effects. During the day the walls block diffuse sunlight but radiate their own heat toward you. "
        "At night, the warm walls stop the street from cooling off to the cold sky, so heat is trapped.",
     ],
     "read": [
        "Panels A–C: the blue wedge is the visible sky from the middle of the street for three street shapes.",
        "Panel D: SVF falls quickly as buildings get taller relative to the street width.",
     ],
     "model": "FastHeat calculates SVF in 16 directions over terrain, buildings and tree crowns (-svfout) and uses it in the radiation and heat-island calculations."},

    {"fig": "fastheat_03_day_cycle_pet", "title": "One hot day in four places",
     "idea": "Air temperature is almost the same across a neighbourhood, but felt temperature differs by more than 25 °C between sun and shade.",
     "body": [
        "Follow four locations through a hot day: an open asphalt square, a grass park, a street that falls into building "
        "shadow around midday, and a spot under a street tree. The air temperature (dashed line) is the same for all four.",
        "Radiant temperature, however, rises sharply wherever the sun reaches. To judge comfort we combine radiation, "
        "air temperature, humidity and wind into a felt-temperature index such as PET.",
     ],
     "read": [
        "Panel A: Tmrt through the day. When the building shadow arrives (1), Tmrt drops by about 30 °C within minutes.",
        "Panel B: PET at 15:00 with the heat-stress classes in the background (2). Both sunny spots reach 'extreme'; "
        "both shaded spots 'strong'.",
     ],
     "model": "FastHeat writes peak PET, UTCI and WBGT maps (-petout, -utciout, -wbgtout) and daylight averages (-utcidayout)."},

    {"fig": "fastheat_04_urban_heat_island", "title": "Why cities stay warm at night",
     "idea": "Dense, grey districts store the day's heat and release it after sunset, so they stay warmer than the countryside.",
     "body": [
        "Concrete, brick and asphalt absorb heat all day. After sunset the countryside cools quickly, but the city keeps "
        "releasing stored heat. The difference is the urban heat island.",
        "Its size depends on urban form and greenery (less sky and fewer plants mean more stored heat) and on the wind, "
        "which flushes warm air away. It is largest at night and smallest around midday.",
     ],
     "read": [
        "Panel A: maximum heat-island strength for different districts and wind speeds.",
        "Panel B: the share of that maximum added to the air temperature at each hour. At 15:00 only about 18% is felt; at night nearly all of it.",
     ],
     "model": "FastHeat adds UHI_max × the hourly factor to the station air temperature in every cell (-uhiout, -taout)."},

    {"fig": "fastheat_05_cooling_measures", "title": "Testing cooling measures",
     "idea": "Cooling the ground is not the same as cooling people: shade lowers felt heat far more than reflective paving.",
     "body": [
        "Cities often consider reflective ('cool') pavements, more greenery or shade structures. Each changes the "
        "radiation budget from step 1 differently.",
        "Reflective paving does lower the surface temperature, but it bounces more sunlight back onto pedestrians. "
        "Shade removes the direct sun entirely and cools the ground beneath.",
     ],
     "read": [
        "Grey bars are ground temperature, coloured bars the Tmrt a pedestrian feels.",
        "Cool pavement: the ground is 7 °C cooler, but Tmrt rises (1). Shade sail or tree: Tmrt drops by about 30 °C (2).",
     ],
     "model": "Test measures with -adaptations (albedo, canopy height) and -barriers (shade structures)."},
],
"summary": [
    "The sun's path and shadows from terrain, buildings and trees are traced through the day.",
    "Sky view factor and surface type set the radiation from sky, ground and walls.",
    "All streams are combined into Tmrt.",
    "The urban heat island adjusts the local air temperature.",
    "Tmrt, air temperature, humidity and wind give PET, UTCI and WBGT; the hottest moment is mapped.",
]},

# =============================================================================
"fastwave": {
"intro": (
    "During a coastal storm the sea rises and waves push water further inland. FastWave builds up the extreme "
    "water level from its parts, finds which land the sea can actually reach, and follows how waves lose "
    "energy as they move over land."),
"terms": [
    ("Tide", "The regular rise and fall of the sea caused by the moon and sun."),
    ("Storm surge", "Extra sea level pushed up by strong winds and low air pressure."),
    ("Wave set-up", "A rise in average water level near the shore caused by breaking waves."),
    ("Run-up", "How far up the beach individual waves rush."),
    ("Bathtub map", "A simple map that floods all land below a water level, whether or not the sea can reach it."),
],
"steps": [
    {"fig": "fastwave_01_water_level_stack", "title": "Building up the storm water level",
     "idea": "The extreme water level at the coast is a stack: tide plus surge plus wave set-up plus wave run-up.",
     "body": [
        "Start from mean sea level. The tide raises or lowers it twice a day. A storm adds a surge: wind pushes water "
        "toward the coast and low air pressure lets the sea bulge up (about 1 cm per hectopascal).",
        "Near the shore, breaking waves pile water up a little further (set-up), and individual waves rush higher up "
        "the beach (run-up). The worst case is when a storm peak coincides with high tide.",
     ],
     "read": [
        "Panel A: the stacked components at the shore — tide and surge (1), set-up (2) and run-up (3).",
        "Panel B: the water level through a storm. The surge (light blue) on top of the tide gives a peak of 3.1 m.",
     ],
     "model": "Set the components with -tide, -surge, -wave_height and -wave_period, or download them automatically (-d_tide, -d_surge, -d_hs, -d_tp)."},

    {"fig": "fastwave_02_connected_flooding", "title": "Only land the sea can reach floods",
     "idea": "Low land behind an intact dune stays dry; water can only flood areas connected to the sea.",
     "body": [
        "The simplest flood map colours all land below the water level. That 'bathtub' approach floods polders "
        "and hollows that are protected by dunes or dikes and that the sea cannot reach.",
        "FastWave instead fills outward from the sea, cell by cell, moving only into neighbouring cells the water can "
        "flow into. Gaps in a dune line are found automatically.",
     ],
     "read": [
        "Panel A: the bathtub result floods the polder behind the dune (1).",
        "Panel B: with connected filling the polder stays dry (2), but water enters through a low gap in the dune (3).",
        "The bar chart on the right compares the flooded area.",
     ],
     "model": "Connected filling is always used; barriers and dike heights can be added with -barriers."},

    {"fig": "fastwave_03_wave_decay", "title": "How far waves travel over land",
     "idea": "Waves that overtop the coast lose height with every metre they travel, and faster over rough land.",
     "body": [
        "Once a wave crosses the shoreline it is moving over land rather than water. Friction with the ground, "
        "vegetation and buildings drains its energy, so its height falls with distance.",
        "Rough surfaces such as mangrove forest or dense buildings dissipate energy much faster than sand or short grass.",
     ],
     "read": [
        "Panel A: a storm wave crossing a mangrove belt before reaching a village (1).",
        "Panel B: remaining wave height with distance for three surface types (2). Below 0.5 m it is generally possible to stand.",
     ],
     "model": "The decay uses Manning roughness from land cover. Planting mangroves or dunes can be tested with -adaptations."},
],
"summary": [
    "Tide, surge, set-up and run-up are added to give the extreme water level.",
    "Water is filled inland from the sea only where it is hydraulically connected.",
    "Waves are propagated over land and decay with roughness.",
    "Peak depth and speed are written for every cell (-hmaxout, -vmaxout).",
]},

# =============================================================================
"fastwildfire": {
"intro": (
    "Wildfire danger depends on four things: the weather, the fuel, the terrain and the wind direction. FastWildfire "
    "rates each of them and then traces how a fire front could travel across the landscape."),
"terms": [
    ("Fuel", "Anything that can burn: grass, shrubs, leaf litter, trees."),
    ("Fire danger index", "A number that summarises how dangerous the weather is for fire (FFWI, FFDI)."),
    ("Drought factor", "How dry and available the heavier fuels are, from 1 (wet) to 10 (fully dried out)."),
    ("Rate of spread", "How fast a fire front advances, e.g. in metres per minute."),
    ("Fire ellipse", "The stretched shape a fire takes when the wind blows."),
],
"steps": [
    {"fig": "fastwildfire_01_fire_weather", "title": "When is the weather dangerous?",
     "idea": "Hot, dry and windy weather dries fine fuels within hours, and a long drought makes the heavier fuels available too.",
     "body": [
        "Thin fuels such as dry grass take up and lose moisture from the air within hours. On a hot day with low "
        "humidity they become tinder-dry, and wind feeds the flames with oxygen. The Fosberg index (FFWI) captures this short-term danger.",
        "Heavier fuels — branches, logs, deep litter — only dry out after weeks without rain. The McArthur index (FFDI) "
        "adds this through a drought factor.",
     ],
     "read": [
        "Panel A: Fosberg index at 35 °C. Danger rises toward the top left: dry air and strong wind (1).",
        "Panel B: McArthur index for three weather situations as the drought factor increases (2).",
     ],
     "model": "FastWildfire combines both indices; it tests a heat-dominated and a wind-dominated scenario and keeps the more dangerous one (-ffwiout, -ffdiout, -hybout)."},

    {"fig": "fastwildfire_02_fuel_and_slope", "title": "What burns, and why fire races uphill",
     "idea": "Land cover sets how much can burn, and slope tilts the flames toward the unburnt fuel above.",
     "body": [
        "Forest and shrubland carry the most fuel; grassland burns fast but lightly; built-up areas, water and bare "
        "rock barely burn at all.",
        "On a slope, flames lean toward the ground uphill of them and pre-heat it, so the fire climbs much faster. "
        "On very steep, rocky ground the fuel bed breaks up and spread slows again.",
     ],
     "read": [
        "Panel A: flammability per land-cover class (1).",
        "Panel B: flames on a slope pre-heating the trees above (2).",
        "Panel C: how much faster fire spreads uphill (up to about 8×) and how cliffs act as firebreaks (3).",
     ],
     "model": "Fuel comes from ESA WorldCover (-fuelout); the slope factor is applied along every direction of spread."},

    {"fig": "fastwildfire_03_wind_ellipse", "title": "Wind stretches the fire",
     "idea": "With wind, a fire grows fastest downwind, more slowly at its flanks and slowest backwards — an ellipse.",
     "body": [
        "Without wind, a fire on flat ground spreads equally in all directions and grows as a circle. Wind bends the "
        "flames forward, so the head of the fire runs ahead and the shape stretches into an ellipse.",
        "The stronger the wind, the longer and narrower the ellipse. At very high wind speeds the effect levels off.",
     ],
     "read": [
        "Panel A: the burnt area after the same time at three wind speeds (1); even against the wind the fire creeps on slowly (2).",
        "Panel B: spread rate in each direction relative to the head of the fire.",
     ],
     "model": "FastWildfire repeats the calculation for 12 wind directions and keeps the worst result in each cell (-sector, -dirout)."},

    {"fig": "fastwildfire_04_landscape_spread", "title": "Tracing the front across a landscape",
     "idea": "The model finds the fastest route for fire to reach every cell, going around barriers, through fuel, uphill and downwind.",
     "body": [
        "Combining weather, fuel, slope and wind gives a spread rate for every cell and direction. From that, the "
        "model calculates the arrival time of the fire front everywhere, using the quickest available path — much "
        "like a route planner finds the fastest road.",
        "Rivers, roads and bare ground interrupt the fuel. Directly behind them the risk is lower, and it recovers "
        "gradually further downwind as the fuel becomes continuous again.",
     ],
     "read": [
        "Panel A: fire-front positions at equal time steps from an ignition point (star). The river stops the front (1) "
        "until it crosses at the ford (2); it races through the forest and up the hill (3).",
        "Panel B: connected risk behind a firebreak recovers with distance.",
     ],
     "model": "An eikonal (shortest-time) solver gives arrival times; the connected wildfire risk map is -jout."},
],
"summary": [
    "Extreme temperature, humidity and wind are combined into fire-weather indices.",
    "Soil moisture sets the drought factor and fuel moisture damping.",
    "Land cover gives fuel; slope and wind give direction-dependent spread rates.",
    "A shortest-time solver traces the front for 12 wind directions.",
    "The worst direction per cell gives the connected wildfire risk.",
]},

# =============================================================================
"fastwind": {
"intro": (
    "Storm wind near the ground is shaped by what it blows over. FastWind starts from the regional storm wind high "
    "above the surface and adjusts it for surface roughness, hills, buildings and turbulence, to find the gusts "
    "that hit roofs, walls and trees."),
"terms": [
    ("Roughness length (z₀)", "A measure of how rough the surface is: very small over water, 1–2 m over a city."),
    ("Wind profile", "How wind speed changes with height above the ground."),
    ("Speed-up", "The extra wind speed on a hill crest compared with flat ground."),
    ("Wake", "The sheltered, slower air behind an obstacle."),
    ("Gust", "A short burst of wind, a few seconds long, well above the average speed."),
],
"steps": [
    {"fig": "fastwind_01_wind_profile", "title": "Why it is calmer near the ground",
     "idea": "Friction with the surface slows the air near the ground, and rough surfaces slow it more.",
     "body": [
        "High above the ground the wind blows freely. Near the surface it rubs against waves, grass, trees and "
        "buildings, and loses speed. The result is a wind profile: slow at the bottom, faster with height.",
        "How strong the slow-down is depends on surface roughness, expressed as the roughness length z₀. In very "
        "strong storms the air is so well mixed that the profile becomes flatter.",
     ],
     "read": [
        "Panel A: profiles over four surfaces that all have the same wind at 100 m. At 10 m, the city keeps 45% and the sea 82% (1, 2).",
        "Panel B: in a hurricane the profile is much flatter than in a moderate wind (3).",
     ],
     "model": "FastWind derives z₀ for every cell from land cover, building heights and terrain variability."},

    {"fig": "fastwind_02_hill_speedup", "title": "Faster over hills, sheltered behind them",
     "idea": "Air squeezed over a ridge speeds up, and behind a steep slope it detaches and leaves a sheltered pocket.",
     "body": [
        "When wind meets a hill it has to go over it. The streamlines bunch together above the crest, and squeezed "
        "air moves faster — hilltops are windier than the plain.",
        "Behind a gentle hill the flow follows the ground. Behind a steep slope it cannot turn sharply enough, "
        "separates from the ground, and leaves a calm, swirling pocket.",
     ],
     "read": [
        "Panel A: wind speed (colour) and streamlines over a ridge: crest speed-up (1), sheltered eddy behind it (2), "
        "slight slow-down at the foot (3).",
        "Panel B: speed-up along the ground for a gentle and a steep hill.",
     ],
     "model": "FastWind solves a mass-consistent flow over the terrain and applies a separation rule on steep lee slopes."},

    {"fig": "fastwind_03_buildings_wakes", "title": "Buildings: shelter, gaps and corners",
     "idea": "Buildings cast a wind shadow downstream, while gaps and corners create local jets.",
     "body": [
        "A building blocks the wind like a rock in a stream. Behind it is a wake of slower air that slowly recovers "
        "as faster air mixes in from the sides.",
        "The air that cannot pass through has to go around. It accelerates through gaps between buildings and around "
        "corners — the gusty spots pedestrians notice.",
     ],
     "read": [
        "Panel A: plan view with wind speed (blue = sheltered, red = faster than free wind): a gap jet (1), "
        "a wake (2), corner streams (3) and a long wake behind a wide block (4).",
        "Panel B: wind recovery behind a building in light wind and in a storm.",
     ],
     "model": "FastWind sweeps this shelter along each wind direction, then adjusts the field so that no air is created or lost."},

    {"fig": "fastwind_04_roughness_change", "title": "Moving onto a new surface",
     "idea": "When wind crosses onto a rougher surface, the change is felt first near the ground and only gradually higher up.",
     "body": [
        "Wind coming off the sea is fast near the ground. When it reaches a town, the lowest layer starts to slow "
        "immediately, but the air higher up does not know about the town yet.",
        "The slowed layer grows thicker with distance inland (about 1 m for every 10 m travelled). Further on, "
        "a forest starts a new slowed layer of its own.",
     ],
     "read": [
        "The three profiles show the wind at sea, over the town and over the forest. The dashed lines are the "
        "growing slowed layers (1–3).",
     ],
     "model": "FastWind carries a profile multiplier downwind and relaxes it toward the local surface."},

    {"fig": "fastwind_05_gusts_pressure", "title": "From average wind to damaging gusts",
     "idea": "Damage is done by short gusts, and the force on a building grows with the square of the wind speed.",
     "body": [
        "Wind is never steady. Turbulence makes it fluctuate around the average, and the strongest few-second gusts "
        "can be 30–50% above the mean.",
        "The pressure wind exerts on a wall or roof grows with the square of the speed. A gust twice as fast pushes "
        "four times as hard — which is why gusts rather than averages determine damage.",
     ],
     "read": [
        "Panel A: ten minutes of wind at a rooftop: the mean, the turbulence band (±σ) and the design gust (1).",
        "Panel B: dynamic pressure versus gust speed (2).",
     ],
     "model": "Gusts come from local turbulence (-gout); pressures are written with -pout. All 12 wind directions are checked and the worst is kept."},
],
"summary": [
    "The regional extreme wind is taken at a reference height.",
    "Surface roughness sets the wind profile and its change from one surface to the next.",
    "Hills and buildings speed the wind up or shelter it, in a mass-consistent flow field.",
    "Turbulence gives gusts; gust speed gives pressure.",
    "This is repeated for 12 directions; the worst value per cell is mapped.",
]},

# =============================================================================
"fastnoise": {
"intro": (
    "FastNoise estimates how loud traffic, rail and industrial noise is at every location. It follows a sound from "
    "its source, through the losses along the way, to the facade of a home, and then sums a whole day into one "
    "standard number."),
"terms": [
    ("Decibel (dB)", "The unit of sound level. It is logarithmic: +10 dB sounds about twice as loud."),
    ("Emission", "How much sound a source produces, e.g. a road with a given traffic flow."),
    ("Attenuation", "The loss of sound level on the way from source to listener."),
    ("Diffraction", "Sound bending around the edge of an obstacle, such as the top of a wall."),
    ("Lden", "The day-evening-night level: a 24-hour average with extra weight for evening and night noise."),
],
"steps": [
    {"fig": "fastnoise_01_decibels_emission", "title": "Decibels, and where traffic noise comes from",
     "idea": "Decibels count by factors, not by steps: +3 dB is double the sound energy, +10 dB sounds twice as loud.",
     "body": [
        "Our ears handle an enormous range of sound energy, so sound is measured on a logarithmic scale. Two equally "
        "loud roads together are only 3 dB louder than one.",
        "Road noise comes from engines and tyres. It increases with traffic volume and speed, and heavy vehicles are much louder than cars.",
     ],
     "read": [
        "Panel A: a ladder of everyday sounds; red lines mark the WHO health guidelines (1).",
        "Panel B: emission of 1000 vehicles per hour by speed for three vehicle types (2).",
     ],
     "model": "Road emission follows the Dutch RMG 2012 formula shown, with traffic and speed from OpenStreetMap (-d_traffic, -speed)."},

    {"fig": "fastnoise_02_distance_attenuation", "title": "How sound fades with distance",
     "idea": "Most of the loss is simply spreading out; soft ground, air and vegetation take off a few more decibels.",
     "body": [
        "Sound energy spreads over an ever larger area as it travels, so the level drops by about 3 dB each time the "
        "distance doubles (for a long road).",
        "Smaller extra losses come from porous ground such as grass, absorption by the air itself, and passing through a wood.",
     ],
     "read": [
        "Panel A: sound level with distance over hard ground, soft ground and through a wood (1).",
        "Panel B: a step-by-step budget of where the decibels go at 200 m (2).",
     ],
     "model": "Each term is computed along every sound path; ground absorption can be mapped with -groundabsout."},

    {"fig": "fastnoise_03_barrier", "title": "How a noise barrier works",
     "idea": "Sound must bend over the top of a wall; the longer the detour, the bigger the reduction.",
     "body": [
        "A wall between a road and a house blocks the direct path. Sound still reaches the house by bending over the "
        "top, but it loses energy doing so.",
        "The reduction depends on how much longer the detour is than the direct path. Tall walls close to the source "
        "or receiver work best; far away the effect fades.",
     ],
     "read": [
        "Panel A: the direct path d is blocked; sound travels over the barrier along a + b (1); the receiver is in the shadow zone (2).",
        "Panel B: noise reduction versus barrier height for three receiver distances.",
     ],
     "model": "Buildings and walls act as barriers; add your own with -barriers."},

    {"fig": "fastnoise_04_noise_map", "title": "A street noise map",
     "idea": "Facades facing the road get the full level; the far side of a block can be 15–20 dB quieter.",
     "body": [
        "Combining all the previous steps for every source and every location gives a noise map. Facades along the "
        "road receive the direct sound plus reflections from buildings opposite.",
        "Behind a closed row of buildings, sound only arrives by bending over the roofs, so these 'quiet sides' are "
        "much quieter. Gaps between buildings let a beam of noise through.",
     ],
     "read": [
        "Panel A: Lden map of a street — street side (1), quiet side (2) and a gap where noise leaks through (3).",
        "Panel B: the level along the dashed transect, from the road through a building to its back.",
     ],
     "model": "FastNoise sweeps sound in 16 directions with facade reflections (-bounces) and writes -ldenout and -lnightout."},

    {"fig": "fastnoise_05_lden", "title": "From a day of traffic to one number",
     "idea": "Lden averages a whole day, counting evening noise 5 dB and night noise 10 dB louder than it is.",
     "body": [
        "Traffic varies through the day, and noise is more disturbing in the evening and at night. The standard "
        "European indicator Lden takes this into account.",
        "The day is split into day (12 h), evening (4 h) and night (8 h). Evening levels get a +5 dB penalty and night "
        "levels +10 dB, and the three are averaged.",
     ],
     "read": [
        "Panel A: share of the daily traffic in each hour.",
        "Panel B: the three period levels, the penalties (hatched) and the resulting Lden.",
     ],
     "model": "Day, evening and night maps are available separately (-ldayout, -leveningout, -lnightout)."},
],
"summary": [
    "Sources (roads, rail, industry) are given emission levels from traffic and speed.",
    "Sound is propagated in 16 directions, losing level by spreading, ground, air, vegetation and barriers.",
    "Facade reflections are added.",
    "Day, evening and night levels are computed and combined into Lden.",
]},

# =============================================================================
"fastexposure": {
"intro": (
    "FastExposure turns the hazard maps from the other models into expected damage and financial loss. It does "
    "not model a hazard itself; it asks what a given hazard does to the buildings, roads and land it reaches."),
"terms": [
    ("Hazard", "The intensity of an event at a location, e.g. water depth or gust speed."),
    ("Exposure", "What is in the way: buildings, roads, fields, people."),
    ("Vulnerability", "How easily an asset is damaged at a given intensity."),
    ("Damage ratio (MDR)", "The share of an asset's value that is lost, from 0 to 100%."),
    ("Replacement value", "What it would cost to rebuild the asset."),
],
"steps": [
    {"fig": "fastexposure_01_risk_chain", "title": "From hazard to money",
     "idea": "Loss only happens where a strong enough hazard meets assets that are vulnerable to it.",
     "body": [
        "A deep flood in an empty field costs little; a shallow flood in a busy shopping street costs a lot. Risk is "
        "therefore always the combination of hazard, exposure and vulnerability.",
        "FastExposure links them in a chain: take the hazard intensity at each asset, look up how much damage that "
        "intensity causes, and multiply by the asset's value.",
     ],
     "read": [
        "Read the four boxes from left to right: hazard, exposure, vulnerability, loss.",
     ],
     "model": "Hazard rasters are passed with -i1/-i2; buildings and roads can be downloaded (-d_buildings, -d_roads) or provided."},

    {"fig": "fastexposure_02_damage_curves", "title": "Damage curves",
     "idea": "A damage curve gives the share of value lost at each intensity, and it differs by peril and asset type.",
     "body": [
        "For each hazard, experience from past events is summarised in a damage curve. It starts at zero damage and "
        "rises to 100% at very high intensity.",
        "The shape tells a lot. Floods cause damage as soon as water enters a building. Wind damage only starts "
        "above a threshold and then rises steeply. Debris flows are destructive even at moderate depth.",
     ],
     "read": [
        "Panel A: flood curves (1); panel B: wind curves with their threshold (2); panel C: debris flow (3); panel D: heat.",
     ],
     "model": "Default curves come from JRC and HAZUS; supply your own with -vulnfunc (CSV)."},

    {"fig": "fastexposure_03_compound_loss", "title": "Several perils at once, and the total",
     "idea": "Damage from different perils is combined so it never exceeds 100%, then multiplied by value and summed.",
     "body": [
        "During a hurricane a house may be hit by wind and by flooding. Simply adding the two damage ratios could "
        "exceed 100%, which is impossible. Instead, each peril damages what the other left intact.",
        "Multiplying the combined damage ratio by the replacement value gives the loss for each building; summing gives the total for a street or region.",
     ],
     "read": [
        "Panel A: wind (36%) and flood (50%) combine to 68%, not 86%.",
        "Panel B: losses for a block of houses, darker closer to the river.",
     ],
     "model": "Results per building, road and parcel are written as GeoPackage/PMTiles (-bout, -rout, -aout) with a JSON summary (-report)."},
],
"summary": [
    "Hazard maps from the FastHazard models are sampled at each asset.",
    "Damage curves convert intensity to a damage ratio per peril.",
    "Perils are combined without double counting.",
    "Damage ratio × replacement value gives the loss, summed per asset, area and peril.",
]},
}
