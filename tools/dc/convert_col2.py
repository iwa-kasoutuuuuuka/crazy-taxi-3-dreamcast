"""build/data/{c}.col -> build/data/{c}.cl2 (compact collision, read by src/dc/col2.c; format: docs/COL2.md).
usage: convert_col2.py [ac lv sa]      Face numbers and the order inside every cell are those of the .col file."""
import os, struct, sys
import numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
Q = 64            # vertex grid: 1/64 unit
BLK = 16          # vertices per block
MAXERR, MAXANG = 0.02, 0.1   # a face whose rebuilt plane is off by more (units at its corners / degrees) keeps the original plane
TRIPLE = ((0, 1, 2), (0, 1, 3), (0, 2, 3), (1, 2, 3))

def load(path):
    b = open(path, "rb").read(); m, x0, z0, nx, nc, nf, ni, size = struct.unpack_from("<4s6if", b); assert m == b"CTCL"
    o = 160; cells = np.frombuffer(b, "<i4", nc * 3, o).reshape(-1, 3); o += nc * 12
    idx = np.frombuffer(b, "<i4", ni, o); o += ni * 4
    F = np.frombuffer(b, "<f4", nf * 19, o).reshape(-1, 19); I = np.frombuffer(b, "<i4", nf * 19, o).reshape(-1, 19)
    return dict(x0=x0, z0=z0, nx=nx, size=size, bounce=struct.unpack_from("<27f", b, 32), cells=cells, idx=idx, F=F, attr=I[:, 17], nv=I[:, 18])

def plane(W, t):   # same arithmetic width and order as col2.c
    W = W.astype(np.float32); a = W[:, t[0]]; u = W[:, t[1]] - a; v = W[:, t[2]] - a
    n = np.stack([v[:, 1] * u[:, 2] - v[:, 2] * u[:, 1], v[:, 2] * u[:, 0] - v[:, 0] * u[:, 2], v[:, 0] * u[:, 1] - v[:, 1] * u[:, 0]], 1)
    l = np.sqrt((n * n).sum(1)); n = n / np.where(l == 0, 1, l)[:, None]
    return n.astype(np.float64), -(n * a).sum(1).astype(np.float64)

