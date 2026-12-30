#!/bin/sh
# Tropical Storm Lee, United States, 2011
# Flash and river flood: tropical storm Lee in Pennsylvania. Do both kinds of water add up?
# The simulations of the validation case flood/09_lee_2011_c: results/flood/README.md
mkdir -p out

fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -76.926701446 40.998420006 -76.798866081 40.915532066 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
