"""見た目を直した街のデータを作る。convert_city.py などは変えず、色の計算を差し替え、重ね描き用の面を足す(docs/LOOK.md)。
  1. 明かり: 元の式と、場所ごとの明かりの表(light.py)で頂点色を作る。  2. 2枚目の模様: 平均色を掛けたうえで、模様を「2倍の掛け算」(src=dst色, dst=src色)で重ねる。
  3. 足し算の色演算(3, 4): 加算の面を重ねる。  4. 切り抜きの形が2枚目の絵にある面: 2枚目を描き、1枚目は平均色を掛ける。  5. 演算6(絵の透明度で混ぜる)は PVR の decal にする。
usage: convert_fix.py ac|lv|sa|x1f.. OUTDIR [--no-light] [--no-layers] [--jobs 6]      街: OUTDIR/v1/CITY.pak と OUTDIR/CITY.sky   Crazy X: OUTDIR/x??.pak .sky"""
import os, sys, types, collections
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1"); os.environ.setdefault("OMP_NUM_THREADS", "1")
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [HERE, os.path.join(ROOT, "tools", "dc"), os.path.join(ROOT, "tools")]
import numpy as np
import convert_city as cc, gxmd, gxtx, light
from orig import stages
old_shade, old_material, old_levels, old_offsets, old_init, old_second = cc.shade, cc.material, cc.levels, gxtx.offsets, cc.init, cc.second_modulate
OPT = lambda k: k not in os.environ.get("CT3_FIX_OFF", "")
VIRT = 100000                                        # texture number VIRT + t = detail layer made from texture t

def shade(vb, m, A, stat):
    if m.get("layer"):
        c = m["rgba"] if m["rgba"] is not None else np.ones((vb["n"], 4)); return c, gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((vb["n"], 3))
    if not hasattr(A, "light") and hasattr(A, "stage"): A.light = A.stage
    n = vb["n"]; h = m["hdr"]; tag = m["tag"]; nrm = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((n, 3)); vc = bool(tag & 0x10); one = np.ones((n, 4))
    if not OPT("light") or not hasattr(A, "light"): return old_shade(vb, m, A, stat)
    col = lambda k: gxmd.field(vb, k)[:, [2, 1, 0, 3]] / 255.
    if not tag & 2: return (col("col") if vc and "col" in vb["off"] else old_shade(vb, m, A, stat)[0]), nrm
    def pick(k, default, mc):
        x = h[16] >> 8 * k & 255; x = default if x == 255 else x; f = {1: "col", 2: "col2"}.get(x)
        return one * mc if not vc or f is None else col(f) if f in vb["off"] else one * [0, 0, 0, 1]
    am, di = pick(2, 2, cc.rgba(h[12])), pick(1, 1, cc.rgba(h[11])); P = gxmd.field(vb, "pos").astype(float)
    if m.get("at") is not None: P = P * 0 + m["at"]
    a, d, L, _, _ = light.at(TAB(A.light), P); k = np.clip(-(nrm @ L), 0, None)[:, None]; stat["relit"] += 1; s, v = light.lamp(P); q = -(nrm * v).sum(1, keepdims=True); d = d * k + s * np.clip(q, 0, None)
    return np.clip(np.concatenate([cc.rgba(h[14])[:3] + am[:, :3] * a + di[:, :3] * d, di[:, 3:]], 1), 0, 1), nrm
_t = {}
def TAB(n): return _t.setdefault(n, light.table(n))
def material(m):
    if m.get("layer") or m.get("swap"): return m["mat"]
    return old_material(m)
def second(m): return -1 if m.get("layer") else m["swap"] - 1 if m.get("swap") else old_second(m)
cc.shade, cc.material, cc.second_modulate = shade, material, second

