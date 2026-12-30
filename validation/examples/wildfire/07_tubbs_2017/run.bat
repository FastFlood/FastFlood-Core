@echo off
rem Tubbs fire, California 2017
rem How far had the fire that reached Santa Rosa come after five and a half hours?
rem The simulations of the validation case wildfire/07_tubbs_2017: results/wildfire/README.md
if not exist out mkdir out

fhscript run.as
