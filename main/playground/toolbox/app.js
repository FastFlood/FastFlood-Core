// FastHazard Toolbox: the algorithms of FastHazard (worker.js runs the WebAssembly module) on a map of MapLibre.
// Layers come from the example data, local files (open or drop) and the web; tools and scripts run on all cores with
// their progress, and their results come back as layers; a layer exports as GeoTIFF, COG, GeoPackage, GeoJSON or a
// zipped shapefile. Rasters are shown in web mercator (GDAL reprojects them, worker command raster with EPSG:3857),
// vectors in longitude and latitude (EPSG:4326).
import { RAMPS, RAMP_NAMES, CLASSES, guessRamp, guessRelief, percentiles, histogram, paint, rampCss, fmt } from './raster.js';
import { rasterStats, classCounts, vectorFields, geometryStats, measure, lengthText, areaText } from './stats.js';

// (MapLibre is loaded by the page from vendor/: without it nothing below can work, so the page says so)
if (typeof maplibregl === 'undefined') {
    document.getElementById('status').textContent = 'The map could not be loaded (vendor/maplibre-gl.js is missing)';
    throw new Error('vendor/maplibre-gl.js is missing');
}

// --- the worker ----------------------------------------------------------------------------------------------------
// The module needs threads, and threads need a cross-origin isolated page: on the first visit coi-serviceworker.js
// installs itself and reloads the page once, so the worker starts only on an isolated page (start(), at the end).
let worker = null;
const pending = new Map();
let nextId = 1;
let ready = false;

