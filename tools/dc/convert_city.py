"""Crazy Taxi 3 city bank (GXMD + GXTX) -> Dreamcast city pack (.pak).  Format: docs/DCPACK.md, C view: src/dc/ctpack.h
usage: convert_city.py ac|lv|sa|all [--out DIR] [--sun X Y Z] [--sun-scale .7] [--ambient-scale 1] [--emissive-scale 1]
       [--lit-baked 0] [--pos-scale auto|1/8] [--split-normals 0] [--merge-radius 600] [--tex-target 3000000] [--max-tex 512] [--jobs N]"""
import os
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1"); os.environ.setdefault("OMP_NUM_THREADS", "1")
import sys, argparse, struct, hashlib, collections, subprocess, time, json
from fractions import Fraction
from multiprocessing import Pool
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path.insert(0, os.path.dirname(HERE))
import numpy as np
from PIL import Image
import gxmd, gxtx

CITY = {"ac": (10, 6000.0), "lv": (11, 4000.0), "sa": (12, 5000.0), "car": (40, 100.0)}
SECTOR, VERSION = 2048, 1
OP, PT, TR = 0, 1, 2
NOTEX = 0xFFFF
PT_REF = 128
TEXEL_FRACTION = 8                      # a UV step may be at most 1/8 texel
VTX = np.dtype([("p", "<i2", 3), ("rgb", "<u2"), ("uv", "<i2", 2), ("a", "u1"), ("n", "i1", 3)])
MESH = struct.Struct("<3hH2f2I2HH6B2H2I")   # 48 bytes
CHUNKHDR = struct.Struct("<4s4H5I")       # 32 bytes
DIR = struct.Struct("<8f3I2H4I")          # 64 bytes
TEXREC = struct.Struct("<4I4H2BHI")       # 32 bytes
HDR = struct.Struct("<4s2H4s13If3f3f3f3f2I")
assert VTX.itemsize == 16 and MESH.size == 48 and CHUNKHDR.size == 32 and DIR.size == 64 and TEXREC.size == 32 and HDR.size <= 128

# ---------------------------------------------------------------- material state (rules read from default.xbe 0xAA700 / 0xA4710)
def material(m):
    st = m["stages"]; tex = -1; env = False; mode = 0x006; first = None; i = 0
    while i < len(st):
        w = st[i]; i += 1
        if w >> 31:
            f = (w >> 20) & 0xFFF; e = bool(f & 0x400)
            if not e and (f & 0x22) in (0,) or not e and (f & 0x44) in (0,): i += 1      # border colour word
            i += 1                                                                       # sampler word
            if tex < 0 and w & 0xFFFFF != 0xFFFFF: tex, env, mode = w & 0xFFFFF, e, f & 0xFF
        elif w >> 29 == 1 and first is None: first = w
    return tex, env, mode, first

def second_modulate(m):
    """texture index of the second stage when it is a plain (not environment) texture multiplied onto the first, else -1"""
    st = m["stages"]; i = 0; seen = []
    while i < len(st):
        w = st[i]; i += 1
        if w >> 31:
            f = (w >> 20) & 0xFFF; e = bool(f & 0x400)
            if not e and ((f & 0x22) == 0 or (f & 0x44) == 0): i += 1
            i += 1; seen.append([w & 0xFFFFF, e, None])
        elif w >> 29 == 1 and seen and seen[-1][2] is None: seen[-1][2] = w & 0xFFF
    return seen[1][0] if len(seen) > 1 and not seen[1][1] and seen[1][2] == 2 and seen[1][0] != 0xFFFFF else -1

def addr_mode(f):
    """PVR2 flip/clamp bits: 1 clamp V, 2 clamp U, 4 flip V, 8 flip U"""
    r = 0
    if f & 2: r |= 8 if f & 8 else 0
    else: r |= 2
    if f & 4: r |= 4 if f & 16 else 0
    else: r |= 1
    return r

def rgba(w): return np.array([w >> 24 & 255, w >> 16 & 255, w >> 8 & 255, w & 255]) / 255.0

FIXED = os.environ.get("CT3_FIXED_LIGHT") == "1"         # what stands still (sky, sea, cities, things of Crazy X): one light for all, never lit by the program. Cars, people and props of the cities are lit where they are (light.c)
def ndl45(ny):
    """max(0, N.L) for a light 45 degrees high, averaged over all headings of the thing"""
    f = np.linspace(0, np.pi, 33)[:, None]; ny = np.clip(np.asarray(ny, float), -1, 1); h = np.sqrt(1 - ny * ny); return np.maximum(0, .70710678 * (ny + h * np.cos(f))).mean(0)
def lit(m):
    e = rgba(m["hdr"][14])[:3].mean(); return not FIXED and bool(m["tag"] & 2) and e <= .5 * (e + .75 * rgba(m["hdr"][12])[:3].mean() + .3 * rgba(m["hdr"][11])[:3].mean())
