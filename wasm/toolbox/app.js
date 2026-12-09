// FastHazard Toolbox: the algorithms of FastHazard (worker.js runs the WebAssembly module) on a map of MapLibre.
// Layers come from the example data, local files (open or drop) and the web; tools and scripts run on all cores with
// their progress, and their results come back as layers; a layer exports as GeoTIFF, COG, GeoPackage, GeoJSON or a
// zipped shapefile. Rasters are shown in web mercator (GDAL reprojects them, worker command raster with EPSG:3857),
// vectors in longitude and latitude (EPSG:4326).
import { RAMP_NAMES, CLASSES, guessRamp, guessRelief, percentiles, paint, rampCss, fmt } from './raster.js';

// (MapLibre is loaded by the page from vendor/: without it nothing below can work, so the page says so)
if (typeof maplibregl === 'undefined') {
    document.getElementById('status').textContent = 'The map could not be loaded (vendor/maplibre-gl.js is missing)';
    throw new Error('vendor/maplibre-gl.js is missing');
}

// --- the worker ----------------------------------------------------------------------------------------------------
const worker = new Worker('worker.js');
const pending = new Map();
let nextId = 1;
let ready = false;

function request(cmd, data = {}, transfer = []) {
    const id = nextId++;
    return new Promise((resolve, reject) => {
        pending.set(id, { resolve, reject });
        worker.postMessage(Object.assign({ id, cmd }, data), transfer);
    });
}
worker.onmessage = (e) => {
    const m = e.data;
    if (m.type === 'status') return setStatus(m.text + ' …');
    if (m.type === 'log') return log(m.text);
    if (m.type === 'event') return onEvent(m);
    if (m.type === 'fatal') { setStatus('Could not start: ' + m.text); return log(m.text, 'err'); }
    if (m.type === 'ready') return onReady(m);
    const p = pending.get(m.id);
    if (!p) return;
    pending.delete(m.id);
    m.ok ? p.resolve(m.result) : p.reject(new Error(m.error));
};

// --- small things --------------------------------------------------------------------------------------------------
const $ = (id) => document.getElementById(id);
function el(tag, props = {}, ...kids) {
    const e = document.createElement(tag);
    for (const [k, v] of Object.entries(props)) {
        if (k === 'style' && typeof v === 'string') e.style.cssText = v; else e[k] = v;
    }
    for (const k of kids) if (k !== null && k !== undefined) e.append(k);
    return e;
}
function setStatus(t) { $('status').textContent = t; }
function log(text, cls) {
    if (!text) return;
    const c = $('log');
    c.append(el('span', { className: cls || '', textContent: text.endsWith('\n') ? text : text + '\n' }));
    c.scrollTop = c.scrollHeight;
    if (cls === 'err') c.hidden = false;
}
const SHAPE_PARTS = /\.(shp|shx|dbf|prj|cpg|qix|sbn|sbx)$/i;
const quote = (s) => '"' + String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '"';
const sizeText = (n) => n > 1e6 ? (n / 1e6).toFixed(1) + ' MB' : n > 1e3 ? (n / 1e3).toFixed(0) + ' kB' : n + ' B';
const toLonLat = (x, y) => [x / 6378137 * 180 / Math.PI, (2 * Math.atan(Math.exp(y / 6378137)) - Math.PI / 2) * 180 / Math.PI];
const toMercator = (lon, lat) => [lon * Math.PI / 180 * 6378137, Math.log(Math.tan(Math.PI / 4 + lat * Math.PI / 360)) * 6378137];

// --- progress ------------------------------------------------------------------------------------------------------
let busyCount = 0;
function busy(text) {
    busyCount++;
    $('progress').hidden = false;
    $('progress-text').textContent = text;
    $('progress-fill').classList.add('busy');
    $('progress-fill').style.width = '';
}
function idle() { busyCount = Math.max(0, busyCount - 1); if (!busyCount) $('progress').hidden = true; }
function onEvent(m) {
    if (m.kind === 'print') { log(m.text); return; }
    if (m.kind !== 'progress' || !busyCount) return;
    const f = $('progress-fill');
    if (m.value >= 0) { f.classList.remove('busy'); f.style.width = (100 * m.value).toFixed(1) + '%'; }
    else { f.classList.add('busy'); f.style.width = ''; }
    $('progress-text').textContent = (m.text || 'Working') + (m.value >= 0 ? `  ${Math.round(100 * m.value)}%` : '');
}
$('cancel').onclick = () => { worker.postMessage({ cmd: 'cancel' }); $('progress-text').textContent = 'Stopping …'; };

