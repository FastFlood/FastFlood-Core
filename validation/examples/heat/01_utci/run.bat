@echo off
rem UTCI, the temperature that a person feels
rem Is the heat index computed as it was defined?
rem The simulations of the validation case heat/01_utci: results/heat/README.md
if not exist out mkdir out

fhscript run.as
