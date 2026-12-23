// The module under node, as the worker of the page has it (web/fhclient.js): the example data and proj.db in its file
// system, started, and its commands as promises. For the tests: smoke_test.mjs, run_examples.mjs.
import fs from 'fs';
import path from 'path';
import { createRequire } from 'module';

export async function startModule(dir, quiet = false) {
    const require = createRequire(import.meta.url);
    const { FastHazardClient } = require(path.join(dir, 'fhclient.js'));
    const factory = require(path.join(dir, 'fasthazard.js'));
    const options = { locateFile: (f) => path.join(dir, f) };
    if (quiet) { options.print = () => {}; options.printErr = () => {}; }
    const fh = FastHazardClient(options);
    const M = await fh.load(factory);
    const FS = M.FS;
    for (const d of ['/proj', '/work', '/work/results']) { try { FS.mkdir(d); } catch (e) { } }
    FS.writeFile('/proj/proj.db', fs.readFileSync(path.join(dir, 'proj', 'proj.db')));
    const country = path.join(dir, 'country', 'country_compress_byte_v3.tif');
    if (fs.existsSync(country)) { FS.mkdirTree('/data/country'); FS.writeFile('/data/country/country_compress_byte_v3.tif', fs.readFileSync(country)); }
    for (const f of JSON.parse(fs.readFileSync(path.join(dir, 'data', 'files.json'), 'utf8'))) {
        FS.writeFile('/work/' + f, fs.readFileSync(path.join(dir, 'data', f)));
    }
    // (the threads of the module do not keep node running by themselves)
    const alive = setInterval(() => {}, 1 << 30);
    fh.stop = () => clearInterval(alive);
    await fh.json('init');
    return fh;
}
