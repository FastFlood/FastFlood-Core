@echo off
rem How fast fire spreads in 40 fuels
rem Does the fire run as fast as in the program that the US fire services use?
rem The simulations of the validation case wildfire/01_spread_rate: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
