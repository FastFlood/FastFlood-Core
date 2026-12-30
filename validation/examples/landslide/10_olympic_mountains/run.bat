@echo off
rem Olympic Mountains, 1980s
rem Do small slides in a logged valley turn into debris flows that follow the streams?
rem The simulations of the validation case landslide/10_olympic_mountains: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
