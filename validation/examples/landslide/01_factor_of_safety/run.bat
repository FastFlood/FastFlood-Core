@echo off
rem When a slope fails
rem Is the balance between weight, friction, cohesion and water right?
rem The simulations of the validation case landslide/01_factor_of_safety: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
