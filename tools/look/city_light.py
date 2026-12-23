"""city_light.py CITY PACK OUT [--jobs 4]      puts into every chunk of a city pack what the light does to its vertices, so that the city can be lit by the zone the taxi is in (docs/LOOK2.md 8)
The original lights the whole picture with the light at the taxi (0x13610).  Colour of a vertex = min(1, S + A * ambient + D * diffuse) * T, where S (own colour + the fixed lamp), A, D (colour * angle to the light)
and T (average colour of a second texture) depend on the vertex only.  convert_object of convert_city.py runs three times with S, A and D in place of the colour; the vertices of PACK are found again by place, uv and colour.
Behind the vertices of a chunk (ctpk2_light_t in ctpack2.h): "LITE", u16 entries, u16 0, 6 * i16 0x7fff, 12 bytes 0; entries of 12 bytes: S, A, D, T as r g b, 0..255 (S, A, D already times T); one byte for every vertex: its entry.
Everything else in the pack stays as it is; the chunks keep their numbers and their order in the file, so .zon and .lit files stay valid."""
import os, sys, struct
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [HERE, os.path.join(ROOT, "tools", "dc"), os.path.join(ROOT, "tools")]
import numpy as np
from multiprocessing import Pool
import convert_fix as cf, convert_city as cc, light, gxmd, gxtx
V2 = np.dtype([("p", "<i2", 3), ("cmd", "<u2"), ("uv", "<i2", 2), ("argb", "<u4")]); MODE = 0
HDR_LIGHT = 120                                      # ctpk_header_t.reserved[1]: bytes the player may keep more in memory

def shade(vb, m, A, stat):
    """like convert_fix.shade2, but gives S, A or D"""
    if m.get("layer") or not m["tag"] & 2:               # the light does not act on it; a layer with its own colour got S, A or D in layers()
        c, nrm = cf._shade(vb, m, A, stat); own = m.get("layer") and m["rgba"] is not None; c = c.copy()
        if m.get("white"): c[:, :3] = 1
        if MODE and not own: c[:, :3] = 0
        return c, nrm
    n = vb["n"]; h = m["hdr"]; nrm = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((n, 3)); vc = bool(m["tag"] & 0x10); one = np.ones((n, 4))
    def pick(k, default, mc):
        x = h[16] >> 8 * k & 255; x = default if x == 255 else x; f = {1: "col", 2: "col2"}.get(x)
        return one * mc if not vc or f is None else gxmd.field(vb, f)[:, [2, 1, 0, 3]] / 255. if f in vb["off"] else one * [0, 0, 0, 1]
    am, di = pick(2, 2, cc.rgba(h[12])), pick(1, 1, cc.rgba(h[11])); P = gxmd.field(vb, "pos").astype(float)
    if m.get("at") is not None: P = P * 0 + m["at"]
    if m.get("white"): return np.concatenate([one[:, :3] * (MODE == 0), di[:, 3:]], 1), nrm
    L = light.at(cf.TAB(A.light), P[:1])[2]; s, v = light.lamp(P); q = np.clip(-(nrm * v).sum(1, keepdims=True), 0, None)
    c = cc.rgba(h[14])[:3] + di[:, :3] * s * q if MODE == 0 else am[:, :3] if MODE == 1 else di[:, :3] * np.clip(-(nrm @ L), 0, None)[:, None]
    return np.concatenate([c, di[:, 3:]], 1), nrm

