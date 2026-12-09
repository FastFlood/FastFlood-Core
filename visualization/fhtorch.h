#ifndef FHTORCH_H
#define FHTORCH_H

/*
 * Deep learning with PyTorch, through a Python installation that is already on the computer (nothing is linked into
 * the program): FastHazard finds Python with PyTorch (a path set with TorchSetPython or the variable FH_PYTHON, then
 * python3, python and the Windows py launcher on the path, then conda and virtual environments in the usual places),
 * prepares the data and runs the script fh_torch.py (written into the folder of a dataset; you may edit it and add
 * architectures) as a separate process, with its progress as lines of JSON.
 *  - TorchDataset: patches of a stack of predictor maps and a map of labels (spatial validation split), as .npy
 *  - TorchTrain: trains an architecture (unet, resunet, fcn, pixel) on the GPU of PyTorch (CUDA, Apple MPS) or the CPU
 *  - TorchPredict / TorchPredictFiles: tiled inference with overlapping tiles blended by cosine windows, for maps in
 *    memory or rasters of any size (block by block into a GeoTIFF/COG)
 *  - TorchGraphFromLines / TorchGraphTrain / TorchGraphPredict: a graph convolutional network on the vertices of a
 *    line network (rivers, roads, pipes) with features sampled from maps
 */

#include <string>
#include <vector>
#include <map>
#include <cmath>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <random>
#include <cstdlib>
#include <chrono>
#include <mutex>
#include <nlohmann/json.hpp>
#include "../util/platform/processrun.h"
#include "../geospatial/map/map.h"
#include "../geospatial/shape/shapefile.h"
#include "../algorithms/rasteralgorithms/vectorwarp.h"
#include "../common/registry/toolregistry.h"
#include "fhparallel.h"
#include "fhml.h"
#include "fhmltools.h"
#include "fhscriptcall.h"

namespace fhtorch
{

namespace fs = std::filesystem;
using json = nlohmann::json;

// the script (the same as the file fh_torch.py of the sources)
inline const char * Script()
{
    return
R"FHPY(# Deep learning for FastHazard with PyTorch (written by FastHazard into the folder of a dataset; you may edit it, and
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
)FHPY"
R"FHPY(    if xs[-1] + P < W: xs.append(W - P)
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
)FHPY"
;
}

// --- .npy files ----------------------------------------------------------------------------------------------------------

inline bool WriteNpy(const std::string & file, const std::vector<size_t> & shape, const void * data, const char * descr, size_t itemsize)
{
    std::ofstream f(file,std::ios::binary);
    if(!f) return false;
    std::string sh = "(";
    for(size_t i = 0; i < shape.size(); i++) sh += std::to_string(shape[i]) + (shape.size() == 1? "," : (i + 1 < shape.size()? ", " : ""));
    sh += ")";
    std::string h = std::string("{'descr': '") + descr + "', 'fortran_order': False, 'shape': " + sh + ", }";
    size_t total = 10 + h.size() + 1;
    h += std::string((64 - total % 64) % 64,' ') + "\n";
    unsigned short hl = (unsigned short)(h.size());
    f.write("\x93NUMPY\x01\x00",8);
    f.write((const char *)(&hl),2);
    f.write(h.data(),(std::streamsize)(h.size()));
    size_t n = itemsize;
    for(size_t s : shape) n *= s;
    f.write((const char *)(data),(std::streamsize)(n));
    return (bool)(f);
}

// reads a float32 .npy file (C order)
inline bool ReadNpy(const std::string & file, std::vector<size_t> & shape, std::vector<float> & data)
{
    std::ifstream f(file,std::ios::binary);
    if(!f) return false;
    char magic[8];
    f.read(magic,8);
    if(std::string(magic,6) != "\x93NUMPY") return false;
    size_t hl = 0;
    if(magic[6] == 1) { unsigned short s; f.read((char *)(&s),2); hl = s; }
    else { unsigned int s; f.read((char *)(&s),4); hl = s; }
    std::string h(hl,' ');
    f.read(h.data(),(std::streamsize)(hl));
    if(h.find("<f4") == std::string::npos || h.find("'fortran_order': True") != std::string::npos) return false;
    size_t a = h.find('(', h.find("shape")), b = h.find(')',a);
    shape.clear();
    std::string s = h.substr(a + 1,b - a - 1), cur;
    for(char c : s + ",") { if(c == ',') { if(cur.find_first_not_of(' ') != std::string::npos) shape.push_back((size_t)(std::stoull(cur))); cur.clear(); } else cur.push_back(c); }
    size_t n = 1;
    for(size_t x : shape) n *= x;
    data.resize(n);
    f.read((char *)(data.data()),(std::streamsize)(n * 4));
    return (bool)(f);
}

// --- Python ----------------------------------------------------------------------------------------------------------

struct PythonInfo
{
    bool found = false;           // a Python with numpy and torch
    std::string program;          // the program, and its first arguments (py -3)
    std::vector<std::string> pre;
    std::string version, torch, numpy, gpu;
    bool cuda = false, mps = false;
    std::string report;           // what was tried
};

inline std::string & PythonOverride()
{
    static std::string p;
    return p;
}

inline std::string ScriptFile(const std::string & folder)
{
    return (fs::path(folder) / "fh_torch.py").string();
}

