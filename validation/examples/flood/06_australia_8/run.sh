#!/bin/sh
# Rockhampton, Australia, 2011
# River flood: Rockhampton on the Fitzroy, a flat delta. Does the water spread as seen?
# The simulations of the validation case flood/06_australia_8: results/flood/README.md
mkdir -p out

fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 150.40623123 -23.248033532 150.621473094 -23.467890731 flashfloodfluvialflood 100 high -nochanwh -reachslope 1 -whout out/depth.tif
