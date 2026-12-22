"""src/reference/driver_ref.c を元コード(phys_emu.py)の運転手の状態機械 (0x8FA60 の表) と比べる。客の組と車は乱数で動かした同じ値を両方へ渡す。
準備: gcc -std=c99 -O2 -shared -o build/work_detail/drv.dll src/reference/{driver_ref,passenger_ref,passenger_voice}.c -lm
usage: driver_check.py DLL [CASES=200] [SEED=1]"""
import sys, os, math, random, ctypes as C
d = os.path.dirname(os.path.abspath(__file__))
while not os.path.isdir(os.path.join(d, "extracted")): d = os.path.dirname(d)
sys.path.insert(0, os.path.join(d, "tools"))
import io, re
src = open(os.path.join(d, "tools", "passenger_check.py"), encoding="utf-8").read(); ns = {"__name__": "pc", "__file__": os.path.join(d, "tools", "passenger_check.py")}
exec(compile(src[:src.index("STUB, Q, PG")], "passenger_check", "exec"), ns)              # 構造体の定義だけ借りる
S, F, I, U, P, K, World, Group, Car, u8 = [ns[k] for k in "S F I U P K World Group Car u8".split()]
FR = C.CFUNCTYPE(I, P, U)
Man = S("Man", ("motion next", U), ("time speed next_time blend step", F), ("blending done", u8), ("state sub look who", I), ("seen", I*8), ("bye after", U), ("empty", I), ("g", P), ("p_motion p_next", U), ("p_time p_next_time p_blend", F), ("frames", FR), ("user", P), ("voices", u8))
HAND = {1: 0x8d8f0, 2: 0x8d9b0, 3: 0x8da60, 4: 0x8f390, 5: 0x8e3d0, 6: 0x8f3c0, 7: 0x8f3e0, 8: 0x8f400}
OP = dict(BOARD=8, TIP=9, FAREWELL=10, LATE=11, NUDGE=12)
def main():
    lib = C.CDLL(os.path.abspath(sys.argv[1])); cases = int(sys.argv[2]) if len(sys.argv) > 2 else 200; R = random.Random(int(sys.argv[3]) if len(sys.argv) > 3 else 1)
    E = K.emu(0); L4, S4, LF, SF, L2, S2, H, r = E.L4, E.S4, E.LF, E.SF, E.L2, E.S2, E.hooks, E.r; putv = K.putv
    b = open(os.path.join(d, "extracted/Media/fcvdata.bin"), "rb").read(); a = 0x400000
    while any(E.mem[a:a + len(b)]): a += 0x10000
    E.mem[a:a + len(b)] = b; S4(0x2d3740, a)
    for k in (0x95ea0, 0x960f0): H.pop(k, None)
    frames = FR(lambda u, m: int.from_bytes(b[m:m + 4], "little")); STUB = 0x11D0900
    for t in range(122): S4(0x1b4bd8 + 4*t, STUB)
    log = []
    H.update({STUB: lambda a: 0, 0x8ba80: lambda a: (log.append(("HELLO", a(3))), 0)[1], 0x8ad10: lambda a: (log.append("TALK0"), 0)[1], 0x8ad90: lambda a: (log.append("TALK1"), 0)[1], 0xc7a00: lambda a: 0, 0x11090: lambda a: 8, 0x92350: lambda a: 0, 0x95940: lambda a: 0})
    if "hello" in sys.argv:
        E2 = ns["Event"]; rng = [77]; pend = {}; L = []; tab = [None]; H.pop(0x8ba80); miss = 0; tot = 0
        def rnd(a): rng[0] = (rng[0]*0x41C64E6D + 0x3039) & 0xffffffff; r[0] = (rng[0] >> 16) & 0x7fff; return 0
        def put(a): pend[a(1)] = (a(2), a(3), a(4)); return 0
        def flush(a):
            e = [(i, *pend[i]) for i in range(a(1))]; t = 0
            for i in range(len(e) - 1):
                for j in range(i + 1, len(e)):
                    if e[i][2] > e[j][2]: e[i], e[j] = e[j], e[i]
            for i, id, dl, at in e:
                if dl != t: L.append((15 - 13, 0, dl - t, 0)); t = dl
                if id and id != 0xffffffff: L.append((5, i, id, a(2)))
            return 0
        H.update({0x99150: rnd, 0x82360: lambda a: (L.append((0, 0, a(1), 0)), 0)[1], 0x826f0: lambda a: (L.append((3, 0, a(1), 0)), 0)[1], 0x8ab30: lambda a: (L.append((1, 0, 0, 0)), 0)[1], 0x82820: put, 0x82870: flush})
        for case in range(cases):
            w = World(); g = Group(); m = Man(); lib.drInit(C.byref(m), frames, None); w.driver = R.randrange(12); S2(0x2d34d0, w.driver + 1); n = R.choice([1, 2, 3, 4]); g.count = g.first = n; PG, PP = 0x11D1000, 0x11D4000; ty = R.randrange(45, 107); up = [R.random() < .5 for _ in range(4)]; fo = R.random() < .5
            for i in range(4): g.who[i] = i; g.p[i].type = ty; g.p[i].fl = 0x2000*up[i]; S4(PG + 4*i, PP + 0x200*i); S2(PP + 0x200*i + 0x10, ty); S4(PP + 0x200*i + 0x104, g.p[i].fl); S4(PP + 0x200*i + 0xac, PG)
            ang = sum(up[:n]) > n//2; g.state = 3; g.result = 1; g.fl = 0x100*fo; S4(PG + 0x20, n); S4(PG + 0x24, n); S4(PG + 0x28, 3); S4(PG + 0x30, 1); S4(PG + 0x78, 0x100*fo | 4*ang); w.aboard = C.addressof(g); S4(0x2d3548, PG); S4(0x2d3540, 4); S4(0x2d3544, 0); m.state = 4; m.sub = 0; w.rng = rng[0] = R.randrange(1 << 32)
            L.clear(); E.st.clear(); E.call(0x8f390); eye = (F*3)(); lib.drStep(C.byref(m), C.byref(w), 0, 1, eye); ev = [(e.op, e.slot, e.id, e.special if e.op == 5 else 0) for e in w.ev[:w.nev]]; tot += 1
            L2_ = [(o, s_, i_ & 0xffffffff, x & 1) for o, s_, i_, x in L]
            if ev != L2_ or w.rng != rng[0]: miss += 1; print(case, ty, n, fo, ang, ev, L2_) if miss < 4 else 0
        print("あいさつ", tot, "組、外れ", miss); return
    BYE = [int(x, 16) for x in "3E2A0 3EA14 3F1D8 3F8AC 3FF94 408D4 43930 4420C 461DC 46AA4 3A348 45694 136AB4".split()]
    PG, PP = 0x11D1000, 0x11D4000; n = 0; bad = {}; seen = set(); worst = {}
    def cmp(name, x, y, tol, info):
        nonlocal n; n += 1; e = abs(x - y); worst[name] = max(worst.get(name, 0), e if e == e else 1e30)
        if not e <= tol: bad.setdefault(name, []).append((x, y, info))
    for case in range(cases):
        w = World(); g = Group(); m = Man(); lib.drInit(C.byref(m), frames, None); m.voices = 0; w.driver = R.randrange(12); S4(0x2ba380, w.driver); S4(0x2ba388, 0); S2(0x2d34d0, w.driver + 1); S2(0x2d34d2, 0)
        E.mem[0x2d34c0:0x2d3500] = bytes(64); S4(0x2d3540, 1); S4(0x2d3544, 1); SF(0x2d34c4, 20.); S4(0x2d3548, 0); S4(0x2d3550, 0); S4(0x2d3554, 0)
        yaw = R.uniform(-3.2, 3.2); cy, sy = math.cos(yaw), math.sin(yaw); pos = [R.uniform(-500, 500), 10., R.uniform(-500, 500)]; steer = 0.; cnt = R.choice([1, 1, 2, 3, 4]); g.count = g.first = cnt
        run = R.choice(["board", "board", "bye", "tip", "late", "nudge", "wave", "mix"]); st = 0; tm = 0; boardt = R.randrange(20, 200); gear = 1; v = 0.; eye = (F*3)(pos[0] + R.uniform(-80, 80), 30, pos[2] + R.uniform(-80, 80)); putv(0x21a1a0, eye[:])
        PX = [[pos[0] + R.uniform(-90, 90), 0., pos[2] + R.uniform(-90, 90)] for _ in range(4)]; have = False
        for f in range(R.choice([260, 500])):
            steer = max(-5000, min(5000, steer + R.uniform(-600, 600))); 
            if R.random() < .01: gear ^= 1
            v = max(-3, min(8, v + R.uniform(-.4, .4))) if run in ("mix", "wave") else 0.; yaw += R.uniform(-.01, .01) if run == "mix" else 0; cy, sy = math.cos(yaw), math.sin(yaw)
            car = [cy, 0, -sy, 0, 1, 0, sy, 0, cy, *pos]; w.car.m[:] = car; w.car.pos[:] = pos; w.car.speed = v
            for i in range(4): putv(0x21c8f0 + 16*i, car[3*i:3*i + 3])
            putv(0x21c8a4, pos); S4(0x21c958, int(steer) & 0xffffffff); S4(0x21c964, gear); SF(0x21c9a0, v)
            # 出来事
            w.nev = 0; op = None
            if f == 10: op = dict(board="BOARD", bye="FAREWELL", tip="TIP", late="LATE", nudge="NUDGE", wave="WAVE").get(run)
            if run == "mix" and R.random() < .02: op = R.choice(["FAREWELL", "TIP", "NUDGE", "LATE", "WAVE"])
            if op == "BOARD":
                have = True; g.state = 2; g.result = 1; g.fl = 0; w.aboard = C.addressof(g); S4(PG + 0x28, 2); S4(PG + 0x30, 1); S4(PG + 0x78, 0); S4(PG + 0x20, cnt); S4(PG + 0x24, cnt); tm = 0
                for i in range(4): g.who[i] = i; g.p[i].type = 61; g.p[i].sub = 0; g.p[i].fl = R.choice([0, 0x4000]); S4(PG + 4*i, PP + 0x200*i); S4(PP + 0x200*i + 0xac, PG); S2(PP + 0x200*i + 0x10, 61); S4(PP + 0x200*i + 0x104, g.p[i].fl)
                E.st.clear(); S4(0x1a7f68 + 36*0, 1); E.call(0x8d590, PG)
            elif op == "FAREWELL": x, y, z = R.choice(BYE), R.choice(BYE + [0xffffffff]*6), R.randrange(3); E.st.clear(); E.call(0x8d6b0, x, y, z); w.ev[0].id = x; w.ev[0].id2 = y; w.ev[0].slot = z
            elif op == "TIP": E.st.clear(); E.call(0x8d690)
            elif op == "LATE": E.st.clear(); E.call(0x8d750)
            elif op == "NUDGE": x = R.randrange(2); E.st.clear(); E.call(0x8d7c0, x); w.ev[0].slot = x
            elif op == "WAVE" and m.state < 3: E.st.clear(); E.call(0x8d780, 0); m.empty = 105
            if op in OP: w.ev[0].op = OP[op]; w.nev = 1
            if have:
                tm += 1
                if g.state == 2 and tm > 1: g.state = 3
                for i in range(4):
                    q = g.p[i]; tgt = [pos[0] + 12*cy, 0, pos[2] - 12*sy]; q.sub = 1 if tm < boardt + 9*i else 2 if tm < boardt + 9*i + 10 else 4 if tm < boardt + 9*i + 60 else 5
                    if q.sub < 4: PX[i] = [PX[i][j] + (tgt[j] - PX[i][j])*.03 for j in range(3)]; q.m[9:12] = PX[i]
                    else: q.m[9:12] = [R.uniform(-3, 3), 0, -9]
                    putv(PP + 0x200*i + 0x70, q.m[9:12]); S2(PP + 0x200*i + 0x80, q.sub)
                if tm > boardt + 9*cnt + 70: g.state = 5
                S4(PG + 0x28, g.state)
            k0 = (L4(0x2d3540), L4(0x2d3544)); E.st.clear(); t0 = L4(0x2d34c0); pre = [L4(0x2d3540)]; E.call(HAND[L4(0x2d3540)], *([] )); lib.drStep(C.byref(m), C.byref(w), int(steer), gear, eye); info = (case, run, f, k0, cnt); seen.add(k0)
            cmp("state", m.state, L4(0x2d3540), 0, info); cmp("sub", m.sub, L4(0x2d3544), 0, info); fl = L4(0x2d34f4); cmp("blending", m.blending, fl >> 2 & 1, 0, info); cmp("done", m.done, fl >> 3 & 1, 0, info)
            cmp("motion", m.motion, L4(0x2d34c0), 0, info); cmp("time", m.time, LF(0x2d34c4), .02, info); cmp("speed", m.speed, LF(0x2d34c8), 0.0001, info)
            if m.blending: cmp("next", m.next, L4(0x2d34d4), 0, info); cmp("next_time", m.next_time, LF(0x2d34d8), .02, info); cmp("blend", m.blend, LF(0x2d34dc), .002, info)
            if sum(map(len, bad.values())) > 40: break
        if sum(map(len, bad.values())) > 40: break
    print(f"{case + 1} 場面 {n} 比較、(状態,sub) {len(seen)} 種 {sorted(seen)}"); print("最大差", {k: round(v, 5) for k, v in worst.items()}); print("外れ", {k: (len(v), v[:3]) for k, v in bad.items()} or 0)
main()