// --- the map -------------------------------------------------------------------------------------------------------
const BASEMAPS = {
    light: { tiles: ['a', 'b', 'c', 'd'].map((s) => `https://${s}.basemaps.cartocdn.com/light_all/{z}/{x}/{y}@2x.png`), attribution: '© OpenStreetMap contributors © CARTO' },
    streets: { tiles: ['https://tile.openstreetmap.org/{z}/{x}/{y}.png'], attribution: '© OpenStreetMap contributors' },
    satellite: { tiles: ['https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}'], attribution: 'Imagery © Esri, Maxar, Earthstar Geographics' },
};
const map = new maplibregl.Map({
    container: 'map',
    style: { version: 8, sources: {}, layers: [{ id: 'background', type: 'background', paint: { 'background-color': '#E9EFF4' } }] },
    center: [5, 30], zoom: 1.6, attributionControl: { compact: true },
});
map.addControl(new maplibregl.NavigationControl({ visualizePitch: true }), 'top-right');
map.addControl(new maplibregl.ScaleControl(), 'bottom-right');
const mapReady = new Promise((r) => map.on('load', r));

async function setBasemap(name) {
    await mapReady;
    if (map.getLayer('basemap')) map.removeLayer('basemap');
    if (map.getSource('basemap')) map.removeSource('basemap');
    document.querySelectorAll('.basemaps button').forEach((b) => { b.classList.toggle('on', b.dataset.base === name); b.setAttribute('aria-checked', b.dataset.base === name); });
    const b = BASEMAPS[name];
    if (!b) return;
    map.addSource('basemap', { type: 'raster', tiles: b.tiles, tileSize: 256, attribution: b.attribution, maxzoom: 19 });
    map.addLayer({ id: 'basemap', type: 'raster', source: 'basemap' }, map.getStyle().layers[1] ? map.getStyle().layers[1].id : undefined);
}
document.querySelectorAll('.basemaps button').forEach((b) => b.onclick = () => setBasemap(b.dataset.base));
setBasemap('light');

// --- layers --------------------------------------------------------------------------------------------------------
// layer: {id, name, path, kind ('loading', 'raster', 'vector'), visible, opacity, placed, info, values, ramp, relief,
//         lo, hi, lonlat (bounds), classes, geojson, color}; the first of the list is drawn on top
const layers = [];
let selected = null;
let layerIds = 1;
const VCOLORS = ['#FF6600', '#0E2A4E', '#2A97DE', '#6aa84f', '#c2185b', '#8e6bbf'];
const mapIds = (l) => l.kind === 'raster' ? [`r${l.id}`] : [`f${l.id}`, `l${l.id}`, `p${l.id}`];

async function addLayer(path, name) {
    if (!ready) return;
    name = name || path.split('/').pop();
    const l = { id: layerIds++, name, path, kind: 'loading', visible: true, opacity: 1 };
    layers.unshift(l);
    renderLayers();
    try {
        const info = await request('info', { path });
        l.path = info.path || path;
        l.placed = !!(info.epsg || info.crs);
        if (info.kind === 'raster') {
            const r = await request('raster', { path: l.path, crs: l.placed ? 'EPSG:3857' : '', band: 1, max: 2048 });
            const [lo, hi] = percentiles(r.values);
            Object.assign(l, { kind: 'raster', info: r, values: r.values, lo, hi, ramp: guessRamp(name, r, r.values), relief: guessRelief(name) });
            await drawRaster(l);
        } else if (info.kind === 'vector') {
            const g = await request('vector', { path: l.path, crs: l.placed ? 'EPSG:4326' : '' });
            const used = new Set(layers.filter((x) => x.kind === 'vector').map((x) => x.color));
            Object.assign(l, { kind: 'vector', info, geojson: g, color: VCOLORS.find((c) => !used.has(c)) || VCOLORS[l.id % VCOLORS.length] });
            await drawVector(l);
        } else {
            throw new Error('not a raster or vector file that GDAL reads');
        }
        // (a layer of the same file again replaces the old one; a new raster goes below the vectors, which it would hide)
        layers.splice(layers.indexOf(l), 1);
        const old = layers.findIndex((x) => x.path === l.path);
        if (old >= 0) { removeFromMap(layers[old]); layers[old] = l; }
        else if (l.kind === 'raster') { const k = layers.findIndex((x) => x.kind === 'raster'); layers.splice(k < 0 ? layers.length : k, 0, l); }
        else layers.unshift(l);
        selected = l;
        restack();
        renderLayers();
        if (!l.placed) setStatus(`${name} has no coordinate system: it can not be placed on the map (it is still there for tools)`);
        else { setStatus('Added ' + name); if (layers.filter((x) => x.placed).length === 1) zoomTo(l); }
        return l;
    } catch (e) {
        layers.splice(layers.indexOf(l), 1);
        renderLayers();
        log(name + ': ' + (e.message || e), 'err');
        setStatus(name + ' could not be opened: ' + (e.message || e));
    }
}

