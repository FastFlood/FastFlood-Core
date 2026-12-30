# Hail

[All hazards](../RESULTS.md)

How fast hailstones fall, how hard they hit and what they break. The references are the table behind the hail tests of roofs, measurements in Colorado, and roof tests with ice balls. There is no real hail storm yet: that is the most important gap.

| Case | Compared with | Result |
|---|---|---|
| [Fall speed of hailstones](#fall-speed-of-hailstones) | published reference | partly agrees |
| [Impact energy of one hailstone](#impact-energy-of-one-hailstone) | published reference | agrees |
| [Fall speeds measured in the field](#fall-speeds-measured-in-the-field) | real event | agrees |
| [Hail in a storm wind](#hail-in-a-storm-wind) | exact solution | agrees |
| [TORRO hailstorm intensity scale](#torro-hailstorm-intensity-scale) | published reference | agrees |
| [The size where roofs start to break](#the-size-where-roofs-start-to-break) | laboratory | agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## Fall speed of hailstones

*Do hailstones fall at the right speed?*

**Partly agrees.** The model is 5 to 8% slower than the table that roof tests are based on. The growth with size is right.

![Fall speed of hailstones](01_fall_speed.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| fall speed of a 5 cm stone | 29.8 m/s | 32 m/s | ±5% | **no** |
| largest difference over all sizes | 7.93 % |  | at most 10 % | yes |

Compared with: published reference.

Run and compare it: `python run.py hail/01`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [01_fall_speed](../../examples/hail/01_fall_speed), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
```

</details>

- Laurie, J.A.P. (1960). Hail and its effects on buildings. CSIR Research Report 176, Pretoria. Table as printed in Koontz & Crenshaw (2001), Interface, May 2001.

## Impact energy of one hailstone

*Is the energy of the impact right? It grows with the fourth power of the size.*

**Agrees.** The energy grows with the fourth power of the size, as it should for solid balls of ice. The table is up to 30% higher at both ends: its values were read from graphs and do not follow one power.

![Impact energy of one hailstone](02_impact_energy.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| power of the size | 4 | 4 | ±0.05 | yes |
| energy of a 6.4 cm stone | 66.9 J | 71.9 J | ±25% | yes |
| largest factor between model and table | 1.3 |  | at most 2 | yes |

Compared with: published reference.

Run and compare it: `python run.py hail/02`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [02_impact_energy](../../examples/hail/02_impact_energy), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
```

</details>

- Laurie, J.A.P. (1960). Hail and its effects on buildings. CSIR Research Report 176, Pretoria. Table as printed in Koontz & Crenshaw (2001), Interface, May 2001.

## Fall speeds measured in the field

*Do natural hailstones, which are not perfect balls, fall as fast as the model says?*

**Agrees.** Natural hail falls slower than the model says: about a quarter to a half slower in these measurements. Real stones are rough, flattened and partly hollow. The model takes solid, round ice, as the roof tests do, so it is on the safe side.

![Fall speeds measured in the field](03_measured_speeds.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| model over Matson and Huggins at 2 cm | 1.27 |  | 0.9 to 1.35 | yes |
| power of the size | 0.5 | 0.5 | ±0.06 | yes |
| model over Knight and Heymsfield at 2 cm | 1.66 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py hail/03`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [03_measured_speeds](../../examples/hail/03_measured_speeds), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
```

</details>

- Matson, R.J. & Huggins, A.W. (1980). The direct measurement of the sizes, shapes and kinematics of falling hailstones. J. Atmos. Sci. 37, 1107-1125.
- Knight, N.C. & Heymsfield, A.J. (1983). Measurement and interpretation of hailstone density and terminal velocity. J. Atmos. Sci. 40, 1510-1516.

## Hail in a storm wind

*Does wind add to the impact in the right way?*

**Agrees.** The impact speed is the fall speed and the wind added as perpendicular speeds. The model lets a stone reach 85% of the wind speed, so it stays a few percent below the limit where the stone moves as fast as the wind.

![Hail in a storm wind](04_wind_driven.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest speed above the physical limit | 0 % |  | at most 0.5 % | yes |
| largest difference with that limit | 10.6 % |  | at most 15 % | yes |
| extra energy of a 3 cm stone in a wind of 20 m/s | 55.2 % |  |  |  |

Compared with: exact solution.

Run and compare it: `python run.py hail/04`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [04_wind_driven](../../examples/hail/04_wind_driven), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0 -vtout out/01_speed.tif -velout out/01_impact.tif -rawkeout out/01_energy.tif -rawimpactout out/01_storm.tif -torroout out/01_torro.tif -damageout out/01_damage.tif
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 10 -vtout out/02_speed.tif -velout out/02_impact.tif -rawkeout out/02_energy.tif -rawimpactout out/02_storm.tif -torroout out/02_torro.tif -damageout out/02_damage.tif
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 20 -vtout out/03_speed.tif -velout out/03_impact.tif -rawkeout out/03_energy.tif -rawimpactout out/03_storm.tif -torroout out/03_torro.tif -damageout out/03_damage.tif
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 30 -vtout out/04_speed.tif -velout out/04_impact.tif -rawkeout out/04_energy.tif -rawimpactout out/04_storm.tif -torroout out/04_torro.tif -damageout out/04_damage.tif
```

</details>

- Dieling, C., Smith, M. & Beruvides, M. (2020). Review of impact factors of the velocity of large hailstones for laboratory hail impact testing consideration. Geosciences 10, 500.

## TORRO hailstorm intensity scale

*Does each hail size get the class that the scale gives it?*

**Agrees.** Every size gets the class that the scale gives it.

![TORRO hailstorm intensity scale](05_torro.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| sizes in the right class | 93.1 % |  | at least 80 % | yes |
| the same for stones above 5 cm | 97.1 % |  | at least 80 % | yes |

Compared with: published reference.

Run and compare it: `python run.py hail/05`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [05_torro](../../examples/hail/05_torro), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
```

</details>

- TORRO, the Tornado and Storm Research Organisation. The TORRO Hailstorm Intensity Scale, H0 to H10 (Webb, Elsom & Meaden 1986). torro.org.uk/research/hail/hscale

## The size where roofs start to break

*Does damage start at the sizes that broke roofs in tests?*

**Agrees.** In the tests most roofs broke with stones of 3.8 to 5.1 cm. Damage starts just below that range and reaches half at its upper end.

![The size where roofs start to break](06_roof_damage.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| size with 5% damage | 3.66 cm |  | 2.5 to 3.8 cm | yes |
| size with 50% damage | 5.09 cm |  | 3.8 to 6.4 cm | yes |
| damage never falls with size | 0 |  | at least 0 | yes |

Compared with: laboratory.

Run and compare it: `python run.py hail/06`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [06_roof_damage](../../examples/hail/06_roof_damage), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
```

</details>

- Greenfeld, S.H. (1969). Hail resistance of roofing products. Building Science Series 23, National Bureau of Standards, Washington.

## What to improve

| What | Why | Work |
|---|---|---|
| Hail that is not a perfect ball | Real stones fall 20 to 40% slower. A drag that depends on the size (Heymsfield 2018) for the likely value next to the safe one | small |
| A real storm | See the data below | medium |

Repaired in December 2026: small stones no longer damage a roof by their number alone, and the TORRO classes follow the table of the scale up to H10.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| NOAA MESH radar hail size and Storm Prediction Center reports | Size and place of every US storm | now, public domain |
| Swiss hail sensors and the MeteoSwiss app | Size and energy on the ground, storms of June 2021 | now, on request |
| European Severe Weather Database | Hail reports in Europe | now, free for research |
| Insurance claims | Damage against size | with a partner |
