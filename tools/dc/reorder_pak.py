"""Chunk order in the city packs: simulates loading along routes and writes packs with fewer disc seeks.
usage: reorder_pak.py [ac lv sa] [--src build/data] [--out build/work_disc] [--sim-only]      check: reorder_pak.py --check OLD.pak NEW.pak
Only the place of the chunk data in the file changes. Directory entries keep their number, so chunk indices stay valid; works for pack versions 1 and 2.
Loader model = stream() in src/dc/viewer/viewer.c: one request at a time, nearest first, chunks behind the camera +1500, 4 MB in RAM, no eviction of nearer chunks.
Disc model: every read command costs CMD s, a jump costs SEEK s (or the time to read over the gap when that is shorter), then bytes / RATE. Not measured on a console."""
import argparse, os, struct, sys
from concurrent.futures import ProcessPoolExecutor
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, os.path.join(ROOT, "tools"))
CITY = ["ac", "lv", "sa"]; SECT = 2048; BUDGET = 4 << 20; CMD = 0.003; V = 300.0                  # V: units/s = 108 km/h
DISCS = [("fast 1.5MB/s 0.08s", 1.5e6, 0.08), ("base 1.0MB/s 0.15s", 1.0e6, 0.15), ("slow 0.6MB/s 0.25s", 0.6e6, 0.25)]
up = lambda n: (n + SECT - 1) // SECT * SECT

class Pack:
    def __init__(s, path):
        s.f = open(path, "rb").read(); assert s.f[:4] == b"CTPK"; s.ver = struct.unpack_from("<H", s.f, 4)[0]; s.n, s.dof = struct.unpack_from("<2I", s.f, 16); s.data, = struct.unpack_from("<I", s.f, 40); s.far, = struct.unpack_from("<f", s.f, 64)
        d = np.frombuffer(s.f, np.uint8, s.n * 64, s.dof).reshape(-1, 64); g = d.view("<f4"); i = d.view("<u4"); s.org, s.half, s.rad = g[:, 0:3].astype(float), g[:, 4:7].astype(float), g[:, 7].astype(float); s.off, s.size = i[:, 8].astype(np.int64), i[:, 9].astype(np.int64)

# ---------------------------------------------------------------- routes
def lanes(city, seed, seconds):
    """random drive over the traffic lanes, joined end to end"""
    import gamedata
    S = gamedata.splines(CITY.index(city)); r = np.random.default_rng(seed); P, L, k = [], 0.0, int(r.integers(len(S))); start = np.array([x[0][0] for x in S], float); used = np.zeros(len(S))
    while L < seconds * V:
        p = S[k][0].astype(float); nx = [x for x in S[k][2:4] if x < len(S)]
        if len(p) > 1: L += np.linalg.norm(np.diff(p, axis=0), axis=1).sum()
        P.append(p); used[k] += 1
        k = int(r.choice(nx)) if nx else int((np.linalg.norm(start - p[-1], axis=1) + used * 2000).argmin())            # dead end: nearest other lane, no teleport
    return np.concatenate(P)
class Route:
    def __init__(s, P, speed=V, dt=1 / 30):
        P = P[np.r_[True, np.linalg.norm(np.diff(P, axis=0), axis=1) > 0.5]]; d = np.linalg.norm(np.diff(P, axis=0), axis=1); t = np.r_[0, np.cumsum(d)] / speed; T = np.arange(0, t[-1], dt)
        s.dt = dt; s.E = np.stack([np.interp(T, t, P[:, k]) for k in range(3)], 1); D = np.stack([np.interp(T + 0.3, t, P[:, k]) for k in (0, 2)], 1) - s.E[:, [0, 2]]
        for i in range(1, len(D)): D[i] = D[i - 1] + (D[i] / (np.linalg.norm(D[i]) + 1e-6) - D[i - 1]) * 0.1
        s.D = D / (np.linalg.norm(D, axis=1, keepdims=True) + 1e-6)

