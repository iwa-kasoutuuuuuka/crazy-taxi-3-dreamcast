"""City pack version 1 -> version 2 (cluster culling, strip-order vertices, ready PVR2 state).  Format: docs/RENDER.md, C view: src/dc/render_opt/ctpack2.h
Textures and geometry are copied unchanged; only the order of strips inside a mesh changes.
usage: convert_city2.py [ac lv sa car | FILE.pak ...] [--in DIR] [--out DIR] [--jobs N]   (default: build/data -> build/work_render)"""
import os
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1"); os.environ.setdefault("OMP_NUM_THREADS", "1")
import sys, struct, argparse, time
from multiprocessing import Pool
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SECTOR = 2048
MESH1 = np.dtype([("c", "<i2", 3), ("r", "<u2"), ("us", "<f4"), ("vs", "<f4"), ("fv", "<u4"), ("fi", "<u4"), ("nv", "<u2"), ("ni", "<u2"), ("tex", "<u2"), ("list", "u1"), ("src", "u1"), ("dst", "u1"),
                  ("env", "u1"), ("uvm", "u1"), ("zb", "u1"), ("ns", "<u2"), ("nt", "<u2"), ("fl", "<u4"), ("res", "<u4")])
VTX1 = np.dtype([("p", "<i2", 3), ("rgb", "<u2"), ("uv", "<i2", 2), ("a", "u1"), ("n", "i1", 3)])
VTX2 = np.dtype([("p", "<i2", 3), ("cmd", "<u2"), ("uv", "<i2", 2), ("argb", "<u4")])
DIR = struct.Struct("<8f3I2H4I"); TEX = struct.Struct("<4I4H2BHI")
CHUNK2 = struct.Struct("<4s4H5I"); MESH2 = struct.Struct("<3hH4I4H"); CLUSTER2 = struct.Struct("<3hH3bB2H")
assert MESH1.itemsize == 48 and VTX1.itemsize == VTX2.itemsize == 16 and CHUNK2.size == 32 and MESH2.size == 32 and CLUSTER2.size == 16
TEST, VERT, SIDE, DIST = 40.0, 40.0, 400.0, 1200.0       # cost model: cycles per cluster test / vertex; typical view width and distance (units)

def exponent(f):
    m, e = np.frexp(float(f)); assert m == .5, "uv scale is not a power of two"; return int(e) - 1

def bounds(P):
    mid = np.round((P.min(0) + P.max(0)) / 2); return mid.astype(int), int(np.ceil(np.linalg.norm(P - mid, axis=1).max()))

def group(lo, hi, N, D, n, scale, two):
    """assign strips to clusters. lo, hi: boxes; N: mean normal; D: chord to the farthest triangle normal; n: vertices"""
    R = np.linalg.norm(hi.max(0) - lo.min(0)) / 2 * scale; order = np.lexsort((*(np.round(N * 8).T), np.round(D * 4))) if not two else np.arange(len(n)); lab = np.zeros(len(n), int); K = 0
    cl, ch, cn, cs, cw, cc = np.zeros((len(n), 3)), np.zeros((len(n), 3)), np.zeros((len(n), 3)), np.zeros(len(n)), np.zeros(len(n)), np.zeros(len(n))     # box, normal, spread, vertices, cost
    def cost(l, h, sp, w):
        r = np.linalg.norm(h - l, axis=-1) / 2 * scale; front = 1.0 if two else np.minimum(1, .5 + sp / 2 + (sp > .02) * r / DIST)
        return TEST + VERT * w * front * np.minimum(1, (SIDE + r) / (SIDE + R))
    for i in order:
        own = cost(lo[i], hi[i], D[i], n[i]); best = -1
        if K:
            l, h = np.minimum(cl[:K], lo[i]), np.maximum(ch[:K], hi[i]); sp = np.minimum(1, np.maximum(cs[:K], np.linalg.norm(cn[:K] - N[i], axis=1) + D[i])); c = cost(l, h, sp, cw[:K] + n[i]); d = c - cc[:K]; j = int(d.argmin())
            if d[j] < own and cw[j] + n[i] < 60000: best = j; cl[j], ch[j], cs[j], cw[j], cc[j] = l[j], h[j], sp[j], cw[j] + n[i], c[j]
        if best < 0: best = K; cl[K], ch[K], cn[K], cs[K], cw[K], cc[K] = lo[i], hi[i], N[i], D[i], n[i], own; K += 1
        lab[i] = best
    return lab, K