def shade_ac(vb, m, up=None):
    n = vb["n"]; h = m["hdr"]; nrm = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((n, 3)); vc = bool(m["tag"] & 0x10); one = np.ones((n, 4)); col = lambda k: gxmd.field(vb, k)[:, [2, 1, 0, 3]] / 255.
    def pick(k, x0, mc):
        x = h[16] >> 8 * k & 255; x = x0 if x == 255 else x; f = {1: "col", 2: "col2"}.get(x); return one * mc if not vc or f is None else col(f) if f in vb["off"] else one * [0, 0, 0, 1]
    am, di = pick(2, 2, rgba(h[12])), pick(1, 1, rgba(h[11])); k = ndl45(nrm @ up if up is not None else nrm[:, 1])[:, None]
    return np.clip(np.concatenate([rgba(h[14])[:3] + am[:, :3] * .75 + di[:, :3] * .9 * k, di[:, 3:]], 1), 0, 1), nrm
def shade(vb, m, A, stat):
    """float RGBA per vertex of the buffer, lighting baked"""
    if m["tag"] & 2 and not FIXED: return shade_ac(vb, m)
    n = vb["n"]; baked = bool(m["tag"] & 0x10) and "col" in vb["off"]; h = m["hdr"]
    nrm = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((n, 3))
    L = np.array(A.sun, float); k = np.clip(nrm @ L, 0, None)[:, None] * A.sun_scale if "nrm" in vb["off"] else np.full((n, 1), A.sun_scale)
    if baked:
        c = gxmd.field(vb, "col")[:, [2, 1, 0, 3]] / 255.0; stat["baked"] += 1
        if A.lit_baked and m["tag"] & 2:                                # both bits: vertex colour is only the ambient source
            d = c[:, :3] if h[16] >> 8 & 255 == 1 else rgba(h[11])[:3]; c = np.concatenate([c[:, :3] + d * k + rgba(h[14])[:3] * A.emissive_scale, c[:, 3:]], 1)
    else:
        stat["lit"] += 1; di, am, em = rgba(h[11]), rgba(h[12]), rgba(h[14])
        c = np.concatenate([am[:3] * A.ambient_scale + em[:3] * A.emissive_scale + di[:3] * k, np.full((n, 1), di[3])], 1)
    return np.clip(c, 0, 1), nrm

# ---------------------------------------------------------------- strips
def stripify(T):
    """greedy strips from an oriented triangle list; returns list of index lists (winding preserved)"""
    T = [tuple(t) for t in T.tolist()]; edge = collections.defaultdict(list); used = [False] * len(T); out = []
    for i, (a, b, c) in enumerate(T): edge[a, b].append((i, c)); edge[b, c].append((i, a)); edge[c, a].append((i, b))
    def free(e, mine):
        for i, w in edge.get(e, ()):
            if not used[i] and i not in mine: return i, w
    deg = lambda i: sum(free((q, p), {i}) is not None for p, q in ((T[i][0], T[i][1]), (T[i][1], T[i][2]), (T[i][2], T[i][0])))
    for i in sorted(range(len(T)), key=deg):
        if used[i]: continue
        best = None; a, b, c = T[i]
        for s in ([a, b, c], [b, c, a], [c, a, b]):
            s = list(s); mine = {i}
            while True:
                e = (s[-1], s[-2]) if len(s) & 1 else (s[-2], s[-1])     # shared edge as the neighbour sees it
                r = free(e, mine)
                if r is None: break
                mine.add(r[0]); s.append(r[1])
            if best is None or len(s) > len(best[0]): best = s, mine
        for j in best[1]: used[j] = True
        out.append(best[0])
    return out

def strip_tris(s):
    return [(s[i], s[i + 1], s[i + 2]) if not i & 1 else (s[i + 1], s[i], s[i + 2]) for i in range(len(s) - 2)]

# ---------------------------------------------------------------- one object -> one chunk
def init(bank, A, dims):
    global V, O, ARG, DIM
    V, O, _ = gxmd.parse(open(os.path.join(ROOT, f"extracted/Media/bank{bank}.mdl"), "rb").read()); ARG, DIM = A, dims

def pow2_at_least(x): return 2.0 ** np.ceil(np.log2(max(x, 1e-30)))

