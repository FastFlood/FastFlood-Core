@echo off
rem The same wind from other directions
rem Does a fire run as fast in every direction?
rem The simulations of the validation case wildfire/04_wind_directions: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