def convert(c):
    S = load(os.path.join(R, "build", "data", c + ".col")); F = S["F"].astype(np.float64); nf = len(F); tri = S["nv"] == 3
    assert set(np.unique(S["nv"])) <= {3, 4} and S["attr"].min() >= 0 and S["attr"].max() < 32 and nf < 65536
    n0, d0, V = F[:, :3], F[:, 3], F[:, 5:17].reshape(-1, 4, 3)
    q = np.round(V * Q).astype(np.int64); W = q / Q
    # plane: which corner triple gives the stored plane best
    use = np.ones((nf, 4), bool); use[tri, 0] = False
    E, A = [], []
    for t in TRIPLE:
        n, d = plane(W, t); e = np.abs((V * (n - n0)[:, None]).sum(2) + (d - d0)[:, None]); E.append(np.where(use, e, 0).max(1))
        A.append(np.degrees(2 * np.arcsin(np.clip(np.linalg.norm(n - n0, axis=1) / 2, 0, 1))))
    E, A = np.array(E), np.array(A); E[:3, tri] = 1e9
    score = E / MAXERR + A / MAXANG; best = score.argmin(0); k = np.arange(nf); expl = (E[best, k] > MAXERR) | (A[best, k] > MAXANG)
    # triangle: where v0 (centre of the bounding circle) is
    T = W; cen = np.stack([(T[:, 1] + T[:, 2] + T[:, 3]) / 3, (T[:, 1] + T[:, 2]) / 2, (T[:, 2] + T[:, 3]) / 2, (T[:, 3] + T[:, 1]) / 2], 0)
    ce = np.linalg.norm(cen - V[:, 0], axis=2); cm = ce.argmin(0); print(c, "triangle centre error max %.4f" % ce.min(0)[tri].max())
    assert ce.min(0)[tri].max() < 0.05
    mode = np.where(tri, cm, best)
    # vertices: unique on the grid, Morton order, blocks of BLK with a 32-bit base and 16-bit offsets
    u, inv = np.unique(q[use], axis=0, return_inverse=True); inv = inv.reshape(-1)
    s = (u - u.min(0)) >> 10; key = np.zeros(len(u), np.int64)
    for b in range(14):
        for a, ax in enumerate((0, 2, 1)): key |= ((s[:, ax] >> b) & 1) << (3 * b + a)
    order = np.lexsort((u[:, 1], u[:, 2], u[:, 0], key)); base, off, slot, i = [], [], np.zeros(len(u), np.int64), 0
    while i < len(order):
        p = u[order[i:i + BLK]]; lo, hi = np.minimum.accumulate(p), np.maximum.accumulate(p); m = int(((hi - lo).max(1) <= 65535).sum())
        lo = p[:m].min(0); g = np.zeros((BLK, 3), np.uint16); g[:m] = p[:m] - lo; slot[order[i:i + m]] = len(base) * BLK + np.arange(m); base.append(lo); off.append(g); i += m
    nblk = len(base); ref = np.zeros((nf, 4), np.int64); ref[use] = slot[inv]; assert ref.max() < 1 << 17
    # face: 4 x u16 vertex low bits, u16 = attr | tri<<5 | mode<<6 | explicit<<8 | vertex bit 16 << 9..12
    fa = np.zeros((nf, 5), "<u2"); fa[:, :4] = ref & 0xffff
    fa[:, 4] = S["attr"] | tri << 5 | mode << 6 | expl << 8 | ((ref >> 16) << np.arange(9, 13)).sum(1)
    ex = np.nonzero(expl)[0]; pl = b"".join(struct.pack("<I4f", int(f), *S["F"][f, :4]) for f in ex)
    # cell lists: nGround, nAll, then each class as u16 first id + increasing deltas (1, 2 or 3 bytes)
    def seq(l):
        if not len(l): return b""
        o = bytearray(struct.pack("<H", l[0]))
        for d in np.diff(l).tolist():
            assert 0 < d < 65536
            o += bytes([d]) if d < 128 else bytes([128 | d >> 8, d & 255]) if d < 16384 else bytes([192, d >> 8, d & 255])
        return bytes(o)
    lists, where = {}, []
    for g, a, f in S["cells"].tolist():
        if f < 0: continue
        l = S["idx"][f:f + a]; assert a < 256; b = bytes([g, a]) + seq(l[:g]) + seq(l[g:]); where.append(lists.setdefault(b, len(lists)))
    for sh in range(8):
        data, pos = bytearray(), []
        for b in lists:
            data += bytes(-len(data) % (1 << sh)); pos.append(len(data) >> sh); data += b
        if pos[-1] < 65536: break
    nc = len(S["cells"]); full = S["cells"][:, 2] >= 0; words = (nc + 31) // 32
    bits = np.packbits(np.r_[full, np.zeros(words * 32 - nc, bool)], bitorder="little"); rank = np.r_[0, np.cumsum(full)][np.arange(words) * 32]
    assert rank.max() < 65536
    sec = [bits.tobytes(), rank.astype("<u2").tobytes(), np.array([pos[w] for w in where], "<u2").tobytes(), bytes(data), np.array(base, "<i4").tobytes(), np.concatenate(off).astype("<u2").tobytes(), fa.tobytes(), pl]
    body, at = b"", []
    for x in sec: at.append(192 + len(body)); body += x + bytes(-len(x) % 4)
    mx = int(S["cells"][full, 1].max()); size = 192 + len(body)
    h = struct.pack("<4s6if4i", b"CTC2", size, S["x0"], S["z0"], S["nx"], nc, nf, S["size"], mx, sh, len(ex), Q | BLK << 16) + struct.pack("<8I", *at) + struct.pack("<27f", *S["bounce"])
    assert len(h) <= 192
    open(os.path.join(R, "build", "data", c + ".cl2"), "wb").write(h.ljust(192, b"\0") + body)
    print(c, "bytes", size, "was", os.path.getsize(os.path.join(R, "build", "data", c + ".col")), "faces", nf, "vertices", len(u), "slots", nblk * BLK, "lists", len(lists), "of", len(where), "shift", sh, "explicit planes", len(ex), "max faces/cell", mx)
    print("   ", dict(zip("bits rank cell lists bases verts faces planes".split(), map(len, sec))))

if __name__ == "__main__":
    for c in sys.argv[1:] or ("ac", "lv", "sa"): convert(c)
