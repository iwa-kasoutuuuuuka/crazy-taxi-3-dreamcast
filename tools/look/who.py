"""カメラから見える点の下にある元データの物体を挙げる(調べもの用)。usage: who.py CITY VIEW x y ..."""
import sys, struct
import numpy as np
from orig import OM, OV
c, n = sys.argv[1], int(sys.argv[2]); D = light = __import__("light").ROOT + "/build/work_look/scene/"
b = open(D + c + ".org", "rb").read(); h = struct.unpack_from("<4s7i", b); M = np.frombuffer(b, OM, h[2], 32); V = np.frombuffer(b, OV, h[3], h[4]); s = np.frombuffer(open(D + c + ".stn", "rb").read(), "<f4").reshape(-1, 24)[n]
e, f = s[:3], s[3:6] / np.linalg.norm(s[3:6]); r = np.cross(f, [0, 1, 0]); r /= np.linalg.norm(r); u = np.cross(r, f); T = V["p"].reshape(-1, 3, 3).astype(float); own = np.repeat(np.arange(len(M)), M["count"] // 3)
print("eye", e, "fwd", f, "far", s[22])
for i in range(3, len(sys.argv), 2):
    x, y = float(sys.argv[i]), float(sys.argv[i + 1]); d = f + r * (x - 320) / 415.692 + u * (240 - y) / 415.692; a = T[:, 0]; e1, e2 = T[:, 1] - a, T[:, 2] - a; p = np.cross(d, e2); det = (e1 * p).sum(1); k = np.abs(det) > 1e-9; dt = np.where(k, det, 1); q = e - a; U = (q * p).sum(1) / dt; w = np.cross(q, e1); W = (w @ d) / dt; t = (e2 * w).sum(1) / dt
    hit = np.nonzero(k & (U >= 0) & (W >= 0) & (U + W <= 1) & (t > 4))[0]; print("pixel", x, y)
    for j in hit[np.argsort(t[hit])][:7]: m = M[own[j]]; print(f"   w {t[j]:.0f} obj {m['obj']:#x} mesh {m['mesh']} front {det[j] > 0} fl {m['flags']:#x} tex {m['tex']},{m['tex1']} op {m['opc']:x}/{m['opa']:x} bl {m['src']}/{m['dst']} ref {m['ref']} port {m['port']} bound {np.round(m['oc'])} {m['or_']:.0f} dist {m['dist']} pc {V['pc'][m['first']]}")