// writes the script into a folder (kept when it is there already, unless overwrite: the user may have changed it)
inline void PutScript(const std::string & folder, bool overwrite)
{
    std::error_code ec;
    fs::create_directories(fs::path(folder),ec);
    std::string f = ScriptFile(folder);
    if(!overwrite && fs::exists(fs::path(f),ec)) return;
    std::ofstream o(f,std::ios::binary);
    o << Script();
}

struct RunOut
{
    bool ok = false;
    std::vector<json> events;
    std::string text;         // the lines that are not JSON
    std::string error;
};

// runs a Python program with arguments; every JSON line is an event (also passed to on_event)
inline RunOut RunPython(const std::string & program, const std::vector<std::string> & pre, const std::vector<std::string> & args,
                        const std::function<void(const json &)> & on_event = nullptr, const std::function<bool()> & cancel = nullptr)
{
    RunOut r;
    ProcessRunner pr;
    pr.on_line = [&](const std::string & l)
    {
        if(!l.empty() && l[0] == '{')
        {
            try
            {
                json j = json::parse(l);
                r.events.push_back(j);
                if(j.value("event","") == "error") r.error = j.value("message","error");
                if(on_event) on_event(j);
                return;
            }catch(...) {}
        }
        r.text += l + "\n";
    };
    pr.cancel = cancel;
    std::vector<std::string> a = pre;
    a.insert(a.end(),args.begin(),args.end());
    ProcessResult res = pr.Run(program,a);
    r.ok = res.started && res.exit_code == 0 && r.error.empty();
    if(!res.started) r.error = res.error.empty()? "Could not start " + program : res.error;
    else if(res.killed) r.error = "Stopped";
    else if(res.exit_code != 0 && r.error.empty())
    {
        std::string t = r.text;
        if(t.size() > 1500) t = "..." + t.substr(t.size() - 1500);
        r.error = "Python stopped with code " + std::to_string(res.exit_code) + (t.empty()? std::string() : ": " + t);
    }
    return r;
}

inline std::vector<std::pair<std::string,std::vector<std::string>>> Candidates()
{
    std::vector<std::pair<std::string,std::vector<std::string>>> c;
    std::error_code ec;
    auto add = [&c](const std::string & p, std::vector<std::string> pre = {}) { for(auto & x : c) if(x.first == p && x.second == pre) return; c.push_back({p,pre}); };
    if(!PythonOverride().empty()) add(PythonOverride());
    if(const char * e = std::getenv("FH_PYTHON")) add(e);
    if(const char * e = std::getenv("CONDA_PREFIX"))
    {
#if defined(_WIN32)
        add((fs::path(e) / "python.exe").string());
#else
        add((fs::path(e) / "bin" / "python").string());
#endif
    }
    if(const char * e = std::getenv("VIRTUAL_ENV"))
    {
#if defined(_WIN32)
        add((fs::path(e) / "Scripts" / "python.exe").string());
#else
        add((fs::path(e) / "bin" / "python").string());
#endif
    }
    std::vector<fs::path> roots;
#if defined(_WIN32)
    add("py",{"-3"});
    add("python");
    add("python3");
    const char * home = std::getenv("USERPROFILE");
    const char * local = std::getenv("LOCALAPPDATA");
    const char * pdata = std::getenv("ProgramData");
    if(local)
    {
        fs::path p = fs::path(local) / "Programs" / "Python";
        if(fs::is_directory(p,ec)) for(auto & d : fs::directory_iterator(p,ec)) add((d.path() / "python.exe").string());
    }
    for(const char * base : {home,local,pdata})
    {
        if(!base) continue;
        for(const char * n : {"miniconda3","anaconda3","miniforge3","mambaforge","Miniconda3","Anaconda3"}) roots.push_back(fs::path(base) / n);
    }
    for(const fs::path & r : roots)
    {
        add((r / "python.exe").string());
        fs::path envs = r / "envs";
        if(fs::is_directory(envs,ec)) for(auto & d : fs::directory_iterator(envs,ec)) add((d.path() / "python.exe").string());
    }
    if(home) for(const char * v : {".venv","venv","torch"}) add((fs::path(home) / v / "Scripts" / "python.exe").string());
#else
    add("python3");
    add("python");
    const char * home = std::getenv("HOME");
    if(home) for(const char * n : {"miniconda3","anaconda3","miniforge3","mambaforge",".conda"}) roots.push_back(fs::path(home) / n);
    for(const char * n : {"/opt/conda","/opt/miniconda3","/opt/anaconda3","/opt/homebrew/Caskroom/miniforge/base"}) roots.push_back(n);
    for(const fs::path & r : roots)
    {
        add((r / "bin" / "python").string());
        fs::path envs = r / "envs";
        if(fs::is_directory(envs,ec)) for(auto & d : fs::directory_iterator(envs,ec)) add((d.path() / "bin" / "python").string());
    }
    if(home) for(const char * v : {".venv","venv","torch"}) add((fs::path(home) / v / "bin" / "python").string());
    for(const char * p : {"/opt/homebrew/bin/python3","/usr/local/bin/python3","/usr/bin/python3"}) add(p);
#endif
    return c;
}