function request(cmd, data = {}, transfer = []) {
    if (!worker) return Promise.reject(new Error('the module has not started'));
    const id = nextId++;
    return new Promise((resolve, reject) => {
        pending.set(id, { resolve, reject });
        worker.postMessage(Object.assign({ id, cmd }, data), transfer);
    });
}
function onWorkerMessage(e) {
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
}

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
// (the status fades after a while on phones, where it lies over the map; a message ending in … stays while it is true)
let statusTimer = 0;
function setStatus(t) {
    const s = $('status');
    s.textContent = t;
    s.classList.remove('faded');
    clearTimeout(statusTimer);
    if (t && !t.endsWith('…')) statusTimer = setTimeout(() => s.classList.add('faded'), 5000);
}
function log(text, cls) {
    if (!text) return;
    const c = $('log');
    c.append(el('span', { className: cls || '', textContent: text.endsWith('\n') ? text : text + '\n' }));
    c.scrollTop = c.scrollHeight;
    if (cls === 'err') $('log-box').hidden = false;
}
$('log-close').onclick = () => { $('log-box').hidden = true; };
// a close button for a box over the map
function closeButton(label, f) {
    const b = el('button', { className: 'x', textContent: '×', ariaLabel: label, title: label });
    b.onclick = (e) => { e.stopPropagation(); f(); };
    return b;
}
function closeInspect() { $('inspect').hidden = true; document.body.classList.remove('inspecting'); }
const SHAPE_PARTS = /\.(shp|shx|dbf|prj|cpg|qix|sbn|sbx)$/i;
const quote = (s) => '"' + String(s).replace(/\\/g, '\\\\').replace(/"/g, '\\"') + '"';
const sizeText = (n) => n > 1e6 ? (n / 1e6).toFixed(1) + ' MB' : n > 1e3 ? (n / 1e3).toFixed(0) + ' kB' : n + ' B';
const toLonLat = (x, y) => [x / 6378137 * 180 / Math.PI, (2 * Math.atan(Math.exp(y / 6378137)) - Math.PI / 2) * 180 / Math.PI];
const toMercator = (lon, lat) => [lon * Math.PI / 180 * 6378137, Math.log(Math.tan(Math.PI / 4 + lat * Math.PI / 360)) * 6378137];

// --- progress ------------------------------------------------------------------------------------------------------
let busyCount = 0;
function busy(text) {
    busyCount++;
    // (while working: the boxes over the map step aside, the progress is what counts)
    document.body.classList.add('working');
    closeInspect();
    $('progress').hidden = false;
    $('progress-text').textContent = text;
    $('progress-fill').classList.add('busy');
    $('progress-fill').style.width = '';
}
function idle() {
    busyCount = Math.max(0, busyCount - 1);
    if (!busyCount) { $('progress').hidden = true; document.body.classList.remove('working'); }
}
function onEvent(m) {
    if (m.kind === 'print') { log(m.text); return; }
    if (m.kind !== 'progress' || !busyCount) return;
    const f = $('progress-fill');
    if (m.value >= 0) { f.classList.remove('busy'); f.style.width = (100 * m.value).toFixed(1) + '%'; }
    else { f.classList.add('busy'); f.style.width = ''; }
    $('progress-text').textContent = (m.text || 'Working') + (m.value >= 0 ? `  ${Math.round(100 * m.value)}%` : '');
}
$('cancel').onclick = () => { if (worker) worker.postMessage({ cmd: 'cancel' }); $('progress-text').textContent = 'Stopping …'; };

// --- the map -------------------------------------------------------------------------------------------------------
// base maps that need no key and allow other pages to load them (CORS, which the isolated page requires): choose one
// in the bar; the choice is remembered in this browser
const BASEMAPS = {
    osm: { label: 'OpenStreetMap', tiles: ['https://tile.openstreetmap.org/{z}/{x}/{y}.png'], max: 19,
        attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors' },
    topo: { label: 'Topographic (OpenTopoMap)', tiles: ['a', 'b', 'c'].map((s) => `https://${s}.tile.opentopomap.org/{z}/{x}/{y}.png`), max: 17,
        attribution: '© <a href="https://www.openstreetmap.org/copyright">OpenStreetMap</a> contributors, SRTM; style © <a href="https://opentopomap.org">OpenTopoMap</a> (CC-BY-SA)' },
    esri_imagery: { label: 'Satellite (Esri)', tiles: ['https://server.arcgisonline.com/ArcGIS/rest/services/World_Imagery/MapServer/tile/{z}/{y}/{x}'], max: 19,
        attribution: 'Imagery © Esri, Maxar, Earthstar Geographics, and the GIS User Community' },
    esri_topo: { label: 'Topographic (Esri)', tiles: ['https://server.arcgisonline.com/ArcGIS/rest/services/World_Topo_Map/MapServer/tile/{z}/{y}/{x}'], max: 19,
        attribution: '© Esri and its partners' },
    sentinel: { label: 'Sentinel-2 mosaic (EOX)', tiles: ['https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless-2020_3857/default/g/{z}/{y}/{x}.jpg'], max: 15,
        attribution: '<a href="https://s2maps.eu">Sentinel-2 cloudless</a> by EOX IT Services GmbH (contains modified Copernicus Sentinel data 2020)' },
    none: { label: 'No base map' },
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
    if (!BASEMAPS[name]) name = 'osm';
    $('basemap').value = name;
    try { localStorage.setItem('fh-basemap', name); } catch (e) { }
    await mapReady;
    if (map.getLayer('basemap')) map.removeLayer('basemap');
    if (map.getSource('basemap')) map.removeSource('basemap');
    const b = BASEMAPS[name];
    if (!b.tiles) return;
    map.addSource('basemap', { type: 'raster', tiles: b.tiles, tileSize: 256, attribution: b.attribution, maxzoom: b.max });
    const above = map.getStyle().layers.find((l) => l.id !== 'background');
    map.addLayer({ id: 'basemap', type: 'raster', source: 'basemap' }, above ? above.id : undefined);
}
// (a base map that does not load, offline or refused, is said once; the layers work without it)
let basemapWarned = '';
map.on('error', (e) => {
    if (e.sourceId === 'basemap' && basemapWarned !== $('basemap').value) {
        basemapWarned = $('basemap').value;
        setStatus(`The base map ${BASEMAPS[basemapWarned].label} did not load (offline, or refused): choose another in the bar`);
    }
});
for (const [k, b] of Object.entries(BASEMAPS)) $('basemap').append(el('option', { value: k, textContent: b.label }));
$('basemap').onchange = () => setBasemap($('basemap').value);
setBasemap((() => { try { return localStorage.getItem('fh-basemap'); } catch (e) { return null; } })() || 'osm');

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
        else {
            setStatus('Added ' + name);
            // (the first layer, and a layer that is not in view, are zoomed to: it would not be seen otherwise)
            const v = map.getBounds(), b = l.lonlat;
            const inView = b && b[0] < v.getEast() && b[2] > v.getWest() && b[1] < v.getNorth() && b[3] > v.getSouth();
            if (layers.filter((x) => x.placed).length === 1 || !inView) zoomTo(l);
        }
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
    // (every feature its number as id: the map, the table and the selection refer to it)
    l.geojson.features.forEach((f, k) => { f.id = k; });
    l.fields = vectorFields(l.geojson);
    map.addSource(`v${id}`, { type: 'geojson', data: l.geojson });
    map.addLayer({ id: `f${id}`, type: 'fill', source: `v${id}`, filter: ['==', ['geometry-type'], 'Polygon'], paint: { 'fill-color': l.color, 'fill-opacity': 0.25 * l.opacity } });
    map.addLayer({ id: `l${id}`, type: 'line', source: `v${id}`, filter: ['!=', ['geometry-type'], 'Point'], paint: { 'line-color': l.color, 'line-width': 1.8, 'line-opacity': l.opacity } });
    map.addLayer({ id: `p${id}`, type: 'circle', source: `v${id}`, filter: ['==', ['geometry-type'], 'Point'], paint: { 'circle-color': l.color, 'circle-radius': 5, 'circle-stroke-color': '#fff', 'circle-stroke-width': 1.5, 'circle-opacity': l.opacity } });
}

// the colour of the features: one colour, or by a field (numbers along a ramp, text as classes)
function featureColor(l) {
    const f = l.colorBy && l.fields.find((x) => x.name === l.colorBy);
    if (!f) return l.color;
    if (f.kind === 'number') {
        const stops = RAMPS[l.vramp] || RAMPS.viridis;
        const e = ['interpolate', ['linear'], ['to-number', ['get', f.name], f.min]];
        stops.forEach((c, k) => e.push(f.min + (f.max - f.min || 1) * k / (stops.length - 1), c));
        return f.max > f.min ? e : stops[0];
    }
    const e = ['match', ['to-string', ['get', f.name]]];
    f.distinct.slice(0, CLASSES.length).forEach(([v], k) => e.push(String(v), CLASSES[k]));
    e.push('#9AA7B4');
    return f.distinct.length ? e : l.color;
}
function styleVector(l) {
    const c = featureColor(l);
    map.setPaintProperty(`f${l.id}`, 'fill-color', c); map.setPaintProperty(`f${l.id}`, 'fill-opacity', (l.fill ?? 0.25) * l.opacity);
    map.setPaintProperty(`l${l.id}`, 'line-color', c); map.setPaintProperty(`l${l.id}`, 'line-opacity', l.opacity);
    map.setPaintProperty(`l${l.id}`, 'line-width', l.width || 1.8);
    map.setPaintProperty(`p${l.id}`, 'circle-color', c); map.setPaintProperty(`p${l.id}`, 'circle-opacity', l.opacity);
    legend();
}

// --- selection: features of a vector layer (tapped on the map or in its table), shown on top in cyan --------------------
let selection = null;   // {layer, ids: Set}
async function setupSelection() {
    await mapReady;
    map.addSource('selection', { type: 'geojson', data: { type: 'FeatureCollection', features: [] } });
    map.addLayer({ id: 'sel-fill', type: 'fill', source: 'selection', filter: ['==', ['geometry-type'], 'Polygon'], paint: { 'fill-color': '#00E5FF', 'fill-opacity': 0.25 } });
    map.addLayer({ id: 'sel-line', type: 'line', source: 'selection', filter: ['!=', ['geometry-type'], 'Point'], paint: { 'line-color': '#00B8D4', 'line-width': 4 } });
    map.addLayer({ id: 'sel-point', type: 'circle', source: 'selection', filter: ['==', ['geometry-type'], 'Point'], paint: { 'circle-color': '#00E5FF', 'circle-radius': 8, 'circle-stroke-color': '#0E2A4E', 'circle-stroke-width': 2 } });
}
setupSelection();
function select(l, ids, zoom = false) {
    selection = l && ids.length ? { layer: l, ids: new Set(ids) } : null;
    const feats = selection ? l.geojson.features.filter((f) => selection.ids.has(f.id)) : [];
    if (map.getSource('selection')) map.getSource('selection').setData({ type: 'FeatureCollection', features: feats });
    // (the selection stays on top of the layers)
    for (const id of ['sel-fill', 'sel-line', 'sel-point']) if (map.getLayer(id)) map.moveLayer(id);
    if (zoom && feats.length) {
        let b = null;
        const add = (c) => { b = b ? [Math.min(b[0], c[0]), Math.min(b[1], c[1]), Math.max(b[2], c[0]), Math.max(b[3], c[1])] : [c[0], c[1], c[0], c[1]]; };
        const walk = (c) => typeof c[0] === 'number' ? add(c) : c.forEach(walk);
        feats.forEach((f) => f.geometry && walk(f.geometry.coordinates || []));
        if (b) zoomTo({ lonlat: b }, 17);   // (a single feature: in view with its surroundings)
    }
    if (l && selected === l && l.tab === 'table') renderDetail();
}

function removeFromMap(l) {
    if (selection && selection.layer === l) select(null, []);
    for (const id of mapIds(l)) if (map.getLayer(id)) map.removeLayer(id);
    for (const id of [`r${l.id}`, `v${l.id}`]) if (map.getSource(id)) map.removeSource(id);
}
// the order of the map is that of the list (the first on top)
function restack() {
    for (let k = layers.length - 1; k >= 0; k--) for (const id of mapIds(layers[k])) if (map.getLayer(id)) map.moveLayer(id);
    for (const id of ['sel-fill', 'sel-line', 'sel-point']) if (map.getLayer(id)) map.moveLayer(id);
    for (const l of layers) for (const id of mapIds(l)) if (map.getLayer(id)) map.setLayoutProperty(id, 'visibility', l.visible ? 'visible' : 'none');
}
function zoomTo(l, maxZoom = 18) {
    const list = l ? [l] : layers.filter((x) => x.lonlat);
    let b = null;
    for (const x of list) if (x.lonlat) b = b ? [Math.min(b[0], x.lonlat[0]), Math.min(b[1], x.lonlat[1]), Math.max(b[2], x.lonlat[2]), Math.max(b[3], x.lonlat[3])] : x.lonlat.slice();
    const small = window.innerWidth < 900;
    const padding = small ? { left: 20, right: 20, top: 70, bottom: Math.round(window.innerHeight * 0.5) + 10 } : { left: 340, right: 380, top: 80, bottom: 80 };
    if (b) map.fitBounds([[b[0], b[1]], [b[2], b[3]]], { padding, maxZoom, duration: 600 });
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
        const swatch = l.kind === 'raster' ? el('span', { className: 'swatch', style: `background:${rampCss(l.ramp, l.reverse)}` })
            : l.kind === 'vector' ? el('span', { className: 'swatch', style: `background:${l.color}` }) : el('span');
        const grip = el('span', { className: 'grip', textContent: '⠿', tabIndex: 0, title: 'Drag to change the order (or the arrow keys)', ariaLabel: 'Move ' + l.name });
        const li = el('li', { className: (l === selected ? 'on ' : '') + (l.kind === 'loading' ? 'loading' : '') },
            grip, vis, el('span', { className: 'name', textContent: l.kind === 'loading' ? l.name + ' …' : l.name, title: l.path }), swatch);
        li.onclick = () => { if (l.kind !== 'loading') { selected = l; renderLayers(); } };
        li.ondblclick = () => zoomTo(l);
        grip.onclick = (e) => e.stopPropagation();
        grip.onkeydown = (e) => {
            const k = layers.indexOf(l), to = e.key === 'ArrowUp' ? k - 1 : e.key === 'ArrowDown' ? k + 1 : -1;
            if (to < 0 || to >= layers.length) return;
            e.preventDefault();
            moveLayer(l, to);
            ul.children[to].querySelector('.grip').focus();
        };
        grip.onpointerdown = (e) => dragLayer(e, l, li);
        ul.append(li);
    }
    renderDetail();
    legend();
}

