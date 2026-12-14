#ifndef FHONNX_H
#define FHONNX_H

/*
 * Models of machine learning as ONNX files (.onnx), the open format that PyTorch, TensorFlow, Keras, scikit-learn and
 * most other tools export to. They run with onnxruntime in a Python of your own (pip install onnxruntime numpy), as a
 * separate process: nothing is linked into the program, the same Python is found as for PyTorch (TorchSetPython or
 * the variable FH_PYTHON, then python3, python, py, conda and virtual environments).
 *
 * What a model needs (the number and order of its bands, how values are scaled, the size of its tiles, the size of
 * its cells, what comes out) is read, in this order, from:
 *   1. the model itself: the shape of its input and output (fixed or free tile sizes, the number of bands), and the
 *      metadata of the model: the keys of the Deepness plugin of QGIS (model_type, class_names, resolution in cm per
 *      cell, tiles_size, tiles_overlap in %, standardization_mean, standardization_std, seg_thresh,
 *      reg_output_scaling), or a key fasthazard with the options below as JSON
 *   2. a description next to it: <model>.json (or <model>.mlm.json), a STAC item with the Machine Learning Model
 *      extension (mlm:input with bands, input shape, dim_order, value_scaling or norm_type/statistics; mlm:output with
 *      classification:classes; mlm:tasks; gsd) and fasthazard:<option> for the rest; OnnxCard writes one to fill in
 *   3. the options of the script or the tool: task=, bands=, band_names=, tile=, overlap=, batch=, layout=, scale=,
 *      offset=, mean=, std=, resolution= (m), sr_scale=, classes=, activation=, threshold=, out_scale=, device=,
 *      output=, resolution_check=
 * OnnxInspect (and the tool Inspect ONNX model) tells all of it in words, with where every setting comes from, and
 * OnnxCheck tells what is wrong with a set of maps before a model runs.
 *
 * Values given to the model: v' = ((v * scale + offset) - mean) / std per band; missing cells become 0 and stay missing.
 * Maps are cut into tiles (overlapping, blended with cosine windows), so any size can be applied.
 * Tasks: classes (segmentation: a class per cell, or probabilities), scene (a class per tile: classification of
 * scenes), binary (a probability and a class by a threshold), regression (values), super_resolution (maps with
 * smaller cells: sr_scale times as many rows and columns), image (maps of the same grid).
 * Object detection (YOLO v5, v7, v8 and later): boxes as polygons with class and score (OnnxDetect).
 * Pre-built models are listed in data/models/catalog.json (name, task, sensor, bands, the range and units of values,
 * cells, tiles, scaling, classes, licence, source, training data, download link and SHA-256), extended by catalog.json
 * in the folders of models; they are downloaded on request (OnnxFetch, or a name in place of a file) into the folder
 * models next to the program (or of the user when that can not be written) and used from there.
 */

#include <string>
#include "../util/platform/fhplatform.h"
#include <vector>
#include <map>
#include <cmath>
#include <fstream>
#include <sstream>
#include <filesystem>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <nlohmann/json.hpp>
#include "fhtorch.h"
#include "fhopendata.h"
#include "fhunicode.h"
#include "fhgisanalysis.h"
#include "fhparallel.h"
#include "gdal_priv.h"
#include "cpl_vsi.h"
#include "../util/platform/executablepath.h"
#include "../common/registry/defaultfiles_models.h"
#include "fhscriptcall.h"

