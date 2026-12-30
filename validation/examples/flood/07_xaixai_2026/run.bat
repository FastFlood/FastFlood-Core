@echo off
rem Xai-Xai, Mozambique, 2026
rem River flood: the lower Limpopo at Xai-Xai, a wide plain. How far does it reach?
rem The simulations of the validation case flood/07_xaixai_2026: results/flood/README.md
if not exist out mkdir out

fastflood -key %FASTHAZARD_KEY% -sim -autohazard 33.374922948 -24.690555799 33.74701099 -25.198360318 fluvialfloodcoastal 100 80m -nochanwh -reachslope 1 -whout out/depth.tif
