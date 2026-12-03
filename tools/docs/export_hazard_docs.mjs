// Builds the hazard pages of the documentation of the program (data/docs/hazards.json) from the documentation of the
// website (src/lib/learn/hazardDocs.ts), so both tell the same. The tutorials of the website are about its interface
// and are not taken over.
//   node --experimental-strip-types tools/docs/export_hazard_docs.mjs <website folder> [output json]
import fs from 'fs';
import os from 'os';
import path from 'path';
import { pathToFileURL } from 'url';

const site = process.argv[2] ?? '../global';
const out = process.argv[3] ?? 'data/docs/hazards.json';

// (copied next to the system temp folder: node strips the types of .ts files only outside node_modules)
const src = path.join(site, 'src/lib/learn/hazardDocs.ts');
const tmp = path.join(os.tmpdir(), 'fh_hazarddocs_' + process.pid + '.ts');
fs.copyFileSync(src, tmp);
const { HAZARD_DOCS } = await import(pathToFileURL(tmp).href);
fs.unlinkSync(tmp);

// latex as readable text (the interface shows plain text)
function latexText(s) {
    if (!s) return '';
    let t = s;
    const sym = {
        partial: '∂', nabla: '∇', cdot: '·', times: '×', otimes: '⊗', approx: '≈', leq: '≤', geq: '≥', le: '≤', ge: '≥',
        neq: '≠', infty: '∞', sum: 'Σ', prod: 'Π', int: '∫', sqrt: '√', pm: '±', rightarrow: '→', to: '→', propto: '∝',
        alpha: 'α', beta: 'β', gamma: 'γ', delta: 'δ', Delta: 'Δ', epsilon: 'ε', varepsilon: 'ε', eta: 'η', theta: 'θ',
        kappa: 'κ', lambda: 'λ', mu: 'μ', nu: 'ν', rho: 'ρ', sigma: 'σ', Sigma: 'Σ', tau: 'τ', phi: 'φ', varphi: 'φ',
        psi: 'ψ', omega: 'ω', Omega: 'Ω', Phi: 'Φ', Gamma: 'Γ', Lambda: 'Λ', pi: 'π', chi: 'χ', xi: 'ξ', zeta: 'ζ',
        ln: 'ln', log: 'log', exp: 'exp', max: 'max', min: 'min', sin: 'sin', cos: 'cos', tan: 'tan', quad: ' ', qquad: '  ',
        left: '', right: '', big: '', Big: '', bigg: '', Bigg: ''
    };
    for (let i = 0; i < 6; i++) {
        t = t.replace(/\\(?:frac|dfrac|tfrac)\s*\{([^{}]*)\}\s*\{([^{}]*)\}/g, '($1)/($2)');
        t = t.replace(/\\(?:mathbf|mathrm|text|textrm|operatorname|boldsymbol|mathit|vec|bar|hat|tilde|overline)\s*\{([^{}]*)\}/g, '$1');
        t = t.replace(/\\sqrt\s*\{([^{}]*)\}/g, '√($1)');
    }
    t = t.replace(/\\([A-Za-z]+)/g, (m, n) => (n in sym ? sym[n] : n));
    t = t.replace(/\^\{([^{}]*)\}/g, '^($1)').replace(/_\{([^{}]*)\}/g, '_$1');
    t = t.replace(/[{}]/g, '').replace(/\\[,;:! ]/g, ' ').replace(/\s+/g, ' ').trim();
    return t;
}

const clean = (s) => (s ?? '').toString().replace(/\s+/g, ' ').trim();
const items = (list, f) => (list ?? []).map(f).filter((x) => x && (x.title || x.text));

