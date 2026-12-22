"""Checks and draws the Crazy X files of convert_crazyx.py from their final bytes, next to the same view of the Xbox bank.
usage: crazyx_draw.py [x1f ...|all] [--noimg]   -> numbers; analysis/preview/cx_<stage>.png  rows: start / half way / goal (left Xbox data, right .pak + .sky), last row: top (collision outline, start, customers, goal)"""
import os, sys, struct
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import numpy as np
from PIL import Image, ImageDraw
import verify_city as v, convert_crazyx as cx, convert_city2 as c2, gxmd
SIZE = {}
def load2(path):
    f = open(path, "rb").read(); mg, ver = struct.unpack_from("<4sH", f); assert mg == b"CTPK" and ver == 2; size, nc, dof, nt, tof, txo, txs, cho = struct.unpack_from("<8I", f, 12); assert size == len(f)
    T, C = {}, []; tr = []
    for i in range(nt):
        o, s, tcw, r0, w, h, src, fmt, vq, mip, adj, _ = struct.unpack_from("<4I4H2BHI", f, tof + 32 * i); assert o + s <= txs; T[i] = v.texture(b"\0" * r0 + f[txo + o:txo + o + s], tcw, w, h); tr.append(adj / 4)
    for i in range(nc):
        d = c2.DIR.unpack_from(f, dof + 64 * i); b = f[d[8]:d[8] + d[9]]; mg, nm, no, np_, ntr, co, vo, fc, fv, sz = c2.CHUNK2.unpack_from(b); assert mg == b"CHN2" and sz == len(b); org = np.array(d[:3]); M = []
        V = np.frombuffer(b, c2.VTX2, fv, vo); P = V["p"] * float(d[3]) + org; assert (np.abs(P - org) <= np.array(d[4:7]) + d[3]).all(); a = V["argb"]; col = np.stack([a >> 16 & 255, a >> 8 & 255, a & 255, a >> 24], 1) / 255
        for k in range(nm):
            *c, r, tsp, tex, f0, w, c0, ncl, _, _ = c2.MESH2.unpack_from(b, 32 + 32 * k); n = sum(c2.CLUSTER2.unpack_from(b, co + 16 * (c0 + j))[9] for j in range(ncl)); sg = lambda x: x - 256 if x > 127 else x
            q = np.arange(f0, f0 + n); eos = V["cmd"][q] == 0xF000; assert eos[-1]; st = np.r_[0, np.nonzero(eos)[0] + 1]; pos = np.arange(n) - st[np.searchsorted(st, np.arange(n), "right") - 1]; e = np.nonzero(pos >= 2)[0]; odd = pos[e] & 1
            M.append(dict(tri=np.stack([e - 2 + odd, e - 1 - odd, e], 1) + f0, uvs=np.array([2. ** sg(w & 255), 2. ** sg(w >> 8 & 255)]), tex=tex if w >> 17 & 1 else 0xFFFF, list=0 if k < no else 1 if k < no + np_ else 2, src=tsp >> 29, dst=tsp >> 26 & 7, env=tsp >> 6 & 3, am=tsp >> 15 & 15, zb=w >> 24, two=w >> 16 & 1))
        C.append(dict(P=P, col=col, uv=V["uv"].astype(float), M=M))
    return dict(T=[dict(levels=T[i], adj=tr[i]) for i in range(nt)], C=C, ptref=128, vram=txs, ram=sum(c2.DIR.unpack_from(f, dof + 64 * i)[9] for i in range(nc)) + nc * 64 + nt * 32, size=size, k=struct.unpack_from("<3f", f, 104), sun=np.array(struct.unpack_from("<3f", f, 92)), tris=sum(len(m["tri"]) for c in C for m in c["M"]))
def join(pks):
    T, D, n = {}, [], 0
    for p in pks:
        t, d = v.packed(p)
        for i, l in t.items(): T[i + n] = l
        for x in d: x["tex"] += n if x["tex"] >= 0 else 0
        D += d; n += len(t)
    return T, D
def dests():
    import re
    t = open(os.path.join(cx.ROOT, "src", "reference", "crazyx_tab.h")).read(); s = {k: re.search(k + r"\[\d+\].*?= \{.*?\n(.*?)\n\};", t, re.S)[1].split("\n") for k in ("xvert", "xdest", "xcust", "xstage")}
    num = lambda l: [float(x) for x in re.findall(r"(?<![\w-])-?\d+\.?\d*(?:e-?\d+)?(?=f?[,}\s])", l)]; return s, num
