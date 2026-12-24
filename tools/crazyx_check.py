"""crazyx_ref.c を元の実行ファイルの関数(Python上のx86エミュレーター)と並べて動かし、毎フレーム比べる。
準備: gcc -std=c99 -O2 -shared -o build/work_cx/tmp/cx.dll -Isrc/dc -Isrc/reference src/reference/crazyx_ref.c src/reference/crazyx_obj.c src/reference/game_ref.c -lm
usage: crazyx_check.py STAGE(1f..2j|all) [RUNS]
1フレーム = 時計 0x578E0 → 客 0x5AB30 と客の物 0x59690 → ステージ 0x69F10。車の状態は台本で与える(物理は動かさない)。
描画・音・人の動きは空。客の動作の終わり(物の +0x98 の 8)は台本が決め、C版へは board_done / alight_done で渡す。"""
import sys, os, ctypes as C, random, math, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_ext as E
F3 = C.c_float * 3; I, FL, U8 = C.c_int, C.c_float, C.c_uint8
class In(C.Structure): _fields_ = [("pos", F3), ("speed", FL), ("velocity", FL), ("yaw", I), ("heading", I), ("roll", I), ("yaw_rate", I), ("wheels_air", U8), ("on_ground", U8), ("air_contact", U8), ("crash", U8), ("other_layer", U8), ("board_done", U8), ("alight_done", U8), ("near_miss", FL)]
class Cfg(C.Structure): _fields_ = [(k, I) for k in ("variant", "difficulty", "time_index", "ext_anim", "driver", "work")] + [("seed", C.c_uint)] + [(k, I) for k in ("board_frames", "alight_frames", "flee_frames", "no_arrow")]
class Stage(C.Structure): _fields_ = [("file", C.c_char_p), ("name", C.c_char_p), ("stage", I), ("time", I), ("need", I), ("axis", I), ("limit", FL), ("why", I), ("start", F3), ("yaw", I)] + [(k, I) for k in ("dest0", "ndest", "cust0", "ncust", "way0", "nway", "rule", "kind", "goal", "city")]
class Game(C.Structure): _fields_ = [("s", C.POINTER(Stage)), ("cfg", Cfg)] + [(k, I) for k in "phase counter clock_mode time drive state elapsed why frames falling count carrying ride combo near_snd end_snd".split()] + [("slot", U8*8)] + [(k, I) for k in "parity boarding cust cstate anim nidx wrong straight".split()] + [("arrow", C.c_uint16), ("pulse", FL)] + [("rest", C.c_char * 1024)]
class Dest(C.Structure): _fields_ = [("c", F3), ("r", FL), ("line", C.c_int16), ("idx", C.c_int16), ("vfirst", C.c_uint16), ("nv", U8), ("id", U8)]
class Out(C.Structure): _fields_ = [(k, I) for k in "state why need left elapsed record frames retry falling".split()] + [("rest", C.c_char * 512)]
L = C.CDLL(os.path.join(E.ROOT, "build", "work_cx", "tmp", "cx.dll")); L.cx_stage.restype = C.POINTER(Stage); L.cx_init.argtypes = [C.c_void_p, I, C.c_void_p]; L.cx_step.argtypes = [C.c_void_p] * 4
IDS = {5: 0x11, 8: 0x1F, 9: 0x22, 11: 0x1E, 13: 0x2D, 15: 0x15, 16: 0x18, 18: 0x1D, 19: 0x12, 20: 0x19, 21: 0xE}
OBJ, BUF, SPL = E.HEAP + 0x20000, E.HEAP + 0x40000, E.HEAP + 0x200000; objs = []; s32 = lambda a: E.sx(E.L4(a), 32)
def h_new(a): p = next(q for q in range(OBJ, OBJ + 0x4000, 0x200) if q not in objs); E.mem[p:p + 0x200] = bytes(0x200); E.S4(p + 0x14, a(2)); objs.append(p); E.r[0] = p; return 8
def h_del(a): objs.remove(a(1)); return 4
def h_gnd(a): E.r[0] = BUF; return 0
def nul(n): return lambda a: n
def setup(st):
    for q in (0x3bf20, 0x3bb90, 0x3b400, 0x2a2d0): E.hooks.pop(q, None)
    E.S4(0x2BA398, IDS[st]); E.S4(0x2ba390, st); E.boot(3); E.S4(0x2ba390, st); E.S4(0x2ba38c, 3); E.S4(0x2ba370, 1); E.S4(0x2ba384, 0); E.S4(0x2c27e4, BUF + 0x400); E.S4(0x2bb290, BUF + 0x800); E.S4(0x2d1ea0, BUF + 0x1000); E.S4(0x2bb2a4, BUF + 0x1800)
    d = open(os.path.join(E.ROOT, "extracted/Media/Spline/SPL_CX.bin"), "rb").read(); E.mem[SPL + 0x2000:SPL + 0x2000 + len(d)] = d; E.S4(0x2283e8, SPL); E.S4(0x288934, 0); E.S4(0x288930, 0); E.call(0x3ba40)
    H = {0x88720: h_new, 0x88860: h_del, 0x2a2d0: h_gnd}
    for q, n in ZERO.items(): H[q] = nul(n)
    E.hooks.update(H)
