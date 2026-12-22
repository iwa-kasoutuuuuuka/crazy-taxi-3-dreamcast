"""How much converted city geometry must be resident around the car (Dreamcast RAM budget).
DC vertex = 16 B: pos s16x3, uv s16x2, colour RGB565 + pad/uv1; strips re-indexed as u16."""
import sys, struct; sys.path.insert(0, "tools")
import numpy as np, gxmd, col
for b, c, far in ((10, "AC", 6000), (11, "LV", 4000), (12, "SA", 5000)):
    v, o, _ = gxmd.parse(open(f"extracted/Media/bank{b}.mdl", "rb").read()); lo, hi, dc, xb = [], [], [], []
    for q in o:
        vs = {m["vb"] for m in q["meshes"]}; P = np.concatenate([gxmd.field(v[i], "pos") for i in vs]); lo.append(P.min(0)); hi.append(P.max(0))
        ni = sum(len(m["idx"]) for m in q["meshes"]); dc.append(sum(v[i]["n"] for i in vs) * 16 + ni * 2 + len(q["meshes"]) * 32); xb.append(sum(v[i]["data"].size for i in vs) + ni * 2 + len(q["meshes"]) * 0xDC)
    lo, hi, dc, xb = map(np.array, (lo, hi, dc, xb)); d = open(f"extracted/Media/Collision/COL_{c}.bin", "rb").read()
    Q = np.array([struct.unpack_from("<17f", d, x) for x in col.parse(d)[3]]); S = Q[Q[:, 1] > .97][:, 5:8][::15]
    print(f"{c}: whole city DC {dc.sum()/1e6:.1f} MB (xbox {xb.sum()/1e6:.1f}), chunks {len(o)}, max chunk {dc.max()//1024} KB, median size {np.median(np.linalg.norm(hi-lo,axis=1)):.0f} units")
    for r in sorted({2000, 3000, far}):
        g = np.maximum(np.maximum(lo[None] - S[:, None], S[:, None] - hi[None]), 0)[..., [0, 2]]; near = np.linalg.norm(g, axis=2) < r; x = (near * dc).sum(1)
        print(f"   radius {r}: resident p50 {np.percentile(x,50)/1e6:.2f} p90 {np.percentile(x,90)/1e6:.2f} max {x.max()/1e6:.2f} MB")
