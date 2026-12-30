# Floods

[All hazards](../RESULTS.md)

Two cases have an exact answer: a dam that breaks and a river with a steady flow. They test the dynamic water solver and the fast method. Then come ten real floods, five in large rivers and five flash floods or a mix. They are a selection from the 281 floods of the global validation of FastFlood.

The real floods need a key, because FastFlood downloads the terrain and the discharges. Set `FASTHAZARD_KEY` to run them. Without a key the page shows the observed flood and the scores of the global validation.

| Case | Compared with | Result |
|---|---|---|
| [A dam that breaks](#a-dam-that-breaks) | exact solution | agrees |
| [A river with a steady flow](#a-river-with-a-steady-flow) | exact solution | agrees |
| [Iowa, USA, 2010](#iowa-usa-2010) | real event | needs a key |
| [Petropavl, Kazakhstan, 2024](#petropavl-kazakhstan-2024) | real event | needs a key |
| [St. John River, NB, Canada, 2019](#st-john-river-nb-canada-2019) | real event | needs a key |
| [Rockhampton, Australia, 2011](#rockhampton-australia-2011) | real event | needs a key |
| [Xai-Xai, Mozambique, 2026](#xai-xai-mozambique-2026) | real event | needs a key |
| [Limburg, Netherlands, 2021](#limburg-netherlands-2021) | real event | needs a key |
| [Tropical Storm Lee, United States, 2011](#tropical-storm-lee-united-states-2011) | real event | needs a key |
| [Hurricane Maria, Puerto Rico, 2017](#hurricane-maria-puerto-rico-2017) | real event | needs a key |
| [West Virginia, United States, 2016](#west-virginia-united-states-2016) | real event | needs a key |
| [North Central, Vietnam, 2025](#north-central-vietnam-2025) | real event | needs a key |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## A dam that breaks

*Does a wall of water run out at the right speed, over dry land and over water?*

**Agrees.** Both waves are right: the thin tongue over dry land and the steep wall over water.

![A dam that breaks](01_dam_break.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| mean error of the depth, over dry land | 0.0336 % |  | at most 1.5 % | yes |
| speed of the shock over water | 9.82 m/s | 9.82 m/s | ±3% | yes |
| mean error of the depth, over 1 m of water | 0.0469 % |  | at most 1.5 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py flood/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_dam_break](../../examples/flood/01_dam_break), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; material=water; manning=0; duration=25.0; frames=1; folder=out/01_frames; gpu=off"), "01_");
    DataLoad("inputs/release_2.tif", "release_in_3");
    Save(RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in_3; material=water; manning=0; duration=25.0; frames=1; folder=out/02_frames; gpu=off"), "02_");
}
```

</details>

- Ritter, A. (1892). Die Fortpflanzung der Wasserwellen. Z. Ver. Dtsch. Ing. 36, 947-954.
- Stoker, J.J. (1957). Water waves, Interscience. Also in SWASHES: Delestre, O. et al. (2013), Int. J. Numer. Methods Fluids 72, 269-300. doi:10.1002/fld.3741

## A river with a steady flow

*How deep is a river that carries a known discharge?*

**Agrees.** The fast method gives the depth of a steady river, over a wide range of discharges.

![A river with a steady flow](02_river.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| depth at 200 m³/s | 0.869 m | 0.908 m | ±15% | yes |
| largest error of the depth, 50 to 800 m³/s | 4.72 % |  | at most 20 % | yes |

Compared with: exact solution.

Run and compare it: `python run.py flood/02`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [02_river](../../examples/flood/02_river), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -sim -dem inputs/dem.tif -rain 0 -inf 0 -dur 24 -man 0.04 -bcond inputs/inflow.geojson -whout out/01_depth.tif
fastflood -sim -dem inputs/dem.tif -rain 0 -inf 0 -dur 24 -man 0.04 -bcond inputs/inflow_2.geojson -whout out/02_depth.tif
fastflood -sim -dem inputs/dem.tif -rain 0 -inf 0 -dur 24 -man 0.04 -bcond inputs/inflow_3.geojson -whout out/03_depth.tif
```

</details>

- Manning, R. (1891). On the flow of water in open channels and pipes. Trans. Inst. Civ. Eng. Ireland 20, 161-207.
- Van den Bout, B., Jetten, V.G., Van Westen, C.J. & Lombardo, L. (2023). A breakthrough in fast flood simulation. Environ. Model. Softw. 168, 105787. doi:10.1016/j.envsoft.2023.105787

## Iowa, USA, 2010

*River flood: did FastFlood fill the right part of the valley in Iowa?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.98 as it comes and 0.98 after calibration. The map shows the observed flood.

![Iowa, USA, 2010](03_ia_flood_2010_a.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.982 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.981 |  |  |  |
| observed flooded area | 9.62 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/03`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [03_ia_flood_2010_a](../../examples/flood/03_ia_flood_2010_a), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -92.351644926 41.279201517 -92.198612061 41.207679508 fluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: United States National Historic Flood Inventory.

## Petropavl, Kazakhstan, 2024

*River flood: the Ishim at Petropavl, the largest flood there in 80 years. Where did it go?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.91 as it comes and 0.93 after calibration. The map shows the observed flood.

![Petropavl, Kazakhstan, 2024](04_kz_4.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.909 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.929 |  |  |  |
| observed flooded area | 682 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/04`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [04_kz_4](../../examples/flood/04_kz_4), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 68.261016707 55.285344711 69.579384776 54.272809721 fluvialflood 100 40m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: Custom Satellite Analysis.

## St. John River, NB, Canada, 2019

*River flood: spring melt on the Saint John River in Canada. Is the wide valley right?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.92 as it comes and 0.92 after calibration. The map shows the observed flood.

![St. John River, NB, Canada, 2019](05_can_3.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.922 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.915 |  |  |  |
| observed flooded area | 143 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/05`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [05_can_3](../../examples/flood/05_can_3), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -66.741599309 46.016838586 -66.234384087 45.798723101 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: Canada National Historic Flood Inventory.

## Rockhampton, Australia, 2011

*River flood: Rockhampton on the Fitzroy, a flat delta. Does the water spread as seen?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.91 as it comes and 0.90 after calibration. The map shows the observed flood.

![Rockhampton, Australia, 2011](06_australia_8.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.913 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.897 |  |  |  |
| observed flooded area | 201 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/06`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [06_australia_8](../../examples/flood/06_australia_8), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 150.40623123 -23.248033532 150.621473094 -23.467890731 flashfloodfluvialflood 100 high -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: Australia national government historic flood inventory.

## Xai-Xai, Mozambique, 2026

*River flood: the lower Limpopo at Xai-Xai, a wide plain. How far does it reach?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.92 as it comes and 0.92 after calibration. The map shows the observed flood.

![Xai-Xai, Mozambique, 2026](07_xaixai_2026.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.915 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.915 |  |  |  |
| observed flooded area | 823 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/07`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [07_xaixai_2026](../../examples/flood/07_xaixai_2026), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 33.374922948 -24.690555799 33.74701099 -25.198360318 fluvialfloodcoastal 100 80m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: Copernicus Emergency Management Service - Rapid Mapping.

## Limburg, Netherlands, 2021

*Flash flood: the Geul at Valkenburg, a small steep river in a town. Is the narrow flood right?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.75 as it comes and 0.83 after calibration. The map shows the observed flood.

![Limburg, Netherlands, 2021](08_netherlands_2021.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.75 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.831 |  |  |  |
| observed flooded area | 6.1 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/08`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [08_netherlands_2021](../../examples/flood/08_netherlands_2021), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 5.774017874 50.886011489 5.974619844 50.771123284 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: Custom Satellite Analysis.

## Tropical Storm Lee, United States, 2011

*Flash and river flood: tropical storm Lee in Pennsylvania. Do both kinds of water add up?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.86 as it comes and 0.89 after calibration. The map shows the observed flood.

![Tropical Storm Lee, United States, 2011](09_lee_2011_c.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.863 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.891 |  |  |  |
| observed flooded area | 8.67 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/09`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [09_lee_2011_c](../../examples/flood/09_lee_2011_c), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -76.926701446 40.998420006 -76.798866081 40.915532066 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: United States National Historic Flood Inventory.

## Hurricane Maria, Puerto Rico, 2017

*Flash flood: hurricane Maria on Puerto Rico. Is the coastal plain flooded as seen?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.80 as it comes and 0.87 after calibration. The map shows the observed flood.

![Hurricane Maria, Puerto Rico, 2017](10_puertorico_2.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.801 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.868 |  |  |  |
| observed flooded area | 4.72 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/10`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [10_puertorico_2](../../examples/flood/10_puertorico_2), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -66.858354801 18.03664966 -66.795530175 17.974466914 flashfloodfluvialfloodcoastal 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: United States National Historic Flood Inventory.

## West Virginia, United States, 2016

*Flash flood: West Virginia, narrow mountain valleys. Is the valley floor under water?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.44 as it comes and 0.82 after calibration. The map shows the observed flood.

![West Virginia, United States, 2016](11_wv_flood_2016.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.437 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.82 |  |  |  |
| observed flooded area | 0.74 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/11`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [11_wv_flood_2016](../../examples/flood/11_wv_flood_2016), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -80.582318653 38.245734045 -80.509390393 38.208998708 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: United States National Historic Flood Inventory.

## North Central, Vietnam, 2025

*Flash and river flood: storm Kajiki in Vietnam. Is the river plain right?*

**Needs a key.** Not run here: set FASTHAZARD_KEY to let FastFlood download the terrain and the discharges. In the global validation of FastFlood this flood scored a CSI of 0.81 as it comes and 0.82 after calibration. The map shows the observed flood.

![North Central, Vietnam, 2025](12_vietnam_kajiki_2.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| overlap (CSI) in the global validation, as it comes | 0.811 |  |  |  |
| overlap (CSI) in the global validation, calibrated | 0.825 |  |  |  |
| observed flooded area | 32.8 km² |  |  |  |

Compared with: real event.

Run and compare it: `python run.py flood/12`

<details>
<summary>Only the simulations, by hand (command line)</summary>

In the folder [12_vietnam_kajiki_2](../../examples/flood/12_vietnam_kajiki_2), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 105.196134357 19.177008502 105.360298017 19.020694771 flashfloodfluvialflood 100 high -nochanwh -reachslope 1 -whout out/depth.tif
```

</details>

- FastFlood global validation (281 floods), fastflood.org. The settings and scores of this event come from there.
- Observed extent: Earth Observatory of Singapore - Remote Sensing Lab (EOS-RS).

## What to improve

| What | Why | Work |
|---|---|---|
| Run the ten floods without a key | The terrain is the only thing missing. A clip of a free elevation model per event (1 to 5 MB) makes them run anywhere | small |
| Test depth, not only extent | A flood extent is the same for many depths in a steep valley. High water marks tell more | medium |
| Test the time of the flood | The arrival and the peak are not tested. The dynamic run can be compared with gauges | medium |
| Flash floods with mud and wood | On Dominica water alone reaches a quarter of the mapped flash floods, see the multi-hazard page | large |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| USGS Short-Term Network, high water marks | Water depth for every large US flood | now, public domain |
| SWOT satellite, river levels and slopes | Levels in rivers wider than 50 to 100 m, worldwide | now, NASA PO.DAAC |
| Copernicus Global Flood Monitoring (Sentinel-1) | Extent of every flood since 2015, several dates per flood | now |
| NISAR satellite | Floods under trees, twice every 12 days | 2026 and later |