function moveLayer(l, to) {
    layers.splice(layers.indexOf(l), 1);
    layers.splice(to, 0, l);
    restack();
    renderLayers();
}

// the order of the layers by dragging their grip, with a mouse or a finger: the row follows the pointer, and where it
// is let go is the new place (the first of the list is drawn on top)
function dragLayer(e, l, li) {
    e.preventDefault();
    e.stopPropagation();
    const ul = $('layers');
    const rows = [...ul.children];
    const start = e.clientY;
    const from = layers.indexOf(l);
    let to = from;
    // (the middles of the rows where they were: the others move aside while one is dragged)
    const mids = rows.map((r) => r.getBoundingClientRect().top + r.offsetHeight / 2);
    li.classList.add('dragging');
    li.setPointerCapture(e.pointerId);
    const move = (ev) => {
        const dy = ev.clientY - start;
        li.style.transform = `translateY(${dy}px)`;
        const mid = mids[from] + dy;
        to = rows.filter((r, k) => r !== li && mids[k] < mid).length;
        rows.forEach((r, k) => {
            if (r === li) return;
            const shift = (k < from && k >= to) ? li.offsetHeight : (k > from && k <= to) ? -li.offsetHeight : 0;
            r.style.transform = shift ? `translateY(${shift}px)` : '';
        });
    };
    const up = () => {
        li.releasePointerCapture(e.pointerId);
        li.removeEventListener('pointermove', move);
        li.removeEventListener('pointerup', up);
        li.removeEventListener('pointercancel', up);
        rows.forEach((r) => { r.style.transform = ''; });
        li.classList.remove('dragging');
        if (to !== from) moveLayer(l, to);
    };
    li.addEventListener('pointermove', move);
    li.addEventListener('pointerup', up);
    li.addEventListener('pointercancel', up);
}

