@echo off
rem Impact energy of one hailstone
rem Is the energy of the impact right? It grows with the fourth power of the size.
rem The simulations of the validation case hail/02_impact_energy: results/hail/README.md
if not exist out mkdir out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0.0 -vtout out/speed.tif -velout out/impact.tif -rawkeout out/energy.tif -rawimpactout out/storm.tif -torroout out/torro.tif -damageout out/damage.tif
