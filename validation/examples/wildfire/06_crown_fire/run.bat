@echo off
rem Fire from crown to crown
rem Does fire run through the tops of the trees as fast as it did in forests in Canada?
rem The simulations of the validation case wildfire/06_crown_fire: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
