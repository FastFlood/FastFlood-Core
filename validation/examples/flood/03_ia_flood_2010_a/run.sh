#!/bin/sh
# Iowa, USA, 2010
# River flood: did FastFlood fill the right part of the valley in Iowa?
# The simulations of the validation case flood/03_ia_flood_2010_a: results/flood/README.md
mkdir -p out

fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -92.351644926 41.279201517 -92.198612061 41.207679508 fluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
