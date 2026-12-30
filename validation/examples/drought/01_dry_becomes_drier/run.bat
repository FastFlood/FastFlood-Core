@echo off
rem Less rain in a dry month
rem What does 20 mm less rain do to a month that was dry already?
rem The simulations of the validation case drought/01_dry_becomes_drier: results/drought/README.md
if not exist out mkdir out

fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 10 -alpha 120.0 -beta 4.0 -gamma -170.0 -sm 0.25 -rainmult 0.8 -speiout out/spei.tif -tableout out/events.csv