# ---------------------------------------------------------------- loader
def simulate(pk, off, route, rate, seek, merge=0, gap=0, tail=True, log=None):
    """merge: joined reads up to that many bytes (0 = one chunk per read); gap: bytes of unwanted data read over; tail: odd ends need a second command"""
    n = pk.n; state = np.zeros(n, bool); size = pk.size; end = off + up(size); order = np.argsort(off); rank = np.argsort(order); resident = 0; head = -1; reads = seeks = 0; byt = 0
    clk, req, done = 0.0, None, 0.0; pend = minute = 0; first = True; hole = []
    for f in range(len(route.E)):
        now = f * route.dt; e, d = route.E[f], route.D[f]; q = np.maximum(np.abs(e[[0, 2]] - pk.org[:, [0, 2]]) - pk.half[:, [0, 2]], 0); dist = np.hypot(q[:, 0], q[:, 1]); want = (dist < pk.far) & ~state
        if first:                                      # surroundings are loaded before the start (preload)
            state |= dist < min(pk.far, 2500); resident = int(size[state].sum()); want &= ~state; first = False
        if req is not None and now >= done: state[req] = True; want[req] = False; req = None
        w = want.copy(); pend += int(w.sum()); minute += int(w.sum()) if now < 60 else 0; v = (pk.org[:, 0] - e[0]) * d[0] + (pk.org[:, 2] - e[2]) * d[1]; ahead = v > -pk.rad; m = w & ahead
        h = float(dist[m].min()) if m.any() else pk.far; hole.append(h)
        if req is None and w.any():
            key = np.where(w, dist + np.where(ahead, 0, 1500.0), 1e9); b = int(key.argmin()); bd = key[b]; group = [b]
            if merge:
                lo = hi = rank[b]
                for step in (1, -1):
                    while True:
                        j = (hi if step > 0 else lo) + step
                        while 0 <= j < n and not w[order[j]]: j += step
                        if not 0 <= j < n: break
                        c = order[j]; a0, a1 = min(off[order[lo]], off[c]), max(end[order[hi]], end[c]); g = off[c] - end[order[hi]] if step > 0 else off[order[lo]] - end[c]
                        if g > gap or a1 - a0 > merge: break
                        group.append(int(c)); lo, hi = min(lo, j), max(hi, j)
            need = int(size[group].sum())
            if resident + need > BUDGET:
                far = np.nonzero(state & (dist > bd))[0]
                for c in far[np.argsort(-dist[far])]:
                    if resident + need <= BUDGET: break
                    state[c] = False; resident -= int(size[c])
            while resident + need > BUDGET and len(group) > 1: need -= int(size[group.pop()])
            if resident + need > BUDGET: continue
            a0, a1 = int(off[group].min()), int(end[group].max()); t = CMD * (2 if tail and not merge and size[b] % SECT and size[b] > SECT else 1)
            if a0 != head: g = a0 - head; t += min(seek, g / rate) if head >= 0 and g > 0 else seek; seeks += 1
            t += (a1 - a0) / rate; head = a1; reads += 1; byt += a1 - a0; resident += need; req = np.array(group); done = max(now, done if done > now - route.dt else now) + t
            if log is not None: log.append((now, group))
    T = len(route.E) * route.dt; hole = np.array(hole)
    return dict(pending=pend / len(route.E), minute=minute / min(len(route.E), 60 / route.dt), near=float((hole < 1500).mean() * 100), sight=float(np.percentile(hole, 10)), reads=reads / T, seeks=seeks / T, mb=byt / T / 1e6)

# ---------------------------------------------------------------- orders
def hilbert(x, y, bits=10):
    d = 0; s = 1 << bits - 1
    while s:
        a, b = int((x & s) > 0), int((y & s) > 0); d += s * s * (3 * a ^ b)
        if not b:
            if a: x, y = s - 1 - x & (1 << bits) - 1, s - 1 - y & (1 << bits) - 1
            x, y = y, x
        s >>= 1
    return d
def spatial(pk):
    c = pk.org[:, [0, 2]]; q = ((c - c.min(0)) / (np.ptp(c, axis=0).max() + 1) * 1023).astype(int); return np.argsort([hilbert(int(a), int(b)) for a, b in q], kind="stable")
