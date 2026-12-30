@echo off
rem The sea floor after an earthquake
rem Does the sea floor rise and sink as the theory of faults says?
rem The simulations of the validation case tsunami/03_earthquake_source: results/tsunami/README.md
if not exist out mkdir out

fhscript run.as
