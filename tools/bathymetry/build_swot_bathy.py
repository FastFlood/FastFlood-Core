# Builds the river bathymetry reaches of FastFlood (swot_bathy_v1) from the SWOT/SWORD results:
# per SWORD reach the aspect ratio (width / depth at the centre) and the shape exponent of the cross section, from the
# SWOT width-height fits where they are good and from hydraulic geometry elsewhere, smoothed over the river network and
# given at both ends of every reach (so the values vary smoothly along the rivers, without jumps between reaches).
# Writes newline delimited GeoJSON (streamed, for ogr2ogr / tippecanoe).
import csv, glob, json, math, os, subprocess, sys
from collections import defaultdict

ROOT = os.path.expanduser('~/mnt/SWOT/output_revision/output_revision')
OGR = os.path.expanduser('~/mm/env/bin/ogr2ogr')
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser('~/swot/swot_bathy_v1.geojsonl')

def fnum(s, d=float('nan')):
    try:
        v = float(s)
        return v if math.isfinite(v) else d
    except Exception:
        return d

# --- the width-height fits of SWOT --------------------------------------------------------------------------------------
fits = {}
for f in glob.glob(os.path.join(ROOT, 'EIV_fits', 'swot_vol_fits_*_2023-10-01_2024-09-30.csv')):
    for r in csv.DictReader(open(f)):
        fits[r['reach_id']] = r
print('fits', len(fits), file=sys.stderr)

def swot_depth(r, W):
    """depth at the centre (m), shape exponent and quality (0..1) from a width-height fit, or None"""
    nobs = fnum(r['nobs'], 0)
    wse = fnum(r['med_wse'])
    hb = [fnum(r['h_break_%d' % i]) for i in range(4)]
    m = [fnum(r['m_%d' % i]) for i in (1, 2, 3)]
    # the piece of the fit at the median water level
    k = 0
    for i in range(3):
        if hb[i] <= wse <= hb[i + 1]:
            k = i
    dwdh = m[k]
    if not (dwdh > 0.5) or not (W > 0) or nobs < 5:
        return None
    rshape = 4.0 if r['fit_method'] == 'rectangular' else 2.0
    D = W / (rshape * dwdh)
    aspect = W / D
    if not (5.0 <= aspect <= 500.0):
        return None
    q = min(1.0, nobs / 30.0) * (0.5 if r['fit_method'] == 'rectangular' else 1.0)
    return D, rshape, q

def hg_depth(W):
    # hydraulic geometry (Moody and Troutman 2002, as used by Andreadis et al. 2013): W = 7.2 Q^0.5, D = 0.27 Q^0.39
    Q = (W / 7.2) ** 2
    return 0.27 * Q ** 0.39

