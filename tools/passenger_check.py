"""src/reference/passenger_ref.c, passenger_voice.c を元コード(phys_emu.py)と比べる。モーションは本物の fcvdata*.bin を両方が使う。地面と壁は両方とも元コード。
準備: gcc -std=c99 -O2 -DPG_EXACT -shared -o build/work_pass/pass.dll src/reference/passenger_ref.c src/reference/passenger_voice.c -lm
usage: passenger_check.py DLL ac|lv|sa [RIDES=6] [SEED=1] [-v]
1回 = 路上に置く → 車が近付く → 乗る → 走る(ぶつかる、後退、チップ) → 人数分の目的地で降りる。SEED ごとに種別、人数、評価、時間切れが変わる。"""
import sys, os, math, random, struct, time, ctypes as C
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import peds_check as K
from peds_check import S, F, I, U, P, V, GF, Stat
u8, i16 = C.c_uint8, C.c_int16
Pose = S("Pose", ("motion next", U), ("time next_time blend", F), ("root", F*12), ("off", F*3), ("rot", I*3), ("type", i16), ("in_car shown", u8))
Person = S("Person", ("motion next", U), ("time speed next_time blend step", F), ("loop blending done wrap to_hip", u8), ("m", F*12), ("type sub index seat new_seat danger tip tip_combo", i16), ("hip n", F*3), ("walk", F), ("sway sway_v", F*3), ("rot rot_v", I*3),
           ("go after", U), ("prop sound prop_t", I), ("home", F*3), ("count delay", I), ("fl", U), ("pose", Pose))
