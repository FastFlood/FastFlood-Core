#!/bin/sh
# Fall speeds measured in the field
# Do natural hailstones, which are not perfect balls, fall as fast as the model says?
# The simulations of the validation case hail/03_measured_speeds: results/hail/README.md
mkdir -p out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
