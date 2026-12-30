@echo off
rem A wave that runs up a beach
rem How high does a wave climb on a plain beach?
rem The simulations of the validation case tsunami/01_beach: results/tsunami/README.md
if not exist out mkdir out

fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 3.176992838765118 -waveout out/01_wave.tif -inunout out/01_land.tif -arrivalout out/01_arrival.tif -dout out/01_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_2.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 3.0507393225745534 -waveout out/02_wave.tif -inunout out/02_land.tif -arrivalout out/02_arrival.tif -dout out/02_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_3.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 2.9833527892337997 -waveout out/03_wave.tif -inunout out/03_land.tif -arrivalout out/03_arrival.tif -dout out/03_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_4.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 2.8837984758849298 -waveout out/04_wave.tif -inunout out/04_land.tif -arrivalout out/04_arrival.tif -dout out/04_ground.tif
fasttsunami -dem inputs/dem.tif -bathy inputs/dem.tif -displacement inputs/hump_5.tif -nokajiura -nest off -manning 0.005 -mindepth 0 -blend 0 -duration 2.8132570043962755 -waveout out/05_wave.tif -inunout out/05_land.tif -arrivalout out/05_arrival.tif -dout out/05_ground.tif
