#!/bin/sh
# The size where roofs start to break
# Does damage start at the sizes that broke roofs in tests?
# The simulations of the validation case hail/06_roof_damage: results/hail/README.md
mkdir -p out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
