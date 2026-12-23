"""Crazy X, the remaining courses -> build/work_cx/x??.{pak,sky,cl2,wal,col} and src/reference/crazyx_tab.h.     docs/CRAZYX2.md
Copy of tools/dc/convert_crazyx.py: other stages, dome with a place of its own, rules table with the old 11 stages first.
x??.pak = version 2 city pack (what the car can get near), x??.sky = scenery pack (dome, sea, everything far or huge; drawn whole), formats unchanged.
The light of the original and the layers are added by tools/look/convert_fix.py, which uses this file.
usage: convert_cx2.py [x1a ...|all] [--only model,sky,col,wal,tab] [--jobs 8]"""
import os
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1"); os.environ.setdefault("OMP_NUM_THREADS", "1")
import sys, struct, argparse, types, collections, math, io, builtins, shutil, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import numpy as np
import convert_city as cc, convert_scenery as cs, gxmd
from xbe import XBE
ROOT = cc.ROOT; OUT = os.path.join(ROOT, "build", "work_cx"); TMP = os.path.join(OUT, "tmp")
X = XBE(os.path.join(ROOT, "extracted", "default.xbe")); ex = lambda f, va: struct.unpack_from("<" + f, X.d, X.off(va)); u32 = lambda va: ex("I", va)[0]
#  file: (stage number 0x2BA390, people to bring, failure axis/limit/reason, UV sway)
STAGE = {"x1f": (5, 1, "x", 280., 4), "x1i": (8, 8, "", 0., 0), "x1j": (9, 1, "y", -200., 3), "x1l": (11, 1, "y", -200., 3), "x2b": (13, 1, "y", -100., 3), "x2d": (15, 1, "y", -200., 3),
         "x2e": (16, 1, "y", -150., 2), "x2g": (18, 1, "y", -300., 2), "x2h": (19, 1, "y", -200., 3), "x2i": (20, 3, "y", -400., 3), "x2j": (21, 1, "y", -200., 2)}
OLD = list(STAGE)
STAGE.update({"x1a": (0, 0, "", 0., 0), "x1b": (1, 0, "", 0., 0), "x1c": (2, 0, "", 0., 0), "x1d": (3, 1, "y", -400., 2), "x1e": (4, 0, "", 0., 0), "x1g": (6, 0, "", 0., 0), "x1h": (7, 8, "", 0., 0), "x1k": (10, 1, "y", -200., 3), "x2a": (12, 1, "y", -100., 3), "x2c": (14, 1, "y", -200., 3), "x2f": (17, 0, "", 0., 0)})
NEW = [n for n in STAGE if n not in OLD]
DOME = {8: 0x0C, 11: 0x11, 13: 0x13, 16: 0x0B, 18: 0x0D, 20: 0x0E, 21: 0x0A, 0: 0x1B, 10: 0x1B, 12: 0x09}      # 0x35BF0, bank 23
EXTRA = {14: ((0xF, 0x10), (0., 0., 0.), .03), 3: ((0x12,), (0., -250., -16000.), .01)}      # 0x35BF0, bank 23: arrows on the belts of 2-C, clouds below 1-D; place, texture scroll per frame
DOMEPOS = {0: (0., 1000., -25000.), 10: (0., 5000., -20000.)}   # 0x35DD5, 0x35DE8
WET = (16, 18, 21)                                       # 0x2D46F: UV matrix and bone waves
CELL, REACH, HUGE, FAR_SKY = 4000., 2500., 6000., 200000.

def course(stage):
    """model of the stage: (bank, object number), read from 0x1C2278 and 0x1C27E0"""
    s = u32(0x1C2330 + 48 * stage + 0x2C); cid = course_id(stage); l = u32(0x1C2278 + 4 * cid); ids = []
    while (v := u32(l)) != 0xFFFFFFFF: ids.append(v); l += 4
    assert len(ids) == 1 and ids[0] >> 24 == 1; return 10 + s, ids[0] & 0xFFFFFF
