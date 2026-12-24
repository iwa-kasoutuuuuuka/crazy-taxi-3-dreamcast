"""src/reference/traffic_ref.c を元コード(traf_emu.py)と並べて走らせ、毎フレーム全車を比べる。
準備: gcc -std=c99 -O2 -shared -o traf.dll src/reference/traffic_ref.c -lm
usage: traf_check.py DLL ac|lv|sa FRAMES [SEED] [LINE] [SPEED] [hit] [free] [ride]
自車は線 LINE の上を SPEED 単位/フレームで動く点。線の座標は両方とも .trf の値(16ビット)。地面は両方とも元コードの 0x2A2D0。
毎フレーム比べた後に、元コードの状態をC版へ写す(1フレーム分の差を見る)。free を付けると写さず、最初から最後まで別々に走らせる。
信号 0x81530 / 0x81440 も元コードを動かす。ride を付けると、客・地下・衝突による間隔の変化(0x86300, 0x86340)も一緒に比べる。
荷台 0x4CA40 / 0x4BA90 も両方で動かす。hit を付けると、100フレームごとに一番近い車へ両方同じ衝撃を与える(転がりの確認)。"""
import sys, time, ctypes as C
import traf_emu as T
from traf_emu import *
class V(C.Structure): _fields_ = [(k, C.c_float) for k in "xyz"]
class Orient(C.Structure): _fields_ = [("fwd", V), ("up", V), ("ang", V), ("near50", C.c_int), ("closing", C.c_float), ("lateral", C.c_float)]
class Hit(C.Structure): _fields_ = [("pos", V), ("disp", V), ("dist", C.c_float), ("push", C.c_float), ("hit", C.c_uint), ("near", C.c_uint), ("group", C.c_uint), ("o", C.c_void_p), ("type", C.c_int)]
class Car(C.Structure): _fields_ = [("hit", Hit), ("o", Orient), ("pos", V), ("vel", V), ("normal", V), ("target", V)] + [(k, C.c_int) for k in ("serial", "type", "color", "variant", "flags", "reason", "line", "idx", "swayPitch", "swayRoll")] + [(k, C.c_float) for k in ("mass", "speed", "accel", "brake", "maxAccel", "want", "groundY")] + [(k, C.c_int) for k in ("dir", "steer", "contacts", "stuck", "hitTimer", "laneTimer", "corner", "owner")] + [("wheel", C.c_float), ("horn", C.c_int), ("bob", C.c_float)]
GF = C.CFUNCTYPE(C.c_int, C.c_void_p, C.POINTER(V), C.c_float, C.POINTER(C.c_float), C.POINTER(V))
class Traffic(C.Structure): _fields_ = [("h", C.c_void_p), ("line", C.c_void_p), ("pt", C.c_void_p), ("ground", GF), ("user", C.c_void_p)] + [(k, C.c_int) for k in ("city", "lines", "count", "frame", "serial")] + [("seed", C.c_uint), ("player", V), ("center", V), ("radius", C.c_float)] + [(k, C.c_int) for k in ("dens", "densMin", "densMax", "densStep", "densPeriod", "parity", "occWords", "groundCalls", "maxCars")] + [("order", C.c_ubyte*100), ("nFree", C.c_ubyte), ("freeList", C.c_ubyte*100), ("occ", C.c_uint*1300), ("seg", C.c_uint*(2*330*5)), ("car", Car*100)] + [(k, C.c_int) for k in ("honk", "hornSeed", "sigLeft", "sigTurn", "riding", "under", "rideStep", "ridePeriod", "rideAdd")] + [("rest", C.c_ubyte*16384)]
F3 = C.c_float*3
def load(dll, city, seed, ground=None):
    d = open(os.path.join(ROOT, "build", "data", ("ac", "lv", "sa")[city] + ".trf"), "rb").read(); b = C.create_string_buffer(d, len(d)); t = Traffic(); t._b = b
    lib = C.CDLL(dll); lib.tfInit.argtypes = [C.c_void_p, C.c_void_p, C.c_size_t, GF, C.c_void_p, C.c_uint]; g = GF(ground) if ground else GF(); t._g = g
    lib.tfSpawn.argtypes = lib.tfStep.argtypes = [C.c_void_p, F3, F3, C.c_int]; lib.tfMove.argtypes = [C.c_void_p]; lib.tfPoint.argtypes = [C.c_void_p, C.c_int, C.c_int, C.POINTER(V)]
    assert lib.tfInit(C.byref(t), b, len(d), g, None, seed); return lib, t