def one(name, gl, img=True):
    st = cx.STAGE[name][0]; bk, ob = cx.course(st); a, s = load2(f"{cx.OUT}/{name}.pak"), v.load(f"{cx.OUT}/{name}.sky"); s["ram"] = sum(c["size"] for c in s["C"]) + len(s["C"]) * 128 + len(s["T"]) * 32; s["tris"] = sum(c["ntri"] for c in s["C"])
    sz = {e: os.path.getsize(f"{cx.OUT}/{name}.{e}") for e in ("pak", "sky", "cl2", "wal")}
    print(f"{name}: disc {sum(sz.values())/1024:.0f} KB, RAM pak {a['ram']/1024:.0f} + sky {s['ram']/1024:.0f} + cl2 {sz['cl2']/1024:.0f} + wal {sz['wal']/1024:.0f} KB, VRAM {a['vram']/1024:.0f} + {s['vram']/1024:.0f} KB, triangles {a['tris']} + {s['tris']}")
    tx, dr, *_ = v.source(bk, dict(k=a["k"], sun=a["sun"])); dr = [d for d in dr if d["obj"] == ob]
    if st in cx.DOME:
        t3, d3, *_ = v.source(23, dict(k=a["k"], sun=a["sun"])); d3 = [d for d in d3 if d["obj"] == cx.DOME[st]]
        for d in d3:
            if d["tex"] >= 0: tx[d["tex"] + 1000] = t3[d["tex"]]; d["tex"] += 1000
        dr = d3 + dr
    ar = lambda p: np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum() / 2; A0 = sum(ar(d["v"][:, :3].reshape(-1, 3, 3).astype(float)) for d in dr); A1 = sum(ar(c["P"][m["tri"]]) for k in (a, s) for c in k["C"] for m in c["M"]); print(f"   surface area: files / Xbox bank = {A1/A0:.5f}, Xbox triangles {sum(len(d['v'])//3 for d in dr)}")
    if not img: return
    T, D = join([s, a]); gl.nomip = set(); A = gl.scene(tx, dr); gl.nomip = {i for i, l in T.items() if len(l) == 1}; B = gl.scene(T, D); gl.adj = {(id(B), i): t["adj"] for i, t in enumerate(s["T"] + a["T"])}
    S, num = dests(); r = num(S["xstage"][list(cx.STAGE).index(name)].split('",', 2)[2]); start, yaw, d0, nd, c0, nc = np.array(r[6:9]), r[9], *map(int, r[10:14]); G = [np.array(num(S["xdest"][d0 + i])[:3]) for i in range(nd)]; K = [np.array(num(S["xcust"][c0 + i])[:3]) for i in range(nc)]
    F = cx.load_col(name)["F"][:, :17]; q = F[:, 5:17].reshape(-1, 4, 3); up = F[:, 1] > .7; mid = q[up].mean(1); g = G[-1]; h = start + (g - start) * .5; m1 = mid[((mid - h) ** 2 * [1, .2, 1]).sum(1).argmin()]; back = lambda p, t: (t - p) * [1, 0, 1] / max(1, np.linalg.norm((t - p) * [1, 0, 1]))
    f0 = np.array([np.sin(yaw * np.pi / 32768), 0, np.cos(yaw * np.pi / 32768)]); cams = [(start - f0 * 60 + [0, 25, 0], f0), (m1 - back(m1, g) * 60 + [0, 25, 0], back(m1, g)), (g - back(h, g) * 700 + [0, 180, 0], back(h, g) * .97 + [0, -.24, 0])]; rows = []
    P = np.concatenate([mid, G, K, [start]]); lo, hi = P.min(0), P.max(0); c = (lo + hi) / 2; wide = max((hi - lo)[0], (hi - lo)[2] * 1.33, 400) * .56; H_ = wide / v.HX
    def mat(e, f, up=(0, 1, 0)):
        r = np.cross(f, up); r /= np.linalg.norm(r); R = np.stack([r, np.cross(r, f), f]); V = np.eye(4); V[:3, :3] = R * [[1], [1], [-1]]; V[:3, 3] = -V[:3, :3] @ e; n, b = 5., 250000.; return np.array([[1 / v.HX, 0, 0, 0], [0, 1 / v.HX * 4 / 3, 0, 0], [0, 0, -(b + n) / (b - n), -2 * n * b / (b - n)], [0, 0, -1, 0]]) @ V
    for e, f in cams:
        f = np.asarray(f, float) / np.linalg.norm(f); M = mat(e, f).T.astype("f4").tobytes(); i0, i1 = gl.view(A, M), gl.view(B, M); print(f"   view mean difference {np.abs(i0-i1).mean():.2f}/255"); rows.append(np.concatenate([i0, i1], 1))
    e = np.array([c[0], hi[1] + H_, c[2]]); M = mat(e, np.array([0, -1., 0]), (0, 0, -1)); t = gl.view(B, M.T.astype("f4").tobytes()); im = [Image.fromarray(np.uint8(t)), Image.new("RGB", (v.W, v.H), "white")]; pj = lambda p: (lambda w: ((w[..., 0] / w[..., 3] * .5 + .5) * v.W, (.5 - w[..., 1] / w[..., 3] * .5) * v.H))(np.concatenate([p, np.ones((*p.shape[:-1], 1))], -1) @ M.T)
    for j in im:
        dr_ = ImageDraw.Draw(j)
        for f, n in zip(q, F[:, 1]):
            f = f[1:] if np.allclose(f[1:].mean(0), f[0], atol=1) else f; x, y = pj(f); dr_.line([*zip(x, y), (x[0], y[0])], fill=(200, 60, 60) if n > .7 else (90, 90, 220))
        for l, cl in ((G, (0, 160, 0)), (K, (230, 140, 0)), ([start], (255, 0, 255))):
            for p in l: x, y = pj(p); dr_.ellipse([x - 5, y - 5, x + 5, y + 5], fill=cl)
    rows.append(np.concatenate([np.asarray(i) for i in im], 1)); Image.fromarray(np.uint8(np.concatenate(rows))).save(f"{cx.ROOT}/analysis/preview/cx_{name}.png")
if __name__ == "__main__":
    a = [x for x in sys.argv[1:] if x[0] != "-"]; img = "--noimg" not in sys.argv; gl = v.GL() if img else None
    for n in cx.STAGE if a in ([], ["all"]) else a: one(n, gl, img)