async function drawRaster(l) {
    await mapReady;
    const { canvas, classes } = paint(l);
    l.classes = classes;
    if (!l.placed) return;
    const b = l.info.bounds;
    const [w, s] = toLonLat(b[0], b[1]), [e, n] = toLonLat(b[2], b[3]);
    l.lonlat = [w, s, e, n];
    const coordinates = [[w, n], [e, n], [e, s], [w, s]];
    const url = canvas.toDataURL();
    const src = map.getSource(`r${l.id}`);
    if (src) { src.updateImage({ url, coordinates }); return; }
    map.addSource(`r${l.id}`, { type: 'image', url, coordinates });
    map.addLayer({ id: `r${l.id}`, type: 'raster', source: `r${l.id}`, paint: { 'raster-opacity': l.opacity, 'raster-resampling': 'nearest', 'raster-fade-duration': 0 } });
}

async function drawVector(l) {
    await mapReady;
    if (!l.placed) return;
    let b = null;
    const add = (c) => { b = b ? [Math.min(b[0], c[0]), Math.min(b[1], c[1]), Math.max(b[2], c[0]), Math.max(b[3], c[1])] : [c[0], c[1], c[0], c[1]]; };
    const walk = (c) => typeof c[0] === 'number' ? add(c) : c.forEach(walk);
    for (const f of l.geojson.features) if (f.geometry) (f.geometry.type === 'GeometryCollection' ? f.geometry.geometries : [f.geometry]).forEach((g) => walk(g.coordinates));
    l.lonlat = b;
    const id = l.id;
    map.addSource(`v${id}`, { type: 'geojson', data: l.geojson });
    map.addLayer({ id: `f${id}`, type: 'fill', source: `v${id}`, filter: ['==', ['geometry-type'], 'Polygon'], paint: { 'fill-color': l.color, 'fill-opacity': 0.25 * l.opacity } });
    map.addLayer({ id: `l${id}`, type: 'line', source: `v${id}`, filter: ['!=', ['geometry-type'], 'Point'], paint: { 'line-color': l.color, 'line-width': 1.8, 'line-opacity': l.opacity } });
    map.addLayer({ id: `p${id}`, type: 'circle', source: `v${id}`, filter: ['==', ['geometry-type'], 'Point'], paint: { 'circle-color': l.color, 'circle-radius': 5, 'circle-stroke-color': '#fff', 'circle-stroke-width': 1.5, 'circle-opacity': l.opacity } });
}

function styleVector(l) {
    map.setPaintProperty(`f${l.id}`, 'fill-color', l.color); map.setPaintProperty(`f${l.id}`, 'fill-opacity', 0.25 * l.opacity);
    map.setPaintProperty(`l${l.id}`, 'line-color', l.color); map.setPaintProperty(`l${l.id}`, 'line-opacity', l.opacity);
    map.setPaintProperty(`p${l.id}`, 'circle-color', l.color); map.setPaintProperty(`p${l.id}`, 'circle-opacity', l.opacity);
}
function removeFromMap(l) {
    for (const id of mapIds(l)) if (map.getLayer(id)) map.removeLayer(id);
    for (const id of [`r${l.id}`, `v${l.id}`]) if (map.getSource(id)) map.removeSource(id);
}
// the order of the map is that of the list (the first on top)
function restack() {
    for (let k = layers.length - 1; k >= 0; k--) for (const id of mapIds(layers[k])) if (map.getLayer(id)) map.moveLayer(id);
    for (const l of layers) for (const id of mapIds(l)) if (map.getLayer(id)) map.setLayoutProperty(id, 'visibility', l.visible ? 'visible' : 'none');
}
function zoomTo(l) {
    const list = l ? [l] : layers.filter((x) => x.lonlat);
    let b = null;
    for (const x of list) if (x.lonlat) b = b ? [Math.min(b[0], x.lonlat[0]), Math.min(b[1], x.lonlat[1]), Math.max(b[2], x.lonlat[2]), Math.max(b[3], x.lonlat[3])] : x.lonlat.slice();
    if (b) map.fitBounds([[b[0], b[1]], [b[2], b[3]]], { padding: { left: 340, right: 380, top: 80, bottom: 80 }, maxZoom: 18, duration: 600 });
}
function removeLayer(l) {
    removeFromMap(l);
    layers.splice(layers.indexOf(l), 1);
    if (selected === l) selected = layers.find((x) => x.kind !== 'loading') || null;
    renderLayers();
}

