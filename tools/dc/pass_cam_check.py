"""src/reference/pass_cam.c を元コード(phys_emu.py)の乗り降りのカメラ (0x911B0 0x91220 0x91F20 0x91F40 0x16330) と比べる。街の道の上に車と客を置き、同じ動きを両方へ渡す。
準備: gcc -std=c99 -O2 -shared -o build/work_detail/pcam.dll src/reference/pass_cam.c -lm
usage: pass_cam_check.py DLL ac|lv|sa [CASES=100] [SEED=1]"""
import sys, os, math, random, struct, ctypes as C
d = os.path.dirname(os.path.abspath(__file__))
while not os.path.isdir(os.path.join(d, "extracted")): d = os.path.dirname(d)
sys.path.insert(0, os.path.join(d, "tools"))
src = open(os.path.join(d, "tools", "passenger_check.py"), encoding="utf-8").read(); ns = {"__name__": "pc", "__file__": os.path.join(d, "tools", "passenger_check.py")}
exec(compile(src[:src.index("STUB, Q, PG")], "passenger_check", "exec"), ns)
S, F, I, U, P, K, World, Group, Car, u8, V = [ns[k] for k in "S F I U P K World Group Car u8 V".split()]; GF = K.GF
RAY = C.CFUNCTYPE(C.c_int, P, C.POINTER(F), C.POINTER(F), C.POINTER(F))
View = S("View", ("eye target eye_v target_v eye_goal target_goal", F*3), ("roll roll_goal roll_v", F))
Cam = S("Cam", ("view var step count who", C.c_int), ("g", P), ("v", View), ("eye_k target_k", F*2), ("save_eye save_target", F*3), ("rng", U), ("ray", RAY), ("ground", GF), ("user", P))
def main():
    lib = C.CDLL(os.path.abspath(sys.argv[1])); cn = sys.argv[2]; city = "ac lv sa".split().index(cn); cases = int(sys.argv[3]) if len(sys.argv) > 3 else 100; R = random.Random(int(sys.argv[4]) if len(sys.argv) > 4 else 1)
    E = K.emu(city); L4, S4, LF, SF, S2, H, r = E.L4, E.S4, E.LF, E.SF, E.S2, E.hooks, E.r; putv = K.putv; H[0xa7430] = lambda q: 16; H[0xa7500] = lambda q: 4; H[0xc7a00] = lambda a: 0
    E.st.clear(); E.call(0x150a0, 0x3f0000); rn = [1]
    def rnd(a): rn[0] = (rn[0]*0x41C64E6D + 0x3039) & 0xffffffff; r[0] = (rn[0] >> 16) & 0x7fff; return 0
    H[0x50180] = rnd
    def ray(u, p, q, o):
        a = 0x11D0040; keep = list(r); st = list(E.st); putv(a, p[:3]); putv(a + 16, q[:3]); E.st.clear(); E.call(0x2a7d0, a, a + 16, 0); hit = L4(r[0] + 0x1c) != 0xffffffff
        if hit: o[0], o[1], o[2] = [LF(r[0] + 4*j) for j in range(3)]
        r[:] = keep; E.st.clear(); E.st.extend(st); return int(hit)
    rcb, gcb = RAY(ray), GF(K.g_emu); _, cam = K.buf(cn + ".cam"); path = [struct.unpack_from("<3f", cam, 12*i) for i in range(len(cam)//12)]
    ADR = dict(eye=0x21a0dc, target=0x21a124, eye_v=0x21a0f4, target_v=0x21a0a0, eye_goal=0x21a100, target_goal=0x21a0d0); PG, PP = 0x11D1000, 0x11D4000; n = 0; worst = {}; bad = {}; seen = {}
    def cmp(name, x, y, tol, info):
        nonlocal n; n += 1; e = abs(x - y); e = e if e == e else 1e30; worst[name] = max(worst.get(name, 0), e)
        if e > tol: bad.setdefault(name, []).append((round(x, 3), round(y, 3), info))
    for case in range(cases):
        k = R.randrange(60, len(path) - 60); p = path[k]; q = path[k + 1]; h = math.atan2(q[0] - p[0], q[2] - p[2]) + R.uniform(-.4, .4); cy, sy = math.cos(h), math.sin(h); keep = list(r); y, nn = (F*1)(), (V*1)()
        at = K.g_emu(None, [V(p[0], p[1] + 3, p[2])], 18., y, nn); pos = [p[0], (y[0] if at != -1 else p[1]) + 5, p[2]]; m = [cy, 0, -sy, 0, 1, 0, sy, 0, cy, *pos]
        for i in range(4): putv(0x21c8f0 + 16*i, m[3*i:3*i + 3]); SF(0x21c8f0 + 16*i + 12, i == 3)
        car = Car(); car.m[:] = m; w = lambda x, y, z: [pos[j] + x*m[j] + y*m[3 + j] + z*m[6 + j] for j in range(3)]
        c = Cam(); lib.pcInit(C.byref(c), rcb, gcb, None); g = Group(); cnt = R.choice([1, 1, 2, 3, 4]); g.count = cnt; g.first = R.choice([cnt, cnt, 4]); board = R.random() < .5; g.result = 1 if board else R.randrange(3); fl0 = R.choice([0, 0x4000]) | R.choice([0, 0x10000]); out = R.randrange(cnt)
        S4(PG + 0x20, cnt); S4(PG + 0x24, g.first); S4(PG + 0x30, g.result); S4(PG + 0x78, 0); rn[0] = c.rng = R.randrange(1 << 32)
        for i in range(4):
            g.who[i] = i; a = PP + 0x200*i; S4(PG + 4*i, a); S4(a + 0xac, PG); side = R.choice([-1, 1]); hx = w(12*side, 0, -9); g.p[i].home[:] = hx; putv(a + 0xf0, hx); z = w(R.uniform(15, 80)*side, R.uniform(-3, 6), R.uniform(-60, 60)); g.p[i].m[9:12] = z; putv(a + 0x70, z); g.p[i].fl = fl0 | 0x100*(i == out); S4(a + 0x104, g.p[i].fl)
        now = View(); now.eye[:] = w(0, 18, -60); now.target[:] = w(0, 5, 17); now.eye_goal[:] = [x + R.uniform(-1, 1) for x in now.eye]; now.target_goal[:] = now.target; now.eye_v[:] = [R.uniform(-.2, .2) for _ in range(3)]
        for f, a in ADR.items(): putv(a, getattr(now, f)[:])
        rl = R.choice([R.randrange(65536), R.randrange(65000, 65536), 0]); now.roll = now.roll_goal = rl
        for a, x in ((0x21a14c, rl), (0x21a0f0, 0), (0x21a140, rl), (0x21a118, 5), (0x2b98ac, 0), (0x2ba38c, 0)): S4(a, x)
        for a, x in ((0x21a0c0, .43), (0x21a0b4, .1), (0x21a10c, .78), (0x21a0bc, .28), (0x21a134, .125), (0x21a114, .125)): SF(a, x)
        def view_init(b): E.st.clear(); E.call(0x911b0 if b else 0x91220, PG); (lib.pcBoard if b else lib.pcAlight)(C.byref(c), C.byref(g), C.byref(now))
        def state(s, t, done): g.state = s; g.timer = t; g.done = done; S4(PG + 0x28, s); S4(PG + 0x70, t); S4(PG + 0x78, 8*done)
        state(1 if board else 7, 0, 0); E.st.clear(); E.call(0x16330); view_init(board)
        # 0x911B0 の時の追従カメラの値は 0x16330 の後の値
        for f, a in ADR.items(): getattr(c.v, f)[:] = [LF(a + 4*j) for j in range(3)]
        c.v.roll, c.v.roll_goal, c.v.roll_v = L4(0x21a14c), L4(0x21a140), K.struct.unpack('<i', struct.pack('<I', L4(0x21a0f0) & 0xffffffff))[0] if hasattr(K, 'struct') else 0
        c.save_eye[:] = c.v.eye[:]; c.save_target[:] = c.v.target[:]; T = R.randrange(40, 160); lag = R.randrange(0, 50); end = 0; wait = R.randrange(1, 30); tm = R.randrange(40, 140)
        for f in range(600):
            if board:
                s = 2 if f < 2 else 3 if f < T + 3*lag + 90 else 5; done = f > T + 3*lag + 130
                for i in range(4):
                    u = f - T - lag*i; g.p[i].sub = 1 if u < 0 else 2 if u < 8 else 3 if u < 10 else 4 if u < 60 else 5; a = PP + 0x200*i
                    if g.p[i].sub < 4:
                        for j in range(3): g.p[i].m[9 + j] += (g.p[i].home[j] - g.p[i].m[9 + j])*.03
                    putv(a + 0x70, g.p[i].m[9:12]); S2(a + 0x80, g.p[i].sub)
                state(s, 0, int(done))
            else: s = 8 if f < wait else 9; state(s, max(0, tm - (f - wait)) if s == 9 else 0, int(f > wait + tm + 20))
            v0, var, st = L4(0x2b98ac), L4(0x2d35d4), L4(0x2d35e0); info = (case, f, v0, var, st, cnt, g.result); seen[v0, var, st] = seen.get((v0, var, st), 0) + 1
            E.st.clear(); E.call(0x16330); E.st.clear(); E.call(0x91f20 if v0 == 9 else 0x91f40); on = lib.pcStep(C.byref(c), C.byref(car), 1)
            cmp("view", c.view, L4(0x2b98ac), 0, info)
            if not on:
                cmp("restore", max(abs(LF(0x21a0dc + 4*j) - c.save_eye[j]) for j in range(3)), 0, 1e-4, info); break
            cmp("step", c.step, L4(0x2d35e0), 0, info); cmp("var", c.var*2 if v0 == 9 else c.var, L4(0x2d35d4), 0, info)
            cmp("roll", c.v.roll, L4(0x21a14c), 0, info)
            for nm in ("eye", "target", "eye_goal", "target_goal"):
                for j in range(3): cmp(nm, getattr(c.v, nm)[j], LF(ADR[nm] + 4*j), .02, info)
            if sum(map(len, bad.values())) > 60: break
        else: bad.setdefault("end", []).append(info)
        if sum(map(len, bad.values())) > 60: break
    print(f"{cn} {case + 1} 場面 {n} 比較、(視点,番,段) {sorted(seen.items())}"); print("最大差", {k: round(v, 5) for k, v in worst.items()}); print("外れ", {k: (len(v), v[:4]) for k, v in bad.items()} or 0)
main()
