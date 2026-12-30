@echo off
rem Behind a noise barrier
rem How much quieter is it behind a wall along the road?
rem The simulations of the validation case noise/04_barrier: results/noise/README.md
if not exist out mkdir out

fhscript run.as
