#!/bin/sh
# A wave around an island
# Does the wave bend around an island and hit it from behind as well?
# The simulations of the validation case tsunami/02_island: results/tsunami/README.md
mkdir -p out

fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump.tif -nokajiura -nest off -manning 0.01 -mindepth 0 -blend 0 -duration 3.2 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
