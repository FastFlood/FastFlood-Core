// Puts the pictures and examples of the tests DocImages (test_docimages.cc) into the documentation:
//   the pictures to data/docs/images/examples/<function>.png, and for every function a section "Example" with the
//   picture and the example script in its page, in whichever file of data/docs the page is (a page is made in
//   functions.json when the function has none yet). The two tests write to folders of their own (ctest runs them at
//   the same time): doc_images/doc_images.json has the maps of the tools, doc_charts/doc_charts.json the charts,
//   tables, printed text and maps of the examples written by hand, each with its caption.
// Run the tests first (test_suite --gtest_filter=DocImages.*), then from the root of the repository:
//   node tools/docs/import_doc_images.mjs [build/test_output] [--prune] && node tools/docs/embed_docs.mjs
// Sections and examples made by an earlier run are replaced; everything else of a page stays as it is.
import fs from 'fs';
import path from 'path';

const args = process.argv.slice(2).filter((a) => !a.startsWith('--'));
const out = args[0] ?? 'build/test_output';
const docs = args[1] ?? 'data/docs';
const manifest = [];
//(the folder of the test output, or one of the two folders in it)
for (const [dir, f] of [['doc_images', 'doc_images.json'], ['doc_charts', 'doc_charts.json'], ['.', 'doc_images.json'], ['.', 'doc_charts.json']]) {
    const src = path.join(out, dir);
    const p = path.join(src, f);
    if (fs.existsSync(p)) for (const m of JSON.parse(fs.readFileSync(p, 'utf8'))) manifest.push({ ...m, src });
}
if (manifest.length === 0) { console.error('no doc_images.json or doc_charts.json in ' + out); process.exit(1); }
const imgdir = path.join(docs, 'images', 'examples');
fs.mkdirSync(imgdir, { recursive: true });

//(every file of the documentation, and the file of every page)
const files = new Map();
const pages = new Map();
for (const f of fs.readdirSync(docs).filter((f) => f.endsWith('.json')).sort()) {
    const text = fs.readFileSync(path.join(docs, f), 'utf8');
    const db = JSON.parse(text);
    files.set(f, { db, crlf: text.includes('\r\n'), changed: false });
    for (const e of db.entries ?? []) pages.set(e.key, { page: e, file: f });
}
if (!files.has('functions.json')) files.set('functions.json', { db: { entries: [] }, crlf: false, changed: true });

const TITLE = 'On the example data';
const mine = (s) => (s.image ?? '').startsWith('examples/') || s.generated === 'doc_images';
const where = (m) => m.lidar
    ? 'on the lidar of a steep island (data/examples/data/island_dem.tif: dem_lidar.tif averaged to 20 m cells; the sea has no data)'
    : 'on the example data of data/examples/data (a synthetic valley with a river, a town and roads; Script > Examples)';
let made = 0, updated = 0, copied = 0;
const keep = new Set();
for (const m of manifest) {
    const sections = [];
    const images = m.images ?? (m.image ? [m.image] : []);
    images.forEach((im, i) => {
        fs.copyFileSync(path.join(m.src, 'images', im), path.join(docs, 'images', 'examples', im));
        keep.add(im);
        copied++;
        const text = i > 0 ? '' : (m.text ?? 'The inputs (left) and the result (right) of the example below, ' + where(m) + '.');
        sections.push({ header: i === 0 ? 'Example' : '', text, image: 'examples/' + im, generated: 'doc_images' });
    });
    if (images.length === 0) sections.push({ header: 'Example', text: m.text ?? '', generated: 'doc_images' });
    if (m.table) sections.push({ header: 'Result', text: 'The first rows of the table the example writes.', table: m.table, generated: 'doc_images' });
    if (m.printed) sections.push({ header: 'What it prints', text: m.printed.replace(/\s+$/, ''), preformatted: true, generated: 'doc_images' });
    const example = { title: TITLE, code: m.code.replace(/\n$/, '') };
    let at = pages.get(m.key);
    if (!at) {
        const p = { key: m.key, kind: m.id.startsWith('script.') ? 'function' : 'tool', title: m.key, sections: [], examples: [] };
        files.get('functions.json').db.entries.push(p);
        at = { page: p, file: 'functions.json' };
        pages.set(m.key, at);
        made++;
    } else {
        updated++;
    }
    const p = at.page;
    if (m.title && (!p.title || p.title === p.key)) p.title = m.title;
    p.sections = (p.sections ?? []).filter((s) => !mine(s));
    //(the picture first: it shows what the tool does, the explanations follow)
    p.sections.unshift(...sections);
    p.examples = (p.examples ?? []).filter((e) => e.title !== TITLE);
    p.examples.unshift(example);
    files.get(at.file).changed = true;
}
//pictures of functions that have no example any more (only with --prune, after a run of all examples: a run of a few
//functions, FH_DOC_IMAGES=..., has only their pictures)
if (process.argv.includes('--prune')) {
    for (const f of fs.readdirSync(imgdir)) if (f.endsWith('.png') && !keep.has(f)) fs.unlinkSync(path.join(imgdir, f));
}
for (const [f, x] of files) {
    if (!x.changed) continue;
    let out = JSON.stringify(x.db, null, 1) + '\n';
    if (x.crlf) out = out.replace(/\r?\n/g, '\r\n');
    fs.writeFileSync(path.join(docs, f), out);
}
console.log(copied + ' pictures, ' + made + ' new pages, ' + updated + ' pages with an example');
