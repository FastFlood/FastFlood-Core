@echo off
rem Hail in a storm wind
rem Does wind add to the impact in the right way?
rem The simulations of the validation case hail/04_wind_driven: results/hail/README.md
if not exist out mkdir out

fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 0 -vtout out/01_speed.tif -velout out/01_impact.tif -rawkeout out/01_energy.tif -rawimpactout out/01_storm.tif -torroout out/01_torro.tif -damageout out/01_damage.tif
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 10 -vtout out/02_speed.tif -velout out/02_impact.tif -rawkeout out/02_energy.tif -rawimpactout out/02_storm.tif -torroout out/02_torro.tif -damageout out/02_damage.tif
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 20 -vtout out/03_speed.tif -velout out/03_impact.tif -rawkeout out/03_energy.tif -rawimpactout out/03_storm.tif -torroout out/03_torro.tif -damageout out/03_damage.tif
fasthail -sim -dem inputs/dem.tif -hail inputs/size.tif -wind 30 -vtout out/04_speed.tif -velout out/04_impact.tif -rawkeout out/04_energy.tif -rawimpactout out/04_storm.tif -torroout out/04_torro.tif -damageout out/04_damage.tif
