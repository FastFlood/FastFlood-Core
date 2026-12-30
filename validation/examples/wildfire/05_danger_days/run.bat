@echo off
rem Days that made history
rem Does the danger index stand out on the days of the great fires in Australia?
rem The simulations of the validation case wildfire/05_danger_days: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