def setup(city):
    global DIM, ARG, SRC
    bank, _ = cc.CITY[city]; art = open(os.path.join(ROOT, f"extracted/Media/bank{bank}.art"), "rb").read(); dims = []
    for e in gxtx.offsets(art):
        im = cc.levels(art, e)[0]; a = im[..., 3].astype(int); soft = np.zeros(256)
        for r in range(256): soft[r] = ((a >= r) & (a < 192)).sum() / max(1, (a >= r).sum())
        dims.append((im.shape[1], im.shape[0], int(a.min()), soft, im[..., :3].reshape(-1, 3).mean(0) / 255.))
    DIM, ARG = dims, cf.args(city, "", 1); s = open(cc.__file__, encoding="utf-8").read(); s = s[s.index("def convert_object("):s.index("# ------", s.index("def convert_object("))]
    s = s.replace("if cop == 0x10:", "if cop in (0x10, 6):").replace("def convert_object(", "def parts_of("); i = s.index("    def planes(q):"); s = s[:i] + "    return org, scale, parts\n"
    s = s.replace("elif cop == 0: col[:, :3] = 1", "elif cop == 0: col[:, :3] = _mode() == 0"); a = "col[:, :3] *= DIM[t2][4]"; assert s.count(a) == 1 and "_mode()" in s
    s = s.replace(a, "tint = DIM[t2][4]").replace("        decal = False\n", "        decal = False; tint = np.ones(3)\n").replace("c=col[ids, :3],", "c=col[ids, :3], tint=np.repeat(np.asarray(tint, float)[None], len(ids), 0),"); assert s.count("tint=") == 1
    cc._mode = lambda: MODE; exec(compile(s, cc.__file__, "exec"), cc.__dict__)

def begin(city, pack):
    global JOB, STATE
    JOB, STATE = (city, pack), None
def really_begin(city, pack):                          # in the first job, not when the process starts: an error there would start processes for ever
    global STATE, B, DIR
    setup(city); cc.shade = cf.shade = shade; STATE = []; g = globals(); B = open(pack, "rb").read(); DIR = struct.unpack_from("<2I", B, 16)
    for g["MODE"] in (0, 1, 2): cf.init(cc.CITY[city][0], ARG, DIM); STATE.append((cc.V, cc.O))

def vertices(i):
    at = DIR[1] + 64 * i; sc, = struct.unpack_from("<f", B, at + 12); off, size, _, _, oi = struct.unpack_from("<3I2H", B, at + 32); c = B[off:off + size]; nm = sum(struct.unpack_from("<3H", c, 6)); co, vo, _, nv, _ = struct.unpack_from("<5I", c, 12)
    v = np.frombuffer(c, V2, nv, vo); first = [struct.unpack_from("<I", c, 32 + 32 * k + 16)[0] for k in range(nm)] + [nv]; ex = np.zeros((nv, 2)); lst = np.zeros(nv, int); n = struct.unpack_from("<3H", c, 6)
    for k in range(nm): ue, ve = struct.unpack_from("<2b", c, 32 + 32 * k + 20); ex[first[k]:first[k + 1]] = 2. ** ue, 2. ** ve; lst[first[k]:first[k + 1]] = 0 if k < n[0] else 1 if k < n[0] + n[1] else 2
    return oi, sc, v, v["uv"] * ex, lst, struct.unpack_from("<3f", B, at)

def one(i):
    global MODE
    if STATE is None: really_begin(*JOB)
    oi, sc, v, uv, lst, org_ = vertices(i); R = []
    for MODE in (0, 1, 2): cc.V, cc.O = STATE[MODE]; cc.ARG, cc.DIM = ARG, cf.Dims(DIM); R.append(cc.parts_of(oi))
    org, scale, _ = R[0]; assert scale == sc and np.abs(org - org_).max() < 1e-3
    cat = lambda k, r=0: np.concatenate([q[k] for q in R[r][2]]); assert [len(q["p"]) for q in R[0][2]] == [len(q["p"]) for q in R[1][2]] == [len(q["p"]) for q in R[2][2]]
    p = np.round((cat("p") - org) / scale).astype(np.int64); u = cat("uv"); L = np.concatenate([np.full(len(q["p"]), q["key"][0]) for q in R[0][2]]); S, A, D, T = cat("c"), cat("c", 1), cat("c", 2), cat("tint")
    am, di, _, _, _ = light.at(cf.TAB(ARG.light), p * scale + org); base = np.clip(S + A * am + D * di, 0, 1) * T; code = lambda q, l: ((q[:, 0] + 32768) << 34) | ((q[:, 1] + 32768) << 18) | ((q[:, 2] + 32768) << 2) | l
    key = code(p, L); o = np.argsort(key, kind="stable"); ks = key[o]; kv = code(v["p"].astype(np.int64), lst); lo, hi = np.searchsorted(ks, kv), np.searchsorted(ks, kv, "right"); assert (hi > lo).all(), (i, "vertices not found", int((hi == lo).sum()))
    c = np.stack([v["argb"] >> s & 255 for s in (16, 8, 0)], 1) / 255.; best = np.full(len(v), 1e9); pick = np.zeros(len(v), int); r = lo.copy()
    while (m := r < hi).any():                       # all vertices at the same place: nearest colour, then uv
        j = o[r[m]]; du = u[j] - uv[m]; e = np.abs(base[j] - c[m]).max(1) + 1e-3 * np.minimum(np.abs(du - np.round(du)).max(1), 1); b = e < best[m]; w = np.nonzero(m)[0][b]; best[w] = e[b]; pick[w] = j[b]; r += 1
    e = np.concatenate([S, A, D, T], 1); e[:, :9] *= np.tile(T, 3); return i, np.round(np.clip(e[pick], 0, 1) * 255).astype(np.uint8), np.abs(base[pick] - c).max(1)
