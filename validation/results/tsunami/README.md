# Tsunami

[All hazards](../RESULTS.md)

The cases follow the way of a tsunami. First the sea floor moves (a published check of the theory of faults). Then the wave crosses the ocean (its speed and growth, and the buoys of 2011). At last it reaches the coast: a beach and an island in the laboratory, and the island of Okushiri in 1993. Most of them are in the benchmark set that the US programme NTHMP asks of every tsunami model.

| Case | Compared with | Result |
|---|---|---|
| [A wave that runs up a beach](#a-wave-that-runs-up-a-beach) | laboratory | agrees |
| [A wave around an island](#a-wave-around-an-island) | laboratory | agrees |
| [The sea floor after an earthquake](#the-sea-floor-after-an-earthquake) | exact solution | agrees |
| [From the deep ocean to the shelf](#from-the-deep-ocean-to-the-shelf) | exact solution | agrees |
| [Okushiri, Japan 1993](#okushiri-japan-1993) | real event | agrees |
| [Tohoku, Japan 2011](#tohoku-japan-2011) | real event | agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## A wave that runs up a beach

*How high does a wave climb on a plain beach?*

**Agrees.** The run-up is close to the laboratory, for small waves and for waves that break.

![A wave that runs up a beach](01_beach.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mean difference with the laboratory | 15.3 % |  | at most 20 % | yes |
| wave of 1.85% of the depth | 0.0781 | 0.0769 | ±15% | yes |

Compared with: laboratory.

Run and compare it: `python run.py tsunami/01`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [01_beach](../../examples/tsunami/01_beach), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 3.176992838765118 -waveout out/01_wave.tif -inunout out/01_land.tif -arrivalout out/01_arrival.tif -dout out/01_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_2.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 3.0507393225745534 -waveout out/02_wave.tif -inunout out/02_land.tif -arrivalout out/02_arrival.tif -dout out/02_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_3.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 2.9833527892337997 -waveout out/03_wave.tif -inunout out/03_land.tif -arrivalout out/03_arrival.tif -dout out/03_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_4.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 2.8837984758849298 -waveout out/04_wave.tif -inunout out/04_land.tif -arrivalout out/04_arrival.tif -dout out/04_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_5.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 2.8132570043962755 -waveout out/05_wave.tif -inunout out/05_land.tif -arrivalout out/05_arrival.tif -dout out/05_ground.tif
```

</details>

- Synolakis, C.E. (1987). The runup of solitary waves. J. Fluid Mech. 185, 523-545. doi:10.1017/S002211208700329X
- NTHMP tsunami benchmark problems (Synolakis et al. 2008, Pure Appl. Geophys. 165, 2197-2228). github.com/rjleveque/nthmp-benchmark-problems

## A wave around an island

*Does the wave bend around an island and hit it from behind as well?*

**Agrees.** The wave bends around the island and its two halves meet at the back. The heights around the island are close to the laboratory.

![A wave around an island](02_island.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| highest run-up at the front, over the depth | 0.107 | 0.1 | ±25% | yes |
| run-up at the back | 0.0543 | 0.0703 | ±40% | yes |
| mean difference around the island | 24.9 % |  | at most 30 % | yes |

Compared with: laboratory.

Run and compare it: `python run.py tsunami/02`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [02_island](../../examples/tsunami/02_island), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump.tif -nokajiura -nest off -manning 0.01 -mindepth 0 -blend 0 -duration 3.2 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
```

</details>

- Briggs, M.J. et al. (1995). Laboratory experiments of tsunami runup on a circular island. Pure Appl. Geophys. 144, 569-593. doi:10.1007/BF00874384
- NTHMP tsunami benchmark problems (Synolakis et al. 2008, Pure Appl. Geophys. 165, 2197-2228). github.com/rjleveque/nthmp-benchmark-problems

## The sea floor after an earthquake

*Does the sea floor rise and sink as the theory of faults says?*

**Agrees.** The rise and fall of the sea floor agree with the published check values.

![The sea floor after an earthquake](03_earthquake_source.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| rise by sideways slip, part of the slip | -0.00275 | -0.00275 | ±0.0006 | yes |
| rise by upward slip, part of the slip | -0.0356 | -0.0356 | ±0.002 | yes |

Compared with: exact solution.

Run and compare it: `python run.py tsunami/03`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [03_earthquake_source](../../examples/tsunami/03_earthquake_source), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("TsunamiSource", "dem=dem_in; lon=140.99999999999997; lat=36.14471809881776; mw=8; strike=90; dip=70; rake=0; depth=61.20614758428183; length=60.0; width=40.0; slip=10.0; smooth=false"), "01_");
    Save(RunTool("TsunamiSource", "dem=dem_in; lon=140.99999999999997; lat=36.14471809881776; mw=8; strike=90; dip=70; rake=90; depth=61.20614758428183; length=60.0; width=40.0; slip=10.0; smooth=false"), "02_");
}
```

</details>

- Okada, Y. (1985). Surface deformation due to shear and tensile faults in a half-space. Bull. Seismol. Soc. Am. 75, 1135-1154: table 2, case 2.

## From the deep ocean to the shelf

*Does the wave travel at the right speed, and grow where the sea gets shallow?*

**Agrees.** The wave crosses the ocean at the speed of an aircraft and grows on the slope as Green's law says.

![From the deep ocean to the shelf](04_ocean_to_shelf.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| speed over 4000 m of water | 200 m/s | 198 m/s | ±6% | yes |
| largest error of the height on the slope | 1.9 % |  | at most 10 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py tsunami/04`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [04_ocean_to_shelf](../../examples/tsunami/04_ocean_to_shelf), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump.tif -nokajiura -nest off -manning 0 -mindepth 0 -blend 0 -duration 90 -historyout inputs/set_1 -framedt 60 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
```

</details>

- Green, G. (1838). On the motion of waves in a variable canal of small depth and width. Trans. Camb. Philos. Soc. 6, 457-462.
- The speed of a long wave is the square root of gravity times depth.

## Okushiri, Japan 1993

*How high did the tsunami climb on the island next to the earthquake?*

**Agrees.** On average the measured heights are 1.06 times the modelled ones. Tsunami services ask for 0.8 to 1.2 with a scatter below 1.6. The cells are 150 m wide, from a chart of 300 m. They cannot show the narrow valley at Monai, where the water climbed 30 m, nor the steep shore.

![Okushiri, Japan 1993](05_okushiri_1993.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| geometric mean of observed over model (Aida's K) | 1.06 |  | 0.8 to 1.2 | yes |
| scatter (Aida's kappa) | 1.51 |  | at most 1.6 | yes |
| points measured | 93 |  |  |  |
| highest at one of these points | 14.7 m | 31.7 m |  |  |

Compared with: real event.

Run and compare it: `python run.py tsunami/05`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [05_okushiri_1993](../../examples/tsunami/05_okushiri_1993), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasttsunami -dem inputs/island.tif -bathy ../../../data/tsunami/okushiri/dem.tif -displacement ../../../data/tsunami/okushiri/source.tif -nest on -nodispersive -mindepth 0 -blend 0 -duration 18 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
```

</details>

- Takahashi, T. et al. (1995). Source models for the 1993 Hokkaido Nansei-Oki earthquake tsunami. Pure Appl. Geophys. 144, 747-767. doi:10.1007/BF00874393
- NTHMP tsunami benchmark problems (Synolakis et al. 2008, Pure Appl. Geophys. 165, 2197-2228). github.com/rjleveque/nthmp-benchmark-problems

## Tohoku, Japan 2011

*When did the wave pass the buoys in the ocean, and how high was it?*

**Agrees.** The top of the wave passes the four buoys within 3 minutes of the measured time, after up to an hour and a half. Its height is 1.03 times the measured one on average. After the wave the sea goes back to its level.

![Tohoku, Japan 2011](06_tohoku_2011.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest error of the time of the top | 2.55 min |  | at most 5 min | yes |
| height of the top, model over buoy, mean of four | 1.03 |  | 0.75 to 1.25 | yes |
| largest error of a single top | 32.5 % |  | at most 40 % | yes |
| level at the end of the run, mean of the four | 0.002 m |  | -0.1 to 0.1 m | yes |

Compared with: real event.

Run and compare it: `python run.py tsunami/06`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [06_tohoku_2011](../../examples/tsunami/06_tohoku_2011), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasttsunami -dem ../../../data/tsunami/tohoku/dem.tif -bathy ../../../data/tsunami/tohoku/dem.tif -displacement ../../../data/tsunami/tohoku/source.tif -nodispersive -nest off -duration 130 -historyout inputs/set_1 -framedt 60 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
```

</details>

- Fujii, Y. et al. (2011). Tsunami source of the 2011 off the Pacific coast of Tohoku earthquake. Earth Planets Space 63, 815-820. doi:10.5047/eps.2011.06.010
- MacInnes, B.T. et al. (2013). Comparison of earthquake source models for the 2011 Tohoku event using tsunami simulations and near-field observations. Bull. Seismol. Soc. Am. 103, 1256-1274. Data: github.com/rjleveque/tohoku2011-paper1
- NOAA DART buoys 21401, 21413, 21418 and 21419.

## What to improve

| What | Why | Work |
|---|---|---|
| Let a wave enter through the edge of the map | Two more NTHMP cases (Monai Valley, Hilo harbour) give the wave at the edge. The program can only start from a source | medium |
| Slip that is not even | One rectangle with one slip is a rough picture of a large earthquake. Real source models are already read as a map | small |

Repaired in December 2026: a fine coast inside a source that is given as a map, the time step in the deep ocean, which makes the run of 2011 almost six times as fast, and the open edges of the sea, where the water used to run out behind a wave. [FIXES.md](../../FIXES.md) tells how.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| Survey of the 2011 Tohoku tsunami, more than 5000 heights | Run-up along 2000 km of coast | now, coastal.jp/tsunami2011 |
| NOAA NCEI tsunami database and DART buoys | Any event since 2005 | now |
| Monai Valley, NTHMP problem 7 | Run-up in a narrow valley, with video of the laboratory | now, needs waves at the edge |
| SMART cables with pressure sensors | Waves in the open ocean at many points | from about 2027 |
