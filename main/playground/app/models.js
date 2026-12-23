// The hazard models of the program in the browser and the Android app: every run in a worker of its own with the
// models module (fasthazard_models.js and .wasm, wasm/fhmodels.cpp), as a computer runs every model as a program in a
// process of its own. The program asks for a run from one of its threads (util/platform/processrunweb.cpp); this script
// does the rest on the page:
//   - the files of the run go into the file system of the worker at the same paths: the folder of the run, and every
//     argument that names a file or folder of the program (also in a list: a.tif,b.tif);
//   - the model runs there (callMain), its output goes to the program line by line;
//   - the files it wrote or changed in those folders come back into the file system of the program, then its end.
// A run is stopped by ending its worker (and with it the threads of the model).
//
// The module is compiled once, at the first run, and shared by all runs; every run has its own memory (4 GB where the
// device reserves that, else 2 or 1 GB). On the Android app a worker can not load the files of the app itself, so
// everything a worker needs comes from this page: the compiled module, the scripts as blobs, the projections and the
// country map (which national elevation models an area has).
// (the threads of a model: Emscripten before 3.1.58 starts them from a script of their own, fasthazard_models.worker.js,
// which the main script names; a worker made from a blob can not find it by that name, so it gets a blob of it too)
'use strict';

window.fhModels = (() => {
  const SCRIPT = 'fasthazard_models.js', WASM = 'fasthazard_models.wasm', THREADS = 'fasthazard_models.worker.js';
  const COUNTRY = '/data/country/country_compress_byte_v3.tif';   // (packed in fasthazard_app.data)
  const Plain = window.fhPlainWorker || window.Worker;   // (not counted as a thread of the program, index.html)
  const runs = new Map();
  let shared = null;

  // whether the models module is next to the program (asked once, before the program starts: FH_MODELS)
  const available = fetch(SCRIPT, { method: 'HEAD', cache: 'no-store' }).then((r) => r.ok).catch(() => false);

  function log(t) { try { if (window.FastHazardAndroid) { FastHazardAndroid.log(t); return; } } catch (e) { } console.log('[models] ' + t); }

  // to the program (processrunweb.cpp)
  const output = (id, text) => Module.ccall('fh_webprocess_output', null, ['number', 'string'], [id, text]);
  const end = (id, code, error) => Module.ccall('fh_webprocess_end', null, ['number', 'number', 'string'], [id, code, error || '']);

  // what every run shares: the compiled module, its script, the database of PROJ and the country map of the program
  function sharedParts() {
    if (!shared) {
      shared = (async () => {
        const t0 = performance.now();
        const [module, text] = await Promise.all([
          WebAssembly.compileStreaming ? WebAssembly.compileStreaming(fetch(WASM)).catch(async () => WebAssembly.compile(await (await fetch(WASM)).arrayBuffer()))
                                       : fetch(WASM).then((r) => r.arrayBuffer()).then((b) => WebAssembly.compile(b)),
          fetch(SCRIPT).then((r) => { if (!r.ok) throw new Error(SCRIPT + ': ' + r.status); return r.text(); })]);
        const script = URL.createObjectURL(new Blob([text], { type: 'text/javascript' }));
        let threads = null;
        if (text.includes(THREADS)) {
          const r = await fetch(THREADS);
          if (!r.ok) throw new Error(THREADS + ': ' + r.status);
          threads = URL.createObjectURL(new Blob([await r.text()], { type: 'text/javascript' }));
        }
        let proj = null;
        try { proj = Module.FS.readFile('/proj/proj.db'); } catch (e) { }
        let country = null;
        try { country = { path: COUNTRY, data: Module.FS.readFile(COUNTRY) }; } catch (e) { log('no country map (' + COUNTRY + '): no national elevation'); }
        log('models module ready (' + Math.round(performance.now() - t0) + ' ms)');
        return { module, script, threads, proj, country };
      })();
      shared.catch(() => { shared = null; });
    }
    return shared;
  }

  // the files of the program to copy into the worker: path -> bytes
  function collect(dir, args) {
    const FS = Module.FS, files = new Map(), dirs = new Set();
    let bytes = 0;
    const stat = (p) => { try { return FS.stat(p); } catch (e) { return null; } };
    const add = (p, depth) => {
      const s = stat(p);
      if (!s || files.has(p)) return;
      if (FS.isFile(s.mode)) {
        files.set(p, FS.readFile(p));
        bytes += s.size;
      } else if (FS.isDir(s.mode) && depth < 8) {
        dirs.add(p);
        for (const n of FS.readdir(p)) if (n !== '.' && n !== '..') add(p.replace(/\/$/, '') + '/' + n, depth + 1);
      }
    };
    // (a folder named in an argument, but never the whole file system or home folder)
    const wide = (p) => /^\/(home\/web_user\/?|home\/?|tmp\/?|)$/.test(p);
    const abs = (p) => p.startsWith('/') ? p : dir.replace(/\/$/, '') + '/' + p;
    if (dir && !wide(dir)) add(dir, 0);
    for (const a of args) {
      for (const piece of String(a).split(/[,;]/)) {
        if (!piece || piece.startsWith('-') || piece.length > 1024) continue;
        const p = abs(piece);
        if (!wide(p)) add(p, 0);
      }
    }
    return { files, dirs: [...dirs], bytes };
  }

  async function start(id, program, args, dir) {
    const name = String(program).split(/[\\/]/).pop().replace(/\.(exe|js|wasm)$/i, '').toLowerCase();
    try {
      const parts = await sharedParts();
      const { files, dirs, bytes } = collect(dir, args);
      const worker = new Plain(URL.createObjectURL(new Blob(['(' + modelWorker.toString() + ')()'], { type: 'text/javascript' })));
      runs.set(id, worker);
      worker.onmessage = (e) => {
        const m = e.data;
        if (m.t === 'out') output(id, m.s);
        else if (m.t === 'log') log(m.s);
        else if (m.t === 'files') {
          for (const f of m.files) {
            try {
              Module.FS.mkdirTree(f.path.replace(/\/[^/]*$/, '') || '/');
              Module.FS.writeFile(f.path, new Uint8Array(f.data));
            } catch (err) { output(id, 'could not keep ' + f.path + ': ' + err); }
          }
        } else if (m.t === 'end') {
          runs.delete(id); worker.terminate(); end(id, m.code, m.error);
        }
      };
      worker.onerror = (e) => {
        if (!runs.has(id)) return;
        runs.delete(id); worker.terminate(); end(id, -1, 'the model stopped: ' + (e.message || 'an error'));
      };
      log(name + ': ' + files.size + ' files (' + (bytes / 1048576).toFixed(1) + ' MB) to its worker');
      worker.postMessage({
        program: name, args, dir, dirs, script: parts.script, threads: parts.threads, module: parts.module, proj: parts.proj, country: parts.country,
        files: [...files].map(([path, data]) => ({ path, data })),
        env: Object.assign({ PROJ_DATA: '/proj', PROJ_LIB: '/proj' }, typeof fhWebRoute === 'function' ? fhWebRoute() : {}),
        cores: navigator.hardwareConcurrency || 2,
      });
    } catch (e) {
      runs.delete(id);
      end(id, -1, 'the model could not start: ' + (e && e.message || e));
    }
  }

  function kill(id) {
    const w = runs.get(id);
    if (!w) return;
    runs.delete(id);
    w.terminate();
    end(id, -1, 'stopped');
  }

  // --- the worker of a run (its own script, from the text of this function) --------------------------------------
  function modelWorker() {
    self.onmessage = async (e) => {
      const r = e.data;
      // the output to the page in pieces: by the clock, and the rest by a timer and at the end
      let pending = '', timer = 0, sent = performance.now();
      const flush = () => {
        if (timer) { clearTimeout(timer); timer = 0; }
        if (pending) { postMessage({ t: 'out', s: pending }); pending = ''; }
        sent = performance.now();
      };
      const line = (s) => {
        pending += s + '\n';
        if (pending.length > 65536 || performance.now() - sent > 100) flush();
        else if (!timer) timer = setTimeout(flush, 50);
      };
      let memory, limit = 0;
      for (const gb of [4, 2, 1]) {
        try { memory = new WebAssembly.Memory({ initial: 4096, maximum: gb * 16384, shared: true }); limit = gb * 2 ** 30; break; } catch (err) { }
      }
      try {
        importScripts(r.script);
        // the end of the run: the model runs on a thread of its own (-sPROXY_TO_PTHREAD, wasm/fhmodels.cpp), callMain
        // only starts it; fhRunDone gives its exit code, an abort of the module its reason
        let finish;
        const finished = new Promise((resolve) => { finish = resolve; });
        const M = await FastHazardModels({
          fhRunDone: (c) => finish({ code: c, error: '' }),
          onAbort: (what) => finish({ code: -1, error: 'the model stopped: ' + (what || 'an error') }),
          wasmMemory: memory,
          mainScriptUrlOrBlob: r.script,
          locateFile: (path, prefix) => (r.threads && path.endsWith('.worker.js')) ? r.threads : prefix + path,
          instantiateWasm: (imports, done) => {
            WebAssembly.instantiate(r.module, imports).then((inst) => done(inst, r.module));
            return {};
          },
          print: line, printErr: line,
          preRun: [(m) => {
            Object.assign(m.ENV, r.env);
            // the threads of a run: at most cores + 2 of OpenMP (all its teams together) and 6 of FFRunAsync
            // (common/ffrunasync.h), with the pool of the program (cores) within the 2 cores + 12 workers made at the
            // start (-sPTHREAD_POOL_SIZE, wasm/CMakeLists.txt), so that a run does not wait for more to load
            m.ENV.KMP_DEVICE_THREAD_LIMIT = String(r.cores + 2);
            m.ENV.KMP_WARNINGS = '0';
            m.ENV.FF_ASYNC_MAX_THREADS = '6';
            if (limit) m.ENV.FH_MEMORY_LIMIT = String(limit);
          }],
        });
        const FS = M.FS;
        // the inputs, at the same paths as in the program
        if (r.proj) { FS.mkdirTree('/proj'); FS.writeFile('/proj/proj.db', r.proj); }
        if (r.country) { FS.mkdirTree(r.country.path.replace(/\/[^/]*$/, '')); FS.writeFile(r.country.path, r.country.data); }
        for (const d of r.dirs) FS.mkdirTree(d);
        if (r.dir) FS.mkdirTree(r.dir);
        for (const f of r.files) { FS.mkdirTree(f.path.replace(/\/[^/]*$/, '') || '/'); FS.writeFile(f.path, f.data); }
        // what is there now, to send back only what the model wrote
        const roots = [...new Set([r.dir, ...r.dirs, ...r.files.map((f) => f.path.replace(/\/[^/]*$/, ''))].filter((p) => p && p !== '/'))];
        const walk = (p, out) => {
          let s;
          try { s = FS.stat(p); } catch (err) { return; }
          if (FS.isFile(s.mode)) out.set(p, s.mtime.getTime() + ':' + s.size);
          else if (FS.isDir(s.mode)) for (const n of FS.readdir(p)) if (n !== '.' && n !== '..') walk(p.replace(/\/$/, '') + '/' + n, out);
        };
        const snapshot = () => { const m = new Map(); for (const p of roots) walk(p, m); return m; };
        const before = snapshot();
        if (r.dir) FS.chdir(r.dir);
        try {
          M.callMain([r.program, ...r.args]);
        } catch (err) {
          // ('unwind': Emscripten handing over to the thread of the model, no error)
          if (err && err.name === 'ExitStatus') finish({ code: err.status, error: '' });
          else if (err !== 'unwind') finish({ code: -1, error: 'the model stopped: ' + (err && err.message || err) });
        }
        const { code, error } = await finished;
        flush();
        // the files it wrote, back to the program
        const after = snapshot(), back = [];
        let bytes = 0;
        for (const [p, v] of after) {
          if (before.get(p) === v) continue;
          const data = FS.readFile(p);
          back.push({ path: p, data: data.buffer.slice(data.byteOffset, data.byteOffset + data.byteLength) });
          bytes += data.byteLength;
          if (bytes > 256 * 1048576) { const part = back.splice(0); postMessage({ t: 'files', files: part }, part.map((f) => f.data)); bytes = 0; }
        }
        if (back.length) postMessage({ t: 'files', files: back }, back.map((f) => f.data));
        postMessage({ t: 'end', code: typeof code === 'number' ? code : 0, error });
      } catch (err) {
        flush();
        postMessage({ t: 'end', code: -1, error: 'the model could not run: ' + (err && err.message || err) });
      }
    };
  }

  return { available, start, kill };
})();
