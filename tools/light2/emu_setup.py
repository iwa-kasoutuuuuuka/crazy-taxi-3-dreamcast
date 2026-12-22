"""0x5C000(毎フレームの光の用意)を動かし、一覧 0x105688 に登録された光を出す。usage: emu_setup.py"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu_light import *
DEV = 0x1100000; LIGHTS = []
E.hooks[0xa7340] = lambda a: 4                           # global ambient colour -> D3D
E.hooks[0xa6ee0] = lambda a: 8; E.hooks[0xa6f10] = lambda a: 8
def add(a): p = a(1); LIGHTS.append((p, [E.L4(p)] + [E.LF(p + 4 * k) for k in range(1, 27)], E.LF(p + 0x78))); return 4
E.hooks[0xa7160] = add; E.hooks[0xa70a0] = add
E.S4(0x2c1808, DEV); E.S4(0x215e80, 0); [E.SF(0x215680 + 4 * i, 1.0 if i % 5 == 0 else 0.0) for i in range(16)]; E.S4(0x2ba37c, 1)
for name, c, p in (("ac", 0, (1000, 50, 2000)), ("lv", 1, (0, 0, 0)), ("sa", 2, (300, 0, 300))):
    E.boot(c); [E.SF(E.CAR + 0x84 + 4 * k, float(p[k])) for k in range(3)]; E.call(0x13610); LIGHTS.clear(); E.st.clear(); E.call(0x5c000); print(name, "taxi", p, "active lights", len(LIGHTS))
    for q, v, pr in LIGHTS: print("  %x type %d diffuse %s spec %s ambient %s pos %s dir %s range %.0f fall %.2f att %s theta %.2f phi %.2f priority %.3g" % (q, v[0], np.round(v[1:4], 2), np.round(v[5:8], 2), np.round(v[9:12], 2), np.round(v[13:16], 1), np.round(v[16:19], 2), v[19], v[20], np.round(v[21:24], 5), v[24], v[25], pr))
