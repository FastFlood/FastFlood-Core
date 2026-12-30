# Noise

[All hazards](../RESULTS.md)

Sound that fades with distance, along a road and from one machine, in all directions, behind a wall and over soft ground. The references are physics, the rule of Maekawa for walls and the official European test cases.

| Case | Compared with | Result |
|---|---|---|
| [Noise next to a long road](#noise-next-to-a-long-road) | exact solution | agrees |
| [Noise of one machine](#noise-of-one-machine) | exact solution | agrees |
| [The same road in other directions](#the-same-road-in-other-directions) | exact solution | agrees |
| [Behind a noise barrier](#behind-a-noise-barrier) | published reference | agrees |
| [Over hard and soft ground](#over-hard-and-soft-ground) | published reference | partly agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## Noise next to a long road

*How much quieter is it further from a road?*

**Agrees.** The noise of a road fades as it should.

![Noise next to a long road](01_road.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| from 50 to 200 m | -7.45 dB | -7.3 dB | ±1 dB | yes |
| from 50 to 800 m | -17.6 dB | -18.1 dB | ±2 dB | yes |

Compared with: exact solution.

Run and compare it: `python run.py noise/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_road](../../examples/noise/01_road), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0"), "");
}
```

</details>

- Reken- en meetvoorschrift geluid 2012, bijlage III (the Dutch rules for road noise). wetten.overheid.nl
- A long line of sources loses 3 dB with every doubling of the distance, the air takes a little more.

## Noise of one machine

*And from a single source, such as a pump or a wind turbine?*

**Agrees.** With the option for single sources the sound loses 6 dB with every doubling of the distance, as it should. Without it a source counts as a piece of a road, which loses 3 dB.

![Noise of one machine](02_single_source.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| from 50 to 200 m | -14.1 dB | -12.9 dB | ±1.5 dB | yes |
| from 50 to 800 m | -29.7 dB | -27.8 dB | ±3 dB | yes |

Compared with: exact solution.

Run and compare it: `python run.py noise/02`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [02_single_source](../../examples/noise/02_single_source), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0; points=true"), "");
}
```

</details>

- ISO 9613-2 (1996). Acoustics: attenuation of sound during propagation outdoors, part 2.

## The same road in other directions

*Does the noise depend on the direction of the road on the map?*

**Agrees.** The direction of a road matters little.

![The same road in other directions](03_all_directions.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| difference between the loudest and the quietest direction, at 200 m | 1.26 dB |  | at most 2 dB | yes |

Compared with: exact solution.

Run and compare it: `python run.py noise/03`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [03_all_directions](../../examples/noise/03_all_directions), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0"), "01_");
    DataLoad("inputs/sources_2.tif", "sources_in_3");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_3; background=0; bounces=1; ground=0"), "02_");
    DataLoad("inputs/sources_3.tif", "sources_in_4");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_4; background=0; bounces=1; ground=0"), "03_");
    DataLoad("inputs/sources_4.tif", "sources_in_5");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in_5; background=0; bounces=1; ground=0"), "04_");
    DataLoad("inputs/sources_5.tif", "sources_in_6");
    // and more, see run.as
```

</details>

- The level next to a long straight road is the same whatever its direction.

## Behind a noise barrier

*How much quieter is it behind a wall along the road?*

**Agrees.** The screening depends on where the wall stands on the grid. With an even number of cells between road and wall it is 7 dB, with an odd number 7 dB, where Maekawa's rule gives 7 dB. Some of the 16 directions step over two cells at a time and miss a wall of one cell. Checking the cells in between would close the gap.

![Behind a noise barrier](04_barrier.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| wall of 4 m, 40 m from the road | 7.96 dB | 7.66 dB | ±3 dB | yes |
| the same wall at 30 m | 9.07 dB | 8.48 dB | ±3 dB | yes |
| largest jump when the wall moves by one cell | 1.6 dB |  | at most 3 dB | yes |

Compared with: published reference.

Run and compare it: `python run.py noise/04`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [04_barrier](../../examples/noise/04_barrier), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0"), "01_");
    DataLoad("inputs/barriers.tif", "barriers_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in; background=0; bounces=1; ground=0"), "02_");
    DataLoad("inputs/barriers_2.tif", "barriers_in_4");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_4; background=0; bounces=1; ground=0"), "03_");
    DataLoad("inputs/barriers_3.tif", "barriers_in_5");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; barriers=barriers_in_5; background=0; bounces=1; ground=0"), "04_");
    DataLoad("inputs/barriers_4.tif", "barriers_in_6");
    // and more, see run.as
```

</details>

- Maekawa, Z. (1968). Noise reduction by screens. Appl. Acoust. 1, 157-173. doi:10.1016/0003-682X(68)90020-0
- ISO 9613-2 (1996). Acoustics: attenuation of sound during propagation outdoors, part 2.

## Over hard and soft ground

*How much sound does grass take away, compared with asphalt?*

**Partly agrees.** The effect of soft ground differs from the official European test cases.

![Over hard and soft ground](05_ground.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| half soft ground, compared with hard | -1.41 dB | -2.84 dB | ±1.5 dB | yes |
| soft ground, compared with hard | -2.83 dB | -4.97 dB | ±1.5 dB | **no** |

Compared with: published reference.

Run and compare it: `python run.py noise/05`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [05_ground](../../examples/noise/05_ground), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/sources.tif", "sources_in");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0"), "01_");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=0.5"), "02_");
    Save(RunTool("NoiseRayTrace", "dem=dem_in; sources=sources_in; background=0; bounces=1; ground=1"), "03_");
}
```

</details>

- ISO/TR 17534-4 (2020), test cases TC01 to TC03 for CNOSSOS-EU, as in the tests of NoiseModelling (Université Gustave Eiffel). github.com/Universite-Gustave-Eiffel/NoiseModelling

## What to improve

| What | Why | Work |
|---|---|---|
| Soft ground | It takes 3 dB away where the European cases give 5 dB | small |
| Sound per tone | One number in dB(A) hides that low tones pass walls. Octave bands as in CNOSSOS | large |

Repaired in December 2026: walls of one cell are no longer missed, and a single machine can count as one source. [FIXES.md](../../FIXES.md) tells how.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| ISO/TR 17534-4, all 28 test cases | Hills, buildings, side paths and reflections | now, values in NoiseModelling |
| EU noise maps under the Environmental Noise Directive | Lden along roads and railways in cities | now, EEA |
| Bruitparif (Paris) and RIVM (the Netherlands) | Sound that was measured all year | now, open |
