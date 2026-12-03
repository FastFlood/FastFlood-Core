# Deep learning for FastHazard with PyTorch (written by FastHazard into the folder of a dataset; you may edit it, and
# add architectures to ARCHS). FastHazard runs it with your own Python and PyTorch:
#   python fh_torch.py info
#   python fh_torch.py train <folder>        (dataset.json, train_x.npy, train_y.npy, val_x.npy, val_y.npy)
#   python fh_torch.py predict <folder> <in.npy> <out.npy>
#   python fh_torch.py graph-train <folder>  (nodes_x.npy, nodes_y.npy, edges.npy)
#   python fh_torch.py graph-predict <folder> <out.npy>
# Progress is printed as lines of JSON.
import sys, json, os, math, time

def log(**k):
    print(json.dumps(k), flush=True)

if len(sys.argv) > 1 and sys.argv[1] == "info":
    info = {"python": sys.version.split()[0], "executable": sys.executable}
    try:
        import numpy
        info["numpy"] = numpy.__version__
    except Exception as e:
        info["numpy"] = None
    try:
        import torch
        info["torch"] = torch.__version__
        info["cuda"] = bool(torch.cuda.is_available())
        info["gpu"] = torch.cuda.get_device_name(0) if torch.cuda.is_available() else ""
        info["mps"] = bool(getattr(torch.backends, "mps", None) is not None and torch.backends.mps.is_available())
    except Exception as e:
        info["torch"] = None
    log(**info)
    sys.exit(0)

import numpy as np
import torch
import torch.nn as nn
import torch.nn.functional as F

def device_of(cfg):
    d = cfg.get("device", "auto")
    if d != "auto":
        return torch.device(d)
    if torch.cuda.is_available():
        return torch.device("cuda")
    if getattr(torch.backends, "mps", None) is not None and torch.backends.mps.is_available():
        return torch.device("mps")
    return torch.device("cpu")

# --- architectures -------------------------------------------------------------------------------------------------

class ConvBlock(nn.Module):
    def __init__(self, ci, co, dilation=1, dropout=0.0):
        super().__init__()
        self.b = nn.Sequential(
            nn.Conv2d(ci, co, 3, padding=dilation, dilation=dilation), nn.BatchNorm2d(co), nn.ReLU(inplace=True),
            nn.Conv2d(co, co, 3, padding=dilation, dilation=dilation), nn.BatchNorm2d(co), nn.ReLU(inplace=True),
            nn.Dropout2d(dropout) if dropout > 0 else nn.Identity())
    def forward(self, x):
        return self.b(x)

class ResBlock(nn.Module):
    def __init__(self, ci, co, dropout=0.0):
        super().__init__()
        self.c = ConvBlock(ci, co, 1, dropout)
        self.s = nn.Conv2d(ci, co, 1) if ci != co else nn.Identity()
    def forward(self, x):
        return self.c(x) + self.s(x)

class UNet(nn.Module):
    """U-Net: an encoder of depth levels (base channels, doubled per level) and a decoder with skip connections"""
    def __init__(self, cin, cout, base=32, depth=4, residual=False, dropout=0.0):
        super().__init__()
        B = ResBlock if residual else (lambda a, b, d=0.0: ConvBlock(a, b, 1, d))
        self.depth = depth
        self.down = nn.ModuleList()
        ch = cin
        chs = []
        for l in range(depth):
            co = base * (2 ** l)
            self.down.append(B(ch, co, dropout))
            chs.append(co)
            ch = co
        self.mid = B(ch, ch * 2, dropout)
        ch = ch * 2
        self.up = nn.ModuleList()
        self.dec = nn.ModuleList()
        for l in reversed(range(depth)):
            self.up.append(nn.ConvTranspose2d(ch, chs[l], 2, stride=2))
            self.dec.append(B(chs[l] * 2, chs[l], dropout))
            ch = chs[l]
        self.head = nn.Conv2d(ch, cout, 1)
    def forward(self, x):
        H, W = x.shape[-2:]
        m = 2 ** self.depth
        ph, pw = (m - H % m) % m, (m - W % m) % m
        if ph or pw:
            x = F.pad(x, (0, pw, 0, ph), mode="reflect" if min(H, W) > max(ph, pw) else "replicate")
        skips = []
        for d in self.down:
            x = d(x)
            skips.append(x)
            x = F.max_pool2d(x, 2)
        x = self.mid(x)
        for u, d in zip(self.up, self.dec):
            x = u(x)
            x = d(torch.cat([x, skips.pop()], 1))
        return self.head(x)[..., :H, :W]