def ground(u, p, tol, y, n):
    a = 0x11D0010; SF(a, p[0].x); SF(a + 4, p[0].y); SF(a + 8, p[0].z); st.clear(); call(0x2a2d0, a, tol); q = r[0]; at = sx(L4(q + 0x1c), 32)
    if at != -1: y[0] = LF(q + 0x18); n[0].x = LF(q + 0xc); n[0].y = LF(q + 0x10); n[0].z = LF(q + 0x14)
    return at
def path(lib, t, line, speed):
    """線をたどる (位置, 向き) を無限に返す"""
    d = open(os.path.join(ROOT, "build", "data", ("ac", "lv", "sa")[t.city] + ".trf"), "rb").read(); lo = struct.unpack_from("<I", d, 20)[0]; v = V(); s = 0.0
    def seq():
        l = line
        while True:
            e = lo + 40*l; n = struct.unpack_from("<H", d, e + 36)[0]
            for i in range(n): lib.tfPoint(C.byref(t), l, i, C.byref(v)); yield (v.x, v.y, v.z)
            nx = struct.unpack_from("<2H", d, e + 28); l = nx[1] if nx[1] and (l & 1) else nx[0]
    g = seq(); a = next(g); b = next(g)
    while True:
        dd = math.dist(a, b)
        while s >= dd: s -= dd; a = b; b = next(g); dd = math.dist(a, b)
        k = s/dd; yaw = int(math.atan2(b[0] - a[0], b[2] - a[2])*32768/math.pi) & 0xffff; yield [x + (y - x)*k for x, y in zip(a, b)], yaw; s += speed
