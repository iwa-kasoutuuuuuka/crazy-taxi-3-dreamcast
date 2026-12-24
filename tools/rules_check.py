"""元コード(phys_emu.py)と比べる: テニスコートの 2 人組 0x8A620 0x8A9C0 と pairsStep、矢印の指し方の切り替え 0x3D150 と game_step の矢印、待つ客の上の輪 0x97C00 0x97CA0。
準備: gcc -std=c99 -O2 -shared -Isrc/dc -Isrc/reference -o rules.dll src/reference/peds_ref.c tools/rules_check.c -lm(rules_check.c が game_ref.c を読み込む)
usage: rules_check.py DLL        0 = 全部一致"""
import sys, os, random, ctypes as C
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_ext, phys_emu as E
lib = C.CDLL(os.path.abspath(sys.argv[1])); F, I, U = C.c_float, C.c_int32, C.c_uint32; bad = 0
def fv(a, n=3): return [E.LF(a + 4*k) for k in range(n)]
# ---- 2 人組
class Pair(C.Structure): _fields_ = [("t", I), ("phase", I), ("motion", U*2)]
class Draw(C.Structure): _fields_ = [("m", F*12), ("type", I), ("motion", U), ("time", F), ("chunk", C.c_uint16), ("flags", C.c_uint8), ("slope", F*3)]
SEEN = C.CFUNCTYPE(C.c_int, C.POINTER(F), F); log = []; view = [1]; asked = [0]
def at(a): log.append([fv(a(2)), 0]); return 8
def turn(a): log[-1][1] = a(2); return 8
def motion(a): log[-1] += [a(1), E.up("<f", E.pk("<I", a(2)))[0]]
def figure(a): log[-1].append(a(1))
def push(a): E.S4(E.HEAP + 0x840, E.L4(E.HEAP + 0x840) + 1); return 4      # 出す側は呼ぶ所に展開されている
def seen(a): asked[0] += 1; E.r[0] = view[0]; return 8
E.hooks.update({0x16700: at, 0x121e0: turn, 0x92350: motion, 0x92390: figure, 0x14d50: push, 0xa75e0: lambda a: 4, 0xa7b10: seen})
E.S4(0x2bb300, E.HEAP); E.S4(E.HEAP + 0x840, 0); E.call(0x8a620); p = (Pair*8)(); lib.pairsInit(p); R = random.Random(3); n = jumps = back = 0
lib.pairsVisible.argtypes = [C.POINTER(Pair*8), C.POINTER(F*3), F, C.POINTER(Draw*16), I]; cb = SEEN(lambda c, r: view[0]); out = (Draw*16)(); x, z = -8800., 1000.
for f in range(20000):
    if f % 300 == 0: goal = R.uniform(-8800, -7900), R.uniform(900, 1850); view[0] = R.random() < .5
    v = (goal[0] - x)*.02, 0., (goal[1] - z)*.02; x += v[0]; z += v[2]; pos = (x, 935., z); was = [q.phase for q in p]
    for k in range(3): E.SF(0x21c8a4 + 4*k, pos[k]); E.SF(0x21c940 + 4*k, v[k])
    k = lib.pairsVisible(C.byref(p), C.byref((F*3)(x, 0, z)), 1e6, C.byref(out), 16); log.clear(); E.st.clear(); E.call(0x8a9c0)      # 元は描いてから進める
    a = [[list(q.m[9:12]), 0x8000 if q.m[0] < 0 else 0, q.motion, q.time, q.type + 25] for q in out[:k]]; n += k
    if a != log: bad += 1; bad < 4 and print("pair", f, a[:2], log[:2])
    lib.pairsStep(p, C.byref((F*3)(*pos)), C.byref((F*3)(*v)), cb); jumps += sum(w >= 0 > q.phase for w, q in zip(was, p)); back += sum(w < 0 <= q.phase for w, q in zip(was, p))
print(f"2人組: {f + 1} フレーム、{n} 人、よけ {jumps}、戻り {back}、不一致 {bad}")
# ---- 矢印
D = E.HEAP + 0x100000; OUT = D + 0x100; mine = 0; err = 0; lib.arrow_set(1, 0)
E.S4(0x2c16e8, 1); E.S2(OUT, 0)
for f in range(3000):                                                                      # 目的地をまっすぐ指す時の式だけ。経路の時の式は tools/dc/game_test.py
    c = [R.uniform(-9000, 9000) for _ in range(6)]; E.S2(0x2ba254, 0)
    for k in range(3): E.SF(0x21c8a4 + 4*k, c[k]); E.SF(D + 4 + 4*k, c[3 + k])
    E.S4(0x21c884, 0); E.S4(0x21c888, 0); E.S4(0x2ba394, f % 3); E.st.clear(); E.call(0x3d150, D, OUT); u = E.L2(OUT)
    mine = lib.arrow_step((F*3)(*c[:3]), (F*3)(*c[3:]), 0)
    e = abs(((u - mine + 0x8000) & 0xffff) - 0x8000); err = max(err, e); bad += e > 4; lib.arrow_set(1, u)