// finds Python with PyTorch (once; again when force)
inline PythonInfo & Python(bool force = false)
{
    static PythonInfo info;
    static bool done = false;
    static std::chrono::steady_clock::time_point last;
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    //(found: kept; not found: looked for again after 5 seconds, so a Python or PyTorch installed while the program runs
    //is found without a restart)
    auto now = std::chrono::steady_clock::now();
    if(done && !force && (info.found || now - last < std::chrono::seconds(5))) return info;
    done = true;
    last = now;
    info = PythonInfo();
    std::error_code ec;
    fs::path tmp = fs::temp_directory_path(ec) / "fasthazard" / "torch";
    PutScript(tmp.string(),true);
    std::string script = ScriptFile(tmp.string());
    std::ostringstream rep;
    PythonInfo first_numpy;
    for(const auto & c : Candidates())
    {
        //(paths that do not exist are skipped quickly; names are searched on the path)
        if(c.first.find('/') != std::string::npos || c.first.find('\\') != std::string::npos)
        {
            if(!fs::exists(fs::path(c.first),ec)) continue;
        }
        RunOut r = RunPython(c.first,c.second,{script,"info"});
        if(r.events.empty()) { rep << c.first << ": not found\n"; continue; }
        const json & j = r.events.back();
        PythonInfo p;
        p.program = c.first;
        p.pre = c.second;
        p.version = j.value("python","");
        p.numpy = j["numpy"].is_string()? j["numpy"].get<std::string>() : "";
        p.torch = j["torch"].is_string()? j["torch"].get<std::string>() : "";
        p.cuda = j.value("cuda",false);
        p.mps = j.value("mps",false);
        p.gpu = j.value("gpu","");
        std::string exe = j.value("executable",c.first);
        rep << exe << ": Python " << p.version << (p.numpy.empty()? ", no numpy" : ", numpy " + p.numpy) << (p.torch.empty()? ", no PyTorch" : ", PyTorch " + p.torch) << "\n";
        if(!p.torch.empty() && !p.numpy.empty())
        {
            p.found = true;
            p.program = exe.empty()? c.first : exe;
            if(!exe.empty()) p.pre.clear();
            info = p;
            break;
        }
        if(first_numpy.program.empty()) first_numpy = p;
    }
    info.report = rep.str();
    return info;
}

inline std::string Describe(const PythonInfo & p)
{
    if(!p.found)
    {
        return "No Python with PyTorch was found. Install PyTorch (https://pytorch.org, for example pip install torch numpy) in a Python of "
               "your own, or point to it with TorchSetPython(path) or the variable FH_PYTHON.\nTried:\n" + p.report;
    }
    std::string dev = p.cuda? "CUDA GPU " + p.gpu : (p.mps? std::string("Apple GPU (MPS)") : std::string("CPU"));
    return "Python " + p.version + " (" + p.program + "), PyTorch " + p.torch + ", numpy " + p.numpy + ", device: " + dev;
}

inline bool Need(std::string & err)
{
    PythonInfo & p = Python();
    if(!p.found) { err = Describe(p); return false; }
    return true;
}

// --- datasets of patches ----------------------------------------------------------------------------------------------

