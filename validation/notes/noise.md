Sound that fades with distance, along a road and from one machine, in all directions, behind a wall and over soft ground. The references are physics, the rule of Maekawa for walls and the official European test cases.

## What to improve

| What | Why | Work |
|---|---|---|
| Soft ground | It takes 3 dB away where the European cases give 5 dB | small |
| Sound per tone | One number in dB(A) hides that low tones pass walls. Octave bands as in CNOSSOS | large |

Repaired in December 2026: walls of one cell are no longer missed, and a single machine can count as one source. [FIXES.md](../../FIXES.md) tells how.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| ISO/TR 17534-4, all 28 test cases | Hills, buildings, side paths and reflections | now, values in NoiseModelling |
| EU noise maps under the Environmental Noise Directive | Lden along roads and railways in cities | now, EEA |
| Bruitparif (Paris) and RIVM (the Netherlands) | Sound that was measured all year | now, open |