ZERO = {0x5afe0: 0, 0x5b060: 0, 0x5b070: 0, 0x5b090: 0, 0x5b0a0: 0, 0x5b180: 0, 0x7ad50: 4, 0x7ad60: 8, 0x96920: 0, 0x965d0: 0, 0x96a10: 0, 0x96a70: 0, 0x99190: 0, 0x9f6e0: 0, 0x58520: 0, 0x585e0: 0, 0x58710: 0, 0x58790: 0, 0x59180: 0, 0x57b80: 0, 0x53a70: 0, 0x553c0: 0, 0x2e2e0: 0, 0x51590: 0,
        0x54f90: 0, 0x83800: 0, 0x82330: 0, 0x57410: 0, 0x51fae: 0, 0x81c20: 0, 0x819f0: 0, 0x61350: 0, 0x330a0: 0, 0x33250: 0, 0x54bd0: 0, 0x69800: 0, 0x69410: 0, 0x81b70: 0, 0xabcf0: 12, 0x53f90: 0, 0x156d0: 0, 0x156f0: 0, 0x11f60: 0, 0x13000: 0, 0xaa150: 0}
del ZERO[0xaa150]
ZERO.update({0x81970: 0})
def h_buf(n):
    def f(a): E.r[0] = BUF + 0x40; return n
    return f
def script(rnd, s, D, Cu):
    """1試合の台本。毎フレーム車の状態を返す。客の所へ行く→目的地へ行く、を物理なしで繰り返し、わざと条件の境目も通る"""
    k = 0; end = rnd.choice(["clear", "clear", "clear", "fall", "time"]); p = list(s.start); at = rnd.randrange(3, 120)
    while True:
        g = yield p
        if g.state >= 2: continue
        if end == "fall" and g.phase == 1 and g.elapsed > at and s.axis:
            if s.axis == 1: p[0] += rnd.choice([-1, 1]) * 40 if abs(p[0]) < 1 else math.copysign(40, p[0])
            else: p[1] -= 7.3
            continue
        if end == "time" and g.count >= s.need - 1: continue
        if not g.drive or g.phase == 0: continue
        if g.cust < 0: w = [i for i in range(s.ncust) if g.slot[i] < 5]; tgt = Cu[w[0]] if w else p
        else: tgt = D[g.dest_]
        d = [t - q for t, q in zip(tgt, p)]; n = math.sqrt(sum(x*x for x in d)); v = min(n, rnd.uniform(5, 90)); p[:] = [q + x / n * v if n > 1 else q for q, x in zip(p, d)]
