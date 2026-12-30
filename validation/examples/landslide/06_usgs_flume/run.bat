@echo off
rem The debris flow flume of the USGS
rem How far does 10 m³ of real debris run out at the end of a long flume?
rem The simulations of the validation case landslide/06_usgs_flume: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
