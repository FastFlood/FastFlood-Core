@echo off
rem The length of the flames
rem Are the flames as long as they should be?
rem The simulations of the validation case wildfire/02_flame_length: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
