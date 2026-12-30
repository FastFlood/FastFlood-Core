@echo off
rem A column of sand that falls over
rem How far does a pile of sand spread when its wall is taken away?
rem The simulations of the validation case landslide/05_sand_column: results/landslide/README.md
if not exist out mkdir out

fhscript run.as