was = E.L4(0x2c16e8); E.S2(0x2ba254, 0x20); E.call(0x3d150, D, OUT); one = E.L4(0x2c16e8); E.call(0x3d150, D, OUT); bad += (was, one, E.L4(0x2c16e8)) != (1, 0, 1)
lib.arrow_set(0, 0); lib.arrow_step((F*3)(), (F*3)(1, 0, 1), 1); bad += lib.arrow_straight() != 1      # 戻す方は tools/regress/scripts/expert.txt
rgb = (F*30).in_dll(lib, "game_arrow_rgb"); bad += any(rgb[k] != E.LF(0x1cbb4c + 4*k) for k in range(30))
print(f"矢印: まっすぐ 3000 件、最大差 {err}、White で {was} -> {one} -> {E.L4(0x2c16e8)}、色 30 個。不一致 {bad}")
# ---- 待つ客の上の輪
class Mark(C.Structure): _fields_ = [("y", F), ("v", F), ("turn", U)]
G = E.HEAP + 0x110000; was = bad; seen_ = []; m = Mark(); lib.game_mark_rgb.restype = U; cam = [0.]
def seven(a): seen_.append(["turn", a(2)]); return 8
E.hooks.update({0xa4480: lambda a: (seen_.append(["rgb", fv(a(1)), fv(a(1) + 16)]), 8)[1], 0x5c3e0: lambda a: 0, 0x11fb0: lambda a: (E.S4(E.HEAP + 0x840, E.L4(E.HEAP + 0x840)), 4)[1], 0x121e0: seven, 0x14d50: push,
    0x156f0: lambda a: ([E.SF(a(1) + 4*k, (cam[0], 0, 0)[k]) for k in range(3)], 0)[1], 0xa75e0: lambda a: 4, 0xa5640: lambda a: (seen_.append(["model", a(1)]), 8)[1], 0xe4bb9: lambda a: 12, 0xa79a0: lambda a: 4,
    0xa44b0: lambda a: 0, 0x5c380: lambda a: 0, 0x16770: lambda a: (seen_.append(["size", E.up("<f", E.pk("<I", a(2)))[0]]), 16)[1]})
E.S4(0x1cbb48, 1); E.S4(0x2bb290, D); SIGN = {1: 0x31, 2: 0x2e, 3: 0x2f, 4: 0x30}
for t in range(400):
    n = t % 4 + 1; k = -1. if n > 1 else R.random(); cam[0] = R.choice((400., 600.)); E.S4(0x21c87c, t // 4 % 2 * 2); E.mem[G:G + 0x90] = bytes(0x90); E.S4(G + 0x20, n); E.S4(G + 0x78, 0x40)
    E.S4(E.HEAP + 0x8f0, E.up("<I", E.pk("<f", k))[0]); E.st.clear(); E.r[0] = G; E.call(0x97c00, E.L4(E.HEAP + 0x8f0), eax=G); lib.game_mark(C.byref(m), 1); c = lib.game_mark_rgb(n, int(k*4) if n == 1 else 0)
    for f in range(200 if t < 8 else 1):
        seen_.clear(); y = E.LF(G + 0x34); ang = E.L4(G + 0x3c); E.st.clear(); E.r[6] = G; E.call(0x97ca0, esi=G)
        rgb = [x for x in seen_ if x[0] == "rgb"][0]; want = [round(x*255) for x in rgb[1]]; mod = [x[1] for x in seen_ if x[0] == "model"]; size = [x[1] for x in seen_ if x[0] == "size"]
        ok = max(abs(q - (c >> s & 255)) for q, s in zip(want, (16, 8, 0))) < 2 and rgb[1] == rgb[2] and abs(y - m.y) < 1e-4 and ang == m.turn and mod == ([0x2d] if cam[0] < 450 else [0x32, 0x32]) + [SIGN[n]] and set(size) == ({.5} if t // 4 % 2 else set())
        if not ok: bad += 1; bad - was < 4 and print("輪", t, f, n, want, hex(c), y, m.y, ang, m.turn, mod, size)
        lib.game_mark(C.byref(m), 0)
print(f"客の輪: 400 件(8 件は 200 ステップ)、不一致 {bad - was}")
sys.exit(bad != 0)
