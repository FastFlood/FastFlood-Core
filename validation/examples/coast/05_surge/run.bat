@echo off
rem A storm surge over low land
rem Does the water stop where the land is as high as the surge?
rem The simulations of the validation case coast/05_surge: results/coast/README.md
if not exist out mkdir out

fhscript run.as