def course_id(stage): return IDS[stage]
IDS = {0: 16, 1: 12, 2: 43, 3: 42, 4: 44, 6: 13, 7: 5, 10: 41, 12: 8, 14: 32, 17: 38, 5: 0x11, 8: 0x1F, 9: 0x22, 11: 0x1E, 13: 0x2D, 15: 0x15, 16: 0x18, 18: 0x1D, 19: 0x12, 20: 0x19, 21: 0xE}
def colname(cid): p = u32(0x1C02F0 + 4 * cid); o = X.off(p); return X.d[o:X.d.index(0, o)].decode()

def bank(n): return gxmd.parse(open(os.path.join(ROOT, f"extracted/Media/bank{n}.mdl"), "rb").read())
def split(name, which):
    """-> vertex buffers, object list for the .pak ("near") or the .sky ("far"): the single course object cut into cells"""
    st = STAGE[name][0]; bk, ob = course(st); V, O, _ = bank(bk); C = load_col(name); near = collections.defaultdict(list); far = collections.defaultdict(list); wet = []
    F = C["F"][:, 5:17].reshape(-1, 4, 3)[:, 1:]; g = set()                              # cells within REACH of a face the car can touch
    for f in F:
        lo, hi = np.floor((f[:, [0, 2]].min(0) - REACH) / 500).astype(int), np.floor((f[:, [0, 2]].max(0) + REACH) / 500).astype(int)
        for i in range(lo[0], hi[0] + 1): g.update((i, j) for j in range(lo[1], hi[1] + 1))
    for mi, m in enumerate(O[ob]["meshes"]):
        T = gxmd.tris(m)
        if not len(T): continue
        P = gxmd.field(V[m["vb"]], "pos").astype(float)[T]; c = P.mean(1); size = (P.max(1) - P.min(1)).max(1)
        if st in WET and any(w >> 31 and w & cs.UVMOVE for w in m["stages"]): wet.append(dict(m, prim=2, idx=T.ravel())); continue
        q = np.floor(c[:, [0, 2]] / 500).astype(int); k = np.floor(c[:, [0, 2]] / CELL).astype(int); isn = np.array([(a, b) in g for a, b in q.tolist()]) & (size < HUGE)
        for key in sorted(set(map(tuple, k[isn].tolist()))): near[key].append(dict(m, prim=2, idx=T[isn & (k == key).all(1)].ravel()))
        if (~isn).any(): far["big"].append(dict(m, prim=2, idx=T[~isn].ravel()))
    mk = lambda ms, i: dict(id=i, bound=(0,) * 7, meshes=ms, sprites=[])
    if which == "near": return V, [mk(near[k], i) for i, k in enumerate(sorted(near))], bk
    objs = [mk(small(V, ms), i) for i, (k, ms) in enumerate(far.items())]; flags = [0] * len(objs)
    if wet: flags.append(cs.WATER); objs.append(mk([dict(m, idx=t.ravel()) for m, t in ((m, cs.simplify(V[m["vb"]], m["idx"].reshape(-1, 3))) for m in weld(V, wet)) if len(t)], len(objs)))
    return V, objs, bk, flags
def small(V, ms):
    """the scenery code takes at most 2048 vertices per mesh"""
    r = []
    for m in ms:
        t = m["idx"].reshape(-1, 3)
        for i in range(0, len(t), 600): r.append(dict(m, idx=t[i:i + 600].ravel()))
    return r
def weld(V, ms):
    """the sea is cut into hundreds of little meshes by its bones: one mesh per state, on one new vertex buffer"""
    by = collections.defaultdict(list)
    for m in ms: by[m["tag"] & 0x7040, tuple(m["tex"]), m["hdr"][8], m["hdr"][11:15] if not m["tag"] & 0x10 else 0].append(m)
    out = []
    for l in by.values():
        v = [V[m["vb"]] for m in l]; assert len({(x["fmt"], x["stride"]) for x in v}) == 1; d, idx, n = [], [], 0
        for m, x in zip(l, v): u, inv = np.unique(m["idx"], return_inverse=True); d.append(x["data"][u]); idx.append(inv + n); n += len(u)
        V.append(dict(v[0], n=n, data=np.concatenate(d))); out.append(dict(l[0], vb=len(V) - 1, idx=np.concatenate(idx)))
    return out

