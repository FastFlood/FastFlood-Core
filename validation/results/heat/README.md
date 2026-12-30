# Heat stress

[All hazards](../RESULTS.md)

The heat index has a published table. The sky and the shadows in a street have exact answers. Then three places in Gothenburg where researchers measured the radiant heat on a person all day: an open square, a campus with trees and a dark courtyard. FastHazard gets the city model and the weather, and has to find the heat.

| Case | Compared with | Result |
|---|---|---|
| [UTCI, the temperature that a person feels](#utci-the-temperature-that-a-person-feels) | published reference | agrees |
| [The sky seen from a street](#the-sky-seen-from-a-street) | exact solution | agrees |
| [The length of a shadow at noon](#the-length-of-a-shadow-at-noon) | exact solution | agrees |
| [A square in Gothenburg](#a-square-in-gothenburg) | real event | agrees |
| [Between buildings and trees](#between-buildings-and-trees) | real event | agrees |
| [A dark courtyard](#a-dark-courtyard) | real event | partly agrees |

Go to [what to improve](#what-to-improve) and [data for the next cases](#data-for-the-next-cases).

## UTCI, the temperature that a person feels

*Is the heat index computed as it was defined?*

**Agrees.** The index follows the official formula, in heat, in cold and in wind.

![UTCI, the temperature that a person feels](01_utci.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference | 0.0746 °C |  | at most 0.2 °C | yes |

Compared with: published reference.

Run and compare it: `python run.py heat/01`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [01_utci](../../examples/heat/01_utci), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/temperature_map.tif", "temperature_map_in");
    DataLoad("inputs/tmrt_map.tif", "tmrt_map_in");
    DataLoad("inputs/humidity_map.tif", "humidity_map_in");
    DataLoad("inputs/wind_map.tif", "wind_map_in");
    Save(RunTool("UTCI", "temperature_map=temperature_map_in; tmrt_map=tmrt_map_in; humidity_map=humidity_map_in; wind_map=wind_map_in"), "");
}
```

</details>

- Bröde, P. et al. (2012). Deriving the operational procedure for the Universal Thermal Climate Index (UTCI). Int. J. Biometeorol. 56, 481-494. doi:10.1007/s00484-011-0454-1
- Tartarini, F. & Schiavon, S. (2020). pythermalcomfort. SoftwareX 12, 100578, with its table of test values.

## The sky seen from a street

*How much sky is left between two rows of houses?*

**Agrees.** FastHazard gives the part of the sky dome that can be seen, and that part is right. Heat models often use another sky view factor, weighted for the radiation on flat ground. That one is up to 0.2 higher in streets.

![The sky seen from a street](02_canyon_sky.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| largest difference with the visible part of the sky | 0.0364 |  | at most 0.05 | yes |
| largest difference with the factor weighted for radiation | 0.192 |  |  |  |

Compared with: exact solution.

Run and compare it: `python run.py heat/02`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [02_canyon_sky](../../examples/heat/02_canyon_sky), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; radius=400; directions=64"), "01_");
    DataLoad("inputs/dem_2.tif", "dem_in_2");
    Save(RunTool("SkyViewFactor", "dem=dem_in_2; radius=400; directions=64"), "02_");
    DataLoad("inputs/dem_3.tif", "dem_in_3");
    Save(RunTool("SkyViewFactor", "dem=dem_in_3; radius=400; directions=64"), "03_");
    DataLoad("inputs/dem_4.tif", "dem_in_4");
    Save(RunTool("SkyViewFactor", "dem=dem_in_4; radius=400; directions=64"), "04_");
    DataLoad("inputs/dem_5.tif", "dem_in_5");
    Save(RunTool("SkyViewFactor", "dem=dem_in_5; radius=400; directions=64"), "05_");
    // and more, see run.as
```

</details>

- Oke, T.R. (1987). Boundary layer climates, 2nd ed., Routledge: weighted for radiation, the sky view factor in the middle of a long street is cos(arctan(2H/W)).
- Zakšek, K., Oštir, K. & Kokalj, Ž. (2011). Sky-view factor as a relief visualization technique. Remote Sens. 3, 398-415: the part of the sky dome that is visible.

## The length of a shadow at noon

*Is the sun in the right place, in summer and in winter?*

**Agrees.** Shadows have the right length in all seasons.

![The length of a shadow at noon](03_shadow.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| length on 21 June | 9 m | 9.85 m | ±1.5 m | yes |
| length on 23 September | 23 m | 23.5 m | ±1.5 m | yes |
| length on 21 December | 66 m | 65.8 m | ±3.28932 m | yes |

Compared with: exact solution.

Run and compare it: `python run.py heat/03`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [03_shadow](../../examples/heat/03_shadow), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    Save(RunTool("Shadow", "dem=dem_in; date=2026-06-21; time=12:00"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; date=2026-09-23; time=12:00"), "02_");
    Save(RunTool("Shadow", "dem=dem_in; date=2026-12-21; time=12:00"), "03_");
}
```

</details>

- The height of the sun at noon is 90° minus the latitude plus its declination: +23.44° on 21 June, 0° at the equinox, -23.44° on 21 December.

## A square in Gothenburg

*Is the radiant heat on a paved square right through the day?*

**Agrees.** Gustav Adolfs torg, three days in October, July and August. The typical error is 5.7 °C (bias +0.5 °C). The research model SOLWEIG reports 3 to 7 °C for these stations.

![A square in Gothenburg](04_square.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| typical error (RMSE) | 5.65 °C |  | at most 8 °C | yes |
| bias | 0.48 °C |  | -5 to 5 °C | yes |
| correlation over the hours | 0.959 |  | at least 0.8 | yes |
| hours measured | 39 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py heat/04`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [04_square](../../examples/heat/04_square), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("../../../data/heat/gustav_adolfs/surface.tif", "dem_in");
    DataLoad("../../../data/heat/gustav_adolfs/trees.tif", "vegetation_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; vegetation=vegetation_in; radius=150; directions=32"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=07:30; utc_offset=1"), "02_");
    DataLoad("inputs/svf_map.tif", "svf_map_in");
    DataLoad("inputs/sunlit_map.tif", "sunlit_map_in");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in; temperature=12.5; humidity=86.0; direct=222.1; diffuse=39.3; sun_elevation=6.085"), "03_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-11; time=08:30; utc_offset=1"), "04_");
    DataLoad("inputs/sunlit_map_2.tif", "sunlit_map_in_5");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_5; temperature=14.3; humidity=78.0; direct=499.1; diffuse=59.8; sun_elevation=13.024"), "05_");
    // and more, see run.as
```

</details>

- Lindberg, F., Holmer, B. & Thorsson, S. (2008). SOLWEIG 1.0: modelling spatial variations of 3D radiant fluxes and mean radiant temperature in complex urban settings. Int. J. Biometeorol. 52, 697-713. doi:10.1007/s00484-008-0162-7
- Lindberg, F. & Grimmond, C.S.B. (2011). The influence of vegetation and building morphology on shadow patterns and mean radiant temperatures in urban areas. Theor. Appl. Climatol. 105, 311-323. doi:10.1007/s00704-010-0382-8

## Between buildings and trees

*And at a place that lies in the shade for half of the day?*

**Agrees.** The Geoscience Centre in Gothenburg, three hot days in July 2010. The typical error is 5.5 °C (bias -0.8 °C). The research model SOLWEIG reports 3 to 7 °C for these stations.

![Between buildings and trees](05_campus.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| typical error (RMSE) | 5.47 °C |  | at most 8 °C | yes |
| bias | -0.801 °C |  | -5 to 5 °C | yes |
| correlation over the hours | 0.853 |  | at least 0.8 | yes |
| hours measured | 30 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py heat/05`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [05_campus](../../examples/heat/05_campus), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("../../../data/heat/gvc/surface.tif", "dem_in");
    DataLoad("../../../data/heat/gvc/trees.tif", "vegetation_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; vegetation=vegetation_in; radius=150; directions=32"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=07:30; utc_offset=1"), "02_");
    DataLoad("inputs/svf_map.tif", "svf_map_in");
    DataLoad("inputs/sunlit_map.tif", "sunlit_map_in");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in; temperature=16.47; humidity=66.01; direct=362.25; diffuse=194.67; sun_elevation=28.663"), "03_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2010-07-07; time=08:30; utc_offset=1"), "04_");
    DataLoad("inputs/sunlit_map_2.tif", "sunlit_map_in_5");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_5; temperature=17.25; humidity=59.57; direct=473.83; diffuse=215.57; sun_elevation=36.551"), "05_");
    // and more, see run.as
```

</details>

- Lindberg, F. & Grimmond, C.S.B. (2011). The influence of vegetation and building morphology on shadow patterns and mean radiant temperatures in urban areas. Theor. Appl. Climatol. 105, 311-323. doi:10.1007/s00704-010-0382-8

## A dark courtyard

*And in a courtyard where the autumn sun does not reach the ground?*

**Partly agrees.** Kronhuset courtyard, one clear day in October. The typical error is 7.1 °C (bias -1.5 °C). The research model SOLWEIG reports 3 to 7 °C for these stations.

![A dark courtyard](06_courtyard.png)

| | FastHazard | Reference | Accepted | |
|---|---:|---:|---|---|
| typical error (RMSE) | 7.13 °C |  | at most 8 °C | yes |
| bias | -1.53 °C |  | -5 to 5 °C | yes |
| correlation over the hours | 0.74 |  | at least 0.8 | **no** |
| hours measured | 10 |  |  |  |

Compared with: real event.

Run and compare it: `python run.py heat/06`

<details>
<summary>Only the simulations, by hand (script)</summary>

In the folder [06_courtyard](../../examples/heat/06_courtyard), with `run.bat` on Windows or `run.sh`:

```sh
mkdir -p out
fhscript run.as
```

The script run.as:

```cpp
void main()
{
    DataLoad("../../../data/heat/kronenhuset/surface.tif", "dem_in");
    DataLoad("../../../data/heat/kronenhuset/trees.tif", "vegetation_in");
    Save(RunTool("SkyViewFactor", "dem=dem_in; vegetation=vegetation_in; radius=150; directions=32"), "01_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=07:30; utc_offset=1"), "02_");
    DataLoad("inputs/svf_map.tif", "svf_map_in");
    DataLoad("inputs/sunlit_map.tif", "sunlit_map_in");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in; temperature=11.3; humidity=97.0; direct=370.0; diffuse=43.7; sun_elevation=7.296"), "03_");
    Save(RunTool("Shadow", "dem=dem_in; vegetation=vegetation_in; date=2005-10-07; time=08:30; utc_offset=1"), "04_");
    DataLoad("inputs/sunlit_map_2.tif", "sunlit_map_in_5");
    Save(RunTool("MeanRadiantTemperature", "svf_map=svf_map_in; sunlit_map=sunlit_map_in_5; temperature=13.5; humidity=81.0; direct=618.1; diffuse=49.0; sun_elevation=14.301"), "05_");
    // and more, see run.as
```

</details>

- Lindberg, F., Holmer, B. & Thorsson, S. (2008). SOLWEIG 1.0: modelling spatial variations of 3D radiant fluxes and mean radiant temperature in complex urban settings. Int. J. Biometeorol. 52, 697-713. doi:10.1007/s00484-008-0162-7

## What to improve

| What | Why | Work |
|---|---|---|
| Name the two sky view factors | The tool gives the part of the sky that is seen. Heat models mostly use the one weighted for radiation, which is up to 0.2 higher in streets | small, an option |
| Walls that warm up in the sun | In the courtyard the model is 5 °C too cold before the sun arrives and 15 °C too hot in that one hour. Walls that hold heat would smooth this | medium |
| The air temperature of a city | The heat island of FastHeat is not tested here. It needs the data of a key | small |
| Hot and dry places | All stations are in Sweden | small, with new data |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| Netatmo and other private stations, cleaned with CrowdQC+ | The heat island street by street | now |
| Tmrt campaigns in Freiburg, Hong Kong and Tempe | Radiant heat in hotter climates | now, on request or with the paper |
| ECOSTRESS surface temperature at 70 m | The pattern of hot roofs and squares | now, NASA |
| Landsat Next, TRISHNA and LSTM | Surface temperature at 50 to 60 m every few days | about 2027 to 2031 |
