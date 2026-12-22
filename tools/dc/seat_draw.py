"""車0..11に運転手と客4人を乗せた絵。usage: seat_draw.py OUT.png [YAW PITCH]  (car??.pak の一番大きい部品を車体とする)"""
import sys, os; d = os.path.dirname(os.path.abspath(__file__))
while not os.path.isdir(os.path.join(d, "extracted")): d = os.path.dirname(d)
sys.path[:0] = [os.path.join(d, "tools", "dc")]
import numpy as np, struct, chars_draw as D
from chars_test import Lib, build
class Pak(D.Pak):
    def texture(s, i):
        o = s.to + 32 * i; off, sz, tcw, r0 = struct.unpack_from("<4I", s.d, o); w, h = struct.unpack_from("<2H", s.d, o + 16); t = D.texture(bytes(r0) + s.d[s.td + off:s.td + off + sz], tcw, w, h); return t[0] if isinstance(t, (list, tuple)) else t
build(); L = Lib(); com = L.motions("all_com"); ev = lambda i, t: L.eval(com, i, t)[0]; dr = D.Draw(520, 380); cells = []
yaw, pitch = (float(sys.argv[2]), float(sys.argv[3])) if len(sys.argv) > 3 else (150, 22)
figs = [D.Fig(L, n) for n in ("c46", "c45", "c50", "c49")]
for car in range(12):
    pk = Pak(open(os.path.join(d, "build/work_cars/%02d/car.pak" % car), "rb").read()); k = max(range(len(pk.ch)), key=lambda i: sum(len(m[0]) for m in pk.ch[i][3])); it = [(pk, k, np.r_[np.eye(3) * pk.ch[k][2], [pk.ch[k][1]]])]
    it += D.Fig(L, "d%02d" % car).items(ev(0, L.L.ct_steer_time(0, 0)), L.seat("driver", car, car))
    for s, f in enumerate(figs): it += f.items(ev(0x8D1C, 0), L.seat("passenger", car, s))
    cells.append((dr.cell(it, yaw, pitch, [[-12, -2, -22], [12, 12, 22]]), "car %d body %X" % (car, pk.ch[k][0])))
D.PRE = os.path.dirname(os.path.abspath(sys.argv[1])); D.sheet(cells, 4, os.path.basename(sys.argv[1]))
