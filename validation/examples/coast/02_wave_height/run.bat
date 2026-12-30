@echo off
rem Waves that keep their height
rem Does a wave lose height on its way when nothing slows it down?
rem The simulations of the validation case coast/02_wave_height: results/coast/README.md
if not exist out mkdir out

fhscript run.as
