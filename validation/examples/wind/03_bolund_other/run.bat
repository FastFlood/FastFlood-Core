@echo off
rem Bolund hill, all four directions
rem Does it also work along the slope and from the land side?
rem The simulations of the validation case wind/03_bolund_other: results/wind/README.md
if not exist out mkdir out

fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond -10.0 -vybcond -1.8369701987210296e-15 -vtotout out/01_speed.tif -vxyzout out/01_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond 9.659258262890683 -vybcond 2.5881904510252074 -vtotout out/02_speed.tif -vxyzout out/02_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond -10.0 -vybcond -1.8369701987210296e-15 -vtotout out/03_speed.tif -vxyzout out/03_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond 9.659258262890683 -vybcond 2.5881904510252074 -vtotout out/04_speed.tif -vxyzout out/04_v.tif
