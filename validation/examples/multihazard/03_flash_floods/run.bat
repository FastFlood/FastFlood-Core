@echo off
rem The flash floods
rem Do the rivers flood where flash floods were mapped?
rem The simulations of the validation case multihazard/03_flash_floods: results/multihazard/README.md
if not exist out mkdir out

fastflood -sim -dem ../../../../data/examples/data/island_dem.tif -rain inputs/rain.csv -inf 5 -man 0.08 -whout out/depth.tif
