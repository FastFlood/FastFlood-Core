// The colours of rasters: ramps and classes, a guess of the right one from the name and the values, the range shown
// (2nd to 98th percentile, or chosen), how values map into it (linear or logarithmic, reversed, hidden outside it),
// relief, the histogram, and the picture of a raster as a canvas. No state: used by app.js.

export const RAMPS = {
    turbo: ['#30123b', '#4686fb', '#1be5b5', '#a2fc3c', '#fb8022', '#7a0403'],
    spectral: ['#9e0142', '#f46d43', '#fee08b', '#e6f598', '#66c2a5', '#5e4fa2'],
    blues: ['#f7fbff', '#c6dbef', '#6baed6', '#2171b5', '#08306b'],
    greens: ['#f7fcf5', '#c7e9c0', '#74c476', '#238b45', '#00441b'],
    reds: ['#fff5f0', '#fcbba1', '#fb6a4a', '#cb181d', '#67000d'],
    viridis: ['#440154', '#3b528b', '#21918c', '#5ec962', '#fde725'],
    terrain: ['#1a6b3a', '#6aa84f', '#d9c27a', '#a86f3c', '#ffffff'],
    water: ['#eaf4fb', '#9ecae1', '#4292c6', '#2D729F', '#0E2A4E'],
    house: ['#0E2A4E', '#2D729F', '#2A97DE', '#8AA3BA', '#FF6600'],
    heat: ['#fff5eb', '#fdbe85', '#FF6600', '#d94701', '#7f2704'],
    diverging: ['#2D729F', '#9ecae1', '#f7f7f7', '#fdbe85', '#FF6600'],
    magma: ['#000004', '#51127c', '#b73779', '#fc8961', '#fcfdbf'],
    grey: ['#000000', '#ffffff'],
};
export const CLASSES = ['#2D729F', '#FF6600', '#6aa84f', '#e8c547', '#8e6bbf', '#d94701', '#2A97DE', '#a86f3c', '#c2185b',
    '#0E2A4E', '#8AA3BA', '#4caf50', '#ff9e5e', '#795548', '#00897b', '#5c6bc0'];
export const RAMP_NAMES = Object.keys(RAMPS).concat(['classes']);

function hexRgb(h) { const n = parseInt(h.slice(1), 16); return [n >> 16 & 255, n >> 8 & 255, n & 255]; }
function rampColor(stops, t) {
    t = Math.min(1, Math.max(0, t)) * (stops.length - 1);
    const i = Math.min(stops.length - 2, Math.floor(t)), f = t - i;
    const a = hexRgb(stops[i]), b = hexRgb(stops[i + 1]);
    return [a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f];
}

// few whole numbers: classes (land use, catchments)
export function isClasses(values) {
    const seen = new Set();
    for (let i = 0; i < values.length; i += Math.max(1, Math.floor(values.length / 20000))) {
        const v = values[i];
        if (Number.isNaN(v)) continue;
        if (v !== Math.round(v)) return false;
        seen.add(v);
        if (seen.size > 16) return false;
    }
    return seen.size > 0;
}

export function guessRamp(name, info, values) {
    const n = name.toLowerCase();
    if (isClasses(values)) return 'classes';
    if (/shade|hillshade|relief/.test(n)) return 'grey';
    if (/depth|water|rain|flood|discharge|q_|accu|wet|flow/.test(n)) return 'water';
    if (/dem|elev|height|terrain|lidar|dtm|dsm/.test(n)) return 'terrain';
    if (/diff|trend|change|anomal|tpi|curv/.test(n) || (info.min < 0 && info.max > 0)) return 'diverging';
    if (/temp|heat|fire|risk|hazard|utci/.test(n)) return 'heat';
    return 'viridis';
}
export const guessRelief = (name) => /dem|elev|height|lidar|terrain|dtm|dsm/i.test(name);

// the range of the colours: 2nd to 98th percentile of the values
export function percentiles(values) {
    const s = [];
    const step = Math.max(1, Math.floor(values.length / 50000));
    for (let i = 0; i < values.length; i += step) if (!Number.isNaN(values[i])) s.push(values[i]);
    s.sort((a, b) => a - b);
    if (!s.length) return [0, 1];
    const lo = s[Math.floor(s.length * 0.02)], hi = s[Math.min(s.length - 1, Math.floor(s.length * 0.98))];
    return hi > lo ? [lo, hi] : [s[0], s[s.length - 1] > s[0] ? s[s.length - 1] : s[0] + 1];
}

// where a value is in the range of the colours, 0 to 1 (outside it below 0 or above 1): linear, or logarithmic for
// values that span orders of magnitude (flow accumulation, discharge)
export function position(layer) {
    const lo = layer.lo, hi = layer.hi;
    if (layer.stretch === 'log') {
        const off = lo <= 0 ? 1 - lo : 0;
        const a = Math.log(lo + off), b = Math.log(hi + off) - a || 1;
        return (v) => v + off <= 0 ? -1 : (Math.log(v + off) - a) / b;
    }
    const span = hi - lo || 1;
    return (v) => (v - lo) / span;
}