inline std::string Dataset(const std::vector<const GeoMapf *> & pred, const GeoMapf * labels, const std::string & folder, const std::map<std::string,std::string> & o,
                           const std::vector<std::string> & names, std::string & err)
{
    int P = (int)(fhml::OptNum(o,"patch",256));
    int stride = (int)(fhml::OptNum(o,"stride",P / 2));
    double minfrac = fhml::OptNum(o,"min_labels",0.01);
    double valfrac = fhml::OptNum(o,"validation",0.2);
    int H = labels->nrRows(), W = labels->nrCols();
    if(H < P || W < P) P = std::max(16,std::min(H,W) / 16 * 16);
    stride = std::max(1,std::min(stride,P));
    size_t C = pred.size();
    //(statistics of the predictors and the labels)
    std::vector<double> mean(C,0.0), sd(C,0.0);
    std::vector<double> cnt(C,0.0);
    for(size_t k = 0; k < C; k++)
    {
        double s = 0, ss = 0, n = 0;
        for(int r = 0; r < H; r++) for(int c = 0; c < W; c++) { float v = pred[k]->data[r][c]; if(!pcr::isMV(v)) { s += v; ss += (double)(v) * v; n++; } }
        mean[k] = n > 0? s / n : 0.0;
        sd[k] = n > 0? std::sqrt(std::max(0.0,ss / n - mean[k] * mean[k])) : 1.0;
        if(sd[k] < 1e-12) sd[k] = 1.0;
    }
    std::vector<float> ys;
    for(int r = 0; r < H; r++) for(int c = 0; c < W; c++) if(!pcr::isMV(labels->data[r][c])) ys.push_back(labels->data[r][c]);
    if(ys.empty()) { err = "The labels have no values"; return ""; }
    std::string ts = o.count("task")? o.at("task") : "auto";
    fhml::Task task = ts == "auto"? fhml::GuessTask(ys) : fhml::TaskFrom(ts);
    std::vector<double> classes;
    if(task == fhml::Task::Classes)
    {
        std::vector<double> u(ys.begin(),ys.end());
        std::sort(u.begin(),u.end());
        u.erase(std::unique(u.begin(),u.end()),u.end());
        classes = u;
    }
    double ym = 0, ysd = 1;
    if(task == fhml::Task::Regression)
    {
        for(float v : ys) ym += v;
        ym /= ys.size();
        double s = 0; for(float v : ys) s += (v - ym) * (v - ym);
        ysd = std::sqrt(s / ys.size());
        if(ysd < 1e-12) ysd = 1;
    }
    //the patches: every stride, with enough labels; the validation patches are blocks of 4 x 4 patch positions
    std::vector<std::pair<int,int>> pos;
    for(int r = 0; r + P <= H; r += stride) for(int c = 0; c + P <= W; c += stride)
    {
        size_t nl = 0;
        for(int a = 0; a < P; a += 4) for(int b = 0; b < P; b += 4) if(!pcr::isMV(labels->data[r + a][c + b])) nl++;
        if((double)(nl) / ((P / 4.0) * (P / 4.0)) >= minfrac) pos.push_back({r,c});
    }
    if(pos.empty()) { err = "No patches with enough labels (patch=" + std::to_string(P) + ", min_labels=" + std::to_string(minfrac) + ")"; return ""; }
    std::mt19937 rng((unsigned)(fhml::OptNum(o,"seed",1)));
    std::map<std::pair<int,int>,bool> vblock;
    int bsz = 4 * stride;
    std::uniform_real_distribution<double> U(0,1);
    std::vector<std::pair<int,int>> tr, va;
    for(auto & p : pos)
    {
        std::pair<int,int> b = {p.first / bsz,p.second / bsz};
        if(!vblock.count(b)) vblock[b] = U(rng) < valfrac;
        (vblock[b]? va : tr).push_back(p);
    }
    if(tr.empty()) { tr = va; va.clear(); }
    auto write = [&](const std::vector<std::pair<int,int>> & ps, const std::string & name) -> bool
    {
        if(ps.empty()) return true;
        std::vector<float> X(ps.size() * C * (size_t)(P) * (size_t)(P));
        std::vector<float> Y(ps.size() * (size_t)(P) * (size_t)(P));
        for(size_t i = 0; i < ps.size(); i++)
        {
            for(size_t k = 0; k < C; k++) for(int a = 0; a < P; a++) for(int b = 0; b < P; b++)
            {
                float v = pred[k]->data[ps[i].first + a][ps[i].second + b];
                X[((i * C + k) * (size_t)(P) + (size_t)(a)) * (size_t)(P) + (size_t)(b)] = pcr::isMV(v)? std::numeric_limits<float>::quiet_NaN() : v;
            }
            for(int a = 0; a < P; a++) for(int b = 0; b < P; b++)
            {
                float v = labels->data[ps[i].first + a][ps[i].second + b];
                float y = std::numeric_limits<float>::quiet_NaN();
                if(!pcr::isMV(v)) y = task == fhml::Task::Classes? (float)(std::lower_bound(classes.begin(),classes.end(),(double)(v)) - classes.begin()) : v;
                Y[(i * (size_t)(P) + (size_t)(a)) * (size_t)(P) + (size_t)(b)] = y;
            }
        }
        return WriteNpy((fs::path(folder) / (name + "_x.npy")).string(),{ps.size(),C,(size_t)(P),(size_t)(P)},X.data(),"<f4",4) &&
               WriteNpy((fs::path(folder) / (name + "_y.npy")).string(),{ps.size(),(size_t)(P),(size_t)(P)},Y.data(),"<f4",4);
    };
    std::error_code ec;
    fs::create_directories(fs::path(folder),ec);
    fs::remove(fs::path(folder) / "val_x.npy",ec);
    fs::remove(fs::path(folder) / "val_y.npy",ec);
    if(!write(tr,"train") || !write(va,"val")) { err = "Could not write the patches into " + folder; return ""; }
    json meta = {{"task",fhml::TaskName(task)},{"nclasses",(int)(classes.size())},{"classes",classes},{"features",names},{"mean",mean},{"sd",sd},
                 {"ymean",ym},{"ysd",ysd},{"patch",P},{"cellsize",pred[0]->cellSizeX()}};
    std::ofstream(fs::path(folder) / "dataset.json") << meta.dump(1);
    PutScript(folder,o.count("script") && o.at("script") == "overwrite");
    std::ostringstream rep;
    rep << "Dataset in " << folder << ": " << tr.size() << " training and " << va.size() << " validation patches of " << P << " x " << P << " cells, "
        << C << " predictors, " << fhml::TaskName(task) << (classes.empty()? std::string() : " (" + std::to_string(classes.size()) + " classes)");
    return rep.str();
}

inline json TrainConfig(const std::map<std::string,std::string> & o)
{
    json c = json::object();
    for(const auto & kv : o)
    {
        char * e = nullptr;
        double v = std::strtod(kv.second.c_str(),&e);
        if(e != kv.second.c_str() && *e == 0) { if(std::floor(v) == v && std::fabs(v) < 1e9) c[kv.first] = (long long)(v); else c[kv.first] = v; }
        else if(kv.second == "true" || kv.second == "false") c[kv.first] = kv.second == "true";
        else c[kv.first] = kv.second;
    }
    return c;
}

