#!/bin/sh
# Fall speed of hailstones
# Do hailstones fall at the right speed?
# The simulations of the validation case hail/01_fall_speed: results/hail/README.md
mkdir -p out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
