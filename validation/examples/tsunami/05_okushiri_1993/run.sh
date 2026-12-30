#!/bin/sh
# Okushiri, Japan 1993
# How high did the tsunami climb on the island next to the earthquake?
# The simulations of the validation case tsunami/05_okushiri_1993: results/tsunami/README.md
mkdir -p out

fasttsunami -dem inputs/island.tif -bathy ../../../data/tsunami/okushiri/dem.tif -displacement ../../../data/tsunami/okushiri/source.tif -nest on -nodispersive -mindepth 0 -blend 0 -duration 18 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
