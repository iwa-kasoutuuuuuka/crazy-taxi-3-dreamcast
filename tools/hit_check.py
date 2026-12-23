"""src/reference/hit_ref.c を元コード(phys_emu.py)と比較する。
準備: gcc -std=c99 -O1 -shared -DREF_TEST -o build/ref/hit.dll src/reference/hit_ref.c -lm
usage: hit_check.py DLL [件数=300]
  pairs    人工の状態: 物体2個を重なる距離へ乱数で置き、0x272A0 を1回動かす(壁データは無し)
  objects  人工の状態: 自車と他の物体2〜6個で同じことをする。1か所の違いが次の衝突へ広がるので、外れの数は pairs より多く出る
  walls    人工の状態: 実際の IKENAI_SP の壁と柱のそばへ乱数の向きで置き、0x272A0 を1回動かす
  apply    人工の状態: 乱数の衝突結果で 0x22A10 を動かす
  path     実際の SPL_xx.bin で 0x3B400 を動かす(位置は経路の点の周り)。地図の外へ置いた車が戻る処理も比べる
  tricks   リプレイ入力と人工の状態で 0x47900(ジャンプ、ドリフト)、人工の値で 0x75EF0(すり抜け)を比べる
  replay   実際のリプレイ入力で 0x23850 と 0x272A0 を交互に動かし、毎フレームの 0x272A0 と 0x22A10 を比べる(他車は居ない)
"""
import ctypes as C, sys, os, struct, math, random, multiprocessing as mp
class V3(C.Structure): _fields_ = [(n, C.c_float) for n in "xyz"]
class Orient(C.Structure): _fields_ = [("fwd", V3), ("up", V3), ("angVel", V3), ("near50", C.c_int32), ("closing", C.c_float), ("lateral", C.c_float)]
class Obj(C.Structure): _fields_ = [("pos", V3), ("disp", V3), ("dist", C.c_float), ("push", C.c_float), ("hit", C.c_uint32), ("near", C.c_uint32), ("group", C.c_uint32), ("o", C.POINTER(Orient)), ("type", C.c_int32)]
class Ikenai(C.Structure): _fields_ = [("minx", C.c_int32), ("minz", C.c_int32), ("nx", C.c_int32), ("count", C.c_int32), ("size", C.c_float), ("file", C.c_void_p)]
class Path(C.Structure): _fields_ = [("pt", C.c_void_p), ("n", C.c_int32)]
IK, SPL, OBJ = 0xc00000, 0x1300000, 0x1200000
RANGE = {"AC": (1, 0x11b), "LV": (1, 0xa0), "SA": (1, 0x143)}
def setup(city, carid):
    import emu_ext, phys_emu as E
    E.boot(E.CITY[city]); E.S4(0x2ba380, carid); wire(E, city, carid); return E
def wire(E, city, carid):
    for a in (0x28290, 0x258d0, 0x3b400): E.hooks.pop(a, None)
    def spark(a, n): KN.append((*struct.unpack_from("<3f", E.mem, a(1)), n)); return 0
    E.hooks[0x84d30] = lambda a: spark(a, a(3)); E.hooks[0x43390] = lambda a: spark(a, 7) if a(4) & 1 else 0         # 0x43390 のビット1 = 火花7本と音と振動
    E.S4(0x220b50, IK); E.call(0x27190, carid); E.call(0x28290, E.CITY[city])
KN = []
def cmpknock(dll, st, cov, info):
    p = (V3*8)(); m = (C.c_int*8)(); k = dll.knockGet(p, m); st.f("火花の回数", k, min(len(KN), 8), info, 0)
    for i in range(min(k, len(KN))): st.f("火花の数", m[i], KN[i][3], info, 0); [st.f("火花の場所", getattr(p[i], q), KN[i][j], info, .6 if q != "y" else 1.5) for j, q in enumerate("xyz")]
    cov["火花"] = cov.get("火花", 0) + len(KN); KN.clear()
