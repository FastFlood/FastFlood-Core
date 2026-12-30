@echo off
rem A river with a steady flow
rem How deep is a river that carries a known discharge?
rem The simulations of the validation case flood/02_river: results/flood/README.md
if not exist out mkdir out

fastflood -sim -dem inputs/dem.tif -rain 0 -inf 0 -dur 24 -man 0.04 -bcond inputs/inflow.geojson -whout out/01_depth.tif
fastflood -sim -dem inputs/dem.tif -rain 0 -inf 0 -dur 24 -man 0.04 -bcond inputs/inflow_2.geojson -whout out/02_depth.tif
fastflood -sim -dem inputs/dem.tif -rain 0 -inf 0 -dur 24 -man 0.04 -bcond inputs/inflow_3.geojson -whout out/03_depth.tif
