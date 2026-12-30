#!/bin/sh
# From the deep ocean to the shelf
# Does the wave travel at the right speed, and grow where the sea gets shallow?
# The simulations of the validation case tsunami/04_ocean_to_shelf: results/tsunami/README.md
mkdir -p out

fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump.tif -nokajiura -nest off -manning 0 -mindepth 0 -blend 0 -duration 90 -historyout inputs/set_1 -framedt 60 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
