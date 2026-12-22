"""Checks .cl2 against .col: static data, seams, and the C physics on both.  usage: col2_test.py [static|physics]   outputs in build/col2/"""
import ctypes as C, os, shutil, subprocess, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import convert_col2 as K
R = os.path.abspath(K.R); B = os.path.join(R, "build", "col2"); D = os.path.join(R, "build", "data"); os.makedirs(os.path.join(B, "ref"), exist_ok=True); os.makedirs(os.path.join(B, "new"), exist_ok=True)
GCC = r"C:\msys64\ucrt64\bin\gcc.exe"; ENV = dict(os.environ, PATH=r"C:\msys64\ucrt64\bin;" + os.environ["PATH"])
pc = lambda a: " ".join("%s %.4g" % (n, v) for n, v in zip(("p50", "p99", "p99.9", "max"), np.percentile(a, [50, 99, 99.9, 100])))
FT = np.dtype([("n", "<f4", 3), ("d", "<f4"), ("rad", "<f4"), ("v", "<f4", (4, 3)), ("attr", "<i4"), ("nv", "<i4")])
# the integration into physics_ref.c: exact text replacements, each must match once
PATCH = [("typedef struct { int32_t nGround, nAll; const int32_t *face; } Cell;", '#define COL2_FACE Face\n#include "col2.c"\ntypedef struct { int32_t nGround, nAll; const int32_t *face; } Cell;'),
         ("const Face *face; const float *bounce; } World;", "const Face *face; const float *bounce; Col2 *c2; } World;"),
         ("int idx = col + w->nx * row; float exit; const Cell *c;", "int idx = col + w->nx * row, ng, na; float exit; const Face *fc;"),
         ("c = &w->cell[idx];\n        if (!c->face) break;", "if (!(fc = col2_cell(w->c2, idx, &ng, &na))) break;"),
         ("for (i = 0; i < c->nAll; i++) {\n            const Face *f = &w->face[c->face[i]];", "for (i = 0; i < na; i++) {\n            const Face *f = fc + i;"),
         ("int at[160]; const Cell *c;", "int at[160], ng, na; const Face *fc;"),
         ("!(c = &w->cell[idx])->face) return -1;", "!(fc = col2_cell(w->c2, idx, &ng, &na))) return -1;"),
         ("for (i = 0; i < c->nGround && n < 160; i++) {\n        const Face *f = &w->face[c->face[i]];", "for (i = 0; i < ng && n < 160; i++) {\n        const Face *f = fc + i;")]
def build():
    s = open(os.path.join(R, "src/reference/physics_ref.c"), encoding="utf-8", newline="").read().replace("\r\n", "\n"); open(os.path.join(B, "ref/physics_ref.c"), "w", encoding="utf-8").write(s)
    for a, b in PATCH: assert s.count(a) == 1, a; s = s.replace(a, b)
    open(os.path.join(B, "new/physics_ref.c"), "w", encoding="utf-8").write(s)
    for d in ("ref", "new"):
        shutil.copy(os.path.join(R, "src/dc/viewer/drive.c"), os.path.join(B, d))
        subprocess.check_call([GCC, "-O2", "-std=gnu11", "-ffp-contract=off", "-I" + os.path.join(B, d), "-I" + os.path.join(R, "src/dc"), "-I" + os.path.join(R, "src/dc/viewer")] + ["-DCOMPACT"] * (d == "new") + [os.path.join(R, "tools/dc/col2_run.c"), "-o", os.path.join(B, d, "run.exe"), "-lm"], env=ENV)