def ikenai(E, city):
    raw = open(os.path.join(E.ROOT, "extracted", "Media", "Collision", f"IKENAI_SP_{city}.bin"), "rb").read(); b = C.create_string_buffer(raw, len(raw))
    a = {"AC": 0x1322e8, "LV": 0x132328, "SA": 0x132368}[city]; q = struct.unpack_from("<7i", E.mem, a); f, = struct.unpack_from("<f", E.mem, a + 28)
    k = Ikenai(q[0], q[1], q[4], q[6], E.LF(0x21f80c), C.cast(b, C.c_void_p)); k._b = b; k.raw = raw; assert q[4] == E.L4(0x21f800) and q[6] == E.L4(0x21f808); return k
def put(E, i, t, pos, disp, yaw, pitch, roll, ang, group):
    """元コード側の物体と C 側の物体を同じ値で作る"""
    f = lambda v: struct.unpack("<f", struct.pack("<f", v))[0]; s, c = math.sin, math.cos; sx, cx, sy, cy, sz, cz = s(pitch), c(pitch), s(yaw), c(yaw), s(roll), c(roll)
    fw = (cx*sy, -sx, cx*cy); up = (-sz*cy + cz*sx*sy, cz*cx, sz*sy + cz*sx*cy); a = OBJ + 0x100*i
    E.mem[a:a+0x100] = bytes(0x100); struct.pack_into("<6f", E.mem, a, *pos, *disp); struct.pack_into("<9f", E.mem, a + 0x40, *fw, *up, *ang); E.S4(a + 0x2c, a + 0x40)
    E.st.clear(); E.call(0x258d0, a, t); E.S4(a + 0x28, group)
    return mirror(E, a, a + 0x40, t)
def mirror(E, a, oa, t):
    o = Orient.from_buffer_copy(bytes(E.mem[oa:oa+0x30])); h = Obj(); C.memmove(C.addressof(h), bytes(E.mem[a:a+0x2c]), 0x2c); h.o = C.pointer(o); h._o = o; h.type = t; h._a = (a, oa); return h
class Stat:
    def __init__(s): s.d = {}
    def f(s, n, u, v, info, tol):
        d = abs(u - v); d = 0 if u == v or (u != u and v != v) else 1e30 if d != d else d; e = s.d.setdefault(n, [0, 0, 0.0, 0, 0, None]); e[0] += 1; e[1] += d > tol
        if d > e[2]: e[2:6] = [d, u, v, info]
def cmpobj(E, st, h, info, player=False):
    a, oa = h._a; q = struct.unpack_from("<8f3I", E.mem, a); o = struct.unpack_from("<9fi2f", E.mem, oa); t = h._o
    for n, u, v in zip(("posx","posy","posz","dispx","dispy","dispz"), (*[getattr(h.pos, c) for c in "xyz"], *[getattr(h.disp, c) for c in "xyz"]), q): st.f(n, u, v, info, .02)
    for n, u, v in (("dist", h.dist, q[6]), ("push", h.push, q[7])): st.f(n, u, v, info, .02)
    for n, u, v in (("hit", h.hit, q[8]), ("near", h.near, q[9]), ("group", h.group, q[10]), ("near50", t.near50, o[9])): st.f(n, u, v, info, 0)
    for n, u, v in zip(("angx","angy","angz"), (t.angVel.x, t.angVel.y, t.angVel.z), o[6:9]): st.f(n, u, v, info, 1e-4)
    if o[10] == o[10]: st.f("closing", t.closing, o[10], info, .02)
    st.f("lateral", t.lateral, o[11], info, 1e-3)
