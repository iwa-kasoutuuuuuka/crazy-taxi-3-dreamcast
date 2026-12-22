"""元データ(bank*.mdl/.art)から、look.c が読む「元の絵」のシーンを作る。材質の規則は default.xbe 0xAA700 / 0xA4710 から(docs/LOOK.md)。
usage: orig.py ac|lv|sa|x1f...|all OUTDIR"""
import os, sys, struct
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [os.path.join(ROOT, "tools", "dc"), os.path.join(ROOT, "tools")]
import numpy as np
import gxmd, gxtx, convert_city as cc, convert_scenery as cs
OV = np.dtype([("p", "<f4", 3), ("uv", "<f4", 4), ("n", "<f4", 3), ("pc", "u1", 4), ("am", "u1", 4), ("di", "u1", 4)])
OM = np.dtype([(k, "<i4") for k in "tex tex1 opc opa op1c op1a mu mv mu1 mv1 flags src dst ref zb obj mesh first count port".split()] + [("c", "<f4", 3), ("r", "<f4"), ("em", "<f4", 3), ("oc", "<f4", 3), ("or_", "<f4"), ("dist", "<f4")])
BLEND, TWO, LIT, BACK, FOLLOW, CITY, NOZ = 1, 2, 4, 8, 16, 32, 64
SUN = np.array((.4, .8, .45))
rgba = lambda w: np.array([w >> 24 & 255, w >> 16 & 255, w >> 8 & 255, w & 255]) / 255.
u8 = lambda x: np.clip(np.round(np.asarray(x) * 255), 0, 255).astype(np.uint8)

def stages(m):
    """[(texture, mode bits, colour op, alpha op)]"""
    st = m["stages"]; i = 0; out = []
    while i < len(st):
        w = st[i]; i += 1
        if w >> 31:
            f = w >> 20 & 0x7FF; e = f & 0x400
            if not e and (not f & 0x22 or not f & 0x44): i += 1
            i += 1; out.append([w & 0xFFFFF if w & 0xFFFFF != 0xFFFFF else -1, f, 2, 2])
        elif w >> 29 == 1 and out: out[-1][2:] = [w & 0xFFF, w >> 12 & 0xFFF]
    return out
def spin(m, a, b, t): s, c = np.sin(t), np.cos(t); p, q = m[a].copy(), m[b].copy(); m[a] = c * p + s * q; m[b] = c * q - s * p
def matrix(it):
    """placement at time 0, as scenery.c place()"""
    m = np.zeros((4, 3)); m[:3] = np.eye(3); m[3] = it["pos"]; T = 2 * np.pi / 65536
    if it["flags"] & (cs.LAMP_BASE | cs.LAMP_HEAD): spin(m, 2, 0, np.radians(165))
    elif it["ang"]: spin(m, 2, 0, it["ang"] * T)
    if it["flags"] & cs.LAMP_HEAD: m[3, 1] += 8.5; spin(m, 1, 2, np.radians(70))
    m[:3] *= np.array(it["scale"])[:, None]; return m