def static(c):
    S = K.load(os.path.join(D, c + ".col")); F = S["F"].view(FT).reshape(-1); f64 = np.float64
    L = C.CDLL(os.path.join(B, "col2.dll")); L.col2_file_size.restype = L.col2_cache_size.restype = C.c_size_t; L.col2_cell.restype = C.c_void_p
    raw = open(os.path.join(D, c + ".cl2"), "rb").read(); buf = C.create_string_buffer(raw, len(raw)); assert L.col2_file_size(buf) == len(raw)
    cb = L.col2_cache_size(buf, 8); cache = C.create_string_buffer(cb); h = C.create_string_buffer(4096)
    assert L.col2_open(h, buf, C.c_size_t(len(raw)), cache, C.c_size_t(cb)) == 1
    g, a = C.c_int(), C.c_int(); got, want, bad = [], [], 0
    for i, (G, A, f) in enumerate(S["cells"].tolist()):
        p = L.col2_cell(h, i, C.byref(g), C.byref(a))
        if (p is None) != (f < 0): bad += 1; continue
        if p is None: continue
        if (g.value, a.value) != (G, A): bad += 1; continue
        got.append(np.frombuffer(C.string_at(p, 76 * A), FT)); want.append(S["idx"][f:f + A])
    assert L.col2_cell(h, -1, C.byref(g), C.byref(a)) is None and L.col2_cell(h, len(S["cells"]), C.byref(g), C.byref(a)) is None
    got, want = np.concatenate(got), np.concatenate(want); O = F[want]; tri = O["nv"] == 3
    print(f"{c}: file {len(raw)} cache(8) {cb} total {len(raw)+cb}; cells with wrong presence/counts {bad}; entries {len(want)}; attr differs {(got['attr']!=O['attr']).sum()} nv differs {(got['nv']!=O['nv']).sum()}")
    # the order: each entry must be the original face of that position, i.e. all corners within one grid step
    e = np.abs(got["v"].astype(f64) - O["v"]); lim = np.r_[1, 1, 1, 1]; print("   corner error/axis", pc(np.r_[e[~tri].ravel(), e[tri][:, 1:].ravel()]), "| triangle v0", pc(e[tri][:, 0]))
    print("   entries whose corners are not those of the original face at that position:", int((np.where(tri[:, None], e.max(2) * [0, 1, 1, 1], e.max(2)) > .0079).any(1).sum()), " faces never listed:", len(F) - len(np.unique(want)))
    _, k = np.unique(want, return_index=True); g_, o_, t_ = got[k], O[k], tri[k]; n0, n1 = o_["n"].astype(f64), g_["n"].astype(f64); v = o_["v"].astype(f64)
    pe = np.abs((v * (n1 - n0)[:, None]).sum(2) + (g_["d"].astype(f64) - o_["d"])[:, None]); pe[t_, 0] = 0
    print("   plane error at corners", pc(pe.max(1)), "| normal deg", pc(np.degrees(2 * np.arcsin(np.minimum(1, np.linalg.norm(n1 - n0, axis=1) / 2)))), "| rad", pc(np.abs(g_["rad"].astype(f64) - o_["rad"])))
    seams(o_, g_, t_)

