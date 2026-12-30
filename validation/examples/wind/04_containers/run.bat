@echo off
rem Rows of containers in a wind tunnel
rem Is the wind between 120 containers right, with the wind across the rows?
rem The simulations of the validation case wind/04_containers: results/wind/README.md
if not exist out mkdir out

fastwind -sim -dem inputs/must_0.tif -bh ../../../data/wind/must/0_buildings.tif -man 0.00066 -vxbcond 10 -vybcond 0 -vtotout out/speed.tif -vxyzout out/v.tif
