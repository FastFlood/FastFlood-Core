# Validation of FastHazard

Does FastHazard give the right answer? This folder runs its models against exact solutions, laboratory tests and real disasters, and writes down what came out. Also when it is wrong.

![A square for every case](results/overview.png)

**[See the results](results/RESULTS.md)**: a page per hazard with a figure and the numbers of every case, the papers behind it, and what to improve.

## Four cases to look at first

| | |
|---|---|
| [![Buoys of 2011](results/tsunami/06_tohoku_2011.png)](results/tsunami/README.md) **Tohoku 2011.** The tsunami passes four buoys in the ocean within minutes of the measured time. | [![Dominica](results/multihazard/05_storm_in_one_model.png)](results/multihazard/README.md) **Hurricane Maria.** Rain, landslides, debris and floods in one model. Slopes fail as landslides of the mapped size, and the debris runs down the gullies to the rivers and the sea. |
| [![Gothenburg](results/heat/04_square.png)](results/heat/README.md) **A square in Gothenburg.** The heat of the sun on a person, hour by hour, against a measuring station. | [![Tubbs fire](results/wildfire/07_tubbs_2017.png)](results/wildfire/README.md) **Tubbs fire 2017.** With burning crowns, embers and the wind of FastWind the model overlaps 60% of the real fire. Along the ground only it is 11%. |

## How a case works

Every case asks one question. It runs FastHazard as a user would, with the programs and tools as they come and without tuning, and compares a few numbers with a reference. There are four kinds of reference:

- **exact solution**: a problem with a known answer. It shows errors in the equations.
- **published reference**: tables, official test cases and other trusted programs.
- **laboratory**: wave basins, wind tunnels and flumes.
- **real event**: measurements of something that happened. The hardest test, because the input is never complete. Two of them also set a number of the model, so they are no proof: the Tubbs fire (how many embers fly) and the last case of Maria (the strength of the soil).

The accepted difference is chosen before the run. It follows from the scatter of the measurements or from what similar models reach. A case *agrees* when all its numbers are within their limits, *partly agrees* when some are, and otherwise *does not agree*.

What this is not: a proof that a map of your area is right. Good results here mean that the model does what it says. The quality of the elevation, the soil and the weather decide the rest. The large validations stand on their own: 281 floods on [fastflood.org](https://fastflood.org) and the FastWind study of November 2026.

## Run it

You need the programs of FastHazard (with `fhscript`) and Python 3.9 or newer. All input data are in this folder, about 3 MB, [sorted by hazard and place](data/README.md).

```
pip install -r requirements.txt
set FASTHAZARD_PROGRAMS=C:\Program Files\FastHazard     (Linux: export FASTHAZARD_PROGRAMS=/opt/fasthazard)

python run.py --list                see the cases
python run.py                       run all of them, about two hours on two cores
python run.py heat                  one hazard
python run.py tsunami/01 hail       some cases
```

The ten real floods download the terrain, so they need a key in `FASTHAZARD_KEY`. Without it they are skipped. Everything else works without internet.

The storm on Dominica runs on cells of 40 m. With a graphics card, `FASTHAZARD_STORM_CELL=20` shows the landslides and streams better, and `10` uses the whole detail of the lidar map (about three hours).

## Only the simulations, by hand

You do not need Python to run a simulation of a case again. Every case has a folder in **[examples](examples/README.md)** with its input, the commands for Windows and Linux and, where it uses the tools of FastHazard, a script:

```
cd examples/tsunami/06_tohoku_2011
run.bat                             (Linux: sh run.sh)

cd examples/landslide/11_acheron
fhscript run.as                     or open run.as in FastHazard and run it there
```

The results go to `out/` as GeoTIFF. The page of every hazard shows the commands and the script next to the figure of the case. `run.py` writes these folders itself, so they are the simulations that made the figures.

## What came out of it

![Eight repairs](results/repairs.png)

The cases found eighteen errors in the models, and all were repaired in December 2026. Fires also learned to burn crowns and to throw embers. **[FIXES.md](FIXES.md)** explains each of them, and **[what does not agree yet](results/OPEN.md)** shows the rest. Each result page ends with what else could be better, and which data could test it.

## Add a case

Write a function in `cases/<hazard>.py`:

```python
@case("hail", "07_my_storm", "The storm of 23 June", "field", "Did the model find the largest stones?", ["Author (2024). Title. doi:..."])
def my_storm():
    model = tool("...", cell=10, dem=dem)["..."]       # or run("fasthail", "-sim", ...)
    r = Result("What came out, in one or two sentences.")
    r.close("largest stone", model.max(), 6.5, abs=1, unit="cm")
    r.figure, ax = figure()
    ...
    return r
```

Set the limits before you look at the answer, and keep the case when it fails. The figures share one style, in `ffval/plot.py`: sky blue is FastHazard, navy is the right answer, and orange is the one thing to notice. The header and the footer come by themselves.

Put small data in `data/` and its source in [data/README.md](data/README.md). The text about a hazard and its improvement points is in `notes/`.

| Folder | What |
|---|---|
| `cases/` | the cases, a file per hazard: the runs, the comparison and the figure |
| `examples/` | the simulations of every case, to run by hand: [commands, scripts and input](examples/README.md) |
| `data/` | the measurements and small maps, with [their sources and terms](data/README.md) |
| `ffval/` | running the programs, reading maps, figures and reports |
| `notes/` | how each hazard is tested, and what to improve |
| `results/` | made by `run.py`: every figure and every page |
