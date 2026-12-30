@echo off
rem Dry sand let loose on a slope
rem Does a mass of dry material run down a slope at the right speed?
rem The simulations of the validation case landslide/04_dry_avalanche: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
