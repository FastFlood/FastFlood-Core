Two cases have an exact answer: a dam that breaks and a river with a steady flow. They test the dynamic water solver and the fast method. Then come ten real floods, five in large rivers and five flash floods or a mix. They are a selection from the 281 floods of the global validation of FastFlood.

The real floods need a key, because FastFlood downloads the terrain and the discharges. Set `FASTHAZARD_KEY` to run them. Without a key the page shows the observed flood and the scores of the global validation.

## What to improve

| What | Why | Work |
|---|---|---|
| Run the ten floods without a key | The terrain is the only thing missing. A clip of a free elevation model per event (1 to 5 MB) makes them run anywhere | small |
| Test depth, not only extent | A flood extent is the same for many depths in a steep valley. High water marks tell more | medium |
| Test the time of the flood | The arrival and the peak are not tested. The dynamic run can be compared with gauges | medium |
| Flash floods with mud and wood | On Dominica water alone reaches a quarter of the mapped flash floods, see the multi-hazard page | large |

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| USGS Short-Term Network, high water marks | Water depth for every large US flood | now, public domain |
| SWOT satellite, river levels and slopes | Levels in rivers wider than 50 to 100 m, worldwide | now, NASA PO.DAAC |
| Copernicus Global Flood Monitoring (Sentinel-1) | Extent of every flood since 2015, several dates per flood | now |
| NISAR satellite | Floods under trees, twice every 12 days | 2026 and later |
