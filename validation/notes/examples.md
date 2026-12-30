# Run the simulations by hand

Every validation case as a small example: the same input and the same settings, without Python. The folders are written by `run.py` while a case runs, so they always show what the case does.

| In a folder | What |
|---|---|
| `run.bat`, `run.sh` | the commands, for Windows and for Linux |
| `run.as` | the script with the tools of FastHazard, where the case uses tools. `run.bat` and `run.sh` start it too |
| `inputs/` | the maps and tables that the case made. Measured terrain comes from [`../data`](../data/README.md) |
| `out/` | your results, as GeoTIFF. It is not in the repository |

## How

Put the programs of FastHazard on the PATH, go to a folder and start it:

```bat
set PATH=C:\Program Files\FastHazard;%PATH%
cd validation\examples\landslide\11_acheron
run.bat
```

```sh
export PATH=/opt/fasthazard:$PATH
cd validation/examples/landslide/11_acheron
sh run.sh
```

There are two ways to run a model, and the examples have both:

- **On the command line**, one program per hazard: `fastflood`, `fastwind`, `fasttsunami`, `fasthail`, `fastdrought` and so on. `-help` lists the options.
- **In a script**, with any tool of FastHazard. `fhscript run.as` runs it without a window. In the program you can open the same file, run it and see the maps. This is the pattern:

```cpp
void main()
{
    DataLoad("inputs/dem.tif", "dem_in");
    DataLoad("inputs/release.tif", "release_in");
    array<string>@ maps = RunTool("SimulateDebrisFlow", "dem=dem_in; release=release_in; duration=300; material=debris flow");
    for(uint i = 0; i < maps.length(); i++) DataSave(maps[i], "out/" + maps[i] + ".tif");
}
```

Open the maps in FastHazard or QGIS. To compare them with the measurements and get the figure of the case, use `python run.py landslide/11` in the folder `validation`.

The ten real floods download their terrain and rain. Set your key first: `set FASTHAZARD_KEY=...` or `export FASTHAZARD_KEY=...`.