function renderLayers() {
    const ul = $('layers');
    ul.textContent = '';
    for (const l of layers) {
        const vis = el('input', { type: 'checkbox', checked: l.visible, title: 'Show', ariaLabel: 'Show ' + l.name });
        vis.onclick = (e) => { e.stopPropagation(); l.visible = vis.checked; restack(); legend(); };
        const swatch = l.kind === 'raster' ? el('span', { className: 'swatch', style: `background:${rampCss(l.ramp)}` })
            : l.kind === 'vector' ? el('span', { className: 'swatch', style: `background:${l.color}` }) : null;
        const li = el('li', { className: (l === selected ? 'on ' : '') + (l.kind === 'loading' ? 'loading' : '') },
            vis, el('span', { className: 'name', textContent: l.kind === 'loading' ? l.name + ' …' : l.name, title: l.path }), swatch);
        li.onclick = () => { if (l.kind !== 'loading') { selected = l; renderLayers(); } };
        li.ondblclick = () => zoomTo(l);
        ul.append(li);
    }
    renderDetail();
    legend();
}

function renderDetail() {
    const d = $('detail');
    d.textContent = '';
    const l = selected;
    if (!l || l.kind === 'loading' || !layers.includes(l)) return;
    d.append(el('h3', { textContent: l.name }));
    const crs = (l.info.epsg ? `EPSG:${l.info.epsg}` : l.info.crs ? 'own coordinate system' : 'no coordinate system');
    if (l.kind === 'raster') {
        const i = l.info;
        d.append(el('div', { className: 'meta', textContent: `${i.full_width} × ${i.full_height} cells, ${i.bands} band${i.bands > 1 ? 's' : ''}, ${i.data_type}; ` +
            `values ${fmt(i.min)} to ${fmt(i.max)}, mean ${fmt(i.mean)}; ${crs}.` }));
        const ramp = el('select');
        for (const n of RAMP_NAMES) ramp.append(el('option', { value: n, textContent: n }));
        ramp.value = l.ramp;
        ramp.onchange = () => { l.ramp = ramp.value; drawRaster(l); renderLayers(); };
        const relief = el('input', { type: 'checkbox', checked: l.relief });
        relief.onchange = () => { l.relief = relief.checked; drawRaster(l); };
        d.append(el('label', {}, 'Colours', ramp), el('label', {}, 'Relief', el('span', {}, relief)));
    } else {
        const ly = l.info.layers || [];
        d.append(el('div', { className: 'meta', textContent: ly.map((x) => `${x.name}: ${x.features} ${x.geometry.toLowerCase()} features`).join('; ') + `; ${crs}.` }));
        const col = el('input', { type: 'color', value: l.color });
        col.oninput = () => { l.color = col.value; styleVector(l); renderLayers(); };
        d.append(el('label', {}, 'Colour', col));
    }
    const op = el('input', { type: 'range', min: 0, max: 1, step: 0.05, value: l.opacity });
    op.oninput = () => {
        l.opacity = +op.value;
        if (l.kind === 'raster' && map.getLayer(`r${l.id}`)) map.setPaintProperty(`r${l.id}`, 'raster-opacity', l.opacity);
        if (l.kind === 'vector' && map.getLayer(`l${l.id}`)) styleVector(l);
    };
    d.append(el('label', {}, 'Opacity', op));
    const btn = (text, f, cls) => { const b = el('button', { textContent: text, className: cls || '' }); b.onclick = f; return b; };
    d.append(el('div', { className: 'actions' },
        btn('Export', () => openExport(l), 'primary'),
        btn('Zoom to', () => zoomTo(l)),
        btn('Move up', () => { const k = layers.indexOf(l); if (k > 0) { layers.splice(k, 1); layers.splice(k - 1, 0, l); restack(); renderLayers(); } }),
        btn('Remove', () => removeLayer(l))));
}

