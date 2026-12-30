@echo off
rem The same road in other directions
rem Does the noise depend on the direction of the road on the map?
rem The simulations of the validation case noise/03_all_directions: results/noise/README.md
if not exist out mkdir out

fhscript run.as