namespace fhonnx
{

namespace fs = std::filesystem;
using json = nlohmann::json;

// --- the program of Python ---------------------------------------------------------------------------------------------------

inline const char * Script()
{
    return
R"FHPY(# ONNX models for FastHazard with onnxruntime (written by FastHazard; you may edit it). FastHazard runs it with your
# own Python (pip install onnxruntime numpy; onnxruntime-gpu or onnxruntime-directml for a GPU):
#   python fh_onnx.py info
#   python fh_onnx.py inspect <model.onnx>
#   python fh_onnx.py run <model.onnx> <spec.json> <in.npy> <out.npy>
# Progress is printed as lines of JSON.
import sys, json, math

def log(**k):
    print(json.dumps(k), flush=True)

if len(sys.argv) > 1 and sys.argv[1] == "info":
    info = {"event": "info", "python": sys.version.split()[0], "executable": sys.executable}
    try:
        import numpy
        info["numpy"] = numpy.__version__
    except Exception:
        info["numpy"] = None
    try:
        import onnxruntime as ort
        info["onnxruntime"] = ort.__version__
        info["providers"] = ort.get_available_providers()
    except Exception:
        info["onnxruntime"] = None
    log(**info)
    sys.exit(0)

import numpy as np
import onnxruntime as ort

def session(model, spec=None):
    spec = spec or {}
    have = ort.get_available_providers()
    order = []
    if spec.get("device", "auto") in ("auto", "gpu"):
        for p in ("CUDAExecutionProvider", "DmlExecutionProvider", "CoreMLExecutionProvider"):
            if p in have:
                order.append(p)
    order.append("CPUExecutionProvider")
    so = ort.SessionOptions()
    if int(spec.get("threads", 0)) > 0:
        so.intra_op_num_threads = int(spec["threads"])
    return ort.InferenceSession(model, sess_options=so, providers=order)

def dims(shape):
    return [d if isinstance(d, int) else (str(d) if d is not None else "?") for d in shape]

def inspect(model):
    s = session(model)
    m = s.get_modelmeta()
    log(event="inspect",
        inputs=[{"name": i.name, "shape": dims(i.shape), "type": i.type} for i in s.get_inputs()],
        outputs=[{"name": o.name, "shape": dims(o.shape), "type": o.type} for o in s.get_outputs()],
        metadata=dict(m.custom_metadata_map), producer=m.producer_name, description=m.description,
        graph=m.graph_name, providers=s.get_providers())

def window(P, ov):
    r = np.ones(P, np.float32)
    if ov > 0:
        ov = min(ov, P // 2)
        t = 0.5 - 0.5 * np.cos(np.pi * (np.arange(ov) + 0.5) / ov)
        r[:ov] = t
        r[P - ov:] = t[::-1]
    return np.maximum(np.outer(r, r), 1e-3).astype(np.float32)

def per_band(v, C, default):
    a = np.array(v if v is not None else [default], np.float32).reshape(-1)
    if a.size == 1:
        a = np.repeat(a, C)
    if a.size != C:
        raise ValueError("%d values for %d bands" % (a.size, C))
    return a.reshape(-1, 1, 1)

def run(model, specf, fin, fout):
    spec = json.load(open(specf))
    s = session(model, spec)
    inp = s.get_inputs()[0]
    x = np.load(fin).astype(np.float32)          # bands x rows x cols
    C, H, W = x.shape
    valid = ~np.isnan(x).any(0)
    scale, offset = per_band(spec.get("scale"), C, 1.0), per_band(spec.get("offset"), C, 0.0)
    mean, std = per_band(spec.get("mean"), C, 0.0), per_band(spec.get("std"), C, 1.0)
    x = ((x * scale + offset) - mean) / std
    x[:, ~valid] = 0.0
    TH, TW = int(spec["tile_h"]), int(spec["tile_w"])
    ov = int(spec.get("overlap", 0))
    nhwc = spec.get("layout", "NCHW") == "NHWC"
    bs = max(1, int(spec.get("batch", 1)))
    dtype = {"tensor(float16)": np.float16, "tensor(double)": np.float64, "tensor(uint8)": np.uint8}.get(inp.type, np.float32)
    # (maps smaller than a tile are padded with the values of their edges)
    ph, pw = max(0, TH - H), max(0, TW - W)
    if ph or pw:
        x = np.pad(x, ((0, 0), (0, ph), (0, pw)), mode="edge")
    HP, WP = x.shape[1], x.shape[2]
    sh, sw = max(1, TH - 2 * ov), max(1, TW - 2 * ov)
    ys = list(range(0, HP - TH + 1, sh))
    xs = list(range(0, WP - TW + 1, sw))
    if ys[-1] + TH < HP: ys.append(HP - TH)
    if xs[-1] + TW < WP: xs.append(WP - TW)
    tiles = [(a, b) for a in ys for b in xs]
    act = spec.get("activation", "none")
    k_out = int(spec.get("output_index", 0))
    if spec.get("task") == "detection":
        detect(s, inp, x, tiles, TH, TW, H, W, bs, nhwc, dtype, k_out, spec, fout)
        return
    acc = wsum = wt = None
    S = 1
    log(event="tiles", done=0, total=len(tiles))
    for i in range(0, len(tiles), bs):
        batch = tiles[i:i + bs]
        arr = np.stack([x[:, a:a + TH, b:b + TW] for (a, b) in batch])
        if nhwc:
            arr = arr.transpose(0, 2, 3, 1)
        if dtype == np.uint8:
            arr = np.clip(np.rint(arr), 0, 255)
        o = s.run(None, {inp.name: arr.astype(dtype)})[k_out].astype(np.float32)
        if o.ndim == 4 and nhwc and spec.get("out_layout", "") != "NCHW":
            o = o.transpose(0, 3, 1, 2)
        if o.ndim == 3:
            o = o[:, None]
        if o.ndim == 2:
            # (a class or value per tile: given to all cells of the tile)
            o = np.repeat(np.repeat(o[:, :, None, None], TH, 2), TW, 3)
        if o.ndim != 4:
            raise ValueError("The output has %d dimensions (2, 3 or 4 are understood)" % o.ndim)
        if acc is None:
            S = int(round(o.shape[2] / TH))
            if S < 1 or o.shape[2] != TH * S or o.shape[3] != TW * S:
                raise ValueError("The output tile is %d x %d for an input tile of %d x %d (the same, or a whole multiple for super resolution)" % (o.shape[2], o.shape[3], TH, TW))
            K = o.shape[1]
            acc = np.zeros((K, HP * S, WP * S), np.float32)
            wsum = np.zeros((HP * S, WP * S), np.float32)
            wt = window(TH * S, ov * S) if TH == TW else np.outer(window(TH * S, ov * S)[:, TH * S // 2], window(TW * S, ov * S)[TW * S // 2])
            log(event="output", channels=int(K), scale=int(S))
        if act == "softmax":
            o = np.exp(o - o.max(1, keepdims=True))
            o = o / o.sum(1, keepdims=True)
        elif act == "sigmoid":
            o = 1.0 / (1.0 + np.exp(-o))
        for j, (a, b) in enumerate(batch):
            acc[:, a * S:(a + TH) * S, b * S:(b + TW) * S] += o[j] * wt
            wsum[a * S:(a + TH) * S, b * S:(b + TW) * S] += wt
        log(event="tiles", done=min(len(tiles), i + bs), total=len(tiles))
    out = acc / np.maximum(wsum, 1e-6)
    out = out[:, :H * S, :W * S]
    if spec.get("denormalize", False) and out.shape[0] == C:
        # (an image comes out in the scaled values of the input: back to the values of the maps)
        out = ((out * std + mean) - offset) / scale
    out = out * float(spec.get("out_scale", 1.0)) + float(spec.get("out_offset", 0.0))
    v = np.repeat(np.repeat(valid, S, 0), S, 1) if S > 1 else valid
    out[:, ~v] = np.nan
    np.save(fout, out.astype(np.float32))
    log(event="done", channels=int(out.shape[0]), scale=int(S))

def nms(b, iou):
    # boxes x0 y0 x1 y1 score class: the best of overlapping boxes of a class
    keep = []
    for c in np.unique(b[:, 5]):
        d = b[b[:, 5] == c]
        d = d[np.argsort(-d[:, 4])]
        while len(d):
            keep.append(d[0])
            if len(d) == 1:
                break
            xx0 = np.maximum(d[0, 0], d[1:, 0]); yy0 = np.maximum(d[0, 1], d[1:, 1])
            xx1 = np.minimum(d[0, 2], d[1:, 2]); yy1 = np.minimum(d[0, 3], d[1:, 3])
            inter = np.clip(xx1 - xx0, 0, None) * np.clip(yy1 - yy0, 0, None)
            area = lambda q: (q[:, 2] - q[:, 0]) * (q[:, 3] - q[:, 1])
            u = area(d[:1]) + area(d[1:]) - inter
            d = d[1:][inter / np.maximum(u, 1e-9) <= iou]
    return np.array(keep).reshape(-1, 6)

def detect(s, inp, x, tiles, TH, TW, H, W, bs, nhwc, dtype, k_out, spec, fout):
    # YOLO: rows of cx cy w h objectness classes... (v5, v7) or columns of cx cy w h classes... (v8 and later)
    conf, iou = float(spec.get("conf", 0.5)), float(spec.get("iou", 0.4))
    found = []
    for i in range(0, len(tiles), bs):
        batch = tiles[i:i + bs]
        arr = np.stack([x[:, a:a + TH, b:b + TW] for (a, b) in batch])
        if nhwc:
            arr = arr.transpose(0, 2, 3, 1)
        o = s.run(None, {inp.name: arr.astype(dtype)})[k_out].astype(np.float32)
        if o.ndim == 2:
            o = o[None]
        for j, (a, b) in enumerate(batch):
            d = o[j]
            K = int(spec.get("nclasses", 0))
            kind = spec.get("det_type", "auto")
            if kind == "auto":
                # (v5 and v7: rows of 5 + classes values; v8 and later: 4 + classes rows; else the longer side is the boxes)
                kind = "yolov5" if (K and d.shape[1] == 5 + K) else ("yolov8" if (K and d.shape[0] == 4 + K) else ("yolov8" if d.shape[0] < d.shape[1] else "yolov5"))
            if kind == "yolov8":
                d = d.T if d.shape[0] < d.shape[1] or (K and d.shape[0] == 4 + K) else d
                sc = d[:, 4:]
            else:
                sc = d[:, 5:] * d[:, 4:5] if d.shape[1] > 5 else d[:, 4:5]
            cls = sc.argmax(1)
            score = sc[np.arange(len(sc)), cls]
            m = score > conf
            if not m.any():
                continue
            q = d[m]
            cx, cy = q[:, 0] + b, q[:, 1] + a
            ok = (cx < W) & (cy < H)
            bx = np.stack([cx - q[:, 2] / 2, cy - q[:, 3] / 2, cx + q[:, 2] / 2, cy + q[:, 3] / 2, score[m], cls[m]], 1)[ok]
            found.append(bx)
        log(event="tiles", done=min(len(tiles), i + bs), total=len(tiles))
    b = nms(np.concatenate(found), iou) if found else np.zeros((0, 6))
    json.dump({"boxes": b.tolist()}, open(fout, "w"))
    log(event="done", boxes=int(len(b)))

try:
    if sys.argv[1] == "inspect":
        inspect(sys.argv[2])
    elif sys.argv[1] == "run":
        run(sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5])
    else:
        raise ValueError("unknown command " + sys.argv[1])
except Exception as e:
    log(event="error", message=str(e))
    sys.exit(1)
)FHPY";
}

inline fs::path WorkDir()
{
    std::error_code ec;
    fs::path p = fs::temp_directory_path(ec) / "fasthazard" / "onnx";
    fs::create_directories(p,ec);
    return p;
}
inline std::string ScriptFile()
{
    fs::path f = WorkDir() / "fh_onnx.py";
    std::ofstream(f,std::ios::binary) << Script();
    return f.string();
}

struct PythonInfo
{
    bool found = false;
    std::string program, version, numpy, ort;
    std::vector<std::string> pre, providers;
    std::string report;
};

// a Python with numpy and onnxruntime (the candidates of PyTorch: the same override and variables)
inline PythonInfo & Python(bool force = false)
{
    static PythonInfo info;
    static bool done = false;
    static std::chrono::steady_clock::time_point last;
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    // found: kept; not found: looked for again after 5 seconds, so onnxruntime installed while the program runs is found
    //without a restart
    auto now = std::chrono::steady_clock::now();
    if(done && !force && (info.found || now - last < std::chrono::seconds(5))) return info;
    done = true;
    last = now;
    info = PythonInfo();
    std::string script = ScriptFile();
    std::ostringstream rep;
    std::error_code ec;
    for(const auto & c : fhtorch::Candidates())
    {
        if((c.first.find('/') != std::string::npos || c.first.find('\\') != std::string::npos) && !fs::exists(fs::path(c.first),ec)) continue;
        fhtorch::RunOut r = fhtorch::RunPython(c.first,c.second,{script,"info"});
        if(r.events.empty()) { rep << c.first << ": not found\n"; continue; }
        const json & j = r.events.back();
        PythonInfo p;
        p.program = j.value("executable",c.first);
        p.version = j.value("python","");
        p.numpy = j["numpy"].is_string()? j["numpy"].get<std::string>() : "";
        p.ort = j["onnxruntime"].is_string()? j["onnxruntime"].get<std::string>() : "";
        if(j.contains("providers") && j["providers"].is_array()) for(auto & x : j["providers"]) p.providers.push_back(x.get<std::string>());
        rep << p.program << ": Python " << p.version << (p.numpy.empty()? ", no numpy" : ", numpy " + p.numpy) << (p.ort.empty()? ", no onnxruntime" : ", onnxruntime " + p.ort) << "\n";
        if(!p.numpy.empty() && !p.ort.empty())
        {
            if(p.program.empty()) { p.program = c.first; p.pre = c.second; }
            p.found = true;
            info = p;
            break;
        }
    }
    info.report = rep.str();
    return info;
}
inline std::string Describe(const PythonInfo & p)
{
    if(!p.found) return "No Python with onnxruntime was found. Install it in a Python of your own: pip install onnxruntime numpy "
                        "(onnxruntime-gpu for NVIDIA, onnxruntime-directml for other GPUs on Windows), and point to that Python with "
                        "TorchSetPython(path) or the variable FH_PYTHON when it is not on the path.\nTried:\n" + p.report;
    std::string prov;
    for(const std::string & x : p.providers) prov += (prov.empty()? "" : ", ") + x;
    return "Python " + p.version + " (" + p.program + "), onnxruntime " + p.ort + ", numpy " + p.numpy + "; providers: " + prov;
}

// --- what a model needs ------------------------------------------------------------------------------------------------------

struct ClassInfo { double value = 0; std::string name, color; };

struct Spec
{
    std::string model;                    // the file
    std::string task;                     // classes, scene, binary, regression, super_resolution, image
    std::string input_name, input_type = "tensor(float)", output_name;
    int bands = 0;                        // 0: not known
    bool bands_fixed = false;
    std::vector<std::string> band_names;
    int tile_h = 256, tile_w = 256;
    bool tile_fixed = false;
    int overlap = 32, batch = 4;
    bool batch_fixed = false;
    std::string layout = "NCHW";
    std::vector<double> scale = {1.0}, offset = {0.0}, mean = {0.0}, stdv = {1.0};
    double resolution = 0;                // metres per cell the model was made for (0: not known)
    int sr_scale = 0;                     // super resolution: rows and columns are multiplied by this
    int out_channels = 0;                 // 0: not known
    std::vector<ClassInfo> classes;
    std::string activation = "auto";
    double threshold = 0.5, out_scale = 1.0, out_offset = 0.0;
    std::string device = "auto", output = "classes";
    bool resolution_check = true;
    std::string det_type = "auto";          // yolov5 (v5, v7: with objectness) or yolov8 (v8 and later); auto: from the shape
    double conf = 0.5, iou = 0.4;           // detection: the lowest score, the overlap of boxes that are merged
    double range_lo = NAN, range_hi = NAN;  // the values the model expects (before scaling)
    std::string units, title, description, sensor, licence, source, dataset;
    std::map<std::string,std::string> from;   // where a setting comes from
    std::vector<std::string> notes;
    std::string card;                     // the description file that was read
    json inspect;
};

inline std::string Lower(std::string s) { for(char & c : s) c = (char)(std::tolower((unsigned char)(c))); return s; }
inline std::vector<double> Numbers(const std::string & t)
{
    std::vector<double> v;
    std::string x;
    for(char c : t + ",") { if(c == ',' || c == ';' || c == ' ' || c == '[' || c == ']') { if(!x.empty()) { v.push_back(std::atof(x.c_str())); x.clear(); } } else x += c; }
    return v;
}
inline std::vector<double> Numbers(const json & j)
{
    std::vector<double> v;
    // braces: without them the last else belonged to the if inside the loop, so a text was never read
    if(j.is_number())
    {
        v.push_back(j.get<double>());
    }else if(j.is_array())
    {
        for(auto & x : j) { if(x.is_number()) v.push_back(x.get<double>()); }
    }else if(j.is_string())
    {
        v = Numbers(j.get<std::string>());
    }
    return v;
}
inline std::string Join(const std::vector<double> & v)
{
    std::ostringstream o;
    for(size_t i = 0; i < v.size(); i++) o << (i? ", " : "") << v[i];
    return o.str();
}
// a value of the metadata of Deepness or of a description: JSON in a string, or the string itself
inline json Value(const std::string & s)
{
    json j = json::parse(s,nullptr,false);
    return j.is_discarded()? json(s) : j;
}
// classes from "0:water,1:urban" (or "water,urban": 0, 1, ...) or JSON ({"0":"water"}, [{value,name,color_hint}])
inline std::vector<ClassInfo> ClassesOf(const json & j)
{
    std::vector<ClassInfo> c;
    if(j.is_object()) for(auto it = j.begin(); it != j.end(); ++it) { ClassInfo k; k.value = std::atof(it.key().c_str()); k.name = it.value().is_string()? it.value().get<std::string>() : it.value().dump(); c.push_back(k); }
    else if(j.is_array()) for(size_t i = 0; i < j.size(); i++)
    {
        ClassInfo k;
        k.value = (double)(i);
        if(j[i].is_object())
        {
            k.value = j[i].value("value",(double)(i));
            k.name = j[i].value("name",j[i].value("title",std::to_string(i)));
            k.color = j[i].value("color_hint",j[i].value("color",""));
        }else k.name = j[i].is_string()? j[i].get<std::string>() : j[i].dump();
        c.push_back(k);
    }
    else if(j.is_string())
    {
        std::string t = j.get<std::string>();
        json p = json::parse(t,nullptr,false);
        if(!p.is_discarded() && !p.is_string()) return ClassesOf(p);
        int i = 0;
        for(const std::string & x : fhpar::SplitList(t))
        {
            ClassInfo k;
            size_t q = x.find_first_of(":=");
            if(q != std::string::npos) { k.value = std::atof(x.substr(0,q).c_str()); k.name = x.substr(q + 1); } else { k.value = i; k.name = x; }
            c.push_back(k);
            i++;
        }
    }
    std::sort(c.begin(),c.end(),[](const ClassInfo & a, const ClassInfo & b){ return a.value < b.value; });
    return c;
}

// one option (of a script, of the metadata fasthazard, of fasthazard:<key> in a description)
inline bool SetOption(Spec & s, const std::string & key, const json & v, const std::string & source, std::string & err)
{
    std::string k = Lower(key);
    auto text = [&]{ return v.is_string()? v.get<std::string>() : v.dump(); };
    auto num = [&]{ std::vector<double> n = Numbers(v); return n.empty()? NAN : n[0]; };
    if(k == "task")
    {
        std::string t = Lower(text());
        static const std::map<std::string,std::string> alias = {{"segmentation","classes"},{"semantic-segmentation","classes"},{"segmentor","classes"},{"classes","classes"},
            {"scene","scene"},{"scene-classification","scene"},{"classification","scene"},{"recognition","scene"},{"binary","binary"},{"regression","regression"},
            {"regressor","regression"},{"super_resolution","super_resolution"},{"super-resolution","super_resolution"},{"superresolution","super_resolution"},{"image","image"},{"detection","detection"},{"object-detection","detection"},{"detector","detection"}};
        auto it = alias.find(t);
        if(it == alias.end()) { err = "task=" + t + " is not one of classes, scene, binary, regression, super_resolution, image, detection"; return false; }
        s.task = it->second;
    }
    else if(k == "bands" && v.is_string() && v.get<std::string>().find_first_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") != std::string::npos)
    {
        // names of bands: red,green,blue or B04,B03,B02
        s.band_names.clear();
        for(const std::string & x : fhpar::SplitList(v.get<std::string>())) s.band_names.push_back(x);
        if(!s.bands_fixed) s.bands = (int)(s.band_names.size());
    }
    else if(k == "bands") { if(v.is_array()) { s.band_names.clear(); for(auto & x : v) s.band_names.push_back(x.is_string()? x.get<std::string>() : x.value("name",x.dump())); s.bands = (int)(s.band_names.size()); } else s.bands = (int)(num()); }
    else if(k == "band_names") { s.band_names.clear(); for(const std::string & x : fhpar::SplitList(text())) s.band_names.push_back(x); }
    else if(k == "tile") { if(s.tile_fixed && source != "the model" && (int)(num()) != s.tile_h) { s.notes.push_back("tile=" + text() + " is not used: the model takes tiles of " + std::to_string(s.tile_h) + " x " + std::to_string(s.tile_w) + " cells only"); return true; } s.tile_h = s.tile_w = std::max(8,(int)(num())); }
    else if(k == "overlap") s.overlap = std::max(0,(int)(num()));
    else if(k == "batch") { if(s.batch_fixed && source != "the model") return true; s.batch = std::max(1,(int)(num())); }
    else if(k == "layout") { std::string t = text(); for(char & c : t) c = (char)(std::toupper((unsigned char)(c))); if(t != "NCHW" && t != "NHWC") { err = "layout=NCHW (bands first) or NHWC (bands last)"; return false; } s.layout = t; }
    else if(k == "scale") s.scale = Numbers(v);
    else if(k == "offset") s.offset = Numbers(v);
    else if(k == "mean") s.mean = Numbers(v);
    else if(k == "std") s.stdv = Numbers(v);
    else if(k == "resolution") s.resolution = num();
    else if(k == "sr_scale") s.sr_scale = (int)(num());
    else if(k == "classes") s.classes = ClassesOf(v);
    else if(k == "activation") { std::string t = Lower(text()); if(t != "auto" && t != "softmax" && t != "sigmoid" && t != "none") { err = "activation=auto, softmax, sigmoid or none"; return false; } s.activation = t; }
    else if(k == "threshold") s.threshold = num();
    else if(k == "out_scale") s.out_scale = num();
    else if(k == "out_offset") s.out_offset = num();
    else if(k == "device") s.device = Lower(text());
    else if(k == "output") s.output = Lower(text());
    else if(k == "det_type") { std::string t = Lower(text()); if(t != "auto" && t != "yolov5" && t != "yolov8") { err = "det_type=auto, yolov5 (v5, v7) or yolov8 (v8 and later)"; return false; } s.det_type = t; }
    else if(k == "conf") s.conf = num();
    else if(k == "iou") s.iou = num();
    else if(k == "range") { std::vector<double> n = Numbers(v); if(n.size() == 2) { s.range_lo = n[0]; s.range_hi = n[1]; } }
    else if(k == "units") s.units = text();
    else if(k == "resolution_check") s.resolution_check = !(text() == "false" || text() == "0" || text() == "no");
    else if(k == "notes" || k == "licence" || k == "license" || k == "source" || k == "title" || k == "description" || k == "sensor" || k == "dataset") return true;
    else { err = "Unknown option " + key + " (task, bands, band_names, tile, overlap, batch, layout, scale, offset, mean, std, resolution, sr_scale, classes, activation, threshold, conf, iou, det_type, range, units, out_scale, out_offset, device, output, resolution_check)"; return false; }
    s.from[k == "band_names"? "bands" : k] = source;
    return true;
}

// the shapes of the model: bands, tiles, layout, the batch, what comes out
inline void FromShapes(Spec & s)
{
    const json & in = s.inspect["inputs"];
    const json & out = s.inspect["outputs"];
    if(!in.is_array() || in.empty()) return;
    s.input_name = in[0].value("name","");
    s.input_type = in[0].value("type","tensor(float)");
    if(in.size() > 1) s.notes.push_back("The model has " + std::to_string(in.size()) + " inputs; only the first (" + s.input_name + ") is given maps");
    std::vector<json> d = in[0]["shape"].get<std::vector<json>>();
    auto fixed = [](const json & x){ return x.is_number_integer() && x.get<int>() > 0; };
    if(d.size() == 4)
    {
        // bands first or last: the small fixed dimension
        bool c1 = fixed(d[1]) && d[1].get<int>() <= 64, c3 = fixed(d[3]) && d[3].get<int>() <= 64;
        if(c3 && !c1) { s.layout = "NHWC"; s.from["layout"] = "the model"; }
        int ci = s.layout == "NHWC"? 3 : 1, hi = s.layout == "NHWC"? 1 : 2, wi = s.layout == "NHWC"? 2 : 3;
        if(fixed(d[(size_t)(ci)])) { s.bands = d[(size_t)(ci)].get<int>(); s.bands_fixed = true; s.from["bands"] = "the model"; }
        if(fixed(d[(size_t)(hi)]) && fixed(d[(size_t)(wi)])) { s.tile_h = d[(size_t)(hi)].get<int>(); s.tile_w = d[(size_t)(wi)].get<int>(); s.tile_fixed = true; s.from["tile"] = "the model"; }
        if(fixed(d[0])) { s.batch = d[0].get<int>(); s.batch_fixed = true; s.from["batch"] = "the model"; }
    }
    else s.notes.push_back("The input of the model has " + std::to_string(d.size()) + " dimensions; maps need 4 (batch, bands, rows, columns)");
    if(out.is_array() && !out.empty())
    {
        s.output_name = out[0].value("name","");
        std::vector<json> o = out[0]["shape"].get<std::vector<json>>();
        if(o.size() == 2)
        {
            if(fixed(o[1])) s.out_channels = o[1].get<int>();
            s.task = s.out_channels == 1? "regression" : "scene";
            s.from["task"] = "the shape of the output";
        }
        else if(o.size() >= 3)
        {
            int ci = s.layout == "NHWC" && o.size() == 4? 3 : 1;
            if(o.size() == 4 && fixed(o[(size_t)(ci)])) s.out_channels = o[(size_t)(ci)].get<int>();
            int hi = s.layout == "NHWC"? 1 : 2;
            if(o.size() == 3) hi = 1;
            if(s.tile_fixed && fixed(o[(size_t)(hi)]) && o[(size_t)(hi)].get<int>() > s.tile_h && o[(size_t)(hi)].get<int>() % s.tile_h == 0)
            {
                s.sr_scale = o[(size_t)(hi)].get<int>() / s.tile_h;
                s.task = "super_resolution";
            }
            else if(s.out_channels > 1 && s.out_channels != s.bands) s.task = "classes";
            else if(s.out_channels == 1) s.task = "regression";
            else if(s.out_channels > 0 && s.out_channels == s.bands) s.task = "image";
            if(!s.task.empty()) s.from["task"] = "the shape of the output";
        }
    }
    if(s.input_type != "tensor(float)") s.notes.push_back("The model takes " + s.input_type + "; values are converted to it");
}

// the metadata of the model: the keys of Deepness, or fasthazard (JSON of options)
inline bool FromMetadata(Spec & s, std::string & err)
{
    const json & md = s.inspect["metadata"];
    if(!md.is_object()) return true;
    const std::string src = "the metadata of the model";
    if(md.contains("fasthazard"))
    {
        json j = Value(md["fasthazard"].get<std::string>());
        if(j.is_object()) for(auto it = j.begin(); it != j.end(); ++it) if(!SetOption(s,it.key(),it.value(),src,err)) return false;
    }
    auto has = [&](const char * k){ return md.contains(k); };
    auto val = [&](const char * k){ return Value(md[k].get<std::string>()); };
    if(has("model_type"))
    {
        std::string t = Lower(val("model_type").is_string()? val("model_type").get<std::string>() : "");
        if(has("det_conf")) { std::vector<double> n = Numbers(val("det_conf")); if(!n.empty()) { s.conf = n[0]; s.from["conf"] = src; } }
        if(has("det_iou_thresh")) { std::vector<double> n = Numbers(val("det_iou_thresh")); if(!n.empty()) { s.iou = n[0]; s.from["iou"] = src; } }
        if(!SetOption(s,"task",t,src,err)) return false;
        // Deepness gives the model images of 0 to 255 as 0 to 1, then standardizes
        if(!s.from.count("scale")) { s.scale = {1.0 / 255.0}; s.from["scale"] = src + " (Deepness: images of 0 to 255)"; }
        if(t == "superresolution") s.from["denormalize"] = src;
    }
    if(has("class_names"))
    {
        json c = val("class_names");
        if(c.is_array() && !c.empty() && c[0].is_object() && !c[0].contains("name")) c = c[0];
        s.classes = ClassesOf(c);
        s.from["classes"] = src;
    }
    if(has("resolution")) { std::vector<double> n = Numbers(val("resolution")); if(!n.empty() && n[0] > 0) { s.resolution = n[0] / 100.0; s.from["resolution"] = src + " (cm per cell)"; } }
    if(has("tiles_size") && !s.tile_fixed) { std::vector<double> n = Numbers(val("tiles_size")); if(!n.empty() && n[0] >= 8) { s.tile_h = s.tile_w = (int)(n[0]); s.from["tile"] = src; } }
    if(has("tiles_overlap")) { std::vector<double> n = Numbers(val("tiles_overlap")); if(!n.empty()) { s.overlap = (int)(std::lround(s.tile_h * n[0] / 100.0)); s.from["overlap"] = src + " (" + Join(n) + "% of a tile)"; } }
    if(has("standardization_mean")) { s.mean = Numbers(val("standardization_mean")); s.from["mean"] = src; }
    if(has("standardization_std")) { s.stdv = Numbers(val("standardization_std")); s.from["std"] = src; }
    if(has("seg_thresh")) { std::vector<double> n = Numbers(val("seg_thresh")); if(!n.empty()) { s.threshold = n[0]; s.from["threshold"] = src; } }
    if(has("reg_output_scaling")) { std::vector<double> n = Numbers(val("reg_output_scaling")); if(!n.empty()) { s.out_scale = n[0]; s.from["out_scale"] = src; } }
    return true;
}

// a description next to the model: a STAC item (or its properties) with the extension mlm, and fasthazard:<option>
inline bool FromCard(Spec & s, const std::string & file, std::string & err)
{
    std::ifstream f(fhutf8::U8Path(file),std::ios::binary);
    json j = json::parse(f,nullptr,false);
    if(j.is_discarded() || !j.is_object()) { err = "The description " + file + " is not JSON"; return false; }
    if(j.contains("properties") && j["properties"].is_object()) j = j["properties"];
    const std::string src = "the description " + fhutf8::PathText(fs::path(fhutf8::U8Path(file)).filename());
    if(j.contains("mlm:tasks") && j["mlm:tasks"].is_array() && !j["mlm:tasks"].empty())
    {
        std::string t = Lower(j["mlm:tasks"][0].get<std::string>());
        std::string e2;
        if(SetOption(s,"task",t,src,e2)) {} else s.notes.push_back("mlm:tasks " + t + " is not used: " + e2);
    }
    if(j.contains("gsd") && j["gsd"].is_number()) { s.resolution = j["gsd"].get<double>(); s.from["resolution"] = src + " (gsd)"; }
    if(j.contains("mlm:input") && j["mlm:input"].is_array() && !j["mlm:input"].empty())
    {
        const json & in = j["mlm:input"][0];
        if(in.contains("bands") && in["bands"].is_array() && !in["bands"].empty()) { std::string e2; SetOption(s,"bands",in["bands"],src,e2); }
        if(in.contains("input") && in["input"].is_object())
        {
            const json & is = in["input"];
            std::vector<std::string> order;
            if(is.contains("dim_order")) for(auto & x : is["dim_order"]) order.push_back(Lower(x.get<std::string>()));
            std::vector<double> shape = is.contains("shape")? Numbers(is["shape"]) : std::vector<double>();
            for(size_t i = 0; i < order.size() && i < shape.size(); i++)
            {
                if((order[i] == "channel" || order[i] == "bands") && shape[i] > 0 && !s.bands_fixed) { s.bands = (int)(shape[i]); s.from["bands"] = src; }
                if(order[i] == "height" && shape[i] > 0 && !s.tile_fixed) { s.tile_h = (int)(shape[i]); s.from["tile"] = src; }
                if(order[i] == "width" && shape[i] > 0 && !s.tile_fixed) { s.tile_w = (int)(shape[i]); s.from["tile"] = src; }
            }
            if(order.size() == 4 && order[3] == "channel") { s.layout = "NHWC"; s.from["layout"] = src; }
        }
        // value_scaling of mlm 1.4: a list per band or one for all; norm_type with statistics of mlm 1.3
        auto scaling = [&](const std::vector<json> & list)
        {
            std::vector<double> sc, of, me, sd;
            for(const json & v : list)
            {
                std::string t = Lower(v.value("type",""));
                double a = 1, b = 0, m = 0, d = 1;
                if(t == "min-max") { double lo = v.value("minimum",0.0), hi = v.value("maximum",1.0); a = hi > lo? 1.0 / (hi - lo) : 1.0; b = -lo * a; }
                else if(t == "z-score") { m = v.value("mean",0.0); d = v.value("stddev",1.0); }
                else if(t == "scale") a = v.value("value",1.0) != 0? 1.0 / v.value("value",1.0) : 1.0;
                else if(t == "offset") b = -v.value("value",0.0);
                else if(!t.empty()) s.notes.push_back("value_scaling " + t + " is not applied");
                sc.push_back(a); of.push_back(b); me.push_back(m); sd.push_back(d);
            }
            if(!sc.empty()) { s.scale = sc; s.offset = of; s.mean = me; s.stdv = sd; for(const char * k : {"scale","offset","mean","std"}) s.from[k] = src; }
        };
        if(in.contains("value_scaling") && in["value_scaling"].is_array()) scaling(in["value_scaling"].get<std::vector<json>>());
        else if(in.contains("norm_type") && in.contains("statistics") && in["statistics"].is_array())
        {
            std::string t = Lower(in["norm_type"].is_string()? in["norm_type"].get<std::string>() : "");
            std::vector<json> list;
            for(const json & st : in["statistics"])
            {
                json v;
                v["type"] = t;
                if(t == "z-score") { v["mean"] = st.value("mean",0.0); v["stddev"] = st.value("stddev",1.0); }
                else { v["minimum"] = st.value("minimum",0.0); v["maximum"] = st.value("maximum",1.0); }
                list.push_back(v);
            }
            scaling(list);
        }
        if(in.contains("pre_processing_function") && !in["pre_processing_function"].is_null()) s.notes.push_back("The description names a function to prepare the data (pre_processing_function): it is not run here; check that the scaling above is all it does");
    }
    if(j.contains("mlm:output") && j["mlm:output"].is_array() && !j["mlm:output"].empty())
    {
        const json & o = j["mlm:output"][0];
        if(o.contains("classification:classes")) { s.classes = ClassesOf(o["classification:classes"]); s.from["classes"] = src; }
        if(o.contains("tasks") && o["tasks"].is_array() && !o["tasks"].empty() && !s.from.count("task"))
        {
            std::string e2;
            SetOption(s,"task",Lower(o["tasks"][0].get<std::string>()),src,e2);
        }
    }
    for(auto it = j.begin(); it != j.end(); ++it) if(it.key().rfind("fasthazard:",0) == 0) if(!SetOption(s,it.key().substr(11),it.value(),src,err)) return false;
    s.card = file;
    return true;
}

inline std::vector<std::string> CardFiles(const std::string & model)
{
    fs::path p = fhutf8::U8Path(model);
    fs::path a = p; a += ".json";
    fs::path b = p; b.replace_extension(".json");
    fs::path c = p; c.replace_extension(".mlm.json");
    return {fhutf8::PathText(a),fhutf8::PathText(b),fhutf8::PathText(c)};
}


// --- the catalog of pre-built models (data/models/catalog.json, and catalog.json in the folders of models) -------------------

struct Entry
{
    std::string name, title, description, task, sensor, url, file, sha256, licence, licence_url, source, dataset;
    long long bytes = 0;
    bool checked = false;
    json input, output, options;
    std::string from;                 // the catalog it comes from
};

inline std::string ExeDir()
{
    std::string d = getExecutableDirectory();
    return d.empty()? fhutf8::PathText(fs::current_path()) : d;
}
// the folder data of the program (with data/fonts), from the folder of the program or the current folder upwards
inline fs::path DataDir()
{
    static fs::path cached;
    static bool done = false;
    if(done) return cached;
    done = true;
    std::error_code ec;
    // the variable FH_DATA_DIR first: builds outside the sources, other layouts
    if(const char * d = std::getenv("FH_DATA_DIR")) if(fs::exists(fhutf8::U8Path(d),ec)) { cached = fhutf8::U8Path(d); return cached; }
    for(const fs::path & start : {fhutf8::U8Path(ExeDir()),fs::current_path(ec)})
    {
        fs::path p = start;
        for(int i = 0; i < 6; i++)
        {
            if(fs::exists(p / "data" / "models" / "catalog.json",ec) || fs::exists(p / "data" / "fonts",ec)) { cached = p / "data"; return cached; }
            if(!p.has_parent_path() || p.parent_path() == p) break;
            p = p.parent_path();
        }
    }
    return cached;
}
inline bool Writable(const fs::path & dir)
{
    std::error_code ec;
    fs::create_directories(dir,ec);
    fs::path t = dir / ".fh_write_test";
    { std::ofstream f(t,std::ios::binary); if(!f) return false; f << "x"; if(!f) return false; }
    fs::remove(t,ec);
    return true;
}
// the folder of models of the user (settings folder)
inline fs::path UserModelDir()
{
    return fhplatform::SettingsDir(false) / "models";
}
// where models are downloaded: the folder models next to the program, or (not writable: Program Files) of the user
inline fs::path ModelDir()
{
    static fs::path cached;
    if(!cached.empty()) return cached;
    fs::path p = fhutf8::U8Path(ExeDir()) / "models";
    cached = Writable(p)? p : UserModelDir();
    std::error_code ec;
    fs::create_directories(cached,ec);
    return cached;
}
// the folders where models are found, in order
inline std::vector<fs::path> ModelDirs()
{
    std::vector<fs::path> d = {fhutf8::U8Path(ExeDir()) / "models",UserModelDir()};
    if(!DataDir().empty()) d.push_back(DataDir() / "models");
    return d;
}

inline bool ReadCatalogText(const std::string & text, const std::string & from, std::map<std::string,Entry> & out, std::vector<std::string> & order, std::string & err)
{
    json j = json::parse(text,nullptr,false);
    if(j.is_discarded() || !j.is_object() || !j.contains("models") || !j["models"].is_array()) { err = from + " is not a catalog of models (JSON with \"models\": [...]); the entries of the program are used"; return false; }
    for(const json & m : j["models"])
    {
        if(!m.is_object() || !m.contains("name")) continue;
        Entry e;
        auto t = [&](const char * k){ return m.contains(k) && m[k].is_string()? m[k].get<std::string>() : std::string(); };
        e.name = t("name"); e.title = t("title"); e.description = t("description"); e.task = t("task"); e.sensor = t("sensor");
        e.url = t("url"); e.file = t("file"); e.sha256 = Lower(t("sha256")); e.licence = t("licence"); e.licence_url = t("licence_url");
        e.source = t("source"); e.dataset = t("dataset");
        if(e.licence.empty()) e.licence = t("license");
        e.bytes = m.value("bytes",0LL);
        e.checked = m.value("checked",false);
        e.input = m.value("input",json::object());
        e.output = m.value("output",json::object());
        e.options = m.value("options",json::object());
        if(e.file.empty()) e.file = e.name + ".onnx";
        e.from = from;
        if(!out.count(e.name)) order.push_back(e.name);
        out[e.name] = e;
    }
    return true;
}
inline bool ReadCatalog(const fs::path & file, std::map<std::string,Entry> & out, std::vector<std::string> & order, std::string & err)
{
    std::ifstream f(file,std::ios::binary);
    if(!f) return true;
    std::stringstream ss;
    ss << f.rdbuf();
    return ReadCatalogText(ss.str(),fhutf8::PathText(file),out,order,err);
}
// the catalog of the user (settings folder, models/catalog.json): written from the copy in the program when it is not
// there, so the links can be changed when one breaks; its entries replace those of the program with the same name
inline fs::path UserCatalogFile()
{
    fs::path f = UserModelDir() / "catalog.json";
    std::error_code ec;
    if(!fs::exists(f,ec))
    {
        fs::create_directories(f.parent_path(),ec);
        std::ofstream o(f,std::ios::binary);
        if(o) o << FHDefaultModelCatalog();
    }
    return f;
}
// the models of the catalogs: the copy in the program, the data folder, then the folders of models (later ones add and
// replace, so the catalog of the user wins)
inline std::vector<Entry> Catalog(std::string * err_out = nullptr)
{
    std::map<std::string,Entry> m;
    std::vector<std::string> order;
    std::string err;
    {
        std::string e;
        ReadCatalogText(FHDefaultModelCatalog(),"the program",m,order,e);
    }
    std::vector<fs::path> files;
    if(!DataDir().empty()) files.push_back(DataDir() / "models" / "catalog.json");
    files.push_back(fhutf8::U8Path(ExeDir()) / "models" / "catalog.json");
    files.push_back(UserCatalogFile());
    std::vector<fs::path> seen;
    for(const fs::path & f : files)
    {
        std::error_code ec;
        fs::path c = fs::weakly_canonical(f,ec);
        if(std::find(seen.begin(),seen.end(),c) != seen.end()) continue;
        seen.push_back(c);
        std::string e;
        if(!ReadCatalog(f,m,order,e)) err += (err.empty()? "" : "\n") + e;
    }
    if(err_out) *err_out = err;
    std::vector<Entry> v;
    for(const std::string & n : order) v.push_back(m[n]);
    return v;
}
inline const Entry * Find(const std::vector<Entry> & c, const std::string & name)
{
    for(const Entry & e : c) if(e.name == name) return &e;
    return nullptr;
}
// the entry of a downloaded model (by its file name)
inline bool EntryOfFile(const std::string & model, Entry & out)
{
    std::string fn = Lower(fhutf8::PathText(fhutf8::U8Path(model).filename()));
    for(const Entry & e : Catalog()) if(Lower(e.file) == fn) { out = e; return true; }
    return false;
}

// what the model needs, from the model, its description and the options
inline bool Resolve(const std::string & model, const std::map<std::string,std::string> & options, Spec & s, std::string & err)
{
    s = Spec();
    s.model = model;
    std::error_code ec;
    if(!fs::exists(fhutf8::U8Path(model),ec)) { err = "No model " + model; return false; }
    PythonInfo & p = Python();
    if(!p.found) { err = Describe(p); return false; }
    fhtorch::RunOut r = fhtorch::RunPython(p.program,p.pre,{ScriptFile(),"inspect",model});
    if(!r.ok || r.events.empty()) { err = "The model can not be read: " + (r.error.empty()? r.text : r.error); return false; }
    s.inspect = r.events.back();
    FromShapes(s);
    if(!FromMetadata(s,err)) return false;
    Entry e;
    if(EntryOfFile(model,e))
    {
        const std::string src = "the catalog (" + e.name + ")";
        s.title = e.title; s.description = e.description; s.sensor = e.sensor; s.licence = e.licence; s.source = e.source; s.dataset = e.dataset;
        if(!e.task.empty() && !SetOption(s,"task",e.task,src,err)) return false;
        for(auto it = e.options.begin(); it != e.options.end(); ++it) if(!SetOption(s,it.key(),it.value(),src,err)) return false;
        if(e.input.contains("range")) SetOption(s,"range",e.input["range"],src,err);
        if(e.input.contains("units")) s.units = e.input.value("units","");
        if(!s.from.count("resolution") && e.input.contains("resolution_m") && e.input["resolution_m"].is_number()) { s.resolution = e.input["resolution_m"].get<double>(); s.from["resolution"] = src; }
    }
    for(const std::string & f : CardFiles(model)) if(fs::exists(fhutf8::U8Path(f),ec)) { if(!FromCard(s,f,err)) return false; break; }
    for(const auto & kv : options) if(!SetOption(s,kv.first,Value(kv.second),"your options",err)) return false;
    // what is still open: from the rest
    if(s.task.empty()) { s.task = s.classes.size() > 1? "classes" : "regression"; s.from["task"] = "a guess (set task=)"; }
    if(s.task == "super_resolution" && !s.from.count("denormalize")) s.from["denormalize"] = "super resolution";
    if(s.activation == "auto")
    {
        s.activation = (s.task == "classes" || s.task == "scene")? "softmax" : (s.task == "binary"? "sigmoid" : "none");
        s.from["activation"] = "the task (probabilities from scores; set activation=none when the model gives probabilities)";
    }
    if(!s.from.count("overlap")) s.overlap = s.tile_h >= 64? s.tile_h / 8 : 0;
    if(s.overlap * 2 >= std::min(s.tile_h,s.tile_w)) s.overlap = std::max(0,std::min(s.tile_h,s.tile_w) / 2 - 1);
    if(!s.batch_fixed && !s.from.count("batch")) s.batch = std::max(1,std::min(16,(int)(1048576 / std::max(1,s.tile_h * s.tile_w))));
    if(s.bands_fixed && !s.band_names.empty() && (int)(s.band_names.size()) != s.bands) s.notes.push_back("The description names " + std::to_string(s.band_names.size()) + " bands, the model takes " + std::to_string(s.bands));
    if(s.bands > 0) for(auto * v : {&s.scale,&s.offset,&s.mean,&s.stdv}) if(v->size() != 1 && (int)(v->size()) != s.bands) { err = "There are " + std::to_string(v->size()) + " values of scaling for " + std::to_string(s.bands) + " bands (one, or one per band)"; return false; }
    return true;
}

inline std::string From(const Spec & s, const std::string & k)
{
    auto it = s.from.find(k);
    return it == s.from.end()? "a default" : it->second;
}

// all of it in words
inline std::string Explain(const Spec & s)
{
    std::ostringstream o;
    o << "Model: " << fhutf8::PathText(fs::path(fhutf8::U8Path(s.model)).filename()) << (s.title.empty()? std::string() : " - " + s.title) << "\n";
    if(!s.description.empty()) o << "  " << s.description << "\n";
    if(!s.sensor.empty()) o << "  for: " << s.sensor << "\n";
    if(!s.licence.empty()) o << "  licence: " << s.licence << (s.source.empty()? std::string() : "; source: " + s.source) << "\n";
    if(!s.dataset.empty()) o << "  trained on: " << s.dataset << "\n";
    const json & in = s.inspect["inputs"];
    const json & out = s.inspect["outputs"];
    if(in.is_array() && !in.empty()) o << "  input " << in[0].value("name","") << " " << in[0]["shape"].dump() << " " << in[0].value("type","") << "\n";
    if(out.is_array() && !out.empty()) o << "  output " << out[0].value("name","") << " " << out[0]["shape"].dump() << " " << out[0].value("type","") << "\n";
    if(!s.card.empty()) o << "  description: " << s.card << "\n";
    static const std::map<std::string,std::string> tasks = {{"classes","a class for every cell (segmentation)"},{"scene","a class for every tile (classification of scenes)"},
        {"binary","a probability for every cell, and a class by a threshold"},{"regression","a value for every cell"},{"super_resolution","maps with smaller cells (super resolution)"},
        {"image","maps of the same grid (image to image)"},{"detection","boxes around objects, with a class and a score (object detection)"}};
    o << "\nTask: " << tasks.at(s.task) << "  [" << From(s,"task") << "]\n";
    o << "\nInput: ";
    if(s.bands > 0) o << s.bands << (s.bands == 1? " band" : " bands"); else o << "any number of bands";
    if(!s.band_names.empty()) { o << ", in this order: "; for(size_t i = 0; i < s.band_names.size(); i++) o << (i? ", " : "") << s.band_names[i]; }
    o << "  [" << From(s,"bands") << "]\n";
    o << "  maps of the same rows and columns, one per band; missing cells are given as 0 and stay missing\n";
    if(std::isfinite(s.range_lo)) o << "  the model expects values of " << s.range_lo << " to " << s.range_hi << (s.units.empty()? std::string() : " (" + s.units + ")") << "  [" << From(s,"range") << "]\n";
    auto all = [](const std::vector<double> & v, double x){ for(double a : v) if(a != x) return false; return true; };
    if(all(s.scale,1) && all(s.offset,0) && all(s.mean,0) && all(s.stdv,1)) o << "  values: as they are in the maps  [" << From(s,"scale") << "]\n";
    else
    {
        std::string ex = "v";
        if(!all(s.scale,1)) ex += " * scale";
        if(!all(s.offset,0)) ex += " + offset";
        if(!all(s.mean,0)) ex = "(" + ex + ") - mean";
        if(!all(s.stdv,1)) ex = "(" + ex + ") / std";
        o << "  values given to the model: " << ex << ", per band\n";
        if(!all(s.scale,1)) o << "    scale " << Join(s.scale) << "  [" << From(s,"scale") << "]\n";
        if(!all(s.offset,0)) o << "    offset " << Join(s.offset) << "  [" << From(s,"offset") << "]\n";
        if(!all(s.mean,0)) o << "    mean " << Join(s.mean) << "  [" << From(s,"mean") << "]\n";
        if(!all(s.stdv,1)) o << "    std " << Join(s.stdv) << "  [" << From(s,"std") << "]\n";
    }
    o << "\nTiles: " << s.tile_h << " x " << s.tile_w << " cells" << (s.tile_fixed? " (fixed by the model)" : " (the model takes any size; set tile= for another)") << "  [" << From(s,"tile") << "]\n";
    o << "  overlap " << s.overlap << " cells, blended  [" << From(s,"overlap") << "]; " << s.batch << (s.batch == 1? " tile" : " tiles") << " at a time  [" << From(s,"batch") << "]; layout " << s.layout << (s.layout == "NCHW"? " (bands first)" : " (bands last)") << "\n";
    o << "  maps of any size are cut into tiles; maps smaller than a tile are padded\n";
    o << "\nCells: ";
    if(s.resolution > 0) o << "about " << s.resolution << " m (the maps are checked: from half to twice that; resolution_check=false to skip)  [" << From(s,"resolution") << "]\n";
    else o << "not known: give maps with cells like those the model was trained on (set resolution= in m to check)\n";
    o << "\nOutput: ";
    if(s.task == "super_resolution") o << (s.sr_scale > 0? std::to_string(s.sr_scale) + " times as many rows and columns" : std::string("more rows and columns (the factor is found from the first tile)")) << ", one map per band, in the values of the input maps\n";
    else if(s.task == "classes" || s.task == "scene")
    {
        o << (s.classes.empty()? std::string("classes 0, 1, ... (the order of the output; set classes=0:water,1:urban for names)") : std::to_string(s.classes.size()) + " classes:") << "  [" << From(s,"classes") << "]\n";
        for(const ClassInfo & c : s.classes) o << "    " << c.value << " " << c.name << (c.color.empty()? "" : " (#" + c.color + ")") << "\n";
        o << "  a map of classes (output=classes), or also a map of the probability of every class (output=all, output=probabilities)\n";
    }
    else if(s.task == "detection")
    {
        o << "polygons (boxes) with the attributes class and score; boxes with a score above " << s.conf << " [" << From(s,"conf") << "], of which overlapping ones (IoU above " << s.iou << ") are merged\n";
        for(const ClassInfo & c : s.classes) o << "    " << c.value << " " << c.name << "\n";
    }
    else if(s.task == "binary") o << "a probability (0 to 1) and a class (1 above " << s.threshold << ")\n";
    else if(s.task == "regression") o << "values" << (s.out_scale != 1 || s.out_offset != 0? " (multiplied by " + std::to_string(s.out_scale) + ", plus " + std::to_string(s.out_offset) + ")" : std::string()) << ", a map per output channel\n";
    else o << "maps of the same grid, one per output channel\n";
    if(s.task != "detection") o << "  scores become probabilities with " << s.activation << "  [" << From(s,"activation") << "]\n";
    if(!s.notes.empty()) { o << "\nNotes:\n"; for(const std::string & n : s.notes) o << "  - " << n << "\n"; }
    o << "\nTo apply it:\n";
    std::string bl;
    if(!s.band_names.empty()) for(size_t i = 0; i < s.band_names.size(); i++) bl += (i? ", " : "") + s.band_names[i];
    else for(int i = 0; i < std::max(1,s.bands); i++) bl += (i? ", " : "") + std::string("band") + std::to_string(i + 1);
    std::string fn = fhutf8::PathText(fs::path(fhutf8::U8Path(s.model)).filename());
    if(s.task == "detection") o << "  script: Shapes@ boxes = OnnxDetect(\"" << fn << "\", {" << bl << "}, \"\");\n";
    else o << "  script: array<Map@>@ out = OnnxApply(\"" << fn << "\", {" << bl << "}, \"\");\n";
    o << "  tool:   Imagery > AI models > Apply ONNX model (the maps in the order above)\n";
    if(s.card.empty()) o << "  a description to fill in for settings that are not known: OnnxCard(model)\n";
    return o.str();
}

// --- checks of maps --------------------------------------------------------------------------------------------------------------

// problems (that stop the run) and warnings of a set of maps for a model
inline void Check(const Spec & s, const std::vector<const GeoMapf *> & maps, std::vector<std::string> & problems, std::vector<std::string> & warnings)
{
    if(maps.empty() || maps[0] == nullptr) { problems.push_back("No maps were given"); return; }
    std::string names;
    for(size_t i = 0; i < s.band_names.size(); i++) names += (i? ", " : "") + s.band_names[i];
    if(s.bands > 0 && (int)(maps.size()) != s.bands)
        problems.push_back("The model takes " + std::to_string(s.bands) + (s.bands == 1? " band" : " bands") + (names.empty()? std::string() : " (" + names + ", in this order)") + "; " + std::to_string(maps.size()) + (maps.size() == 1? " map was" : " maps were") + " given");
    for(size_t i = 1; i < maps.size(); i++) if(maps[i] == nullptr || !fhgis::SameGrid(maps[i],maps[0])) { problems.push_back("Map " + std::to_string(i + 1) + " has other rows and columns than the first: resample the bands to one grid first"); break; }
    if(s.resolution > 0)
    {
        double dx, dy;
        fhgis::CellMeters(maps[0],dx,dy);
        double cell = 0.5 * (std::fabs(dx) + std::fabs(dy)), q = cell / s.resolution;
        char b[300];
        std::snprintf(b,sizeof(b),"The cells of the maps are %.3g m; the model was made for about %.3g m",cell,s.resolution);
        if(q < 0.5 || q > 2.0)
        {
            char r2[64];
            std::snprintf(r2,sizeof(r2),"%.3g",s.resolution);
            std::string t = std::string(b) + ": resample the maps to about " + r2 + " m (the tool Resample), or set resolution_check=false";
            if(s.resolution_check) problems.push_back(t); else warnings.push_back(t);
        }
        else if(q < 0.8 || q > 1.25) warnings.push_back(std::string(b) + " (results may be worse)");
    }
    // the range of the values given to the model, from a sample of cells
    for(size_t k = 0; k < maps.size() && maps[k] != nullptr; k++)
    {
        const GeoMapf * m = maps[k];
        double lo = INFINITY, hi = -INFINITY;
        long n = 0, miss = 0;
        int step = std::max(1,(int)(std::sqrt((double)(m->nrRows()) * m->nrCols() / 40000.0)));
        for(int r = 0; r < m->nrRows(); r += step) for(int c = 0; c < m->nrCols(); c += step)
        {
            float v = m->data[r][c];
            n++;
            if(pcr::isMV(v) || !std::isfinite(v)) { miss++; continue; }
            lo = std::min(lo,(double)(v)); hi = std::max(hi,(double)(v));
        }
        if(miss == n) { problems.push_back("Map " + std::to_string(k + 1) + " has no values"); continue; }
        auto at = [](const std::vector<double> & v, size_t i){ return v.size() == 1? v[0] : v[std::min(i,v.size() - 1)]; };
        if(std::isfinite(s.range_hi) && s.range_hi > s.range_lo)
        {
            std::string band = "Band " + std::to_string(k + 1) + (k < s.band_names.size()? " (" + s.band_names[k] + ")" : std::string());
            double span = s.range_hi - s.range_lo;
            char t[500];
            if(hi > s.range_hi + 0.5 * span || lo < s.range_lo - 0.5 * span)
            {
                std::snprintf(t,sizeof(t),"%s: the values are %.4g to %.4g; the model expects %.4g to %.4g%s",band.c_str(),lo,hi,s.range_lo,s.range_hi,s.units.empty()? "" : (" (" + s.units + ")").c_str());
                warnings.push_back(t);
            }
            else if(s.range_hi >= 100 && hi <= s.range_lo + 0.02 * span)
            {
                std::snprintf(t,sizeof(t),"%s: the values are %.4g to %.4g, much less than the %.4g to %.4g the model expects%s: are they scaled (0 to 1)?",band.c_str(),lo,hi,s.range_lo,s.range_hi,s.units.empty()? "" : (" (" + s.units + ")").c_str());
                warnings.push_back(t);
            }
        }
        double a = at(s.scale,k), b = at(s.offset,k), me = at(s.mean,k), sd = at(s.stdv,k);
        double l2 = ((lo * a + b) - me) / sd, h2 = ((hi * a + b) - me) / sd;
        std::string band = "Band " + std::to_string(k + 1) + (k < s.band_names.size()? " (" + s.band_names[k] + ")" : std::string());
        char t[400];
        // without a range of the model: a guess from what models usually take
        if(!std::isfinite(s.range_hi) && std::max(std::fabs(l2),std::fabs(h2)) > 50)
        {
            std::snprintf(t,sizeof(t),"%s: the values %.4g to %.4g become %.4g to %.4g for the model; models usually take about -5 to 5 or 0 to 1: check scale=, mean= and std=",band.c_str(),lo,hi,l2,h2);
            warnings.push_back(t);
        }
        else if(a < 0.01 && hi <= 1.5)
        {
            std::snprintf(t,sizeof(t),"%s: the values are %.4g to %.4g, but the model divides them by %.4g (made for images of 0 to 255?): set scale=1 when your maps are 0 to 1",band.c_str(),lo,hi,1.0 / a);
            warnings.push_back(t);
        }
    }
    int S = s.task == "super_resolution"? std::max(1,s.sr_scale) : 1;
    double mb = (double)(maps[0]->nrRows()) * maps[0]->nrCols() * S * S * std::max(1,s.out_channels > 0? s.out_channels : (int)(maps.size())) * 4.0 / 1048576.0;
    if(mb > 4096) warnings.push_back("The output takes about " + std::to_string((int)(mb)) + " MB of memory: apply the model on a part of the maps (or with MapStreamBands on blocks)");
}

// --- applying a model ---------------------------------------------------------------------------------------------------------

struct Output
{
    GeoMapf * map = nullptr;
    ShapeFile * shapes = nullptr;
    std::string name, title;
};

inline bool Apply(const std::string & model, const std::vector<const GeoMapf *> & maps, const std::map<std::string,std::string> & options, std::vector<Output> & outs,
                  std::string & report, std::string & err, const std::function<bool(double)> & progress = nullptr)
{
    Spec s;
    if(!Resolve(model,options,s,err)) return false;
    std::vector<std::string> problems, warnings;
    Check(s,maps,problems,warnings);
    if(!problems.empty())
    {
        err = "The maps do not fit the model:";
        for(const std::string & p : problems) err += "\n  - " + p;
        err += "\n(OnnxInspect tells what the model needs)";
        return false;
    }
    for(const std::string & w : warnings) report += "Warning: " + w + "\n";
    const GeoMapf * m0 = maps[0];
    int H = m0->nrRows(), W = m0->nrCols();
    std::vector<float> X(maps.size() * (size_t)(H) * (size_t)(W));
    for(size_t k = 0; k < maps.size(); k++) for(int r = 0; r < H; r++) for(int c = 0; c < W; c++)
    {
        float v = maps[k]->data[r][c];
        X[(k * (size_t)(H) + (size_t)(r)) * (size_t)(W) + (size_t)(c)] = pcr::isMV(v)? std::numeric_limits<float>::quiet_NaN() : v;
    }
    static std::atomic<int> counter{0};
    int id = counter++;
    fs::path tmp = WorkDir();
    std::string fin = (tmp / ("in_" + std::to_string(id) + ".npy")).string(), fout = (tmp / ("out_" + std::to_string(id) + ".npy")).string(), fspec = (tmp / ("spec_" + std::to_string(id) + ".json")).string();
    if(!fhtorch::WriteNpy(fin,{maps.size(),(size_t)(H),(size_t)(W)},X.data(),"<f4",4)) { err = "Can not write " + fin; return false; }
    X.clear(); X.shrink_to_fit();
    json js;
    js["tile_h"] = s.tile_h; js["tile_w"] = s.tile_w; js["overlap"] = s.overlap; js["batch"] = s.batch; js["layout"] = s.layout;
    js["scale"] = s.scale; js["offset"] = s.offset; js["mean"] = s.mean; js["std"] = s.stdv;
    js["activation"] = s.activation; js["device"] = s.device;
    js["denormalize"] = s.task == "super_resolution" || s.task == "image";
    js["out_scale"] = s.out_scale; js["out_offset"] = s.out_offset;
    js["task"] = s.task; js["conf"] = s.conf; js["iou"] = s.iou;
    js["nclasses"] = (int)(s.classes.size()); js["det_type"] = s.det_type;
    std::ofstream(fspec) << js.dump(1);
    PythonInfo & p = Python();
    int S = 1;
    fhtorch::RunOut r = fhtorch::RunPython(p.program,p.pre,{ScriptFile(),"run",model,fspec,fin,fout},[&](const json & e)
    {
        if(e.value("event","") == "tiles" && progress) progress(e.value("done",0.0) / std::max(1.0,e.value("total",1.0)));
        if(e.value("event","") == "done") S = e.value("scale",1);
    },[](){ return fhpar::StopRequested(); });
    std::string mname = fhutf8::PathText(fs::path(fhutf8::U8Path(model)).stem());
    if(s.task == "detection")
    {
        json res;
        if(r.ok) { std::ifstream f(fout); res = json::parse(f,nullptr,false); }
        std::error_code ec2;
        fs::remove(fin,ec2); fs::remove(fout,ec2); fs::remove(fspec,ec2);
        if(!r.ok || res.is_discarded() || !res.contains("boxes")) { err = r.error.empty()? std::string("The model gave no boxes") : r.error; return false; }
        ShapeLayer * l = nullptr;
        ShapeFile * sf = fhgis::NewLayer(m0->projectionstring(),{"class","score","width_m","height_m"},l);
        double x0 = m0->west(), y0 = m0->north(), dx = m0->cellSizeX(), dy = m0->cellSizeY();
        std::map<int,int> count;
        for(const json & b : res["boxes"])
        {
            std::vector<double> v = b.get<std::vector<double>>();
            if(v.size() < 6) continue;
            double ax = x0 + v[0] * dx, bx = x0 + v[2] * dx, ay = y0 + v[1] * dy, by = y0 + v[3] * dy;
            fhgis::Poly q;
            q.outer = {{ax,ay},{bx,ay},{bx,by},{ax,by},{ax,ay}};
            int f = fhgis::AddPolygon(l,q);
            int c = (int)(v[5]);
            l->SetFeatureAttribute(f,"class",c < (int)(s.classes.size())? s.classes[(size_t)(c)].value : (double)(c));
            l->SetFeatureAttribute(f,"score",v[4]);
            double cx, cy;
            fhgis::CellMeters(m0,cx,cy);
            l->SetFeatureAttribute(f,"width_m",std::fabs(v[2] - v[0]) * std::fabs(cx));
            l->SetFeatureAttribute(f,"height_m",std::fabs(v[3] - v[1]) * std::fabs(cy));
            count[c]++;
        }
        std::ostringstream o;
        o << mname << ": " << res["boxes"].size() << " objects";
        for(auto & kv : count) o << (kv.first == count.begin()->first? " (" : ", ") << kv.second << " " << (kv.first < (int)(s.classes.size())? s.classes[(size_t)(kv.first)].name : "class " + std::to_string(kv.first));
        if(!count.empty()) o << ")";
        report = o.str() + "\n" + report;
        outs.push_back({nullptr,sf,"objects",mname + ": objects"});
        return true;
    }
    std::vector<size_t> shape;
    std::vector<float> out;
    bool ok = r.ok && fhtorch::ReadNpy(fout,shape,out);
    std::error_code ec;
    fs::remove(fin,ec); fs::remove(fout,ec); fs::remove(fspec,ec);
    if(!ok) { err = r.error.empty()? std::string("The model gave no output") : r.error; return false; }
    if(shape.size() != 3 || shape[1] != (size_t)(H) * S || shape[2] != (size_t)(W) * S) { err = "The output has an unexpected size"; return false; }
    size_t K = shape[0];
    int HO = H * S, WO = W * S;
    auto at = [&](size_t k, int rr, int cc){ return out[(k * (size_t)(HO) + (size_t)(rr)) * (size_t)(WO) + (size_t)(cc)]; };
    auto grid = [&]() -> GeoMapf *
    {
        if(S == 1) return m0->GetCopy();
        return new GeoMapf(MaskedRaster<float>(HO,WO,m0->north(),m0->west(),m0->cellSizeX() / S,m0->cellSizeY() / S),m0->projectionstring(),"");
    };
    auto channel = [&](size_t k) -> GeoMapf *
    {
        GeoMapf * m = grid();
        for(int rr = 0; rr < HO; rr++) for(int cc = 0; cc < WO; cc++) { float v = at(k,rr,cc); if(std::isfinite(v)) m->data[rr][cc] = v; else pcr::setMV(m->data[rr][cc]); }
        return m;
    };
    if((s.task == "classes" || s.task == "scene") && K > 1)
    {
        GeoMapf * m = grid();
        std::vector<double> count(K,0.0);
        for(int rr = 0; rr < HO; rr++) for(int cc = 0; cc < WO; cc++)
        {
            if(std::isnan(at(0,rr,cc))) { pcr::setMV(m->data[rr][cc]); continue; }
            size_t best = 0;
            for(size_t k = 1; k < K; k++) if(at(k,rr,cc) > at(best,rr,cc)) best = k;
            count[best]++;
            m->data[rr][cc] = (float)(best < s.classes.size()? s.classes[best].value : (double)(best));
        }
        outs.push_back({m,nullptr,"class",mname + ": classes"});
        if(s.output == "all" || s.output == "probabilities")
            for(size_t k = 0; k < K; k++) outs.push_back({channel(k),nullptr,"p_" + std::to_string(k),mname + ": probability of " + (k < s.classes.size()? s.classes[k].name : "class " + std::to_string(k))});
        double tot = 0;
        for(double c : count) tot += c;
        std::ostringstream o;
        o << "Classes:";
        for(size_t k = 0; k < K; k++) if(count[k] > 0) o << " " << (k < s.classes.size()? s.classes[k].name : std::to_string(k)) << " " << std::lround(100.0 * count[k] / std::max(1.0,tot)) << "%";
        report += o.str() + "\n";
        if(!s.classes.empty() && s.classes.size() != K) report += "Warning: the model gives " + std::to_string(K) + " classes, " + std::to_string(s.classes.size()) + " are named\n";
    }
    else if(s.task == "binary" && K == 1)
    {
        GeoMapf * c = grid();
        for(int rr = 0; rr < HO; rr++) for(int cc = 0; cc < WO; cc++) { float v = at(0,rr,cc); if(std::isfinite(v)) c->data[rr][cc] = v > s.threshold? 1.0f : 0.0f; else pcr::setMV(c->data[rr][cc]); }
        outs.push_back({channel(0),nullptr,"probability",mname + ": probability"});
        outs.push_back({c,nullptr,"class",mname + ": class (above " + std::to_string(s.threshold) + ")"});
    }
    else for(size_t k = 0; k < K; k++)
    {
        std::string base = s.task == "super_resolution"? "sr" : "value";
        outs.push_back({channel(k),nullptr,K == 1? base : base + std::to_string(k + 1),mname + (K == 1? std::string() : " " + std::to_string(k + 1))});
    }
    char b[200];
    std::snprintf(b,sizeof(b),"%s applied to %d x %d cells (%zu bands) in tiles of %d x %d: %zu output channel%s%s",mname.c_str(),H,W,maps.size(),s.tile_h,s.tile_w,K,K == 1? "" : "s",
                  S > 1? (", " + std::to_string(S) + " times as many rows and columns").c_str() : "");
    report = std::string(b) + "\n" + report;
    return true;
}

// --- a description to fill in ---------------------------------------------------------------------------------------------------

inline std::string Card(const Spec & s)
{
    json p;
    p["mlm:name"] = fhutf8::PathText(fs::path(fhutf8::U8Path(s.model)).stem());
    p["mlm:framework"] = "ONNX";
    static const std::map<std::string,std::string> task = {{"classes","semantic-segmentation"},{"scene","scene-classification"},{"binary","semantic-segmentation"},{"regression","regression"},{"super_resolution","super-resolution"},{"image","generative"},{"detection","object-detection"}};
    p["mlm:tasks"] = {task.at(s.task)};
    json in;
    in["name"] = s.input_name;
    json bands = json::array();
    for(int i = 0; i < std::max(1,s.bands); i++) bands.push_back(i < (int)(s.band_names.size())? s.band_names[(size_t)(i)] : "band" + std::to_string(i + 1));
    in["bands"] = bands;
    in["input"] = {{"shape",s.layout == "NCHW"? json{-1,std::max(1,s.bands),s.tile_fixed? s.tile_h : -1,s.tile_fixed? s.tile_w : -1} : json{-1,s.tile_fixed? s.tile_h : -1,s.tile_fixed? s.tile_w : -1,std::max(1,s.bands)}},
                   {"dim_order",s.layout == "NCHW"? json{"batch","channel","height","width"} : json{"batch","height","width","channel"}},{"data_type","float32"}};
    json vs = json::array();
    size_t n = std::max({s.scale.size(),s.offset.size(),s.mean.size(),s.stdv.size()});
    auto at = [](const std::vector<double> & v, size_t i){ return v.size() == 1? v[0] : v[i]; };
    for(size_t i = 0; i < n; i++)
    {
        double a = at(s.scale,i), b = at(s.offset,i);
        if(a != 1 || b != 0) vs.push_back({{"type","min-max"},{"minimum",-b / a},{"maximum",(1 - b) / a}});
        if(at(s.mean,i) != 0 || at(s.stdv,i) != 1) vs.push_back({{"type","z-score"},{"mean",at(s.mean,i)},{"stddev",at(s.stdv,i)}});
    }
    if(!vs.empty() && n == 1) in["value_scaling"] = vs; else if(!vs.empty()) { p["fasthazard:scale"] = s.scale; p["fasthazard:offset"] = s.offset; p["fasthazard:mean"] = s.mean; p["fasthazard:std"] = s.stdv; }
    p["mlm:input"] = {in};
    json o;
    o["name"] = s.output_name;
    o["tasks"] = p["mlm:tasks"];
    if(!s.classes.empty()) { json c = json::array(); for(const ClassInfo & k : s.classes) c.push_back({{"value",k.value},{"name",k.name},{"color_hint",k.color}}); o["classification:classes"] = c; }
    else if(s.task == "classes" || s.task == "scene") o["classification:classes"] = json::array({{{"value",0},{"name","class 0 (fill in)"}},{{"value",1},{"name","class 1 (fill in)"}}});
    p["mlm:output"] = {o};
    p["gsd"] = s.resolution > 0? json(s.resolution) : json("fill in: metres per cell of the training data");
    p["fasthazard:tile"] = s.tile_h;
    p["fasthazard:overlap"] = s.overlap;
    if(s.sr_scale > 0) p["fasthazard:sr_scale"] = s.sr_scale;
    p["fasthazard:activation"] = s.activation;
    p["fasthazard:notes"] = "Read by FastHazard next to the model (<model>.json). Bands in the order of the model; values given to it: ((v * scale + offset) - mean) / std "
                            "(min-max: (v - minimum) / (maximum - minimum); z-score: (v - mean) / stddev). Options of OnnxApply override this.";
    json item;
    item["type"] = "Feature";
    item["stac_version"] = "1.0.0";
    item["stac_extensions"] = {"https://stac-extensions.github.io/mlm/v1.4.0/schema.json"};
    item["id"] = p["mlm:name"];
    item["geometry"] = nullptr;
    item["properties"] = p;
    item["assets"] = {{"model",{{"href",fhutf8::PathText(fs::path(fhutf8::U8Path(s.model)).filename())},{"type","application/octet-stream; framework=onnx"},{"roles",{"mlm:model"}}}}};
    return item.dump(2);
}

// --- downloads of pre-built models ---------------------------------------------------------------------------------------------

// SHA-256 of a file (to check a download)
inline std::string Sha256(const fs::path & file)
{
    static const uint32_t K[64] = {0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
        0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,
        0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,
        0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,
        0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    auto rot = [](uint32_t x, int n){ return (x >> n) | (x << (32 - n)); };
    auto block = [&](const unsigned char * p)
    {
        uint32_t w[64];
        for(int i = 0; i < 16; i++) w[i] = ((uint32_t)(p[4 * i]) << 24) | ((uint32_t)(p[4 * i + 1]) << 16) | ((uint32_t)(p[4 * i + 2]) << 8) | (uint32_t)(p[4 * i + 3]);
        for(int i = 16; i < 64; i++) w[i] = w[i - 16] + (rot(w[i - 15],7) ^ rot(w[i - 15],18) ^ (w[i - 15] >> 3)) + w[i - 7] + (rot(w[i - 2],17) ^ rot(w[i - 2],19) ^ (w[i - 2] >> 10));
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7];
        for(int i = 0; i < 64; i++)
        {
            uint32_t t1 = k + (rot(e,6) ^ rot(e,11) ^ rot(e,25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
            uint32_t t2 = (rot(a,2) ^ rot(a,13) ^ rot(a,22)) + ((a & b) ^ (a & c) ^ (b & c));
            k = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e; h[5] += f; h[6] += g; h[7] += k;
    };
    std::ifstream in(file,std::ios::binary);
    if(!in) return "";
    std::vector<unsigned char> buf(1 << 20);
    uint64_t total = 0;
    unsigned char tail[128];
    size_t nt = 0;
    while(in)
    {
        in.read((char *)(buf.data()),(std::streamsize)(buf.size()));
        size_t n = (size_t)(in.gcount());
        total += n;
        size_t i = 0;
        if(nt > 0) { while(nt < 64 && i < n) tail[nt++] = buf[i++]; if(nt == 64) { block(tail); nt = 0; } }
        for(; i + 64 <= n; i += 64) block(buf.data() + i);
        while(i < n) tail[nt++] = buf[i++];
    }
    tail[nt++] = 0x80;
    if(nt > 56) { while(nt < 64) tail[nt++] = 0; block(tail); nt = 0; }
    while(nt < 56) tail[nt++] = 0;
    uint64_t bits = total * 8;
    for(int i = 7; i >= 0; i--) tail[nt++] = (unsigned char)(bits >> (8 * i));
    block(tail);
    char out[65];
    for(int i = 0; i < 8; i++) std::snprintf(out + 8 * i,9,"%08x",h[i]);
    return std::string(out,64);
}

// the file of a model of the catalog when it is there (in one of the folders of models)
inline std::string Downloaded(const Entry & e)
{
    std::error_code ec;
    for(const fs::path & d : ModelDirs()) { fs::path f = d / fhutf8::U8Path(e.file); if(fs::exists(f,ec) && fs::file_size(f,ec) > 0) return fhutf8::PathText(f); }
    return "";
}

// a model of the catalog, downloaded once (into the folder models next to the program, or folder); the file of the model
inline std::string Fetch(const std::string & name, const std::string & folder, std::string & err, const std::function<bool(double,double)> & progress = nullptr)
{
    std::string cerr;
    std::vector<Entry> cat = Catalog(&cerr);
    const Entry * e = Find(cat,name);
    if(e == nullptr)
    {
        err = "No model " + name + " in the catalog (" + (DataDir().empty()? std::string("data/models/catalog.json not found") : fhutf8::PathText(DataDir() / "models" / "catalog.json")) + "):";
        for(const Entry & x : cat) err += " " + x.name;
        if(!cerr.empty()) err += "\n" + cerr;
        return "";
    }
    if(folder.empty()) { std::string f = Downloaded(*e); if(!f.empty()) return f; }
    if(e->url.empty()) { err = "The model " + name + " has no url in " + e->from; return ""; }
    std::error_code ec;
    fs::path dir = folder.empty()? ModelDir() : fhutf8::U8Path(folder);
    fs::create_directories(dir,ec);
    fs::path file = dir / fhutf8::U8Path(e->file);
    if(fs::exists(file,ec) && fs::file_size(file,ec) > 0) return fhutf8::PathText(file);
    fs::path part = file;
    part += ".part";
    fhod::Http h;
    h.allow_insecure = false;
    h.progress = progress;
    h.timeout = 3600;
    if(!fhod::Request(e->url,h,nullptr,fhutf8::PathText(part),err)) { fs::remove(part,ec); err = "The model " + name + " could not be downloaded from " + e->url + ": " + err; return ""; }
    // a zip: the first .onnx in it
    char sig[2] = {0,0};
    { std::ifstream f(part,std::ios::binary); f.read(sig,2); }
    if(sig[0] == 'P' && sig[1] == 'K')
    {
        std::string zip = "/vsizip/" + fhutf8::PathText(part);
        char ** list = VSIReadDirRecursive(zip.c_str());
        std::string inner;
        for(int i = 0; list && list[i]; i++) { std::string x = list[i]; std::string lx = Lower(x); if(lx.size() > 5 && lx.rfind(".onnx") == lx.size() - 5) { inner = x; break; } }
        CSLDestroy(list);
        fs::path un = file;
        un += ".unzip";
        // CPLCopyFile reads through the /vsizip/ path; it is in every GDAL version, VSICopyFile only in newer ones
        if(inner.empty() || CPLCopyFile(fhutf8::PathText(un).c_str(),(zip + "/" + inner).c_str()) != 0)
        { fs::remove(part,ec); fs::remove(un,ec); err = inner.empty()? "The download of " + name + " has no .onnx file" : "Can not unpack " + inner; return ""; }
        fs::remove(part,ec);
        fs::rename(un,part,ec);
    }
    if(!e->sha256.empty())
    {
        std::string got = Sha256(part);
        if(got != e->sha256) { fs::remove(part,ec); err = "The download of " + name + " is not the file of the catalog (SHA-256 " + got + ", expected " + e->sha256 + "): it changed at " + e->url + ", or the download broke"; return ""; }
    }
    fs::rename(part,file,ec);
    if(ec) { err = "Can not write " + fhutf8::PathText(file); return ""; }
    return fhutf8::PathText(file);
}

// the licence, source and training data of a model of the catalog, told when it is downloaded
inline std::string Terms(const Entry & e)
{
    return "Downloaded " + e.name + " from " + e.url + "\n  licence: " + (e.licence.empty()? std::string("not stated") : e.licence) +
           (e.source.empty()? std::string() : "\n  source: " + e.source) + (e.dataset.empty()? std::string() : "\n  trained on: " + e.dataset) +
           "\n  (the model is not part of FastHazard: its licence and the terms of its training data apply to its use)";
}

// a model by its name in the catalog (downloaded when needed), else a file
inline std::string ModelFile(const std::string & model, std::string & err)
{
    std::error_code ec;
    if(!model.empty() && fs::exists(fhutf8::U8Path(model),ec) && !fs::is_directory(fhutf8::U8Path(model),ec)) return model;
    std::vector<Entry> cat = Catalog();
    if(const Entry * e = Find(cat,model))
    {
        bool fresh = Downloaded(*e).empty();
        std::string f = Fetch(model,"",err);
        if(!f.empty() && fresh && asGetActiveContext()) AS_PRINT_STRING(Terms(*e));
        return f;
    }
    for(const fs::path & d : ModelDirs()) { fs::path in = d / fhutf8::U8Path(model); if(fs::exists(in,ec) && !fs::is_directory(in,ec)) return fhutf8::PathText(in); }
    err = "No model " + model + " (a file, or a name of OnnxModels())";
    return "";
}

// --- script functions ------------------------------------------------------------------------------------------------------------

inline std::map<std::string,std::string> Opts(const std::string & t)
{
    std::map<std::string,std::string> o;
    // key=value; separated by ;  a value may hold commas: mean=0.1,0.2,0.3
    for(const std::string & p : fhpar::SplitList(t,';'))
    {
        size_t q = p.find('=');
        if(q == std::string::npos) continue;
        std::string k = fhutf8::ToLower(p.substr(0,q)), v = p.substr(q + 1);
        while(!k.empty() && k.back() == ' ') k.pop_back();
        while(!k.empty() && k.front() == ' ') k.erase(k.begin());
        while(!v.empty() && v.front() == ' ') v.erase(v.begin());
        while(!v.empty() && v.back() == ' ') v.pop_back();
        o[k] = v;
    }
    return o;
}

inline std::string OnnxInfo() { return Describe(Python(true)); }

inline std::string OnnxInspect(const std::string & model, const std::string & options)
{
    std::string err;
    std::string file = ModelFile(model,err);
    Spec s;
    if(file.empty() || !Resolve(file,Opts(options),s,err)) { ScriptSetException("OnnxInspect: " + err); return ""; }
    return Explain(s);
}

inline std::string OnnxCheck(const std::string & model, const CScriptArray * bands, const std::string & options)
{
    std::string err;
    std::string file = ModelFile(model,err);
    Spec s;
    if(file.empty() || !Resolve(file,Opts(options),s,err)) { ScriptSetException("OnnxCheck: " + err); return ""; }
    std::vector<std::string> problems, warnings;
    Check(s,fhgisapi::Maps(bands),problems,warnings);
    std::string t;
    for(const std::string & p : problems) t += "Problem: " + p + "\n";
    for(const std::string & w : warnings) t += "Warning: " + w + "\n";
    return t;
}

inline CScriptArray * OnnxApply(const std::string & model, const CScriptArray * bands, const std::string & options)
{
    std::string err, report;
    std::string file = ModelFile(model,err);
    std::vector<Output> outs;
    if(file.empty() || !Apply(file,fhgisapi::Maps(bands),Opts(options),outs,report,err)) { ScriptSetException("OnnxApply: " + err); return nullptr; }
    std::vector<GeoMapf *> m;
    for(Output & o : outs)
    {
        if(o.shapes) { o.shapes->Destroy(); delete o.shapes; ScriptSetException("OnnxApply: this is a model of object detection: OnnxDetect gives its boxes"); return nullptr; }
        m.push_back(o.map);
    }
    if(!report.empty()) AS_PRINT_STRING(report.back() == '\n'? report.substr(0,report.size() - 1) : report);
    return fhgisapi::Array(m);
}

inline std::string OnnxCard(const std::string & model, const std::string & options)
{
    std::string err;
    std::string file = ModelFile(model,err);
    Spec s;
    if(file.empty() || !Resolve(file,Opts(options),s,err)) { ScriptSetException("OnnxCard: " + err); return ""; }
    fs::path card = fhutf8::U8Path(file);
    card += ".json";
    std::error_code ec;
    if(fs::exists(card,ec)) { ScriptSetException("OnnxCard: " + fhutf8::PathText(card) + " exists (remove it to write a new one)"); return ""; }
    std::ofstream(card,std::ios::binary) << Card(s);
    return fhutf8::PathText(card);
}

inline CScriptArray * OnnxModels()
{
    std::vector<std::string> v;
    for(const Entry & e : Catalog())
        v.push_back(e.name + "\t" + e.task + "\t" + e.title + "\t" + e.licence + "\t" + (Downloaded(e).empty()? "not downloaded" : "downloaded"));
    asIScriptContext * ctx = asGetActiveContext();
    CScriptArray * a = CScriptArray::Create(ctx->GetEngine()->GetTypeInfoByDecl("array<string>"),(asUINT)(v.size()));
    for(size_t i = 0; i < v.size(); i++) *(std::string *)(a->At((asUINT)(i))) = v[i];
    return a;
}

inline ShapeFile * OnnxDetect(const std::string & model, const CScriptArray * bands, const std::string & options)
{
    std::string err, report;
    std::string file = ModelFile(model,err);
    std::map<std::string,std::string> o = Opts(options);
    o["task"] = "detection";
    std::vector<Output> outs;
    if(file.empty() || !Apply(file,fhgisapi::Maps(bands),o,outs,report,err)) { ScriptSetException("OnnxDetect: " + err); return nullptr; }
    if(!report.empty()) AS_PRINT_STRING(report.back() == '\n'? report.substr(0,report.size() - 1) : report);
    return outs.empty()? nullptr : outs[0].shapes;
}

inline std::string OnnxFetch(const std::string & name, const std::string & folder)
{
    std::string err;
    std::vector<Entry> cat = Catalog();
    const Entry * e = Find(cat,name);
    bool fresh = e && (!folder.empty() || Downloaded(*e).empty());
    std::string f = Fetch(name,folder,err);
    if(f.empty()) ScriptSetException("OnnxFetch: " + err);
    else if(fresh) AS_PRINT_STRING(Terms(*e));
    return f;
}

} // namespace fhonnx

// --- tools and script functions ------------------------------------------------------------------------------------------------

// (defined in fhonnx.cpp: the tools are registered in one file, not compiled in every file that includes
// this one)
void FHRegisterOnnxTools();

inline void FHRegisterOnnxScripting(const FHScriptReg & reg)
{
    using namespace fhonnx;
    const char * c = "AI models";
    reg("string OnnxInfo()",FH_SCRIPT_PTR_FUNCTION(OnnxInfo),c,"The Python with onnxruntime that runs ONNX models (or how to install it).");
    reg("string OnnxInspect(const string &in model, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(OnnxInspect),c,
        "What an ONNX model needs and gives, in words: bands and their order, scaling of values, tile size, cell size, classes or super resolution factor, and where each setting comes from. model: a .onnx file or a name of OnnxModels().");
    reg("string OnnxCheck(const string &in model, const array<Map@> &in bands, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(OnnxCheck),c,
        "Problems and warnings of maps for a model (empty: they fit): the number of bands, one grid, the size of cells, the range of values.");
    reg("array<Map@>@ OnnxApply(const string &in model, const array<Map@> &in bands, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(OnnxApply),c,
        "Applies an ONNX model to bands (in the order of the model), in overlapping tiles: classes (and with output=all the probability of every class), a probability and a class (binary), values, or maps with smaller cells (super resolution). "
        "Options (key=value; ...) override the model and its description: tile, overlap, batch, scale, offset, mean, std, resolution, resolution_check, classes, task, activation, threshold, out_scale, device (auto, gpu, cpu).");
    reg("string OnnxCard(const string &in model, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(OnnxCard),c,
        "Writes a description of a model (<model>.onnx.json: a STAC item of the extension mlm) with what is known, to fill in (bands, scaling, cell size, classes); the file.");
    reg("array<string>@ OnnxModels()",FH_SCRIPT_PTR_FUNCTION(OnnxModels),c,"The pre-built models of the catalog (data/models/catalog.json, extended by catalog.json in the folders of models): name, task, title, licence and whether it is downloaded, separated by tabs.");
    reg("Shapes@ OnnxDetect(const string &in model, const array<Map@> &in bands, const string &in options = \"\")",FH_SCRIPT_PTR_FUNCTION(OnnxDetect),c,
        "Object detection with an ONNX model (YOLO v5, v7, v8 and later): boxes as polygons with the attributes class, score, width_m and height_m. Options: conf (the lowest score, 0.5), iou (overlapping boxes merged above it, 0.4), tile, overlap, scale, ...");
    reg("string OnnxFetch(const string &in name, const string &in folder = \"\")",FH_SCRIPT_PTR_FUNCTION(OnnxFetch),c,"Downloads a model of the catalog (once; into the folder of models of the user when folder is empty); the file.");
}

#endif // FHONNX_H
