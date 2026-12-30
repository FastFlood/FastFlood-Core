@echo off
rem The same drought, two degrees warmer
rem How much more water does warmer air take?
rem The simulations of the validation case drought/04_warming: results/drought/README.md
if not exist out mkdir out

fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_1 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 1.0 -speiout out/01_spei.tif -tableout out/01_events.csv
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_2 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 2.0 -speiout out/02_spei.tif -tableout out/02_events.csv
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_3 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 3.0 -speiout out/03_spei.tif -tableout out/03_events.csv
fastdrought -sim -dem inputs/dem.tif -events_dir inputs/set_4 -events 1 -alpha 726.0962382841547 -beta 20.0 -gamma -723.257650283492 -sm 0.25 -deltatt 4.0 -speiout out/04_spei.tif -tableout out/04_events.csv