def watch(E, flag):
    """0x25AC0 を入れ子で動かし、中心から角の平均への線(出力+0xC)の長さが0に近ければ flag に印をつける"""
    def h(a):
        sp = E.r[4]; reg = E.r[:]; stk = E.STACK; fs = list(E.st); args = [a(k) for k in range(1, 5)]; E.hooks.pop(0x25ac0); E.STACK = sp - 0x40; E.st.clear(); v = E.call(0x25ac0, *args); E.STACK = stk; E.r[:] = reg; E.r[0] = v; E.st.clear(); E.st.extend(fs); E.hooks[0x25ac0] = h
        if v == 2 and math.hypot(*struct.unpack_from("<3f", E.mem, reg[3] + 0xc)) < 1e-3: flag.append(1)
        return 0
    E.hooks[0x25ac0] = h
def objects(dll, city, N, seed):
    rnd = random.Random(seed); st = Stat(); cov = {}; carid = seed % 15; E = setup(city, carid); dll.hitInit(carid); flag = []; watch(E, flag)
    for n in range(N):
        flag.clear(); E.call(0x27190, carid); E.S4(0x21f7f0 + 0x18, 0); hs = []; m = rnd.randint(2, 6)       # 格子数0 = 壁なし
        for i in range(m + 1):
            t = 0 if i == 0 else rnd.choice(list(range(1, 29)) + [1, 3, 5, 25, 26, 29]); r = 0 if i == 0 else rnd.uniform(8, 75 if t < 11 or t > 23 else 160); q = rnd.uniform(0, 6.2832); v = rnd.uniform(0, 14); w = rnd.uniform(0, 6.2832)
            hs.append(put(E, i, t, (1000 + r*math.sin(q), 20 + (rnd.uniform(-6, 14) if i else 0), -500 + r*math.cos(q)), (v*math.sin(w), rnd.uniform(-1, 1), v*math.cos(w)), rnd.uniform(0, 6.2832), rnd.uniform(-.1, .1), rnd.uniform(-.1, .1), [rnd.uniform(-.02, .02) for _ in range(3)], rnd.choice((0, 0, 1, 2, 3))))
        ptr = (C.POINTER(Obj)*len(hs))(*[C.pointer(h) for h in hs]); dll.hitFrame(None, ptr, len(hs)); E.st.clear(); E.call(0x272a0)
        if flag: cov["丸めで決まる場面(除外)"] = cov.get("丸めで決まる場面(除外)", 0) + 1; continue
        cov["場面"] = cov.get("場面", 0) + 1
        for i, h in enumerate(hs):
            cmpobj(E, st, h, (n, i, h.type)); H = E.L4(h._a[0] + 0x20)
            if i == 0:
                for t in range(1, 29): cov["自車x%s" % ("点" if t > 23 else "箱")] = cov.get("自車x%s" % ("点" if t > 23 else "箱"), 0) + (H >> t & 1)
            else: k = "他どうし"; cov[k] = cov.get(k, 0) + bool(H & ~1)
    return st.d, cov
def pairs(dll, city, N, seed):
    rnd = random.Random(seed); st = Stat(); cov = {}; carid = seed % 15; E = setup(city, carid); dll.hitInit(carid)
    for n in range(N*2):
        E.call(0x27190, carid); E.S4(0x21f7f0 + 0x18, 0); hs = []; ta = 0 if n % 3 else rnd.randint(1, 28); tb = ta if ta and n % 2 else rnd.randint(1, 28)
        for a in (0x21cd98, 0x21ddd4): struct.pack_into("<10f", E.mem, a, *[9.0]*10)
        for i, t in enumerate((ta, tb)):
            r = i*rnd.uniform(8, 70 if tb < 11 or tb > 23 else 120); q = rnd.uniform(0, 6.2832); v = rnd.uniform(0, 14); w = rnd.uniform(0, 6.2832)
            hs.append(put(E, i, t, (1000 + r*math.sin(q), 20 + i*rnd.uniform(-6, 14), -500 + r*math.cos(q)), (v*math.sin(w), rnd.uniform(-1, 1), v*math.cos(w)), rnd.uniform(0, 6.2832), rnd.uniform(-.1, .1), rnd.uniform(-.1, .1), [rnd.uniform(-.02, .02) for _ in range(3)], 0))
        ptr = (C.POINTER(Obj)*2)(*[C.pointer(h) for h in hs]); KN.clear(); dll.hitFrame(None, ptr, 2); E.st.clear(); E.call(0x272a0); hit = E.L4(OBJ + 0x20)
        # 角がすべて入ると「中心から角の平均への線」の長さが0になり、向きが丸め誤差だけで決まる。元コードでも値に意味が無いので別に数える
        if any(math.hypot(*struct.unpack_from("<3f", E.mem, a + 0xc)) < 1e-3 for a in (0x21cd98, 0x21ddd4)): cov["丸めで決まる"] = cov.get("丸めで決まる", 0) + 1; dll.knockGet((V3*8)(), (C.c_int*8)()); continue
        k = ("自車" if ta == 0 else "他") + ("点と点" if ta > 23 else "箱と点" if tb > 23 else "箱と箱"); cov[k + "の衝突"] = cov.get(k + "の衝突", 0) + bool(hit); cov["対"] = cov.get("対", 0) + 1
        for i, h in enumerate(hs): cmpobj(E, st, h, (n, i, ta, tb))
        cmpknock(dll, st, cov, (n, ta, tb))
    return st.d, cov