// the histogram of the values: {lo, hi, counts} (64 bins between the smallest and the largest value)
export function histogram(values, bins = 64) {
    let lo = Infinity, hi = -Infinity;
    const step = Math.max(1, Math.floor(values.length / 200000));
    for (let i = 0; i < values.length; i += step) { const v = values[i]; if (v < lo) lo = v; if (v > hi) hi = v; }
    const counts = new Uint32Array(bins);
    if (!(hi > lo)) return { lo, hi: lo + 1, counts };
    for (let i = 0; i < values.length; i += step) {
        const v = values[i];
        if (Number.isNaN(v)) continue;
        counts[Math.min(bins - 1, Math.floor((v - lo) / (hi - lo) * bins))]++;
    }
    return { lo, hi, counts };
}

// the picture of a raster: {canvas, classes}. layer: {info: {width, height, bounds}, values, ramp, lo, hi, relief,
// reverse, clip, stretch, selectValue (a class shown alone)}
export function paint(layer) {
    const { info, values } = layer;
    const w = info.width, h = info.height;
    const img = new ImageData(w, h);
    const classes = layer.ramp === 'classes' ? [...new Set(Array.from(values).filter((v) => !Number.isNaN(v)))].sort((a, b) => a - b).slice(0, 64) : null;
    const index = classes ? new Map(classes.map((v, i) => [v, i])) : null;
    let shade = null;
    if (layer.relief) {
        // (Horn's slope and aspect, light from the north west at 45 degrees)
        shade = new Float32Array(w * h).fill(1);
        const cs = Math.abs((info.bounds[2] - info.bounds[0]) / w) || 1;
        const exag = (layer.hi - layer.lo) > 0 ? Math.max(1, cs * w / (layer.hi - layer.lo) / 8) : 1;
        const az = 315 * Math.PI / 180, alt = 45 * Math.PI / 180;
        const z = (x, y) => { const v = values[Math.min(h - 1, Math.max(0, y)) * w + Math.min(w - 1, Math.max(0, x))]; return Number.isNaN(v) ? 0 : v * exag; };
        for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
            const dzdx = ((z(x + 1, y - 1) + 2 * z(x + 1, y) + z(x + 1, y + 1)) - (z(x - 1, y - 1) + 2 * z(x - 1, y) + z(x - 1, y + 1))) / (8 * cs);
            const dzdy = ((z(x - 1, y + 1) + 2 * z(x, y + 1) + z(x + 1, y + 1)) - (z(x - 1, y - 1) + 2 * z(x, y - 1) + z(x + 1, y - 1))) / (8 * cs);
            const slope = Math.atan(Math.hypot(dzdx, dzdy)), aspect = Math.atan2(dzdy, -dzdx);
            const hs = Math.cos(alt) * Math.cos(slope) + Math.sin(alt) * Math.sin(slope) * Math.cos(az - Math.PI / 2 - aspect);
            shade[y * w + x] = 0.45 + 0.55 * Math.max(0, hs);
        }
    }
    const stops = RAMPS[layer.ramp] || RAMPS.viridis;
    const t = position(layer);
    for (let i = 0; i < w * h; i++) {
        const v = values[i];
        if (Number.isNaN(v)) continue;
        let c;
        if (classes) c = hexRgb(CLASSES[index.get(v) % CLASSES.length] || '#999999');
        else {
            const f = t(v);
            if (f < 0 || f > 1) { if (layer.clip) continue; }
            c = rampColor(stops, layer.reverse ? 1 - f : f);
        }
        const s = shade ? shade[i] : 1;
        img.data[i * 4] = c[0] * s; img.data[i * 4 + 1] = c[1] * s; img.data[i * 4 + 2] = c[2] * s;
        // (a selected class: the others faint)
        img.data[i * 4 + 3] = layer.selectValue === undefined || layer.selectValue === v ? 255 : 40;
    }
    const canvas = document.createElement('canvas');
    canvas.width = w; canvas.height = h;
    canvas.getContext('2d').putImageData(img, 0, 0);
    return { canvas, classes };
}

// a CSS background of a ramp (for swatches, the picker and legends)
export function rampCss(name, reverse = false) {
    if (name === 'classes') return `conic-gradient(${CLASSES.slice(0, 4).join(',')})`;
    const stops = (RAMPS[name] || RAMPS.viridis).slice();
    if (reverse) stops.reverse();
    return `linear-gradient(90deg,${stops.join(',')})`;
}

export function fmt(v) {
    if (!Number.isFinite(v)) return String(v);
    const a = Math.abs(v);
    if (a >= 1e5 || (a > 0 && a < 1e-3)) return v.toExponential(2);
    if (a >= 100 || v === Math.round(v)) return v.toFixed(0);
    return a >= 1 ? v.toFixed(2) : v.toPrecision(3);
}
