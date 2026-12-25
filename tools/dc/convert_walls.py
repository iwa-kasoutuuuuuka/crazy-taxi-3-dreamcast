"""IKENAI_SP_xx.bin (invisible walls, poles) + driving-route points (respawn) -> build/data/xx.wal
layout (little endian, 4-byte aligned): "CTWL" minx minz nx count size:f nwall npole nlist npoint | walls 32 B | poles 28 B | points s16 x,y,z |
grid u16 per cell (0xffff = nothing, else half the index into list) | list u16: nwall npole wall-numbers pole-numbers |
[0 to 4 bytes] "PTS2" n1 n2 | points s16 x,y,z: the second set of routes, only for the roadside camera of the replays (0x4F120, sets 0x1C, 0x1D, 0x35 + 0x1E)
usage: convert_walls.py [OUT_DIR]"""
import os, struct, sys
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, os.path.join(R, "tools"))
from xbe import XBE
X = XBE(os.path.join(R, "extracted", "default.xbe")); ex = lambda f, va: struct.unpack_from(f, X.d, X.off(va))
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(R, "build", "data"); MORE = {"ac": (None, 0x1c), "lv": (None, 0x1d), "sa": (0x35, 0x1e)}
GRID = {"ac": 0x1322e8, "lv": 0x132328, "sa": 0x132368}
def convert(i, c):
    d = open(f"{R}/extracted/Media/Collision/IKENAI_SP_{c.upper()}.bin", "rb").read(); g = ex("<7i", GRID[c]); size, = ex("<f", GRID[c] + 28)
    minx, minz, nx, count = g[0], g[1], g[4], g[6]; tab, = struct.unpack_from("<i", d, 0); W, P, L, seen, grid = {}, {}, [], {}, []
    for o in struct.unpack_from(f"<{count}i", d, tab):
        if o == -1: grid.append(0xffff); continue
        nw, np = struct.unpack_from("<2h", d, o); q = struct.unpack_from(f"<{nw+np}i", d, o + 4)
        key = (nw, np, *[W.setdefault(d[a:a+32], len(W)) for a in q[:nw]], *[P.setdefault(d[a:a+28], len(P)) for a in q[nw:]])
        if not nw + np: grid.append(0xffff); continue
        if key not in seen: seen[key] = len(L) // 2; L += key + (0,) * (len(key) & 1)
        grid.append(seen[key])
    s = open(f"{R}/extracted/Media/Spline/SPL_{c.upper()}.bin", "rb").read(); t, n = ex("<2I", 0x19065c + 8*i)
    def points(q):
        r = {}; first, num = ex("<2I", 0x189f3c + 12*q) if q is not None else (0, 0)
        for j in range(first, first + num):
            p, k, _ = ex("<3I", t + 12*j)
            for m in range(struct.unpack_from("<i", s, k)[0]): r.setdefault(tuple(round(v) for v in struct.unpack_from("<3f", s, p + 12*m)))
        return r
    pts, (one, two) = points(i), map(points, MORE[c])
    assert len(L) < 0x1fffe and max(len(W), len(P)) < 0x10000 and all(abs(v) < 32768 for q in (pts, one, two) for p in q for v in p)
    b = struct.pack("<4s4if4i", b"CTWL", minx, minz, nx, count, size, len(W), len(P), len(L), len(pts)) + b"".join(W) + b"".join(P)
    b += b"".join(struct.pack("<3h", *p) for p in pts) + struct.pack(f"<{count}H", *grid) + struct.pack(f"<{len(L)}H", *L)
    b += bytes(-len(b) % 4) + struct.pack("<4s2i", b"PTS2", len(one), len(two)) + b"".join(struct.pack("<3h", *p) for q in (one, two) for p in q)
    open(os.path.join(OUT, c + ".wal"), "wb").write(b); print(c, "original", len(d), "->", len(b), "walls", len(W), "poles", len(P), "list", len(L), "points", len(pts), "second set", len(one), len(two), "cell size", size, "x", minx*size, (minx+nx)*size)
if __name__ == "__main__":
    for i, c in enumerate(("ac", "lv", "sa")): convert(i, c)