// (a raster is painted again at most once a frame while a control moves)
const repaint = new Set();
function scheduleRaster(l) {
    if (!repaint.size) requestAnimationFrame(() => { for (const x of repaint) drawRaster(x); repaint.clear(); legend(); });
    repaint.add(l);
}

// the details of the selected layer: its style, its statistics and its table, as tabs; opacity and actions below
function renderDetail() {
    const d = $('detail');
    d.textContent = '';
    const l = selected;
    if (!l || l.kind === 'loading' || !layers.includes(l)) return;
    l.tab ||= 'style';
    d.append(el('h3', { textContent: l.name }));
    const tabs = el('div', { className: 'subtabs', role: 'tablist' });
    for (const [k, t] of [['style', 'Style'], ['stats', 'Stats'], ['table', l.kind === 'vector' ? 'Attributes' : 'Classes']]) {
        const b = el('button', { textContent: t, className: l.tab === k ? 'on' : '', role: 'tab', ariaSelected: l.tab === k });
        b.onclick = () => { l.tab = k; renderDetail(); };
        tabs.append(b);
    }
    d.append(tabs);
    if (l.tab === 'stats') d.append(l.kind === 'raster' ? rasterStatsView(l) : vectorStatsView(l));
    else if (l.tab === 'table') d.append(l.kind === 'raster' ? classTable(l) : attributeTable(l));
    else d.append(...(l.kind === 'raster' ? rasterStyle(l) : vectorStyle(l)));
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
        btn('Remove', () => removeLayer(l))));
}

function crsText(l) { return l.info.epsg ? `EPSG:${l.info.epsg}` : l.info.crs ? 'own coordinate system' : 'no coordinate system'; }

function rasterStyle(l) {
    const i = l.info;
    const out = [el('div', { className: 'meta', textContent: `${i.full_width} × ${i.full_height} cells, ${i.bands} band${i.bands > 1 ? 's' : ''}, ${i.data_type}; ${crsText(l)}.` })];
    out.push(rampPicker(l), rangeEditor(l));
    const reverse = el('input', { type: 'checkbox', checked: !!l.reverse });
    reverse.onchange = () => { l.reverse = reverse.checked; scheduleRaster(l); renderLayers(); };
    const stretch = el('select');
    for (const [v, t] of [['linear', 'linear'], ['log', 'logarithmic']]) stretch.append(el('option', { value: v, textContent: t }));
    stretch.value = l.stretch || 'linear';
    stretch.onchange = () => { l.stretch = stretch.value; scheduleRaster(l); };
    const clip = el('input', { type: 'checkbox', checked: !!l.clip });
    clip.onchange = () => { l.clip = clip.checked; scheduleRaster(l); };
    const relief = el('input', { type: 'checkbox', checked: l.relief });
    relief.onchange = () => { l.relief = relief.checked; scheduleRaster(l); };
    out.push(el('div', { className: 'checks' }, el('label', {}, reverse, 'Reversed'), el('label', {}, clip, 'Only the range'), el('label', {}, relief, 'Relief')),
        el('label', {}, 'Scale', stretch));
    return out;
}

