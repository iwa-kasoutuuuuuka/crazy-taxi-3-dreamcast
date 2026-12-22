"""新旧の「動く物」のパックを比べる: 大きさ、テクスチャ、頂点数、明るさ、色相を1つにまとめた時の誤差。usage: packs.py NEWDATA"""
import glob, os, struct, sys
import numpy as np
N = sys.argv[1]; O = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "build", "data")
def meshes(b):
    v2 = struct.unpack_from("<H", b, 4)[0] == 2; n, do = struct.unpack_from("<2I", b, 16)
    for k in range(n):
        off, size = struct.unpack_from("<2I", b, do + 64 * k + 32); 
        if off + size > len(b): continue
        if b[off:off + 4] not in (b'CHN2', b'CHNK'): sys.stderr.write('odd chunk %d %r\n' % (k, b[off:off + 4])); continue
        mc = struct.unpack_from("<H", b, off + 4)[0]
        if v2:
            co, vo = struct.unpack_from("<2I", b, off + 12); cl = np.frombuffer(b, "<8H", struct.unpack_from("<I", b, off + 20)[0], off + co)[:, 7]
            for m in range(mc):
                p = off + 32 + 32 * m; fv = struct.unpack_from("<I", b, p + 16)[0]; fl = b[p + 22]; fc, cc = struct.unpack_from("<2H", b, p + 24); nv = int(cl[fc:fc + cc].sum()); a = np.frombuffer(b, "u1", nv * 16, off + vo + 16 * fv).reshape(-1, 16)[:, 12:16]; yield bool(fl & 16), a[:, [2, 1, 0, 3]].astype(float), k
        else:
            vo = struct.unpack_from("<I", b, off + 12)[0]
            for m in range(mc):
                p = off + 32 + 48 * m; fv = struct.unpack_from("<I", b, p + 16)[0]; nv = struct.unpack_from("<H", b, p + 24)[0]; fl = struct.unpack_from("<I", b, p + 40)[0]; a = np.frombuffer(b, "u1", nv * 16, off + vo + 16 * fv).reshape(-1, 16); c = a[:, 6].astype(int) | a[:, 7].astype(int) << 8
                yield bool(fl & 2), np.stack([(c >> 11) * 255 / 31, (c >> 5 & 63) * 255 / 63, (c & 31) * 255 / 31, a[:, 12]], 1), k
tot = {}
for f in sorted(glob.glob(N + "/*/*.p[ar][kp]") + glob.glob(N + "/*.pr[p]")):
    r = os.path.relpath(f, N); g = os.path.join(O, r)
    if not os.path.exists(g): print("only new", r); continue
    a, b = open(f, "rb").read(), open(g, "rb").read(); ma, mb = list(meshes(a)), list(meshes(b))
    if not ma or not mb: print("other layout", r, len(a), len(b)); continue
    nt = lambda x: struct.unpack_from("<I", x, 24)[0]
    E = [0.]; aldiff = 0; lit = sum(len(c) for l, c, k in ma if l)
    for l, c, k in ma:
        if not l or not len(c): continue
        t = c[:, :3].max(0); s = (t * t).sum(); aldiff = max(aldiff, np.ptp(c[:, 3]))
        if s: E.append(np.abs(np.clip(c[:, :3] @ t / s, 0, 1)[:, None] * t - c[:, :3]).max())
    ca = np.concatenate([c for l, c, k in ma])[:, :3].mean(); cb = np.concatenate([c for l, c, k in mb])[:, :3].mean()
    print("%-22s bytes %8d %+6d  tex %3d %+d  verts %6d %+5d  lit %3d%%  mean %5.1f -> %5.1f  hue error max %4.1f p95 %4.1f  alpha spread %d" % (r, len(a), len(a) - len(b), nt(a), nt(a) - nt(b), sum(len(c) for l, c, k in ma), sum(len(c) for l, c, k in ma) - sum(len(c) for l, c, k in mb), 100 * lit / sum(len(c) for l, c, k in ma), cb, ca, max(E), np.percentile(E, 95), aldiff))
