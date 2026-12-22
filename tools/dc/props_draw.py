"""build/data/{ac,lv,sa}.prp の模型と、props_ref.c で置いた組と壊れた後を描く。usage: props_draw.py DLL  -> analysis/preview/props_{ac,lv,sa,scene}.png"""
import os, sys, ctypes as C, struct, math
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..", ".."); sys.path[:0] = [HERE, os.path.join(HERE, "..")]
import numpy as np, chars_draw as D, peds_check as K
def pack(c): return D.Pak(open(os.path.join(ROOT, "build", "data", c + ".prp"), "rb").read())
def at(pk, k, m=None):
    _, org, sc, _ = pk.ch[k]; m = np.vstack([np.eye(3), np.zeros(3)]) if m is None else np.array(m, float).reshape(4, 3); return pk, k, np.vstack([m[:3]*sc, org @ m[:3] + m[3]])
def scene(lib, c, want, frames, hit):
    """種類 want を含む組のそばに自車を置いて作らせ、hit なら全部へ衝撃を与えて frames フレーム進める"""
    h = K.col2(lib, c); wal, _ = K.buf(c + ".wal"); p, q = K.start(lib, c, K.cb(lib, "prpGroundCol2", K.GF), C.addressof(h), K.cb(lib, "propsWalls", K.WF), C.addressof(wal)); L = (K.P*300)(); O = (K.PropDraw*300)()
    _, d = K.buf(c + ".prp"); o = struct.unpack_from("<I", d, 116)[0]; H = struct.unpack_from("<4I4f8I12I", d, o); pos = None
    for k in range(H[10]):
        x, y, z, a, n = struct.unpack_from("<3f2H", d, o + H[21] + 16*k); T = [struct.unpack_from("<3fH2B", d, o + H[22] + 16*(a + j)) for j in range(n)]; W = [t for t in T if t[4] == want]
        if W: pos = W[0][:3]; break
    car = K.V(*pos)
    for f in range(60 + frames):
        lib.propsGroups(C.byref(q), C.byref(car)); n = lib.propsHitList(C.byref(q), L, 300)
        for k in range(n):
            b = C.cast(L[k], C.POINTER(K.Hit))[0]; b.dist = math.dist(b.pos.t(), pos); b.hit = 0; r = C.cast(b.o, C.POINTER(K.Ori))[0]
            if hit and f == 60 and b.dist < 60: b.hit = 1; b.push = .5; b.vel = K.V(1.2, 2.2, .8); r.ang = K.V(.05, .02, -.08)
        lib.propsStep(C.byref(q), C.byref(car))
    n = lib.propsVisible(C.byref(q), C.byref(car), O, 300); return [(O[k].chunk, list(O[k].m), O[k].type) for k in range(n) if math.dist(O[k].m[9:12], pos) < 110]
if __name__ == "__main__":
    lib = C.CDLL(os.path.abspath(sys.argv[1])); dr = D.Draw(190, 170); big = D.Draw(560, 400); cells = []
    for c in ("ac", "lv", "sa"):
        pk = pack(c); D.sheet([(dr.cell([at(pk, k)], 30, 18), f"{k}: {pk.ch[k][0]:X}") for k in range(len(pk.ch))], 10, f"props_{c}.png")
        for w in {"ac": (6, 8, 10), "lv": (25, 26, 11), "sa": (14, 22, 15)}[c]:
            for hit, fr, t in ((0, 0, "placed"), (1, 25, "25 frames after hit"), (1, 240, "240 frames after hit")):
                S = scene(lib, c, w, fr, hit); cells.append((big.cell([at(pk, k, m) for k, m, _ in S], 35, 22), f"{c} type {w}: {t} ({len(S)} pieces)"))
    D.sheet(cells, 3, "props_scene.png")