function vectorStyle(l) {
    const ly = l.info.layers || [];
    const out = [el('div', { className: 'meta', textContent: ly.map((x) => `${x.name}: ${x.features} ${x.geometry.toLowerCase()} features`).join('; ') + `; ${crsText(l)}.` })];
    const by = el('select');
    by.append(el('option', { value: '', textContent: 'one colour' }));
    for (const f of l.fields) by.append(el('option', { value: f.name, textContent: f.name + (f.kind === 'number' ? ' (number)' : '') }));
    by.value = l.colorBy || '';
    by.onchange = () => { l.colorBy = by.value; styleVector(l); renderDetail(); };
    out.push(el('label', {}, 'Colour by', by));
    const f = l.colorBy && l.fields.find((x) => x.name === l.colorBy);
    if (!f) {
        const col = el('input', { type: 'color', value: l.color });
        col.oninput = () => { l.color = col.value; styleVector(l); renderLayers(); };
        out.push(el('label', {}, 'Colour', col));
    } else if (f.kind === 'number') {
        // (the ramps of the rasters, along the values of the field)
        const box = el('div', { className: 'ramps' });
        for (const n of Object.keys(RAMPS)) {
            const b = el('button', { className: 'ramp-pick' + (n === (l.vramp || 'viridis') ? ' on' : ''), title: n, ariaLabel: n, style: `background:${rampCss(n)}` });
            b.onclick = () => { l.vramp = n; styleVector(l); renderDetail(); };
            box.append(b);
        }
        out.push(box);
    }
    const width = el('input', { type: 'range', min: 0.5, max: 8, step: 0.5, value: l.width || 1.8 });
    width.oninput = () => { l.width = +width.value; styleVector(l); };
    const fill = el('input', { type: 'range', min: 0, max: 1, step: 0.05, value: l.fill ?? 0.25 });
    fill.oninput = () => { l.fill = +fill.value; styleVector(l); };
    out.push(el('label', {}, 'Line', width), el('label', {}, 'Fill', fill));
    return out;
}

// a table of name and value rows
function kv(rows) {
    const t = el('table', { className: 'kv' });
    for (const [k, v] of rows) if (v !== undefined) t.append(el('tr', {}, el('th', { textContent: k }), el('td', { textContent: v })));
    return t;
}

function rasterStatsView(l) {
    const s = l.stats ||= rasterStats(l.values);
    const i = l.info;
    const box = el('div', { className: 'stats' });
    if (!s.count) { box.append(el('p', { className: 'hint', textContent: 'No values.' })); return box; }
    box.append(kv([
        ['Cells with a value', `${s.count.toLocaleString()} (${(100 * s.count / (s.count + s.nodata)).toFixed(1)}%)`],
        ['Minimum', fmt(s.min)], ['2nd percentile', fmt(s.p2)], ['25th percentile', fmt(s.p25)], ['Median', fmt(s.median)],
        ['Mean', fmt(s.mean)], ['75th percentile', fmt(s.p75)], ['98th percentile', fmt(s.p98)], ['Maximum', fmt(s.max)],
        ['Standard deviation', fmt(s.std)],
    ]));
    box.append(el('p', { className: 'hint', textContent: i.width * i.height < i.full_width * i.full_height || i.reprojected
        ? `Of the raster as shown (${i.width} × ${i.height} cells${i.reprojected ? ', reprojected' : ''}); of the whole file: from ${fmt(i.min)} to ${fmt(i.max)}, mean ${fmt(i.mean)}. Tools work on the whole file.`
        : 'Of every cell of the file.' }));
    return box;
}

function vectorStatsView(l) {
    const g = l.gstats ||= geometryStats(l.geojson);
    const box = el('div', { className: 'stats' });
    box.append(kv([
        ['Features', g.features.toLocaleString()],
        ['Points', g.points ? g.points.toLocaleString() : undefined],
        ['Lines', g.lines ? g.lines.toLocaleString() : undefined],
        ['Polygons', g.polygons ? g.polygons.toLocaleString() : undefined],
        ['Total length', g.length ? lengthText(g.length) : undefined],
        ['Total area', g.area ? areaText(g.area) : undefined],
    ]));
    for (const f of l.fields) {
        box.append(el('h4', { textContent: f.name }));
        box.append(f.kind === 'number'
            ? kv([['Count', f.count.toLocaleString()], ['Minimum', fmt(f.min)], ['Mean', fmt(f.mean)], ['Maximum', fmt(f.max)], ['Sum', fmt(f.sum)]])
            : kv([['Count', f.count.toLocaleString()], ['Distinct values', f.distinct.length >= 1000 ? '1000 or more' : String(f.distinct.length)],
                ['Most common', f.distinct.slice(0, 3).map(([v, n]) => `${v} (${n})`).join(', ')]]));
    }
    if (l.geojson.features.length >= 50000) box.append(el('p', { className: 'hint', textContent: 'Of the first 50 000 features.' }));
    return box;
}

// the features with their attributes: filtered by text, a tap selects (and zooms to) a feature; the selection of the
// map is marked; at most 300 rows are shown
function attributeTable(l) {
    const box = el('div', { className: 'table-box' });
    const q = el('input', { type: 'search', placeholder: 'Filter the features', value: l.filter || '' });
    const fields = l.fields.map((f) => f.name);
    const wrap = el('div', { className: 'table-wrap' });
    const count = el('p', { className: 'hint' });
    const draw = () => {
        l.filter = q.value;
        const t = q.value.toLowerCase();
        const rows = l.geojson.features.filter((f) => !t || Object.values(f.properties || {}).some((v) => String(v).toLowerCase().includes(t)));
        const table = el('table', { className: 'attrs' });
        table.append(el('tr', {}, el('th', { textContent: '#' }), ...fields.map((n) => el('th', { textContent: n })), el('th', { textContent: 'size' })));
        for (const f of rows.slice(0, 300)) {
            const m = measure(f.geometry);
            const tr = el('tr', { className: selection && selection.layer === l && selection.ids.has(f.id) ? 'on' : '' },
                el('td', { textContent: String(f.id + 1) }), ...fields.map((n) => el('td', { textContent: f.properties[n] ?? '' })),
                el('td', { textContent: m.area ? areaText(m.area) : m.length ? lengthText(m.length) : '' }));
            tr.onclick = () => select(l, [f.id], true);
            table.append(tr);
        }
        wrap.textContent = '';
        wrap.append(table);
        count.textContent = `${rows.length.toLocaleString()} of ${l.geojson.features.length.toLocaleString()} features` + (rows.length > 300 ? ', the first 300 shown' : '');
        selAll.disabled = !rows.length;
        selAll.onclick = () => select(l, rows.map((f) => f.id), true);
    };
    const selAll = el('button', { textContent: 'Select these' });
    const clear = el('button', { textContent: 'Clear selection' });
    clear.onclick = () => { select(null, []); draw(); };
    q.oninput = draw;
    box.append(el('div', { className: 'row' }, q), el('div', { className: 'row' }, selAll, clear), count, wrap);
    draw();
    return box;
}

