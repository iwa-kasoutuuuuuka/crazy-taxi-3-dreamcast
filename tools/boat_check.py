"""src/reference/boat_ref.c(係留された船 0x32090、周遊船 0x38810)と fly_ref.c のコースターの客 0x34930 を元コードと比べる。描かれる部品ごとに、元が描く時の行列と並べる。
準備: gcc -std=gnu99 -O2 -shared -o boat.dll src/reference/boat_ref.c -lm、fly.dll は tools/fly_check.py と同じ      usage: boat_check.py DLL moored|ship|riders|spray FRAMES"""
import sys, ctypes as C
import emu_ext
from emu_ext import *
class Part(C.Structure): _fields_ = [("id", C.c_uint), ("m", C.c_float*12)]
L = C.CDLL(sys.argv[1]); N = int(sys.argv[3]); kind = sys.argv[2]; F3 = C.c_float*3; seed = [1]; seen = []; horns = []
def rand(a): seed[0] = (seed[0]*0x41c64e6d + 0x3039) & 0xffffffff; r[0] = seed[0] >> 16 & 0x7fff
def draw(a): m = L4(0x2bb300); p = m + ((L4(m + 0x840) + 1) << 6); seen.append((a(1), [LF(p + 16*i + 4*j) for i in range(4) for j in range(3)])); return 8
def nop(n, v=0):
    def f(a): r[0] = v; return n
    return f
def play(a): horns.append(a(1)); r[0] = 0; return 8
eye = [0., 0., 0.]; HORN = 5 + 18 + 3 + 3 + 3 + 3 + 2     # Boats.horn
def h_eye(a): q = a(1); [SF(q + 4*i, eye[i]) for i in range(3)]; r[0] = q
def h_ground(a): r[0] = 0x11E0000; SF(0x11E0004, 1e9)       # 地面が船より高い: 動かない
hooks.update({0xe581f: rand, 0xa5640: draw, 0xa75e0: nop(4), 0xa6ed0: nop(4), 0x11090: play, 0x2f9c0: nop(4), 0x2f960: nop(4), 0x156f0: h_eye, 0x28540: nop(0), 0x2a2d0: h_ground, 0x88720: nop(0), 0x258d0: nop(0), 0x25970: nop(0)})
if kind == "spray":           # 0x35F40: 同じ乱数で、生まれる泡と、その後の動き・濃さ・消える時を比べる
    P0, REC = 0x11F0000, 0x60; live = []; alpha = []; worst = [0., 0., 0.]
    def born(a): q = next(P0 + REC*i for i in range(300) if P0 + REC*i not in live); live.append(q); r[0] = q; return 8
    def gone(a): live.remove(a(1)); return 4
    def colour(a): alpha.append(a(1) >> 24); return 4
    hooks.update({0x88720: born, 0x88860: gone})
    class One(C.Structure): _fields_ = [("p", C.c_float*3), ("v", C.c_float*3), ("life", C.c_int16), ("age", C.c_int16)]
    class Spray(C.Structure): _fields_ = [("b", One*96), ("n", C.c_int), ("seed", C.c_uint)]
    L.sprayAlpha.restype = C.c_float
    for city in (1, 2):
        S4(0x2bb300, 0x1000000); S4(0x1000840, 0); S4(0x2ba394, city); S4(0x2ba388, 0); S4(0x2c9784, 0x11C1000); S4(0x2234e0, 4); S4(0x223564, 1); SF(0x223574, 1e6); seed[0] = 1; live.clear(); worst[:] = [0., 0., 0.]
        for k in range(4): SF(0x20cad0 + 20*k, 1.0)
        f = C.create_string_buffer(65536); s = Spray(); total = other = most = 0; call(0x324a0); L.boatInit(f, city)
        for n in range(N):
            eye[:] = [LF(0x189b50 + 12*city) + (9000. if n < 10803 else 3000.), 50., LF(0x189b58 + 12*city) - 3000.]
            for i in range(3): SF(0x21c8a4 + 4*i, eye[i])
            S4(0x223570, 0x50); S4(0x2bb2fc, n + 1); st.clear(); alpha.clear()
            hooks[0xa6ed0] = colour
            for q in list(live): call(0x35f40, q)
            hooks[0xa6ed0] = nop(4); s.seed = seed[0]; call(0x38810, ecx=0); L.boatStep(f, F3(*eye))
            drawn = [int(L.sprayAlpha(C.byref(s), i)*255) for i in range(s.n)]; L.boatSpray(C.byref(s), f, F3(*eye), 0x50, 1); total += len(live); most = max(most, s.n)
            if len(live) != s.n or s.seed != seed[0] or len(drawn) != len(alpha): other += 1; continue
            if drawn: worst[2] = max(worst[2], max(abs(x - y) for x, y in zip(sorted(drawn), sorted(alpha))))
            for i, q in enumerate(live):
                b = s.b[i]
                if (L4(q + 0x3c), L4(q + 0x40)) != (b.life, b.age): other += 1; break
                for k in range(3): worst[0] = max(worst[0], abs(LF(q + 0x18 + 4*k) - b.p[k])); worst[1] = max(worst[1], abs(LF(q + 0x24 + 4*k) - b.v[k]))
        print("spray city", city, "frames", N, "bubbles * frames", total, "most", most, "frames with other bubbles", other, "max difference (position, velocity, alpha of 255)", [round(x, 4) for x in worst])
    sys.exit()
