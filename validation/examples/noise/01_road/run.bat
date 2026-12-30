@echo off
rem Noise next to a long road
rem How much quieter is it further from a road?
rem The simulations of the validation case noise/01_road: results/noise/README.md
if not exist out mkdir out

fhscript run.as