// the classes of a raster with their cells and share; a tap shows that class alone (the others faint)
function classTable(l) {
    const box = el('div', { className: 'table-box' });
    if (l.ramp !== 'classes') {
        box.append(el('p', { className: 'hint', textContent: 'The values are continuous: no classes. Choose the range of values in Style (with "Only the range" for a selection), or the classes colours for rasters with few whole numbers.' }));
        return box;
    }
    const counts = l.ccounts ||= classCounts(l.values);
    const order = new Map((l.classes || []).map((v, k) => [v, k]));
    const table = el('table', { className: 'attrs' });
    table.append(el('tr', {}, el('th', { textContent: '' }), el('th', { textContent: 'Value' }), el('th', { textContent: 'Cells' }), el('th', { textContent: 'Share' })));
    for (const c of counts) {
        const tr = el('tr', { className: l.selectValue === c.value ? 'on' : '' },
            el('td', {}, el('i', { className: 'dot', style: `background:${CLASSES[(order.get(c.value) ?? 0) % CLASSES.length]}` })),
            el('td', { textContent: String(c.value) }), el('td', { textContent: c.count.toLocaleString() }), el('td', { textContent: (100 * c.share).toFixed(1) + '%' }));
        tr.onclick = () => { l.selectValue = l.selectValue === c.value ? undefined : c.value; scheduleRaster(l); renderDetail(); };
        table.append(tr);
    }
    box.append(el('p', { className: 'hint', textContent: 'Tap a class to show it alone; tap it again for all.' }), el('div', { className: 'table-wrap' }, table));
    return box;
}

// the colour ramps as swatches to tap
function rampPicker(l) {
    const box = el('div', { className: 'ramps', role: 'radiogroup', ariaLabel: 'Colours' });
    for (const n of RAMP_NAMES) {
        const b = el('button', { className: 'ramp-pick' + (n === l.ramp ? ' on' : ''), title: n, ariaLabel: n, role: 'radio', ariaChecked: n === l.ramp,
            style: `background:${rampCss(n, l.reverse)}` });
        b.onclick = () => { l.ramp = n; scheduleRaster(l); renderLayers(); };
        box.append(b);
    }
    return box;
}

// the range of the colours: the histogram of the values with two handles to drag (mouse or finger), the two values to
// type, and the automatic (2nd to 98th percentile) and full ranges
function rangeEditor(l) {
    if (l.ramp === 'classes') return el('span');
    l.hist ||= histogram(l.values);
    const h = l.hist;
    const wrap = el('div', { className: 'range' });
    const cv = el('canvas', { className: 'hist', height: 56 });
    const lo = el('input', { type: 'number', step: 'any', value: +l.lo.toPrecision(6), ariaLabel: 'From' });
    const hi = el('input', { type: 'number', step: 'any', value: +l.hi.toPrecision(6), ariaLabel: 'To' });
    const btn = (t, f) => { const b = el('button', { textContent: t }); b.onclick = f; return b; };
    const set = (a, b) => {
        if (!(b > a)) return;
        l.lo = a; l.hi = b;
        lo.value = +a.toPrecision(6); hi.value = +b.toPrecision(6);
        draw();
        scheduleRaster(l);
    };
    const x = (v) => (v - h.lo) / (h.hi - h.lo) * cv.width;
    const v = (px) => h.lo + Math.min(1, Math.max(0, px / cv.width)) * (h.hi - h.lo);
    function draw() {
        cv.width = Math.max(100, Math.round(cv.clientWidth * devicePixelRatio)) || 300;
        cv.height = Math.round((cv.clientHeight || 56) * devicePixelRatio);
        const g = cv.getContext('2d'), W = cv.width, H = cv.height, n = h.counts.length;
        const top = Math.max(1, ...h.counts);
        g.clearRect(0, 0, W, H);
        const a = x(l.lo), b = x(l.hi);
        g.fillStyle = 'rgba(42, 151, 222, .12)';
        g.fillRect(a, 0, b - a, H);
        for (let k = 0; k < n; k++) {
            const bh = Math.sqrt(h.counts[k] / top) * (H - 6);
            const c = h.lo + (k + 0.5) / n * (h.hi - h.lo);
            g.fillStyle = c >= l.lo && c <= l.hi ? '#2D729F' : '#B8C6D3';
            g.fillRect(k / n * W + 0.5, H - bh, W / n - 1, bh);
        }
        g.fillStyle = '#FF6600';
        for (const p of [a, b]) { g.fillRect(p - 1.5 * devicePixelRatio, 0, 3 * devicePixelRatio, H); }
    }
    // (the handle nearer to where the pointer goes down follows it)
    cv.onpointerdown = (e) => {
        cv.setPointerCapture(e.pointerId);
        const px = (ev) => (ev.clientX - cv.getBoundingClientRect().left) * devicePixelRatio;
        const which = Math.abs(px(e) - x(l.lo)) < Math.abs(px(e) - x(l.hi)) ? 'lo' : 'hi';
        const move = (ev) => {
            const val = v(px(ev));
            if (which === 'lo') set(Math.min(val, l.hi - (h.hi - h.lo) / 1000), l.hi);
            else set(l.lo, Math.max(val, l.lo + (h.hi - h.lo) / 1000));
        };
        move(e);
        cv.onpointermove = move;
        cv.onpointerup = cv.onpointercancel = () => { cv.onpointermove = null; };
    };
    lo.onchange = () => set(+lo.value, l.hi);
    hi.onchange = () => set(l.lo, +hi.value);
    wrap.append(cv, el('div', { className: 'row' }, lo, hi,
        btn('Auto', () => { const [a, b] = percentiles(l.values); set(a, b); }),
        btn('Full', () => set(h.lo, h.hi))));
    requestAnimationFrame(draw);
    return wrap;
}

