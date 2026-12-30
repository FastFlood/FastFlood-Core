@echo off
rem Hurricane Maria, Puerto Rico, 2017
rem Flash flood: hurricane Maria on Puerto Rico. Is the coastal plain flooded as seen?
rem The simulations of the validation case flood/10_puertorico_2: results/flood/README.md
if not exist out mkdir out

fastflood -key %FASTHAZARD_KEY% -sim -autohazard -66.858354801 18.03664966 -66.795530175 17.974466914 flashfloodfluvialfloodcoastal 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
