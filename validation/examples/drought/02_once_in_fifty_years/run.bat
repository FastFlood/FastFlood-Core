@echo off
rem The drought of once in 50 years
rem Is the driest month of 50 years as extreme as in a century of records?
rem The simulations of the validation case drought/02_once_in_fifty_years: results/drought/README.md
if not exist out mkdir out

fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 1 -alpha 120 -beta 4 -gamma -170 -sm 0.25 -speiout out/spei.tif -tableout out/events.csv
