"""trafcar.pak を traffic_ref.c の tfParts() の行列で描く。usage: traffic_draw.py DLL  -> analysis/preview/traf_{near,far,street}.png"""
import os, sys, ctypes as C, math, struct
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..", ".."); sys.path[:0] = [HERE, os.path.join(HERE, "..")]
import numpy as np, chars_draw as D
from traf_check import Car, V, load, path, F3
class Part(C.Structure): _fields_ = [("id", C.c_uint), ("slot", C.c_int), ("m", C.c_float*12)]
raw = open(os.path.join(ROOT, "build", "data", "trafcar.pak"), "rb").read(); pk = D.Pak(raw); ids = {c[0]: k for k, c in enumerate(pk.ch)}; variants = [struct.unpack_from("<I", raw, pk.to + 32*i + 28)[0] & 255 for i in range(pk.nt)]
class Slot:     # 色の枠を足したテクスチャ番号で同じ pak を見せる
    def __init__(s, k): s.k = k; s.ch = [(i, o, q, [(T, v, tx + k if tx != 0xFFFF and variants[tx] else tx, *r) for T, v, tx, *r in L]) for i, o, q, L in pk.ch]
    texture = staticmethod(pk.texture)
slots = [Slot(k) for k in range(4)]
def items(lib, c, far):
    P = (Part*8)(); n = lib.tfParts(C.byref(c), far, P); out = []
    for p in P[:n]:
        k = ids[p.id]; _, org, sc, _ = pk.ch[k]; m = np.array(p.m).reshape(4, 3); out.append((slots[p.slot], k, np.vstack([m[:3]*sc, org @ m[:3] + m[3]])))
    return out
if __name__ == "__main__":
    lib, t = load(os.path.abspath(sys.argv[1]), 0, 1); lib.tfParts.argtypes = [C.c_void_p, C.c_int, C.c_void_p]; dr = D.Draw(300, 220)
    pal = {t_: (3, 4, 1, 4)[t_ - 1] for t_ in range(1, 5)}
    for far, name in ((0, "traf_near.png"), (1, "traf_far.png")):
        cells = []
        for ty in range(1, 27):
            c = Car(); c.type = ty; c.color = pal.get(ty, ty % 6 if ty < 19 and ty != 16 else -1); c.variant = 0 if ty in (1, 2, 3, 4, 5, 6, 7, 8, 15, 17, 19) else -1; c.o.up = V(0, 1, 0); c.o.fwd = V(0, 0, 1); c.normal = V(0, 1, 0); c.steer = 0x800; c.wheel = .4
            cells.append((dr.cell(items(lib, c, far), 35, 18), f"{ty} color {c.color}"))
        D.sheet(cells, 6, name)
    lib, t = load(os.path.abspath(sys.argv[1]), 0, 3); lib.tfParts.argtypes = [C.c_void_p, C.c_int, C.c_void_p]; g = path(lib, t, 5, 6.0); best = None
    for f in range(900):
        p, yaw = next(g); lib.tfStep(C.byref(t), F3(*p), F3(0, 0, 0), yaw)
    L = []; near = sorted((t.car[t.order[k]] for k in range(t.count)), key=lambda c: abs(c.pos.x - p[0]) + abs(c.pos.z - p[2]))[:3]
    for c in near: L += items(lib, c, 0)
    dr = D.Draw(1200, 700); D.sheet([(dr.cell(L, 20, 30), "traffic after 15 s: " + ", ".join(f"type {c.type}" for c in near))], 1, "traf_street.png")
