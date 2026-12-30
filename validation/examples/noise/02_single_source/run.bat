@echo off
rem Noise of one machine
rem And from a single source, such as a pump or a wind turbine?
rem The simulations of the validation case noise/02_single_source: results/noise/README.md
if not exist out mkdir out

fhscript run.as