class FCN(nn.Module):
    """A fully convolutional network without down sampling (dilated convolutions widen the view)"""
    def __init__(self, cin, cout, base=32, depth=4, dropout=0.0):
        super().__init__()
        layers = []
        ch = cin
        for l in range(depth):
            layers.append(ConvBlock(ch, base, 2 ** min(l, 3), dropout))
            ch = base
        self.body = nn.Sequential(*layers)
        self.head = nn.Conv2d(ch, cout, 1)
    def forward(self, x):
        return self.head(self.body(x))

class PixelMLP(nn.Module):
    """Every cell on its own (1 x 1 convolutions): a neural network of the values of the cell"""
    def __init__(self, cin, cout, base=64, depth=3, dropout=0.0):
        super().__init__()
        layers = []
        ch = cin
        for l in range(depth):
            layers += [nn.Conv2d(ch, base, 1), nn.ReLU(inplace=True)]
            ch = base
        layers.append(nn.Conv2d(ch, cout, 1))
        self.body = nn.Sequential(*layers)
    def forward(self, x):
        return self.body(x)

ARCHS = {
    "unet": lambda ci, co, c: UNet(ci, co, c.get("base", 32), c.get("depth", 4), False, c.get("dropout", 0.0)),
    "resunet": lambda ci, co, c: UNet(ci, co, c.get("base", 32), c.get("depth", 4), True, c.get("dropout", 0.0)),
    "fcn": lambda ci, co, c: FCN(ci, co, c.get("base", 32), c.get("depth", 4), c.get("dropout", 0.0)),
    "pixel": lambda ci, co, c: PixelMLP(ci, co, c.get("base", 64), c.get("depth", 3), c.get("dropout", 0.0)),
}

def make_model(meta, cfg):
    arch = cfg.get("arch", "unet")
    if arch not in ARCHS:
        raise ValueError("unknown architecture " + arch + " (" + ", ".join(ARCHS) + ")")
    cout = meta["nclasses"] if meta["task"] == "classes" else 1
    return ARCHS[arch](len(meta["features"]), cout, cfg)

def normalize(x, meta):
    m = np.asarray(meta["mean"], dtype=np.float32).reshape(1, -1, 1, 1)
    s = np.asarray(meta["sd"], dtype=np.float32).reshape(1, -1, 1, 1)
    x = (x - m) / s
    return np.nan_to_num(x, nan=0.0, posinf=0.0, neginf=0.0).astype(np.float32)

def loss_of(out, y, task):
    if task == "classes":
        t = torch.nan_to_num(y, nan=-1.0).long()
        return F.cross_entropy(out, t, ignore_index=-1)
    mask = ~torch.isnan(y)
    if mask.sum() == 0:
        return out.sum() * 0.0
    o = out[:, 0][mask]
    t = y[mask]
    if task == "binary":
        return F.binary_cross_entropy_with_logits(o, t)
    if task == "count":
        return F.poisson_nll_loss(o, t, log_input=True)
    return F.mse_loss(o, t)

def score_of(out, y, task):
    """accuracy (binary, classes) or R2 (values) on the cells with a label"""
    if task == "classes":
        t = torch.nan_to_num(y, nan=-1.0).long()
        m = t >= 0
        return float((out.argmax(1)[m] == t[m]).float().mean()) if m.any() else float("nan")
    mask = ~torch.isnan(y)
    if not mask.any():
        return float("nan")
    o = out[:, 0][mask]
    t = y[mask]
    if task == "binary":
        return float(((o > 0).float() == t).float().mean())
    if task == "count":
        o = torch.exp(o)
    var = float(((t - t.mean()) ** 2).mean())
    return 1.0 - float(((o - t) ** 2).mean()) / var if var > 0 else float("nan")

