@echo off
rem Rain that makes a slope unstable
rem Does the soil get wetter down the slope as it should, and weaker?
rem The simulations of the validation case landslide/02_rain_and_slope: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