function legend() {
    const lg = $('legend');
    const l = selected && selected.kind === 'raster' && layers.includes(selected) && selected.visible ? selected : layers.find((x) => x.kind === 'raster' && x.visible);
    if (!l) { lg.hidden = true; return; }
    lg.textContent = '';
    lg.hidden = false;
    lg.append(el('div', { className: 'title', textContent: l.name }));
    if (l.classes) {
        for (const [i, v] of l.classes.slice(0, 16).entries()) lg.append(el('div', { className: 'cls' }, el('i', { style: `background:${CLASSES[i % CLASSES.length]}` }), String(v)));
        return;
    }
    lg.append(el('div', { className: 'ramp', style: `background:${rampCss(l.ramp)}` }));
    lg.append(el('div', { className: 'ends' }, el('span', { textContent: fmt(l.lo) }), el('span', { textContent: fmt(l.hi) })));
}

// the values under a click: of every visible raster, and the attributes of the feature on top
map.on('click', (e) => {
    const out = [];
    const [x, y] = toMercator(e.lngLat.lng, e.lngLat.lat);
    for (const l of layers) {
        if (l.kind !== 'raster' || !l.visible || !l.placed) continue;
        const b = l.info.bounds, w = l.info.width, h = l.info.height;
        const c = Math.floor((x - b[0]) / (b[2] - b[0]) * w), r = Math.floor((b[3] - y) / (b[3] - b[1]) * h);
        if (c < 0 || r < 0 || c >= w || r >= h) continue;
        const v = l.values[r * w + c];
        out.push(el('div', {}, el('b', { textContent: l.name + ': ' }), Number.isNaN(v) ? 'no value' : String(+v.toPrecision(6))));
    }
    const vecIds = layers.filter((l) => l.kind === 'vector' && l.visible).flatMap(mapIds).filter((id) => map.getLayer(id));
    const f = vecIds.length ? map.queryRenderedFeatures(e.point, { layers: vecIds })[0] : null;
    if (f) {
        const l = layers.find((x) => mapIds(x).includes(f.layer.id));
        out.push(el('div', {}, el('b', { textContent: (l ? l.name : 'feature') + ': ' }),
            Object.entries(f.properties).slice(0, 8).map(([k, v]) => `${k} ${v}`).join(', ') || 'no attributes'));
    }
    const box = $('inspect');
    box.textContent = '';
    box.append(el('div', { style: 'color:var(--soft)', textContent: `${e.lngLat.lat.toFixed(5)}, ${e.lngLat.lng.toFixed(5)}` }), ...out);
    box.hidden = !out.length;
});

// --- adding data: example data, open, drop, the web ----------------------------------------------------------------
function onReady(m) {
    ready = true;
    setStatus(`Ready · ${m.threads} threads`);
    $('run').disabled = false;
    const pick = $('example-pick');
    for (const f of m.files.slice().sort()) if (!/\.(csv|txt|json)$/i.test(f) || /\.geojson$/i.test(f)) pick.append(el('option', { value: f, textContent: f }));
    loadTools();
    (async () => { await addLayer('/work/valley_dem.tif'); await addLayer('/work/river.geojson'); })();
}
$('example-pick').onchange = async (e) => { const f = e.target.value; e.target.value = ''; if (f) await addLayer('/work/' + f); };

async function addFiles(files) {
    files = [...files];
    if (!files.length) return;
    busy(`Reading ${files.length} file${files.length > 1 ? 's' : ''}`);
    const toAdd = [];
    try {
        for (const f of files) {
            const bytes = await f.arrayBuffer();
            const path = '/work/local/' + f.name;
            await request('write', { path, bytes }, [bytes]);
            // (the parts of a shapefile go along with the .shp; a zip is looked into)
            if (!SHAPE_PARTS.test(f.name) || /\.shp$/i.test(f.name)) toAdd.push(path);
        }
    } finally { idle(); }
    for (const p of toAdd) await addLayer(p);
}
$('open').onchange = async (e) => { await addFiles(e.target.files); e.target.value = ''; };
let dragDepth = 0;
window.addEventListener('dragenter', (e) => { if (e.dataTransfer.types.includes('Files')) { dragDepth++; $('drop').hidden = false; e.preventDefault(); } });
window.addEventListener('dragover', (e) => { if (e.dataTransfer.types.includes('Files')) e.preventDefault(); });
window.addEventListener('dragleave', () => { dragDepth = Math.max(0, dragDepth - 1); if (!dragDepth) $('drop').hidden = true; });
window.addEventListener('drop', (e) => { e.preventDefault(); dragDepth = 0; $('drop').hidden = true; addFiles(e.dataTransfer.files); });