inline std::string Train(const std::string & folder, const std::map<std::string,std::string> & o, std::string & err,
                         const std::function<void(double,const std::string &)> & progress, const std::function<bool()> & cancel, const std::string & command = "train")
{
    if(!Need(err)) return "";
    std::error_code ec;
    if(!fs::exists(fs::path(folder) / (command == "train"? "dataset.json" : "graph.json"),ec)) { err = "No dataset in " + folder + (command == "train"? " (TorchDataset first)" : " (TorchGraphFromLines first)"); return ""; }
    PutScript(folder,false);
    std::ofstream(fs::path(folder) / "train.json") << TrainConfig(o).dump(1);
    PythonInfo & p = Python();
    std::string last;
    RunOut r = RunPython(p.program,p.pre,{ScriptFile(folder),command,folder},[&](const json & j)
    {
        std::string ev = j.value("event","");
        if(ev == "epoch")
        {
            int e = j.value("epoch",0), n = std::max(1,j.value("epochs",1));
            char b[256];
            double vl = j["val_loss"].is_number()? j["val_loss"].get<double>() : std::nan("");
            double vs = j.contains("val_score") && j["val_score"].is_number()? j["val_score"].get<double>() : std::nan("");
            std::snprintf(b,sizeof(b),"epoch %d of %d: loss %.4g, validation loss %.4g%s",e,n,j.value("loss",0.0),vl,std::isfinite(vs)? (", score " + std::to_string(vs)).c_str() : "");
            last = b;
            if(progress) progress((double)(e) / n,b);
        }else if(ev == "start")
        {
            last = "training on " + j.value("device",std::string("?")) + ": " + std::to_string(j.value("samples",0)) + " patches, " + std::to_string(j.value("parameters",0)) + " parameters";
            if(progress) progress(0.0,last);
        }
    },cancel);
    if(!r.ok) { err = r.error; return ""; }
    return "Trained (" + Describe(p) + ")\n" + last + "\nThe model: " + (fs::path(folder) / (command == "train"? "model.pt" : "graph_model.pt")).string();
}

// predicts for maps (channels x rows x cols) through Python; out: K x rows x cols
inline bool PredictArray(const std::string & folder, const std::vector<const GeoMapf *> & pred, const std::map<std::string,std::string> & o,
                         std::vector<size_t> & shape, std::vector<float> & out, std::string & err)
{
    if(!Need(err)) return false;
    std::error_code ec;
    if(!fs::exists(fs::path(folder) / "model.pt",ec)) { err = "No model in " + folder + " (TorchTrain first)"; return false; }
    int H = pred[0]->nrRows(), W = pred[0]->nrCols();
    std::vector<float> X(pred.size() * (size_t)(H) * (size_t)(W));
    for(size_t k = 0; k < pred.size(); k++) for(int r = 0; r < H; r++) for(int c = 0; c < W; c++)
    {
        float v = pred[k]->data[r][c];
        X[(k * (size_t)(H) + (size_t)(r)) * (size_t)(W) + (size_t)(c)] = pcr::isMV(v)? std::numeric_limits<float>::quiet_NaN() : v;
    }
    static std::atomic<int> counter{0};
    int id = counter++;
    fs::path tmp = fs::temp_directory_path(ec) / "fasthazard" / "torch";
    fs::create_directories(tmp,ec);
    std::string fin = (tmp / ("in_" + std::to_string(id) + ".npy")).string(), fout = (tmp / ("out_" + std::to_string(id) + ".npy")).string();
    WriteNpy(fin,{pred.size(),(size_t)(H),(size_t)(W)},X.data(),"<f4",4);
    std::ofstream(fs::path(folder) / "predict.json") << TrainConfig(o).dump(1);
    PutScript(folder,false);
    PythonInfo & p = Python();
    RunOut r = RunPython(p.program,p.pre,{ScriptFile(folder),"predict",folder,fin,fout},nullptr,[](){ return fhpar::StopRequested(); });
    bool ok = r.ok && ReadNpy(fout,shape,out);
    if(!ok) err = r.error.empty()? std::string("Could not read the prediction") : r.error;
    fs::remove(fin,ec);
    fs::remove(fout,ec);
    return ok;
}

// the map of a prediction: probability (binary), class (classes) or the probability of class cls, the value
inline GeoMapf * PredictMap(const std::string & folder, const std::vector<const GeoMapf *> & pred, const std::map<std::string,std::string> & o, std::string & err)
{
    std::vector<size_t> shape;
    std::vector<float> out;
    if(!PredictArray(folder,pred,o,shape,out,err)) return nullptr;
    json meta;
    try { meta = json::parse(std::ifstream(fs::path(folder) / "dataset.json")); } catch(...) {}
    std::string task = meta.value("task","regression");
    std::vector<double> classes = meta.contains("classes")? meta["classes"].get<std::vector<double>>() : std::vector<double>();
    int H = pred[0]->nrRows(), W = pred[0]->nrCols();
    size_t K = shape.empty()? 1 : shape[0];
    if(shape.size() != 3 || shape[1] != (size_t)(H) || shape[2] != (size_t)(W)) { err = "The prediction has another size"; return nullptr; }
    std::string output = o.count("output")? o.at("output") : "";
    int cls = o.count("class")? std::atoi(o.at("class").c_str()) : 0;
    GeoMapf * m = pred[0]->GetCopy();
    for(int r = 0; r < H; r++) for(int c = 0; c < W; c++)
    {
        auto at = [&](size_t k){ return out[(k * (size_t)(H) + (size_t)(r)) * (size_t)(W) + (size_t)(c)]; };
        float v = at(0);
        if(task == "classes")
        {
            if(output == "probability") v = at((size_t)(std::clamp(cls,0,(int)(K) - 1)));
            else
            {
                size_t best = 0;
                for(size_t k = 1; k < K; k++) if(at(k) > at(best)) best = k;
                v = std::isnan(at(0))? std::numeric_limits<float>::quiet_NaN() : (float)(best < classes.size()? classes[best] : best);
            }
        }else if(task == "binary" && output == "class" && !std::isnan(v)) v = v > 0.5f? 1.0f : 0.0f;
        if(std::isfinite(v)) m->data[r][c] = v; else pcr::setMV(m->data[r][c]);
    }
    return m;
}