// the legend: folded to its title, or closed until another layer is chosen
let legendFolded = false, legendClosedFor = null;
function legendHead(lg, title, key) {
    const t = el('button', { className: 'title', textContent: title, title: legendFolded ? 'Show the legend' : 'Fold the legend', ariaExpanded: !legendFolded });
    t.onclick = () => { legendFolded = !legendFolded; legend(); };
    lg.append(el('div', { className: 'head' }, t, closeButton('Close the legend', () => { legendClosedFor = key; lg.hidden = true; })));
    lg.classList.toggle('folded', legendFolded);
    return !legendFolded;
}
function legend() {
    const lg = $('legend');
    // (a vector layer coloured by a field: its legend)
    const v = selected && selected.kind === 'vector' && selected.colorBy && layers.includes(selected) ? selected : null;
    const vf = v && v.fields.find((x) => x.name === v.colorBy);
    if (vf) {
        const key = v.id + ':' + vf.name;
        lg.textContent = '';
        lg.hidden = legendClosedFor === key;
        if (!legendHead(lg, `${v.name}: ${vf.name}`, key)) return;
        if (vf.kind === 'number') {
            lg.append(el('div', { className: 'ramp', style: `background:${rampCss(v.vramp || 'viridis')}` }),
                el('div', { className: 'ends' }, el('span', { textContent: fmt(vf.min) }), el('span', { textContent: fmt(vf.max) })));
        } else {
            for (const [k, [val]] of vf.distinct.slice(0, CLASSES.length).entries()) lg.append(el('div', { className: 'cls' }, el('i', { style: `background:${CLASSES[k]}` }), String(val)));
            if (vf.distinct.length > CLASSES.length) lg.append(el('div', { className: 'cls' }, el('i', { style: 'background:#9AA7B4' }), 'other'));
        }
        return;
    }
    const l = selected && selected.kind === 'raster' && layers.includes(selected) && selected.visible ? selected : layers.find((x) => x.kind === 'raster' && x.visible);
    if (!l) { lg.hidden = true; return; }
    lg.textContent = '';
    lg.hidden = legendClosedFor === l.id;
    if (!legendHead(lg, l.name, l.id)) return;
    if (l.classes) {
        for (const [i, v] of l.classes.slice(0, 16).entries()) lg.append(el('div', { className: 'cls' }, el('i', { style: `background:${CLASSES[i % CLASSES.length]}` }), String(v)));
        return;
    }
    lg.append(el('div', { className: 'ramp', style: `background:${rampCss(l.ramp, l.reverse)}` }));
    lg.append(el('div', { className: 'ends' }, el('span', { textContent: fmt(l.lo) }),
        l.stretch === 'log' ? el('span', { textContent: 'logarithmic' }) : null, el('span', { textContent: fmt(l.hi) })));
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
        out.push(el('div', { className: 'row-v' }, el('span', { className: 'k', textContent: l.name, title: l.name }),
            el('span', { className: 'v', textContent: Number.isNaN(v) ? 'no value' : String(+v.toPrecision(6)) })));
    }
    const vecIds = layers.filter((l) => l.kind === 'vector' && l.visible).flatMap(mapIds).filter((id) => map.getLayer(id));
    const f = vecIds.length ? map.queryRenderedFeatures(e.point, { layers: vecIds })[0] : null;
    if (f) {
        const l = layers.find((x) => mapIds(x).includes(f.layer.id));
        out.unshift(el('div', { className: 'feat' }, el('b', { textContent: l ? l.name : 'feature' }),
            el('span', { textContent: Object.entries(f.properties).slice(0, 8).map(([k, v]) => `${k} ${v}`).join(', ') || 'no attributes' })));
        // (a tap on a feature selects it, and shows it in the table of its layer)
        if (l && f.id !== undefined) {
            if (selected !== l) { selected = l; l.tab = 'table'; renderLayers(); }
            select(l, [f.id]);
        }
    } else if (selection) select(null, []);
    const box = $('inspect');
    box.textContent = '';
    if (!out.length) { closeInspect(); return; }
    // (the first rows; the rest behind "more", so that the box does not cover the map)
    const FIRST = 4;
    const list = el('div', { className: 'list' }, ...out.slice(0, FIRST));
    box.append(el('div', { className: 'head' }, el('span', { textContent: `${e.lngLat.lat.toFixed(5)}, ${e.lngLat.lng.toFixed(5)}` }),
        closeButton('Close', closeInspect)), list);
    if (out.length > FIRST) {
        const more = el('button', { className: 'link more', textContent: `${out.length - FIRST} more` });
        more.onclick = (ev) => { ev.stopPropagation(); list.append(...out.slice(FIRST)); more.remove(); };
        box.append(more);
    }
    box.hidden = false;
    document.body.classList.add('inspecting');
});
document.addEventListener('keydown', (e) => { if (e.key === 'Escape' && !$('inspect').hidden) closeInspect(); });

