"""src/reference/yard_ref.h(斜面になる運搬車 0x32EE0、AC の操車場の列車 0x38240、LV の光の筋 0x30550)を元コードと比べる。描かれる部品ごとに、元が描く時の行列と並べる。
準備: printf '%s\\n' '#include "yard_ref.h"' 'Yard Y; int dinit(void *h, unsigned n, unsigned s) { return yardInit(&Y, h, n, s); } void dstep(float *e) { yardStep(&Y, e); }' 'void dcar(int i, int k, float *m) { yardCar(&Y, i, k, (void *)m); } void dramp(int i, float *m) { yardRamp(&Y.ramp[i], (void *)m); }' 'unsigned dseed(void) { return Y.seed; } int dbeam(int i, unsigned t, float *m) { return yardBeam(&Y, i, t, (void *)m) ? 0x200001E + Y.colour[i] : 0; }' > yard.c; gcc -std=gnu99 -O2 -Isrc/reference -shared -o yard.dll yard.c -lm
usage: yard_check.py DLL RAIL_DIR FRAMES"""
import sys, os, struct, ctypes as C
import emu_ext
from emu_ext import *
L = C.CDLL(os.path.abspath(sys.argv[1])); N = int(sys.argv[3]); seed = [1]; seen = []; eye = [0., 0., 0.]; M = C.c_float*12
def rand(a): seed[0] = (seed[0]*0x41c64e6d + 0x3039) & 0xffffffff; r[0] = seed[0] >> 16 & 0x7fff
def draw(a): m = L4(0x2bb300); p = m + ((L4(m + 0x840) + 1) << 6); seen.append((a(1), [LF(p + 16*i + 4*j) for i in range(4) for j in range(3)], L4(L4(0x2bb290) + 0x44c))); return 8
def shadow(a): seen.append((a(1), [LF(a(2) + 4*i) for i in range(3)], 0)); return 0
def h_eye(a): q = a(1); [SF(q + 4*i, eye[i]) for i in range(3)]; r[0] = q
hooks.update({0xe581f: rand, 0xa5640: draw, 0x18620: shadow, 0xa75e0: lambda a: 4, 0x156f0: h_eye})
S4(0x2bb300, 0x1000000); S4(0x1000840, 0); S4(0x2bb290, 0x1010000)
for k in range(4): SF(0x20cad0 + 20*k, 1.0)
for city, name in enumerate(("ac", "lv", "sa")):
    d = open(os.path.join(sys.argv[2], name + ".ral"), "rb").read(); o, = struct.unpack_from("<I", d, 120); o += struct.unpack_from("<I", d, o + 4)[0]; buf = C.create_string_buffer(d[o:], len(d) - o); S4(0x2ba394, city); w = [0., 0.]; bad = n = 0
    assert L.dinit(buf, len(d) - o, seed[0]); ramps = struct.unpack_from("<i", d, o + 8)[0]; p = L4(0x1c6440 + 4*city); assert ramps == L4(0x1c6450 + 4*city)
    for i in range(ramps):
        eye[:] = [LF(p + 24*i) + 100., 0., LF(p + 24*i + 8)]; S4(0x2bb2fc, 0x10); seen.clear(); st.clear(); call(0x32ee0, ecx=0); m = M(); L.dramp(i, m)
        q = [s for s in seen if max(abs(a - b) for a, b in zip(s[1][-3:], m[9:])) < 1]; n += len(q); bad += [s[0] for s in q] != [0x7000045, 0x7000046, 0x7000047] or q[0][2] != i % 5
        for s in q:
            if len(s[1]) == 12: w = [max(w[0], max(abs(a - b) for a, b in zip(s[1][:9], m[:9]))), max(w[1], max(abs(a - b) for a, b in zip(s[1][9:], m[9:])))]
    print(name, "ramp trucks", ramps, "parts", n, "trucks with other parts", bad, "max difference (axes, position)", [round(x, 6) for x in w])
    if city == 1:
        seed[0] = 77; call(0x304a0); L.dinit(buf, len(d) - o, 77); w = 0.; bad = n = 0; S4(0x2bb300, 0x1000000); hooks[0x2c940] = draw
        for t in range(1, N, 37):
            S4(0x2bb2fc, t); seen.clear(); st.clear(); call(0x30550, ecx=0); q = [s for s in seen if 0x200001e <= s[0] <= 0x2000020]; mine = []
            for i in range(10):
                m = M(); id_ = L.dbeam(i, t, m)
                if id_: mine.append((id_, list(m)))
            bad += [s[0] for s in q] != [s[0] for s in mine]; n += len(q); w = max([w] + [abs(a - b) for x, y in zip(q, mine) for a, b in zip(x[1], y[1])])
        print(name, "beams", n, "frames with other beams", bad, "random numbers", (L.dseed() & 0xffffffff) == seed[0], "max difference", round(w, 5))
    if city: continue
    w = [0., 0.]; far = [0., 0., 0.]; eye[:] = far; seed[0] = 1; call(0x38240, ecx=0); L.dinit(buf, len(d) - o, 1); bad = n = 0; moved = 0; eye[:] = [8500., -400., -7000.]
    for f in range(N):
        seen.clear(); st.clear(); call(0x38240, ecx=0); n += len(seen); bad += [s[0] for s in seen] != [0x8000012, 0x8000014, 0x8000011]*3
        for j, s in enumerate(seen): m = M(); L.dcar(j//3, j % 3, m); w = [max(w[0], max(abs(a/2 - b) for a, b in zip(s[1][:9], m[:9]))), max(w[1], max(abs(a - b) for a, b in zip(s[1][9:], m[9:])))]
        L.dstep((C.c_float*3)(*eye)); bad += (L.dseed() & 0xffffffff) != seed[0]
    print(name, "trains, frames", N, "parts", n, "frames with other parts or random numbers", bad, "max difference (axes, position)", [round(x, 5) for x in w])
