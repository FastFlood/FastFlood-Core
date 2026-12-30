The set comes from the FastWind study of November 2026 with the Bolund hill and the wind tunnels of COST 732. This is a small version that runs with the standard settings and, for Bolund, on cells of 1 m. The study used cells of 0.25 m and tuned settings. The numbers here say what a user gets without tuning.

The turning of the wind field with its direction, the main problem in the first version of the study, is solved: the first case shows it.

## What to improve

| What | Why | Work |
|---|---|---|
| Return flow at hills of any size | FastWind now has it as standard, and it brings the error on Bolund from 28 to 18%. Its lengths are in metres and fit this hill: on the same hill five times as large it does nothing. For wind that meets the gentle side of the hill (90°) the error goes up from 14 to 21% | medium |
| Results that depend on the cell size | Without the return flow, Bolund has 28% error at 1 m and 21% at 0.25 m with tuned settings. Lengths in metres and not in cells | medium |
| Vertical wind in large cells | With cells of 90 m and changing roughness the vertical wind at 6 m is 15 m/s where 1 to 3 is possible, and it counts in the total speed. The horizontal wind is fine | medium |
| Wind between buildings is too low | By 0.1 to 0.2 of the free wind near the ground, along the rows most | small, calibration |
| Gusts | The study found little skill for turbulence. Damage follows gusts | large |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| Perdigão 2017, 49 masts and lidars on two ridges | Wind over real mountains with forest | now, open |
| Askervein hill 1983 | The classic hill with gentle slopes | now |
| Joint Urban 2003, measurements in the streets | The real Oklahoma City next to the tunnel | now |
| Hurricane landfalls, FCMP towers | Extreme wind, for Maria together with the other hazards | now, on request |
