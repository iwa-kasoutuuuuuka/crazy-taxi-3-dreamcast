"""src/reference/peds_ref.c と props_ref.c を元コード(phys_emu.py)と比べる。
準備: gcc -std=c99 -O2 -shared -Isrc/dc -o build/ref/peds.dll src/reference/{peds_ref,props_ref,prp_ground}.c src/dc/col2.c -lm
usage: peds_check.py DLL ac|lv|sa ground [N=4000]      .cl2 の地面 prpGroundCol2 と 0x2A2D0
                                  wall [N=4000]        propsWalls(.wal)と 0x28540(IKENAI_SP)
                                  peds [FRAMES=3600]   経路(build/data/*.cam)を走る自車で 0x2E2E0、0x2DC70、0x749F0 と pedsStep。写し直しなし
                                  props [FRAMES=1800] [copy]  小物の組の上を1つずつ通る自車で 0x7FBA0、0x7F9C0、0x7EF60 と全部の壊れ方。近くの小物へ両方同じ衝撃を与える。
                                                       copy = 比べた後に元の状態をCへ写す(1フレームの差を見る)
                                  sim [SECONDS=60] [tour]  C だけを .cl2 と .wal で走らせる(元コードは使わない)。tour = 小物の組の上を1つずつ通る
地面は sim 以外、両方とも元コードの 0x2A2D0。"""
import sys, os, math, random, struct, time, ctypes as C
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
F, I, U, P = C.c_float, C.c_int32, C.c_uint32, C.c_void_p
class V(C.Structure):
    _fields_ = [(k, F) for k in "xyz"]
    def t(s): return s.x, s.y, s.z
def S(name, *f): return type(name, (C.Structure,), {"_fields_": [(n, t) for ns, t in f for n in ns.split()]})
GF = C.CFUNCTYPE(C.c_int, P, C.POINTER(V), F, C.POINTER(F), C.POINTER(V)); WF = C.CFUNCTYPE(None, P, C.POINTER(V), F)
Ped = S("Ped", ("home pos vel slope", V), ("angle spawner", I), ("type", C.c_int16), ("shadow set idx idle status falling", C.c_uint8), ("frames", I), ("time speed dist2", F))
Spw = S("Spw", ("region", I), ("rec", P), ("active", C.c_int16))
PedIn = S("PedIn", ("car", V), ("yaw heading", I), ("speed", F), ("rYaw rRoll", I), ("cam", V), ("camFwdX camFwdZ", F), ("aboard", I))
Peds = S("Peds", ("h", P), ("ground", GF), ("user", P), ("region nvis", I), ("vis", C.c_int16*20), ("cursor load phase voice target", I), ("rng", U), ("max", I), ("full2 drop2", F), ("sound", U), ("soundPos", V),
         ("count peak overflow groundCalls", I), ("sp", Spw*100), ("ped", Ped*160))
PedDraw = S("PedDraw", ("m", F*12), ("type", I), ("motion", U), ("time", F), ("chunk", C.c_uint16), ("flags", C.c_uint8), ("slope", V))
Ori = S("Ori", ("fwd up ang", V), ("near50", I), ("closing lateral", F))
Hit = S("Hit", ("pos vel", V), ("dist push", F), ("hit near group", U), ("o", P), ("cls", I))
Prop = S("Prop", ("hit", Hit), ("o", Ori), ("prev slope", V), ("groundY", F), ("state", C.c_int16), ("type variant", C.c_uint8), ("chunk", C.c_uint16), ("group", C.c_int16), ("item", U))
Ev = S("Ev", ("kind", I), ("sound", U), ("pos", V), ("type", C.c_uint8)); Act = S("Act", ("group first count", C.c_int16)); SLOTS, FRAGS = 192, 96
Props = S("Props", ("h", P), ("ground", GF), ("walls", WF), ("user wallUser", P), ("make2 drop draw", F), ("rng", U), ("lastN", V), ("perFrame nEvent", I), ("event", Ev*8),
          ("alive frags peak fragPeak fragSeq waits dropped groundCalls", I), ("fragAge", U*FRAGS), ("act", Act*40), ("nact", I), ("prop", Prop*(SLOTS + FRAGS)))