// addresses of cloud storage as their https addresses
function webAddress(u) {
    u = u.trim();
    let m;
    if ((m = u.match(/^s3:\/\/([^/]+)\/(.+)$/))) return `https://${m[1]}.s3.amazonaws.com/${m[2]}`;
    if ((m = u.match(/^gs:\/\/([^/]+)\/(.+)$/))) return `https://storage.googleapis.com/${m[1]}/${m[2]}`;
    if ((m = u.match(/^az:\/\/([^/]+)\/([^/]+)\/(.+)$/))) return `https://${m[1]}.blob.core.windows.net/${m[2]}/${m[3]}`;
    return u;
}
$('url-form').onsubmit = async (e) => {
    e.preventDefault();
    const url = webAddress($('url').value);
    if (!url) return;
    const name = decodeURIComponent(new URL(url).pathname.split('/').pop() || 'download');
    busy('Downloading ' + name);
    try {
        await request('fetch', { url, path: '/work/web/' + name });
        $('url').value = '';
    } catch (err) {
        log(err.message || String(err), 'err');
        setStatus(err.message || String(err));
        return idle();
    }
    idle();
    await addLayer('/work/web/' + name, name);
};

// --- export --------------------------------------------------------------------------------------------------------
const FORMATS = {
    raster: [['GTiff', 'GeoTIFF', '.tif'], ['COG', 'Cloud optimized GeoTIFF', '.tif']],
    vector: [['GPKG', 'GeoPackage', '.gpkg'], ['GeoJSON', 'GeoJSON (WGS 84)', '.geojson'], ['ESRI Shapefile', 'Shapefile in a zip', '.shp.zip']],
};
let exporting = null;
function openExport(l) {
    exporting = l;
    const sel = $('export-format');
    sel.textContent = '';
    for (const [v, label] of FORMATS[l.kind]) sel.append(el('option', { value: v, textContent: label }));
    const base = l.name.replace(/\.(shp\.zip|[a-z0-9]+)$/i, '');
    const setName = () => { const f = FORMATS[l.kind].find((x) => x[0] === sel.value); $('export-name').value = base + (sel.value === 'COG' ? '_cog' : '') + f[2]; };
    sel.onchange = setName;
    setName();
    $('export-title').textContent = 'Export ' + l.name;
    $('export').showModal();
}
$('export').addEventListener('close', async () => {
    if ($('export').returnValue !== 'go' || !exporting) return;
    const l = exporting, format = $('export-format').value, name = $('export-name').value.replace(/[\\/]/g, '_');
    const out = '/work/export/' + name;
    busy('Writing ' + name);
    try {
        const r = await request('export', { path: l.path, format, out });
        const bytes = await request('read', { path: out });
        const a = el('a', { href: URL.createObjectURL(new Blob([bytes])), download: name });
        document.body.append(a); a.click(); a.remove();
        setTimeout(() => URL.revokeObjectURL(a.href), 2000);
        await request('remove', { path: out }).catch(() => {});
        setStatus(`Exported ${name} (${sizeText(r.size)})`);
    } catch (e) {
        log('Export: ' + (e.message || e), 'err');
        setStatus('Export failed: ' + (e.message || e));
    } finally { idle(); }
});

// --- tabs ----------------------------------------------------------------------------------------------------------
function showTab(name) {
    document.querySelectorAll('.tabs button').forEach((x) => { x.classList.toggle('on', x.dataset.tab === name); x.setAttribute('aria-selected', x.dataset.tab === name); });
    document.querySelectorAll('.pane').forEach((p) => p.classList.toggle('on', p.id === 'pane-' + name));
}
document.querySelectorAll('.tabs button').forEach((b) => b.onclick = () => showTab(b.dataset.tab));