const entries = [];
for (const [id, d] of Object.entries(HAZARD_DOCS)) {
    const e = { key: 'hazard:' + id, kind: 'hazard', title: d.name, subtitle: clean(d.tagline), badge: clean(d.badge), sections: [], examples: [], links: [] };
    const t = d.tldr ?? {};
    e.summary = clean(t.headline);
    if (t.physicalConcept) e.sections.push({ header: 'What it is', text: clean(t.physicalConcept) });
    if (t.primaryImpacts?.length) e.sections.push({ header: 'Impacts', items: items(t.primaryImpacts, (x) => ({ title: clean(x.title), text: clean(x.desc) })) });
    if (t.dataMatters?.length) e.sections.push({ header: 'Data that matters', items: items(t.dataMatters, (x) => ({ title: clean(x.name), text: clean(x.why) + (x.source ? ' Source: ' + clean(x.source) : '') })) });
    const m = d.methodology ?? {};
    if (m.laymanExplanation) e.sections.push({ header: 'How the model works', text: clean(m.laymanExplanation) });
    if (m.governingEquations?.length) e.sections.push({ header: 'Equations', items: items(m.governingEquations, (x) => ({ title: clean(x.name), code: latexText(x.latex), text: clean(x.explanation) })) });
    if (m.literatureStandard) e.sections.push({ header: 'Common practice', text: clean(m.literatureStandard) });
    if (m.fastAdvancement) e.sections.push({ header: 'What is new in the Fast approach', text: clean(m.fastAdvancement) });
    const a = d.appendixTechnical;
    if (a) {
        if (a.summary) e.sections.push({ header: clean(a.title) || 'Technical description', text: clean(a.summary) });
        if (a.innovations?.length) e.sections.push({ header: 'Innovations', items: items(a.innovations, (x) => ({ title: clean(x.title), text: clean(x.desc ?? x.description) })) });
        if (a.fiveSteps?.length) e.sections.push({ header: 'Steps of the model', items: items(a.fiveSteps, (x, i) => ({ title: clean(x.name ?? x.title ?? ('Step ' + (x.step ?? i + 1))), text: clean(x.desc ?? x.description ?? x.text) })) });
        if (a.validations?.length) e.sections.push({ header: 'Validation', items: items(a.validations, (x) => ({ title: clean([x.region, x.hazardType].filter(Boolean).join(', ') || x.title || x.name), text: clean(x.desc ?? x.description ?? x.result ?? x.text) })) });
    }
    const s = d.statistics ?? {};
    if (s.overview) e.sections.push({ header: 'Statistics of extremes', text: clean(s.overview) });
    if (s.returnPeriods?.length) e.sections.push({ header: 'Return periods', table: { columns: ['Return period', 'Chance per year', 'Meaning', 'Typical design'], rows: s.returnPeriods.map((r) => [r.rp + ' years', clean(r.aep), clean(r.description), clean(r.typicalDesign)]) } });
    if (s.distributions?.length) e.sections.push({ header: 'Distributions', items: items(s.distributions, (x) => ({ title: clean(x.name), code: latexText(x.formulation), text: clean(x.application) })) });
    if (s.climateScenarios?.length) e.sections.push({ header: 'Climate scenarios', items: items(s.climateScenarios, (x) => ({ title: clean(x.name) + (x.tempRise ? ' (' + clean(x.tempRise) + ')' : ''), text: clean(x.description) })) });
    if (s.thresholds?.length) e.sections.push({ header: 'Thresholds', table: { columns: ['Level', 'Range', 'Consequences'], rows: s.thresholds.map((r) => [clean(r.level), clean(r.range), clean(r.consequences)]) } });
    if (d.cliExample) {
        const c = typeof d.cliExample === 'string' ? { code: d.cliExample } : d.cliExample;
        e.examples.push({ title: clean(c.title) || 'Command line', code: (c.command ?? c.code ?? '').toString(), language: 'cli', text: clean(c.description) });
    }
    for (const l of d.literature ?? []) {
        const title = clean(typeof l === 'string' ? l : ((l.title ?? l.citation ?? '') + (l.authors ? ' (' + l.authors + (l.year ? ', ' + l.year : '') + ')' : '')));
        if (title) e.links.push({ title, url: typeof l === 'string' ? '' : (l.url ?? l.doi ?? '') });
    }
    for (const r of d.resources ?? []) {
        const title = clean(typeof r === 'string' ? r : (r.title ?? r.name ?? ''));
        if (title) e.links.push({ title, url: typeof r === 'string' ? '' : (r.url ?? '') });
    }
    entries.push(e);
}

const db = {
    about: 'The hazard pages of the documentation, generated from the website (src/lib/learn/hazardDocs.ts) by tools/docs/export_hazard_docs.mjs. Edit the website and regenerate; then run tools/docs/embed_docs.mjs.',
    entries
};
fs.mkdirSync(path.dirname(out), { recursive: true });
fs.writeFileSync(out, JSON.stringify(db, null, 1));
console.log(entries.length + ' hazards -> ' + out);