def augment(x, y):
    k = np.random.randint(4)
    if k:
        x = torch.rot90(x, k, (-2, -1)); y = torch.rot90(y, k, (-2, -1))
    if np.random.rand() < 0.5:
        x = torch.flip(x, (-1,)); y = torch.flip(y, (-1,))
    return x, y

def train(folder):
    meta = json.load(open(os.path.join(folder, "dataset.json")))
    cfg = json.load(open(os.path.join(folder, "train.json"))) if os.path.exists(os.path.join(folder, "train.json")) else {}
    dev = device_of(cfg)
    torch.manual_seed(cfg.get("seed", 1)); np.random.seed(cfg.get("seed", 1))
    tx = torch.from_numpy(normalize(np.load(os.path.join(folder, "train_x.npy")), meta))
    ty = torch.from_numpy(np.load(os.path.join(folder, "train_y.npy")).astype(np.float32))
    vx = torch.from_numpy(normalize(np.load(os.path.join(folder, "val_x.npy")), meta)) if os.path.exists(os.path.join(folder, "val_x.npy")) else None
    vy = torch.from_numpy(np.load(os.path.join(folder, "val_y.npy")).astype(np.float32)) if vx is not None else None
    task = meta["task"]
    if task == "regression":
        ty = (ty - meta["ymean"]) / meta["ysd"]
        if vy is not None: vy = (vy - meta["ymean"]) / meta["ysd"]
    model = make_model(meta, cfg).to(dev)
    opt = torch.optim.AdamW(model.parameters(), lr=cfg.get("rate", 1e-3), weight_decay=cfg.get("weight_decay", 1e-4))
    epochs = cfg.get("epochs", 50)
    sched = torch.optim.lr_scheduler.CosineAnnealingLR(opt, max(1, epochs))
    bs = cfg.get("batch", 16)
    best = None
    log(event="start", device=str(dev), samples=int(tx.shape[0]), validation=int(vx.shape[0]) if vx is not None else 0,
        parameters=int(sum(p.numel() for p in model.parameters())))
    for e in range(epochs):
        model.train()
        perm = torch.randperm(tx.shape[0])
        tl, n = 0.0, 0
        for i in range(0, tx.shape[0], bs):
            idx = perm[i:i + bs]
            x, y = tx[idx], ty[idx]
            if cfg.get("augment", True):
                x, y = augment(x, y)
            x, y = x.to(dev), y.to(dev)
            opt.zero_grad()
            l = loss_of(model(x), y, task)
            l.backward()
            opt.step()
            tl += float(l) * len(idx); n += len(idx)
        sched.step()
        vl, vs = float("nan"), float("nan")
        if vx is not None and vx.shape[0] > 0:
            model.eval()
            with torch.no_grad():
                ls, ss, k = 0.0, 0.0, 0
                for i in range(0, vx.shape[0], bs):
                    x, y = vx[i:i + bs].to(dev), vy[i:i + bs].to(dev)
                    o = model(x)
                    ls += float(loss_of(o, y, task)) * x.shape[0]
                    s = score_of(o, y, task)
                    if not math.isnan(s):
                        ss += s * x.shape[0]; k += x.shape[0]
                vl = ls / vx.shape[0]
                vs = ss / k if k else float("nan")
        log(event="epoch", epoch=e + 1, epochs=epochs, loss=tl / max(1, n), val_loss=vl, val_score=vs)
        key = vl if not math.isnan(vl) else tl / max(1, n)
        if best is None or key < best:
            best = key
            torch.save({"state": model.state_dict(), "cfg": cfg, "meta": meta}, os.path.join(folder, "model.pt"))
    log(event="done", best=best)

def window(p, overlap):
    """weights of a tile: 1 in the middle, falling to the edges over the overlap (cosine)"""
    w = np.ones(p, dtype=np.float32)
    if overlap > 0:
        r = np.arange(overlap, dtype=np.float32)
        ramp = 0.5 - 0.5 * np.cos(np.pi * (r + 0.5) / overlap)
        w[:overlap] = ramp
        w[-overlap:] = ramp[::-1]
    return np.outer(w, w)

