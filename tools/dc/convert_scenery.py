"""Sky domes, sea and objects placed by code (banks 20-22) -> build/data/{ac,lv,sa}.sky
A .sky file is an ordinary city pack (docs/DCPACK.md) plus a placement table: header.reserved[0] = file offset, [1] = count of 64-byte records (scenery.h scn_item_t).
What is drawn, where and how it moves was read from default.xbe: docs/SCENERY.md.   usage: convert_scenery.py ac|lv|sa|all [--tex-target 240000] [--jobs 4]"""
import os, sys, struct, argparse, types, collections
os.environ.setdefault("CT3_FIXED_LIGHT", "1")
import convert_city as cc
import numpy as np
import gxmd

BANK = {"ac": 20, "lv": 21, "sa": 22}
BACK, FOLLOW, JITTER, LAMP_BASE, LAMP_HEAD, WATER = 1, 2, 4, 8, 16, 32
REC = struct.Struct("<14f2I")                          # pos3 scale3 maxdist du dv sinu sinv roty rotz angle | chunk flags
UVMOVE = 0x08000000                                    # stage word bit: the coordinates go through the matrix set at 0xA6F40

def item(obj, **k): return dict(dict(obj=obj, frames=0, pos=(0, 0, 0), scale=(1, 1, 1), dist=0., sin=(0, 0), roty=0., rotz=0., ang=0., flags=0, skip=()), **k)
SCENE = {
 "ac": [item(0x01, scale=(4, 2, 4), pos=(0, -500, 0), flags=BACK | FOLLOW), item(0x24, sin=(.2, .2)), item(0x00, sin=(.2, .2)), item(0x03, sin=(.2, .2)), item(0x23, sin=(.2, .2)),
        item(0x04, frames=30), item(0x26, pos=(5300, 1370.2, 3100), ang=0x8000, dist=3000.), item(0x26, pos=(5150, -1049.8, 11530), ang=0xE000, dist=3000.)],
 "lv": [item(0x46, flags=BACK), item(0x26, sin=(0, .2)), item(0x27, sin=(0, .2)), item(0x28, frames=30), item(0x00, frames=30), item(0x23, pos=(-600, 100, 600), roty=0x96),
        item(0x21, pos=(-750, 360, 770), roty=0x64), item(0x22, pos=(-750, 360, 770), roty=0x64, rotz=0xC8), item(0x25, pos=(-2850, -665.5, 13050), flags=LAMP_BASE), item(0x24, pos=(-2850, -665.5, 13050), flags=LAMP_HEAD)],
 "sa": [item(0x3E, flags=BACK), item(0x3D, sin=(0, .2), skip=(1,)), item(0x3C, sin=(0, .2), skip=(1,), pos=(-615, -3, -4089), dist=5000.)] +
       [item(0x00, frames=30, pos=p, dist=2000.) for p in ((1270, 3, -3550), (1270, 3, -4550))] + [item(0x1E, frames=30, pos=p, dist=2000.) for p in ((-7060, 53, -2400), (1025, -77, 520))]}
FAR = {"ac": 5000., "lv": 8000., "sa": 4500.}          # table 0x1C2A68

