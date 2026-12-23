"""src/reference/fly_ref.c を元コード(0x362B0 ヘリコプター、0x352F0 LV の飛行機)と比べる。描かれる部品ごとに、元が描く時の行列と並べる。
準備: gcc -std=gnu99 -O2 -shared -o fly.dll src/reference/fly_ref.c -lm      usage: fly_check.py DLL heli|plane FRAMES"""
import sys, ctypes as C
import emu_ext
from emu_ext import *
class Part(C.Structure): _fields_ = [("id", C.c_uint), ("m", C.c_float*12)]
L = C.CDLL(sys.argv[1]); N = int(sys.argv[3]); kind = sys.argv[2]; F3 = C.c_float*3; seed = [1]; seen = []
def rand(a): seed[0] = (seed[0]*0x41c64e6d + 0x3039) & 0xffffffff; r[0] = seed[0] >> 16 & 0x7fff
def draw(a): m = L4(0x2bb300); p = m + ((L4(m + 0x840) + 1) << 6); seen.append((a(1), [LF(p + 16*i + 4*j) for i in range(4) for j in range(3)])); return 8
def nop(n): return lambda a: n
def play(a): r[0] = 0x11C0000; return 8
hooks.update({0xe581f: rand, 0xa5640: draw, 0xa75e0: nop(4), 0x11090: play, 0x2f9c0: nop(4), 0x348f0: nop(4), 0x2f960: nop(4), 0x16b70: nop(12), 0x107917: nop(12)})
for city in range(3) if kind == "heli" else (1,):
    S4(0x2bb300, 0x1000000); S4(0x1000840, 0); S4(0x2ba394, city); S4(0x223590, 0); S4(0x2c9784, 0x11C1000); S4(0x1c6214, 0xffffffff); S4(0x2bb2fc, 0); seed[0] = 1
    for k in range(4): SF(0x20cad0 + 20*k, 1.0)
    f = C.create_string_buffer(4096); L.flyInit(f, city, 1); w = {}; first = ()
    p = [LF(0x189bf0 + 12*city + 4*i) + (0, 100, 900)[i] for i in range(3)] if kind == "heli" else [0., 0., 0.]
    def h_pos(a):       # 0x156F0: 自車の位置を返す
        q = a(1); [SF(q + 4*i, p[i]) for i in range(3)]; r[0] = q
    hooks[0x156f0] = h_pos
    for n in range(N):
        if kind == "plane": p = [3000*math.sin(n*.002), 100., 4000*math.cos(n*.0015)]
        for i in range(3): SF(0x21c8a4 + 4*i, p[i]); SF(0x21c910 + 4*i, (0., 0., 1.)[i])
        seen.clear(); st.clear(); call(0x362b0 if kind == "heli" else 0x352f0, ecx=0); S4(0x2bb2fc, L4(0x2bb2fc) + 1)
        L.flyStep(f, F3(*p), F3(0, 0, 1), 0, F3(0, 1e6, 0)); o = (Part*5)(); k = L.flyParts(f, o); mine = {o[i].id: list(o[i].m) for i in range(k)}
        for id_, m in seen:
            id_ = id_ if id_ >> 24 == 7 else 0x48000000 | id_ & 0xffffff
            if id_ not in mine: print("missing", n, hex(id_)); continue
            if kind == "plane" and n == 0: continue
            a = max(abs(x - y) for x, y in zip(m[:9], mine[id_][:9])); b = max(abs(x - y) for x, y in zip(m[9:], mine[id_][9:])); w.setdefault(id_, [0, 0]); w[id_][0] = max(w[id_][0], a); w[id_][1] = max(w[id_][1], b)
            if "show" in sys.argv and n % (N//12) == 1: print(n, hex(id_), [round(x, 2) for x in m], [round(x, 2) for x in mine[id_]])
    print(kind, "city", city, "frames", N, "max difference {part: (axes, position)}", {hex(k): (round(a, 5), round(b, 3)) for k, (a, b) in w.items()}, "end", [round(x, 1) for x in m[9:]])