def together(pk, routes, window=24):
    """chain of chunks that are wanted at about the same time: weights from ideal (instant) loading of training drives"""
    W = np.zeros((pk.n, pk.n))
    for r in routes:
        seen = np.zeros(pk.n, bool); seq = []
        for f in range(0, len(r.E), 3):
            e, q = r.E[f], np.maximum(np.abs(r.E[f][[0, 2]] - pk.org[:, [0, 2]]) - pk.half[:, [0, 2]], 0); d = np.hypot(q[:, 0], q[:, 1]); new = np.nonzero((d < pk.far) & ~seen)[0]; seq += list(new) if f else []; seen |= d < pk.far; seen &= d < pk.far * 1.3
        for i, a in enumerate(seq):
            for k, b in enumerate(seq[i + 1:i + window]): W[a, b] += 1 / (k + 2); W[b, a] += 1 / (k + 2)
    c = pk.org[:, [0, 2]]; D = np.linalg.norm(c[:, None] - c[None], axis=2); W = W + 0.05 / (1 + D / 500); np.fill_diagonal(W, 0)
    iu = np.triu_indices(pk.n, 1); o = np.argsort(-W[iu]); deg = np.zeros(pk.n, int); comp = np.arange(pk.n); nb = [[] for _ in range(pk.n)]
    for a, b in zip(iu[0][o], iu[1][o]):               # greedy: strongest links first, everybody gets at most two neighbours, no loops
        if deg[a] < 2 and deg[b] < 2 and comp[a] != comp[b]: nb[a].append(b); nb[b].append(a); deg[a] += 1; deg[b] += 1; comp[comp == comp[b]] = comp[a]
    s = int(np.nonzero(deg < 2)[0][0]); path = [s]; prev = -1
    while True:
        nx = [x for x in nb[path[-1]] if x != prev]
        if not nx: break
        prev = path[-1]; path.append(int(nx[0]))
    p = np.array(path); assert len(p) == pk.n
    for _ in range(6):                                 # 2-opt: turn a section round when both new links are stronger
        gain = 0
        for i in range(pk.n - 2):
            g = W[p[i], p[i + 2:-1]] + W[p[i + 1], p[i + 3:]] - W[p[i], p[i + 1]] - W[p[i + 2:-1], p[i + 3:]]
            if len(g) and g.max() > 1e-9: j = i + 2 + int(g.argmax()); p[i + 1:j + 1] = p[i + 1:j + 1][::-1].copy(); gain += g.max()
        if gain < 1e-6: break
    return p
def place(pk, order): o = np.zeros(pk.n, np.int64); o[order] = pk.data + np.r_[0, np.cumsum(up(pk.size[order]))[:-1]]; return o

# ---------------------------------------------------------------- output
def write(pk, off, path):
    b = bytearray(pk.f)
    for i in range(pk.n):
        s = int(pk.size[i]); o = int(off[i]); b[o:o + up(s)] = pk.f[pk.off[i]:pk.off[i] + s].ljust(up(s), b"\0"); struct.pack_into("<I", b, pk.dof + i * 64 + 32, o)
    os.makedirs(os.path.dirname(path), exist_ok=True); open(path, "wb").write(b)
def check(old, new):
    a, b = Pack(old), Pack(new); assert a.n == b.n and len(a.f) == len(b.f); x, y = bytearray(a.f[:a.data]), bytearray(b.f[:b.data])
    for i in range(a.n): p = a.dof + i * 64 + 32; x[p:p + 4] = y[p:p + 4] = bytes(4)
    assert x == y, "header, directory or textures differ"; o = np.argsort(b.off); assert b.off[o[0]] == b.data and (b.off[o][1:] == (b.off + up(b.size))[o][:-1]).all() and (b.off + up(b.size)).max() == len(b.f) and not (b.off % SECT).any(), "gaps or overlaps"
    for i in range(a.n): assert a.f[a.off[i]:a.off[i] + a.size[i]] == b.f[b.off[i]:b.off[i] + b.size[i]], ("chunk", i)
    print(f"{os.path.basename(new)}: version {b.ver}, {a.n} chunks byte-identical, everything before the chunk data identical except the offsets; {int((a.off != b.off).sum())} chunks moved")

