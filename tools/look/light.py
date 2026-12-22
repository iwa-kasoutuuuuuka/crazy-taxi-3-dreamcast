"""元のゲームの明かりと霧。default.xbe の表から、カメラの位置での値を出す(処理は 0x13610、docs/LOOK.md)"""
import os, sys, struct
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, os.path.join(ROOT, "tools"))
import numpy as np
from xbe import XBE
X = XBE(os.path.join(ROOT, "extracted", "default.xbe")); CITY = {"ac": 0, "lv": 1, "sa": 2}; CX = {"x1f": 5, "x1i": 8, "x1j": 9, "x1l": 11, "x2b": 13, "x2d": 15, "x2e": 16, "x2g": 18, "x2h": 19, "x2i": 20, "x2j": 21}
u32 = lambda a: struct.unpack_from("<I", X.d, X.off(a))[0]
def rec(a): f = struct.unpack_from("<27f", X.d, X.off(a)); return dict(c=np.array(f[:3]), r=f[3], inner=f[4], ang=np.array(f[5:7]), amb=np.array(f[7:10]), dif=np.array(f[11:14]), fogc=np.array(f[19:22]), dens=f[24])
def table(name):
    if name in CX: return rec(u32(0x1BDC48 + 12) + 0x6C * CX[name]), []
    d, z = u32(0x1BDC38 + 4 * CITY[name]), u32(0x1BDC48 + 4 * CITY[name]); out = []
    while name != "ac" and (r := rec(z))["r"] > 0: out.append(r); z += 0x6C
    return rec(d), out
def at(T, p):
    """-> ambient (..,3), diffuse (..,3), direction the light travels (3), fog colour, fog density (EXP) at the points p (..,3)"""
    D, Z = T; p = np.asarray(p, float); amb = np.broadcast_to(D["amb"], p.shape).copy(); dif = np.broadcast_to(D["dif"], p.shape).copy()
    for z in Z:
        q = np.linalg.norm(p - z["c"], axis=-1) / z["r"]; k = np.where(q < 1, np.clip((1 - q) / max(1e-6, 1 - z["inner"]), 0, 1), 0)[..., None]; amb += (z["amb"] - D["amb"]) * k; dif += (z["dif"] - D["dif"]) * k
    a, b = np.radians(D["ang"]); return amb, dif, np.array([np.cos(a) * np.sin(b), -np.sin(a), np.cos(a) * np.cos(b)]), D["fogc"], D["dens"]