// --- adding data: example data, open, drop, the web ----------------------------------------------------------------
function onReady(m) {
    ready = true;
    memoryNote();      // (the limit of this device: the largest file that can be added)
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
            // (a file is kept in the memory of the page, and read again by the module: a page has a few GB at most)
            if (f.size > MAX_FILE) {
                log(`${f.name} is ${(f.size / 1e9).toFixed(1)} GB: too large for a page (at most ${(MAX_FILE / 1e9).toFixed(1)} GB). ` +
                    'Use FastHazard on your computer, or a cloud optimized GeoTIFF from the web (Paste a link), which is read in parts.', 'err');
                continue;
            }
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
// --- memory: a page has at most 4 GB for the module (wasm/CMakeLists.txt; less where the device refuses that) and
// files are kept in the page besides: files up to half of it, at most 2 GB (what the browser reads into the page)
let MAX_FILE = 1.2e9, MAX_MEMORY = 2 ** 31;
function memoryText() { return (MAX_MEMORY / 2 ** 30).toFixed(0) + ' GB'; }
async function memoryNote() {
    try {
        const m = await request('memory');
        MAX_MEMORY = m.max;
        MAX_FILE = Math.min(2e9, Math.max(1.2e9, 0.5 * m.max));
        const share = m.used / m.max;
        if (share > 0.85) {
            log(`The memory of the page is nearly full (${(m.used / 1e9).toFixed(2)} of ${(m.max / 1e9).toFixed(1)} GB): ` +
                'larger runs may fail. Remove layers you do not need, or reload the page to start empty.', 'err');
        }
        $('status').title = `Memory: ${(m.used / 1e6).toFixed(0)} MB of ${(m.max / 1e6).toFixed(0)} MB`;
        return m;
    } catch (e) { return null; }
}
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
        if (!r.ok && /bad_alloc|out of memory|Cannot enlarge memory/i.test((r.errors || '') + (r.log || ''))) {
            log(`${label} needed more memory than a page has (${memoryText()}): try a smaller area or a coarser resolution, or FastHazard on your computer.`, 'err');
        }
        entry.ok = r.ok; entry.seconds = r.seconds;
        setStatus(`${label}: ${r.ok ? 'done' : 'failed'} in ${r.seconds.toFixed(2)} s`);
        const after = await request('files', { folder: '/work/results' });
        const changed = after.filter((f) => !before.has(f.path) || before.get(f.path) !== f.size || layers.some((l) => l.path === f.path));
        idle();
        for (const f of changed.slice(0, 12)) { const l = await addLayer(f.path); if (l) entry.outputs.push(l.name); }
    } catch (e) {
        idle();
        entry.ok = false;
        const msg = String(e.message || e);
        // (out of memory: say so, with what helps, instead of the message of the module)
        if (/memory|bad_alloc|Cannot enlarge|OOM/i.test(msg)) {
            log(`${label} needed more memory than a page has (${memoryText()}). Try a smaller area or a coarser resolution, or ` +
                'FastHazard on your computer. Reload the page if it does not answer any more.', 'err');
        } else log(msg, 'err');
        setStatus(label + ' failed');
    } finally {
        running = false;
        $('run').disabled = false;
        memoryNote();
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

// --- panels on small screens: one at a time, as a sheet at the bottom ---------------------------------------------
function showPanel(name) {
    document.body.dataset.panel = name;
    closeInspect();
    document.querySelectorAll('.panels button').forEach((b) => b.classList.toggle('on', b.dataset.panel === name));
}
// (phones: the handle on top of the sheet hides it, the map gets the whole screen; Layers or Tools bring it back)
document.querySelectorAll('.sheet-x').forEach((b) => b.onclick = () => showPanel('none'));
document.querySelectorAll('.panels button').forEach((b) => b.onclick = () => showPanel(document.body.dataset.panel === b.dataset.panel ? 'none' : b.dataset.panel));
showPanel('layers');
// (typing in a panel on a phone, the keyboard up: only the map and the panel)
document.addEventListener('focusin', (e) => {
    if (e.target.closest('.card') && e.target.matches('input:not([type=checkbox]):not([type=range]):not([type=color]), textarea, select')) {
        document.body.classList.add('editing');
        closeInspect();
    }
});
document.addEventListener('focusout', () => document.body.classList.remove('editing'));

// --- start ---------------------------------------------------------------------------------------------------------
function start() {
    worker = new Worker('worker.js');
    worker.onmessage = onWorkerMessage;
    worker.onerror = (e) => { setStatus('The module could not start: ' + (e.message || 'error in the worker')); log(e.message || String(e), 'err'); };
}
if (self.crossOriginIsolated) {
    start();
} else {
    // (the service worker reloads the page once to make it isolated; if it can not, say so, with a way to try again)
    setStatus('Preparing the page for threads (it reloads once) …');
    setTimeout(() => {
        if (self.crossOriginIsolated) return;
        const again = el('button', { className: 'link', textContent: 'Try again' });
        again.onclick = () => location.reload();
        $('status').textContent = 'This browser did not allow the threads the toolbox needs (a recent Chrome, Edge, Firefox or Safari does). ';
        $('status').append(again);
    }, 6000);
}
renderLayers();