def predict(folder, fin, fout):
    ck = torch.load(os.path.join(folder, "model.pt"), map_location="cpu", weights_only=False)
    meta, cfg = ck["meta"], ck["cfg"]
    pcfg = json.load(open(os.path.join(folder, "predict.json"))) if os.path.exists(os.path.join(folder, "predict.json")) else {}
    dev = device_of(pcfg)
    model = make_model(meta, cfg)
    model.load_state_dict(ck["state"])
    model.to(dev).eval()
    x = np.load(fin)                     # channels x rows x cols
    valid = ~np.isnan(x).any(0)
    x = normalize(x[None], meta)[0]
    C, H, W = x.shape
    P = int(pcfg.get("patch", meta.get("patch", 256)))
    ov = int(pcfg.get("overlap", P // 4))
    step = max(1, P - 2 * ov)
    K = meta["nclasses"] if meta["task"] == "classes" else 1
    acc = np.zeros((K, H, W), dtype=np.float32)
    wsum = np.zeros((H, W), dtype=np.float32)
    wt = window(P, ov)
    ys = list(range(0, max(1, H - P) + 1, step)); xs = list(range(0, max(1, W - P) + 1, step))
    if ys[-1] + P < H: ys.append(H - P)
    if xs[-1] + P < W: xs.append(W - P)
    tiles = [(max(0, a), max(0, b)) for a in ys for b in xs]
    bs = int(pcfg.get("batch", 8))
    with torch.no_grad():
        for i in range(0, len(tiles), bs):
            batch = tiles[i:i + bs]
            arr = np.zeros((len(batch), C, P, P), dtype=np.float32)
            for j, (a, b) in enumerate(batch):
                t = x[:, a:a + P, b:b + P]
                arr[j, :, :t.shape[1], :t.shape[2]] = t
            o = model(torch.from_numpy(arr).to(dev))
            if meta["task"] == "binary": o = torch.sigmoid(o)
            elif meta["task"] == "classes": o = torch.softmax(o, 1)
            elif meta["task"] == "count": o = torch.exp(o)
            o = o.cpu().numpy()
            for j, (a, b) in enumerate(batch):
                h, w = min(P, H - a), min(P, W - b)
                acc[:, a:a + h, b:b + w] += o[j, :, :h, :w] * wt[:h, :w]
                wsum[a:a + h, b:b + w] += wt[:h, :w]
            log(event="tiles", done=min(len(tiles), i + bs), total=len(tiles))
    out = acc / np.maximum(wsum, 1e-6)
    if meta["task"] == "regression":
        out = out * meta["ysd"] + meta["ymean"]
    out[:, ~valid] = np.nan
    np.save(fout, out.astype(np.float32))
    log(event="done")

# --- graphs: a graph convolutional network (nodes with features, edges between them) --------------------------------

class GCN(nn.Module):
    def __init__(self, cin, cout, base=64, depth=3, dropout=0.1):
        super().__init__()
        self.lins = nn.ModuleList([nn.Linear(cin if l == 0 else base, base) for l in range(depth)])
        self.head = nn.Linear(base, cout)
        self.dropout = dropout
    def forward(self, x, A):
        for lin in self.lins:
            x = F.relu(torch.sparse.mm(A, lin(x)))
            x = F.dropout(x, self.dropout, self.training)
        return self.head(x)

def adjacency(edges, n, dev):
    e = torch.from_numpy(edges.astype(np.int64))
    loops = torch.arange(n).unsqueeze(1).repeat(1, 2)
    e = torch.cat([e, e.flip(1), loops], 0)
    deg = torch.zeros(n).index_add_(0, e[:, 0], torch.ones(e.shape[0]))
    w = (deg[e[:, 0]] * deg[e[:, 1]]).rsqrt()
    return torch.sparse_coo_tensor(e.t(), w, (n, n)).coalesce().to(dev)

def graph_load(folder):
    meta = json.load(open(os.path.join(folder, "graph.json")))
    x = np.load(os.path.join(folder, "nodes_x.npy")).astype(np.float32)
    m, s = np.nanmean(x, 0), np.nanstd(x, 0)
    s[s == 0] = 1
    x = np.nan_to_num((x - m) / s)
    return meta, x, np.load(os.path.join(folder, "edges.npy"))

def graph_train(folder):
    meta, x, edges = graph_load(folder)
    cfg = json.load(open(os.path.join(folder, "train.json"))) if os.path.exists(os.path.join(folder, "train.json")) else {}
    dev = device_of(cfg)
    torch.manual_seed(cfg.get("seed", 1))
    y = torch.from_numpy(np.load(os.path.join(folder, "nodes_y.npy")).astype(np.float32)).to(dev)
    n = x.shape[0]
    A = adjacency(edges, n, dev)
    X = torch.from_numpy(x).to(dev)
    task = meta["task"]
    known = (~torch.isnan(y)).nonzero().squeeze(1)
    perm = known[torch.randperm(known.numel())]
    nv = int(len(perm) * cfg.get("validation", 0.2))
    val, tr = perm[:nv], perm[nv:]
    cout = meta["nclasses"] if task == "classes" else 1
    model = GCN(x.shape[1], cout, cfg.get("base", 64), cfg.get("depth", 3), cfg.get("dropout", 0.1)).to(dev)
    opt = torch.optim.AdamW(model.parameters(), lr=cfg.get("rate", 1e-2), weight_decay=cfg.get("weight_decay", 5e-4))
    ym, ysd = (float(y[tr].mean()), float(y[tr].std()) or 1.0) if task == "regression" else (0.0, 1.0)
    def lf(o, idx):
        if task == "classes": return F.cross_entropy(o[idx], y[idx].long())
        if task == "binary": return F.binary_cross_entropy_with_logits(o[idx, 0], y[idx])
        return F.mse_loss(o[idx, 0], (y[idx] - ym) / ysd)
    best = None
    epochs = cfg.get("epochs", 200)
    for e in range(epochs):
        model.train(); opt.zero_grad()
        l = lf(model(X, A), tr); l.backward(); opt.step()
        model.eval()
        with torch.no_grad():
            vl = float(lf(model(X, A), val)) if nv else float(l)
        if e % 10 == 0 or e == epochs - 1:
            log(event="epoch", epoch=e + 1, epochs=epochs, loss=float(l), val_loss=vl)
        if best is None or vl < best:
            best = vl
            torch.save({"state": model.state_dict(), "cfg": cfg, "meta": meta, "ym": ym, "ysd": ysd, "cin": x.shape[1], "cout": cout}, os.path.join(folder, "graph_model.pt"))
    log(event="done", best=best)

def graph_predict(folder, fout):
    meta, x, edges = graph_load(folder)
    ck = torch.load(os.path.join(folder, "graph_model.pt"), map_location="cpu", weights_only=False)
    cfg = ck["cfg"]
    model = GCN(ck["cin"], ck["cout"], cfg.get("base", 64), cfg.get("depth", 3), cfg.get("dropout", 0.1))
    model.load_state_dict(ck["state"]); model.eval()
    A = adjacency(edges, x.shape[0], torch.device("cpu"))
    with torch.no_grad():
        o = model(torch.from_numpy(x), A)
    t = meta["task"]
    if t == "binary": r = torch.sigmoid(o[:, 0])
    elif t == "classes": r = o.argmax(1).float()
    else: r = o[:, 0] * ck["ysd"] + ck["ym"]
    np.save(fout, r.numpy().astype(np.float32))
    log(event="done")

if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else ""
    try:
        if cmd == "train": train(sys.argv[2])
        elif cmd == "predict": predict(sys.argv[2], sys.argv[3], sys.argv[4])
        elif cmd == "graph-train": graph_train(sys.argv[2])
        elif cmd == "graph-predict": graph_predict(sys.argv[2], sys.argv[3])
        else: log(event="error", message="unknown command " + cmd)
    except Exception as ex:
        import traceback
        log(event="error", message=str(ex), trace=traceback.format_exc())
        sys.exit(1)