def run(k, st, s, rnd, ang):
    del objs[:]; cfg = Cfg(0, 3, 4, 1, 0, 0, 0, 90, 90, 90, 0); g = Game(); assert L.cx_init(C.byref(g), k, C.byref(cfg)) == 0
    E.st.clear(); E.r[1] = 0; E.call(0x57800); E.S4(0x21c878, 0); E.S4(0x21c87c, 0); E.S4(0x2b98ac, 0)
    for a in (0x2c2a74, 0x2c2a54, 0x2c28a4, 0x2c2878, 0x2c2a68, 0x2c2a5c, 0x2ba374): E.S4(a, 0)
    E.S4(0x223570, 0xffffffff); E.mem[OBJ - 0x100:OBJ] = bytes(0x100); E.call(0x5a630); assert s32(0x2c1214) == s.ncust, s32(0x2c1214)
    for i in range(s.ncust): E.S4(0x2bf140 + 24 * i + 4, 0xffffffff)       # 区画の判定は外す(C版と同じく距離だけ)
    assert s32(0x2bb32c) == g.time and s32(0x2bb314) == g.counter, (s32(0x2bb32c), g.time, s32(0x2bb314))
    cu = E.L4(0x2c121c); Cu = [[E.LF(cu + 28 * i + 4 * j) for j in range(3)] for i in range(s.ncust)]; nd = s.ndest; D = [[E.LF(0x2c1244 + 28 * i + 4 + 4 * j) for j in range(3)] for i in range(nd)]
    q = script(rnd, s, D, Cu); g.dest_ = 0; next(q); b = In(); o = (C.c_char * 8192)(); x = Out(); bad = 0; board = alight = 0; seen = set(); f = 0; tail = 0; bdly, adly = rnd.randrange(20, 200), rnd.randrange(60, 120)
    while tail < 190 and f < s.time + 1500:
        f += 1; p = q.send(g); sp = rnd.choice([0, 0, 0, .149, .151, 3.0]); yr = rnd.choice([0, 0, 0, 0x3f, 0x40, -0x40]); gr = rnd.random() < .95; dy = rnd.choice([0, 0, 0, 39, 41]) if g.state < 2 else 0
        for j in range(3): b.pos[j] = E.fr(p[j] + (dy if j == 1 else 0))
        b.speed = sp; b.yaw_rate = yr; b.on_ground = gr
        for j in range(3): E.SF(0x21c8a4 + 4 * j, b.pos[j])
        E.SF(0x21c9a0, sp); E.S2(0x21c9dc, yr & 0xffff); E.S4(0x21cc08, int(gr)); E.S4(0x21c9de, 0); E.S4(0x2ba254, 0)
        # 動作の終わり: 乗車は始まって bdly、降車は adly フレーム後
        board = board + 1 if g.cust >= 0 and g.cstate == 1 else 0; alight = alight + 1 if g.cust >= 0 and g.cstate == 4 else 0; b.board_done = board >= bdly; b.alight_done = alight >= adly
        E.st.clear(); E.r[0] = 0; E.call(0x578e0); E.st.clear(); E.call(0x5ab30)
        for a in list(objs): E.st.clear(); E.S4(a + 0x98, E.L4(a + 0x98) & ~8 | (8 if (b.board_done or b.alight_done) and E.L4(E.L4(a + 0x18)) == 5 else 0)); E.S4(a + 0x20, BUF + 0x2000); E.call(E.L4(a + 0x14), a)
        E.S4(E.HEAP + 0x840, 4); E.st.clear(); E.call(0x69f10); E.S4(E.HEAP + 0x840, 0); L.cx_step(C.byref(g), C.byref(b), o, C.byref(x))
        if g.cust >= 0: g.dest_ = E.mem[cu + 28 * g.cust + 0xd]
        w = [s32(a) for a in (0x2bb310, 0x2bb320, 0x2bb32c, 0x21c878, 0x2c28a4, 0x2c2878, 0x2bf138, 0x2c1224)]; m = [g.phase, g.clock_mode, g.time, g.drive, g.state, g.elapsed, g.count, g.boarding]
        if g.state == 2: w += [s32(0x2c2a68), s32(0x2c2a5c), s32(0x2b98ac) == 7]; m += [g.why, g.frames, bool(g.falling)]
        w += [E.L4(0x2bf140 + 24 * i) for i in range(s.ncust)]; m += list(g.slot[:s.ncust]); seen.add(g.state)
        if g.state >= 2: tail += 1
        if w != m:
            bad += 1
            if bad < 3: print("  DIFF", s.file.decode(), "frame", f, "\n    元 ", w, "\n    C  ", m)
            if bad > 5: break
    if g.state == 3: assert E.call(0x695e0, g.elapsed) == x.record, x.record
    return f, bad, g.state, g.why, g.count, x.record
