FastDrought measures drought with the SPEI, the balance of rain and evaporation on a common scale. The cases test how the index moves when the rain changes, how rare a drought of once in 50 years is in a century of records, a real drought in Kansas, and the extra evaporation in a warmer climate.

## What to improve

| What | Why | Work |
|---|---|---|
| Evaporation by climate zone | The extra evaporation per °C is one number for the whole world. The climate models differ from 1.5 to 4% between regions | small |
| One distribution for all months | A dry July and a dry January are not the same. The R package fits every month apart | medium |
| Say when the events are not real | Without event files the program makes up events and says little about it. That should be a clear warning | small |
| Drought over seasons | The return periods are for single months. Farmers and water managers look at 3 to 12 months | medium |

Repaired in December 2026: evaporation rises by 2.75% per °C, the middle of what climate models give (Scheff and Frierson 2014). It was 5%.

## Data for the next cases

| Data | What it can test | Available |
|---|---|---|
| SPEIbase, global from 1901 | The index anywhere on Earth | now, open |
| US Drought Monitor | Drought classes week by week since 2000 | now |
| GRACE-FO satellites | Water that is missing in the ground | now, NASA |
| EM-DAT and FAO crop statistics | Damage by drought, for the risk part | now, free for research |
