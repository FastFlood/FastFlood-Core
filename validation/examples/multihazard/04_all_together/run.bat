@echo off
rem The storm as a whole
rem Which land was hit by anything at all: a scar, debris or a flood?
rem The simulations of the validation case multihazard/04_all_together: results/multihazard/README.md
if not exist out mkdir out

fhscript run.as
fastflood -sim -dem ../../../../data/examples/data/island_dem.tif -rain inputs/rain.csv -inf 5 -man 0.08 -whout out/depth.tif