if __name__ == "__main__":
    want = sys.argv[1]; N = int(sys.argv[2]) if len(sys.argv) > 2 else 6; tot = 0; t0 = time.time()
    for k in range(11):
        s = L.cx_stage(k).contents
        if want not in ("all", s.file.decode()[1:]): continue
        setup(s.stage); E.hooks.update({0x3d150: nul(0), 0x156d0: h_buf(0), 0x156f0: h_buf(0), 0x11f60: h_buf(8), 0x13000: h_buf(16)}); rnd = random.Random(k); R = [run(k, s.stage, s, rnd, 0) for _ in range(N)]
        # 矢印: 0x3bf20 で線の点を求め、0x3d150 が 0x71ff0 へ渡す角度を見る
        del E.hooks[0x3d150]; got = []; E.hooks[0x71ff0] = lambda a: got.append(a(2)) or 0; g = Game(); L.cx_init(C.byref(g), k, None); worst = 0; D = (Dest * 20).in_dll; na = 400; P = BUF + 0x100; ds = 0
        for i in range(na):
            j = rnd.randrange(s.ndest); a = 0x2c1244 + 28 * j; c = [E.LF(a + 4 + 4 * q) for q in range(3)]; t = rnd.random(); p = [E.fr(x + (y - x) * t + rnd.uniform(-300, 300)) for x, y in zip(s.start, c)]; v = Dest(F3(*c), E.LF(a + 0x18), s32(a + 0x10), s32(a + 0x14)); out = F3()
            for q in range(3): E.SF(P + 4 * q, p[q]); E.SF(0x21c8a4 + 4 * q, p[q])
            if s.nway: E.S4(P + 32, 0xffffffff if i & 1 else 0); E.st.clear(); E.call(0x3bf20, P, P + 16, P + 32, P + 36); E.S4(0x21c884, E.L4(P + 32)); E.S4(0x21c888, E.L4(P + 36))
            E.S4(0x2c16e8, 0); E.st.clear(); got.clear(); E.call(0x3d150, a, P + 48); L.cx_arrow_target(C.byref(g), F3(*p), C.byref(v), out); w = int(math.atan2(out[0] - p[0], out[2] - p[2]) * 10430.37806); worst = max(worst, abs(E.sx((got[0] - w) & 0xffff, 16)))
        del E.hooks[0x71ff0]; b = sum(r[1] for r in R); tot += b + (worst > 4)
        print(f"{'OK ' if not b and worst <= 4 else 'NG '} {s.file.decode()} {sum(r[0] for r in R)}フレーム 不一致{b}  成功{sum(r[2] == 3 for r in R)} 時間切れ{sum(r[2:4] == (2, 1) for r in R)} 落下・場外{sum(r[2] == 2 and r[3] > 1 for r in R)}  矢印{na}件 最大差{worst}/65536 ({time.time()-t0:.0f}s)", flush=True)
    print("不一致の合計", tot)
