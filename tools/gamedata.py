"""Placement data parsers + validation + maps + fare rules.  Spec: docs/GAMEDATA.md (addresses are VAs in default.xbe).
usage: gamedata.py validate | fares | map [ac|lv|sa]      (paths are relative to the project root)"""
import sys, os, struct, bisect
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from xbe import XBE
MEDIA = os.path.join(ROOT, "extracted", "Media")
CITY = ("AC", "LV", "SA")                       # index = city number at 0x2BA394; C1/C2/C3 = 0/1/2
_x = XBE(os.path.join(ROOT, "extracted", "default.xbe"))
def xu(fmt, va): return struct.unpack_from("<" + fmt, _x.d, _x.off(va))
def u32(va, n=1): r = xu(f"{n}I", va); return r if n > 1 else r[0]
def f32(va, n=1): r = xu(f"{n}f", va); return r if n > 1 else r[0]
def load(*p): return open(os.path.join(MEDIA, *p), "rb").read()

# ---------- fares ----------
PAS = np.dtype([("pos", "<f4", 3), ("type", "u1"), ("dest", "i1", 12), ("pad", "u1"), ("mask", "<u2")])
def passengers(city, variant):
    """PasDat: 500 x 28B, the game reads the first 350 (0x1CBBEC); type 0xFF = unused"""
    a = np.frombuffer(load("PasDat", f"CT2KC{city+1}_{variant}.D00"), PAS)
    return [(i, r) for i, r in enumerate(a[:u32(0x1CBBEC + 4 * city)]) if r["type"] != 0xFF]
def fare_dests(r, slot):
    """destination ids for time slot 0..2 (0x5A6F0): slot = (frame / 600) % 3"""
    d = [int(v) for v in r["dest"]]
    if d[3] == -1: return [d[slot]]
    base = 0 if d[4] == -1 else slot * 4
    return [d[base + k] for k in range(4) if r["mask"] >> (slot * 4 + k) & 1]
def destinations(city):
    """polygons in the exe; centre = vertex mean, radius = 1.2 x farthest vertex (0x5A340, 0x58DD0)"""
    n, p = u32(u32(0x1CBAE0 + 4 * city)), u32(u32(0x1CBAB4 + 4 * city)); out = []
    for i in range(n):
        k, q = u32(p + 8 * i, 2); v = np.array(f32(q, 3 * k)).reshape(-1, 3); c = v.mean(0)
        out.append((c, 1.2 * float(np.linalg.norm(v - c, axis=1).max()), v))
    return out

# ---------- splines ----------
def splines(kind):
    """kind 0/1/2 = city traffic, 3 = Crazy X. list of (points, flags, next0, next1, prev, lane)"""
    d = load("Spline", f"SPL_{(CITY + ('CX',))[kind]}.bin"); p, n = u32(0x19065C + 8 * kind, 2); out = []
    for k in range(n):
        a, b, l = u32(p + 12 * k, 3); c, = struct.unpack_from("<I", d, b); assert c == (b - a) // 12
        out.append((np.frombuffer(d, "<f4", 3 * c, a).reshape(-1, 3),) + xu("I4H", l))
    return out
