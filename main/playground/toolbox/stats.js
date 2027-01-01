// Statistics of layers, for the Stats and Table tabs of a layer (app.js): of the values of a raster (as the toolbox
// holds them: the raster as shown, at most 2048 cells across), of its classes, and of the fields and geometries of
// vectors (lengths and areas on the sphere, from longitude and latitude). No state.

const R = 6371008.8; // the mean radius of the earth (m)
const rad = Math.PI / 180;

// the values of a raster: count, no data, min, max, mean, standard deviation, percentiles
export function rasterStats(values) {
    const v = [];
    let nodata = 0, sum = 0;
    for (let i = 0; i < values.length; i++) {
        const x = values[i];
        if (Number.isNaN(x)) { nodata++; continue; }
        v.push(x);
        sum += x;
    }
    if (!v.length) return { count: 0, nodata };
    const mean = sum / v.length;
    let ss = 0;
    for (const x of v) ss += (x - mean) * (x - mean);
    const sorted = Float64Array.from(v).sort();
    const q = (p) => sorted[Math.min(sorted.length - 1, Math.floor(p * sorted.length))];
    return { count: v.length, nodata, min: sorted[0], max: sorted[sorted.length - 1], mean, std: Math.sqrt(ss / v.length),
        p2: q(0.02), p25: q(0.25), median: q(0.5), p75: q(0.75), p98: q(0.98) };
}

// the classes of a raster with few whole numbers: [{value, count, share}], the largest first
export function classCounts(values) {
    const m = new Map();
    let n = 0;
    for (let i = 0; i < values.length; i++) {
        const x = values[i];
        if (Number.isNaN(x)) continue;
        m.set(x, (m.get(x) || 0) + 1);
        n++;
    }
    return [...m].map(([value, count]) => ({ value, count, share: count / n })).sort((a, b) => b.count - a.count);
}

// the fields of a GeoJSON: [{name, kind ('number' or 'text'), ...stats}] (numbers: count, min, max, mean, sum;
// text: count and the distinct values with their counts, the most common first)
export function vectorFields(geojson) {
    const fields = new Map();
    for (const f of geojson.features) {
        for (const [k, x] of Object.entries(f.properties || {})) {
            if (x === null || x === undefined || x === '') continue;
            let s = fields.get(k);
            if (!s) fields.set(k, s = { name: k, numbers: 0, texts: 0, min: Infinity, max: -Infinity, sum: 0, values: new Map() });
            if (typeof x === 'number' && Number.isFinite(x)) { s.numbers++; s.min = Math.min(s.min, x); s.max = Math.max(s.max, x); s.sum += x; }
            else s.texts++;
            if (s.values.size < 1000) s.values.set(x, (s.values.get(x) || 0) + 1);
        }
    }
    return [...fields.values()].map((s) => s.numbers && !s.texts
        ? { name: s.name, kind: 'number', count: s.numbers, min: s.min, max: s.max, sum: s.sum, mean: s.sum / s.numbers }
        : { name: s.name, kind: 'text', count: s.numbers + s.texts, distinct: [...s.values].sort((a, b) => b[1] - a[1]) });
}

// the length of a line and the area of a polygon on the sphere (m, m²), from [longitude, latitude]
function lineLength(c) {
    let d = 0;
    for (let i = 1; i < c.length; i++) {
        const [l1, p1] = c[i - 1], [l2, p2] = c[i];
        const a = Math.sin((p2 - p1) * rad / 2) ** 2 + Math.cos(p1 * rad) * Math.cos(p2 * rad) * Math.sin((l2 - l1) * rad / 2) ** 2;
        d += 2 * R * Math.asin(Math.min(1, Math.sqrt(a)));
    }
    return d;
}
function ringArea(c) {
    let a = 0;
    for (let i = 0; i < c.length - 1; i++) {
        const [l1, p1] = c[i], [l2, p2] = c[i + 1];
        a += (l2 - l1) * rad * (2 + Math.sin(p1 * rad) + Math.sin(p2 * rad));
    }
    return Math.abs(a * R * R / 2);
}
export function measure(g) {
    const m = { length: 0, area: 0 };
    if (!g) return m;
    const poly = (rings) => rings.forEach((r, k) => { m.area += (k ? -1 : 1) * ringArea(r); m.length += lineLength(r); });
    switch (g.type) {
        case 'LineString': m.length += lineLength(g.coordinates); break;
        case 'MultiLineString': g.coordinates.forEach((l) => { m.length += lineLength(l); }); break;
        case 'Polygon': poly(g.coordinates); break;
        case 'MultiPolygon': g.coordinates.forEach(poly); break;
        case 'GeometryCollection': g.geometries.forEach((x) => { const y = measure(x); m.length += y.length; m.area += y.area; }); break;
    }
    return m;
}

// the features of a GeoJSON counted by geometry, with their total length and area
export function geometryStats(geojson) {
    const s = { features: geojson.features.length, points: 0, lines: 0, polygons: 0, length: 0, area: 0 };
    for (const f of geojson.features) {
        const t = f.geometry ? f.geometry.type : '';
        if (/Point/.test(t)) s.points++; else if (/Line/.test(t)) s.lines++; else if (/Polygon/.test(t)) s.polygons++;
        if (/Line|Polygon|Collection/.test(t)) { const m = measure(f.geometry); s.length += m.length; s.area += m.area; }
    }
    return s;
}

export const lengthText = (m) => m >= 1000 ? (m / 1000).toFixed(m >= 1e5 ? 0 : 2) + ' km' : m.toFixed(1) + ' m';
export const areaText = (a) => a >= 1e6 ? (a / 1e6).toFixed(a >= 1e8 ? 0 : 3) + ' km²' : a >= 1e4 ? (a / 1e4).toFixed(2) + ' ha' : a.toFixed(0) + ' m²';
