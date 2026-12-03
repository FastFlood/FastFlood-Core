// Builds the shared database of adaptation options (data/adaptation/adaptation_options.json) from the libraries of the
// website (src/lib/stores/adaptationWizardLib.ts, adaptationslib.ts and the parameters of src/lib/report/measures.ts).
// The json is the one source for the program and can be imported by the website as well.
//   node tools/adaptation/export_from_website.mjs <website folder> <output json>
import fs from 'fs';
import path from 'path';

const site = process.argv[2] ?? '../global';
const out = process.argv[3] ?? 'data/adaptation/adaptation_options.json';
const stores = path.join(site, 'src/lib/stores');

// the arrays of a typescript file as javascript values (images and icons become their names)
function loadArrays(file) {
    let src = fs.readFileSync(file, 'utf8');
    const images = {};
    for (const m of src.matchAll(/import\s+(\w+)\s+from\s+'[^']*\/([^'\/]+)';/g)) images[m[1]] = m[2];
    src = src.replace(/^import[\s\S]*?;\s*$/gm, '');
    src = src.replace(/export\s+interface\s+\w+\s*\{[\s\S]*?\n\}/g, '');
    src = src.replace(/export\s+const\s+(\w+)\s*(:\s*[\w<>\[\]\s|]+)?=\s*readable[\s\S]*$/m, '');
    src = src.replace(/export\s+const\s+(\w+)\s*:\s*[\w\[\]<>]+\s*=/g, 'out.$1 =');
    src = src.replace(/(^|\n)const\s+(\w+)\s*:\s*[\w\[\]<>]+\s*=/g, '$1out.$2 =');
    src = src.replace(/image:\s*(\w+)/g, (m, n) => `image: ${JSON.stringify(images[n] ?? n)}`);
    src = src.replace(/icon:\s*(\w+)/g, (m, n) => `icon: ${JSON.stringify(n)}`);
    const o = {};
    new Function('out', src)(o);
    return o;
}

// the indicative cost: "$1.5k - $6k / m" -> {low, high, unit, text}
function parseCost(text) {
    if (!text || !/\$/.test(text)) return text ? { text } : undefined;
    const money = (s) => {
        const m = (s ?? '').match(/\$?\s*([0-9.]+)\s*([kKmM]?)/);
        if (!m) return NaN;
        return parseFloat(m[1]) * (/k/i.test(m[2]) ? 1e3 : /m/i.test(m[2]) ? 1e6 : 1);
    };
    const [left, unitRaw] = text.split('/').map((x) => x.trim());
    const parts = (left ?? '').split(/\s*-\s*/);
    const low = money(parts[0]);
    const high = money(parts[1] ?? parts[0]);
    let unit = (unitRaw ?? (/each/i.test(text) ? 'each' : 'project')).toLowerCase();
    return { low, high, currency: 'USD', unit, text };
}

// what a value of a measure means (label, unit) and which inputs of the models it changes
const PARAMS = {
    height: ['Height', 'm', 'Raises (or with a negative value lowers) the terrain along the shape: barriers, levees, excavation'],
    height_m: ['Height', 'm', 'Height of the structure'],
    elevation: ['Elevation', 'm', 'Sets the terrain elevation'],
    elev: ['Elevation', 'm', 'Sets the terrain elevation'],
    elev_add: ['Elevation change', 'm', 'Adds to the terrain elevation'],
    crest_height_m: ['Crest height', 'm', 'Height of the crest of a coastal defence'],
    depth_m: ['Depth', 'm', 'Depth of a storage'],
    volume_m3: ['Volume', 'm³', 'Volume of a storage'],
    width: ['Width', 'm', 'Width of a channel'],
    depth: ['Depth', 'm', 'Depth of a channel'],
    albedo: ['Albedo (reflectivity)', '', 'Fraction of sunlight that is reflected (0 to 1)'],
    canopy_cover: ['Tree / vegetation cover', '%', 'Cover of trees and vegetation'],
    roof_cover: ['Roof cover', '%', 'Cover of green or cool roofs'],
    coh: ['Soil cohesion', 'kPa', 'Cohesion of the soil (with roots)'],
    ifa: ['Internal friction angle', 'rad', 'Internal friction angle of the soil'],
    sd: ['Soil depth', 'm', 'Depth of the soil'],
    manning: ['Surface roughness (Manning n)', '', 'Slows the flow over the surface'],
    man: ['Surface roughness (Manning n)', '', 'Slows the flow over the surface'],
    roughness: ['Roughness', 'm', 'Aerodynamic roughness length'],
    ksat: ['Infiltration capacity', 'mm/h', 'Rain that the soil takes up'],
    inf: ['Infiltration capacity', 'mm/h', 'Rain that the soil takes up'],
    capacity: ['Capacity', 'm³/s', 'Capacity of a pump or culvert'],
    cap: ['Capacity', 'mm/h', 'Capacity of a drainage system'],
    flowcap: ['Flow capacity', 'm³/s', 'Capacity of the pipes'],
    q: ['Discharge', 'm³/s', 'Discharge of a source'],
    diameter: ['Diameter', 'm', 'Rotor diameter'],
    dim_mult: ['Dimension multiplier', '×', 'Multiplies the size of the channel'],
    inflow_ratio: ['Inflow ratio', '%', 'Part of the flow that is taken in'],
    c_factor: ['Cover factor (C)', '', 'Erosion cover management factor'],
    p_factor: ['Practice factor (P)', '', 'Erosion support practice factor'],
    absorption_coef: ['Sound absorption', '', 'Absorption of sound'],
    protection: ['Protection factor', '', 'Reduction of hail damage'],
    fuel: ['Fuel flammability', '', ''],
    fuel_mult: ['Fuel multiplier', '×', ''],
    fuelbreak: ['Fuel break', '', ''],
    ch: ['Canopy height', 'm', 'Vegetation height, changes the roughness'],
    porosity: ['Porosity', '', 'Porosity of a windbreak'],
    storage: ['Storage', 'm³', 'Storage volume'],
    wave_decay_rate: ['Wave decay rate', '', 'Damping of waves']
};

// the layers of measures: the option of the models (command line) they are given to
const LAYERS = {
    barriers: ['Barriers and raised ground', 'barriers', 'Raises or lowers the terrain along lines or in areas (attribute height)'],
    adaptations: ['Land surface changes', 'adaptations', 'Changes the values of the inputs in areas (roughness, infiltration, elevation, soil)'],
    channels: ['Channels', 'channels', 'Channels the water follows (width, depth, dim_mult)'],
    bcond: ['Water sources', 'bcond', 'Inflow of water at points (q)'],
    dambreak: ['Dam or levee breach', 'dambreak', 'A breach with an outflow hydrograph'],
    diversions: ['Pumps and culverts', 'diversions', 'Moves water from the start to the end of a line (capacity)'],
    stormwaterdrainage: ['Stormwater drainage', 'stormwaterdrainage', 'Drainage capacity in areas (cap, flowcap)'],
    wind_vegetation: ['Wind-break vegetation', 'wind_vegetation', 'Roughness for the wind'],
    wind_obstacles: ['Wind screens and obstacles', 'wind_obstacles', 'Obstacles for the wind (height)'],
    windmills: ['Wind turbines', 'windmills', 'Wind turbines (diameter, height)'],
    heat_cooling: ['Cooling measures', 'heat_cooling', 'Albedo and vegetation cover'],
    drought_storage: ['Water storage', 'drought_storage', 'Storage of water (volume, depth)'],
    coastal_defenses: ['Coastal defences', 'coastal_defenses', 'Crest height and wave damping'],
    erosion_control: ['Erosion control', 'erosion_control', 'Cover and practice factors'],
    noise_barriers: ['Noise barriers', 'noise_barriers', 'Height and absorption'],
    hail_protection: ['Hail protection', 'hail_protection', 'Protection factor']
};

// names an attribute of imported data may have for a value (lower case)
const ALIASES = {
    height: ['height', 'h', 'hoogte', 'height_m', 'crest', 'kruinhoogte', 'elev_add'],
    manning: ['manning', 'man', 'n', 'roughness_n'],
    ksat: ['ksat', 'inf', 'infiltration', 'infil'],
    width: ['width', 'w', 'breedte'],
    depth: ['depth', 'd', 'diepte'],
    capacity: ['capacity', 'cap', 'q', 'pump_capacity'],
    albedo: ['albedo'],
    canopy_cover: ['canopy_cover', 'tree_cover', 'cover'],
    crest_height_m: ['crest_height_m', 'crest', 'crest_height', 'height'],
    volume_m3: ['volume_m3', 'volume', 'vol']
};

const wiz = loadArrays(path.join(stores, 'adaptationWizardLib.ts'));
const land = loadArrays(path.join(stores, 'adaptationslib.ts'));

const HAZARD_OF = {
    adaptationWizardLibrary: 'flood',
    landslideAdaptationWizardLibrary: 'landslide',
    windAdaptationWizardLibrary: 'wind',
    heatAdaptationWizardLibrary: 'heat',
    droughtAdaptationWizardLibrary: 'drought',
    coastAdaptationWizardLibrary: 'coastal',
    erosionAdaptationWizardLibrary: 'erosion',
    noiseAdaptationWizardLibrary: 'noise',
    fireAdaptationWizardLibrary: 'wildfire',
    hailAdaptationWizardLibrary: 'hail'
};

const options = [];
for (const [lib, list] of Object.entries(wiz)) {
    const hazard = HAZARD_OF[lib];
    if (!hazard || !Array.isArray(list)) continue;
    for (const o of list) {
        const parameters = {};
        for (const [k, v] of Object.entries(o.defaultProperties ?? {})) {
            if (k === 'id' || v === '') continue;
            const p = PARAMS[k];
            parameters[k] = { default: v, label: p?.[0] ?? k, unit: p?.[1] ?? '', description: p?.[2] ?? '', aliases: ALIASES[k] ?? [k] };
        }
        options.push({
            id: o.id,
            name: o.name,
            hazard,
            kind: o.type === 'Model Input' ? 'model' : o.type.toLowerCase(),
            expert: !!o.expert,
            description: o.description,
            layer: o.geojsonKey ?? null,
            geometry: o.drawMode === 'LineString' ? 'line' : o.drawMode === 'Polygon' ? 'polygon' : o.drawMode === 'Point' ? 'point' : null,
            parameters,
            cost: parseCost(o.cost),
            maintenance: o.maintenance ?? null,
            image: o.image ?? null,
            icon: o.icon ?? null,
            examples: (o.examples ?? []).map((e) => ({ project: e.projectName, country: e.country, document: e.documentTitle, url: e.sourceUrl }))
        });
    }
}

// the land cover measures (conservation, restoration, ...): roughness, infiltration and soil per land cover
const landcover = (land.adaptationLibrary ?? []).map((m) => ({
    id: m.id,
    name: m.name,
    category: m.category,
    applies_to: m.appliesTo ?? null,
    values: Object.fromEntries(Object.entries({ manning: m.manning, ksat: m.infiltration, coh: m.cohesion, ifa: m.frictionAngle, sd: m.soilDepth, elev: m.elevation }).filter(([, v]) => v !== undefined))
}));

const db = {
    about: 'Adaptation options of FastHazard: what they are, the inputs of the models they change, their indicative cost and maintenance, and how imported data is read. Generated from the libraries of the website by tools/adaptation/export_from_website.mjs; edit the website libraries (or this file) and regenerate.',
    version: 1,
    generated: new Date().toISOString().slice(0, 10),
    metrics: {
        length_m: 'Length of lines (and perimeter of areas)',
        area_m2: 'Area of polygons',
        volume_m3: 'Area times height or depth',
        count: 'Number of shapes',
        cost: 'Indicative cost range (low to high, USD) from the unit cost times the length, area, volume or count',
        maintenance: 'Low, Medium, High or Very High'
    },
    layers: Object.fromEntries(Object.entries(LAYERS).map(([k, v]) => [k, { name: v[0], option: v[1], description: v[2] }])),
    parameters: Object.fromEntries(Object.entries(PARAMS).map(([k, v]) => [k, { label: v[0], unit: v[1], description: v[2], aliases: ALIASES[k] ?? [k] }])),
    options,
    landcover
};
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, JSON.stringify(db, null, 2));
console.log(`${options.length} options, ${landcover.length} land cover measures -> ${out}`);

// the same database in the program (common/registry/adaptationdb_data.h): pieces of a raw text, so any compiler takes it
{
    const json = JSON.stringify(db);
    const pieces = [];
    for (let i = 0; i < json.length; i += 12000) pieces.push(json.slice(i, i + 12000));
    const h = '// generated by tools/adaptation/export_from_website.mjs from data/adaptation/adaptation_options.json, do not edit\r\n' +
        '#ifndef ADAPTATIONDB_DATA_H\r\n#define ADAPTATIONDB_DATA_H\r\n\r\ninline const char * FHAdaptationDatabaseText()\r\n{\r\n    static const char * t =\r\n' +
        pieces.map((p) => '        R"FHDB(' + p + ')FHDB"').join('\r\n') + ';\r\n    return t;\r\n}\r\n\r\n#endif\r\n';
    const hfile = path.join(path.dirname(out), '../../common/registry/adaptationdb_data.h');
    fs.writeFileSync(hfile, h);
    console.log('-> ' + hfile);
}
