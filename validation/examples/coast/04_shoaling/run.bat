@echo off
rem Waves that grow and break
rem Do waves grow in front of the beach and then break?
rem The simulations of the validation case coast/04_shoaling: results/coast/README.md
if not exist out mkdir out

fhscript run.as