def convert_object(oi):
    A = ARG; ob = O[oi]; st = collections.Counter(); parts = []; used = []
    for m in ob["meshes"]:
        T = gxmd.tris(m)
        if len(T): used.append(gxmd.field(V[m["vb"]], "pos")[np.unique(T)])
    if not used: return oi, None, st, 0, 0, []
    P = np.concatenate(used); lo, hi = P.min(0).astype(float), P.max(0).astype(float); c = (lo + hi) / 2
    scale = float(Fraction(A.pos_scale)) if A.pos_scale != "auto" else pow2_at_least(((hi - lo).max() / 2 + 1) / 32767)
    org = np.round(c / scale) * scale; assert np.abs(P - org).max() / scale < 32767.5
    needs = []
    for m in ob["meshes"]:
        T = gxmd.tris(m)
        if not len(T): st["empty_mesh"] += 1; continue
        vb = V[m["vb"]]; tex, env, mode, op = material(m); cop, aop = (op & 0xFFF, op >> 12 & 0xFFF) if op else (2, 2)
        if len(m["tex"]) > 1: st["second_texture_dropped"] += 1
        col, nrm = shade(vb, m, A, st); pos = gxmd.field(vb, "pos").astype(float)
        decal = False
        if tex >= 0:
            if cop == 0x10: decal, aop = True, 1; st["decal_env"] += 1
            elif cop == 0: col[:, :3] = 1
            elif cop == 1: tex = -1
            elif cop != 2: st["colour_op_%x_as_modulate" % cop] += 1
        t2 = second_modulate(m)
        if t2 >= 0 and tex >= 0: col[:, :3] *= DIM[t2][4]; st["second_texture_baked"] += 1       # average colour only
        ta, va = tex >= 0 and aop != 1, tex < 0 or aop != 0
        blend = bool(m["tag"] & 0x6000); src, dst, ref = m["hdr"][8] & 0x7F, m["hdr"][8] >> 8 & 0x7F, m["xlu"]
        alpha = np.round(col[:, 3] * 255).astype(int) if va else np.full(vb["n"], 255); used_a = alpha[np.unique(T)]
        amin = DIM[tex][2] if ta else 255; lst, kind = TR, ("tr", 0)
        if not blend: lst = OP
        elif (src, dst) == (4, 5):
            if used_a.max() == 0: st["invisible_dropped"] += 1; continue
            if used_a.min() == 255 and amin == 255: lst = OP; st["blend_to_opaque"] += 1
            elif ref and used_a.min() == 255 and DIM[tex][3][ref] <= .10: lst = PT
        if lst == OP: kind, alpha, src, dst = ("op", 0), np.full(vb["n"], 255), 1, 0
        elif lst == PT: kind, src, dst = ("pt", ref), 1, 0
        else:
            if not ta or amin == 255: kind = ("op", 0)
            elif ref: kind = ("tr", int(min(255, ref * 255 // max(1, used_a.max()))))
            src, dst = [{0: 0, 1: 1, 2: 2, 3: 3, 4: 4, 5: 5, 6: 6, 7: 7, 8: 2, 9: 3}.get(x, 1) for x in (src, dst)]
        st["mesh_%s" % ("op", "pt", "tr")[lst]] += 1; st["tris_in"] += len(T)
        uv = np.zeros((vb["n"], 2)); am = 0
        if tex >= 0:
            uv = gxmd.field(vb, "uv0").astype(float) if "uv0" in vb["off"] else uv
            if env: uv = np.stack([.5 + .5 * nrm[:, 0], .5 - .5 * nrm[:, 1]], 1); st["envmap_static"] += 1
            else: am = addr_mode(mode)
            bad = ~np.isfinite(uv); st["nonfinite_uv"] += int(bad[np.unique(T)].any(1).sum()); uv = np.where(bad, 0, uv)
        zb = m["hdr"][9] & 31 if m["tag"] & 0x1000 else 0
        key = (lst, (tex,) + kind if tex >= 0 else None, src, dst, 2 if decal else 3 if lst == TR else 1, am, zb, int(bool(m["tag"] & 0x40)) | (2 if lit(m) else 0))
        # UV: move whole tiles off, split into tile bins if s16 cannot hold 1/8 texel
        W = np.array(DIM[tex][:2], float) if tex >= 0 else np.ones(2); per = np.array([2. if am & 8 else 1., 2. if am & 4 else 1.]); wrap = np.array([not am & 2, not am & 1])
        want = 2.0 ** np.floor(np.log2(1 / (TEXEL_FRACTION * W))); room = 32766 * want * 2; tv = uv[T]
        bins = np.zeros(len(T), np.int64)
        for ax in (0, 1):
            t0, t1 = tv[..., ax].min(1), tv[..., ax].max(1)
            if wrap[ax] and t1.max() - t0.min() > room[ax] - 4:
                b = np.floor(((t0 + t1) / 2 - t0.min()) / (room[ax] / 2)).astype(np.int64); bins = bins * 4096 + b
        ub = np.unique(bins); st["uv_split_parts"] += len(ub) - 1
        for b in ub:
            S = T[bins == b]; ids, inv = np.unique(S, return_inverse=True); q = uv[ids].copy(); sc = np.zeros(2)
            for ax in (0, 1):
                if wrap[ax]: q[:, ax] -= np.round((q[:, ax].min() + q[:, ax].max()) / 2 / per[ax]) * per[ax]
                sc[ax] = max(2.0 ** -14, pow2_at_least(max(np.abs(q[:, ax]).max(), 1e-9) / 32767)) if tex >= 0 else 2.0 ** -14
                if sc[ax] > want[ax]: st["uv_coarse_tris"] += len(S)
                st["maxmilli_uv_texel"] = max(st["maxmilli_uv_texel"], int(sc[ax] / 2 * W[ax] * 1000))
            p = pos[ids]; parts.append(dict(key=key, p=p, uv=q, sc=np.maximum(sc, np.minimum(want, 1)) if tex < 0 else sc, want=want, c=col[ids, :3], a=alpha[ids], n=nrm[ids], T=inv.reshape(-1, 3), lo=p.min(0), hi=p.max(0)))
    def planes(q):
        a, b, c = [q["p"][q["T"][:, i]] for i in range(3)]; n = np.cross(b - a, c - a); l = np.linalg.norm(n, axis=1); ok = l > 1e-6; n = n[ok] / l[ok, None]; n *= np.where(np.abs(n[:, :1]) > .01, np.sign(n[:, :1]), np.where(np.abs(n[:, 1:2]) > .01, np.sign(n[:, 1:2]), np.sign(n[:, 2:])))
        d = (n * (a[ok] - org)).sum(1); k = np.round(n * 32); return {(*map(int, x), int(y)) for j in (0, 1) for x, y in zip(k, np.floor(d / 2 + j / 2))}
    clash = lambda g, q: any((x["lo"] <= q["hi"] + 1).all() and (x["hi"] >= q["lo"] - 1).all() and x["pl"] & q["pl"] for x in g["parts"])
    # merge equal state while the group stays compact
    groups = []; byk = collections.defaultdict(list)
    for q in parts:
        q["pl"] = planes(q); r = np.linalg.norm(q["hi"] - q["lo"]) / 2; pick = None
        for g in byk[q["key"]]:
            l, h = np.minimum(g["lo"], q["lo"]), np.maximum(g["hi"], q["hi"]); R = np.linalg.norm(h - l) / 2; sc = np.maximum(g["sc"], q["sc"])
            if R <= max(A.merge_radius, 1.25 * max(r, g["r"])) and (sc <= np.maximum(q["want"], np.minimum(g["sc"], q["sc"]))).all() and g["nv"] + len(q["p"]) < 32000 and g["nt"] + len(q["T"]) < 16000 and not any(clash(o, q) for o in groups[g["seq"] + 1:] if o["key"][0] == g["key"][0] and o["key"][6] == g["key"][6]): pick = g; break
        if pick is None:
            pick = dict(key=q["key"], lo=q["lo"], hi=q["hi"], r=r, sc=q["sc"], nv=0, nt=0, parts=[], seq=len(groups)); byk[q["key"]].append(pick); groups.append(pick); l, h, R, sc = q["lo"], q["hi"], r, q["sc"]
        pick.update(lo=l, hi=h, r=R, sc=sc, nv=pick["nv"] + len(q["p"]), nt=pick["nt"] + len(q["T"])); pick["parts"].append(q)
    groups.sort(key=lambda g: (g["key"][0], g["key"][6], g["seq"])); vbuf, ibuf, recs, texk = [], [], [], []; nv = ni = nst = ntri = 0; perr = 0.0
    for g in groups:
        rows, T, base = [], [], 0
        for q in g["parts"]:
            v = np.zeros(len(q["p"]), VTX); v["p"] = np.round((q["p"] - org) / scale); perr = max(perr, float(np.abs(v["p"] * scale + org - q["p"]).max()))
            v["uv"] = np.clip(np.round(q["uv"] / g["sc"]), -32767, 32767); x = np.round(q["c"] * [31, 63, 31]).astype(int); v["rgb"] = x[:, 0] << 11 | x[:, 1] << 5 | x[:, 2]
            v["a"] = q["a"]; v["n"] = np.clip(np.round(q["n"] * 127), -127, 127); rows.append(v); T.append(q["T"] + base); base += len(v)
        v = np.concatenate(rows); T = np.concatenate(T); bv = v.view(np.uint8).reshape(-1, 16); _, uf, inv = np.unique(np.ascontiguousarray(bv if A.split_normals else bv[:, :13]).view("V16" if A.split_normals else "V13").ravel(), return_index=True, return_inverse=True); u = v[uf]; T = inv.ravel()[T]
        qp = u["p"][T].astype(np.int64); e1, e2 = qp[:, 1] - qp[:, 0], qp[:, 2] - qp[:, 0]; ok = (np.cross(e1, e2) != 0).any(1); st["degenerate_dropped"] += int((~ok).sum()); T = T[ok]
        if not len(T): continue
        S = stripify(T); check = collections.Counter(tuple(sorted(t)) for s in S for t in strip_tris(s)); assert check == collections.Counter(tuple(sorted(t)) for t in T.tolist()), "strip mismatch"
        flat = np.concatenate([np.array(s) for s in S]); _, first = np.unique(flat, return_index=True); order = flat[np.sort(first)]; remap = np.zeros(len(u), np.int64); remap[order] = np.arange(len(order)); u = u[order]
        idx = remap[flat]; ends = np.cumsum([len(s) for s in S]) - 1; idx[ends] |= 0x8000; assert len(u) < 32768 and len(idx) < 65536
        pc = u["p"].astype(float); mid = np.round((pc.min(0) + pc.max(0)) / 2); rad = int(np.ceil(np.linalg.norm(pc - mid, axis=1).max())); assert rad < 65536
        lst, tk, src, dst, envm, am, zb, two = g["key"]
        if tk and tk not in texk: texk.append(tk)
        recs.append([mid.astype(int).tolist() + [rad], g["sc"].tolist(), nv, ni, len(u), len(idx), tk, (lst, src, dst, envm, am, zb, two), len(S), len(T)])
        vbuf.append(u.tobytes()); ibuf.append(idx.astype("<u2").tobytes()); nv += len(u); ni += len(idx); nst += len(S); ntri += len(T); st["tris_" + ("op", "pt", "tr")[lst]] += len(T)
    st["meshes_out"] = len(recs); st["verts"] = nv; st["indices"] = ni; st["strips"] = nst; st["tris_out"] = ntri
    return oi, dict(org=org, scale=scale, half=np.maximum(hi - org, org - lo), rad=float(np.linalg.norm(P - org, axis=1).max()), id=ob["id"], recs=recs, v=b"".join(vbuf), i=b"".join(ibuf), nv=nv, ni=ni, ntri=ntri), st, perr, scale, texk

# ---------------------------------------------------------------- textures
def twiddle(w, h):
    s = min(w, h); x, y = np.meshgrid(np.arange(w), np.arange(h)); r = np.zeros((h, w), np.int64)
    for b in range(s.bit_length() - 1): r |= (y >> b & 1) << 2 * b | (x >> b & 1) << 2 * b + 1
    return r + np.maximum(x, y) // s * s * s
FMT = {1555: 0, 565: 1, 4444: 2}
def quant(c, kind):
    r, g, b, a = np.moveaxis(np.clip(c, 0, 255), -1, 0); f = lambda v, n: np.floor(v * n / 255 + .5).astype(np.int64)
    if kind == 565: return f(r, 31) << 11 | f(g, 63) << 5 | f(b, 31)
    if kind == 1555: return (a > 127).astype(np.int64) << 15 | f(r, 31) << 10 | f(g, 31) << 5 | f(b, 31)
    return f(a, 15) << 12 | f(r, 15) << 8 | f(g, 15) << 4 | f(b, 15)
def unquant(p, kind):
    k = np.full(p.shape, 255.0)
    if kind == 565: c = [(p >> 11) / 31 * 255, (p >> 5 & 63) / 63 * 255, (p & 31) / 31 * 255, k]
    elif kind == 1555: c = [(p >> 10 & 31) / 31 * 255, (p >> 5 & 31) / 31 * 255, (p & 31) / 31 * 255, (p >> 15) * 255.0]
    else: c = [(p >> 8 & 15) * 17.0, (p >> 4 & 15) * 17.0, (p & 15) * 17.0, (p >> 12) * 17.0]
    return np.stack(c, -1)
def assign(U, C):
    out = np.empty(len(U), np.int64); cc = (C ** 2).sum(1)
    for s in range(0, len(U), 16384): out[s:s + 16384] = (cc - 2 * U[s:s + 16384] @ C.T).argmin(1)
    return out
def codebook(X, w, k=256, it=16):
    U, inv = np.unique(X, axis=0, return_inverse=True); cnt = np.bincount(inv.ravel(), w); U = U.astype("f4")
    if len(U) <= k: return np.concatenate([U, np.zeros((k - len(U), 16), "f4")])
    rng = np.random.default_rng(0); C = U[rng.choice(len(U), k, replace=False, p=cnt / cnt.sum())]
    for _ in range(it):
        l = assign(U, C); n = np.bincount(l, cnt, k); err = ((U - C[l]) ** 2).sum(1) * cnt
        N = np.stack([np.bincount(l, cnt * U[:, j], k) for j in range(16)], 1) / np.maximum(n, 1e-9)[:, None]; dead = np.nonzero(n == 0)[0]
        if len(dead): N[dead] = U[np.argsort(-err)[:len(dead)]]
        C = N.astype("f4")
    return C
def bleed(im):
    """give fully transparent texels the colour of their neighbourhood, so bilinear filtering has no dark fringe"""
    a = im[..., 3:] / 255.0; h, w = a.shape[:2]
    if a.min() > 0 or a.max() == 0: return im
    lv = [(im[..., :3] * a, a)]
    while max(lv[-1][1].shape[:2]) > 1:
        c, x = lv[-1]; fy, fx = [2 if s > 1 else 1 for s in x.shape[:2]]; f = lambda t: t.reshape(t.shape[0] // fy, fy, t.shape[1] // fx, fx, -1).mean((1, 3)); lv.append((f(c), f(x)))
    c, x = lv[-1]; cur = c / np.maximum(x, 1e-6)
    for c, x in lv[-2::-1]:
        cur = np.repeat(np.repeat(cur, x.shape[0] // cur.shape[0], 0), x.shape[1] // cur.shape[1], 1); cur = np.where(x > .02, c / np.maximum(x, 1e-6), cur)
    return np.concatenate([np.where(a > 0, im[..., :3], cur), im[..., 3:]], -1)
def resize(im, w, h):
    H, W = im.shape[:2]
    if (W, H) == (w, h): return im
    a = im[..., 3:] / 255.0; x = np.concatenate([im[..., :3], im[..., 3:]], -1); p = np.pad(x, ((H, H), (W, W), (0, 0)), mode="wrap"); out = []
    for ch in range(4): out.append(np.asarray(Image.fromarray(p[..., ch].astype("f4")).resize((3 * w, 3 * h), Image.BICUBIC if w >= W and h >= H else Image.BOX))[h:2 * h, w:2 * w])
    return np.clip(np.stack(out, -1), 0, 255).astype(float)
def mips(im):
    r = [im]
    while r[-1].shape[0] > 1:
        c = r[-1]; n = c.shape[0] // 2; c = c.reshape(n, 2, n, 2, 4); a = c[..., 3:] + 1e-3; r.append(np.concatenate([(c[..., :3] * a).sum((1, 3)) / a.sum((1, 3)), c[..., 3:].mean((1, 3))], -1))
    return r[::-1]                       # 1x1 first
def encode(job):
    """-> list of candidate encodings (w,h,kind,vq,mip,bytes,rmse) for one texture variant"""
    key, src, (kind, ref), maxdim = job; H, W = src[0].shape[:2]
    def prep(x, w, h):
        x = x.astype(float)
        if kind == "op": x[..., 3] = 255
        elif kind == "tr" and ref: x[..., 3] = np.where(x[..., 3] >= ref, x[..., 3], 0)
        return resize(bleed(x), w, h)
    w, h = max(8, W), max(8, H); sq = max(w, h) <= 4 * min(w, h)
    if sq: w = h = max(w, h)
    while max(w, h) > maxdim: w, h = max(8, w // 2), max(8, h // 2)
    L = [prep(src[0], w, h)]; gen = [False]; lv = int(np.log2(max(W, H) / w)) if max(W, H) >= w else -int(np.log2(w / max(W, H)))
    if lv > 0 and lv < len(src): L = [prep(src[lv], w, h)]
    while sq and L[-1].shape[0] > 1:
        lv += 1; n = L[-1].shape[0] // 2; gen.append(not 0 < lv < len(src)); L.append(mips(L[-1])[-2] if gen[-1] else prep(src[lv], n, n))
    L.reverse(); gen.reverse()
    if kind == "pt":
        cov = (L[-1][..., 3] >= ref).mean()
        for m, g in zip(L, gen):
            a = m[..., 3]; t = np.full(a.shape, float(ref))
            if g: t[:] = min(max(np.quantile(a, 1 - cov) if cov < 1 else 0, 1), 255)
            elif m is not L[-1]:            # soft alpha in small authored levels was blended on Xbox: keep its average by ordered dither
                n = a.shape[0]; B = np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]); t = np.maximum(ref, np.tile((B + .5) * 255 / 16, (n // 4 + 1, n // 4 + 1))[:n, :n])
            m[..., 3] = np.where((a >= t) & (a > 0), 255, 0)
        kd = 1555
    else: a = L[-1][..., 3]; kd = 565 if a.min() == 255 else 1555 if ((a == 0) | (a == 255)).all() else 4444
    def rmse(d):
        o = L[-1]; vis = (o[..., 3:] > 0); e = ((d[..., :3] - o[..., :3]) ** 2 * vis).sum() / max(1, vis.sum() * 3); return float(np.sqrt(e + ((d[..., 3] - o[..., 3]) ** 2).mean() * .5))
    buf = b"\0" * 6 if sq else b""; q = None
    for m in L:
        q = quant(m, kd); t = np.zeros(q.size, "<u2"); t[twiddle(q.shape[1], q.shape[0]).ravel()] = q.ravel(); buf += t.tobytes()
    out = [(w, h, kd, 0, int(sq), buf, rmse(unquant(q, kd)))]
    def blocks(m): hh, ww = m.shape[:2]; return m.reshape(hh // 2, 2, ww // 2, 2, 4).transpose(0, 2, 3, 1, 4).reshape(-1, 16)      # texel order TL,BL,TR,BR
    B = [np.tile(m.reshape(1, 4), (1, 4)) if m.shape[0] == 1 else blocks(m) for m in L]; wt = np.concatenate([np.full(len(b), 1.0 if b is B[-1] else 1.5) for b in B])
    X = np.concatenate(B); aw = np.array([1, 1, 1, 1.0] * 4); C = codebook(X * aw, wt); cq = quant(C.reshape(256, 4, 4), kd); D = unquant(cq, kd).reshape(256, 16).astype("f4")
    buf = cq.astype("<u2").tobytes(); last = None
    for m, b in zip(L, B):
        l = assign(b.astype("f4"), D); hh, ww = max(1, m.shape[0] // 2), max(1, m.shape[1] // 2); t = np.zeros(hh * ww, np.uint8); t[twiddle(ww, hh).ravel()] = l; buf += t.tobytes(); last = l
    d = D[last].reshape(h // 2, w // 2, 2, 2, 4).transpose(0, 3, 1, 2, 4).reshape(h, w, 4); out.append((w, h, kd, 1, int(sq), buf, rmse(d)))
    return key, out

def levels(art, base):
    """all authored mip levels as RGBA, largest first (their alpha coverage is art, a box filter would thin out cut-out textures)"""
    top, f, n = gxtx.decode(art, base); out = [top]; h, w = top.shape[:2]; o = base + 16
    for i in range(1, max(1, n)):
        W, H = max(1, w >> i - 1), max(1, h >> i - 1); dx = f in (10, 11, 12, 13, 14); o += max(W, 4) * max(H, 4) // 16 * (8 if f == 10 else 16) if dx else W * H * gxtx.BPP[f] // 8
        w1, h1 = max(1, w >> i), max(1, h >> i); sz, = struct.unpack_from("<I", art, base + 8); pal = 1024 * (struct.unpack_from("<H", art, base + 14)[0] >> 8)
        if o + (8 if dx else 1) > base + 16 + sz - pal: break
        if dx: out.append(gxtx.dxt(art, o, w1, h1, f))
        else:
            hd = bytearray(art[base:base + 16]); struct.pack_into("<HHI", hd, 4, w1, h1, w1 * h1 * gxtx.BPP[f] // 8 + pal); out.append(gxtx.decode(bytes(hd) + art[o:o + w1 * h1 * gxtx.BPP[f] // 8] + art[base + 16 + sz - pal:base + 16 + sz], 0)[0])
    return out

def pad(b, n): return b + b"\0" * (-len(b) % n)

def convert(city, A):
    if A.tex_target is None: A.tex_target = {"ac": 2880000, "lv": 2650000}.get(city, 3000000)      # 0 = everything small (people); room for people, screen texts and cars in VRAM
    t0 = time.time(); bank, far = CITY[city]; art = open(os.path.join(ROOT, f"extracted/Media/bank{bank}.art"), "rb").read(); es = gxtx.offsets(art); raw = []; dims = []
    for e in es:
        lv = levels(art, e); im = lv[0]; a = im[..., 3].astype(int); raw.append(lv)
        soft = np.zeros(256); [soft.__setitem__(r, ((a >= r) & (a < 192)).sum() / max(1, (a >= r).sum())) for r in range(256)]
        dims.append((im.shape[1], im.shape[0], int(a.min()), soft, im[..., :3].reshape(-1, 3).mean(0) / 255.0))
    nobj = struct.unpack_from("<H", open(os.path.join(ROOT, f"extracted/Media/bank{bank}.mdl"), "rb").read(8), 6)[0]
    with Pool(A.jobs, init, (bank, A, dims)) as pool: res = sorted(pool.imap_unordered(convert_object, range(nobj), 4), key=lambda r: r[0])
    st = collections.Counter(); perr = 0; scales = collections.Counter(); keys = {}; uvmax = 0
    for _, ch, s, pe, sc, tk in res:
        uvmax = max(uvmax, s.pop("maxmilli_uv_texel", 0)); st.update(s); perr = max(perr, pe); scales[sc] += ch is not None
        for k in tk: keys.setdefault(k, None)
    # textures: identical pixels + identical treatment share one record
    jobs, canon = [], {}
    seen = collections.defaultdict(list); alias = {}
    for k in sorted(keys, key=lambda k: (k[0], k[1], abs(k[2] - 127))):     # alpha-test thresholds that cut (nearly) the same texels share one texture
        a = raw[k[0]][0][..., 3].astype(int); alias[k] = k
        for r in seen[k[:2]] if k[1] == "pt" else []:
            if ((a >= k[2]) != (a >= r[2])).mean() <= .02: alias[k] = r; break
        if alias[k] == k: seen[k[:2]].append(k)
    for k in sorted(set(alias.values())):
        im = raw[k[0]]; hk = hashlib.sha1(b"".join(x.tobytes() for x in im) + repr((im[0].shape, k[1:])).encode()).digest()
        if hk not in canon: canon[hk] = len(jobs); jobs.append((len(jobs), im, k[1:], A.max_tex))
        keys[k] = canon[hk]
    for k in keys: keys[k] = keys[alias[k]]
    with Pool(A.jobs) as pool: enc = dict(pool.imap_unordered(encode, jobs, 4))
    size = lambda c: (len(c[5]) + 31) // 32 * 32
    pick = [min(enc[i], key=size) for i in range(len(jobs))]; tot = sum(map(size, pick)); base = tot
    for i in sorted(range(len(jobs)), key=lambda i: -(pick[i][6] - enc[i][0][6]) / max(1, size(enc[i][0]) - size(pick[i]))):   # best error reduction per byte first
        r = enc[i][0]
        if pick[i][3] and pick[i][6] > 6 and r[6] < pick[i][6] * .8 and tot + size(r) - size(pick[i]) <= A.tex_target: tot += size(r) - size(pick[i]); pick[i] = r
    tdir, tdata = b"", b""
    for i, (w, h, kd, vq, mip, b, err) in enumerate(pick):
        sh = jobs[i][1][0].shape; adj = {1: 4, 2: 3}.get(max(sh[:2]) // min(sh[:2]), 2) if mip else 4      # stretched to square: pull the mip choice back
        tdir += TEXREC.pack(len(tdata), len(b), mip << 31 | vq << 30 | FMT[kd] << 27, 0, w, h, jobs_src(keys, i), FMT[kd], vq, mip, adj, 0); tdata += pad(b, 32)
    # chunks
    blobs, dirs = [], []
    for oi, ch, *_ in res:
        if ch is None or not ch["recs"]: continue
        n = [sum(r[7][0] == l for r in ch["recs"]) for l in (0, 1, 2)]; mo = CHUNKHDR.size; vo = (mo + MESH.size * len(ch["recs"]) + 31) // 32 * 32; io = vo + len(ch["v"]); sz = (io + len(ch["i"]) + 31) // 32 * 32
        b = CHUNKHDR.pack(b"CHNK", len(ch["recs"]), *n, vo, io, ch["nv"], ch["ni"], sz)
        for sph, sc, fv, fi, nv, ni, tk, (lst, src, dst, envm, am, zb, two), ns, nt in ch["recs"]:
            b += MESH.pack(*sph, *sc, fv, fi, nv, ni, keys[tk] if tk else NOTEX, lst, src, dst, envm, am, zb, ns, nt, two, 0)
        b = pad(b, 32); assert len(b) == vo; b = pad(b + ch["v"] + ch["i"], 32); assert len(b) == sz; blobs.append(b); dirs.append((ch, len(b), oi, n))
    diro = 128; tdo = diro + DIR.size * len(blobs); txo = (tdo + len(tdir) + SECTOR - 1) // SECTOR * SECTOR; cho = (txo + len(tdata) + SECTOR - 1) // SECTOR * SECTOR; off = cho; D = b""
    for ch, sz, oi, n in dirs: D += DIR.pack(*ch["org"], ch["scale"], *ch["half"], ch["rad"], off, sz, ch["id"], len(ch["recs"]), oi, ch["nv"], ch["ni"], ch["ntri"], 0); off += (sz + SECTOR - 1) // SECTOR * SECTOR
    lo = np.min([c["org"] - c["half"] for c, *_ in dirs], 0); hi = np.max([c["org"] + c["half"] for c, *_ in dirs], 0); mx = max(len(b) for b in blobs)
    H = HDR.pack(b"CTPK", VERSION, 128, city.encode().ljust(4, b"\0"), off, len(blobs), diro, len(pick), tdo, txo, len(tdata), cho, mx, max(len(c["recs"]) for c, *_ in dirs), PT_REF, len(tdir), len(D), far, *lo, *hi, *A.sun, A.sun_scale, A.ambient_scale, A.emissive_scale, 0, 0)
    os.makedirs(A.out, exist_ok=True); p = os.path.join(A.out, city + ".pak")
    with open(p + ".tmp", "wb") as f:
        f.write(pad(H, 128) + D + tdir); f.write(b"\0" * (txo - f.tell())); f.write(tdata); f.write(b"\0" * (cho - f.tell()))
        for b in blobs: f.write(pad(b, SECTOR))
        assert f.tell() == off
    os.replace(p + ".tmp", p)
    e = np.array([x[6] for x in pick]); kinds = collections.Counter(f"{'vq' if x[3] else 'raw'}{x[2]}{'m' if x[4] else ''}" for x in pick)
    print(f"[{city}] {off/1e6:.2f} MB pack, {len(blobs)} chunks {sum(map(len, blobs))/1e6:.2f} MB (max {mx/1024:.0f} KB), textures {len(pick)} = {len(tdata)/1e6:.2f} MB VRAM (all-minimum {base/1e6:.2f}), {time.time()-t0:.0f}s")
    print(f"[{city}] position error max {perr:.4f} units per axis, scales {dict(sorted(scales.items()))}; UV step/2 max {uvmax/1000:.3f} texel; tris/strip {st['tris_out']/st['strips']:.2f}, idx/tri {st['indices']/st['tris_out']:.2f}")
    print(f"[{city}] texture kinds {dict(kinds)}; RMSE/255 median {np.median(e):.1f} p95 {np.percentile(e,95):.1f} max {e.max():.1f}"); print(f"[{city}]", json.dumps(dict(sorted(st.items()))))

def jobs_src(keys, i): return min(k[0] for k, v in keys.items() if v == i)

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("city", choices=[*CITY, "all"]); ap.add_argument("--out", default=os.path.join(ROOT, "build", "data"))
    ap.add_argument("--sun", type=float, nargs=3, default=(.4, .8, .45)); ap.add_argument("--sun-scale", type=float, default=.7); ap.add_argument("--ambient-scale", type=float, default=1.); ap.add_argument("--emissive-scale", type=float, default=1.)
    ap.add_argument("--lit-baked", type=int, default=0); ap.add_argument("--split-normals", type=int, default=0); ap.add_argument("--pos-scale", default="auto"); ap.add_argument("--merge-radius", type=float, default=600.); ap.add_argument("--tex-target", type=int, default=None); ap.add_argument("--max-tex", type=int, default=512); ap.add_argument("--jobs", type=int, default=9)
    A = ap.parse_args()
    if A.city == "all":
        rest = [a for a in sys.argv[1:] if a != "all"]; ps = [subprocess.Popen([sys.executable, __file__, c, *rest], stdin=subprocess.DEVNULL) for c in CITY]; sys.exit(max(p.wait() for p in ps))
    convert(A.city, A)
