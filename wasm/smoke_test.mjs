// The module in node (the CI, wasm.yml): loads the example data and proj.db, starts FastHazard, runs a script with a
// map, a tool and a function of the GIS, and checks what it prints. node wasm/smoke_test.mjs build-wasm/wasm/toolbox
import path from 'path';
import { startModule } from './fhnode.mjs';

const dir = path.resolve(process.argv[2] || 'build-wasm/wasm/toolbox');
const fh = await startModule(dir);
const problems = await fh.json('problems');
if (problems.length) console.log('registrations refused:\n' + problems.join('\n'));
const n = (await fh.json('tools')).length;
console.log(`${n} tools`);
const r = await fh.json('run', `void main()
{
    Map dem = LoadMap("valley_dem.tif");
    Map@ slope = Slope(dem);
    SaveMap(slope, "results/slope.tif");
    DataAdd("dem", dem);
    array<string>@ t = RunTool("Statistics", "map=dem");
    Shapes@ roads = LoadVector("roads.geojson");
    SaveVector(roads, "results/roads.geojson");
    Print("rows " + dem.Rows() + " cols " + dem.Cols() + " max " + Maximum(dem) + " average " + Average(slope));
}
`, '/work');
console.log(JSON.stringify(r, null, 1));
const info = await fh.json('raster', '/work/results/slope.tif', '', 1, 512);
console.log('slope', info.width, info.height, info.min, info.max);
const ok = info.values instanceof Float32Array && info.values.length === info.width * info.height && problems.length === 0 && r.ok && n > 150 && /rows \d+ cols \d+/.test(r.output) && info.width > 0 && info.max > 0;
console.log(ok ? 'smoke test: ok' : 'smoke test: FAILED');
process.exit(ok ? 0 : 1);
