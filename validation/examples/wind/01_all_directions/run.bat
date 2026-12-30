@echo off
rem The same wind from every direction
rem Is the wind over flat land even, whatever its direction?
rem The simulations of the validation case wind/01_all_directions: results/wind/README.md
if not exist out mkdir out

fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond 10.0 -vybcond 3.061616997868383e-15 -vtotout out/01_speed.tif -vxyzout out/01_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond 7.071067811865474 -vybcond 7.071067811865477 -vtotout out/02_speed.tif -vxyzout out/02_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -2.4492935982947065e-15 -vybcond 10.0 -vtotout out/03_speed.tif -vxyzout out/03_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -7.071067811865477 -vybcond 7.071067811865474 -vtotout out/04_speed.tif -vxyzout out/04_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -10.0 -vybcond -1.8369701987210296e-15 -vtotout out/05_speed.tif -vxyzout out/05_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond -7.071067811865475 -vybcond -7.071067811865477 -vtotout out/06_speed.tif -vxyzout out/06_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond 1.2246467991473533e-15 -vybcond -10.0 -vtotout out/07_speed.tif -vxyzout out/07_v.tif
fastwind -sim -dem inputs/flat.tif -man 0.001 -vxbcond 8.66025403784439 -vybcond -4.999999999999992 -vtotout out/08_speed.tif -vxyzout out/08_v.tif
