@echo off
rem Cascade Mountains, 2009
rem Does a debris avalanche of 90,000 m³ run down the slope and stop in the valley, as the real one did?
rem The simulations of the validation case landslide/08_cascades_2009: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
