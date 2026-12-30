@echo off
rem A dam that breaks
rem Does a wall of water run out at the right speed, over dry land and over water?
rem The simulations of the validation case flood/01_dam_break: results/flood/README.md
if not exist out mkdir out

fhscript run.as
