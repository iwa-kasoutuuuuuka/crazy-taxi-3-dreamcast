"""split_meshes.py IN.pak OUT.pak TABLE [IN.lit OUT.lit [KEEP.npz OUT.npz]] : cuts meshes of a city (version 2 pack) into parts that are seen from different places, docs/GPU.md 12
split_meshes.py make IN.pak TABLE KEEP.npz         : works out TABLE; KEEP = what tools/dc/convert_pvs.py leaves of the slow part (which cluster is seen from which square)
The table of hidden meshes (.pvs) can only leave out whole meshes.  A mesh that goes around a block is seen from every side, but never all of it: as two or three meshes, each with its own bit, the rest is not
sent.  Triangles, colours, the sphere of the mesh (so also the distance up to which it is drawn) and the state of the chip stay; only the order of the clusters in the mesh changes, and with it the numbers
of the vertices in OUT.lit and of the clusters in OUT.npz, from which convert_pvs.py makes the table of the new pack without looking again.  TABLE = for each mesh that is cut: chunk, mesh, clusters (u16 each), CRC of the clusters (u32), part of each cluster (u8)."""
import sys, os, struct, zlib
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ctpk import Pack
from trim_clear import save_order

FAR, SEEN, TEST, DRAW, CLUSTER, VERTEX = 4000., .3, 45., 130., 30., 14.     # share of the squares' directions in which a mesh is on the screen; cycles: for each mesh looked at, each one drawn, each cluster, each vertex (22, but some clusters face away)
def make(src, table, keep):
    p = Pack(src); z = np.load(keep); S = float(z["S"]); cell = z["cell"]; ctr = (cell[:, :2] + .5) * S; bits = np.unpackbits(z["bits"], axis=1, bitorder="little").astype(bool); at = more = meshes = 0; old = new = 0.; out = bytearray()
    w = np.where((np.abs(ctr[:, 0] - 100) < 1000) & (ctr[:, 1] > -4500) & (ctr[:, 1] < 0), 3., 1.)        # the boulevard counts three times
    for c in range(p.nc):
        M, K, V, n = p.chunk(c); B = bits[:, at:at + len(K)]; at += len(K); meshes += len(M); d = p.dir[c]; near = np.hypot(ctr[:, 0] - d[0], ctr[:, 1] - d[2]) - d[7] < FAR; q = np.nonzero(B.any(1) & near)[0]
        if not len(q): continue
        W = w[q] * SEEN; test = TEST * W.sum()
        for i, m in enumerate(M):
            k, e = int(m["fc"]), int(m["fc"] + m["nc"]); X = B[q, k:e].T.astype(np.float32); u = CLUSTER + VERTEX * K["nv"][k:e].astype(float); cost = lambda y, a: test + (y @ W) * (DRAW + a); one = cost(X.max(0), u.sum()); old += one; new += one
            if e - k < 2: continue
            P = [[j] for j in range(e - k)]; Y = X.copy(); U = u.copy(); own = cost(Y, U); live = np.ones(e - k, bool)
            while live.sum() > 1:                                                               # join the two parts that gain most by it
                r = np.nonzero(live)[0]; y = Y[r]; s = y @ W; g = test + (s[:, None] + s - (y * W) @ y.T) * (DRAW + U[r][:, None] + U[r]) - own[r][:, None] - own[r]; np.fill_diagonal(g, np.inf); a, b = np.unravel_index(g.argmin(), g.shape)
                if g[a, b] > 0: break
                a, b = r[a], r[b]; P[a] += P[b]; Y[a] = np.maximum(Y[a], Y[b]); U[a] += U[b]; own[a] = cost(Y[a], U[a]); live[b] = False
            r = np.nonzero(live)[0]
            if len(r) < 2 or own[r].sum() >= one: continue
            new += own[r].sum() - one; more += len(r) - 1; part = np.zeros(e - k, np.uint8); assert len(r) < 256
            for a, j in enumerate(sorted(r, key=lambda j: -float(X[P[j]].max(0) @ W))): part[P[j]] = a      # the part that is seen most comes first
            out += struct.pack("<3HI", c, i, e - k, zlib.crc32(K[k:e].tobytes())) + part.tobytes()
    assert at == bits.shape[1] - (-at % 8), "KEEP belongs to another pack"
    open(table, "wb").write(out); print(f"{meshes} meshes, {more} more; cycles per picture in the squares, estimated {old / w.sum():.0f} -> {new / w.sum():.0f}; table {len(out)} bytes")

def split(src, dst, table, lit=None, keep=None):
    p = Pack(src); t = open(table, "rb").read(); o = 0; T = {}; chunks = []; number = {}; more = at = 0; order = []
    while o < len(t): c, i, n, crc = struct.unpack_from("<3HI", t, o); T[c, i] = crc, np.frombuffer(t, np.uint8, n, o + 10); o += 10 + n
    for c in range(p.nc):
        M, K, V, n = p.chunk(c); n = list(n); nM = []; nK = []; take = []
        for i, m in enumerate(M):
            k, e, v = int(m["fc"]), int(m["fc"] + m["nc"]), int(m["fv"]); start = v + np.r_[0, np.cumsum(K["nv"][k:e].astype(int))]; crc, part = T.pop((c, i), (0, np.zeros(e - k, np.uint8)))
            assert len(part) == e - k and (not crc or crc == zlib.crc32(K[k:e].tobytes())), f"chunk {c}, mesh {i}: the table was made for another pack"
            l = 0 if i < n[0] else 1 if i < n[0] + n[1] else 2; group = [np.nonzero(part == a)[0] for a in range(int(part.max()) + 1)]
            for g in group:
                q = m.copy(); q["fc"] = len(nK); q["nc"] = len(g); q["fv"] = sum(map(len, take)); nK += [K[k + j] for j in g]; order += [at + k + j for j in g]; take += [np.arange(start[j], start[j + 1]) for j in g]; nM.append((l, q))
            more += len(group) - 1
        at += len(K); s = np.concatenate(take) if take else np.zeros(0, int); assert (np.sort(s) == np.arange(len(V))).all(); number[c] = np.argsort(s)
        chunks.append((np.array([q for _, q in nM], M.dtype), np.array(nK, K.dtype), V[s], tuple(sum(l == a for l, _ in nM) for a in range(3))))
    assert not T, "the table was made for another pack"; save_order(p, dst, chunks); print(f"{os.path.basename(src)}: {sum(len(p.chunk(c)[0]) for c in range(p.nc))} meshes, {more} more")
    if lit:                                                     # tools/look/mall_light.py: vertex numbers
        b = bytearray(open(lit[0], "rb").read()); n, = struct.unpack_from("<H", b, 6); o = 8 + 8 * n
        for i in range(n):
            c, nv, e, _ = struct.unpack_from("<4H", b, 8 + 8 * i); assert nv == len(number[c])
            for a in range(o, o + 8 * e, 8): struct.pack_into("<H", b, a, number[c][struct.unpack_from("<H", b, a)[0]])
            o += 8 * e
        assert o == len(b); open(lit[1], "wb").write(b)
    if keep:
        z = dict(np.load(keep[0])); b = np.unpackbits(z["bits"], axis=1, bitorder="little"); assert sorted(order) == list(range(at)) and at == b.shape[1] - (-at % 8)
        z["bits"] = np.packbits(b[:, order], axis=1, bitorder="little"); np.savez(keep[1], **z)
if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] == "make": make(*a[1:4])
    else: split(a[0], a[1], a[2], a[3:5], a[5:7])