def seams(o, g, tri):
    """edges shared by two faces: same corners before -> same after? and corners lying on another face's edge: gap before / after"""
    def edges(f):
        E, W = [], []
        for t, r in ((tri, (1, 2, 3)), (~tri, (0, 1, 2, 3))):
            i = np.nonzero(t)[0]
            for a, b in zip(r, r[1:] + r[:1]): E.append(np.concatenate([f["v"][i, a], f["v"][i, b]], 1)); W.append(i)
        return np.concatenate(E).astype(np.float64), np.concatenate(W)
    e0, w = edges(o); e1, _ = edges(g)
    def canon(e): s = (e[:, 0] > e[:, 3]) | (e[:, 0] == e[:, 3]) & ((e[:, 2] > e[:, 5]) | (e[:, 2] == e[:, 5]) & (e[:, 1] > e[:, 4])); return np.where(s[:, None], e[:, [3, 4, 5, 0, 1, 2]], e)
    # sharing within 0.002: the original's own rounding noise
    u, inv, n = np.unique(np.round(canon(e0) / .002).astype(np.int64), axis=0, return_inverse=True, return_counts=True); inv = inv.reshape(-1); sh = n[inv] > 1
    order = np.argsort(inv, kind="stable"); s = order[sh[order]]; first = np.r_[True, inv[s][1:] != inv[s][:-1]]; ref = s[np.maximum.accumulate(np.where(first, np.arange(len(s)), 0))]
    def far(e): c = canon(e); return np.abs(c[s] - c[ref]).max(1)
    print("   shared edges", len(s), "| gap before", pc(far(e0)), "| after", pc(far(e1)), "| after > 0:", int((far(e1) > 0).sum()))
    # T junctions: corner within 0.02 of the inside of another face's edge
    lo, hi = np.minimum(e0[:, :3], e0[:, 3:]), np.maximum(e0[:, :3], e0[:, 3:]); P0 = np.unique(np.c_[e0[:, :3], e1[:, :3]], axis=0); P1, P0 = P0[:, 3:], P0[:, :3]
    o_ = np.argsort(P0[:, 0]); P0, P1 = P0[o_], P1[o_]; a = np.searchsorted(P0[:, 0], lo[:, 0] - .02); b = np.searchsorted(P0[:, 0], hi[:, 0] + .02); G0, G1 = [], []
    pick = np.random.default_rng(1).permutation(len(e0))[:12000]
    for i in pick:
        q = np.arange(a[i], b[i]); q = q[(P0[q, 2] > lo[i, 2] - .02) & (P0[q, 2] < hi[i, 2] + .02) & (P0[q, 1] > lo[i, 1] - .02) & (P0[q, 1] < hi[i, 1] + .02)]
        if not len(q): continue
        def dist(e, P):
            A, D_ = e[i, :3], e[i, 3:] - e[i, :3]; L2 = D_ @ D_; t = ((P - A) @ D_) / max(L2, 1e-9); return np.linalg.norm(P - A - np.clip(t, 0, 1)[:, None] * D_, axis=1), t, L2 ** .5
        d, t, l = dist(e0, P0[q]); m = (d < .02) & (t * l > .5) & ((1 - t) * l > .5)
        if m.any(): G0 += d[m].tolist(); G1 += dist(e1, P1[q])[0][m].tolist()
    G0, G1 = np.array(G0), np.array(G1); print("   corners on another edge (sample of 12000 edges):", len(G0), "| gap before", pc(G0), "| after", pc(G1), "| growth max %.4f" % (G1 - G0).max())

def run(kind, data, c, out, *a):
    o = os.path.join(B, f"{c}_{out}.bin"); r = subprocess.run([os.path.join(B, kind, "run.exe"), os.path.join(D, c + data), os.path.join(D, c + ".cam"), o, *map(str, a)], capture_output=True, text=True, env=ENV)
    if r.returncode: raise SystemExit(f"{c} {out}: exit {r.returncode} {r.stdout} {r.stderr}")
    return np.fromfile(o, "<f4"), r.stdout.strip()