// --- running: scripts, and the tools as scripts --------------------------------------------------------------------
const history = [];
function prepare(code) {
    // (a script without main() is put in one; the maps and shapes it makes are saved to results/, to become layers)
    if (/\bvoid\s+main\s*\(/.test(code)) return code;
    const saves = [];
    const seen = new Set();
    for (const m of code.matchAll(/^[ \t]*(Map|Shapes)\s*@?\s+([A-Za-z_]\w*)\s*(=\s*(\w*)|;)/gm)) {
        if (seen.has(m[2]) || m[4] === 'LoadMap' || m[4] === 'LoadVector') continue;
        seen.add(m[2]);
        saves.push(m[1] === 'Map' ? `SaveMap(${m[2]}, "results/${m[2]}.tif");` : `SaveVector(${m[2]}, "results/${m[2]}.geojson");`);
    }
    return 'void main()\n{\n' + code + '\n' + saves.join('\n') + '\n}\n';
}

let running = false;
async function runScript(code, label = 'Script') {
    if (!ready || running) return;
    running = true;
    $('run').disabled = true;
    busy(label);
    log('> ' + label);
    const before = new Map((await request('files', { folder: '/work/results' }).catch(() => [])).map((f) => [f.path, f.size]));
    const entry = { label, code, when: new Date(), outputs: [] };
    try {
        const r = await request('run', { code: prepare(code), wd: '/work' });
        if (r.log) log(r.log.trim());
        if (r.errors) log(r.errors.trim(), 'err');
        entry.ok = r.ok; entry.seconds = r.seconds;
        setStatus(`${label}: ${r.ok ? 'done' : 'failed'} in ${r.seconds.toFixed(2)} s`);
        const after = await request('files', { folder: '/work/results' });
        const changed = after.filter((f) => !before.has(f.path) || before.get(f.path) !== f.size || layers.some((l) => l.path === f.path));
        idle();
        for (const f of changed.slice(0, 12)) { const l = await addLayer(f.path); if (l) entry.outputs.push(l.name); }
    } catch (e) {
        idle();
        entry.ok = false;
        log(String(e.message || e), 'err');
        setStatus(label + ' failed');
    } finally {
        running = false;
        $('run').disabled = false;
        history.unshift(entry);
        renderHistory();
    }
}
function renderHistory() {
    const ol = $('history');
    ol.textContent = '';
    $('history-empty').hidden = history.length > 0;
    for (const h of history) {
        const li = el('li', { className: h.ok ? '' : 'failed' },
            el('span', { className: 'when', textContent: `${h.when.toLocaleTimeString()} · ${h.seconds !== undefined ? h.seconds.toFixed(2) + ' s' : ''}` }),
            el('div', { className: 'what', textContent: h.label + (h.ok ? '' : ' (failed)') }),
            el('div', { className: 'out', textContent: h.outputs.length ? h.outputs.join(', ') : 'no layers' }));
        li.onclick = () => { $('code').value = h.code; showTab('script'); };
        ol.append(li);
    }
}

const START = `// A script of FastHazard: it runs here, on the cores of your computer.
Map dem = LoadMap("valley_dem.tif");
Map@ slope = Slope(dem);
Map@ shade = TerrainHillshade(dem);
Print("elevation from " + Minimum(dem) + " to " + Maximum(dem) + " m");
`;
$('code').value = START;
$('code').addEventListener('keydown', (e) => {
    if (e.key === 'Tab') { e.preventDefault(); const t = e.target, s = t.selectionStart; t.setRangeText('    ', s, t.selectionEnd, 'end'); }
    else if (e.key === 'Enter' && (e.ctrlKey || e.metaKey)) { e.preventDefault(); runScript($('code').value); }
});
$('run').onclick = () => runScript($('code').value);
fetch('examples.json').then((r) => r.json()).then((list) => {
    const sel = $('examples');
    const groups = {};
    for (const ex of list) (groups[ex.kind || 'other'] ||= []).push(ex);
    for (const [kind, items] of Object.entries(groups)) {
        const g = el('optgroup', { label: kind === 'tool' ? 'Tools' : kind === 'function' ? 'Functions' : kind });
        for (const ex of items) g.append(el('option', { value: ex.code, textContent: ex.title }));
        sel.append(g);
    }
    sel.onchange = () => { if (sel.value) { $('code').value = sel.value; runScript(sel.value, sel.selectedOptions[0].textContent); } };
}).catch(() => {});

// --- the tools -----------------------------------------------------------------------------------------------------
let tools = [];
let category = '';
async function loadTools() {
    tools = (await request('tools')).filter((t) => t.script).sort((a, b) => (a.category + a.name).localeCompare(b.category + b.name));
    const cats = [...new Set(tools.map((t) => t.category.split('/')[0]))].sort();
    const box = $('tool-cats');
    for (const c of [''].concat(cats)) {
        const b = el('button', { textContent: c || 'All', className: c === category ? 'on' : '' });
        b.onclick = () => { category = c; box.querySelectorAll('button').forEach((x) => x.classList.toggle('on', x === b)); listTools(); };
        box.append(b);
    }
    listTools();
}
$('tool-search').oninput = () => listTools();
function listTools() {
    $('tool-form').hidden = true;
    $('tool-list').hidden = false;
    const q = $('tool-search').value.toLowerCase();
    const list = $('tool-list');
    list.textContent = '';
    let cat = null;
    for (const t of tools) {
        if (category && t.category.split('/')[0] !== category) continue;
        if (q && !(t.name + ' ' + t.id + ' ' + t.category + ' ' + t.description).toLowerCase().includes(q)) continue;
        if (t.category !== cat) { cat = t.category; list.append(el('div', { className: 'cat', textContent: cat })); }
        const item = el('button', { className: 'item', title: t.description }, t.name, el('small', { textContent: t.description }));
        item.onclick = () => toolForm(t);
        list.append(item);
    }
}

async function toolForm(t) {
    const form = $('tool-form');
    form.textContent = '';
    $('tool-list').hidden = true;
    form.hidden = false;
    const back = el('button', { className: 'link back', textContent: '← All tools' });
    back.onclick = () => listTools();
    form.append(back, el('h3', { textContent: t.name }), el('p', { textContent: t.description }));
    const catalog = await request('catalog');
    const inputs = {};
    for (const p of t.params) {
        let input;
        if (p.type === 'data') {
            // (a dataset: a layer, or one of the data catalog of the module)
            input = el('select');
            input.append(el('option', { value: '', textContent: p.optional ? '(none)' : '(choose a layer)' }));
            const want = p.data_type === 'Map' ? 'raster' : p.data_type === 'Shapes' ? 'vector' : null;
            for (const l of layers.filter((l) => l.kind !== 'loading' && (!want || l.kind === want))) input.append(el('option', { value: 'file:' + l.path, textContent: l.name }));
            for (const c of catalog.filter((c) => !p.data_type || c.type === p.data_type)) input.append(el('option', { value: 'catalog:' + c.name, textContent: c.name + ' (catalog)' }));
            const guess = [...input.options].find((o) => o.value && o.textContent.toLowerCase().includes(p.name === 'dem' ? 'dem' : p.name.toLowerCase()));
            if (guess) input.value = guess.value;
            else if (!p.optional && selected && (!want || selected.kind === want)) input.value = 'file:' + selected.path;
        } else if (p.type === 'choice') {
            input = el('select');
            for (const c of p.choices) input.append(el('option', { value: c, textContent: c }));
            input.value = p.default;
        } else if (p.type === 'bool') {
            input = el('input', { type: 'checkbox', checked: p.default === 'true' || p.default === '1' });
        } else {
            input = el('input', { type: (p.type === 'number' || p.type === 'integer') ? 'number' : 'text', value: p.default || '' });
            if (p.type === 'number') input.step = 'any';
        }
        inputs[p.name] = { p, input };
        form.append(el('label', { title: p.description }, el('span', { textContent: p.label + (p.unit ? ` (${p.unit})` : '') + (p.optional ? '' : ' *') }), input));
    }
    const go = el('button', { className: 'primary go', textContent: 'Run ' + t.name });
    form.append(go);
    go.onclick = () => {
        const missing = Object.values(inputs).filter(({ p, input }) => !p.optional && p.type === 'data' && !input.value).map(({ p }) => p.label);
        if (missing.length) { setStatus('Choose ' + missing.join(', ') + ' first: a layer, or a dataset of the catalog.'); return; }
        // (the script the form makes: loads the layers, runs the tool by name, saves its results)
        const lines = [], args = [];
        for (const [name, { p, input }] of Object.entries(inputs)) {
            if (p.type === 'data') {
                if (!input.value) continue;
                const k = input.value.indexOf(':'), kind = input.value.slice(0, k), v = input.value.slice(k + 1);
                if (kind === 'file') {
                    lines.push(`DataAdd(${quote(name)}, ${p.data_type === 'Shapes' ? 'LoadVector' : 'LoadMap'}(${quote(v)}));`);
                    args.push(`${name}=${name}`);
                } else args.push(`${name}=${v}`);
            } else if (p.type === 'bool') args.push(`${name}=${input.checked ? 'true' : 'false'}`);
            else if (input.value !== '') args.push(`${name}=${input.value}`);
        }
        lines.push(`array<string>@ r = RunTool(${quote(t.id)}, ${quote(args.join('; '))});`);
        lines.push('for(uint i = 0; i < r.length(); i++)\n{\n    Print("result: " + r[i]);\n    DataSave(r[i], "results/' + t.id + '_" + r[i] + (DataInfo(r[i]).findFirst("Shapes") >= 0 ? ".geojson" : ".tif"));\n}');
        runScript('void main()\n{\n    ' + lines.join('\n').replace(/\n/g, '\n    ') + '\n}\n', t.name);
    };
}

// (the page is ready for threads only when cross-origin isolated: the service worker reloads it once to be)
if (!self.crossOriginIsolated) setStatus('Preparing the page for threads (it reloads once) …');
renderLayers();