def chunk(job):
    b, scale, tex = job; nm, no, np_, nt_ = struct.unpack_from("<4H", b, 4); vo, io, nv, ni, _ = struct.unpack_from("<5I", b, 12); M = np.frombuffer(b, MESH1, nm, 32); V = np.frombuffer(b, VTX1, nv, vo); I = np.frombuffer(b, "<u2", ni, io)
    mo, co, vv = [], [], []; fv = fc = 0; stat = np.zeros(4, int)
    for m in M:
        ix = I[m["fi"]:m["fi"] + m["ni"]]; v = V[m["fv"] + (ix & 0x7FFF).astype(int)]; P = v["p"].astype(np.int64); e = np.nonzero(ix >> 15)[0]; a = np.r_[0, e[:-1] + 1]; n = e - a + 1; k = np.arange(len(ix)); T = k[k - np.repeat(a, n) >= 2]
        odd = (T - np.repeat(a, n)[T]) & 1; A = P[np.where(odd, T - 1, T - 2)]; N = np.cross(P[np.where(odd, T - 2, T - 1)] - A, P[T] - A).astype(float); N /= np.linalg.norm(N, axis=1)[:, None]        # v1 packs hold no degenerate triangles
        two = bool(m["fl"] & 1); f = np.r_[0, np.cumsum(n - 2)[:-1]]; s = np.repeat(np.arange(len(n)), n - 2); mean = np.add.reduceat(N, f); L = np.linalg.norm(mean, axis=1)[:, None]; mean = np.where(L > 1e-3, mean / np.maximum(L, 1e-3), 0)
        spread = np.maximum.reduceat(np.linalg.norm(N - mean[s], axis=1), f); lab, K = group(np.minimum.reduceat(P, a), np.maximum.reduceat(P, a), mean, spread, n, scale, two); fc0, fv0 = fc, fv
        for c in range(K):
            S = np.nonzero(lab == c)[0]; sel = np.concatenate([k[a[i]:e[i] + 1] for i in S]); q = v[sel]; mid, rad = bounds(q["p"].astype(float)); ts = np.isin(s, S); Nt = N[ts]; w = Nt.mean(0); w /= max(np.linalg.norm(w), 1e-3); nq = np.round(w * 127); d = 0
            if two: nq, d = np.zeros(3), 255
            else:
                d = int(np.ceil(np.linalg.norm(Nt - nq / 127, axis=1).max() * 255 + .5))
                if d >= 250: nq, d = np.zeros(3), 255
            off = 0 if d == 255 else max(0, int(np.ceil((Nt * (mid - A[ts])).sum(1).max() + .01))); assert off < 65536 and rad < 65536
            co.append(CLUSTER2.pack(*map(int, mid), rad, *map(int, nq), d, off, len(sel))); fc += 1; fv += len(sel); stat[3] += len(sel) if d == 255 else 0
            o = np.zeros(len(sel), VTX2); o["p"], o["uv"] = q["p"], q["uv"]; r = q["rgb"].astype(np.uint32); o["cmd"] = np.where(ix[sel] >> 15, 0xF000, 0xE000)
            o["argb"] = q["a"].astype(np.uint32) << 24 | (r & 0xF800) << 8 | (r & 0xE000) << 3 | (r & 0x7E0) << 5 | (r & 0x600) >> 1 | (r & 0x1F) << 3 | (r & 0x1C) >> 2; vv.append(o.tobytes())
        t = m["tex"] != 0xFFFF; tsp = int(m["src"]) << 29 | int(m["dst"]) << 26 | 2 << 22 | (int(m["uvm"]) & 15) << 15 | int(m["env"]) << 6 | int(m["list"] != 0) << 20
        if t: x = tex[m["tex"]]; tsp |= 1 << 13 | (x[10] & 15) << 8 | (x[4].bit_length() - 4) << 3 | (x[5].bit_length() - 4)
        fl = int(two) | int(t) << 1 | (int(m['fl']) & 2) << 3 | int(m["zb"]) << 8; assert fc - fc0 < 65536 and fc0 < 65536
        mo.append(MESH2.pack(*map(int, m["c"]), int(m["r"]), tsp, int(m["tex"]), fv0, (exponent(m["us"]) & 255) | (exponent(m["vs"]) & 255) << 8 | fl << 16, fc0, fc - fc0, min(65535, int(m["nt"]) * 65536 // (fv - fv0)), 0)); stat += [0, fc - fc0, fv - fv0, 0]
    stat[0] = nm; co_ = 32 + 32 * nm; vo2 = (co_ + 16 * fc + 31) // 32 * 32; sz = (vo2 + 16 * fv + 31) // 32 * 32; out = CHUNK2.pack(b"CHN2", nm, no, np_, nt_, co_, vo2, fc, fv, sz) + b"".join(mo) + b"".join(co)
    return (out.ljust(vo2, b"\0") + b"".join(vv)).ljust(sz, b"\0"), fc, fv, stat

def convert(src, dst, jobs):
    t0 = time.time(); b = open(src, "rb").read(); h = struct.unpack_from("<4s2H4s13I", b); assert h[0] == b"CTPK" and h[1] == 1, "not a version 1 pack"
    nc, co, ntx, to, cho = h[5], h[6], h[7], h[8], h[11]; D = [list(DIR.unpack_from(b, co + 64 * i)) for i in range(nc)]; tex = [TEX.unpack_from(b, to + 32 * i) for i in range(ntx)]
    J = [(b[d[8]:d[8] + d[9]], d[3], tex) for d in D]
    with Pool(jobs) as p: R = p.map(chunk, J, 8)
    out = bytearray(b[:cho]); off = cho; st = sum(r[3] for r in R)
    for i, (d, (c, fc, fv, _)) in enumerate(zip(D, R)): d[8], d[9], d[13], d[14] = off, len(c), fv, fc; DIR.pack_into(out, co + 64 * i, *d); off += (len(c) + SECTOR - 1) // SECTOR * SECTOR
    struct.pack_into("<H", out, 4, 2); struct.pack_into("<I", out, 12, off); struct.pack_into("<I", out, 44, max(len(r[0]) for r in R))
    with open(dst + ".tmp", "wb") as f:
        f.write(out)
        for r in R: f.write(r[0].ljust((len(r[0]) + SECTOR - 1) // SECTOR * SECTOR, b"\0"))
        assert f.tell() == off
    os.replace(dst + ".tmp", dst)
    print(f"{os.path.basename(src)}: {len(b)/1e6:.2f} -> {off/1e6:.2f} MB, chunk data {sum(len(j[0]) for j in J)/1e6:.2f} -> {sum(len(r[0]) for r in R)/1e6:.2f} MB, meshes {st[0]}, clusters {st[1]}, vertices {st[2]} ({st[2]/st[1]:.1f}/cluster, {100*st[3]/st[2]:.0f}% never culled as back faces), {time.time()-t0:.0f}s")

if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("packs", nargs="*", default=["ac", "lv", "sa", "car"]); ap.add_argument("--in", dest="src", default=os.path.join(ROOT, "build", "data")); ap.add_argument("--out", default=os.path.join(ROOT, "build", "work_render")); ap.add_argument("--jobs", type=int, default=4); A = ap.parse_args(); os.makedirs(A.out, exist_ok=True)
    for p in A.packs: s = p if p.endswith(".pak") else os.path.join(A.src, p + ".pak"); d = os.path.join(A.out, os.path.basename(s)); assert os.path.abspath(s) != os.path.abspath(d); convert(s, d, A.jobs)
