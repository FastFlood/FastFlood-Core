@echo off
rem Over hard and soft ground
rem How much sound does grass take away, compared with asphalt?
rem The simulations of the validation case noise/05_ground: results/noise/README.md
if not exist out mkdir out

fhscript run.as
