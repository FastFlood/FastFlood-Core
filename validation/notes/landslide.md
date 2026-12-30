Three questions: when does a slope fail, how fast does the debris move, and how far does it go. The first cases have exact answers, then come a laboratory, the debris flow flume of the USGS and the landslides of Hurricane Maria on Dominica. The largest of those give the real reach of landslides against their size. The last cases are real landslides, one by one, with the ground measured before and after.

## What to improve

| What | Why | Work |
|---|---|---|
| A standard material for large rock avalanches | The dry one stops after a quarter of the way at Acheron, the wet landslide reaches 84% of the ground (landslide/11). Large avalanches have less friction (Lucas and others 2014: the volume to the power −0.0774), and with that the dry one still stops halfway. More avalanches of different size can tell what is right | medium |
| Streams narrower than a cell | The slide of 2021 in the Cascades spreads three times too wide, because the stream that held it is one cell of 10 m wide (landslide/09). A terrain of 2 to 5 m, or streams burnt into it | medium |
| Debris from the bed | In the Olympic Mountains the flows take half of the measured debris (landslide/10). A map of how wet the beds are, and the water of the streams, come first | medium |
| Piles and the friction angle | The spread of a column depends on the angle in the model, and not in the laboratory | medium |
| Set the cohesion again | FastSlide counted cohesion a hundred times too little. Now it counts in full, and maps with a cohesion set by hand give fewer landslides. The automatic calibration takes care of itself | medium |
| Pull of an earthquake | The force of the ground motion lowers the grip on the slope without the friction angle in it. Newmark's formula has it | small |
| Friction from real landslides | The reach of landslides in your own inventory (1.9 million, with drop and length on a 30 m elevation model) can set the friction per rock type and size | medium |

Changed in December 2026: the debris model works out the behaviour of the mixture from its grains, rivers run on in the rain, and beds erode by the stress of the flow ([FIXES.md](../../FIXES.md#debris-water-and-solids), which also says which numbers were chosen with these cases in view). Cohesion in the factor of safety now has the right unit, in the tool and in FastSlide, and the ground water no longer adds its weight twice in the tools. Slopes in FastSlide are stronger for the same cohesion than before, so a calibration by hand has to be made again.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| Your harvest of 1.9 million landslides, 80,000 of them from rain | Drop over length by size, trigger and rock | now, in your landslide folder |
| USGS debris flow flume, videos and sensors | Depth and pressure in time at 32 and 66 m | now, public domain |
| GDCLD, 9 earthquakes with mapped landslides | Where slopes fail in an earthquake, with NewmarkDisplacement | now, CC BY 4.0 |
| NISAR satellite | Slow landslides and new scars under trees, every 12 days | 2026 and later |
