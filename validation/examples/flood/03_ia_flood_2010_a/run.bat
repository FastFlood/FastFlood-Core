@echo off
rem Iowa, USA, 2010
rem River flood: did FastFlood fill the right part of the valley in Iowa?
rem The simulations of the validation case flood/03_ia_flood_2010_a: results/flood/README.md
if not exist out mkdir out

fastflood -key %FASTHAZARD_KEY% -sim -autohazard -92.351644926 41.279201517 -92.198612061 41.207679508 fluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
