@echo off
rem Kansas in the drought of 2011
rem Does the model count the length and the size of a real drought right?
rem The simulations of the validation case drought/03_kansas_2011: results/drought/README.md
if not exist out mkdir out

fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 5 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -speiout out/spei.tif -tableout out/events.csv
