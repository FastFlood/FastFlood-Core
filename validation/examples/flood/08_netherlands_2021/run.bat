@echo off
rem Limburg, Netherlands, 2021
rem Flash flood: the Geul at Valkenburg, a small steep river in a town. Is the narrow flood right?
rem The simulations of the validation case flood/08_netherlands_2021: results/flood/README.md
if not exist out mkdir out

fastflood -key %FASTHAZARD_KEY% -sim -autohazard 5.774017874 50.886011489 5.974619844 50.771123284 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
