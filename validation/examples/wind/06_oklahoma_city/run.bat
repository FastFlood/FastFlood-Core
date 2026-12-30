@echo off
rem The centre of Oklahoma City
rem Does it hold between real towers of up to 150 m?
rem The simulations of the validation case wind/06_oklahoma_city: results/wind/README.md
if not exist out mkdir out

fastwind -sim -dem inputs/okc.tif -bh ../../../data/wind/okc/buildings.tif -man 0.0096 -vxbcond 0.12217000835247052 -vybcond 9.99925369660452 -vtotout out/speed.tif -vxyzout out/v.tif
