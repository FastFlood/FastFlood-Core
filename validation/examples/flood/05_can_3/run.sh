#!/bin/sh
# St. John River, NB, Canada, 2019
# River flood: spring melt on the Saint John River in Canada. Is the wide valley right?
# The simulations of the validation case flood/05_can_3: results/flood/README.md
mkdir -p out

fastflood -key "$FASTHAZARD_KEY" -sim -autohazard -66.741599309 46.016838586 -66.234384087 45.798723101 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