// --- graphs from line networks ---------------------------------------------------------------------------------------

inline std::string GraphFromLines(ShapeFile * lines, const std::vector<const GeoMapf *> & maps, const std::vector<std::string> & names, const std::string & folder,
                                  const std::string & attribute, const std::map<std::string,std::string> & o, std::string & err)
{
    if(lines == nullptr || maps.empty()) { err = "Give lines and maps"; return ""; }
    ShapeFile * w = lines;
    bool warped = false;
    const GeoMapf * ref = maps[0];
    if(!lines->GetProjection().IsGeneric() && lines->GetProjection().IsValid() && !lines->GetProjection().IsEqualTo(GeoProjection::FromString(ref->projectionstring())))
    {
        w = VectorWarp(lines,GeoProjection::GetFromWKT(ref->projectionstring()));
        warped = true;
    }
    double tol = fhml::OptNum(o,"snap",std::fabs(ref->cellSizeX()) * 0.5);
    std::map<std::pair<long long,long long>,int> index;
    std::vector<std::pair<double,double>> xy;
    std::vector<double> lab;
    std::vector<std::pair<long long,long long>> edges;
    auto node = [&](double x, double y, double l) -> int
    {
        std::pair<long long,long long> k = {(long long)(std::llround(x / tol)),(long long)(std::llround(y / tol))};
        auto it = index.find(k);
        if(it != index.end())
        {
            if(std::isfinite(l)) lab[(size_t)(it->second)] = l;
            return it->second;
        }
        int id = (int)(xy.size());
        index[k] = id;
        xy.push_back({x,y});
        lab.push_back(l);
        return id;
    };
    for(int li = 0; li < w->GetLayerCount(); li++)
    {
        ShapeLayer * lay = w->GetLayer(li);
        int ai = attribute.empty()? -1 : lay->GetAttributeIndex(attribute);
        for(int fi = 0; fi < lay->GetFeatureCount(); fi++)
        {
            Feature * f = lay->GetFeature(fi);
            double l = std::numeric_limits<double>::quiet_NaN();
            if(ai >= 0)
            {
                std::string v = lay->GetAttributeValue(ai,fi);
                char * e = nullptr;
                double d = std::strtod(v.c_str(),&e);
                if(e != v.c_str()) l = d;
            }
            auto add_line = [&](LSMLine * ln)
            {
                int n = ln->GetVertexCount();
                double * v = ln->GetVertexData();
                int prev = -1;
                for(int i = 0; i < n; i++)
                {
                    int id = node(v[2 * i],v[2 * i + 1],l);
                    if(prev >= 0 && prev != id) edges.push_back({prev,id});
                    prev = id;
                }
            };
            for(int si = 0; si < f->GetShapeCount(); si++)
            {
                LSMShape * sh = f->GetShape(si);
                if(sh->GetType() == FH_SHAPE_LINE) add_line((LSMLine *)(sh));
                else if(sh->GetType() == FH_SHAPE_MULTILINE) { LSMMultiLine * ml = (LSMMultiLine *)(sh); for(int k = 0; k < ml->GetLineCount(); k++) add_line(ml->GetLine(k)); }
            }
        }
    }
    if(warped) { w->Destroy(); delete w; }
    if(xy.empty()) { err = "No lines"; return ""; }
    bool coords = !(o.count("coordinates") && o.at("coordinates") == "false");
    size_t F = maps.size() + (coords? 2 : 0);
    std::vector<float> X(xy.size() * F, std::numeric_limits<float>::quiet_NaN());
    for(size_t i = 0; i < xy.size(); i++)
    {
        for(size_t k = 0; k < maps.size(); k++)
        {
            const GeoMapf * m = maps[k];
            int c = (int)(std::floor((xy[i].first - m->west()) / m->cellSizeX()));
            int r = (int)(std::floor((xy[i].second - m->north()) / m->cellSizeY()));
            if(r >= 0 && c >= 0 && r < m->nrRows() && c < m->nrCols() && !pcr::isMV(m->data[r][c])) X[i * F + k] = m->data[r][c];
        }
        if(coords) { X[i * F + maps.size()] = (float)(xy[i].first); X[i * F + maps.size() + 1] = (float)(xy[i].second); }
    }
    std::vector<float> Y(lab.begin(),lab.end());
    std::vector<long long> E;
    for(auto & e : edges) { E.push_back(e.first); E.push_back(e.second); }
    std::vector<float> known;
    for(double v : lab) if(std::isfinite(v)) known.push_back((float)(v));
    std::string ts = o.count("task")? o.at("task") : "auto";
    fhml::Task task = known.empty()? fhml::Task::Regression : (ts == "auto"? fhml::GuessTask(known) : fhml::TaskFrom(ts));
    std::vector<double> classes;
    if(task == fhml::Task::Classes)
    {
        classes.assign(known.begin(),known.end());
        std::sort(classes.begin(),classes.end());
        classes.erase(std::unique(classes.begin(),classes.end()),classes.end());
        for(float & y : Y) if(std::isfinite(y)) y = (float)(std::lower_bound(classes.begin(),classes.end(),(double)(y)) - classes.begin());
    }
    std::error_code ec;
    fs::create_directories(fs::path(folder),ec);
    std::vector<std::string> fn = names;
    if(coords) { fn.push_back("x"); fn.push_back("y"); }
    WriteNpy((fs::path(folder) / "nodes_x.npy").string(),{xy.size(),F},X.data(),"<f4",4);
    WriteNpy((fs::path(folder) / "nodes_y.npy").string(),{xy.size()},Y.data(),"<f4",4);
    WriteNpy((fs::path(folder) / "edges.npy").string(),{edges.size(),2},E.data(),"<i8",8);
    json xyj = json::array();
    for(auto & p : xy) xyj.push_back({p.first,p.second});
    json meta = {{"task",fhml::TaskName(task)},{"nclasses",(int)(classes.size())},{"classes",classes},{"features",fn},{"nodes",xy.size()},{"edges",edges.size()},
                 {"labelled",known.size()},{"xy",xyj},{"crs",ref->projectionstring()}};
    std::ofstream(fs::path(folder) / "graph.json") << meta.dump();
    PutScript(folder,false);
    return "Graph in " + folder + ": " + std::to_string(xy.size()) + " nodes (" + std::to_string(known.size()) + " with a label), " + std::to_string(edges.size()) + " edges, " + std::to_string(F) + " features";
}

} // namespace fhtorch