def physics(c):
    O, N = (lambda *a: run("ref", ".col", c, *a)), (lambda *a: run("new", ".cl2", c, *a)); T = [c + ":"]
    a, b = O("q0", "query")[0].reshape(-1, 8), N("q1", "query")[0].reshape(-1, 8)
    m = (a[:, 0] == b[:, 0]) & (a[:, 0] >= 0); T.append(f"   400000 queries near the route: ground hit/attr differs {(a[:,0]!=b[:,0]).sum()} (ground only in original {((a[:,0]>=0)&(b[:,0]<0)).sum()}, only in compact {((a[:,0]<0)&(b[:,0]>=0)).sum()}); height |dy| {pc(np.abs(a-b)[m,1])}, >0.05: {(np.abs(a-b)[m,1]>.05).sum()}")
    m = (a[:, 2] == b[:, 2]) & (a[:, 2] >= 0); T.append(f"   rays: hit/attr differs {(a[:,2]!=b[:,2]).sum()} (hit/miss {((a[:,2]<0)!=(b[:,2]<0)).sum()}) of {(a[:,2]>=0).sum()} hits; distance error {pc((np.abs(a-b)[:,3]*a[:,7])[m])}; sweep end {pc(np.linalg.norm(a[:,4:7]-b[:,4:7],axis=1))}")
    n = 60000
    for car in (0, 13):
        x, s0 = O("d0", "drive", n, car); y, s1 = N("d1", "drive", n, car); z, s2 = O("d2", "drive", n, car, 0.005); x, y, z = (v.reshape(-1, 6) for v in (x, y, z))
        dv = lambda p: np.linalg.norm(p[:, :3] - x[:, :3], axis=1)
        first = lambda q, l: int(np.argmax(q > l)) if (q > l).any() else -1
        T += [f"   route, car {car}, {n} frames: original: {s0}\n      compact: {s1}\n      original started 0.005 higher: {s2}"]
        for nm, p in (("compact", y), ("start +0.005", z)):
            q = dv(p); X = x[::2, [0, 1, 2]]; L_ = np.concatenate([np.sqrt(np.min(((r[:, None] - X[None]) ** 2).sum(2), 1)) for r in np.array_split(p[::60, :3], 40)])
            T.append(f"      {nm}: distance to the nearest point of the original's track: {pc(L_)}; mean speed {np.abs(p[:,3]).mean():.3f} (original {np.abs(x[:,3]).mean():.3f})")
            T.append(f"      {nm}: distance at the same frame: {pc(q)}; first frame >1: {first(q,1)}, >10: {first(q,10)}")
    st = os.path.join(B, c + "_state.bin"); O("s", "save", n, st); s = O("r0", "replay", st)[0].reshape(-1, 8); u = N("r1", "replay", st)[0].reshape(-1, 8); w = O("r2", "replay", st, 0.005)[0].reshape(-1, 8)
    for nm, p in (("compact", u), ("original +0.005 up", w)):
        T.append(f"   {len(s)} restarts from original states, same input, {nm}: after 1 frame {pc(np.linalg.norm(p[:,4:7]-s[:,4:7],axis=1))}; after 60 frames {pc(np.linalg.norm(p[:,:3]-s[:,:3],axis=1))}; falls {int(p[:,3].sum())} vs {int(s[:,3].sum())}")
    runs = 12000; x, s0 = O("t0", "stress", runs); y, s1 = N("t1", "stress", runs); x, y = x.reshape(-1, 4), y.reshape(-1, 4)
    T.append(f"   stress, {runs} x 360 frames, all 15 cars: original {s0}; compact {s1}\n      runs with a fall only in original {((x[:,3]>0)&(y[:,3]==0)).sum()}, only in compact {((x[:,3]==0)&(y[:,3]>0)).sum()}, both {((x[:,3]>0)&(y[:,3]>0)).sum()}; end distance {pc(np.linalg.norm(x[:,:3]-y[:,:3],axis=1))}, <1 unit: {(np.linalg.norm(x[:,:3]-y[:,:3],axis=1)<1).mean():.3f}")
    z, s2 = O("t2", "stress", runs, 0.005); z = z.reshape(-1, 4); T.append(f"      control, original started 0.005 higher: {s2}; end distance {pc(np.linalg.norm(x[:,:3]-z[:,:3],axis=1))}, <1 unit: {(np.linalg.norm(x[:,:3]-z[:,:3],axis=1)<1).mean():.3f}; fall only without {((x[:,3]>0)&(z[:,3]==0)).sum()}, only with {((x[:,3]==0)&(z[:,3]>0)).sum()}")
    return "\n".join(T)
if __name__ == "__main__":
    w = sys.argv[1:] or ["static", "physics"]
    if "static" in w:
        subprocess.check_call([GCC, "-O2", "-std=c99", "-Wall", "-Wextra", "-shared", os.path.join(R, "src/dc/col2.c"), "-o", os.path.join(B, "col2.dll")], env=ENV)
        os.add_dll_directory(r"C:\msys64\ucrt64\bin")
        for c in ("ac", "lv", "sa"): static(c)
    if "physics" in w:
        from concurrent.futures import ThreadPoolExecutor as Ex
        build()
        for c in ("ac", "lv", "sa"):
            q = []
            for ENV["SLOTS"] in ("4", "8", "32"): q.append(run("new", ".cl2", c, "q" + ENV["SLOTS"], "query")[0].tobytes())
            del ENV["SLOTS"]; print(c, "4, 8 and 32 cached cells give identical query results:", q[0] == q[1] == q[2])
        for r in Ex(3).map(physics, ("ac", "lv", "sa")): print(r)
