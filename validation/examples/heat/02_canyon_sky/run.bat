@echo off
rem The sky seen from a street
rem How much sky is left between two rows of houses?
rem The simulations of the validation case heat/02_canyon_sky: results/heat/README.md
if not exist out mkdir out

fhscript run.as