def cells(k):
    """(格子番号, 壁の列, 柱の列)"""
    raw = k.raw; tab, = struct.unpack_from("<i", raw)
    for i in range(k.count):
        o, = struct.unpack_from("<i", raw, tab + 4*i)
        if o != -1: a, b = struct.unpack_from("<2h", raw, o); p = struct.unpack_from(f"<{a+b}i", raw, o + 4); yield i, p[:a], p[a:]
def walls(dll, city, N, seed):
    rnd = random.Random(seed); st = Stat(); cov = {}; carid = seed % 15; E = setup(city, carid); k = ikenai(E, city); dll.hitInit(carid); cs = list(cells(k)); pole = [c for c in cs if c[2]]; flag = [c for c in cs if any(k.raw[w + 0x14] & 1 for w in c[1])]; cov["柱のある格子"] = len(pole); cov["印つき壁のある格子"] = len(flag)
    for n in range(N):
        kind = rnd.choice("wwwpff"); src = pole if kind == "p" and pole else flag if kind == "f" and flag else cs; c = rnd.choice(src); t = 0 if rnd.random() < .6 else rnd.randint(1, 23)
        if src is pole:
            w = struct.unpack_from("<7f", k.raw, rnd.choice(c[2])); x, z, top, bot = w[2], w[3], w[5], w[6]; q = rnd.uniform(0, 6.2832); r = rnd.uniform(0, 26); x += r*math.sin(q); z += r*math.cos(q); q += math.pi
        else:
            l = [w for w in c[1] if src is not flag or k.raw[w + 0x14] & 1]
            if not l: continue
            w = struct.unpack_from("<8f", k.raw, rnd.choice(l)); s = rnd.uniform(-.05, 1.05)*w[7]; r = rnd.uniform(-12, 28); top, bot = w[5], w[6]; x = w[2] - w[1]*s + w[0]*r; z = w[3] + w[0]*s + w[1]*r; q = math.atan2(-w[0], -w[1])
        y = rnd.uniform(max(bot - 5, top - 60), top + 2) if rnd.random() < .5 else top - rnd.uniform(0, 5); q += rnd.uniform(-1.3, 1.3); v = rnd.uniform(0, 14); E.call(0x27190, carid)
        h = put(E, 0, t, (x, y, z), (v*math.sin(q), rnd.uniform(-1, 1), v*math.cos(q)), q + rnd.choice((0, 0, math.pi, rnd.uniform(-1, 1))), rnd.uniform(-.1, .1), rnd.uniform(-.1, .1), (0, rnd.uniform(-.02, .02), 0), 0)
        d0 = h.disp.y; ptr = (C.POINTER(Obj)*1)(C.pointer(h)); KN.clear(); dll.hitFrame(C.byref(k), ptr, 1); E.st.clear(); E.call(0x272a0); cmpobj(E, st, h, (n, 0, t, kind)); cmpknock(dll, st, cov, (n, t, kind)); H = E.L4(OBJ + 0x20)
        for q, v in (("壁", H >> 31), ("柱", H >> 30 & 1), ("挟まれ", E.LF(OBJ + 0x10) != d0), ("当たらず", not H)): cov[q] = cov.get(q, 0) + bool(v)
    return st.d, cov
