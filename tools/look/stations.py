"""カメラの位置を作る: 車線の上(前向き・後ろ向き)、客、目的地、地面の当たり判定の面から広く拾った点。1局 = 26個の数(look.c の stn_t)
usage: stations.py ac|lv|sa|x1f...|all OUTDIR"""
import os, sys, struct
os.environ.setdefault("OPENBLAS_NUM_THREADS", "2")
import numpy as np
import light
ROOT = light.ROOT
LANE, LANE_BACK, CUST, DEST, GROUND = range(5)
def col(path):
    b = open(path, "rb").read(); m, x0, z0, nx, nc, nf, ni, size = struct.unpack_from("<4s6if", b); assert m == b"CTCL"; o = 160 + nc * 12 + ni * 4
    F = np.frombuffer(b, "<f4", nf * 19, o).reshape(-1, 19).astype(float); nv = np.frombuffer(b, "<i4", nf * 19, o).reshape(-1, 19)[:, 18]; V = F[:, 5:17].reshape(-1, 4, 3).copy(); tri = nv == 3
    T = np.concatenate([V[tri][:, 1:], V[~tri][:, [0, 1, 2]], V[~tri][:, [0, 2, 3]]]); mid = np.where(tri[:, None], V[:, 1:].mean(1), V.mean(1)); return dict(n=F[:, :3], mid=mid, T=T)
def ray(T, a, b):
    """fraction of a->b at which it meets a triangle, 1 = free"""
    lo, hi = np.minimum(a, b) - 1, np.maximum(a, b) + 1; q = T[(T.min(1) <= hi).all(1) & (T.max(1) >= lo).all(1)]
    if not len(q): return 1.
    d = b - a; e1, e2 = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]; h = np.cross(d, e2); det = (e1 * h).sum(1); ok = np.abs(det) > 1e-9; det = np.where(ok, det, 1); s = a - q[:, 0]; u = (s * h).sum(1) / det; g = np.cross(s, e1); v = (g @ d) / det; t = (e2 * g).sum(1) / det
    k = ok & (u >= -1e-4) & (v >= -1e-4) & (u + v <= 1.0001) & (t > 1e-4) & (t < 1); return t[k].min() if k.any() else 1.
def spread(p, n, seed=1):
    """n points far from each other (greedy, on a random subset)"""
    r = np.random.default_rng(seed); p = np.asarray(p); idx = r.permutation(len(p))[:12000]; q = p[idx] * [1, 3, 1]
    if len(q) <= n: return idx
    out = [0]; d = np.linalg.norm(q - q[0], axis=1)
    while len(out) < n: k = int(d.argmax()); out.append(k); d = np.minimum(d, np.linalg.norm(q - q[k], axis=1))
    return idx[out]
def lanes(name):
    b = open(f"{ROOT}/build/data/{name}.trf", "rb").read(); n, npt, lo, po = struct.unpack_from("<4i", b, 12); pt = np.frombuffer(b, "<i2", npt * 3, po).reshape(-1, 3); P, D = [], []
    for i in range(n):
        q = struct.unpack_from("<5f2I6H", b, lo + 40 * i)
        if q[11] < 3: continue
        w = np.array(q[:3]) + pt[q[5]:q[5] + q[11]] * q[3]; P.append(w[:-1]); D.append(np.diff(w, axis=0))
    P, D = np.concatenate(P), np.concatenate(D); l = np.linalg.norm(D, axis=1); k = l > 1e-3; return P[k], D[k] / l[k, None]
def make(name, out):
    city = name in light.CITY; C = col(f"{ROOT}/build/{'data' if city else 'work_cx'}/{name}.col"); T = light.table(name); r = np.random.default_rng(7); S = []
    up = np.nonzero(C["n"][:, 1] > .8)[0] if (C["n"][:, 1] > .8).any() else np.nonzero(C["n"][:, 1] < -.8)[0]; G = C["mid"][up]
    def add(p, d, kind):
        d = np.array(d, float); d /= max(1e-9, np.linalg.norm(d)); h = d * [1, 0, 1]; h /= max(1e-6, np.linalg.norm(h)); a = p + [0, 8, 0]; e = p - d * 60 + [0, 15, 0]; t = ray(C["T"], a, e)
        if t < 1: e = a + (e - a) * max(.12, t - .06)
        tg = p + d * 17 + [0, 5, 0]; f = tg - e; f /= np.linalg.norm(f); amb, dif, dr, fc, fd = light.at(T, e); far = {"ac": 5000., "sa": 4500.}.get(name, 1e6)
        if name == "lv": q = np.hypot(e[0] + 165, e[2] + 3015); far = np.interp(q, [5000, 9000, 13000], [4000, 8000, 14000])          # 0x2C1BE, 0x2E173
        S.append(struct.pack("<23fi", *e, *f, 0, 1, 0, *amb, *dif, *dr, *fc, fd, far, kind))
    turn = lambda a: np.array([np.sin(a), 0, np.cos(a)])
    if city:
        P, D = lanes(name); i = spread(P, 170)
        for k in i: add(P[k], D[k], LANE)
        for k in i[::2]: add(P[k], -D[k], LANE_BACK)
        b = open(f"{ROOT}/build/data/{name}.gam", "rb").read(); h = struct.unpack_from("<4s7i3f8I", b); nd, n1, n2, od, c1, c2 = h[2], h[6], h[7], h[11], h[15], h[16]
        cu = np.array([struct.unpack_from("<3f", b, c1 + 44 * k) for k in range(n1)] + [struct.unpack_from("<3f", b, c2 + 44 * k) for k in range(n2)]); de = np.array([struct.unpack_from("<3f", b, od + 24 * k) for k in range(nd)])
        near = lambda p: D[np.linalg.norm(P - p, axis=1).argmin()]
        for k in spread(cu, 80): add(cu[k], near(cu[k]) @ [[0, 0, 1], [0, 1, 0], [-1, 0, 0]], CUST)                                      # looking across the street
        for p in de: add(p, near(p), DEST); add(p, turn(r.uniform(0, 6.28)), DEST)
        for k in spread(G, 260): add(G[k], turn(r.uniform(0, 6.28)), GROUND)
    else:
        for k in spread(G, 30):
            a = r.uniform(0, 6.28); add(G[k], turn(a), GROUND); add(G[k], turn(a + 2.1), GROUND)
    open(os.path.join(out, name + ".stn"), "wb").write(b"".join(S)); print(name, "stations", len(S), "size", len(S[0]))
if __name__ == "__main__":
    for n in [*light.CITY, *light.CX] if sys.argv[1] == "all" else [sys.argv[1]]: make(n, sys.argv[2])