def layers(V, O, A):
    """adds the extra faces to every object; V grows by copies of vertex buffers with uv0 = uv1"""
    if not OPT("layers"): return O
    moved = {}
    def buf(k):
        if k not in moved:
            b = V[k]; d = b["data"].copy(); o = b["off"]
            if "uv1" in o: d[:, o["uv0"]:o["uv0"] + 8] = d[:, o["uv1"]:o["uv1"] + 8]
            V.append(dict(b, data=d)); moved[k] = len(V) - 1
        return moved[k]
    out = []; n = collections.Counter()
    for ob in O:
        ms = []
        for m in ob["meshes"]:
            ms.append(m); S = stages(m)
            if len(S) > 1 and S[0][2] == S[1][2] == 2 and S[1][3] == 0 and min(S[0][0], S[1][0]) >= 0 and S[0][0] != S[1][0] and m["tag"] & 0x6000 and "uv1" in V[m["vb"]]["off"]:      # the cut-out is in the second texture: draw that one, times the average colour of the first
                ms[-1] = dict(m, vb=buf(m["vb"]), swap=S[0][0] + 1, mat=(S[1][0], False, S[1][1], 0x20000002)); n["swap"] += 1; continue
            mix = m["tag"] & 0x6000 and (m["hdr"][8] & 127, m["hdr"][8] >> 8 & 127) == (4, 5) and S and S[0][3] == 1 and S[0][2] in (3, 4)
            if not S or S[0][0] < 0 or m["tag"] & 0x6000 and not (m["hdr"][8] >> 8 & 127) == 1 and not mix: continue        # only on solid faces, additive ones, and for the sum also blended ones whose alpha is the vertex alpha
            blend = m["tag"] & 0x6000
            def extra(vb, tex, mode, src, dst, rgba):
                h = list(m["hdr"]); h[8] = h[8] & ~0x7F7F | src | dst << 8; ms.append(dict(m, tag=m["tag"] | 0x2000, hdr=tuple(h), vb=vb, xlu=0, layer=1, rgba=rgba, mat=(tex, False, mode, 0x20002002), tex=[tex] if tex >= 0 else [], stages=()))
            t2 = old_second(m)
            if t2 >= 0 and not blend and "uv1" in V[m["vb"]]["off"]: extra(buf(m["vb"]), VIRT + t2, S[1][1], 2, 2, None); n["detail"] += 1
            if S[0][2] in (3, 4):
                c, _ = shade(V[m["vb"]], m, A, collections.Counter()); ms[-1] = dict(m, white=1); sb = m["hdr"][8] & 127 if blend else 1; extra(m["vb"], -1, 6, sb, 1 if S[0][2] == 3 or blend else 3, c); n["sum"] += 1
            if len(S) > 1 and S[1][0] >= 0 and S[1][2] in (3, 4) and not S[1][1] & 0x400 and not blend and "uv1" in V[m["vb"]]["off"]: extra(buf(m["vb"]), S[1][0], S[1][1], 1, 1 if S[1][2] == 3 else 3, None); n["sum2"] += 1
        out.append(dict(ob, meshes=ms))
    if os.getpid() % 7 == 0: print("   layers", dict(n))
    return out
_shade = shade
def shade2(vb, m, A, stat):
    c, n = _shade(vb, m, A, stat)
    if m.get("white"): c = c.copy(); c[:, :3] = 1
    return c, n
cc.shade = shade2

# --- virtual textures: convert() walks over gxtx.offsets(art); every real texture is followed at VIRT + i by its detail version
class Off(list): pass
def offsets(art): return old_offsets(art)
def detail(lv):
    m = np.maximum(lv[0][..., :3].reshape(-1, 3).mean(0), 1); out = []
    for x in lv: y = x.astype(float).copy(); y[..., :3] = np.clip(y[..., :3] / m * 127.5, 0, 255); y[..., 3] = 255; out.append(np.round(y).astype(np.uint8))
    return out
class Dims(list):
    def __getitem__(s, k): return (*list.__getitem__(s, k - VIRT)[:2], 255, np.zeros(256), np.ones(3) * .5) if isinstance(k, int) and k >= VIRT else list.__getitem__(s, k)