def simplify(vb, T, tol=2e-3):
    """remove vertices that change nothing: flat surroundings, one affine UV map, one colour.  Only existing vertices are used."""
    P = gxmd.field(vb, "pos").astype(float); n = len(P); UV = gxmd.field(vb, "uv0").astype(float) if "uv0" in vb["off"] else np.zeros((n, 2))
    C = gxmd.field(vb, "col").astype(float) if "col" in vb["off"] else np.zeros((n, 1)); N = gxmd.field(vb, "nrm") if "nrm" in vb["off"] else np.zeros((n, 3))
    K = np.concatenate([P, np.round(UV * 4096), C, np.round(N * 64)], 1); _, first, inv = np.unique(K, axis=0, return_index=True, return_inverse=True); T = first[inv.ravel()][T]
    tr = {i: tuple(t) for i, t in enumerate(T.tolist()) if len(set(t)) == 3}; at = collections.defaultdict(set)
    for i, t in tr.items():
        for v in t: at[v].add(i)
    def nor(a, b, c): return np.cross(P[b] - P[a], P[c] - P[a])
    todo = collections.deque(sorted(at)); queued = set(todo)
    while todo:
        v = todo.popleft(); queued.discard(v); ring = at[v]
        if not ring: continue
        ts = [tr[i] for i in ring]; ns = [nor(*t) for t in ts]; j = int(np.argmax([x @ x for x in ns])); L = np.linalg.norm(ns[j])
        if L < 1e-3: continue
        nn = ns[j] / L; ids = sorted({x for t in ts for x in t}); D = P[ids] - P[v]
        if np.abs(D @ nn).max() > .05 or (C[ids] != C[v]).any() or np.abs(N[ids] - N[v]).max() > .02 or any(x @ nn <= 0 for x in ns): continue
        a, b, c = ts[j]; M = np.linalg.lstsq(np.array([P[b] - P[a], P[c] - P[a], nn]), np.array([UV[b] - UV[a], UV[c] - UV[a], [0, 0]]), rcond=None)[0]
        if np.abs(D @ M - (UV[ids] - UV[v])).max() > tol: continue
        cnt = collections.Counter(x for t in ts for x in t if x != v); rim = [x for x, k in cnt.items() if k != 2]
        if rim:
            if len(rim) != 2: continue
            e, f = P[rim[0]] - P[v], P[rim[1]] - P[v]
            if e @ f >= 0 or np.linalg.norm(np.cross(e, f)) > 1e-3 * np.linalg.norm(e) * np.linalg.norm(f): continue
        best = None
        for u in rim or cnt:
            new = [tuple(u if x == v else x for x in t) for t in ts if u not in t]; q = 1e9
            for t in new:
                m = nor(*t) @ nn; l = max(((P[t[i]] - P[t[i - 1]]) ** 2).sum() for i in range(3)); q = min(q, m / l)
            if any(len(at[x] & at[u]) > 2 for x in cnt if x != u): q = -1
            if q > .01 and (best is None or q > best[0]): best = q, u
        if best is None: continue
        u = best[1]
        for i in list(ring):
            t = tr[i]
            for x in t: at[x].discard(i)
            if u in t: del tr[i]
            else:
                tr[i] = tuple(u if x == v else x for x in t)
                for x in tr[i]: at[x].add(i)
        for x in cnt:
            if x not in queued: queued.add(x); todo.append(x)
    return np.array(list(tr.values()), np.int64).reshape(-1, 3)

def scene(city):
    """-> vertex buffers, new object list (one per chunk), placement records without chunk numbers, statistics"""
    V, O, _ = gxmd.parse(open(os.path.join(cc.ROOT, f"extracted/Media/bank{BANK[city]}.mdl"), "rb").read()); objs, recs, made, info = [], [], {}, []
    def lst(m, T): return dict(m, prim=2, idx=T.ravel())
    for it in SCENE[city]:
        key = it["obj"], it["sin"], it["skip"]
        if key not in made:
            ob = O[it["obj"]]; parts = collections.defaultdict(list); before = after = 0
            for k in it["skip"]:                       # second pass: the same picture blended 50% over itself, so nothing changes
                a, b = ob["meshes"][0], ob["meshes"][k]; rows = lambda m: {tuple(x) for x in np.round(np.concatenate([gxmd.field(V[m["vb"]], f)[m["idx"]] for f in ("pos", "uv0")], 1), 2).tolist()}
                assert a["tex"] == b["tex"] and rows(a) == rows(b)
            for mi, m in enumerate(ob["meshes"]):
                if mi in it["skip"]: continue
                T = gxmd.tris(m); vb = V[m["vb"]]; before += len(T); mv = (0., 0., 0)
                if city == "lv" and it["obj"] == 0x28:  # tex*tex*2*light on the Xbox -> tex * (2 * average * light)
                    w = [min(255, int(round((x >> 24) * 2 * AVG))) for x in (m["hdr"][11], m["hdr"][12])]; h = list(m["hdr"]); h[11] = w[0] * 0x01010100 | 0xB2; h[12] = w[1] * 0x01010100 | 0xB2
                    m = dict(m, hdr=tuple(h), stages=(0x80600010, 0x111, 0x40000000, 0x20002002), tex=[16])
                if it["frames"]:
                    uv = [gxmd.field(V[q["vb"]], "uv0").astype(float)[gxmd.tris(q)] for q in (O[it["obj"] + f]["meshes"][mi] for f in range(it["frames"]))]
                    d = (uv[1] - uv[0]).mean(1); lin = (uv[5] - uv[0]).mean(1); ok = np.abs(lin - 5 * d).max(1) < .02
                    turns = np.round(d * it["frames"]) / it["frames"]
                    if city == "lv" and it["obj"] == 0x28: turns[:] = (-1 / 30, 0); ok[:] = True      # v only sways by about 0.1
                    for row in np.unique(np.concatenate([turns, ok[:, None]], 1), axis=0):
                        s = (turns == row[:2]).all(1) & (ok == bool(row[2])); parts[(row[0] / 2, row[1] / 2, 0) if row[2] else (0., 0., JITTER)].append((m, T[s]))
                else:
                    wet = any(w >> 31 and w & UVMOVE for w in m["stages"]) and any(it["sin"]); parts[(0., 0., WATER if wet else 0)].append((m, T))
            made[key] = []
            for mv, ms in parts.items():
                out = []
                for m, T in ms:
                    P = gxmd.field(V[m["vb"]], "pos").astype(float); area = lambda t: np.linalg.norm(np.cross(P[t[:, 1]] - P[t[:, 0]], P[t[:, 2]] - P[t[:, 0]]), axis=1).sum(); a0 = area(T)
                    T = simplify(V[m["vb"]], T); after += len(T); assert abs(area(T) - a0) <= 2e-4 * a0 + 1e-3, (it["obj"], mi, area(T), a0)
                    if len(T): out.append(lst(m, T))
                made[key].append((len(objs), mv)); objs.append(dict(id=len(objs), bound=ob["bound"], meshes=out, sprites=[]))
            info.append((it["obj"], before, after, len(parts)))
        for oi, (du, dv, fl) in made[key]:
            s = it["sin"] if fl & WATER else (0, 0); recs.append((oi, [*it["pos"], *it["scale"], it["dist"], du, dv, *s, it["roty"], it["rotz"], it["ang"]], it["flags"] | fl))
    while len(objs) < len(O): objs.append(dict(id=0xFFFF, bound=(0,) * 7, meshes=[], sprites=[]))
    return V, objs, recs, info

