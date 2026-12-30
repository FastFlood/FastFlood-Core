@echo off
rem Slopes that slide in an earthquake
rem How far does a slope move when the ground shakes?
rem The simulations of the validation case landslide/03_earthquake: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