def init(bk, A, dims):
    if A.which == "extra": cc.V, O, _ = bank(23); cc.O = [O[i] for i in EXTRA[STAGE[A.stage][0]][0]]
    elif A.which == "dome": cc.V, O, _ = bank(23); cc.O = [O[DOME[STAGE[A.stage][0]]]]
    else: cc.V, cc.O = split(A.stage, A.which)[:2]
    cc.ARG, cc.DIM = A, dims
def build(name, which, bk, nobj, a, far, tex_target):                 # merge_radius nan = never merge (the .sky code has a vertex limit)
    """convert_city.convert on our object list.  It takes the number of objects from the bank file, so it gets a patched view of that file"""
    A = types.SimpleNamespace(stage=name, which=which, out=os.path.join(TMP, which), sun=(.4, .8, .45), sun_scale=.7, ambient_scale=1., emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600. if which == "near" else math.nan, tex_target=tex_target, max_tex=256, jobs=a.jobs)
    def view(p, *r):
        f = builtins.open(p, *r)
        if not str(p).endswith(f"bank{bk}.mdl"): return f
        d = bytearray(f.read()); f.close(); struct.pack_into("<H", d, 6, nobj); return io.BytesIO(d)
    cc.CITY[name] = (bk, far); old = cc.init; cc.init, cc.open = init, view
    try: cc.convert(name, A)
    except IndexError:                                   # a dome without textures: convert_city stops in its statistics, after the file is complete
        b = open(os.path.join(A.out, name + ".pak"), "rb").read(); assert struct.unpack_from("<I", b, 24)[0] == 0 and struct.unpack_from("<I", b, 12)[0] == len(b)
    finally: cc.init = old; del cc.open
    return os.path.join(A.out, name + ".pak")
