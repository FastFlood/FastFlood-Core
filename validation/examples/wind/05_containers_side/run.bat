@echo off
rem The same containers, wind along the rows
rem And when the wind blows between the rows?
rem The simulations of the validation case wind/05_containers_side: results/wind/README.md
if not exist out mkdir out

fastwind -sim -dem inputs/must_90.tif -bh ../../../data/wind/must/90_buildings.tif -man 0.00066 -vxbcond 10 -vybcond 0 -vtotout out/speed.tif -vxyzout out/v.tif
