# Drought

[All hazards](../RESULTS.md)

FastDrought measures drought with the SPEI, the balance of rain and evaporation on a common scale. The cases test how the index moves when the rain changes, how rare a drought of once in 50 years is in a century of records, a real drought in Kansas, and the extra evaporation in a warmer climate.

| Case | Compared with | Result |
|---|---|---|
| [Less rain in a dry month](#less-rain-in-a-dry-month) | published reference | agrees |
| [The drought of once in 50 years](#the-drought-of-once-in-50-years) | real event | agrees |
| [Kansas in the drought of 2011](#kansas-in-the-drought-of-2011) | real event | agrees |
| [The same drought, two degrees warmer](#the-same-drought-two-degrees-warmer) | published reference | agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## Less rain in a dry month

*What does 20 mm less rain do to a month that was dry already?*

**Agrees.** The index moves along the fitted distribution, as in the definition of the SPEI. A dry month falls faster than a normal one.

![Less rain in a dry month](01_dry_becomes_drier.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference of the index | 0.00487 |  | at most 0.05 | yes |

Compared with: published reference.

Run and compare it: `python run.py drought/01`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [01_dry_becomes_drier](../../examples/drought/01_dry_becomes_drier), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 10 -alpha 120.0 -beta 4.0 -gamma -170.0 -sm 0.25 -rainmult 0.8 -speiout out/spei.tif -tableout out/events.csv
```

</details>

- Vicente-Serrano, S.M., Beguería, S. & López-Moreno, J.I. (2010). A multiscalar drought index sensitive to global warming: the standardized precipitation evapotranspiration index. J. Climate 23, 1696-1718. doi:10.1175/2009JCLI2909.1

## The drought of once in 50 years

*Is the driest month of 50 years as extreme as in a century of records?*

**Agrees.** The model reads the index of a return period from the normal distribution, with six independent months in a year. Over 108 years in 11 cities on five continents that comes out close to the records.

![The drought of once in 50 years](02_once_in_fifty_years.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| index of once in 50 years | -2.71 | -2.65 | ±0.3 | yes |
| lowest of the 11 cities | -3.15 |  |  |  |
| highest of the 11 cities | -2.17 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py drought/02`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [02_once_in_fifty_years](../../examples/drought/02_once_in_fifty_years), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 1 -alpha 120 -beta 4 -gamma -170 -sm 0.25 -speiout out/spei.tif -tableout out/events.csv
```

</details>

- Vicente-Serrano, S.M., Beguería, S. & López-Moreno, J.I. (2010). A multiscalar drought index sensitive to global warming: the standardized precipitation evapotranspiration index. J. Climate 23, 1696-1718. doi:10.1175/2009JCLI2909.1
- Beguería, S. & Vicente-Serrano, S.M., R package SPEI: the monthly water balance of 11 cities from 1900, and the weather of Wichita, Kansas, from 1980.

## Kansas in the drought of 2011

*Does the model count the length and the size of a real drought right?*

**Agrees.** The hot summer of 2011 stands out, with the driest month and the lack of water that the station recorded.

![Kansas in the drought of 2011](03_kansas_2011.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference of the driest month | 0.00386 |  | at most 0.1 | yes |
| lack of water in 2011 | 487 mm | 475 mm | ±25% | yes |
| months in drought in 2011 | 3 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py drought/03`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [03_kansas_2011](../../examples/drought/03_kansas_2011), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 5 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -speiout out/spei.tif -tableout out/events.csv
```

</details>

- Vicente-Serrano, S.M., Beguería, S. & López-Moreno, J.I. (2010). A multiscalar drought index sensitive to global warming: the standardized precipitation evapotranspiration index. J. Climate 23, 1696-1718. doi:10.1175/2009JCLI2909.1
- Beguería, S. & Vicente-Serrano, S.M., R package SPEI: the monthly water balance of 11 cities from 1900, and the weather of Wichita, Kansas, from 1980.

## The same drought, two degrees warmer

*How much more water does warmer air take?*

**Agrees.** FastDrought lets the evaporation grow by 2.8% per degree. That is within the range of the climate models.

![The same drought, two degrees warmer](04_warming.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| more evaporation per degree of warming | 2.75 % |  | 1.5 to 4 % | yes |

Compared with: published reference.

Run and compare it: `python run.py drought/04`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [04_warming](../../examples/drought/04_warming), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 1.0 -speiout out/01_spei.tif -tableout out/01_events.csv
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_2 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 2.0 -speiout out/02_spei.tif -tableout out/02_events.csv
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_3 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 3.0 -speiout out/03_spei.tif -tableout out/03_events.csv
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_4 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 4.0 -speiout out/04_spei.tif -tableout out/04_events.csv
```

</details>

- Scheff, J. & Frierson, D.M.W. (2014). Scaling potential evapotranspiration with greenhouse warming. J. Climate 27, 1539-1558. doi:10.1175/JCLI-D-13-00233.1
- Beguería, S. & Vicente-Serrano, S.M., R package SPEI: the monthly water balance of 11 cities from 1900, and the weather of Wichita, Kansas, from 1980.

## What to improve

| What | Why | Work |
|---|---|---|
| Evaporation by climate zone | The extra evaporation per °C is one number for the whole world. The climate models differ from 1.5 to 4% between regions | small |
| One distribution for all months | A dry July and a dry January are not the same. The R package fits every month apart | medium |
| Say when the events are not real | Without event files the program makes up events and says little about it. That should be a clear warning | small |
| Drought over seasons | The return periods are for single months. Farmers and water managers look at 3 to 12 months | medium |

Repaired in December 2026: evaporation rises by 2.75% per °C, the middle of what climate models give (Scheff and Frierson 2014). It was 5%.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| SPEIbase, global from 1901 | The index anywhere on Earth | now, open |
| US Drought Monitor | Drought classes week by week since 2000 | now |
| GRACE-FO satellites | Water that is missing in the ground | now, NASA |
| EM-DAT and FAO crop statistics | Damage by drought, for the risk part | now, free for research |
