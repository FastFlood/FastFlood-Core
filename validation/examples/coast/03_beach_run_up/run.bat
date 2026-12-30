@echo off
rem Waves that run up a beach
rem How high do waves reach on a beach?
rem The simulations of the validation case coast/03_beach_run_up: results/coast/README.md
if not exist out mkdir out

fhscript run.as
