@echo off
rem Acheron rock avalanche, New Zealand
rem Does a rock avalanche of 6 million m³ turn into the valley and run on for 3.5 km?
rem The simulations of the validation case landslide/11_acheron: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
