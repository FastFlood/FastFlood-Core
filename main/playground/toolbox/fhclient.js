// The commands of the module (fasthazard_web.cpp) as promises: post(cmd, a, b, n, m) runs the command on the
// engine thread of the module and resolves with {text, data} when its answer arrives (data: the values of a raster,
// a Float32Array, or null). The thread that calls this stays free in the meantime, as Emscripten needs it to be.
// Used by the worker of the page (importScripts) and by the scripts of node (require).
'use strict';

function FastHazardClient(options) {
    const pending = new Map();
    let nextId = 1;
    const moduleOptions = Object.assign({}, options, {
        fhAnswer: (id, textPtr, dataPtr, bytes) => {
            const M = client.module;
            const text = M.UTF8ToString(textPtr);
            let data = null;
            if (dataPtr && bytes > 0) {
                // (a copy: the memory of the module is shared with its threads and can not be handed over)
                data = new Float32Array(bytes >> 2);
                data.set(M.HEAPF32.subarray(dataPtr >> 2, (dataPtr >> 2) + (bytes >> 2)));
                M._free(dataPtr);
            }
            M._free(textPtr);
            const p = pending.get(id);
            pending.delete(id);
            if (p) p.resolve({ text, data });
        },
    });
    const client = {
        module: null,
        async load(factory) {
            client.module = await factory(moduleOptions);
            client.postRaw = client.module.cwrap('fh_post', null, ['number', 'string', 'string', 'string', 'number', 'number']);
            return client.module;
        },
        post(cmd, a = '', b = '', n = 0, m = 0) {
            return new Promise((resolve, reject) => {
                const id = nextId++;
                pending.set(id, { resolve, reject });
                client.postRaw(id, cmd, a, b, n, m);
            });
        },
        async json(cmd, a, b, n, m) {
            const r = await client.post(cmd, a, b, n, m);
            const j = JSON.parse(r.text);
            if (j && !Array.isArray(j) && j.error) throw new Error(j.error);
            if (r.data) j.values = r.data;
            return j;
        },
    };
    return client;
}

if (typeof module !== 'undefined') module.exports = { FastHazardClient };