def cmpcar(E, P, st, b, info):
    r = P.car()
    for n, t, o in P.FLD + [("colx", "f", 0), ("dispx", "f", 12), ("pvz", "f", 0x134), ("ppx", "f", 0x9c), ("ppy", "f", 0xa0), ("ppz", "f", 0xa4), ("yawRate", "f", 0x50), ("hitFlags", "I", 0x20)]:
        if n[0] != "w": x, y = P.get(b, t, o), P.get(r, t, o); st.f(n, P.diff(t, x, y), 0, info, .01 if t == "f" else 1 if t in "ah" else 0)
def apply(dll, city, N, seed):
    rnd = random.Random(seed); st = Stat(); cov = {}; import emu_ext, phys_emu as E, phys_check as P; E.clip(f"END_{city}_0", seed % 4); keep = bytes(E.mem[E.CAR:E.CAR+0x450])
    for n in range(N):
        E.mem[E.CAR:E.CAR+0x450] = keep; p = [E.cf(0x84 + 4*i) for i in range(3)]; q = rnd.uniform(0, 6.2832); r = rnd.choice((0, rnd.uniform(0, 15), rnd.uniform(16, 60))); v = rnd.choice((0, rnd.uniform(0, 15), rnd.uniform(0, 3))); w = rnd.uniform(0, 6.2832); sp = rnd.choice((rnd.uniform(-3, 14), rnd.uniform(-2, 2)))
        for o, x in ((0, p[0] + r*math.sin(q)), (4, p[1] + rnd.uniform(-1, 1)), (8, p[2] + r*math.cos(q)), (0xc, v*math.sin(w)), (0x10, .1), (0x14, v*math.cos(w)), (0x50, rnd.uniform(-.1, .1)), (0x180, sp), (0x120, rnd.uniform(-9, 9)), (0x124, rnd.uniform(-9, 9)), (0x128, rnd.uniform(-9, 9))): E.SF(E.CAR + o, x)
        H = rnd.choice((0, 1 << rnd.randint(1, 28), 1 << 31, 1 << 31, 1 << 30, 1 << 30, 3 << 30, 1 << 31 | 1 << rnd.randint(1, 23))); g = rnd.randint(0, 5); E.S4(E.CAR + 0x20, H); E.S4(E.CAR + 0x110, rnd.randint(0, 65535)); E.S4(E.CAR + 0x94, rnd.randint(0, 65535)); E.S4(E.CAR + 0x3d4, rnd.randint(0, 4)); E.S4(0x21c7c0, g)
        b = P.car(); s = C.c_int32(g); dll.hitApply(P.buf(b), C.byref(s)); E.st.clear(); E.call(0x22a10, E.CAR); cmpcar(E, P, st, b, (n, hex(H))); st.f("stuck", s.value, E.L4(0x21c7c0), (n, hex(H)), 0); k = "遠い" if r > 16 and g < 4 else hex(H & 0xc0000000) + ("+物" if H & 0xfffffe else "+小物" if H & 0x1f000000 else ""); cov[k] = cov.get(k, 0) + 1
    return st.d, cov
def paths(E, city, SPLA):
    i = E.CITY[city]; tab, n = struct.unpack_from("<2I", E.mem, 0x19065c + 8*i); raw = open(os.path.join(E.ROOT, "extracted", "Media", "Spline", f"SPL_{city}.bin"), "rb").read(); b = C.create_string_buffer(raw, len(raw)); base = C.addressof(b); arr = (Path*n)(); arr._b = b
    for j in range(n): p, c, _ = struct.unpack_from("<3I", E.mem, tab + 12*j); arr[j].pt = base + p; arr[j].n = struct.unpack_from("<i", raw, c)[0]
    arr.raw = raw; arr.off = [struct.unpack_from("<I", E.mem, tab + 12*j)[0] for j in range(n)]; return arr