if __name__ == "__main__":
    city = NAME.index(sys.argv[2].upper()); N = int(sys.argv[3]); seed = int(sys.argv[4]) if len(sys.argv) > 4 else 1; line = int(sys.argv[5]) if len(sys.argv) > 5 else 5; speed = float(sys.argv[6]) if len(sys.argv) > 6 else 6.0; hit = "hit" in sys.argv; free = "free" in sys.argv
    SIG = 0x1180000; sig = []
    def h_new(a):                                       # 信号の物だけは大きいので、別の場所に置く
        if a(1) != 0x1784: return T.h_new(a)
        mem[SIG:SIG + 0x1784] = bytes(0x1784); S4(SIG + 0x14, a(2)); sig.append(SIG); r[0] = SIG; return 8
    hooks[0x88720] = h_new; del hooks[0x81530]; ride = "ride" in sys.argv; dens = 0
    def h_tow(a): p = T.free.pop(); mem[p:p + T.OSZ] = bytes(T.OSZ); S4(p + 4, a(3)); S4(a(3) + 8, p); S4(p + 0x14, a(2)); order.append(p); r[0] = p; return 12
    hooks[0x887f0] = h_tow; del hooks[0x4ca40]
    T.init(city, seed=seed); assert len(sig) == 1; lib, t = load(os.path.abspath(sys.argv[1]), city, seed, ground); g = path(lib, t, line, speed)
    v = V()
    for l in range(1, t.lines):
        e = SPL + 12*l
        for i in range(L4(L4(e + 4))): lib.tfPoint(C.byref(t), l, i, C.byref(v)); a = L4(e) + 12*i; SF(a, v.x); SF(a + 4, v.y); SF(a + 8, v.z)
    del hooks[0x86340]; S4(0x2ba370, 0); call(0x86340, eax=0); S4(CAR + 0x5c, 0); call(0x51170, 0)
    IF = [("serial", 0x7c), ("type", 0x80), ("color", 0x84), ("flags", 0x8c), ("reason", 0x90), ("line", 0x98), ("idx", 0x9c), ("dir", 0xec), ("steer", 0xf0), ("contacts", 0x110), ("stuck", 0x114), ("hitTimer", 0x118), ("laneTimer", 0x11c)]
    FF = [("pos", 0xa4), ("vel", 0xb0), ("fwd", 0x4c), ("up", 0x58), ("ang", 0x64)]; bad = {}; mx = {k: 0.0 for k, _ in FF}; mx["speed"] = mx["accel"] = mx["bob"] = 0.0; types = {}; reasons = {}; cars = 0; most = 0; t0 = time.time(); first = None; tum = 0; big = []
    for f in range(N):
        p, yaw = next(g)
        if f == 0:
            for i in range(3): SF(0x2d1e64 + 4*i, p[i]); SF(0x2d1e70 + 4*i, p[i])
        t.riding = ride and f % 900 >= 200; t.under = ride and f % 1000 >= 850; S4(CAR + 0x5c, 2 if t.riding else 0)
        if ride and f % 170 == 90: st.clear(); call(0x86300, -1 & 0xffffffff); lib.tfEase(C.byref(t), -1)
        mark(); st.clear()
        if not t.under: call(0x86340, eax=1); st.clear(); call(0x50190, 2); spawn(r[0] & 1)      # 0x87520
        T.setpos(p, yaw)
        lib.tfSpawn(C.byref(t), F3(*p), F3(0, 0, 0), yaw)
        if hit and f % 100 == 60 and order:
            k = min(range(len(order)), key=lambda k: sum((LF(order[k] + 0xa4 + 4*i) - p[i])**2 for i in range(3))); o = order[k]; c = t.car[t.order[k]]
            for j, w in enumerate((2.0, 1.5, 3.0)): SF(o + 0x24 + 4*j, LF(o + 0x24 + 4*j) + w)
            for j, w in enumerate((.02, .03, .05)): SF(o + 0x64 + 4*j, w)
            S4(o + 0x38, 1); SF(o + 0x78, .5); c.hit.hit = 1; c.o.lateral = .5; c.hit.disp.x += 2; c.hit.disp.y += 1.5; c.hit.disp.z += 3; c.o.ang = V(.02, .03, .05); h = (o, c); lib.tfEase(C.byref(t), -1)
        st.clear(); call(L4(SIG + 0x14), SIG); update(); lib.tfMove(C.byref(t)); q = tuple(sx(L4(a), 32) for a in (0x2cbe84, 0x2d1e54, 0x2d1e34, 0x2d1e5c, SIG + 0x1780)); w = (t.dens, t.densStep, t.rideStep, t.rideAdd, t.sigLeft); dens += q != w
        if q != w and dens < 4: print("frame", f, "gaps and signals", q, w)
        if hit and f % 100 == 60 and order: S4(h[0] + 0x38, 0); h[1].hit.hit = 0
        n = len(order); cars += n; most = max(most, n)
        if n != t.count: print("frame", f, "count", n, t.count); first = first or f; break
        for k, o in enumerate(order):
            c = t.car[t.order[k]]; types[c.type] = types.get(c.type, 0) + 1; reasons[c.reason] = reasons.get(c.reason, 0) + 1; tum += c.flags >> 5 & 1
            for q, a in IF:
                x = getattr(c, q); y = sx(L4(o + a), 32)
                if q == "flags": x &= 0x1f7ff; y &= 0x1f7ff
                if x != y:
                    bad[q] = bad.get(q, 0) + 1
                    if first is None: first = f; print("first difference frame", f, "car", k, "type", c.type, q, x, y)
            for q, a in (("swayPitch", 0xc0), ("swayRoll", 0xc8)): bad[q] = max(bad.get(q, 0), abs(sx(getattr(c, q) - L4(o + a) & 0xffff, 16)))
            for q, a in FF:
                w = c.o if q in ("fwd", "up", "ang") else c; w = getattr(w, q); d = max(abs(getattr(w, z) - LF(o + a + 4*i)) for i, z in enumerate("xyz")); mx[q] = max(mx[q], d)
                if d > {'pos': .01, 'vel': .01, 'fwd': .003, 'up': .003, 'ang': 1e-4}[q] and len(big) < 6: big.append((f, c.type, q, round(d, 4), 'contacts', c.contacts, 'flags', hex(c.flags), 'n', round(c.normal.y, 4), LF(o + 0xd0)))
            mx["speed"] = max(mx["speed"], abs(c.speed - LF(o + 0xfc))); mx["accel"] = max(mx["accel"], abs(c.accel - LF(o + 0xf4)))
            mx["bob"] = max(mx["bob"], abs(c.bob - LF(o + 0x108)))
            if not free:
                for q, a in IF: setattr(c, q, sx(L4(o + a), 32))
                for q, a in FF + [("normal", 0xcc), ("target", 0xd8)]:
                    w = c.o if q in ("fwd", "up", "ang") else c
                    setattr(w, q, V(LF(o + a), LF(o + a + 4), LF(o + a + 8)))
                c.hit.pos = V(c.pos.x, c.pos.y, c.pos.z); c.hit.disp = V(c.vel.x, c.vel.y, c.vel.z); c.swayPitch = L4(o + 0xc0); c.swayRoll = L4(o + 0xc8); c.corner = L4(o + 0x128)
                for q, a in (("speed", 0xfc), ("accel", 0xf4), ("brake", 0xf8), ("groundY", 0x10c), ("bob", 0x108)): setattr(c, q, LF(o + a))
    print(sys.argv[2], f"frames {f+1} car-frames {cars} most {most} tumbling {tum} time {time.time()-t0:.0f}s  first int difference: {first}"); print("  int mismatches", bad, " max float difference", {k: float(f"{v:.3g}") for k, v in mx.items()}); print("  steps with other gaps or signal clock", dens); print("  types", dict(sorted(types.items())), "reasons", dict(sorted(reasons.items())), "\n  larger than usual", big)