NET = {17: (5, 7, 10)}                                   # bank: steel lattices of 1-A and 1-K, get small levels made by net_mips.py.  Only in the .sky (towers down to the valley floor, up to 40 texels per pixel); the railings beside the ramp stay as they were
GROUND = {17: (29,)}                                      # rock of the same stages: 256 x 256 in 16 bits does not fit into the texture cache of the chip, compressed it does (PSNR 31 dB)
def flat(path, bk, far=False):
    """cut-out textures that have one level on the Xbox (nets, fences) also get one level here: averaged small levels turn a net into a solid wall.  Those in NET get levels that let as much through as the full picture (far = .sky)"""
    import gxtx, net_mips
    b = bytearray(open(path, "rb").read()); nc, co, nt, to, tdo, tds = struct.unpack_from("<6I", b, 16); art = open(os.path.join(ROOT, f"extracted/Media/bank{bk}.art"), "rb").read(); es = gxtx.offsets(art); pt = set(); out = bytearray(); n = 0
    for i in range(nc):
        o, = struct.unpack_from("<I", b, co + 64 * i + 32)
        for j in range(struct.unpack_from("<H", b, o + 4)[0]):
            t, l = struct.unpack_from("<HB", b, o + 32 + 48 * j + 28)
            if l == 1 and t != cc.NOTEX: pt.add(t)
    for i in range(nt):
        o, sz, tcw, r0, w, h, src, fmt, vq, mip, adj, r1 = cc.TEXREC.unpack_from(b, to + 32 * i); d = bytes(b[tdo + o:tdo + o + sz])
        if i in pt and mip and far and src in NET.get(bk, ()): d = net_mips.encode(gxtx.decode(art, es[src])[0])[0]; tcw |= 0x40000000; vq = 1; adj = 3; assert (w, h) == net_mips.size(gxtx.decode(art, es[src])[0])
        elif src in GROUND.get(bk, ()) and not vq and fmt == 1: d = net_mips.ground(d, w); tcw |= 0x40000000; vq = 1
        elif i in pt and mip and gxtx.decode(art, es[src])[2] <= 1:
            k = w * h // 4 if vq else w * h * 2; d = (d[:2048] if vq else b"") + d[-k:]; tcw &= 0x7FFFFFFF; mip = 0; adj = 4; n += 1
        out += bytes(-len(out) % 32); cc.TEXREC.pack_into(b, to + 32 * i, len(out), len(d), tcw, r0, w, h, src, fmt, vq, mip, adj, r1); out += d
    assert len(out) <= tds; b[tdo:tdo + tds] = out + bytes(tds - len(out)); struct.pack_into("<I", b, 36, (len(out) + 31) // 32 * 32); open(path, "wb").write(b); print(os.path.basename(path), "cut-out textures without small levels:", n, "of", len(pt))
EXTRAF = 0x100
def skypack(name, a):
    """dome + far part of the course -> one pack with a placement table.  Two banks: two packs are made and joined"""
    st = STAGE[name][0]; _, objs, bk, flags = split(name, "far"); parts = []
    if st in DOME: parts.append((build(name, "dome", 23, 1, a, FAR_SKY, 200000), [cs.BACK]))
    if objs: parts.append((build(name, "far", bk, len(objs), a, FAR_SKY, 300000), flags))
    if not parts: return 0                               # 2-F has neither
    for k, (p, _) in enumerate(parts): flat(p, bk if objs and k == len(parts) - 1 else 23, True)
    if st in EXTRA: k = len(EXTRA[st][0]); parts.append((build(name, "extra", 23, k, a, FAR_SKY, 200000), [EXTRAF] * k))
    D, T, TD, CH, items = [], b"", b"", [], []; head = None
    for p, fl in parts:
        b = open(p, "rb").read(); head = head or b[:128]; nc, co, nt, to, tdo, tds = struct.unpack_from("<6I", b, 16); t0 = len(T) // 32
        for i in range(nt): r = bytearray(b[to + 32 * i:to + 32 * i + 32]); struct.pack_into("<I", r, 0, struct.unpack_from("<I", r)[0] + len(TD)); T += r
        TD += b[tdo:tdo + tds].ljust((tds + 31) // 32 * 32, b"\0")
        for i in range(nc):
            d = bytearray(b[co + 64 * i:co + 64 * i + 64]); o, sz = struct.unpack_from("<2I", d, 32); oi, = struct.unpack_from("<H", d, 46); c = bytearray(b[o:o + sz])
            for j in range(struct.unpack_from("<H", c, 4)[0]):
                assert struct.unpack_from("<H", c, 32 + 48 * j + 24)[0] <= 2048, "scenery.c: SCN_VERTS"
                q = 32 + 48 * j + 28; t, = struct.unpack_from("<H", c, q)
                if t != cc.NOTEX: struct.pack_into("<H", c, q, t + t0)
            items.append((len(D), fl[oi])); D.append(d); CH.append(bytes(c))
    items.sort(key=lambda x: not x[1] & cs.BACK); do = 128; to = do + 64 * len(D); io_ = to + len(T); tdo = (io_ + 64 * len(items) + 2047) // 2048 * 2048; cho = off = (tdo + len(TD) + 2047) // 2048 * 2048
    for d, c in zip(D, CH): struct.pack_into("<I", d, 32, off); off += (len(c) + 2047) // 2048 * 2048
    h = bytearray(head); struct.pack_into("<9I", h, 12, off, len(D), do, len(T) // 32, to, tdo, len(TD), cho, max(map(len, CH))); struct.pack_into("<2I", h, 56, len(T), 64 * len(D)); struct.pack_into("<I", h, 48, max(struct.unpack_from("<H", c, 4)[0] for c in CH)); struct.pack_into("<2I", h, 116, io_, len(items))
    b = bytes(h) + b"".join(D) + T + b"".join(cs.REC.pack(*(EXTRA[st][1] if f & EXTRAF else DOMEPOS.get(st, (0, 0, 0)) if f & cs.BACK else (0, 0, 0)), 1, 1, 1, 0, EXTRA[st][2] if f & EXTRAF else 0, 0, *((.2, .2) if f & cs.WATER else (0, 0)), 0, 0, 0, i, f & ~EXTRAF) for i, f in items)
    b = b.ljust(tdo, b"\0") + TD; b = b.ljust(cho, b"\0") + b"".join(c.ljust((len(c) + 2047) // 2048 * 2048, b"\0") for c in CH); assert len(b) == off
    open(os.path.join(OUT, name + ".sky"), "wb").write(b); return len(D)
def model(name, a):
    import small_vq as S
    _, objs, bk = split(name, "near"); p = build(name, "near", bk, len(objs), a, FAR_SKY, 1500000); flat(p, bk)
    v2 = os.path.join(TMP, "v2"); os.makedirs(v2, exist_ok=True); subprocess.run([sys.executable, os.path.join(HERE, "convert_city2.py"), p, "--out", v2, "--jobs", str(a.jobs)], check=True)
    S.D = v2; print(S.run(name + ".pak" if "{D}/{name}\"" in open(S.__file__, encoding="utf-8").read() else name)); shutil.copy(os.path.join(v2, "vq", name + ".pak"), os.path.join(OUT, name + ".pak")); skypack(name, a)

# ---------------------------------------------------------------- collision, walls
def load_col(name):
    import convert_col2 as C2
    return C2.load(os.path.join(OUT, name + ".col"))
def col2():
    """convert_col2 stops on a course without triangles (max of nothing); same code with that maximum starting at 0"""
    p = os.path.join(HERE, "convert_col2.py"); t = open(p, encoding="utf-8").read(); k = "ce.min(0)[tri].max()"; assert t.count(k) == 2
    m = types.ModuleType("col2_cx"); m.__file__ = p; exec(compile(t.replace(k, "ce.min(0)[tri].max(initial=0)"), p, "exec"), m.__dict__); return m
def collision(name):
    """same file as convert_col.py makes for the cities; the original loader 0x29F40 runs in the emulator with the course id (0x2BA398) set"""
    import phys_emu as E, phys_check as K; C2 = col2()
    E.S4(0x2BA398, IDS[STAGE[name][0]]); E.boot(3); w = K.world(); n = w.count; base = E.L4(0x220a60); P = [E.L4(base + 4 * i) for i in range(n)]
    L = [[E.L4(p + 12 + 4 * k) for k in range(E.L2(p + 10))] if p else None for p in P]; used = sorted({x for l in L if l for x in l}); no = {x: i for i, x in enumerate(used)}; cells, idx = [], []
    for p, l in zip(P, L):
        if l is None: cells.append((0, 0, -1)); continue
        cells.append((E.L2(p + 8), len(l), len(idx))); idx += [no[x] for x in l]
    bn = [E.LF(E.L4(0x220b44) + 28 * k) for k in range(27)]; h = struct.pack("<4s6if27f", b"CTCL", w.x0, w.z0, w.nx, n, len(used), len(idx), w.size, *bn).ljust(160, b"\0")
    d = os.path.join(TMP, "col", "build", "data"); os.makedirs(d, exist_ok=True); b = h + np.array(cells, "<i4").tobytes() + np.array(idx, "<i4").tobytes() + b"".join(bytes(E.mem[x:x + 0x4C]) for x in used)
    for p in (os.path.join(d, name + ".col"), os.path.join(OUT, name + ".col")): open(p, "wb").write(b)
    C2.R = os.path.join(TMP, "col"); C2.convert(name); shutil.copy(os.path.join(d, name + ".cl2"), OUT)
def walls(name):
    cid = IDS[STAGE[name][0]]; f = u32(0x1C0148 + 4 * cid); g = u32(0x1C0200 + 4 * cid)
    nm = X.d[X.off(f):X.d.index(0, X.off(f))].decode() if f else ""; W, P, L, seen, grid = {}, {}, [], {}, []
    if not nm or not g: hd = (0, 0, 1, 1, 500.); grid = [0xFFFF]; size = 0
    else:
        nm = nm.replace("\\", "/").split("/")[-1]; d = open(f"{ROOT}/extracted/Media/Collision/{nm}", "rb").read(); g7 = ex("7i", g); hd = (g7[0], g7[1], g7[4], g7[6], ex("f", g + 28)[0]); size = len(d)
        for o in struct.unpack_from(f"<{hd[3]}i", d, struct.unpack_from("<i", d, 0)[0]):
            if o == -1: grid.append(0xFFFF); continue
            nw, np_ = struct.unpack_from("<2h", d, o); q = struct.unpack_from(f"<{nw+np_}i", d, o + 4); key = (nw, np_, *[W.setdefault(d[a:a+32], len(W)) for a in q[:nw]], *[P.setdefault(d[a:a+28], len(P)) for a in q[nw:]])
            if not nw + np_: grid.append(0xFFFF); continue
            if key not in seen: seen[key] = len(L) // 2; L += key + (0,) * (len(key) & 1)
            grid.append(seen[key])
    b = struct.pack("<4s4if4i", b"CTWL", hd[0], hd[1], hd[2], len(grid), hd[4], len(W), len(P), len(L), 0) + b"".join(W) + b"".join(P) + struct.pack(f"<{len(grid)}H", *grid) + struct.pack(f"<{len(L)}H", *L)
    open(os.path.join(OUT, name + ".wal"), "wb").write(b); print(name, "walls file", nm or "none", size, "->", len(b), "walls", len(W), "poles", len(P))

# ---------------------------------------------------------------- rules table
RULE = {"x1a": ("LEAP", 40000), "x1b": ("BAT", 45000), "x1c": ("OBJ", 0), "x1e": ("OBJ", 0), "x1g": ("OBJ", 0), "x1h": ("RING", 8), "x1k": ("LOGS", 0), "x2a": ("OBJ_FARE", 0), "x2c": ("BELT", 0), "x2f": ("PINS", 0), "x3a": ("CHECK", 6), "x3b": ("TOUR", 40), "xss": ("FREE", 35)}
CITYST = {"x3a": (22, "ac", 0), "x3b": (23, "lv", 1), "xss": (24, "sa", 2)}
def table():
    """src/reference/crazyx_tab.h: the old 11 stages first, their numbers do not change; every number read from default.xbe except people / failure line / start / rule (code, see CRAZYX2.md)"""
    F = np.float32; fmt = lambda x: (repr(float(F(x))) if float(x) != int(float(x)) else str(int(float(x))) + ".") + "f"; D, V, C, S, W = [], [], [], [], []
    spl = open(os.path.join(ROOT, "extracted", "Media", "Spline", "SPL_CX.bin"), "rb").read()
    LINE = {11: 0x1C8B10, 13: 0x1C8B38, 14: 0x1C8AE8, 16: 0x1C8A70, 18: 0x1C8AC0, 19: 0x1C8A48, 21: 0x1C8A20}      # 0x3BA40: arrow line of the stage {points, count, ...}
    START = {19: ((-375, 6, -106), 0), 20: ((0, 0, 350), 0x8000), 1: ((0, 0, -1350), 0), 2: ((0, 0, 300), 0x8000), 4: ((0, 0, 0), 0), 7: ((0, 0, -400), 0), 12: ((0, 2.5, 0), 0x8000), 22: ((705, 1504, 1837), 0x5220), 23: ((253, 4.6, -2045), 0x8D63), 24: ((1390, 3.5, -4600), 0)}
    ALL = {**{n: STAGE[n] for n in OLD}, **{n: STAGE[n] for n in sorted(NEW, key=lambda n: STAGE[n][0])}, **{n: (c[0], 0, "", 0., 0) for n, c in CITYST.items()}}
    for n, (st, need, axis, lim, why) in ALL.items():
        d0, c0 = len(D), len(C); nd, = ex("I", 0x1A2958 + 4 * st); w0 = len(W); way = []; fn, city = CITYST[n][1:] if n in CITYST else (n, -1)
        if city > 0: nd = 0                              # same numbers as the .gam of the city (compared: no difference)
        if st in LINE: a, b = ex("2I", LINE[st]); m, = struct.unpack_from("<I", spl, b); assert m == (b - a) // 12; way = [struct.unpack_from("<3f", spl, a + 12 * j) for j in range(m)]; W += way
        p = u32(0x1CCA48 + 4 * st); ctr = []
        for i in range(nd):
            k, q = ex("2I", p + 8 * i); v = [ex("3f", q + 12 * j) for j in range(k)]; c = [F(sum(x[a] for x in v) / k) for a in range(3)]; ctr.append(c); r = F(1.2 * max(math.dist(x, c) for x in v)); D.append((c, r, len(V), k, i, min(range(len(way)), key=lambda j: math.dist(way[j], c)) if way else -1)); V += v
        nc, = ex("I", 0x1CCB80 + 4 * st); p = u32(0x1CCB18 + 4 * st)
        for i in range(nc):
            raw = X.d[X.off(p + 28 * i):X.off(p + 28 * i) + 28]; C.append(cust(raw, i, ctr))
        kind, sec = ex("2I", 0x1A2828 + 12 * st); assert n not in OLD or kind == 2, kind; rule, goal = RULE.get(n, ("FARE", 0))
        nm = X.d[X.off(0x1C2330 + 48 * st):][:28].split(b"\0")[0].decode("ascii", "replace").strip(); pos, yaw = START.get(st, ((0, 0, 0), 0x8000))
        S.append(f'    {{"{fn}", "{" ".join(nm.split())}", {st}, {sec * 60}, {need}, {dict(x=1, y=2).get(axis, 0)}, {fmt(lim)}, {why}, {{{", ".join(map(fmt, pos))}}}, {yaw}, {d0}, {nd}, {c0}, {nc}, {w0}, {len(way)}, CXR_{rule}, {kind}, {goal}, {city}}},')
    belt = [ex("3f", 0x19FF88 + 12 * i) for i in range(821)]; push = [ex("if", 0x1CC738 + 8 * i) for i in range(15)]
    t = ["/* made by tools/dc/convert_cx2.py from default.xbe - do not edit */", "static const float xvert[%d][3] = {" % len(V)] + ["    {%s}," % ", ".join(map(fmt, v)) for v in V] + ["};", "static const GDest xdest[%d] = {   /* centre, radius, line, nearest point of the line, first corner, corners, number */" % len(D)]
    t += ["    {{%s}, %s, %d, %d, %d, %d, %d}," % (", ".join(map(fmt, c)), fmt(r), -(q < 0), q, f, k, i) for c, r, f, k, i, q in D] + ["};", "static const GCust xcust[%d] = {" % len(C)] + C + ["};", "static const float xway[%d][3] = {   /* line the arrow follows, SPL_CX.bin */" % len(W)] + ["    {%s}," % ", ".join(map(fmt, w)) for w in W] + ["};"]
    t += ["static const float xbelt[821][3] = {   /* 2-C: 0x19FF88; the last two are what the code reads behind its table */"] + ["    {%s}," % ", ".join(map(fmt, w)) for w in belt] + ["};", "static const struct { int last; float speed; } xpush[15] = {%s};   /* 0x1CC738 */" % ", ".join("{%d, %s}" % (a, fmt(b)) for a, b in push)]
    t += ["static const uint8_t xtour[40] = {%s};   /* 0x1CC920 */" % ", ".join(map(str, ex("40I", 0x1CC920))), "static const int xsector[6] = {%s};   /* 0x1CC908 */" % ", ".join(map(str, ex("6I", 0x1CC908)))]
    t += ["static const CxStage xstage[CX_STAGES] = {"] + S + ["};", ""]
    open(os.path.join(ROOT, "src", "reference", "crazyx_tab.h"), "w", newline="\n").write("\n".join(t)); print("table", len(V), "vertices", len(D), "destinations", len(C), "customers"); print("\n".join(S))
def cust(raw, i, ctr):
    from gamedata import PAS, fare_dests
    r = np.frombuffer(raw, PAS)[0]; P = [float(v) for v in r["pos"]]; L, ids, nd = [], [], []; fmt = lambda x: repr(round(float(x), 4)) + "f"
    for s in range(3):
        q = [k for k in fare_dests(r, s) if k >= 0]; assert all(k < len(ctr) for k in q); w = [P] + [ctr[k] for k in q]
        L.append(np.float32(sum(math.dist(x, y) for x, y in zip(w, w[1:])))); nd.append(len(q)); ids.append("{" + ", ".join(map(str, q + [-1] * (4 - len(q)))) + "}")
    return "    {{%s}, {%s}, %d, %d, {%s}, {%s}, 0}," % (", ".join(map(fmt, P)), ", ".join(map(fmt, L)), i, r["type"], ", ".join(map(str, nd)), ", ".join(ids))

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("stage", nargs="*", default=["all"]); ap.add_argument("--only", default="col,wal,tab,model"); ap.add_argument("--jobs", type=int, default=8); a = ap.parse_args()
    os.makedirs(TMP, exist_ok=True); todo = a.only.split(",")
    for n in NEW if a.stage == ["all"] else a.stage:
        if "col" in todo: collision(n)
        if "wal" in todo: walls(n)
        if "model" in todo: model(n, a)
        elif "sky" in todo: skypack(n, a)
    if "tab" in todo: table()
