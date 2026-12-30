@echo off
rem The size where roofs start to break
rem Does damage start at the sizes that broke roofs in tests?
rem The simulations of the validation case hail/06_roof_damage: results/hail/README.md
if not exist out mkdir out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
