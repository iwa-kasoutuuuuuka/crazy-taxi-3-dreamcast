"""crazyx_rush.c(1-F の寄ってくる車)を元コード(traf_emu.py)と並べて走らせ、毎フレーム全車を比べる。traf_check.py と同じ方法。
準備: gcc -std=c99 -O2 -shared -DTF_NO_TRAILER -o build/work_cx/tmp/rush.dll src/reference/crazyx_rush.c -lm
usage: crazyx_rush_check.py FRAMES [SEED] [SPEED] [free] [hit]   自車は z=0 から目的地へ左右に振れながら進む点。地面は両方とも元の 0x2A2D0"""
import sys, time, ctypes as C
import emu_ext, traf_emu as T, traf_check as K
from traf_emu import *
N = int(sys.argv[1]); seed = int(sys.argv[2]) if len(sys.argv) > 2 else 1; speed = float(sys.argv[3]) if len(sys.argv) > 3 else 6.0; free = "free" in sys.argv; hit = "hit" in sys.argv; F3 = K.F3
for q in (0x3bf20, 0x3bb90, 0x3b400): hooks.pop(q, None)
S4(0x2ba398, 0x11); S4(0x2ba390, 5); boot(3); T.heap[0] = HP; T.order.clear(); T.free[:] = [OBJ + OSZ * i for i in reversed(range(110))]
for a, v in ((0x2d1ea0, MGR), (0x2d1ea4, MGR), (0x2283e8, SPL), (0x2bb290, 0), (0x1c9868, seed), (0x2ba370, 1), (0x223590, 1), (0x2ba390, 5), (0x2ba38c, 3), (0x21aa84, 0), (0x21b508, 0), (0x21b830, 0xffffffff), (0x2cbe74, 0), (0x2d1e60, CAR), (0x2cbe84, 0), (0x2d1e4c, 0), (0x2d1e38, 0), (0x2cbe78, PEVB)): S4(a, v)
d = open(os.path.join(ROOT, "extracted/Media/Spline/SPL_CX.bin"), "rb").read(); mem[SPL + 0x2000:SPL + 0x2000 + len(d)] = d; r[0] = 3; call(0x3b2c0, eax=3); call(0x85f20, 0); call(0x178b0)
d = open(os.path.join(ROOT, "extracted/Media/SetObj/PEV_MN.bin"), "rb").read(); mem[PEVB:PEVB + len(d)] = d; SF(0x2cce7c, 10000.0); call(0x86690, 0x2d1e70, eax=0)
lib = C.CDLL(os.path.join(ROOT, "build/work_cx/tmp/rush.dll")); t = K.Traffic(); g = K.GF(K.ground); lib.rushInit.argtypes = [C.c_void_p, K.GF, C.c_void_p, C.c_uint]; lib.rushSpawn.argtypes = [C.c_void_p, F3, C.c_int]; lib.rushMove.argtypes = [C.c_void_p, F3, F3, C.c_int]; assert lib.rushInit(C.byref(t), g, None, seed)
IF = [("serial", 0x7c), ("type", 0x80), ("color", 0x84), ("flags", 0x8c), ("reason", 0x90), ("dir", 0xec), ("steer", 0xf0), ("contacts", 0x110), ("stuck", 0x114), ("hitTimer", 0x118), ("laneTimer", 0x11c)]
FF = [("pos", 0xa4), ("vel", 0xb0), ("fwd", 0x4c), ("up", 0x58), ("ang", 0x64)]; bad = {}; mx = dict.fromkeys([k for k, _ in FF] + ["speed", "accel"], 0.0); types = {}; first = None; near = 1e9; mv = 0; p = [0.0, 0.0, 0.0]; t0 = time.time(); tot = 0
for f in range(N):
    on = f >= 60; q = list(p)
    if on: p = [150 * math.sin(f * .011), 0.0, max(p[2] - speed, -7280.0)]
    v = [b - a for a, b in zip(q, p)]; yaw = int(math.atan2(v[0], v[2]) * 32768 / math.pi) & 0xffff if on else 0x8000; p = [fr(x) for x in p]; v = [fr(x) for x in v]
    if f == 0:
        for i in range(3): SF(0x2d1e64 + 4*i, p[i]); SF(0x2d1e70 + 4*i, p[i])
    st.clear(); call(0x86690, 0x2d1e70, eax=1); T.setpos(p, yaw)
    for i in range(3): SF(CAR + 0x120 + 4*i, v[i])
    S4(CAR + 0x58, int(on)); lib.rushSpawn(C.byref(t), F3(*p), yaw)
    if hit and f % 80 == 70 and T.order:
        k = min(range(len(T.order)), key=lambda k: sum((LF(T.order[k] + 0xa4 + 4*i) - p[i])**2 for i in range(3))); o = T.order[k]; c = t.car[t.order[k]]
        for j, w in enumerate((2.0, 1.5, 3.0)): SF(o + 0x24 + 4*j, LF(o + 0x24 + 4*j) + w)
        for j, w in enumerate((.02, .03, .05)): SF(o + 0x64 + 4*j, w)
        S4(o + 0x38, 1); SF(o + 0x78, .5); c.hit.hit = 1; c.o.lateral = .5; c.hit.disp.x += 2; c.hit.disp.y += 1.5; c.hit.disp.z += 3; c.o.ang = K.V(.02, .03, .05); hh = (o, c)
    else: hh = None
    T.update(); lib.rushMove(C.byref(t), F3(*p), F3(*v), int(on))
    if hh: S4(hh[0] + 0x38, 0); hh[1].hit.hit = 0
    if len(T.order) != t.count: print("frame", f, "count", len(T.order), t.count); bad["count"] = 1; break
    for k, o in enumerate(T.order):
        c = t.car[t.order[k]]; types[c.type] = types.get(c.type, 0) + (f == N - 1); tot += 1; mv += c.speed > 1; near = min(near, math.dist((c.pos.x, c.pos.z), (p[0], p[2])))
        for n, a in IF:
            x = getattr(c, n); y = sx(L4(o + a), 32)
            if n == "flags": x &= 0x7f; y &= 0x7f                       # 80, 200 などは描画と消去の印
            if n == "color" and c.type == 15: continue
            if x != y:
                bad[n] = bad.get(n, 0) + 1
                if first is None: first = f; print("first difference frame", f, "car", k, "type", c.type, n, x, y)
        for n, a in FF:
            w = getattr(c.o if n in ("fwd", "up", "ang") else c, n)
            if "big" in sys.argv and n == "vel" and max(abs(getattr(w, z) - LF(o + a + 4*i)) for i, z in enumerate("xyz")) > .05: print("vel", f, c.type, c.contacts, [round(getattr(w, z), 3) for z in "xyz"], [round(LF(o + a + 4*i), 3) for i in range(3)], "y", c.pos.y, LF(o + 0xa8), "n", c.normal.y, LF(o + 0xd0), "z", c.pos.z)
            mx[n] = max(mx[n], *(abs(getattr(w, z) - LF(o + a + 4*i)) for i, z in enumerate("xyz")))
        mx["speed"] = max(mx["speed"], abs(c.speed - LF(o + 0xfc))); mx["accel"] = max(mx["accel"], abs(c.accel - LF(o + 0xf4)))
        if not free:
            for n, a in IF:
                if n != "flags" and not (n == "color" and c.type == 15): setattr(c, n, sx(L4(o + a), 32))
            for n, a in FF + [("normal", 0xcc), ("target", 0xd8)]:
                w = getattr(c.o if n in ("fwd", "up", "ang") else c, n)
                for i, z in enumerate("xyz"): setattr(w, z, LF(o + a + 4*i))
            for n, a in (("speed", 0xfc), ("accel", 0xf4), ("brake", 0xf8), ("groundY", 0x10c)): setattr(c, n, LF(o + a))
            for i, z in enumerate("xyz"): setattr(c.hit.pos, z, LF(o + 0x18 + 4*i)); setattr(c.hit.disp, z, LF(o + 0x24 + 4*i))
            c.swayPitch = L4(o + 0xc0); c.swayRoll = L4(o + 0xc8)
print(f"{N}フレーム 延べ{tot}台 (動いている {mv}) 種類{types} 自車への最短{near:.0f}  不一致{bad}  最大差 " + " ".join(f"{k}={v:.4f}" for k, v in mx.items()) + f"  ({time.time()-t0:.0f}s)")