if __name__ == "__main__":
    a = sys.argv[1:]; jobs = int(a.pop(a.index("--jobs") + 1)) if "--jobs" in a else 4; a = [x for x in a if x != "--jobs"]; import city_light as me
    n, = struct.unpack_from("<I", open(a[1], "rb").read(20), 16)
    with Pool(jobs, me.begin, (a[0], a[1])) as pool: R = pool.map(me.one, range(n), 4)
    err = np.concatenate([r[2] for r in R]) * 255; nu = np.array([len(np.unique(r[1], axis=0)) for r in R])
    print("vertices", len(err), "colour error of the match, levels: mean %.2f p99 %.1f max %.1f, over 12: %d" % (err.mean(), np.percentile(err, 99), err.max(), (err > 12).sum()), "| entries per chunk: median %d p90 %d max %d sum %d, chunks over 256: %d; all different entries %d" % (np.median(nu), np.percentile(nu, 90), nu.max(), nu.sum(), (nu > 256).sum(), len(np.unique(np.concatenate([r[1] for r in R]), axis=0))))
    src = open(a[1], "rb").read(); n, do = struct.unpack_from("<2I", src, 16); cho, = struct.unpack_from("<I", src, 40); out = bytearray(src[:cho]); worst = 0; big = 0; off = cho; more = 0
    for i in sorted(range(n), key=lambda i: struct.unpack_from("<I", src, do + 64 * i + 32)[0]):
        o, size = struct.unpack_from("<2I", src, do + 64 * i + 32); c = bytearray(src[o:o + size]); e = R[i][1]
        if e[:, 3:9].any():                          # the light acts on something
            q, u, k = 2, None, None
            while u is None or len(u) > 256:         # near entries become one: steps of 2 levels, more where a chunk has too many
                _, k = np.unique(np.round(e / q).astype(np.uint8), axis=0, return_inverse=True); k = k.ravel(); m = k.max() + 1; u = np.zeros((m, 12)); np.add.at(u, k, e); u = np.round(u / np.bincount(k)[:, None]).astype(np.uint8); q += 1
            worst = max(worst, int(np.abs(u[k].astype(int) - e).max())); c += struct.pack("<4s2H6h12x", b"LITE", len(u), 0, *[0x7FFF] * 6) + u.tobytes() + k.astype(np.uint8).tobytes(); c += bytes(-len(c) % 32); struct.pack_into("<I", c, 28, len(c))
        more += len(c) - size; big = max(big, len(c)); struct.pack_into("<2I", out, do + 64 * i + 32, off, len(c)); out += c; out += bytes(-len(out) % 2048); off = len(out)
    extra = (4 << 20) * more // sum(struct.unpack_from("<I", src, do + 64 * i + 36)[0] for i in range(n)) + 32768 & ~2047; struct.pack_into("<I", out, 12, len(out)); struct.pack_into("<I", out, HDR_LIGHT, extra); struct.pack_into("<I", out, 44, big); open(a[2], "wb").write(out)
    print("pack %d -> %d bytes, chunks +%d; entries differ by at most %d levels" % (len(src), len(out), more, worst))
