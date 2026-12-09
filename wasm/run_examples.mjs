// Runs every example of the playground (examples.json) in the module under node and reports the ones that fail.
// node wasm/run_examples.mjs build-wasm/wasm/toolbox [filter]
import fs from 'fs';
import path from 'path';
import { startModule } from './fhnode.mjs';

const dir = path.resolve(process.argv[2] || 'build-wasm/wasm/toolbox');
const filter = process.argv[3] || '';
const fh = await startModule(dir, !process.env.FH_VERBOSE);
const examples = JSON.parse(fs.readFileSync(path.join(dir, 'examples.json'), 'utf8')).filter((e) => e.title.includes(filter));
let failed = 0;
for (const ex of examples) {
    const code = /\bvoid\s+main\s*\(/.test(ex.code) ? ex.code : 'void main()\n{\n' + ex.code + '\n}\n';
    if (process.env.FH_VERBOSE) console.log("run " + ex.title);
    const r = await fh.json('run', code, '/work');
    if (!r.ok) {
        failed++;
        console.log(`FAIL ${ex.title}: ${r.errors.trim().split('\n')[0]}`);
    } else if (r.seconds > 5) {
        console.log(`slow ${ex.title}: ${r.seconds.toFixed(1)} s`);
    }
}
console.log(`${examples.length - failed} of ${examples.length} examples ran`);
fh.stop();
process.exit(failed ? 1 : 0);
