# Coastal waves and surge

[All hazards](../RESULTS.md)

Five cases for waves near the shore: how long they are, whether they keep their height, how they grow and break, how high they climb a beach, and how far a surge floods low land. Each has an exact or a well-tested answer. `fastcoast` itself is still a place holder, so the cases test the tool *Coastal waves and flooding*.

| Case | Compared with | Result |
|---|---|---|
| [Long and short waves](#long-and-short-waves) | exact solution | agrees |
| [Waves that keep their height](#waves-that-keep-their-height) | exact solution | partly agrees |
| [Waves that run up a beach](#waves-that-run-up-a-beach) | laboratory | agrees |
| [Waves that grow and break](#waves-that-grow-and-break) | exact solution | agrees |
| [A storm surge over low land](#a-storm-surge-over-low-land) | exact solution | agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## Long and short waves

*Do short waves lag behind long ones, as they do at sea?*

**Agrees.** The length of the waves is right, also for short waves that do not feel the whole depth. Plain flood models get these wrong.

![Long and short waves](01_wave_length.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest error of the length, waves of 8 s and longer | 3.43 % |  | at most 5 % | yes |
| largest error, waves of 5 and 6 s | 4 % |  | at most 10 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py coast/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_wave_length](../../examples/coast/01_wave_length), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/01_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=5.0; duration=88.67049166548482"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_2; folder=out/02_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=6.0; duration=117.29452829171784"), "02_");
    DataLoad("inputs/dem_3.tif", "dem_in_3");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_3; folder=out/03_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=8.0; duration=171.79593389959746"), "03_");
    DataLoad("inputs/dem_4.tif", "dem_in_4");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_4; folder=out/04_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=10.0; duration=223.83391430919272"), "04_");
    DataLoad("inputs/dem_5.tif", "dem_in_5");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_5; folder=out/05_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=14.0; duration=324.46945030490696"), "05_");
    // and more, see run.as
```

</details>

- Airy, G.B. (1845). Tides and waves. The linear theory of water waves, as in Dean, R.G. & Dalrymple, R.A. (1991), Water wave mechanics for engineers and scientists.

## Waves that keep their height

*Does a wave lose height on its way when nothing slows it down?*

**Partly agrees.** Waves lose height on their way, with 25 cells to a wave, the short ones most. Close to the shore this matters little. For a wide bay use smaller cells or start the waves nearer to the coast.

![Waves that keep their height](02_wave_height.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| height lost over ten wave lengths, waves of 12 s | 16.3 % |  | at most 10 % | **no** |
| height lost over ten wave lengths, waves of 6 s | 17.3 % |  | at most 20 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py coast/02`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [02_wave_height](../../examples/coast/02_wave_height), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/01_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=12; duration=274.5382575702292"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in_2; folder=out/02_frames; edge=west; manning=0; frames=40; wave_height=0.5; wave_period=6; duration=117.29452829171784"), "02_");
}
```

</details>

- Airy, G.B. (1845). Tides and waves. The linear theory of water waves, as in Dean, R.G. & Dalrymple, R.A. (1991), Water wave mechanics for engineers and scientists.
- Without friction and on an even bed a wave keeps its height.

## Waves that run up a beach

*How high do waves reach on a beach?*

**Agrees.** The waves reach as high as in the wave flumes, and higher waves reach higher.

![Waves that run up a beach](03_beach_run_up.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mean difference with Hunt's rule | 9.15 % |  | at most 25 % | yes |
| waves of 1 m | 1.1 m | 1.25 m | ±25% | yes |

Compared with: laboratory.

Run and compare it: `python run.py coast/03`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [03_beach_run_up](../../examples/coast/03_beach_run_up), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/01_frames; edge=west; manning=0.02; frames=40; wave_height=0.5; wave_period=10.0; duration=240"), "01_");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/02_frames; edge=west; manning=0.02; frames=40; wave_height=1.0; wave_period=10.0; duration=240"), "02_");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/03_frames; edge=west; manning=0.02; frames=40; wave_height=1.5; wave_period=10.0; duration=240"), "03_");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/04_frames; edge=west; manning=0.02; frames=40; wave_height=2.0; wave_period=10.0; duration=240"), "04_");
}
```

</details>

- Hunt, I.A. (1959). Design of seawalls and breakwaters. J. Waterw. Harb. Div. 85, 123-152: the run-up is the height times the breaker number.
- Stockdon, H.F. et al. (2006). Empirical parameterization of setup, swash, and runup. Coast. Eng. 53, 573-588. doi:10.1016/j.coastaleng.2005.12.005

## Waves that grow and break

*Do waves grow in front of the beach and then break?*

**Agrees.** The waves grow as the sea gets shallow and lose their height where they break.

![Waves that grow and break](04_shoaling.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| crest at 4 m deep, over the crest offshore | 1.49 | 1.21 | ±25% | yes |
| the crest grows before it breaks | 1.71 |  | at least 1.1 | yes |
| highest crest over the depth where it breaks | 0.748 |  | 0.4 to 1 | yes |

Compared with: exact solution.

Run and compare it: `python run.py coast/04`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [04_shoaling](../../examples/coast/04_shoaling), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/frames; edge=west; manning=0; frames=40; wave_height=1.0; wave_period=12.0; duration=300"), "");
}
```

</details>

- Airy, G.B. (1845). Tides and waves. The linear theory of water waves, as in Dean, R.G. & Dalrymple, R.A. (1991), Water wave mechanics for engineers and scientists.
- McCowan, J. (1894). On the highest wave of permanent type. Philos. Mag. 38, 351-358: waves break at about 0.78 of the depth.

## A storm surge over low land

*Does the water stop where the land is as high as the surge?*

**Agrees.** The surge fills the low land up to its own level. The first push runs a little higher.

![A storm surge over low land](05_surge.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| height of the land that is reached | 1.93 m | 2 m | ±0.4 m | yes |
| level of the sea at the end | 2 m | 2 m | ±0.1 m | yes |

Compared with: exact solution.

Run and compare it: `python run.py coast/05`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [05_surge](../../examples/coast/05_surge), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SimulateCoastalWaves", "dem=dem_in; folder=out/frames; edge=west; manning=0.02; frames=40; wave_height=0; surge=2.0; duration=2400"), "");
}
```

</details>

- Still water is level: a slow surge floods the land up to its own height.

## What to improve

| What | Why | Work |
|---|---|---|
| Less loss of height on the way | Waves lose about a sixth of their height in ten wave lengths. A scheme of higher order for the waves would keep it | medium |
| Irregular waves | Storms bring a mix of waves. Rules for beaches use the highest 2%. The tool makes one regular wave | medium |
| A real storm surge | No case tests wind and air pressure that push up the sea. FastCoast needs that part first | large |
| Waves around an obstacle | The shoal of Berkhoff (1982) tests bending of waves and is free in FUNWAVE-TVD | small |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| USGS Data Series 602, run-up on 10 beaches (Stockdon) | Run-up on real beaches, the source of the most used rule | now, public domain |
| USACE Field Research Facility, Duck | Waves, levels and beach profiles over decades | now |
| GESLA-3 tide gauges | Surge at more than 5000 gauges | now |
| Heidarzadeh et al. (2018), 19 run-up heights on Dominica | Maria's surge and waves, 1.0 to 3.7 m | now, needs the waves offshore |
