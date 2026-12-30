@echo off
rem Tohoku, Japan 2011
rem When did the wave pass the buoys in the ocean, and how high was it?
rem The simulations of the validation case tsunami/06_tohoku_2011: results/tsunami/README.md
if not exist out mkdir out

fasttsunami -dem ../../../data/tsunami/tohoku/dem.tif -bathy ../../../data/tsunami/tohoku/dem.tif -displacement ../../../data/tsunami/tohoku/source.tif -nodispersive -nest off -duration 130 -historyout inputs/set_1 -framedt 60 -waveout out/wave.tif -inunout out/land.tif -arrivalout out/arrival.tif -dout out/ground.tif