def average(city):
    if city != "lv": return 1.
    im = cc.gxtx; art = open(os.path.join(cc.ROOT, f"extracted/Media/bank{BANK[city]}.art"), "rb").read(); return float(im.decode(art, im.offsets(art)[16])[0][..., :3].mean() / 255)

def init(bank, A, dims):                               # replaces convert_city.init inside its worker processes
    global AVG
    AVG = average(A.scene); cc.V, cc.O, _, _ = scene(A.scene); cc.ARG, cc.DIM = A, dims

def convert(city, a):
    global AVG
    AVG = average(city); _, objs, recs, info = scene(city); tmp = os.path.join(cc.ROOT, "build", "work_scenery"); cc.CITY[city] = (BANK[city], FAR[city]); cc.init = init
    A = types.SimpleNamespace(scene=city, out=tmp, sun=(.4, .8, .45), sun_scale=.7, ambient_scale=1., emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=1500., tex_target=a.tex_target, max_tex=256, jobs=a.jobs)
    cc.convert(city, A); d = bytearray(open(os.path.join(tmp, city + ".pak"), "rb").read()); nch, do = struct.unpack_from("<2I", d, 16); at = {}
    for i in range(nch): at[struct.unpack_from("<I", d, do + i * 64 + 40)[0]] = i
    tab = b"".join(REC.pack(*r, at[oi], fl) for oi, r, fl in recs if oi in at); struct.pack_into("<2I", d, 116, len(d), len(tab) // 64); d += tab; struct.pack_into("<I", d, 12, len(d))
    p = os.path.join(a.out, city + ".sky"); open(p, "wb").write(d)
    ram = nch * 64 + len(tab) + sum(struct.unpack_from("<I", d, do + i * 64 + 36)[0] for i in range(nch)); tri = [struct.unpack_from("<I", d, do + i * 64 + 56)[0] for i in range(nch)]
    print(f"[{city}] {p}: {len(d)} bytes, RAM {ram + struct.unpack_from('<I', d, 56)[0]}, VRAM {struct.unpack_from('<I', d, 36)[0]}, triangles stored {sum(tri)}, placed {sum(tri[at[o]] for o, _, _ in recs if o in at)}, items {len(tab)//64}")
    for o, b, c, k in info: print(f"   object {o:#04x}: {b} -> {c} triangles, {k} part(s)")

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("city", choices=[*BANK, "all"]); ap.add_argument("--out", default=os.path.join(cc.ROOT, "build", "data")); ap.add_argument("--tex-target", type=int, default=240000); ap.add_argument("--jobs", type=int, default=4)
    a = ap.parse_args()
    for c in BANK if a.city == "all" else [a.city]: convert(c, a)
