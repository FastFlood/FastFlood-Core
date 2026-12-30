#!/bin/sh
# Xai-Xai, Mozambique, 2026
# River flood: the lower Limpopo at Xai-Xai, a wide plain. How far does it reach?
# The simulations of the validation case flood/07_xaixai_2026: results/flood/README.md
mkdir -p out

fastflood -key "$FASTHAZARD_KEY" -sim -autohazard 33.374922948 -24.690555799 33.74701099 -25.198360318 fluvialfloodcoastal 100 80m -nochanwh -reachslope 1 -whout out/depth.tif