class Raw(list):
    def __getitem__(s, k): return detail(list.__getitem__(s, k - VIRT)) if isinstance(k, int) and k >= VIRT else list.__getitem__(s, k)
def init(bank, A, dims, inner=None):
    (inner or old_init)(bank, A, Dims(dims)); cc.DIM = Dims(dims); cc.O = layers(cc.V, cc.O, A)
def convert(city, A, inner=None):
    """convert_city.convert with our init.  Its local list `raw` is indexed with texture numbers, so the source is run with Raw() in its place"""
    global SRC
    src = SRC; assert "raw = []; dims = []" in src; src = src.replace("raw = []; dims = []", "raw = _Raw(); dims = []").replace("jobs_src(keys, i)", "(lambda s: s - 100000 | 0x8000 if s >= 100000 else s)(jobs_src(keys, i))")
    ns = cc.__dict__; ns["_Raw"] = Raw; ns["init"] = INNER.get("f", init); exec(compile(src, cc.__file__, "exec"), ns, loc := {}); loc["convert"](city, A)
INNER = {}
import inspect
if not hasattr(cc, "_fixed"):      # this file is loaded twice (as the program and as a module)
    cc._fixed = 1; _s = inspect.getsource(cc.convert_object); assert _s.count("if cop == 0x10:") == 1; exec(compile(_s.replace("if cop == 0x10:", "if cop in (0x10, 6):"), cc.__file__, "exec"), cc.__dict__)      # op 6 = blend by texture alpha = the decal mode of the PVR2
SRC = inspect.getsource(cc.convert)
def init_sky(bank, A, dims):
    import convert_scenery as cs; cs.AVG = cs.average(A.scene); cc.V, cc.O, _, _ = cs.scene(A.scene); cc.ARG, cc.DIM = A, Dims(dims)
def init_cx(bk, A, dims):
    import convert_crazyx as cx; CXI(bk, A, dims); cc.DIM = Dims(dims)
    if A.which == "near": cc.O = layers(cc.V, cc.O, A)
try:
    sys.path.append(os.path.join(ROOT, "build", "work_cx2"))
    if any(x[:2] in ("x1", "x2") and x in ("x1a", "x1b", "x1c", "x1d", "x1e", "x1g", "x1h", "x1k", "x2a", "x2c", "x2f") for x in sys.argv + [os.environ.get("CT3_CX2", "")]): import convert_cx2 as _cx; os.environ["CT3_CX2"] = "x1a"      # the later ten stages; the workers see the variable
    else: import convert_crazyx as _cx
    CXI = _cx.init
except Exception: CXI = None

def args(name, out, jobs): return types.SimpleNamespace(light=name, out=out, sun=(.4, .8, .45), sun_scale=.7, ambient_scale=1., emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600., tex_target=None, max_tex=int(os.environ.get("CT3_MAX_TEX", 512)), jobs=jobs)
if __name__ == "__main__":
    A = sys.argv[1:]; jobs = int(A.pop(A.index("--jobs") + 1)) if "--jobs" in A else 6; A = [a for a in A if a != "--jobs"]
    off = [a[5:] for a in A if a.startswith("--no-")]; os.environ["CT3_FIX_OFF"] = ",".join(off); A = [a for a in A if not a.startswith("--no-")]; name, out = A[0], os.path.abspath(A[1]); os.makedirs(out, exist_ok=True)
    import convert_fix as me                          # the worker processes must find the functions in a real module
    if name in light.CITY: me.convert(name, args(name, os.path.join(out, "v1"), jobs))
    else:
        cx = me._cx; load, src = cx.load_col, cx.OUT
        def load_col(n):
            old = cx.OUT; cx.OUT = src
            try: return load(n)
            finally: cx.OUT = old
        cx.load_col = load_col; cx.OUT = out; cx.TMP = os.path.join(out, "tmp"); os.makedirs(cx.TMP, exist_ok=True); me.INNER["f"] = me.init_cx; cc.convert = me.convert; cx.model(name, types.SimpleNamespace(jobs=jobs))
