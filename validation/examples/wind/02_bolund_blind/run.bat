@echo off
rem Bolund hill, the blind test
rem How close is the speed-up over a steep coastal hill to the masts, and to other models?
rem The simulations of the validation case wind/02_bolund_blind: results/wind/README.md
if not exist out mkdir out

fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond 10.0 -vybcond 3.061616997868383e-15 -vtotout out/01_speed.tif -vxyzout out/01_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -man ../../../data/wind/bolund/man.tif -vxbcond 8.571673007021122 -vybcond 5.150380749100545 -vtotout out/02_speed.tif -vxyzout out/02_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond 10.0 -vybcond 3.061616997868383e-15 -vtotout out/03_speed.tif -vxyzout out/03_v.tif
fastwind -sim -dem ../../../data/wind/bolund/dem.tif -n_iters_momentum 0 -man ../../../data/wind/bolund/man.tif -vxbcond 8.571673007021122 -vybcond 5.150380749100545 -vtotout out/04_speed.tif -vxyzout out/04_v.tif
