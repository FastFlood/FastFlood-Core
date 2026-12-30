@echo off
rem Petropavl, Kazakhstan, 2024
rem River flood: the Ishim at Petropavl, the largest flood there in 80 years. Where did it go?
rem The simulations of the validation case flood/04_kz_4: results/flood/README.md
if not exist out mkdir out

fastflood -key %FASTHAZARD_KEY% -sim -autohazard 68.261016707 55.285344711 69.579384776 54.272809721 fluvialflood 100 40m -nochanwh -reachslope 1 -whout out/depth.tif
