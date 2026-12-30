#!/bin/sh
# The storm in one model
# What if rain, landslides, debris and floods run together over whole catchments, in the experimental multi-hazard model?
# The simulations of the validation case multihazard/05_storm_in_one_model: results/multihazard/README.md
mkdir -p out

fhscript run.as
fastflood -sim -dem ../../../../data/examples/data/island_dem.tif -rain inputs/rain.csv -inf 5 -man 0.08 -whout out/depth.tif