PropDraw = S("PropDraw", ("m", F*12), ("chunk", C.c_uint16), ("type moving", C.c_uint8), ("groundY", F), ("slope", V))
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."); DATA = os.path.join(ROOT, "build", "data")
def buf(fn): d = open(os.path.join(DATA, fn), "rb").read(); b = (U * (len(d)//4 + 1))(); C.memmove(b, d, len(d)); return b, d
def cb(lib, name, T): return C.cast(getattr(lib, name), T)
def start(lib, c, ground, gu, walls, wu):
    b, d = buf(c + ".prp"); o, n = struct.unpack_from("<2I", d, 116); t = C.addressof(b) + o; p, q = Peds(), Props(); p._b = b, ground, walls
    lib.pedsInit.argtypes = [P, P, C.c_size_t, GF, P]; lib.propsInit.argtypes = [P, P, C.c_size_t, GF, P, WF, P]
    assert lib.pedsInit(C.byref(p), t, n, ground, gu) and lib.propsInit(C.byref(q), t, n, ground, gu, walls, wu); return p, q
def route(c, seconds, seed=1, v0=None):
    """経路の上を、変わる速さで走る自車。(PedIn, 前のフレームからの移動) を返す"""
    _, d = buf(c + ".cam"); p = [struct.unpack_from("<3f", d, 12*i) for i in range(len(d)//12)]; R = random.Random(seed); k = R.randrange(len(p)//2) if seed > 1 else 0; s = 0.0; v = 0.0; f = 0; yaw = None; slip = ry = rr = 0; last = None; ab = 0
    while f < seconds*60:
        if f % 90 == 0: goal = v0 or R.choice([2, 5, 8, 11, 0, 12]); slip = R.choice([0, 0, 0, 5000, -5000]); ry = R.choice([0, 0, 0x500, -0x500]); rr = R.choice([0, 0, 900]); ab = R.choice([0, 0, 1, 3])
        v += max(-.4, min(.15, goal - v)); s += v
        while math.dist(p[k], p[k + 1]) <= s: s -= math.dist(p[k], p[k + 1]); k = k + 1 if k + 2 < len(p) else 0
        a, b = p[k], p[k + 1]; w = s/math.dist(a, b); q = [x + (y - x)*w for x, y in zip(a, b)]; h = int(math.atan2(b[0] - a[0], b[2] - a[2])*32768/math.pi) & 0xffff; i = PedIn()
        yaw = h if yaw is None else yaw + max(-500, min(500, ((h + slip - yaw + 0x8000) & 0xffff) - 0x8000)); i.car = V(*q); i.yaw = yaw & 0xffff; i.heading = h; i.speed = -v if f % 1800 > 1650 else v; i.rYaw = ry; i.rRoll = rr; i.aboard = ab
        y = i.yaw*math.pi/32768; i.camFwdX, i.camFwdZ = math.sin(y), math.cos(y); i.cam = V(q[0] - 60*i.camFwdX, q[1] + 20, q[2] - 60*i.camFwdZ); mv = [x - y for x, y in zip(q, last)] if last else [0, 0, 0]
        if math.hypot(*mv) > 40: mv = [0, 0, 0]
        last = q; f += 1; yield i, mv
def tour(lib, c, frames, seed=1, v=10.0):
    """小物の組の上を1つずつまっすぐ通る自車。壊れる種類(6,8,10,11,14,15,16,22,25..29)が先。次の組へ移る前に3フレーム遠くへ離す"""
    _, d = buf(c + ".prp"); h = struct.unpack_from("<I", d, 116)[0]; H = struct.unpack_from("<4I4f8I12I", d, h); og, oi, ng = H[21], H[22], H[10]; R = random.Random(seed); G = []
    for k in range(ng):
        x, y, z, a, n = struct.unpack_from("<3f2H", d, h + og + 16*k); T = [struct.unpack_from("<3fH2B", d, h + oi + 16*(a + j))[4] for j in range(n)]
        if n: G.append((x, y, z, set(T)))
    R.shuffle(G); done = set(); L = []
    while G: g = max(G, key=lambda g: (len((g[3] & {6, 8, 10, 11, 14, 15, 16, 22, 25, 26, 27, 28, 29}) - done), len(g[3] - done))); G.remove(g); L.append(g); done |= g[3]
    f = 0
    while f < frames:
        x, y, z, _ = L[f//140 % len(L)]
        if f % 140 == 0: a = R.uniform(0, 6.283)
        i = PedIn(); u = (f % 140 - 70)*v; dx, dz = math.sin(a), math.cos(a); i.car = V(x + u*dx, y, z + u*dz); i.yaw = i.heading = int(a*32768/math.pi) & 0xffff; i.speed = v; i.camFwdX, i.camFwdZ = dx, dz; i.car.y += 1e5*(f % 140 > 136); i.cam = V(i.car.x - 60*dx, y + 20, i.car.z - 60*dz); f += 1; yield i, [v*dx, 0, v*dz]
class Stat:
    def __init__(s): s.d = {}
    def f(s, n, u, v, tol, info=None):
        d = abs(u - v); d = 0 if u == v else 1e30 if d != d else d; e = s.d.setdefault(n, [0, 0, 0.0, None, None, tol]); e[0] += 1
        if d > tol: e[1] += 1; e[4] = e[4] or (info, u, v)
        if d > e[2]: e[2:4] = [d, (info, u, v)]
    def show(s):
        for n, (k, bad, m, w, one, tol) in s.d.items(): print(f"  {n:9} n {k:8} 許容 {tol:g} 外れ {bad:5} 最大差 {m:.4g}" + (f" 最初の外れ {one}" if bad else ""))
# ---- 元コード
SOB, PPL, FCV, IK, MGR, OBJ, OSZ, NOBJ, HP = 0x1140000, 0x1160000, 0x1190000, 0xc00000, 0x11F0000, 0x1100000, 0x100, 700, 0x1000000
def emu(city):
    global E, order; import emu_ext; import phys_emu as E; order = []; free = [OBJ + OSZ*i for i in reversed(range(NOBJ))]; heap = [HP]; H = E.hooks; L4, S4 = E.L4, E.S4; nul = lambda n: lambda a: n
    E.boot(city); H.pop(0x28290, None); H.pop(0x258d0, None); H[0x43390] = nul(0); S4(0x220b50, IK); E.call(0x27190, 0); E.call(0x28290, city)
    def malloc(a): n = (a(1) + 15) & ~15; heap[0] = HP if heap[0] + n > OBJ else heap[0]; E.r[0] = heap[0]; E.mem[heap[0]:heap[0] + n] = bytes(n); heap[0] += n; return 4
    def new(a): p = free.pop(); E.mem[p:p + OSZ] = bytes(OSZ); S4(p + 0x14, a(2)); order.append(p); E.r[0] = p; return 8
    def dele(a): order.remove(a(1)); free.append(a(1)); return 4
    def rand(a): E.r[0] = 0x100
    def fmod(a): y = E.st.pop(); x = E.st.pop(); E.st.append(math.fmod(x, y))
    H.update({0x88570: malloc, 0x88720: new, 0x88860: dele, 0xe581f: rand, 0xe60f6: fmod, 0x11090: nul(8), 0x187f0: nul(0), 0x188b0: nul(16), 0x18990: nul(4), 0x18820: nul(0), 0x74140: nul(0), 0x33250: nul(0), 0x330a0: nul(0), 0x47760: nul(0), 0xa5640: nul(8), 0xa75e0: nul(4)})
    S4(0x2d1ea0, MGR); S4(0x2d1ea4, MGR); S4(0x2bb290, MGR); S4(0x2c8cb4, SOB); S4(0x2c7708, PPL); S4(0x2d3740, FCV); S4(0x2d3548, 0x11D0100); S4(0x2ba370, 1); S4(0x2ba388, 0); S4(0x21c650, MGR)
    E.mem[FCV:FCV + 0x28000] = open(os.path.join(E.ROOT, "extracted/Media/fcvdata.bin"), "rb").read(0x28000)
    E.st.clear(); E.call(0x2d920, city, eax=city, ecx=city); E.call(0x73bd0); E.call(0x73d00); E.call(0x7ee90, city); E.call(0x7fc40); S4(0x223570, 0xffffffff); return E
def vec(a): return struct.unpack_from("<3f", E.mem, a)
def putv(a, v): struct.pack_into("<3f", E.mem, a, *v)
def g_emu(u, p, tol, y, n):
    a = 0x11D0010; keep = E.r[:]; putv(a, p[0].t()); E.st.clear(); E.call(0x2a2d0, a, tol); q = E.r[0]; at = E.sx(E.L4(q + 0x1c), 32); E.r[:] = keep
    if at != -1: y[0] = E.LF(q + 0x18); n[0] = V(*vec(q + 0xc))
    return at
def w_emu(u, p, rad): a = 0x11D0020; putv(a, p[0].t()); E.st.clear(); E.call(0x28540, a, rad); p[0] = V(*vec(a))
def feed(i):
    putv(0x21c8a4, i.car.t()); E.S4(0x21c8b4, i.yaw); E.S4(0x21c930, i.heading); E.SF(0x21c9a0, i.speed); E.S2(0x21c9dc, i.rYaw & 0xffff); E.S2(0x21c9de, i.rRoll & 0xffff); putv(0x21a1a0, i.cam.t()); E.S4(0x21a0c8, (i.yaw + 0x8000) & 0xffff); E.S4(0x11D0120, i.aboard)
def c_peds(lib, c, N):
    emu("ac lv sa".split().index(c)); p, _ = start(lib, c, GF(g_emu), None, WF(), None); s = Stat(); born = dodge = snd = 0; t0 = time.time(); E.S4(0x1ce3a0, 1); was = {}; seen = {}; air = {}; airs = 0
    for f, (i, _) in enumerate(route(c, N/60)):
        feed(i); E.st.clear(); E.call(0x2e2e0, 0x21c8a4); v = E.sx(E.r[0], 32)
        if v != -1: E.S4(0x223570, v)
        E.call(0x2dc70); E.st.clear(); E.call(0x749f0); lib.pedsStep(C.byref(p), C.byref(i)); s.f("region", p.region, E.sx(E.L4(0x223570), 32), 0, f)
        for n, a in (("cursor", 0x2c3880), ("load", 0x2c3884), ("phase", 0x2c770c), ("voice", 0x2c8200), ("target", 0x2c3878), ("rng", 0x1ce3a0)): s.f(n, getattr(p, n), E.L4(a) if n == "rng" else E.sx(E.L4(a), 32), 1 if n == "target" else 0, f)
        for k in range(100): a = 0x2c7710 + 28*k; r = E.sx(E.L4(a), 32); s.f("spawner", p.sp[k].region, r, 0, (f, k))
        for k in range(160):
            a = 0x2c3888 + 100*k; q = p.ped[k]; ty = E.sx(E.L2(a + 0x34), 16); s.f("type", q.type, ty, 0, (f, k))
            if ty == -1 or q.type == -1: was.pop(k, None); continue
            if k not in was: born += 1; y, n = (F*1)(), (V*1)(); air[k] = g_emu(None, [q.home], 15., y, n) == -1; airs += air[k]
            st = E.L1(a + 0x40); dodge += st == 1 and was.get(k) == 0; was[k] = st; m = E.L1(a + 0x41); seen[st, m] = seen.get((st, m), 0) + 1
            for n, u, w in (("home", q.home, a), ("pos", q.pos, a + 0xc), ("vel", q.vel, a + 0x18)): [s.f(n, x, y, .02, (f, k)) for x, y in zip(u.t(), vec(w))]
            if q.shadow and not air[k]: [s.f("slope", x, y, 1e-3, (f, k)) for x, y in zip(q.slope.t(), vec(a + 0x24))]
            s.f("angle", ((q.angle - E.L4(a + 0x30) + 0x8000) & 0xffff) - 0x8000, 0, 2, (f, k)); s.f("set", q.set, st, 0, (f, k)); s.f("idx", q.idx, m, 0, (f, k)); s.f("time", q.time, E.LF(a + 0x48), .02, (f, k)); s.f("status", q.status, E.L4(a + 0x54), 0, (f, k)); s.f("falling", q.falling, E.L4(a + 0x58) & 1, 0, (f, k))
        snd += p.sound != 0
    print(f"{c} peds: {f+1} フレーム、出現 {born}(足元に地面が無い {airs})、よけた {dodge}、声 {snd}、最大 {p.peak} 人、枠不足 {p.overflow}、動き(組,番号) {len(seen)} 種、{time.time()-t0:.0f} 秒"); s.show()
TT = 0x1d11c8
def view(a):
    """元の小物 1 個を比べる形に"""
    e = E.L4(a + 0x30); return dict(pos=vec(a), vel=vec(a + 0xc), fwd=vec(a + 0x34), up=vec(a + 0x40), ang=vec(a + 0x4c), prev=vec(a + 0x5c), slope=vec(a + 0x68), groundY=E.LF(a + 0x74), state=E.sx(E.L4(a + 0x7c), 32), type=(E.L4(a + 0x58) - TT)//36, variant=E.L4(a + 0x80), model=E.L4(a + 0x78), cls=E.L4(e + 4) if e else -1)
def c_props(lib, c, N, copy):
    city = "ac lv sa".split().index(c); emu(city); H = E.hooks; _, p = start(lib, c, GF(g_emu), None, WF(w_emu), None); s = Stat(); t0 = time.time(); R = random.Random(5); E.S4(0x1c9868, 1); hits = broke = 0; ty = {}; brk = {}; mdl = {}; mdr = {}; nobj = 0; live = set()
    end = OBJ + OSZ*NOBJ; order.append(end); E.S4(end + 0x14, 0x11D0800); H[0x11D0800] = lambda a: 0       # 一覧の最後に居る他の物(一般車など)の代わり
    def groups(): return {(E.L4(o + 0x18) - SOB)//32: E.L4(o + 0x1c) for o in order if E.L4(o + 0x14) == 0x7f9c0}
    def fr(): return [o + 0x18 for o in order if E.L4(o + 0x14) in (0x7fe90, 0x7fed0)]
    def pairs():
        g = groups(); mine = {p.act[k].group: k for k in range(p.nact)}; s.f("groups", int(set(g) == set(mine)), 1, 0, f); L = []
        for k in sorted(set(g) & set(mine)):
            for j in range(p.act[mine[k]].count): L.append((g[k] + 0x84*j, p.prop[p.act[mine[k]].first + j], (f, k, j)))
        a = fr(); b = [p.prop[SLOTS + k] for k in sorted((k for k in range(FRAGS) if p.prop[SLOTS + k].state >= 0), key=lambda k: p.fragAge[k])]; s.f("frags", len(b), len(a), 0, f)
        if len(a) == len(b): L += [(x, y, (f, "frag", j)) for j, (x, y) in enumerate(zip(a, b))]
        return L
    for f, (i, mv) in enumerate(tour(lib, c, N)):
        feed(i); E.st.clear(); E.call(0x7fba0); lib.propsGroups(C.byref(p), C.byref(i.car)); near = []
        if order[-1] != end: order.remove(end); order.append(end)
        for a, q, w in pairs():
            if E.sx(E.L4(a + 0x7c), 32) < 0 or q.state < 0: continue
            d = math.dist(vec(a), i.car.t()); E.SF(a + 0x18, d); q.hit.dist = d; E.S4(a + 0x20, 0); q.hit.hit = 0
            if d < 250: near.append((a, q))
        for a, q in near:
            if R.random() < .03:
                m = R.choice([.3, 1, 3, 9]); v = [x + R.uniform(-1, 1)*m for x in vec(a + 0xc)]; v[1] += m*.3; w = [x + R.uniform(-.1, .1)*m*.5 for x in vec(a + 0x4c)]; hits += 1
                putv(a + 0xc, v); putv(a + 0x4c, w); E.SF(a + 0x1c, .5); E.S4(a + 0x20, 1); q.hit.vel = V(*vec(a + 0xc)); q.o.ang = V(*vec(a + 0x4c)); q.hit.push = .5; q.hit.hit = 1; t = (E.L4(a + 0x58) - TT)//36; ty[t] = ty.get(t, 0) + 1
        k = 0
        while k < len(order): o = order[k]; E.st.clear(); E.call(E.L4(o + 0x14), o); k = order.index(o) + 1 if o in order else k
        lib.propsStep(C.byref(p), C.byref(i.car))
        for j in range(p.nEvent):
            if p.event[j].kind == 1: broke += 1; brk[p.event[j].type] = brk.get(p.event[j].type, 0) + 1
        nobj = max(nobj, sum(E.L4(0x21cdd4 + 16*j) != 0xffffffff for j in range(256)))
        for a, q, w in pairs():
            z = E.sx(E.L4(a + 0x7c), 32); s.f("state", q.state, z, 0, w)
            if z < 0 or q.state < 0: live.discard(a); continue
            new = a not in live; live.add(a); e = view(a); mdl.setdefault(q.chunk, set()).add(e["model"]); mdr.setdefault(e["model"], set()).add(q.chunk)
            for n, u, tol in (("type", q.type, 0), ("variant", q.variant, 0), ("cls", q.hit.cls, 0), ("groundY", q.groundY, .02)):
                if n != "groundY" or z and not new: s.f(n, u, e[n], tol, w)
            for n, u, tol in (("pos", q.hit.pos, .02), ("vel", q.hit.vel, .01), ("fwd", q.o.fwd, 2e-3), ("up", q.o.up, 2e-3), ("ang", q.o.ang, 1e-3), ("prev", q.prev, .01), ("slope", q.slope, 2e-3)):
                if n != "slope" or z and not new and e[n][0] == e[n][0]: [s.f(n, x, y, tol, w) for x, y in zip(u.t(), e[n])]
            if copy: q.hit.pos, q.hit.vel, q.o.fwd, q.o.up, q.o.ang, q.prev, q.slope = (V(*e[n]) for n in ("pos", "vel", "fwd", "up", "ang", "prev", "slope")); q.groundY = e["groundY"]; q.state = z
    print(f"{c} props{' copy' if copy else ''}: {f+1} フレーム、衝撃 {hits} 回(種類ごと {dict(sorted(ty.items()))})、壊れた {broke} 個 {dict(sorted(brk.items()))}、最大 小物 {p.peak} 破片 {p.fragPeak} 衝突の一覧 {nobj}/256、枠待ち {p.waits} 捨てた破片 {p.dropped}、模型の対応 {'1対1' if all(len(x) == 1 for x in [*mdl.values(), *mdr.values()]) else 'ずれ'}({len(mdl)}種)、{time.time()-t0:.0f} 秒"); s.show()
def col2(lib, c):
    b, d = buf(c + ".cl2"); h = C.create_string_buffer(8192); lib.col2_cache_size.restype = C.c_size_t; lib.col2_cache_size.argtypes = [P, C.c_int]; n = lib.col2_cache_size(b, 8); k = (U*(n//4 + 1))(); lib.col2_open.argtypes = [P, P, C.c_size_t, P, C.c_size_t]
    assert lib.col2_open(h, b, len(d), k, n); h._k = b, k; return h
def scatter(c, N, w, R):
    _, d = buf(c + ".cam")
    for _ in range(N): x, y, z = struct.unpack_from("<3f", d, 12*R.randrange(len(d)//12)); yield V(x + R.uniform(-w, w), y + R.uniform(-10, 25), z + R.uniform(-w, w))
def c_ground(lib, c, N):
    emu("ac lv sa".split().index(c)); h = col2(lib, c); s = Stat(); G = lib.prpGroundCol2; G.argtypes = [P, P, F, P, P]; hit = 0
    for q in scatter(c, N, 300, random.Random(2)):
        y, n, y2, n2 = F(), V(), (F*1)(), (V*1)(); a = G(h, C.byref(q), 10., C.byref(y), C.byref(n)); b = g_emu(None, [q], 10., y2, n2); s.f("attr", a, b, 0, q.t())
        if a != -1 and a == b: hit += 1; s.f("y", y.value, y2[0], .02, q.t()); [s.f("normal", u, v, 1e-3, q.t()) for u, v in zip(n.t(), n2[0].t())]
    print(f"{c} ground: {N} 点、地面あり {hit}"); s.show()
def c_wall(lib, c, N):
    emu("ac lv sa".split().index(c)); b, d = buf(c + ".wal"); nw, np = struct.unpack_from("<2i", d, 24); s = Stat(); R = random.Random(3); pushed = 0; lib.propsWalls.argtypes = [P, P, F]; lib.propsWalls.restype = None
    for k in range(N):
        r = R.uniform(1, 15)
        if k % 4: nx, nz, x, z, dd, t, bo, ln = struct.unpack_from("<8f", d, 40 + 32*R.randrange(nw)); u = R.uniform(-8, ln + 8); o = R.uniform(-20, 20); q = V(x + nx*o - nz*u, R.uniform(bo - 3, t + 3), z + nz*o + nx*u) if R.random() < .5 else V(x + nx*o + nz*u, R.uniform(bo - 3, t + 3), z + nz*o - nx*u)
        else: x, z, pr, t, bo = struct.unpack_from("<5f", d, 40 + 32*nw + 28*R.randrange(np) + 8); u = R.uniform(0, 6.283); o = R.uniform(0, pr + r + 3); q = V(x + o*math.sin(u), R.uniform(bo - 3, t + 3), z + o*math.cos(u))
        w = V(*q.t()); m = [V(*q.t())]; lib.propsWalls(b, C.byref(w), r); w_emu(None, m, r); pushed += m[0].t() != q.t(); s.f("pushed", int(w.t() != q.t()), int(m[0].t() != q.t()), 0, (*q.t(), r)); [s.f("pos", u, v, .02, (*q.t(), r)) for u, v in zip(w.t(), m[0].t())]
    print(f"{c} wall: {N} 点、押された {pushed}"); s.show()
def c_sim(lib, c, sec, over):
    h = col2(lib, c); wal, _ = buf(c + ".wal"); G = cb(lib, "prpGroundCol2", GF); p, q = start(lib, c, G, C.addressof(h), cb(lib, "propsWalls", WF), C.addressof(wal)); R = random.Random(9); bad = []; bad2 = []; far = 0; most = [0]*7; tp = tq = 0; hits = 0; brk = {}; D = (PedDraw*160)(); O = (PropDraw*288)(); L = (P*256)(); full = 0
    lib.prpGroundCol2.argtypes = [P, P, F, P, P]; off = 0; worst = 0; T = [0, 0]
    for f, (i, mv) in enumerate(tour(lib, c, sec*60) if over else route(c, sec, 1, 9)):
        t0 = time.perf_counter(); lib.propsGroups(C.byref(q), C.byref(i.car)); lib.pedsStep(C.byref(p), C.byref(i)); T[0] += time.perf_counter() - t0; n = lib.propsHitList(C.byref(q), L, 256); most[2] = max(most[2], n)
        for k in range(n):                                          # hitFrame の代わり: 距離と、自車の箱(約9×22)に入った物への衝撃
            b = C.cast(L[k], C.POINTER(Hit))[0]; o = C.cast(b.o, C.POINTER(Ori))[0]; dx, dy, dz = (x - y for x, y in zip(b.pos.t(), i.car.t())); b.dist = math.hypot(dx, dy, dz); b.hit = 0
            if b.dist < 30 and abs(dx*i.camFwdZ - dz*i.camFwdX) < 12 and -14 < dx*i.camFwdX + dz*i.camFwdZ < 16 and b.cls != 29: b.hit = 1; b.push = .5; b.vel = V(mv[0]*1.1, 1.5, mv[2]*1.1); o.ang = V(R.uniform(-.1, .1), R.uniform(-.1, .1), R.uniform(-.1, .1)); hits += 1
        t0 = time.perf_counter(); lib.propsStep(C.byref(q), C.byref(i.car)); T[1] += time.perf_counter() - t0
        for j in range(q.nEvent):
            if q.event[j].kind == 1: brk[q.event[j].type] = brk.get(q.event[j].type, 0) + 1
        a = lib.pedsVisible(C.byref(p), C.byref(i), D, 160); b = lib.propsVisible(C.byref(q), C.byref(i.cam), O, 288); full = max(full, sum(not D[k].flags & 2 for k in range(a)))
        for k, v in enumerate((p.count, a, 0, q.alive, q.frags, b, 0)): most[k] = max(most[k], v)
        tp += p.groundCalls; tq += q.groundCalls; worst = max(worst, p.groundCalls + q.groundCalls); p.groundCalls = q.groundCalls = 0
        for k in range(160):
            m = p.ped[k]
            if m.type == -1: continue
            if not all(map(math.isfinite, (*m.pos.t(), *m.vel.t(), m.time))): bad.append(("ped", f, k))
            elif f % 10 == 0 and not m.falling and not m.set: y = F(); nn = V(); at = lib.prpGroundCol2(C.addressof(h), C.byref(m.pos), 15., C.byref(y), C.byref(nn)); far += 1; z = at == -1 or abs(m.pos.y - y.value) > .5; off += z; bad2.append((f, k, m.status, at, m.pos.t(), y.value, m.home.y)) if z else 0
        for m in q.prop:
            if m.state >= 0 and (not all(map(math.isfinite, (*m.hit.pos.t(), *m.hit.vel.t(), *m.o.fwd.t(), *m.o.up.t(), *m.o.ang.t()))) or max(map(abs, m.hit.vel.t())) > 100): bad.append(("prop", f, m.type))
    print(f"{c} sim{' tour' if over else ''}: {f+1} フレーム。人 最大 {p.peak}(人物の模型 {full}、描く数 {most[1]})枠不足 {p.overflow}。小物 最大 {q.peak} 破片 {q.fragPeak} 一覧 {most[2]} 描く数 {most[5]} 枠待ち {q.waits} 捨てた破片 {q.dropped}。当てた {hits} 壊れた {dict(sorted(brk.items()))}"
          f"\n  NaN・異常な速さ {len(bad)} {bad[:3]}。地面から 0.5 を超えて離れた立っている人 {off}/{far}。地面の検索 1フレーム平均 人 {tp/(f+1):.1f} 小物 {tq/(f+1):.1f} 最大 {worst}。PCの時間 {T[0]/(f+1)*1e6:.1f}+{T[1]/(f+1)*1e6:.1f} us/フレーム")
if __name__ == "__main__":
    lib = C.CDLL(os.path.abspath(sys.argv[1])); c, k = sys.argv[2:4]; n = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    if k == "peds": c_peds(lib, c, n or 3600)
    elif k == "props": c_props(lib, c, n or 1800, "copy" in sys.argv)
    elif k == "ground": c_ground(lib, c, n or 4000)
    elif k == "wall": c_wall(lib, c, n or 4000)
    else: c_sim(lib, c, n or 60, "tour" in sys.argv)