class Scene:
    def __init__(s): s.V, s.M, s.T, s.nv, s.stat = [], [], [], 0, {}
    def bank(s, n):
        vb, ob, _ = gxmd.parse(open(f"{ROOT}/extracted/Media/bank{n}.mdl", "rb").read()); art = open(f"{ROOT}/extracted/Media/bank{n}.art", "rb").read(); es = gxtx.offsets(art); base = len(s.T)
        L = [cc.levels(art, e) for e in es]
        for l in L:
            while l[-1].shape[0] == 1 and l[-1].shape[1] == 1 and len(l) > 1 and l[-2].shape[:2] == (1, 1): l.pop()
        s.T += L; s.mean = [l[0][..., :3].reshape(-1, 3).mean(0) / 255 for l in L]; return vb, ob, base
    def add(s, vb, ob, base, oi, flags, mat=None, dist=0., only=None):
        for mi, m in enumerate(ob["meshes"]):
            T = gxmd.tris(m)
            if not len(T) or only is not None and mi not in only: continue
            B = vb[m["vb"]]; q = T.ravel(); h = m["hdr"]; tag = m["tag"]; o = B["off"]; v = np.zeros(len(q), OV); one = np.ones((len(q), 4)); n = gxmd.field(B, "nrm")[q].astype(float) if "nrm" in o else np.zeros((len(q), 3))
            col = lambda k: gxmd.field(B, k)[q][:, [2, 1, 0, 3]] / 255.
            vc = tag & 0x10 and "col" in o; c1 = col("col") if vc else None; c2 = col("col2") if vc and "col2" in o else None
            src = [h[16] >> 8 * k & 255 for k in range(4)]; di, am, em = rgba(h[11]), rgba(h[12]), rgba(h[14])
            def pick(k, default, mc):
                x = src[k] if src[k] != 255 else default
                if not vc or x == 0: return one * mc
                if x == 1: return c1
                if c2 is None: s.stat["no_col2_%d" % k] = s.stat.get("no_col2_%d" % k, 0) + 1; return one * [0, 0, 0, 1]
                return c2
            if tag & 2: v["am"], v["di"] = u8(pick(2, 2, am)), u8(pick(1, 1, di))
            else: v["am"] = u8(c1 if vc else one)
            v["pc"] = u8(c1 if vc else np.concatenate([am[:3] + em[:3] + di[:3] * (np.clip(n @ SUN, 0, None)[:, None] if "nrm" in o else 1.) * .7, one[:, :1] * di[3]], 1))
            S = stages(m); r = np.zeros((), OM); r["tex"] = r["tex1"] = -1; r["opc"] = r["opa"] = r["op1c"] = r["op1a"] = 2
            wrap = lambda f: [(1 if f & 8 else 0) if f & 2 else 2, (1 if f & 16 else 0) if f & 4 else 2]; P = gxmd.field(B, "pos")[q].astype(float); env = np.stack([.5 + .5 * n[:, 0], .5 - .5 * n[:, 1]], 1)
            get = lambda k: np.nan_to_num(gxmd.field(B, k)[q].astype(float), nan=0, posinf=0, neginf=0) if k in o else np.zeros((len(q), 2))
            def tiles(u, w):          # whole tiles off, so that float32 keeps its precision
                u = u.reshape(-1, 3, 2); return (u - np.floor(u.min(1, keepdims=True) / 2) * 2 * [w[0] != 2, w[1] != 2]).reshape(-1, 2)
            if S and S[0][0] >= 0:
                t, f, co, ao = S[0]; w = wrap(f); r["tex"] = t + base; r["opc"], r["opa"] = co, ao; r["mu"], r["mv"] = w; v["uv"][:, :2] = tiles(env if f & 0x400 else get("uv0"), w)
                if len(S) > 1 and S[1][0] >= 0:
                    t, f, co, ao = S[1]; w = wrap(f); r["tex1"] = t + base; r["op1c"], r["op1a"] = co, ao; r["mu1"], r["mv1"] = w; v["uv"][:, 2:] = tiles(env if f & 0x400 else get("uv1"), w)
                if S[1:] and S[1][2] in (8, 9): r["tex1"] = -1              # colour ops 8, 9: not understood (docs/LOOK.md); the stage is left out, as in the port
                for x in S[:2]: s.stat["op%x/%x" % tuple(x[2:])] = s.stat.get("op%x/%x" % tuple(x[2:]), 0) + 1
            fl = flags | (BLEND if tag & 0x6000 else 0) | (TWO if tag & 0x40 else 0) | (LIT if tag & 2 else 0) | (NOZ if tag & 0x80 else 0); sb, db = [{8: 2, 9: 3}.get(x, x if x < 8 else 1) for x in (h[8] & 127, h[8] >> 8 & 127)]
            r["src"], r["dst"], r["ref"], r["zb"] = sb, db, m["xlu"], h[9] & 31 if tag & 0x1000 else 0
            # which list the port's converter picks (convert_city.py): 0 opaque, 1 punch-through, 2 translucent
            port = 2
            if not fl & BLEND: port = 0
            elif (sb, db) == (4, 5):
                a = v["pc"][:, 3]; ta = r["tex"] >= 0 and S[0][3] != 1; tx = s.T[r["tex"]][0][..., 3].astype(int) if ta else np.array([255])
                if (S and S[0][3] != 0 or not S) and a.max() == 0: port = 3
                elif a.min() == 255 and tx.min() == 255: port = 0
                elif m["xlu"] and a.min() == 255 and ((tx >= m["xlu"]) & (tx < 192)).sum() <= .10 * max(1, (tx >= m["xlu"]).sum()): port = 1
            r["port"] = port
            if mat is not None: P = P @ mat[:3] + mat[3]; k = mat[:3] / np.maximum(np.linalg.norm(mat[:3], axis=1, keepdims=True), 1e-9); n = n @ k
            v["p"], v["n"] = P, n; c = (P.min(0) + P.max(0)) / 2; r["c"], r["r"] = c, np.linalg.norm(P - c, axis=1).max(); b = ob["bound"]; r["oc"], r["or_"] = (b[:3], b[3]) if mat is None else (mat[3], 0); r["em"] = em[:3]; r["dist"] = dist
            r["flags"], r["obj"], r["mesh"], r["first"], r["count"] = fl, oi, mi, s.nv, len(q); s.V.append(v); s.M.append(r); s.nv += len(q)
    def save(s, path):
        used = sorted({int(m[k]) for m in s.M for k in ("tex", "tex1")} - {-1}); at = {t: i for i, t in enumerate(used)}; M = np.array(s.M, OM)
        for k in ("tex", "tex1"): M[k] = [at.get(int(t), -1) for t in M[k]]
        # opaque first, small depth bias first; otherwise file order
        rec, data, off = b"", [], 0
        for t in used:
            l = [x for x in s.T[t]]; h, w = l[0].shape[:2]; k = 0
            while k < len(l) and l[k].shape[:2] == (max(1, h >> k), max(1, w >> k)): k += 1
            l = l[:min(k, 12)]; rec += struct.pack("<3iI", w, h, len(l), off); b = b"".join(x.astype(np.uint8).tobytes() for x in l); data.append(b); off += len(b)
        vo = 32 + M.nbytes + len(rec); to = vo + s.nv * OV.itemsize
        with open(path, "wb") as f: f.write(struct.pack("<4s7i", b"ORIG", len(used), len(M), s.nv, vo, to, OM.itemsize, OV.itemsize)); f.write(M.tobytes()); f.write(rec); [f.write(x.tobytes()) for x in s.V]; f.write(b"".join(data))
        print(path, "meshes", len(M), "vertices", s.nv, "textures", len(used), "MB %.0f" % ((to + off) / 1e6), s.stat)