Group = S("Group", ("p", Person*4), ("who", u8*4), ("count first state next result dest timer scare", I), ("fl", U), ("drop", F*3), ("done", u8))
Car = S("Car", ("m", F*12), ("pos foot", F*3), ("yaw", I), ("speed", F), ("hit", U), ("ride slow", I), ("reverse playing driver_talks pass_talks", u8))
Event = S("Event", ("op slot seat special", u8), ("id id2", U), ("at", P)); Pend = S("Pend", ("id", U), ("delay", I), ("at", P), ("seat is3d", u8))
RF = C.CFUNCTYPE(C.c_int, P, C.POINTER(F), C.POINTER(F))
World = S("World", ("ride city driver", I), ("rng", U), ("ground", GF), ("ray", RF), ("user", P), ("seat", F*18), ("car", Car), ("q dv dd", F*3), ("path", F*105), ("started scare", I), ("hit", U), ("aboard", P), ("pend", Pend*4), ("special", I), ("ev", Event*48), ("nev lost", I))
SEAT = [0, -9.978, -1.138]; SX = [0, -5, 5, -4, -3, 3]
OP = "STOP WAIT DELAY DRIVER PASS PASS3D WORLD SOUND BOARD TIP FAREWELL LATE NUDGE ALONE PROP".split()
STUB, Q, PG, DESC = 0x11D0900, 0x11D2000, 0x11D1000, 0x11D1100
def main():
    dll, cname, rides, seed = sys.argv[1], sys.argv[2], int(sys.argv[3]) if len(sys.argv) > 3 else 6, int(sys.argv[4]) if len(sys.argv) > 4 else 1; verb = "-v" in sys.argv; city = "ac lv sa".split().index(cname); t0 = time.time()
    E = K.emu(city); L4, S4, LF, SF, L2, S2, H, r = E.L4, E.S4, E.LF, E.SF, E.L2, E.S2, E.hooks, E.r; order = K.order; putv, vec = K.putv, K.vec
    lib = C.CDLL(os.path.abspath(dll)); w = World(); assert lib.pgFrames(0, 0x8D1C) == 2
    d = open(os.path.join(E.ROOT, "extracted/Media/fcvdata.bin"), "rb").read(); d2 = open(os.path.join(E.ROOT, f"extracted/Media/fcvdata{cname}.bin"), "rb").read(); need = 0x246000 + len(d2)
    a = 0x400000
    while any(E.mem[a:a + need]): a += 0x10000
    FC = a; E.mem[FC:FC + len(d)] = d; E.mem[FC + 0x246000:FC + need] = d2; S4(0x2d3740, FC)
    for k in (0x95ea0, 0x960f0): H.pop(k, None)
    rng = [seed]; LOG = []; ring = [0]; talk = [0, 0]; hooked = []
    def rnd(a): rng[0] = (rng[0]*0x41C64E6D + 0x3039) & 0xffffffff; r[0] = (rng[0] >> 16) & 0x7fff; return 0
    H.update({x: rnd for x in (0xe581f, 0x50120, 0x965e0, 0x99150)})
    for t in range(122): S4(0x1b4bd8 + 4*t, STUB)
    BUF = 0x11D3000; S4(0x2c9784, Q); S4(Q + 0x144, BUF); S4(Q + 0x14c, 0)
    def drain():
        while ring[0] != L4(Q + 0x14c): e = BUF + 64*ring[0]; LOG.append(("WAIT",)) if E.L1(e + 4) == 4 else LOG.append(("DELAY?",)); E.S1(e + 4, 0); ring[0] = (ring[0] + 1) & 63
    def log(*x): drain(); LOG.append(x)
    pend = [[0, 0, 0, 0, 0] for _ in range(4)]
    def flush(n):
        e = pend[:n]; t = 0
        for i in range(n - 1):
            for j in range(i + 1, n):
                if e[i][1] > e[j][1]: e[i], e[j] = e[j], e[i]
        pend[:n] = e
        for i, (id, dl, seat, d3, at) in enumerate(e):
            if dl != t: log("DELAY", dl - t); t = dl
            if id and id != 0xffffffff: log("PASS3D" if d3 else "PASS", i, id, seat)
    def h827b0(a): drain(); pend[a(1)] = [a(2), a(3), a(4), a(5) & 1, 0]; return 0
    def h82820(a): drain(); pend[a(1)] = [a(2), a(3), 0, 1, a(4)]; return 0
    def h82870(a): drain(); flush(a(1)); return 0
    def simple(name, n, *k):
        def f(a): log(name, *[a(j) for j in k]); return 0
        return f
    def stub(a):                                                             # 人物の図形: 腰の節点だけ作る
        t = HEAD = L4(0x2bb300); m = t + ((L4(t + 0x840) + 1) << 6); c = [LF(0x2d3610 + 4*j) for j in range(3)]; g = [E.sx(L4(0x2d3610 + 4*j), 32)*math.pi/32768 for j in range(3, 6)]
        cx, sx, cy, sy, cz, sz = [f(q) for q in g for f in (math.cos, math.sin)]
        R = [[cy*cz, cy*sz, -sy], [sx*sy*cz - cx*sz, sx*sy*sz + cx*cz, sx*cy], [cx*sy*cz + sx*sz, cx*sy*sz - sx*cz, cx*cy], c]; M = [[LF(m + 16*i + 4*j) for j in range(3)] for i in range(4)]
        for i in range(4):
            for j in range(3): SF(0x2d3790 + 16*i + 4*j, sum(R[i][q]*M[q][j] for q in range(3)) + (M[3][j] if i == 3 else 0))
        return 0
    def lod(a): r[0] = 0x11D0A00; return 4
    def st60(a): E.st.append(60.0); return 0
    def speaking(a): r[0] = talk[1]; return 0
    def gone(a): S4(0x2d3548, 0); log("ALONE"); return 0
    def bump(a): rnd(a); k = a(1); return 0
    SF(0x11D0A08, 0.0)
    def snd(a): log("SOUND", a(1)); return 8
    H.update({STUB: stub, 0xa5480: lod, 0x15710: st60, 0xa5640: lambda a: 8, 0xa76b0: lambda a: 8, 0xa75e0: lambda a: 4, 0x11090: snd, 0x826f0: simple("DRIVER", 1, 1), 0x827b0: h827b0, 0x82820: h82820, 0x82870: h82870, 0x82b60: h82870, 0x82360: simple("STOP", 1, 1),
        0x82440: speaking, 0x82480: simple("WORLD", 3, 1), 0x8d6b0: simple("FAREWELL", 3, 1, 2, 3), 0x8d690: simple("TIP", 0), 0x8d750: simple("LATE", 0), 0x8d7c0: simple("NUDGE", 1, 1), 0x8d730: gone, 0x98290: lambda a: 0, 0x911b0: lambda a: 0, 0x91220: lambda a: 0, 0x91270: lambda a: 0, 0x5b060: lambda a: 0})
    pool = [0x11D8000]
    def calloc(a): n = (a(1)*a(2) + 15) & ~15; pool[0] = 0x11D8000 if pool[0] + n > 0x11DF000 else pool[0]; r[0] = pool[0]; E.mem[r[0]:r[0] + n] = bytes(n); pool[0] += n; return 0
    H[0xe61dc] = calloc; H[0xe5af9] = lambda a: 0
    H[0x5bea0] = H[0x5bf20] = lambda a: 4
    H[0x5bfa0] = H[0x5be40] = lambda a: 0
    def acos(a): E.st.append(math.acos(max(-1., min(1., E.st.pop())))); return 0      # 元は範囲外が NaN → 0。1を超えた時は同じ、-1未満だけ違う(C版は半回転とする)
    H[0xe5bb4] = acos
    def ray(u, p, q):
        a = 0x11D0040; keep = list(r); st = list(E.st); putv(a, p[:3]); putv(a + 16, q[:3]); E.st.clear(); E.call(0x2a7d0, a, a + 16, 0); v = L4(r[0] + 0x1c) != 0xffffffff; r[:] = keep; E.st.clear(); E.st.extend(st); return int(v)
    gcb, rcb = GF(K.g_emu), RF(ray); seats = (F*18)(*[x for k in range(6) for x in (SX[k], SEAT[1], SEAT[2] if k != 3 else SEAT[2])])
    for k in range(6): putv(0x2d48b0 + 12*k, [LF(0x2d48b0 + 12*k + 4*j) for j in range(3)])
    S4(0x2ba380, 0); S2(0x2d34d0, seed % 12 + 1); S4(0x2bb300, L4(0x2bb300)); E.st.clear(); E.call(0x96850)
    if LF(0x2d48b0 + 12) == 0: raise SystemExit("座席表 2D48B0 が空: %s" % [LF(0x2d48b0 + 4*j) for j in range(18)])
    seats = (F*18)(*[LF(0x2d48b0 + 4*j) for j in range(18)])
    lib.pgInit(C.byref(w), city, seed % 12, U(seed), seats, gcb, rcb, None)
    R = random.Random(seed); s = Stat(); _, cam = K.buf(cname + ".cam"); path = [struct.unpack_from("<3f", cam, 12*i) for i in range(len(cam)//12)]
    G = [Group() for _ in range(2)]; seen = {}; first = [None]; types = set(); nframe = [0]; nfall = [0]
    def ongr(p):
        y, n = (F*1)(), (V*1)(); at = K.g_emu(None, [V(p[0], p[1] + 3, p[2])], 18., y, n); return (p[0], y[0], p[2]) if at != -1 else p
    def person(k): return L4(PG + 4*k)
    def feed(c):
        for i in range(4): putv(0x21c8f0 + 16*i, c.m[3*i:3*i + 3]); SF(0x21c8f0 + 16*i + 12, i == 3)
        putv(0x21c8a4, c.pos[:]); S4(0x21c8b4, c.yaw); SF(0x21c9a0, c.speed); S4(0x21c840, c.hit); S4(0x2bb364, c.ride); S4(0x2bb36c, c.slow); S4(0x2bb320, c.playing); S4(0x2d3540, 2 if c.reverse else 0)
        for i in range(4): putv(0x21c9e4 + 0x84*i + 0x5c, c.foot[:])
    def cmp(g, info):
        for n, off in (("count", 0x20), ("state", 0x28), ("timer", 0x70)): s.f(n, getattr(g, n), E.sx(L4(PG + off), 32), 0, info)
        s.f("done", (g.fl >> 3) & 1, (L4(PG + 0x78) >> 3) & 1, 0, info); s.f("late", g.fl & 0x120, L4(PG + 0x78) & 0x120, 0, info)
        for k in range(g.first):
            q = g.p[g.who[k]]; a = person(k); i2 = info + (k,); seen.setdefault((g.state, q.sub, bool(q.fl & 0x200)), 0); seen[g.state, q.sub, bool(q.fl & 0x200)] += 1
            for n, off in (("sub", 0x80), ("index", 0x82), ("seat", 0x84)): s.f(n, getattr(q, n), E.sx(L2(a + off), 16), 0, i2)
            s.f("motion", q.motion, L4(a), 0, i2); s.f("time", q.time, LF(a + 4), .02, i2); s.f("next", q.next if q.blending else 0, L4(a + 0x14) if L4(a + 0x34) & 4 else 0, 0, i2); s.f("blend", q.blend if q.blending else 0, LF(a + 0x1c) if q.blending else 0, .002, i2)
            s.f("flags", q.fl & 0x1E3FD & ~2, L4(a + 0x104) & 0x1E3FD & ~2, 0, i2)
            if g.state in (1, 2, 3): s.f("danger", q.danger, E.sx(L2(a + 0xa4), 16), 0, i2)
            for i in range(3): [s.f("axis", q.m[3*i + j], LF(a + 0x40 + 16*i + 4*j), .004, i2) for j in range(3)]
            for j in range(3): s.f("pos", q.m[9 + j], LF(a + 0x70 + 4*j), .05, i2)
            if q.fl & 0x40: [s.f("sway", q.sway[j], LF(a + 0xb0 + 4*j), .01, i2) for j in range(2)]; [s.f("swayrot", q.rot[j], E.sx(L4(a + 0xc8 + 8*j), 32), 3, i2) for j in range(3)]
        s.f("rng", w.rng, rng[0], 0, info)
    def frame(g, c, info, dest, before=None):
        nframe[0] += 1; feed(c); LOG.clear(); E.st.clear(); lib.pgFrame(C.byref(w), C.byref(c)); 
        E.call(0x8cc30); E.st.clear(); E.call(0x8d0a0); k = E.sx(r[0], 32); s.f("scare", w.scare, k, 0, info)
        for i in range(35): [s.f("path", w.path[3*i + j], LF(0x2d3310 + 12*i + 4*j), .05, info) for j in range(3)]
        S4(0x2d354c, k)
        if k >= 0 and w.aboard: S4(0x2c975c, 0); E.st.clear(); E.call(0x99150)                         # 8AB80 の選び方だけは比べない
        if dest is not None: E.st.clear(); E.call(0x98a00, eax=dest); S4(0x2d48f8, r[0])
        if before: before()
        S4(0x20bdd0 + 0, L4(0x20bdd0)); E.st.clear(); E.call(0x9f6e0, PG); lib.pgStep(C.byref(w), C.byref(g)); drain(); ev = []
        for i in range(w.nev):
            e = w.ev[i]; n = OP[e.op]
            if n == "BOARD" or n == "ALONE" and g.state == 11 or n == "DRIVER" and k >= 0 and i == 0 and w.aboard: continue
            ev.append((n, e.id) if n in ("STOP", "DELAY", "DRIVER", "WORLD", "SOUND") else (n, e.slot, e.id, e.seat) if n.startswith("PASS") else (n, e.id, e.id2, e.slot) if n == "FAREWELL" else (n, e.slot) if n == "NUDGE" else (n,))
        a, b = [x for x in ev if x[0] != "SOUND"], [x for x in LOG if x[0] != "SOUND"]; s.f("voices", int(a == b), 1, 0, info + (a, b)); a, b = [x for x in ev if x[0] == "SOUND"], [x for x in LOG if x[0] == "SOUND"]
        if b or a: s.f("sounds", int(a == b), 1, 0, info + (a, b))
        cmp(g, info)
    for ride in range(rides):
        # 道の上の、まっすぐで長い所
        while True:
            k = R.randrange(60, len(path) - 400); p = path[k]
            if all(math.dist(path[j], path[j + 1]) < 60 for j in range(k - 40, k + 160)): break
        n = R.choice([1, 1, 2, 3, 4]); T = {0: (61, 64, 66, 72, 77, 79, 80, 83, 85, 89, 93, 96, 98, 101, 102), 1: (60, 65, 68, 69, 73, 74, 75, 78, 81, 88, 91, 92, 94, 95, 104, 105), 2: (62, 63, 67, 70, 71, 76, 82, 84, 86, 87, 90, 97, 99, 100, 103)}[city]
        ty = R.choice(T) if n > 1 or R.random() < .5 else R.choice([*range(45, 60), 106]); types.add((ty, n)); q = path[k + 1]; h = math.atan2(q[0] - p[0], q[2] - p[2]); at = ongr((p[0] + 18*math.cos(h), p[1], p[2] - 18*math.sin(h)))
        slow0 = R.choice([600, 630, 660, 900]); flee = R.random() < .35; g = G[0]; C.memset(C.byref(g), 0, C.sizeof(g)); E.mem[PG:PG + 0x80] = bytes(0x80); E.mem[0x2d4b60:0x2d6f60] = bytes(0x2400)
        putv(DESC + 0x20, at); S4(DESC, ty); S4(DESC + 4, n); S4(DESC + 8, DESC + 0x20); SF(DESC + 12, -1.0); S4(DESC + 0x10, 1); w.rng = rng[0]; w.aboard = None; S4(0x2d3548, 0)
        E.st.clear(); E.call(0x99190, PG, DESC); lib.pgPlace(C.byref(w), C.byref(g), ty, n, (F*3)(*at), 1); cmp(g, (ride, "place"))
        ks = k - 30; pos = list(path[ks]); v = 0.; j = ks; f = 0; stage = "come"; wait = 0; left = n; ride_t = slow0 + R.choice([300, 700, 1200]); hit = 0; rev = 0; stop_at = path[k]; yaw = None; dest = R.randrange(lib and [35, 40, 35][city]); tail = 0; w.started = 0
        putv(0x2d3570, pos); putv(0x2d3594, (0, 0, 0)); putv(0x2d35a0, (0, 0, 0)); E.S1(0x2d32f8, 0); putv(0x2d3304, (0, 0, 0)); putv(0x2d3310, pos); S4(0x2d3300, 0); w.dv[:] = (0, 0, 0); w.dd[:] = (0, 0, 0)
        speed = R.choice([5, 8, 11]); nxt = None; talk[0] = talk[1] = 0; near = R.random() < .4; ram = R.random() < .5
        while f < 5000:
            before = None; go = 0.
            if stage == "come":
                left_d = math.dist(pos, stop_at); go = min(speed, max(.6, left_d/14)) if not (ram and j <= k + 4) else speed
                if (left_d < 6 and not ram) or (ram and j > k + 6): stage = "still"; wait = R.choice([5, 60, 200])
            elif stage == "still":
                wait -= 1
                if wait <= 0 and not any(6 <= g.p[i].sub <= 8 for i in range(g.first)) and g.state == 1:
                    stage = "board"; lib.pgBoard(C.byref(w), C.byref(g), dest)
                    def before(): S4(PG + 0x2c, 2); S4(PG + 0x78, L4(PG + 0x78) | 1); S2(PG + 0x32, dest); E.st.clear(); E.call(0x8d590, PG); S4(0x2d3540, 0)
                    tail = 0
            elif stage == "board":
                if g.done: stage = "ride"; wait = R.choice([200, 500, 900]) if g.count == n else R.choice([120, 300]); ride_t += 0
            elif stage == "ride":
                go = speed*(-.4 if rev else 1); wait -= 1; ride_t -= 1
                if R.random() < .01: hit = R.choice([0x2, 0x100, 0x1000000, 0x8000000, 0x80000000])
                if R.random() < .004: rev = R.choice([40, 90])
                if R.random() < .012:
                    a, b = R.randrange(4), R.choice([1, 2, 3, 5, 10]); lib.pgTip(C.byref(w), a, b); E.st.clear(); E.call(0x96ad0, a, b)
                if flee and ride_t <= 0 and wait <= 0: stage = "flee"; lib.pgFlee(C.byref(w), C.byref(g)); S4(PG + 0x78, L4(PG + 0x78) | 0x10); w.aboard = w.aboard
                elif not flee and wait <= 0 and abs(v) < 20 and g.state in (7, 11): stage = "stop"
            elif stage == "stop":
                if abs(v) < .01:
                    res = R.randrange(3); stage = "out"; dest = R.randrange([35, 40, 35][city]); lib.pgAlight(C.byref(w), C.byref(g), res, dest, -1); E.st.clear(); E.call(0x96a70, PG, res, dest); ride_t = max(ride_t, slow0 + 400) if R.random() < .7 else ride_t
            elif stage == "out":
                if g.done and g.state in (7, 11, 12):
                    left -= 1; stage = "ride" if g.count else "walk"; wait = R.choice([120, 300]); tail = 0
            elif stage == "flee":
                ride_t = min(ride_t, 0); ride_t -= 1
                if g.done: break
            elif stage == "walk":
                tail += 1
                if tail > 340: break
            v += max(-.6, min(.3, go - v)); u = abs(v) if stage != "ride" or not rev else 0; rev = max(0, rev - 1)
            if v > 0:
                m = v
                while m > 0:
                    dd = math.dist(pos, path[j + 1])
                    if dd <= m: m -= dd; j += 1; pos = list(path[j])
                    else: pos = [x + (y - x)*m/dd for x, y in zip(pos, path[j + 1])]; m = 0
                    if j + 3 >= len(path): j = 60; pos = list(path[j])
            hh = math.atan2(path[j + 1][0] - pos[0], path[j + 1][2] - pos[2]) if math.dist(path[j + 1], pos) > 1 else math.atan2(path[j + 2][0] - path[j + 1][0], path[j + 2][2] - path[j + 1][2]); hh = int(hh*32768/math.pi) & 0xffff
            yaw = hh if yaw is None else (yaw + max(-600, min(600, ((hh - yaw + 0x8000) & 0xffff) - 0x8000))) & 0xffff; y = yaw*math.pi/32768; gy = ongr(pos)[1]; jolt = R.uniform(-1.5, 1.5) if hit else 0
            c = Car(); c.m[:] = [math.cos(y), 0, -math.sin(y), 0, 1, 0, math.sin(y), 0, math.cos(y), pos[0], gy + 11, pos[2]]; c.pos[:] = [pos[0], gy + 11, pos[2]]; c.foot[:] = [pos[0] + jolt*math.sin(y)*4, gy, pos[2] + jolt*math.cos(y)*4]; c.yaw = yaw; c.speed = v; c.hit = hit; hit = 0
            c.ride = ride_t; c.slow = slow0; c.playing = 1; c.reverse = rev > 0 and stage == "ride"; talk[1] = c.pass_talks = int(R.random() < .3); c.driver_talks = 1
            if not f: putv(0x2d3570, c.foot[:]); w.hit = 0
            frame(g, c, (ride, f, stage, ty, n), dest, before); f += 1
        if verb: print(f"  {ride}: 種別 {ty} {n}人 {stage} {f}フレーム、残り {g.count}、外れ {sum(x[1] for x in s.d.values())}", flush=True)
    print(f"{cname} 客: {rides} 回 {nframe[0]} フレーム、(状態,sub,離れた後) {len(seen)} 種 {sorted(seen)}、種別と人数 {len(types)}、{time.time()-t0:.0f} 秒"); s.show()
main()