// --- script functions and tools ----------------------------------------------------------------------------------------

namespace fhtorchapi
{

inline std::vector<const GeoMapf *> MapsOf(const CScriptArray * a)
{
    std::vector<const GeoMapf *> v;
    if(a) for(asUINT i = 0; i < a->GetSize(); i++) v.push_back(*(const GeoMapf * const *)(a->At(i)));
    return v;
}

inline std::string TorchInfo() { return fhtorch::Describe(fhtorch::Python(true)); }

inline bool TorchSetPython(const std::string & path)
{
    fhtorch::PythonOverride() = path;
    return fhtorch::Python(true).found;
}

inline std::string TorchDataset(const CScriptArray * predictors, const GeoMapf & labels, const std::string & folder, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    std::vector<const GeoMapf *> p = MapsOf(predictors);
    std::string err;
    if(p.empty() || !fhmlapi::SameGrid(p,&labels,err)) { ScriptSetException("TorchDataset: " + (err.empty()? std::string("no predictors") : err)); return ""; }
    std::string r = fhtorch::Dataset(p,&labels,folder,o,fhmlapi::Names(o,p.size()),err);
    if(r.empty()) { ScriptSetException("TorchDataset: " + err); return ""; }
    AS_PRINT_STRING(r);
    return r;
}

inline std::string TorchTrain(const std::string & folder, const std::string & options)
{
    std::string err;
    auto last = std::chrono::steady_clock::now();
    std::string r = fhtorch::Train(folder,fhpar::Options(options),err,[&last](double, const std::string & s)
    {
        if(std::chrono::duration<double>(std::chrono::steady_clock::now() - last).count() > 2.0) { last = std::chrono::steady_clock::now(); AS_PRINT_STRING(s); }
    },[](){ return fhpar::StopRequested(); });
    if(r.empty()) { ScriptSetException("TorchTrain: " + err); return ""; }
    AS_PRINT_STRING(r);
    return r;
}

inline GeoMapf * TorchPredict(const std::string & folder, const CScriptArray * predictors, const std::string & options)
{
    std::vector<const GeoMapf *> p = MapsOf(predictors);
    std::string err;
    if(p.empty() || !fhmlapi::SameGrid(p,p[0],err)) { ScriptSetException("TorchPredict: " + (err.empty()? std::string("no maps") : err)); return nullptr; }
    GeoMapf * m = fhtorch::PredictMap(folder,p,fhpar::Options(options),err);
    if(m == nullptr) ScriptSetException("TorchPredict: " + err);
    return m;
}

inline std::string TorchPredictFiles(const std::string & folder, const std::string & inputs, const std::string & output, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    nlohmann::json meta;
    try { meta = nlohmann::json::parse(std::ifstream(std::filesystem::path(folder) / "dataset.json")); } catch(...) {}
    int P = meta.value("patch",256);
    if(!o.count("block")) o["block"] = "4096";
    if(!o.count("overlap")) o["overlap"] = std::to_string(P / 2);
    if(!o.count("threads")) o["threads"] = "1";
    std::string err;
    bool ok = fhpar::BlockProcess(fhpar::SplitList(inputs,';'),output,o,[&](const std::vector<GeoMapf *> & maps) -> GeoMapf *
    {
        std::vector<const GeoMapf *> p(maps.begin(),maps.end());
        std::string e;
        GeoMapf * m = fhtorch::PredictMap(folder,p,o,e);
        if(m == nullptr) AS_PRINT_STRING("TorchPredictFiles: " + e);
        return m;
    },err);
    if(!ok) { ScriptSetException("TorchPredictFiles: " + err); return ""; }
    return output;
}

inline std::string TorchGraphFromLines(ShapeFile & lines, const CScriptArray * maps, const std::string & folder, const std::string & attribute, const std::string & options)
{
    std::map<std::string,std::string> o = fhpar::Options(options);
    std::vector<const GeoMapf *> p = MapsOf(maps);
    std::string err;
    std::string r = fhtorch::GraphFromLines(&lines,p,fhmlapi::Names(o,p.size()),folder,attribute,o,err);
    if(r.empty()) { ScriptSetException("TorchGraphFromLines: " + err); return ""; }
    AS_PRINT_STRING(r);
    return r;
}

inline std::string TorchGraphTrain(const std::string & folder, const std::string & options)
{
    std::string err;
    std::string r = fhtorch::Train(folder,fhpar::Options(options),err,nullptr,[](){ return fhpar::StopRequested(); },"graph-train");
    if(r.empty()) { ScriptSetException("TorchGraphTrain: " + err); return ""; }
    AS_PRINT_STRING(r);
    return r;
}

inline CScriptArray * TorchGraphPredict(const std::string & folder)
{
    std::string err;
    if(!fhtorch::Need(err)) { ScriptSetException("TorchGraphPredict: " + err); return fhpar::DoubleArray({}); }
    std::error_code ec;
    std::string fout = (std::filesystem::path(folder) / "graph_prediction.npy").string();
    fhtorch::PythonInfo & p = fhtorch::Python();
    fhtorch::RunOut r = fhtorch::RunPython(p.program,p.pre,{fhtorch::ScriptFile(folder),"graph-predict",folder,fout});
    std::vector<size_t> shape;
    std::vector<float> v;
    if(!r.ok || !fhtorch::ReadNpy(fout,shape,v)) { ScriptSetException("TorchGraphPredict: " + (r.error.empty()? std::string("no prediction") : r.error)); return fhpar::DoubleArray({}); }
    return fhpar::DoubleArray(std::vector<double>(v.begin(),v.end()));
}

} // namespace fhtorchapi

