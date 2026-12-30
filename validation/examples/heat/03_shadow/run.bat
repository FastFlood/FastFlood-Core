@echo off
rem The length of a shadow at noon
rem Is the sun in the right place, in summer and in winter?
rem The simulations of the validation case heat/03_shadow: results/heat/README.md
if not exist out mkdir out

fhscript run.as