class Nav:
    """guide-arrow / fare-distance graph: 0x3BA40 (tables), 0x3BB90 (nearest), 0x3E5B0 (distance)"""
    TAB = ((0x1C6CD0, 61), (0x1C79F8, 59), (0x1C8608, 85))
    def __init__(s, city):
        d = load("Spline", f"SPL_{CITY[city]}.bin"); s.city = city; p, n = s.TAB[city]; s.P = []; s.L = []
        for k in range(n):
            a, b, l = u32(p + 12 * k, 3); c, = struct.unpack_from("<I", d, b); assert c == (b - a) // 12
            s.P.append(np.frombuffer(d, "<f4", 3 * c, a).reshape(-1, 3).astype(float)); s.L.append(xu("7i", l))
        s.step, s.k = f32(0x1C8B44 + 4 * city), f32(0x1C8B54 + 4 * city)
    def nearest(s, pos):
        D = [((q - pos) ** 2).sum(1) for q in s.P]; i = int(np.argmin([v.min() for v in D])); j = int(D[i].argmin())
        return float(np.sqrt(D[i][j])), i, j
    def distance(s, A, B):
        d1, i, a = s.nearest(A); d2, j, b = s.nearest(B); base = d1 + d2; S = s.step
        if i == j: return abs(a - b) * S + base
        n1, n2, l1, l2 = len(s.P[i]), len(s.P[j]), s.L[i], s.L[j]; head, tail = j in l1[1:4], j in l1[4:7]
        if head or tail:
            t = (n1 - a - 1) if head and (not tail or a >= (n1 - 1) // 2) else a
            for k in range(3):
                if l2[1 + k] == i: return base + (t + n2 - b - 1) * S
                if l2[4 + k] == i: return base + (t + b) * S
            return base + t * S
        dist = lambda p, q: float(np.linalg.norm(np.asarray(p) - q))
        if s.city == 0:                          # WC: 14 zones on a ring (0x1C6FB0 zone, 0x1C70A4 length, 0x1C70E0 gates)
            r1, r2 = u32(0x1C6FB0 + 4 * i), u32(0x1C6FB0 + 4 * j)
            if abs(r1 - r2) % 13 > 1:
                fw = bw = 0; p = (r1 + 1) % 14
                while p != r2: fw += u32(0x1C70A4 + 4 * p); p = (p + 1) % 14
                p = (r1 - 1) % 14
                while p != r2: bw += u32(0x1C70A4 + 4 * p); p = (p - 1) % 14
                g1, g2 = (0x1C70EC, 0x1C70E0) if fw < bw else (0x1C70E0, 0x1C70EC)
                tot = base + min(fw, bw) * S
                for q, n, c, g in ((s.P[i], n1, a, f32(g1 + 24 * r1, 3)), (s.P[j], n2, b, f32(g2 + 24 * r2, 3))):
                    e0, e1 = dist(q[0], g), dist(q[-1], g); tot += e0 + c * S if e0 < e1 else e1 + (n - c - 1) * S
                return tot
        best = (1e38, 0)
        for side in (0, 1):                      # two hops: neighbour of the start spline -> gap to the target spline
            for nb in l1[1 + 3 * side:4 + 3 * side]:
                if nb == -1: continue
                m = len(s.P[nb]); A0 = a if side else n1 - a - (0 if side else 1)
                for e in (s.P[nb][0], s.P[nb][-1]):
                    for q, st in ((s.P[j][0], m + A0 + b), (s.P[j][-1], m + A0 + n2 - b - 1)):
                        t = dist(e, q)
                        if t < best[0]: best = (t, st)
        return base + best[0] * s.k + best[1] * S

# ---------- regions (visibility / spawn blocks) ----------
REG = ((0x17DDC8, 285, 0x1C2AD0), (0x181BD8, 365, 0x1C3108), (0x1860C8, 218, 0x1C3850))
def regions(city):
    p, n, _ = REG[city]; return np.array(f32(p, 8 * n)).reshape(n, 4, 2)
def region_of(R, p):
    a = R; b = np.roll(R, 1, 1); e = a - b; r = p[[0, 2]] - b
    c = e[..., 0] * r[..., 1] - e[..., 1] * r[..., 0]; h = np.nonzero((c >= 0).all(1) | (c <= 0).all(1))[0]
    return int(h[0]) if len(h) else -1

# ---------- lists ----------
def people(city):
    """PPL: 384 list heads (index = region) -> 24B {pos, spread f32, u8 density, u8 kind, u16 seed, u32 next}"""
    d = load("People", f"PPL_C{city+1}.bin"); out = []
    for reg, o in enumerate(struct.unpack_from("<384I", d)):
        while o: *r, o2 = struct.unpack_from("<4f2BHI", d, o); out.append((reg, r)); o = o2
    return out
def setobj(name):
    """SObj: 256 groups 32B {centre, 0, s16 count, u16, u32 first, runtime} -> 32B {pos, angle, s16 type, s16 variant, u32 next}"""
    d = load("SetObj", f"SObj_{name}.bin"); out = []
    for g in range(256):
        x, y, z, _, n, _, o = struct.unpack_from("<3fIhHI", d, 32 * g); m = []
        while o: *r, o2 = struct.unpack_from("<3fihhI", d, o); m.append(r); o = o2
        if m: out.append((g, (x, y, z), n, m))
    return out
def ped_events(city):
    """PEV: 576 x 16B {pos, u16 angle, u16 next (0=none, 0xFFFF=stop)}; start triggers are in the exe (0x1F6DAC)"""
    d = load("SetObj", f"PEV_{CITY[city]}.bin"); ev = [struct.unpack_from("<3f2H", d, o) for o in range(0, len(d), 16)]
    p, a, b = u32(u32(0x1F6DAC + 4 * city), 3); return [(xu("2I5f", p + 28 * k), ev[k]) for k in range(a, b)], ev

# ---------- collision ----------
GRID = (0x133538, 0x133870, 0x133BA8)
class Ground:
    """COL_*.bin: cell = (floor(z/size)-minz)*nx + floor(x/size)-minx (0x2A2D0)"""
    def __init__(s, city):
        s.d = d = load("Collision", f"COL_{CITY[city]}.bin"); s.tab, s.nx, s.nz, _ = struct.unpack_from("<4I", d)
        s.minx, s.minz, _, _, nx, nz, _, s.size = xu("7if", GRID[city]); assert (nx, nz) == (s.nx, s.nz)
    def cell(s, x, z):
        cx, cz = int(np.floor(x / s.size)) - s.minx, int(np.floor(z / s.size)) - s.minz
        if not (0 <= cx < s.nx and 0 <= cz < s.nz): return ()
        p, = struct.unpack_from("<I", s.d, s.tab + 4 * (cz * s.nx + cx))
        if p == 0xFFFFFFFF: return ()
        c, = struct.unpack_from("<H", s.d, p + 10); return struct.unpack_from(f"<{c}I", s.d, p + 12)
    def heights(s, x, z, eps=1.0):
        """[(height, attribute)] of near-horizontal quads that contain (x,z)"""
        out = []
        for q in s.cell(x, z):
            v = struct.unpack_from("<17f2I", s.d, q); nx, ny, nz = v[:3]
            if abs(ny) < 0.2 or v[17] == 13: continue          # attribute 13 is skipped by the game (0x2A36F)
            P = np.array(v[5:17]).reshape(4, 3)
            if v[18] == 3: P = P[1:]                            # triangle: v0 is only the bounding-circle centre (0x29835)
            e = np.roll(P, -1, 0) - P; ok = [0, 0]
            for a, b in zip(P, e):
                L = np.hypot(b[0], b[2])
                if L < 1e-3: continue
                c = (b[0] * (z - a[2]) - b[2] * (x - a[0])) / L; ok[0] |= c < -eps; ok[1] |= c > eps
            if ok[0] and ok[1]: continue
            out.append((P[0][1] - (nx * (x - P[0][0]) + nz * (z - P[0][2])) / ny, v[17]))
        return out
    def quads(s):
        seen = set()
        for i in range(s.nx * s.nz):
            p, = struct.unpack_from("<I", s.d, s.tab + 4 * i)
            if p != 0xFFFFFFFF: c, = struct.unpack_from("<H", s.d, p + 10); seen.update(struct.unpack_from(f"<{c}I", s.d, p + 12))
        return sorted(seen)
def walls(city):
    """IKENAI_SP: cell -> u16 nwall, u16 npost, offsets. wall {nx,nz,x,z,d,top,bottom,len}, post {0,0,x,z,r,top,bottom,0}"""
    d = load("Collision", f"IKENAI_SP_{CITY[city]}.bin"); t, nx, nz, _ = struct.unpack_from("<4I", d); W, Q = set(), set()
    for i in range(nx * nz):
        p, = struct.unpack_from("<I", d, t + 4 * i)
        if p == 0xFFFFFFFF: continue
        a, b = struct.unpack_from("<2H", d, p); L = struct.unpack_from(f"<{a+b}I", d, p + 4); W.update(L[:a]); Q.update(L[a:])
    g = lambda S: np.array([struct.unpack_from("<8f", d, o) for o in sorted(S)])
    return g(W), g(Q)
def replay_input(name):
    """RPY_DATA_*: 80B header, then one u32 per 1/60s frame {steer (0x80=centre), byte1, byte2, flags}"""
    return np.frombuffer(load("Replay", f"RPY_DATA_{name}.bin"), np.uint8, offset=80).reshape(-1, 4)

# ---------- rules ----------
CAP, SLOW, FAST = xu("12i", 0x1953E4)[:10], xu("12i", 0x195414)[:10], xu("12i", 0x195444)[:10]
def fare_time(D, difficulty=3, minutes=0):
    """frames granted for route distance D (0x57900)"""
    f = f32(0x195474 + 4 * minutes) if minutes < 10 else .86 if minutes < 20 else .84 if minutes < 30 else .82 if minutes < 60 else .8
    return max(300.0, (D * 0.11 + xu("i", 0x1954AC + 4 * difficulty)[0] + 240) * f)
def fare_money(D): return int(D * 2.5)            # cents, truncated by _ftol2 (0x57A7D, 0xE5844)
def fare_rating(left, level=0):                   # 0x57AC0 -> 0 slow, 1 normal (+120 frames), 2 speedy (+300 frames)
    lv = level if level < 10 else None; lo, hi = (SLOW[lv], FAST[lv]) if lv is not None else (300, 540)
    return 0 if left <= lo else 1 if left < hi else 2
def tip(combo, level, aboard): return combo * min(level, 4) * 25 * aboard      # cents (0x553C0)

def ground_test(g, pts, tol=30):
    r = []
    for p in pts:
        h = g.heights(p[0], p[2]); r.append(min((abs(v - p[1]) for v, _ in h), default=1e9))
    r = np.array(r); return dict(n=len(r), any=100 * np.mean(r < 1e8), near=100 * np.mean(r <= tol))
def validate():
    print("city mapping: % of passengers within 30 units of ground, rows = PasDat C1..C3, columns = COL", *CITY)
    for c in range(3): P = [r["pos"].astype(float) for v in (0, 1) for _, r in passengers(c, v)]; print(f"  C{c+1}", *("%6.1f" % ground_test(Ground(k), P)["near"] for k in range(3)))
    for c, n in enumerate(CITY):
        g, R, D, N = Ground(c), regions(c), destinations(c), Nav(c); print(f"== {n} (C{c+1})  destinations {len(D)}  nav splines {len(N.P)}")
        show = lambda t, P: print("  %-26s n=%5d  over any ground %5.1f%%  within 30 units of it %5.1f%%" % ((t,) + tuple(ground_test(g, P).values())))
        rng = np.random.default_rng(1); B = np.array([p for d in D for p in d[2]])
        for v in (0, 1):
            pas = passengers(c, v); P = [r["pos"].astype(float) for _, r in pas]; show(f"passengers _{v}", P)
            bad = [i for i, r in pas for s in range(3) for d in fare_dests(r, s) if not 0 <= d < len(D)]
            size = np.bincount([len(fare_dests(r, s)) for _, r in pas for s in range(3)], minlength=5)
            print(f"      bad destination ids {len(bad)}  in a region {np.mean([region_of(R, p) >= 0 for p in P])*100:.1f}%  party size histogram {size.tolist()}")
        lo, hi = B.min(0), B.max(0); show("random points (control)", rng.uniform(lo, hi, (400, 3)))
        show("destination centres", [d[0] for d in D]); show("destination vertices", B)
        S = splines(c); own = [s for s in S if s[1]]; Q = np.concatenate([s[0][::5] for s in own]); show(f"traffic points ({len(own)}/{len(S)})", Q[::max(1, len(Q) // 1500)])
        show("nav points", np.concatenate(N.P))
        gap = [np.linalg.norm(s[0][-1] - S[s[2]][0][0]) for s in own]; print(f"      end -> next[0] start gap: median {np.median(gap):.0f}, 90% {np.percentile(gap, 90):.0f}")
        pp = people(c); show("pedestrian spots", [r[:3] for _, r in pp]); print(f"      stored in their own region {np.mean([region_of(R, np.array(r[:3])) == k for k, r in pp])*100:.1f}%")
        o = setobj(f"C{c+1}"); show("set objects", [m[:3] for q in o for m in q[3]]); print(f"      groups {len(o)}  count field matches list {sum(q[2] == len(q[3]) for q in o)}")
        a, ev = ped_events(c); show("event points", [e[:3] for e in ev if e[4]]); W, Q = walls(c); print(f"  walls {len(W)} posts {len(Q)}  unit normals {np.mean(abs(np.hypot(W[:,0], W[:,1]) - 1) < 1e-3)*100:.1f}%  plane d=-n.p {np.mean(abs((W[:,0]*W[:,2] + W[:,1]*W[:,3]) + W[:,4]) < 2)*100:.1f}%")
    for t in ("ADV_AC", "END_AC_0"): r = replay_input(t); print(t, "frames", len(r), "steer", r[:, 0].min(), r[:, 0].max(), "flags", np.unique(r[:, 3]).tolist())
def fares():
    for c, n in enumerate(CITY):
        N, D = Nav(c), destinations(c)
        for v in (0, 1):
            solo, grp = [], []
            for _, r in passengers(c, v):
                for s in range(3):
                    ds = fare_dests(r, s)
                    if not ds or -1 in ds: continue
                    q = [r["pos"].astype(float)] + [D[k][0] for k in ds]; L = sum(N.distance(a, b) for a, b in zip(q, q[1:])); (solo if len(ds) == 1 else grp).append(L)
            for t, L in (("solo", solo), ("group", grp)):
                q = np.percentile(L, [0, 50, 100]); print(f"{n}_{v} {t:5} n={len(L):4} distance min/med/max {q.round(0)}  $ {[fare_money(z)/100 for z in q]}  sec {[round(float(fare_time(z)) / 60, 1) for z in q]}")
def make_map(c, size=1800):
    from PIL import Image, ImageDraw
    g = Ground(c); D = destinations(c); S = [s for s in splines(c) if s[1]]; N = Nav(c); pas = [passengers(c, v) for v in (0, 1)]
    A = np.concatenate([s[0] for s in S] + [d[2] for d in D] + [np.array([r["pos"] for _, r in p]) for p in pas])
    lo, hi = A.min(0)[[0, 2]] - 700, A.max(0)[[0, 2]] + 700; k = size / max(hi - lo); wh = tuple(int(v) for v in (hi - lo) * k)
    im = Image.new("RGB", (wh[0], wh[1] + 34), (18, 20, 26)); dr = ImageDraw.Draw(im); T = lambda p: (float((p[0] - lo[0]) * k), float((p[-1] - lo[1]) * k))
    Q = []
    for o in g.quads():
        v = struct.unpack_from("<17f2I", g.d, o); f = 5 if v[18] == 4 else 8
        if abs(v[1]) >= 0.5: Q.append((max(v[f + 1:17:3]), v[f:17]))
    Q.sort(key=lambda q: q[0]); ys = np.percentile([q[0] for q in Q], [2, 98])
    for y, v in Q: t = float(np.clip((y - ys[0]) / max(1, ys[1] - ys[0]), 0, 1)); dr.polygon([T((v[i], v[i + 2])) for i in range(0, len(v), 3)], fill=(int(58 + 62 * t), int(64 + 60 * t), int(78 + 52 * t)))
    for s in S: dr.line([T(p) for p in s[0]], fill=(70, 160, 220))
    for i, d in enumerate(D):
        q = [T(p) for p in d[2]]                 # stored in loop order
        dr.line(q + q[:1], fill=(255, 90, 90), width=3); dr.text(T(d[0]), str(i), fill=(255, 255, 255), anchor="mm", stroke_width=2, stroke_fill=(120, 0, 0))
    for p, col in zip(pas, ((255, 210, 60), (110, 230, 120))):
        for _, r in p: a, b = T(r["pos"]); dr.ellipse((a - 2.5, b - 2.5, a + 2.5, b + 2.5), fill=col)
    dr.text((10, wh[1] + 10), f"{CITY[c]} / C{c+1}   X right, Z down   blue: traffic splines   red + number: destinations   yellow: passengers _0   green: passengers _1   scale bar 5000 units", fill=(230, 230, 230))
    dr.line((wh[0] - 20 - 5000 * k, wh[1] + 18, wh[0] - 20, wh[1] + 18), fill=(255, 255, 255), width=3)
    im.save(os.path.join(ROOT, "analysis", "preview", f"map_{CITY[c].lower()}.png")); print(CITY[c], im.size)
if __name__ == "__main__":
    a = sys.argv[1:] or ["validate"]
    if a[0] == "map":
        for c, n in enumerate(CITY):
            if len(a) < 2 or a[1].lower() == n.lower(): make_map(c)
    else: {"validate": validate, "fares": fares}[a[0]]()