def make(name, out):
    s = Scene()
    if name in cs.BANK:
        vb, ob, base = s.bank(cs.BANK[name])
        for it in cs.SCENE[name]: s.add(vb, ob[it["obj"]], base, 0x10000 + it["obj"], (BACK if it["flags"] & cs.BACK else 0) | (FOLLOW if it["flags"] & cs.FOLLOW else 0), matrix(it), it["dist"])
        vb, ob, base = s.bank({"ac": 10, "lv": 11, "sa": 12}[name])
        for i, o in enumerate(ob): s.add(vb, o, base, i, CITY)
    else:
        import convert_crazyx as cx
        st = cx.STAGE[name][0]; bk, oi = cx.course(st)
        if st in cx.DOME: vb, ob, base = s.bank(23); s.add(vb, ob[cx.DOME[st]], base, 0x10000 + cx.DOME[st], BACK)
        vb, ob, base = s.bank(bk); s.add(vb, ob[oi], base, oi, 0)
    s.save(os.path.join(out, name + ".org"))
if __name__ == "__main__":
    os.makedirs(sys.argv[2], exist_ok=True)
    for n in ["ac", "lv", "sa", "x1f", "x1i", "x1j", "x1l", "x2b", "x2d", "x2e", "x2g", "x2h", "x2i", "x2j"] if sys.argv[1] == "all" else [sys.argv[1]]: make(n, sys.argv[2])