# --- the reaches of SWORD (stage 1 per region, cached: python3 build.py --region <shp>) --------------------------------
import pickle
CACHE = os.path.expanduser('~/swot/cache')
os.makedirs(CACHE, exist_ok=True)
def read_region(shp):
    reaches = {}
    p = subprocess.Popen([OGR, '-f', 'GeoJSONSeq', '/vsistdout/', shp, '-lco', 'COORDINATE_PRECISION=6'], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
    n = 0
    for line in p.stdout:
        line = line.strip().lstrip('\x1e')
        if not line:
            continue
        try:
            f = json.loads(line)
        except Exception:
            print('skipped a feature that could not be read', file=sys.stderr)
            continue
        pr = f['properties']
        g = f['geometry']
        if not g or g['type'] != 'LineString' or len(g['coordinates']) < 2:
            continue
        rid = str(pr['reach_id'])
        W = fnum(pr.get('width'), 0.0)
        if not (W > 0):
            W = fnum(pr.get('max_width'), 0.0)
        if not (W > 0):
            continue
        sw = swot_depth(fits[rid], W) if rid in fits else None
        Dh = hg_depth(W)
        if sw:
            D, rs, q = sw
            lnD = q * math.log(D) + (1 - q) * math.log(Dh)
            r = q * rs + (1 - q) * 2.0
        else:
            q, lnD, r = 0.0, math.log(Dh), 2.0
        if pr.get('lakeflag') == 1:
            q = 0.0
        A = W / math.exp(lnD)
        A = min(400.0, max(8.0, A))
        c = g['coordinates']
        reaches[rid] = {
            'w': W, 'wmax': fnum(pr.get('max_width'), W), 'lnA': math.log(A), 'r': r, 'q': q,
            'lk': int(pr.get('lakeflag') or 0), 'facc': fnum(pr.get('facc'), 0.0), 'nch': int(pr.get('n_chan_max') or 1),
            'nb': [x for x in ((pr.get('rch_id_up') or '') + ' ' + (pr.get('rch_id_dn') or '')).split() if x and x != '0'],
            'p0': c[0], 'p1': c[-1], 'geom': c}
        n += 1
    p.wait()
    print(os.path.basename(shp), n, file=sys.stderr)
    
    return reaches
if len(sys.argv) > 2 and sys.argv[1] == '--region':
    for shp in sys.argv[2:]:
        out = os.path.join(CACHE, os.path.basename(shp) + '.pkl')
        if os.path.exists(out):
            continue
        pickle.dump(read_region(shp), open(out + '.part', 'wb'))
        os.replace(out + '.part', out)
    sys.exit(0)
files = sorted(f for f in glob.glob(os.path.join(CACHE, '*.pkl')) if not f.endswith('values.pkl'))
VALUES = os.path.join(CACHE, 'values.pkl')
if sys.argv[1] == '--smooth':
    reaches = {}
    for f in files:
        #(the attributes only, split from the geometry by split.py)
        d = pickle.load(open(os.path.join(os.path.dirname(CACHE), 'attr', os.path.basename(f)), 'rb'))
        reaches.update(d)
        del d
    print('reaches', len(reaches), file=sys.stderr)

    # --- smoothing over the network (Jacobi steps with numpy, good fits weigh more), values at both ends --------------------
    import numpy as np
    keys = list(reaches.keys())
    idx = {k: i for i, k in enumerate(keys)}
    N = len(keys)
    q = np.array([reaches[k]['q'] for k in keys])
    lnA0 = np.array([reaches[k]['lnA'] for k in keys])
    #(physical bounds of the depth: 0.3 to 3 times hydraulic geometry and at most 60 m; the widest reaches and the lakes
    #otherwise get depths of hundreds of meters from a width to depth ratio)
    Wv = np.array([reaches[k]['w'] for k in keys])
    Dhg = 0.27 * ((Wv/7.2) ** 2) ** 0.39
    Dv = np.clip(Wv/np.exp(lnA0), 0.3 * Dhg, np.minimum(60.0, 3.0 * Dhg))
    Dv = np.minimum(Dv, Wv/5.0)
    #(smoothed: the depth relative to hydraulic geometry, so a wide reach next to a narrow one keeps its own scale)
    lnA0 = np.log(Dv/Dhg)
    r0 = np.array([reaches[k]['r'] for k in keys])
    P0 = np.array([reaches[k]['p0'][:2] for k in keys], dtype=float)
    P1 = np.array([reaches[k]['p1'][:2] for k in keys], dtype=float)
    pi, pj = [], []
    for k in keys:
        i = idx[k]
        for nb in reaches[k]['nb']:
            j = idx.get(nb)
            if j is not None and j != i:
                pi.append(i); pj.append(j)
    pi = np.array(pi, dtype=np.int64); pj = np.array(pj, dtype=np.int64)
    deg = np.bincount(pi, minlength=N).astype(float)
    w0 = 1.0 + 4.0 * q
    def smooth(v0, iters=25):
        v = v0.copy()
        for _ in range(iters):
            v = (w0 * v0 + np.bincount(pi, weights=v[pj], minlength=N))/(w0 + deg)
        return v
    lnA = smooth(lnA0)
    rs = smooth(r0)
    TOL = 0.004 ** 2
    def ends(P):
        #the mean with the neighbours that touch this end (either end of theirs)
        d = np.minimum(((P[pi] - P0[pj]) ** 2).sum(1), ((P[pi] - P1[pj]) ** 2).sum(1))
        m = d < TOL
        n = 1.0 + np.bincount(pi[m], minlength=N)
        a = (lnA + np.bincount(pi[m], weights=lnA[pj[m]], minlength=N))/n
        r = (rs + np.bincount(pi[m], weights=rs[pj[m]], minlength=N))/n
        return np.exp(a), r
    a0, rr0 = ends(P0)
    a1, rr1 = ends(P1)
    for k in keys:
        i = idx[k]
        x = reaches[k]
        x['lnA_s'] = float(lnA[i]); x['a0'] = float(a0[i]); x['a1'] = float(a1[i]); x['r0'] = float(rr0[i]); x['r1'] = float(rr1[i])
    print('smoothed, links', len(pi), file=sys.stderr)


    pickle.dump({k: {kk: x[kk] for kk in ('w','wmax','lnA_s','a0','a1','r0','r1','q','lk','facc','nch')} for k, x in reaches.items()}, open(VALUES, 'wb'))
    sys.exit(0)
# --- the reaches, streamed per region (resumable: python3 build.py --write <folder>) ------------------------------------
values = pickle.load(open(VALUES, 'rb'))
OUTDIR = sys.argv[2]
os.makedirs(OUTDIR, exist_ok=True)
for f in files:
    out = os.path.join(OUTDIR, os.path.basename(f).replace('.shp.pkl', '.geojsonl'))
    if os.path.exists(out):
        continue
    d = pickle.load(open(f, 'rb'))
    with open(out + '.part', 'w') as o:
        for k, g in d.items():
            x = values[k]
            props = {'id': int(k), 'w': round(x['w'], 1), 'wmax': round(x['wmax'], 1),
                     'd': round(x['w'] / math.exp(x['lnA_s']), 2),
                     'a0': round(x['a0'], 2), 'a1': round(x['a1'], 2), 'r0': round(x['r0'], 2), 'r1': round(x['r1'], 2),
                     'q': round(x['q'], 2), 'lk': x['lk'], 'facc': round(x['facc'], 1), 'nch': x['nch']}
            o.write(json.dumps({'type': 'Feature', 'properties': props, 'geometry': {'type': 'LineString', 'coordinates': g['geom']}}, separators=(',', ':')) + '\n')
    os.replace(out + '.part', out)
    print('written', out, file=sys.stderr)
