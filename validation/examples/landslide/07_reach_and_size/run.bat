@echo off
rem Large landslides go further
rem Does the debris reach as far as real landslides of the same size?
rem The simulations of the validation case landslide/07_reach_and_size: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