// (defined in fhtorch.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterTorchTools();

inline void FHRegisterTorchScripting(const FHScriptReg & reg)
{
    using namespace fhtorchapi;
    reg("string TorchInfo()",FH_SCRIPT_PTR_FUNCTION(TorchInfo),"Deep learning","The Python and PyTorch that are used (searched again): the version, the device (CUDA, MPS or CPU), or what was tried.");
    reg("bool TorchSetPython(const string &in python)",FH_SCRIPT_PTR_FUNCTION(TorchSetPython),"Deep learning","Uses this Python (the program, for example C:/miniconda3/envs/torch/python.exe); true when it has PyTorch.");
    reg("string TorchDataset(const array<Map@> &in predictors, const Map &in labels, const string &in folder, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TorchDataset),"Deep learning","Cuts patches of predictor maps and labels (missing: no label) into a folder (.npy, dataset.json, fh_torch.py) with a spatial validation split. options: patch=256, stride=128, min_labels=0.01, validation=0.2, task=auto|binary|classes|regression|count, names=a,b,c, seed.");
    reg("string TorchTrain(const string &in folder, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TorchTrain),"Deep learning","Trains on a dataset with PyTorch: options arch=unet|resunet|fcn|pixel (or your own in fh_torch.py), epochs=50, batch=16, rate=0.001, base=32, depth=4, dropout, augment=true, device=auto|cuda|mps|cpu, seed. The best model (validation loss) is model.pt in the folder.");
    reg("Map@+ TorchPredict(const string &in folder, const array<Map@> &in predictors, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TorchPredict),"Deep learning","A map from a trained model: tiles of the patch size, overlapping (overlap=patch/4) and blended; output=probability with class=k for the probability of a class; device, batch.");
    reg("string TorchPredictFiles(const string &in folder, const string &in inputs, const string &in output, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TorchPredictFiles),"Deep learning","Predicts for rasters of any size (files separated by ;) block by block (block=4096, overlap=patch/2) into a GeoTIFF/COG.");
    reg("string TorchGraphFromLines(const Shapes &in lines, const array<Map@> &in maps, const string &in folder, const string &in attribute = \"\", const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TorchGraphFromLines),"Deep learning","A graph of a line network (rivers, roads, pipes): the vertices are nodes (joined within snap= distance) with the values of the maps (and x, y) as features, the segments edges; the attribute of a line is the label of its nodes.");
    reg("string TorchGraphTrain(const string &in folder, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(TorchGraphTrain),"Deep learning","Trains a graph convolutional network on a graph (TorchGraphFromLines): options epochs=200, base=64, depth=3, rate=0.01, validation=0.2.");
    reg("array<double>@ TorchGraphPredict(const string &in folder)",FH_SCRIPT_PTR_FUNCTION(TorchGraphPredict),"Deep learning","The prediction of the graph network for every node (in the order of the nodes of graph.json).");
}

#endif // FHTORCH_H
