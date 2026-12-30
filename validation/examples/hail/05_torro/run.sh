#!/bin/sh
# TORRO hailstorm intensity scale
# Does each hail size get the class that the scale gives it?
# The simulations of the validation case hail/05_torro: results/hail/README.md
mkdir -p out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
