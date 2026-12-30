@echo off
rem The shape of a fire in the wind
rem Does a fire from one point grow into the right ellipse?
rem The simulations of the validation case wildfire/03_ellipse: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
