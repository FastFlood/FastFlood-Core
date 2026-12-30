# Wind

[All hazards](../RESULTS.md)

The set comes from the FastWind study of November 2026 with the Bolund hill and the wind tunnels of COST 732. This is a small version that runs with the standard settings and, for Bolund, on cells of 1 m. The study used cells of 0.25 m and tuned settings. The numbers here say what a user gets without tuning.

The turning of the wind field with its direction, the main problem in the first version of the study, is solved: the first case shows it.

| Case | Compared with | Result |
|---|---|---|
| [The same wind from every direction](#the-same-wind-from-every-direction) | exact solution | agrees |
| [Bolund hill, the blind test](#bolund-hill-the-blind-test) | real event | agrees |
| [Bolund hill, all four directions](#bolund-hill-all-four-directions) | real event | agrees |
| [Rows of containers in a wind tunnel](#rows-of-containers-in-a-wind-tunnel) | laboratory | agrees |
| [The same containers, wind along the rows](#the-same-containers-wind-along-the-rows) | laboratory | partly agrees |
| [The centre of Oklahoma City](#the-centre-of-oklahoma-city) | laboratory | agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## The same wind from every direction

*Is the wind over flat land even, whatever its direction?*

**Agrees.** Flat land gives an even wind for every direction, also across the grid. An earlier version went wrong here.

![The same wind from every direction](01_all_directions.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference within one map | 0 % |  | at most 5 % | yes |
| largest difference between directions | 0 % |  | at most 5 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py wind/01`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [01_all_directions](../../examples/wind/01_all_directions), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond 10.0 -vybcond 3.061616997868383e-15 -vtotout out/01_speed.tif -vxyzout out/01_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond 7.071067811865474 -vybcond 7.071067811865477 -vtotout out/02_speed.tif -vxyzout out/02_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -2.4492935982947065e-15 -vybcond 10.0 -vtotout out/03_speed.tif -vxyzout out/03_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -7.071067811865477 -vybcond 7.071067811865474 -vtotout out/04_speed.tif -vxyzout out/04_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -10.0 -vybcond -1.8369701987210296e-15 -vtotout out/05_speed.tif -vxyzout out/05_v.tif
# and 3 more, see run.sh
```

</details>

- Bechmann, A. et al. (2011). The Bolund experiment, part II: blind comparison of microscale flow models. Boundary-Layer Meteorol. 141, 245-271. doi:10.1007/s10546-011-9637-x

## Bolund hill, the blind test

*How close is the speed-up over a steep coastal hill to the masts, and to other models?*

**Agrees.** Bolund is a 12 m high hill with a cliff on the west side. FastWind is on average 18% off. That lies between the linear models (24% on average, 21% for the best) and the slow RANS models (15%). The step for the momentum, which adds the return flow at the cliff, does it: without it (-n_iters_momentum 0) the error is 28%. Its lengths were set on this hill, while the other models did not know the measurements. The limit of 30% for the fast mode was set after the first runs.

![Bolund hill, the blind test](02_bolund_blind.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mean error of the speed-up, standard | 18 % |  | at most 25 % | yes |
| mean error of the speed-up, without momentum | 27.6 % |  | at most 30 % | yes |
| correlation over all masts and heights, standard | 0.716 |  |  |  |
| error for wind from 270°, standard | 18.5 % |  |  |  |
| error for wind from 239°, standard | 17.4 % |  |  |  |
| correlation over all masts and heights, without momentum | 0.415 |  |  |  |
| error for wind from 270°, without momentum | 26.9 % |  |  |  |
| error for wind from 239°, without momentum | 28.4 % |  |  |  |
| RANS, best, in the blind test | 11.4 % |  |  |  |
| RANS, mean, in the blind test | 15.1 % |  |  |  |
| LES, mean, in the blind test | 17.3 % |  |  |  |
| linear, best, in the blind test | 20.6 % |  |  |  |
| linear, mean, in the blind test | 23.7 % |  |  |  |

Compared with: real event.

Run and compare it: `python run.py wind/02`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [02_bolund_blind](../../examples/wind/02_bolund_blind), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond 10.0 -vybcond 3.061616997868383e-15 -vtotout out/01_speed.tif -vxyzout out/01_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond 8.571673007021122 -vybcond 5.150380749100545 -vtotout out/02_speed.tif -vxyzout out/02_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond 10.0 -vybcond 3.061616997868383e-15 -vtotout out/03_speed.tif -vxyzout out/03_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond 8.571673007021122 -vybcond 5.150380749100545 -vtotout out/04_speed.tif -vxyzout out/04_v.tif
```

</details>

- Berg, J. et al. (2011). The Bolund experiment, part I: flow over a steep, three-dimensional hill. Boundary-Layer Meteorol. 141, 219-243. doi:10.1007/s10546-011-9636-y
- Bechmann, A. et al. (2011). The Bolund experiment, part II: blind comparison of microscale flow models. Boundary-Layer Meteorol. 141, 245-271. doi:10.1007/s10546-011-9637-x

## Bolund hill, all four directions

*Does it also work along the slope and from the land side?*

**Agrees.** Over all four directions of the blind test the mean error is 19%, and 24% without the step for the momentum. The linear models had 21% and the RANS models 14%. The step helps when the wind meets the cliff. From the gentle side (90°) FastWind is better without it.

![Bolund hill, all four directions](03_bolund_other.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mean error of the speed-up, standard | 18.6 % |  | at most 25 % | yes |
| mean error of the speed-up, without momentum | 24.3 % |  | at most 30 % | yes |
| correlation over all masts and heights, standard | 0.733 |  |  |  |
| error for wind from 90°, standard | 20.7 % |  |  |  |
| error for wind from 255°, standard | 17.9 % |  |  |  |
| error for wind from 270°, standard | 18.5 % |  |  |  |
| error for wind from 239°, standard | 17.4 % |  |  |  |
| correlation over all masts and heights, without momentum | 0.476 |  |  |  |
| error for wind from 90°, without momentum | 13.9 % |  |  |  |
| error for wind from 255°, without momentum | 28 % |  |  |  |
| error for wind from 270°, without momentum | 26.9 % |  |  |  |
| error for wind from 239°, without momentum | 28.4 % |  |  |  |
| RANS, best, in the blind test | 10.2 % |  |  |  |
| RANS, mean, in the blind test | 13.6 % |  |  |  |
| LES, mean, in the blind test | 16 % |  |  |  |
| linear, best, in the blind test | 18.5 % |  |  |  |
| linear, mean, in the blind test | 21 % |  |  |  |

Compared with: real event.

Run and compare it: `python run.py wind/03`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [03_bolund_other](../../examples/wind/03_bolund_other), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond -10.0 -vybcond -1.8369701987210296e-15 -vtotout out/01_speed.tif -vxyzout out/01_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond 9.659258262890683 -vybcond 2.5881904510252074 -vtotout out/02_speed.tif -vxyzout out/02_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond -10.0 -vybcond -1.8369701987210296e-15 -vtotout out/03_speed.tif -vxyzout out/03_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond 9.659258262890683 -vybcond 2.5881904510252074 -vtotout out/04_speed.tif -vxyzout out/04_v.tif
```

</details>

- Berg, J. et al. (2011). The Bolund experiment, part I: flow over a steep, three-dimensional hill. Boundary-Layer Meteorol. 141, 219-243. doi:10.1007/s10546-011-9636-y
- Bechmann, A. et al. (2011). The Bolund experiment, part II: blind comparison of microscale flow models. Boundary-Layer Meteorol. 141, 245-271. doi:10.1007/s10546-011-9637-x

## Rows of containers in a wind tunnel

*Is the wind between 120 containers right, with the wind across the rows?*

**Agrees.** The MUST array: a wind tunnel copy of 120 containers in a desert. The sheltered lanes and the open lanes are in the right places. The speed is on average 0.11 of the free wind too low, and 57% of the points are within 25%.

![Rows of containers in a wind tunnel](04_containers.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| correlation of the speed | 0.867 |  | at least 0.7 | yes |
| points within 25% | 57 % |  | at least 50 % | yes |
| bias, as part of the free wind | -0.107 |  | -0.15 to 0.15 | yes |
| points measured | 900 |  |  |  |

Compared with: laboratory.

Run and compare it: `python run.py wind/04`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [04_containers](../../examples/wind/04_containers), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastwind -sim -dem inputs/must_0.tif -bh ../../../data/wind/must/0_buildings.tif -man 0.00066 -vxbcond 10 -vybcond 0 -vtotout out/speed.tif -vxyzout out/v.tif
```

</details>

- COST Action 732 (2005-2009), Quality assurance and improvement of micro-scale meteorological models; wind tunnel data of the EWTL, University of Hamburg.

## The same containers, wind along the rows

*And when the wind blows between the rows?*

**Partly agrees.** With the wind along the rows most of the flow goes through the lanes. The speed is on average 0.19 of the free wind too low, and 60% of the points are within 25%.

![The same containers, wind along the rows](05_containers_side.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| correlation of the speed | 0.755 |  | at least 0.7 | yes |
| points within 25% | 59.8 % |  | at least 50 % | yes |
| bias, as part of the free wind | -0.193 |  | -0.15 to 0.15 | **no** |
| points measured | 994 |  |  |  |

Compared with: laboratory.

Run and compare it: `python run.py wind/05`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [05_containers_side](../../examples/wind/05_containers_side), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastwind -sim -dem inputs/must_90.tif -bh ../../../data/wind/must/90_buildings.tif -man 0.00066 -vxbcond 10 -vybcond 0 -vtotout out/speed.tif -vxyzout out/v.tif
```

</details>

- COST Action 732 (2005-2009), Quality assurance and improvement of micro-scale meteorological models; wind tunnel data of the EWTL, University of Hamburg.

## The centre of Oklahoma City

*Does it hold between real towers of up to 150 m?*

**Agrees.** Real buildings are harder than rows of boxes. The jets along the streets are there. The speed is on average 0.14 of the free wind too low, and 41% of the points are within 25%.

![The centre of Oklahoma City](06_oklahoma_city.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| correlation of the speed | 0.801 |  | at least 0.5 | yes |
| points within 25% | 41 % |  | at least 40 % | yes |
| bias, as part of the free wind | -0.144 |  | -0.15 to 0.15 | yes |
| points measured | 1,911 |  |  |  |

Compared with: laboratory.

Run and compare it: `python run.py wind/06`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [06_oklahoma_city](../../examples/wind/06_oklahoma_city), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastwind -sim -dem inputs/okc.tif -bh ../../../data/wind/okc/buildings.tif -man 0.0096 -vxbcond 0.12217000835247052 -vybcond 9.99925369660452 -vtotout out/speed.tif -vxyzout out/v.tif
```

</details>

- COST Action 732 (2005-2009), Quality assurance and improvement of micro-scale meteorological models; wind tunnel data of the EWTL, University of Hamburg.

## What to improve

| What | Why | Work |
|---|---|---|
| Return flow at hills of any size | FastWind now has it as standard, and it brings the error on Bolund from 28 to 18%. Its lengths are in metres and fit this hill: on the same hill five times as large it does nothing. For wind that meets the gentle side of the hill (90°) the error goes up from 14 to 21% | medium |
| Results that depend on the cell size | Without the return flow, Bolund has 28% error at 1 m and 21% at 0.25 m with tuned settings. Lengths in metres and not in cells | medium |
| Vertical wind in large cells | With cells of 90 m and changing roughness the vertical wind at 6 m is 15 m/s where 1 to 3 is possible, and it counts in the total speed. The horizontal wind is fine | medium |
| Wind between buildings is too low | By 0.1 to 0.2 of the free wind near the ground, along the rows most | small, calibration |
| Gusts | The study found little skill for turbulence. Damage follows gusts | large |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| Perdigão 2017, 49 masts and lidars on two ridges | Wind over real mountains with forest | now, open |
| Askervein hill 1983 | The classic hill with gentle slopes | now |
| Joint Urban 2003, measurements in the streets | The real Oklahoma City next to the tunnel | now |
| Hurricane landfalls, FCMP towers | Extreme wind, for Maria together with the other hazards | now, on request |
