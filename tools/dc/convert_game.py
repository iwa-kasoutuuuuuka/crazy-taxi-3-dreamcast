"""アーケードルール用データ {ac,lv,sa}.gam を作る。説明: docs/GAME.md
usage: convert_game.py [ac lv sa]   -> build/data/*.gam  (リトルエンディアン、構造体は src/reference/game_ref.h と同じ並び)"""
import sys, os, struct, math
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from gamedata import *

class Nav2(Nav):
    """gamedata.Nav の修正版: 2段目の候補は next[k], prev[k] を交互に見る (0x3E9D0)。端の点が重なる同点の結果が変わる"""
    def distance(s, A, B):
        i, a = s.nearest(A)[1:]; j, b = s.nearest(B)[1:]; l1 = s.L[i]
        if i == j or j in l1[1:7]: return super().distance(A, B)
        if s.city == 0 and abs(u32(0x1C6FB0 + 4 * i) - u32(0x1C6FB0 + 4 * j)) % 13 > 1: return super().distance(A, B)
        n1, n2, best = len(s.P[i]), len(s.P[j]), (1e38, 0)
        for k in range(3):
            for side in (0, 1):
                nb = l1[1 + 3 * side + k]
                if nb < 0: continue
                c = len(s.P[nb]) + (a if side else n1 - a - 1)
                for e in (s.P[nb][0], s.P[nb][-1]):
                    for q, x in ((s.P[j][0], b), (s.P[j][-1], n2 - b - 1)):
                        t = float(((e - q) ** 2).sum())
                        if t < best[0]: best = (float(np.float32(t)), c + x)      # 保存は単精度、比較は倍精度 (x87)
        return s.nearest(A)[0] + s.nearest(B)[0] + math.sqrt(best[0]) * s.k + best[1] * s.step
def route(N, pts): return sum(N.distance(a, b) for a, b in zip(pts, pts[1:]))
def build(c):
    N, D = Nav2(c), destinations(c); vert, dest, line, pnt, cust = [], [], [], [], [[], []]
    for i, (_, _, v) in enumerate(D):
        n = len(v); s = np.float32(0)
        ctr = np.array([np.float32(sum(float(q[k]) for q in v) / n) for k in range(3)], np.float32)
        rad = np.float32(1.2 * max(float(np.linalg.norm(q - ctr)) for q in v))
        _, l, k = N.nearest(ctr.astype(float)); D[i] = (ctr.astype(float),)
        dest.append(struct.pack("<4f2hHBB", *ctr, rad, l, k, len(vert), n, i)); vert += [tuple(q) for q in v]
    for i, (p, l) in enumerate(zip(N.P, N.L)):
        zone = u32(0x1C6FB0 + 4 * i) if c == 0 else 0
        line.append(struct.pack("<2H8h", len(pnt), len(p), l[0], *l[1:7], zone)); pnt += [tuple(q) for q in p]
    for v in (0, 1):
        for i, r in passengers(c, v):
            P = r["pos"].astype(float); L, ids, nd = [], [], []
            for s in range(3):
                q = fare_dests(r, s); q = [k for k in q if k >= 0]; assert all(k < len(D) for k in q) and len(q) <= 4
                L.append(route(N, [P] + [D[k][0] for k in q]) if q else 0.0); nd.append(len(q)); ids += q + [-1] * (4 - len(q))
            cust[v].append(struct.pack("<6fH4B12bH", *r["pos"], *L, i, r["type"], *nd, *ids, 0))
    ring = b"".join(xu(f"{n}s", a)[0] for a, n in ((0x1C70A4, 56), (0x1C70E0, 336), (0x1C7230, 336)))   # 区間の長さ、門の座標2組
    way = xu("180s", 0x19076C)[0]                                                                      # 矢印の経由点15個
    parts = [b"".join(dest), struct.pack(f"<{3*len(vert)}f", *np.concatenate(vert)), b"".join(line), struct.pack(f"<{3*len(pnt)}f", *np.concatenate(pnt)), b"".join(cust[0]), b"".join(cust[1]), ring, way]
    off, o = [], 80
    for b in parts: assert o % 4 == 0; off.append(o); o += len(b)
    h = struct.pack("<4s7I3f8I", b"GAM1", c, len(dest), len(vert), len(line), len(pnt), len(cust[0]), len(cust[1]), N.step, N.k, f32(0x1C8B64 + 4 * c), *off) + b"\0" * 4
    assert len(h) == 80
    return h + b"".join(parts), (len(dest), len(vert), len(line), len(pnt), len(cust[0]), len(cust[1]))
if __name__ == "__main__":
    out = os.path.join(ROOT, "build", "data"); os.makedirs(out, exist_ok=True)
    for c, n in enumerate(CITY):
        if len(sys.argv) > 1 and n.lower() not in [a.lower() for a in sys.argv[1:]]: continue
        b, k = build(c); open(os.path.join(out, n.lower() + ".gam"), "wb").write(b)
        print(n, len(b), "bytes  dest/vert/line/point/cust0/cust1", k)
