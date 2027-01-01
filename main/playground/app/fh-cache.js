// The module of the page kept in the browser (Cache Storage), so that a second visit starts without downloading it
// again: fasthazard.wasm (tens of MB), its JavaScript, the preloaded data (.data), the database of projections and
// the example data. Loaded by the service worker (coi-serviceworker.js, importScripts), which also gives the pages
// the headers threads need.
//
// The files of one build belong together: they are kept under the version of the build (module-version.txt next to
// them, written by wasm/CMakeLists.txt from the hash of the .wasm). The version is asked for again when a page is
// opened (not while it loads: the files of one page always come from one version); a new version is fetched once and
// the files of older versions are removed; without a network the kept version is used. Everything else (the page, its scripts and styles, map tiles, data of the web) goes to the network as before.
'use strict';

(() => {
    // the files that are kept: the module, its data and the example data, in the folder of the service worker
    const KEEP = /(\.wasm|\.data|fasthazard(_app|_models)?\.js|fasthazard\.worker\.js|proj\/proj\.db|country\/[^?/]+\.tif|\/data\/[^?]+)$/;
    const scope = new URL(self.registration ? self.registration.scope : self.location.href);
    const prefix = 'fh-module:' + scope.pathname + ':';
    let version = null, stale = true, pending = null;

    async function currentVersion() {
        if (version && !stale) return version;
        if (pending) return pending;
        pending = (async () => {
            try {
                const r = await fetch(new URL('module-version.txt', scope).href, { cache: 'no-store' });
                if (r.ok) {
                    const v = (await r.text()).trim();
                    if (/^[0-9a-f]{6,64}$/.test(v)) {
                        if (v !== version) await prune(v);
                        version = v;
                    }
                }
            } catch (e) {
                // (no network: the version kept last, if any)
                if (!version) {
                    const names = (await caches.keys()).filter((n) => n.startsWith(prefix));
                    if (names.length) version = names[names.length - 1].slice(prefix.length);
                }
            }
            stale = false;
            pending = null;
            return version;
        })();
        return pending;
    }

    async function prune(keep) {
        for (const name of await caches.keys()) {
            if (name.startsWith(prefix) && name !== prefix + keep) await caches.delete(name);
        }
    }

    // a page is opened: its files are of the version the server has now
    self.fhCacheNavigate = () => { stale = true; currentVersion(); };

    // a response for a request, from the cache of the version when it is kept there; null: not for the cache
    self.fhCacheRespond = (request) => {
        if (request.method !== 'GET' || request.headers.has('range')) return null;
        const url = new URL(request.url);
        if (url.origin !== scope.origin || !url.pathname.startsWith(scope.pathname) || !KEEP.test(url.pathname)) return null;
        return (async () => {
            const v = await currentVersion();
            if (!v) return fetch(request);
            const cache = await caches.open(prefix + v);
            const key = url.origin + url.pathname;
            const hit = await cache.match(key);
            if (hit) return hit;
            const r = await fetch(request);
            if (r.ok && r.status === 200) {
                try { await cache.put(key, r.clone()); } catch (e) { /* (full: served from the network) */ }
            }
            return r;
        })();
    };
})();