def preload(pk, off, e, rate, seek, joined):
    """seconds to load everything inside the draw distance from a standing start; joined: in file order, gaps up to 64 KB read over, 128 KB at a time"""
    q = np.maximum(np.abs(e[[0, 2]] - pk.org[:, [0, 2]]) - pk.half[:, [0, 2]], 0); w = np.nonzero(np.hypot(q[:, 0], q[:, 1]) < pk.far)[0]; w = w[np.argsort(off[w])]
    if not joined: return len(w), float(sum(seek + CMD * 2 + pk.size[w] / rate))
    t = 0.0; head = -1
    for c in w: g = off[c] - head; near = head >= 0 and g <= 65536; t += (g / rate if near else seek) + up(pk.size[c]) / rate + CMD * up(pk.size[c]) / 131072; head = off[c] + up(pk.size[c])
    return len(w), float(t)

def job(a):
    city, src, out, simonly, sp = a; pk = Pack(os.path.join(src, city + ".pak")); cam = Route(np.fromfile(os.path.join(ROOT, "build/data", city + ".cam"), "<f4").reshape(-1, 3).astype(float), sp)
    train = [Route(lanes(city, 100 + i, 500), sp) for i in range(8)]; test = [Route(lanes(city, 900 + i, 240), sp) for i in range(3)]
    train.append(cam); O = {"today": pk.off, "spatial": place(pk, spatial(pk)), "together": place(pk, together(pk, train))}; R = []
    tune = {k: np.mean([simulate(pk, O[k], r, 1e6, 0.15, 131072, 16384)["pending"] for r in [Route(lanes(city, 500 + i, 300), sp) for i in range(3)] + [cam]]) for k in O}; best = min(("spatial", "together"), key=tune.get)
    for dn, rate, seek in DISCS:
        for k in O:
            for ml, mg, gp in (("single", 0, 0), ("joined", 131072, 16384)):
                x = simulate(pk, O[k], cam, rate, seek, mg, gp); y = [simulate(pk, O[k], r, rate, seek, mg, gp) for r in test]; R.append((city, dn, k, ml, x, {q: np.mean([z[q] for z in y]) for q in x}))
    if not simonly: write(pk, O[best], os.path.join(out, city + ".pak")); check(os.path.join(src, city + ".pak"), os.path.join(out, city + ".pak"))
    for dn, rate, seek in DISCS: n, a0 = preload(pk, pk.off, cam.E[0], rate, seek, False); R.append((n, dn, a0, preload(pk, pk.off, cam.E[0], rate, seek, True)[1], preload(pk, O[best], cam.E[0], rate, seek, True)[1]))
    return R, best, tune

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("city", nargs="*"); ap.add_argument("--src", default=os.path.join(ROOT, "build/data")); ap.add_argument("--out", default=os.path.join(ROOT, "build/work_disc")); ap.add_argument("--speed", type=float, default=V, help="units/s"); ap.add_argument("--sim-only", action="store_true"); ap.add_argument("--check", nargs=2); a = ap.parse_args()
    if a.check: check(*a.check); sys.exit()
    assert os.path.realpath(a.src) != os.path.realpath(a.out), "never over the source"; c = a.city or CITY
    with ProcessPoolExecutor(3) as ex:
        for R, best, tune in ex.map(job, [(x, a.src, a.out, a.sim_only, a.speed) for x in c]):
            print(f"\n{R[0][0]}: written order = {best}, mean waiting on 3 other drives + .cam: " + ", ".join(f"{k} {v:.1f}" for k, v in tune.items()) + "\n" + f"{'disc':20}{'order':10}{'reads':8}| .cam route: waiting  first 60 s  clear view | unseen drives: waiting  near-hole%  clear view | jumps/s  MB/s")
            for _, d, k, m, x, y in R[:-3]: print(f"{d:20}{k:10}{m:8}|{x['pending']:20.1f}{x['minute']:12.1f}{x['sight']:12.0f} |{y['pending']:23.1f}{y['near']:12.1f}{y['sight']:12.0f} |{x['seeks']:8.1f}{x['mb']:6.2f}")
            for n, d, x, y, z in R[-3:]: print(f"start, {n} chunks up to the draw distance, {d}: one by one {x:.1f} s, joined {y:.1f} s, joined + new order {z:.1f} s")
