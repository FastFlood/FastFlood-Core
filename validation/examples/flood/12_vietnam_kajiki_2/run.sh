#!/bin/sh
# North Central, Vietnam, 2025
# Flash and river flood: storm Kajiki in Vietnam. Is the river plain right?
# The simulations of the validation case flood/12_vietnam_kajiki_2: results/flood/README.md
mkdir -p out

fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 105.196134357 19.177008502 105.360298017 19.020694771 flashfloodfluvialflood 100 high -nochanwh -reachslope 1 -whout out/depth.tif