def path(dll, city, N, seed):
    rnd = random.Random(seed); st = Stat(); import emu_ext, phys_emu as E; E.hooks.pop(0x3b400, None); E.S4(0x2283e8, SPL); E.call(0x3b340, E.CITY[city]); arr = paths(E, city, SPL); f, c = RANGE[city]; dll.respawnPoint.restype = C.c_float
    assert struct.unpack_from("<2I", E.mem, 0x189f3c + 12*E.CITY[city]) == (f, c)
    for n in range(min(N, 25)):
        j = rnd.randrange(f, f + c); p = struct.unpack_from("<3f", arr.raw, arr.off[j] + 12*rnd.randrange(arr[j].n)); v = V3(*[x + rnd.uniform(-300, 300)*(.2 if i == 1 else 1) for i, x in enumerate(p)]); struct.pack_into("<3f", E.mem, OBJ, v.x, v.y, v.z)
        d = dll.respawnPoint(arr, f, c, C.byref(v)); E.st.clear(); E.call(0x3b400, E.CITY[city], OBJ); st.f("距離", d, E.st[-1], n, .01)
        for i, q in enumerate("xyz"): st.f(q, getattr(v, q), E.LF(OBJ + 4*i), n, 0)
    # 地図の外へ車を動かして 0x23850 を呼び、0x21B10 が終わった所(0x227B0 の入口)で recover + respawn と比べる
    import phys_check as P; back = 0
    for k in range(8):
        E.hooks.pop(0x227b0, None); E.clip(f"END_{city}_{k % 4}", k // 4); E.hooks.pop(0x3b400, None); w = P.world(); E.SF(E.CAR + 0x84, E.cf(0x84) + rnd.choice((-1, 1))*1e5); b, t = P.car(), P.tune(); r = dll.recover(P.buf(b), P.buf(t), C.byref(w)); back += r
        if r: dll.respawn(P.buf(b), arr, f, c)
        done = []
        def at(a, b=b, k=k):
            if not done: done.append(1); cmpcar(E, P, st, b, ("復帰", k))
            return 0
        E.hooks[0x227b0] = at; E.step(); assert done
    return st.d, {"点の数": sum(arr[j].n for j in range(f, f + c)), "照合": min(N, 25), "地図外からの復帰": back}
def replay(dll, city, N, seed):
    import emu_ext, phys_emu as E, phys_check as P; st = Stat(); cov = {}; car, f0, inp, _ = E.clip(f"END_{city}_{seed % 4}", seed // 4 % 8); wire(E, city, car); k = ikenai(E, city); dll.hitInit(car); E.S4(E.CAR + 0x2c, E.CAR + 0x34); E.call(0x258d0, E.CAR, 0); stuck = 0
    def h22(a):     # 0x22A10 の入口で C 版を動かす。本体は call を入れ子にして実行
        b = P.car(); s = C.c_int32(E.L4(0x21c7c0)); dll.hitApply(P.buf(b), C.byref(s)); sp = E.r[4]; reg = E.r[:]; stk = E.STACK; E.hooks.pop(0x22a10); E.STACK = sp - 0x40; fs = list(E.st); E.st.clear(); E.call(0x22a10, E.CAR); E.STACK = stk; E.r[:] = reg; E.st.clear(); E.st.extend(fs); E.hooks[0x22a10] = h22
        cmpcar(E, P, st, b, cur[0]); st.f("stuck", s.value, E.L4(0x21c7c0), cur[0], 0); return 0
    E.hooks[0x22a10] = h22; cur = [0]; n0 = min(N, 260)
    for f in range(n0):
        cur[0] = f; E.pad(*inp(f0 + f)); E.step(); w = struct.unpack_from("<3i", E.mem, E.CAR + 0x90); a = [x*E.up("<f", E.pk("<f", 9.58738e-05))[0] for x in w]; s, c = math.sin, math.cos; sx, cx, sy, cy, sz, cz = s(a[0]), c(a[0]), s(a[1]), c(a[1]), s(a[2]), c(a[2])
        struct.pack_into("<6f", E.mem, E.CAR + 0x34, cx*sy, -sx, cx*cy, -sz*cy + cz*sx*sy, cz*cx, sz*sy + cz*sx*cy)       # 描画行列の作成(空にしてある)が入れる値
        b = P.car(); h, o = Obj(), Orient(); dll.hitFromCar(P.buf(b), C.byref(h), C.byref(o)); h._o = o; h._a = (E.CAR, E.CAR + 0x34)
        for i, q in enumerate(("fwd", "up")):
            for j, x in enumerate("xyz"): st.f(q, getattr(getattr(o, q), x), E.LF(E.CAR + 0x34 + 12*i + 4*j), f, 1e-4)
        o.angVel.x, o.angVel.z = E.cf(0x4c), E.cf(0x54)
        ptr = (C.POINTER(Obj)*1)(C.pointer(h)); dll.hitFrame(C.byref(k), ptr, 1); E.st.clear(); E.call(0x272a0)
        dist = E.cf(0x18), E.cf(0x1c); h.dist, h.push = dist; o.near50, o.closing, o.lateral = struct.unpack_from("<i2f", E.mem, E.CAR + 0x58); cmpobj(E, st, h, f); H = E.L4(E.CAR + 0x20)
        for q, v in (("フレーム", 1), ("壁", H >> 31), ("柱", H >> 30 & 1)): cov[q] = cov.get(q, 0) + v
    return st.d, cov
TR = (0x2b8a10, 0x2b89a0, 0x2b89ac, 0x2b8980, 0x2b8940)
def tricks(dll, city, N, seed):
    import emu_ext, phys_emu as E, phys_check as P; rnd = random.Random(seed); st = Stat(); cov = {}; log = []; car, f0, inp, _ = E.clip(f"END_{city}_{seed % 4}", seed // 3 % 8); E.S4(E.CAR + 0x5c, 2)
    body = E.hooks[0x47900]
    for a, n in ((0x47760, 0), (0x43320, 0), (0x10640c, 4), (0x5bdb0, 4), (0x5bd20, 4), (0x5bc90, 4), (0x86300, 0), (0x188b0, 16), (0x9fc80, 0)): E.hooks[a] = lambda q, n=n: n
    E.hooks[0x553c0] = lambda q: log.append((E.sx(q(1), 32), q(2))) or 0
    s = (C.c_int32*5)(*[E.L4(a) for a in TR]); n0 = min(N, 300)
    for f in range(n0*8):     # 前半: リプレイ入力 / 後半: 人工の状態の連なり
        real = f < n0
        if real: E.pad(*inp(f0 + f)); E.step()
        else:
            if f % 60 == 0: up, yaw, v, h = rnd.random() < .4, rnd.randint(0, 65535), rnd.uniform(0, 4), rnd.choice((0, 0, 0, 0, 1 << 31, 2, 1 << 30, 1 << 25))
            [E.S4(E.CAR + 0x1c4 + 0x84*i, 0xffffffff if up else 0) for i in range(4)]; E.S4(E.CAR + 0x94, yaw); E.S4(E.CAR + 0x110, yaw + rnd.choice((0, 0x2000, 0x2000, 0x1400)) if f % 60 == 0 else E.L4(E.CAR + 0x110)); E.S4(E.CAR + 0x20, h if f % 60 > 20 else 0); E.S4(E.CAR + 0x98, rnd.choice((0, 0, 0, 0x1000)) if f % 60 == 0 else E.L4(E.CAR + 0x98))
            struct.pack_into("<3f", E.mem, E.CAR + 0x120, v, 0, 0)
        b = P.car(); log.clear(); u = dll.trickFrame(s, P.buf(b), E.L4(0x2ba394)); E.hooks.pop(0x47900); E.st.clear(); E.call(0x47900, E.CAR + 0x1c4, E.CAR + 0x120, E.CAR + 0x84); E.hooks[0x47900] = body
        w = log[0][0] << 8 | log[0][1] if log else 0; st.f("成立", u, w, f, 0); k = ("リプレイ" if real else "人工") + {1: "ジャンプ", 2: "ドリフト"}.get(w >> 8, "なし"); cov[k] = cov.get(k, 0) + 1
        for i, a in enumerate(TR): st.f(("airT", "driftT", "airLv", "driftLv", "touched")[i], s[i], E.sx(E.L4(a), 32), f, 0)
    E.S4(0x2d1e60, E.CAR); q = C.c_int32(0); E.mem[OBJ:OBJ+0x200] = bytes(0x200)          # すり抜け: 他車の構造体のうち使う欄だけを人工で動かす
    for f in range(N*8):
        if f % 12 == 0: c, l, h = rnd.uniform(0, 22), rnd.uniform(-1, 1)*rnd.choice((1, .1)), rnd.random() < .3
        near = 2 < f % 12 < 9; o = Orient(); o.near50, o.closing, o.lateral = near, c + rnd.uniform(-1, 1), l; ob = Obj(); ob.o = C.pointer(o); ob.hit = int(h and f % 12 == 5)
        E.S4(OBJ + 0x38, ob.hit); struct.pack_into("<i2f", E.mem, OBJ + 0x70, near, o.closing, l); log.clear(); u = dll.throughFrame(C.byref(q), C.byref(ob)); E.st.clear(); E.call(0x75ef0, OBJ)
        w = (-1 if log[0][0] == -1 else log[0][1]) if log else 0; st.f("すり抜け", u, w, f, 0); st.f("すり抜けstate", q.value, E.sx(E.L4(OBJ + 0x124), 32), f, 0); k = "人工すり抜け" + ("成立" if w > 0 else "切れ" if w else "なし"); cov[k] = cov.get(k, 0) + 1
    return st.d, cov
def job(a):
    kind, dllp, city, N, seed = a; return a, globals()[kind](C.CDLL(dllp), city, N, seed)
def main():
    dllp = os.path.abspath(sys.argv[1]); N = int(sys.argv[2]) if len(sys.argv) > 2 else 300; only = sys.argv[3:] or ["pairs", "objects", "walls", "apply", "path", "replay", "tricks"]
    jobs = [(k, dllp, c, N, s) for k in only for i, c in enumerate(("AC", "LV", "SA")) for s in ([0] if k == "path" else range(i, i + 15, 3) if k in ("objects", "pairs") else (i, i + 3) if k in ("apply", "tricks") else range(8) if k == "replay" else range(i, i + 12, 3))]
    tot, cov = {}, {}
    with mp.Pool(8, maxtasksperchild=1) as p:
        for a, (d, c) in p.imap_unordered(job, jobs, 1):
            for n, e in d.items():
                t = tot.setdefault(a[0], {}).setdefault(n, [0, 0, 0.0, 0, 0, None]); t[0] += e[0]; t[1] += e[1]
                if e[2] > t[2]: t[2:6] = e[2:5] + [(a[2], a[4], e[5])]
            for n, v in c.items(): q = cov.setdefault(a[0], {}); q[n] = q.get(n, 0) + v
    for k in only:
        bad = {n: e for n, e in tot[k].items() if e[1]}; print(f"{k}: {len(tot[k]) - len(bad)}/{len(tot[k])}欄一致  {cov[k]}"); print("   最大差 " + " ".join(f"{n}={e[2]:.2g}" for n, e in tot[k].items() if e[2]))
        for n, e in bad.items(): print(f"   {n}: 外れ {e[1]}/{e[0]} 最大 {e[2]:.4g} (C {e[3]} / 元 {e[4]}) {e[5]}")
if __name__ == "__main__": main()
