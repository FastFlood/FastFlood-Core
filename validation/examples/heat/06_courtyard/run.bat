@echo off
rem A dark courtyard
rem And in a courtyard where the autumn sun does not reach the ground?
rem The simulations of the validation case heat/06_courtyard: results/heat/README.md
if not exist out mkdir out

fhscript run.as
