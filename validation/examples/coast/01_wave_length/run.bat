@echo off
rem Long and short waves
rem Do short waves lag behind long ones, as they do at sea?
rem The simulations of the validation case coast/01_wave_length: results/coast/README.md
if not exist out mkdir out

fhscript run.as
