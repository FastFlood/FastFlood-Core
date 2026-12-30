@echo off
rem A square in Gothenburg
rem Is the radiant heat on a paved square right through the day?
rem The simulations of the validation case heat/04_square: results/heat/README.md
if not exist out mkdir out

fhscript run.as
