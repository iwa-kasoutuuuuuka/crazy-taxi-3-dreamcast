"""変換した .cl2(DC版の groundAt、drive.c 経由)と、元の COL を元コード 0x2A2D0 で調べた結果を、コースの範囲のでたらめな点で比べる。
準備: gcc -std=gnu11 -O2 -w -shared -Wl,--export-all-symbols -DCT3_COL2 -DCT3_HOST -Isrc/dc -Isrc/dc/viewer -Isrc/reference -o build/work_cx/tmp/drive.dll src/dc/viewer/drive.c src/reference/{peds,props,traffic,game}_ref.c -lm
usage: crazyx_col_check.py [POINTS]"""
import sys, os, ctypes as C, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(1, os.path.join(os.path.dirname(os.path.abspath(__file__)), "dc")); import crazyx_check as K
E = K.E; N = int(sys.argv[1]) if len(sys.argv) > 1 else 1500; D = C.CDLL(os.path.join(E.ROOT, "build/work_cx/tmp/drive.dll")); D.drive_load.argtypes = [C.c_void_p, C.c_size_t, C.c_size_t]; D.drive_ground.argtypes = [C.c_float] * 3 + [C.c_void_p]; tot = 0
import numpy as np
for k in range(11):
    s = K.L.cx_stage(k).contents; n = s.file.decode(); K.setup(s.stage); E.hooks.pop(0x2a2d0); raw = open(os.path.join(E.ROOT, "build/work_cx", n + ".cl2"), "rb").read(); buf = C.create_string_buffer(raw, len(raw) + (4 << 20)); assert D.drive_load(buf, len(raw) + (4 << 20), len(raw))
    q = open(os.path.join(E.ROOT, "build/work_cx", n + ".col"), "rb").read(); lo = [1e9] * 3; hi = [-1e9] * 3; rnd = random.Random(k)
    import convert_col2 as K2
    S = K2.load(os.path.join(E.ROOT, "build/work_cx", n + ".col")); FT = np.dtype([("n", "<f4", 3), ("d", "<f4"), ("rad", "<f4"), ("v", "<f4", (4, 3)), ("attr", "<i4"), ("nv", "<i4")]); F = S["F"].view(FT).reshape(-1); up = F[abs(F["n"][:, 1]) > .3]
    bad = ground = 0; worst = 0; miss = 0; at = []
    for i in range(N):
        f = up[rnd.randrange(len(up))]; w = [rnd.random() for _ in range(3)]; t = sum(w); p = sum(f["v"][j] * (w[j] / t) for j in range(3)); p = [E.fr(float(p[0]) + rnd.choice([0, 0, rnd.uniform(-60, 60)])), E.fr(float(p[1]) + rnd.choice([-3, 1, 4, 30, 300])), E.fr(float(p[2]) + rnd.choice([0, 0, rnd.uniform(-60, 60)]))]
        P = K.BUF + 0x100
        for j in range(3): E.SF(P + 4 * j, p[j])
        E.st.clear(); E.call(0x2a2d0, P, 5.0); a = E.r[0]; g = E.sx(E.L4(a + 0x1c), 32) != -1; y = E.LF(a + 0x18); o = C.c_float(); m = D.drive_ground(*p, C.byref(o)); ground += g
        if bool(m) != g: miss += 1; at.append([round(v) for v in p])
        elif g: worst = max(worst, abs(o.value - y)); bad += abs(o.value - y) > .2
    tot += bad + miss; print(f"{n} {N}点 面あり{ground} 高さの差の最大{worst:.4f} 0.2超{bad} 面の有無が違う{miss} {at[:3]}", flush=True)
print("不一致の合計", tot)
