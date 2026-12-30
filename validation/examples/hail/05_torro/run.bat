@echo off
rem TORRO hailstorm intensity scale
rem Does each hail size get the class that the scale gives it?
rem The simulations of the validation case hail/05_torro: results/hail/README.md
if not exist out mkdir out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
