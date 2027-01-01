// The worker of the page: it loads the module (fasthazard.js, fasthazard.wasm) and runs every request of the page
// in order. The module runs the commands on a thread of its own and answers later (fhclient.js), so this worker
// stays free for the threads of the module, as the page does for the worker.
//
// Requests: {id, cmd, ...}; answers: {id, ok, result} or {id, ok: false, error}. Progress messages: {type: 'status'}.
'use strict';

importScripts('fasthazard.js', 'fhclient.js');

let fh = null;         // the client of the module (fhclient.js)
// the memory of the module, made here: 4 GB at most (-sMAXIMUM_MEMORY of wasm/CMakeLists.txt) where the device reserves
// that, else 2 or 1 GB; it starts with 256 MB and grows with what the module needs
let MAX_MEMORY = 1024 * 1024 * 1024;
const memory = (() => {
    for (const gb of [4, 2, 1]) {
        try {
            const m = new WebAssembly.Memory({ initial: 4096, maximum: gb * 16384, shared: true });
            MAX_MEMORY = gb * 1024 * 1024 * 1024;
            return m;
        } catch (e) { }
    }
    return undefined;
})();
const queue = [];
let busy = false;

function status(text) { postMessage({ type: 'status', text }); }

async function fetchBytes(url) {
    const r = await fetch(url);
    if (!r.ok) throw new Error(url + ': ' + r.status);
    return new Uint8Array(await r.arrayBuffer());
}

async function start() {
    status('Loading the module');
    const client = FastHazardClient({
        // (the threads of the module load fasthazard.js again, from here)
        mainScriptUrlOrBlob: new URL('fasthazard.js', self.location.href).href,
        locateFile: (f) => new URL(f, self.location.href).href,
        wasmMemory: memory,
        print: (t) => postMessage({ type: 'log', text: t }),
        printErr: (t) => postMessage({ type: 'log', text: t }),
        // (while a command runs: the lines a script prints, the progress of tools and exports)
        fhEvent: (kind, text, value) => postMessage({ type: 'event', kind, text, value }),
    });
    const M = await client.load(FastHazardModule);
    const FS = M.FS;
    for (const d of ['/proj', '/work', '/work/results']) { try { FS.mkdir(d); } catch (e) { } }
    status('Loading the database of projections');
    FS.writeFile('/proj/proj.db', await fetchBytes('proj/proj.db'));
    // the country map: which national elevation models an area has (without it the global elevation is used)
    try {
        const country = await fetchBytes('country/country_compress_byte_v3.tif');
        FS.mkdirTree('/data/country');
        FS.writeFile('/data/country/country_compress_byte_v3.tif', country);
    } catch (e) { postMessage({ type: 'log', text: 'no country map, no national elevation: ' + e }); }
    status('Loading the example data');
    const files = JSON.parse(new TextDecoder().decode(await fetchBytes('data/files.json')));
    await Promise.all(files.map(async (f) => FS.writeFile('/work/' + f, await fetchBytes('data/' + encodeURIComponent(f)))));
    status('Starting the scripting engine and the tools');
    const init = await client.json('init');
    const problems = await client.json('problems');
    for (const p of problems) postMessage({ type: 'log', text: 'refused at the start: ' + p });
    fh = client;
    postMessage({ type: 'ready', threads: init.threads || navigator.hardwareConcurrency || 1, files });
}

// a file of the web into the file system of the module, with its progress (the server has to allow it: CORS)
async function fetchToFile(url, path) {
    let r;
    try { r = await fetch(url); } catch (e) { throw new Error('the server did not answer, or does not allow other pages to read it (CORS): ' + url); }
    if (!r.ok) throw new Error(url + ': ' + r.status + ' ' + r.statusText);
    const total = +r.headers.get('content-length') || 0;
    const reader = r.body.getReader();
    const parts = [];
    let got = 0, last = 0;
    for (;;) {
        const { done, value } = await reader.read();
        if (done) break;
        parts.push(value);
        got += value.length;
        if (Date.now() - last > 100) {
            last = Date.now();
            postMessage({ type: 'event', kind: 'progress', text: `Downloading ${(got / 1e6).toFixed(1)} MB`, value: total ? got / total : -1 });
        }
    }
    const bytes = new Uint8Array(got);
    let o = 0;
    for (const p of parts) { bytes.set(p, o); o += p.length; }
    const FS = fh.module.FS;
    try { FS.mkdirTree(path.substring(0, path.lastIndexOf('/'))); } catch (e) { }
    FS.writeFile(path, bytes);
    return { path, size: got };
}

async function handle(m) {
    const FS = fh.module.FS;
    switch (m.cmd) {
        case 'run': return fh.json('run', m.code, m.wd || '/work');
        case 'tools': return fh.json('tools');
        case 'catalog': return fh.json('catalog');
        case 'files': return fh.json('files', m.folder || '/work');
        case 'raster': return fh.json('raster', m.path, m.crs || '', m.band || 1, m.max || 2048);
        case 'vector': return fh.json('vector', m.path, m.crs || '', m.max || 50000);
        case 'info': return fh.json('info', m.path);
        case 'export': return fh.json('export', m.path, m.format + '|' + m.out);
        case 'fetch': return fetchToFile(m.url, m.path);
        case 'write': {
            const dir = m.path.substring(0, m.path.lastIndexOf('/'));
            try { FS.mkdirTree(dir); } catch (e) { }
            FS.writeFile(m.path, new Uint8Array(m.bytes));
            return true;
        }
        case 'read': return FS.readFile(m.path);
        case 'remove': FS.unlink(m.path); return true;
        // (the memory of the module: what it has taken so far of what it may take, -sMAXIMUM_MEMORY; it does not give
        // memory back, so this is the most it needed; the files of the page are in the memory of the page besides)
        case 'memory': return { used: fh.module.HEAP8.buffer.byteLength, max: MAX_MEMORY };
        default: throw new Error('unknown request ' + m.cmd);
    }
}

async function next() {
    if (busy || !fh || queue.length === 0) return;
    busy = true;
    const m = queue.shift();
    let answer;
    try {
        const result = await handle(m);
        answer = { id: m.id, ok: true, result };
    } catch (e) {
        answer = { id: m.id, ok: false, error: String(e && e.message || e) };
    }
    // (the values of rasters and the bytes of files are moved, not copied)
    const transfer = [];
    if (answer.result && answer.result.values instanceof Float32Array) transfer.push(answer.result.values.buffer);
    else if (answer.result instanceof Uint8Array) transfer.push(answer.result.buffer);
    postMessage(answer, transfer);
    busy = false;
    setTimeout(next, 0);
}

onmessage = (e) => {
    // (a cancel does not wait in the queue: it stops what runs now)
    if (e.data.cmd === 'cancel') { if (fh) fh.module._fh_cancel(); return; }
    queue.push(e.data);
    next();
};
start().then(next).catch((e) => postMessage({ type: 'fatal', text: String(e && e.message || e) }));
