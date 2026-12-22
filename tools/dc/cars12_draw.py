"""Pictures of the hidden vehicles 12..14 with their rider: converted packs (build/work_cars12/out/vq, ride.c) above, the original banks at the matrices of the original drawing code below.
usage: cars12_draw.py CAR(12|13|14) CLIPNAME CLIP FRAME,FRAME,.. OUT.png [DRIVER] [passenger seats, e.g. 1,2]      frames of the bundled replay; BOARD=1: somebody gets in at frame 120"""
import sys, os, ctypes, struct
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, os.path.dirname(H)]
import numpy as np, cars12_check as K, chars_draw as D, gxmd, gxtx
import chars_test; from chars_test import Lib, build
chars_test.LIB = os.path.join(K.W, "t", "chars_%d.dll" % os.getpid())
from verify_city import texture
class Pak2:                                             # version 2 pack, docs/RENDER.md
    def __init__(s, raw):
        s.d = d = raw; assert d[4] == 2; s.nc, s.co, s.nt, s.to, s.td = struct.unpack_from("<5I", d, 16); s.ch = []
        for i in range(s.nc):
            o = s.co + 64*i; g = struct.unpack_from("<4f", d, o); off, _, oid = struct.unpack_from("<3I", d, o + 32); nm, no, np_, nt, co, vo, nc, nv, _ = struct.unpack_from("<4H5I", d, off + 4); L = []
            for j in range(nm):
                m = struct.unpack_from("<3hH4I4H", d, off + 32 + 32*j); tsp, tx, fv, q, fc, n = m[4:10]; e = lambda b: 2.0**(b - 256 if b > 127 else b); cnt = sum(struct.unpack_from("<H", d, off + co + 16*(fc + c) + 14)[0] for c in range(n))
                v = np.frombuffer(d, np.dtype([("p", "<i2", 3), ("cmd", "<u2"), ("uv", "<i2", 2), ("c", "<u4")]), cnt, off + vo + 16*fv); T = []; a = 0
                for k in range(cnt):
                    if k - a >= 2: T.append((k-2, k-1, k) if (k - a) % 2 == 0 else (k-1, k-2, k))
                    if v["cmd"][k] == 0xF000: a = k + 1
                c = v["c"]; rgb = np.stack([c >> 16 & 255, c >> 8 & 255, c & 255, c >> 24], 1) / 255.
                L.append((np.array(T).reshape(-1).astype(int), np.c_[v["p"].astype(float), v["uv"][:, 0]*e(q & 255), v["uv"][:, 1]*e(q >> 8 & 255), rgb], tx & 0xFFFF, 0 if j < no else 1 if j < no + np_ else 2, tsp >> 6 & 3, tsp >> 15 & 15, q >> 16 & 1))
            s.ch.append((oid, np.array(g[:3]), g[3], L))
    def texture(s, i):
        off, sz, tcw, r0, w, h = struct.unpack_from("<4I2H", s.d, s.to + 32*i); return texture(bytes(r0) + s.d[s.td + off:s.td + off + sz], tcw, w, h)[0]
class Orig:
    def __init__(s, bank):
        p = os.path.join(D.ROOT, "extracted", "Media", "bank%02d" % bank); vbs, obs, _ = gxmd.parse(open(p + ".mdl", "rb").read()); s.t = open(p + ".art", "rb").read(); s.eo = gxtx.offsets(s.t); s.ch = []
        for i, o in enumerate(obs):
            L = []
            for m in o["meshes"]:
                if not len(m["idx"]): continue
                v = vbs[m["vb"]]; uv = gxmd.field(v, "uv0") if "uv0" in v["off"] else np.zeros((v["n"], 2)); col = np.ones((v["n"], 4))      # the game lights them; here plain textures
                tx = m["tex"][0] if m["tex"] else 0xFFFF; L.append((np.asarray(gxmd.tris(m)).reshape(-1), np.c_[gxmd.field(v, "pos"), uv, col], tx if 0 <= tx < len(s.eo) else 0xFFFF, 2 if m["xlu"] else 0, 1, 0, 1))
            s.ch.append((i << 12 | 1, np.zeros(3), 1., L))
    def texture(s, i): return gxtx.decode(s.t, s.eo[i])[0]
def main(car, name, k, frames, out, driver=8, seats=""):
    build(); L = Lib(); f = D.Fig(L, "d%02d" % driver); pk = Pak2(open(os.path.join(K.W, "out", "vq", "car%d.pak" % car), "rb").read()); og = Orig(72 + car); A = {c[0] >> 12: i for i, c in enumerate(pk.ch)}; draw = D.Draw(520, 340); cells = [[], []]
    want = [int(q) for q in frames.split(",")]; col = []; com = L.motions("all_com")
    def items(p, m, at): j = A[p]; g = pk.ch[j]; m = m.copy(); m[3] -= at; return pk, j, np.r_[m[:3]*g[2], [g[1] @ m[:3] + m[3]]]
    def shot(fr, c, i, mine, ref, ch, rig, root, gy, *_):
        if fr not in want: return
        assert c == car; at = np.array(i.car[9:]); r = np.array(i.car[:9]).reshape(3, 3); head = np.degrees(np.arctan2(r[2, 0], r[2, 2])); root = root.copy(); root[3] -= at
        a = [items(o, m, at) for o, m in mine]; a += [(f.pk, q, m) for q, _, m in L.parts(f.c, L.pose(ch, rig, root), L.hands(ch))]
        body = [m for o, m in mine if o == (2 if car == 14 else 0)][0].copy(); body[3] -= at
        for s in [int(q) for q in seats.split(",") if q]:
            g = D.Fig(L, "c%d" % (45 + s % 2)); q = L.seat("passenger", car, s); M = np.r_[q[:3] @ body[:3], [q[3] @ body[:3] + body[3]]].astype("f4"); a += g.items(L.eval(com, SIT, 0)[0], M)
        b = [(og, o, np.r_[m[:3], [m[3] - at]]) for o, m in ref]
        pts = np.concatenate([v[T][:, :3] @ m[:3] + m[3] for p, q, m in a for T, v, *_ in p.ch[q][3] if len(T)]); mid = (pts.min(0) + pts.max(0))/2; box = np.array([mid + .62*(pts.min(0) - mid), mid + .62*(pts.max(0) - mid)]); box = np.array([[box[x, 0], box[y, 1], box[z, 2]] for x in (0, 1) for y in (0, 1) for z in (0, 1)])
        for yaw, t in ((180, "behind"), (90, "side"), (0, "front"), (35, "corner")): 
            for n, w in ((0, a), (1, b)): cells[n].append((draw.cell(w, yaw + head, 12, box), "%d frame %d %s, speed %.1f %s" % (car, fr, t, i.speed, ("converted", "original")[n])))
    K.SHOT = shot; K.parts(name, k, max(want) + 1); n = 4; S = []
    for q in range(0, len(cells[0]), n): S += cells[0][q:q + n] + cells[1][q:q + n]
    D.sheet(S, n, os.path.abspath(out))
SIT = int(os.environ.get("SIT", "8D1C"), 16)
if __name__ == "__main__": a = sys.argv[1:]; main(int(a[0]), a[1], int(a[2]), a[3], a[4], *(int(a[5]),) if len(a) > 5 else (), **{"seats": a[6]} if len(a) > 6 else {})