for city in {"moored": (0, 1, 2), "ship": (1, 2), "riders": (0,)}[kind]:
    S4(0x2bb300, 0x1000000); S4(0x1000840, 0); S4(0x2ba394, city); S4(0x2ba388, 0); S4(0x2c9784, 0x11C1000); S4(0x2bb2fc, 0); S4(0x2234e0, 0); S4(0x225e38, 0); seed[0] = 1
    for i in range(3): SF(0x225da8 + 4*i, 0.)
    for k in range(4): SF(0x20cad0 + 20*k, 1.0)
    f = C.create_string_buffer(65536); w = {}; n_seen = missing = mine_only = 0; horn = [0, 0]; st.clear()
    if kind == "riders": call(0x2fbf0); L.flyInit(f, 0, 1)
    else: call(0x32010); call(0x324a0); L.boatInit(f, city)
    for n in range(N):
        t = n*.01
        if kind == "riders": eye[:] = [2925 + 5000*math.cos(t*.03), 100 + 200*math.sin(t*.7), 602 + 5000*math.sin(t*.03)]
        elif kind == "moored": c = LF(0x189b08 + 24*city), LF(0x189b10 + 24*city); eye[:] = [c[0] + 4400*math.sin(t*.5), 0., c[1]]
        else: s = [LF(0x189b50 + 12*city + 4*i) for i in range(3)]; q = 9000. if n < 10803 else 3000.; eye[:] = [s[0] + q, 50., s[2] - 3000.]
        for i in range(3): SF(0x21c8a4 + 4*i, eye[i])
        S4(0x223570, 0x50); S4(0x2bb2fc, n + 1); seen.clear(); horns.clear(); st.clear(); call({"riders": 0x34930, "moored": 0x32090, "ship": 0x38810}[kind], ecx=0); o = (Part*40)()
        if kind == "riders": L.flyStep(f, F3(0, 0, 0), F3(0, 0, 1), 0, F3(*eye)); k = L.flyParts(f, o)
        else: L.boatStep(f, F3(*eye)); k = L.boatParts(f, F3(*eye), 0x50, o)
        mine = [(o[i].id, list(o[i].m)) for i in range(k) if o[i].id not in (0x7000016, 0x7000018, 0x7000019)]; org = [(i if i >> 24 == 7 else (0x14, 0x48, 0x47)[city] << 24 | i & 0xffffff, m) for i, m in seen]; horn[0] += len(horns)
        if kind == "ship": mine = [p for p in mine if p[0] >> 24 != 7 and p[0] != 0x48000003]; horn[1] += C.cast(f, C.POINTER(C.c_int))[HORN]
        n_seen += len(org)
        if len(org) != len(mine): missing += 1; continue
        for (a, x), (b, y) in zip(org, mine):
            if a != b: missing += 1; continue
            if kind == "riders": x = [v/5 for v in x[:9]] + x[9:]
            u = w.setdefault(a, [0, 0]); u[0] = max(u[0], max(abs(p - q) for p, q in zip(x[:9], y[:9]))); u[1] = max(u[1], max(abs(p - q) for p, q in zip(x[9:], y[9:])))
        if "show" in sys.argv and org and n % max(1, N//12) == 1: print(n, hex(org[0][0]), [round(v, 3) for v in org[0][1]], [round(v, 3) for v in mine[0][1]])
    print(kind, "city", city, "frames", N, "parts drawn by the original", n_seen, "frames with other parts", missing, "horns", horn, "max difference {part: (axes, position)}", {hex(k): (round(a, 5), round(b, 3)) for k, (a, b) in w.items()})
