@echo off
rem West Virginia, United States, 2016
rem Flash flood: West Virginia, narrow mountain valleys. Is the valley floor under water?
rem The simulations of the validation case flood/11_wv_flood_2016: results/flood/README.md
if not exist out mkdir out

fastflood -key %FASTHAZARD_KEY% -sim -autohazard -80.582318653 38.245734045 -80.509390393 38.208998708 flashfloodfluvialflood 100 10m -nochanwh -reachslope 1 -whout out/depth.tif
