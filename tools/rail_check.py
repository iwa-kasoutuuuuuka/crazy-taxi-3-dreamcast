"""src/reference/rail_ref.c を元コード(0x4CEF0, 0x4C650, 0x4B6E0 ほか。traf_emu.py)と並べて走らせ、毎フレーム全車両を比べる。
準備: convert_rail.py lines DIR;  gcc -std=gnu99 -O2 -shared -DTF_NO_TRAILER -o rail.dll src/reference/rail_ref.c src/reference/traffic_ref.c -lm
usage: rail_check.py DLL DIR ac|lv|sa FRAMES [LINE POINT] [sync]
自車は、最初 LINE の POINT 番の点から200離れた所に置き、実体のある編成が出たら、その先頭に付いて行く。線の座標は両方とも .ral の値、地面は両方とも元コードの 0x2A2D0。
sync を付けると毎フレーム比べた後に元の状態をC版へ写す(1フレーム分の差)。付けなければ最初から最後まで別々に走らせる。"""
import sys, time, ctypes as C
import emu_ext
import traf_emu as T
from traf_emu import *
from traf_check import V, Car, Traffic, GF, ground, load
RL, RS, RC = 2, 4, 6
class Train(C.Structure): _fields_ = [("line", C.c_int), ("slot", C.c_int), ("n", C.c_int), ("state", C.c_uint), ("car", Car*RC)]
class Say(C.Structure): _fields_ = [("sound", C.c_uint), ("pos", V)]
class Table(C.Structure): _fields_ = [("at", V)] + [(k, C.c_int) for k in ("angle", "goal", "busy", "turning", "flip")]
class Line(C.Structure): _fields_ = [("near", C.c_int), ("counter", C.c_int), ("idx", C.c_int*RS), ("train", C.c_int*RS), ("wait", C.c_int*7)]
class Rail(C.Structure): _fields_ = [("h", C.c_void_p), ("line", C.c_void_p), ("t", C.c_void_p), ("ground", GF), ("user", C.c_void_p), ("city", C.c_int), ("frame", C.c_int), ("occ", C.c_uint*64*RL), ("l", Line*RL), ("live", Train*4), ("table", Table*2), ("tables", C.c_int), ("turned", C.c_int), ("say", Say*8), ("says", C.c_int), ("seed", C.c_uint)]
IDS = ((289,), (161, 162), (324, 325)); CFG = 0x192B70; ST = 0x2B95D0
if __name__ == "__main__":
    dll, folder, name, N = sys.argv[1:5]; city = NAME.index(name.upper()); N = int(N); a = [x for x in sys.argv[5:] if x not in ("sync", "show")]; sync = "sync" in sys.argv; li, k0 = (int(a[0]), int(a[1])) if a else (0, 40)
    del hooks[0x4cef0]; T.init(city, seed=1); lib, t = load(os.path.abspath(dll), city, 1, ground); S4(0x223554, 99); S4(CAR + 0x5c, 0); S4(0x2ba378, 0); SND = []
    def snd(a): SND.append((a(1), LF(L4(L4(0x2c9784) + 0xf0)) if 0 else 0)); r[0] = 0x11C0000; return 8
    def loop(a): r[0] = 2; return 0
    def after(a):      # 0x887F0: 前の車両の直後につなぐ
        p = free.pop(); mem[p:p + OSZ] = bytes(OSZ); q = a(3); S4(p + 0x14, a(2)); S4(p + 4, q); S4(p + 8, L4(q + 8)); S4(q + 8, p)
        if L4(p + 8): S4(L4(p + 8) + 4, p)
        order.insert(order.index(q) + 1, p); r[0] = p; return 12
    hooks.update({0x887f0: after, 0x11090: snd, 0x189e0: loop, 0x18a40: nul(0), 0xa75e0: nul(4), 0xa5640: nul(8), 0x107917: nul(12), 0x10640c: nul(4), 0x2f9c0: nul(4), 0x75d80: nul(0), 0x86de0: nul(0)}); S4(0x2c9784, 0x11C1000)
    d = open(os.path.join(folder, name + ".ral"), "rb").read(); b = C.create_string_buffer(d, len(d)); R = Rail(); lib.railInit.argtypes = [C.c_void_p, C.c_void_p, C.c_size_t, C.c_void_p, GF, C.c_void_p]; lib.railSpawn.argtypes = [C.c_void_p, C.c_float*3, C.c_int]; lib.railMove.argtypes = [C.c_void_p]; lib.railPoint.argtypes = [C.c_void_p, C.c_int, C.c_int, C.POINTER(V)]
    g = GF(ground); assert lib.railInit(C.byref(R), b, len(d), C.byref(t), g, None); v = V()
    for j, l in enumerate(IDS[city]):
        e = SPL + 12*l
        for i in range(L4(L4(e + 4))): lib.railPoint(C.byref(R), j, i, C.byref(v)); q = L4(e) + 12*i; SF(q, v.x); SF(q + 4, v.y); SF(q + 8, v.z)
    st.clear(); call(0x4cef0, 0); lib.railPoint(C.byref(R), li, k0, C.byref(v)); p = [v.x + 200, v.y, v.z]
    mx = {}; bad = {}; rs = {}; most = cars = 0; first = None; t0 = time.time(); trace = []
    for f in range(N):
        T.setpos(p, 0);
        for i in range(3): SF(0x21a1a0 + 4*i, p[i])
        mark(); st.clear(); SND.clear(); S4(0x2ba378, f + 1); call(0x4cef0, 1); lib.railSpawn(C.byref(R), (C.c_float*3)(*p), 0)
        for o in order: SF(o + 0x30, 100.0)
        for q in R.live:
            for c in q.car: c.hit.dist = 100.0
        update(); lib.railMove(C.byref(R))
        n = 0; lead = None
        for j in range(len(IDS[city])):
            s = ST + 0x128*j; m = R.l[j]
            for k in range(L4(CFG + city*0x38 + 8)):
                o = L4(s + 4 + 4*k); h = m.train[k]; x = L4(s + 0x24 + 4*k)
                if x != m.idx[k]: bad["slot"] = bad.get("slot", 0) + 1; first = first or (f, "slot", j, k, x, m.idx[k])
                if (o != 0) != (h >= 0): bad["live"] = bad.get("live", 0) + 1; first = first or (f, "live", j, k, o, h); continue
                if not o: continue
                w = 0; lead = lead or o
                while o in order and w < R.live[h].n:
                    c = R.live[h].car[w]; n += 1; cars += 1; rs[c.reason] = rs.get(c.reason, 0) + 1
                    for q, z in (("type", 0x80), ("reason", 0x90), ("line", 0x98), ("idx", 0x9c), ("contacts", 0x110)):
                        x = getattr(c, q); y = sx(L4(o + z), 32)
                        if q == "line": x = IDS[city][x]
                        if q == "contacts" and w: continue
                        if x != y: bad[q] = bad.get(q, 0) + 1; first = first or (f, q, "car", w, "C", x, "orig", y)
                    for q, z in (("pos", 0xa4), ("vel", 0xb0), ("fwd", 0x4c), ("up", 0x58)):
                        e = getattr(c.o if q in ("fwd", "up") else c, q); u = max(abs(getattr(e, y) - LF(o + z + 4*i)) for i, y in enumerate("xyz"))
                        if u > mx.get(q, (0,))[0]: mx[q] = (round(u, 5), f, w)
                        if sync: setattr(c.o if q in ("fwd", "up") else c, q, V(*[LF(o + z + 4*i) for i in range(3)]))
                    for q, z in (("speed", 0xfc), ("accel", 0xf4), ("brake", 0xf8), ("groundY", 0x10c)):
                        u = abs(getattr(c, q) - LF(o + z));
                        if u > mx.get(q, (0,))[0]: mx[q] = (round(u, 5), f, w)
                        if sync: setattr(c, q, LF(o + z))
                    if 'show' in sys.argv and f < 3: print(f, w, 'orig', [round(LF(o + 0xa4 + 4*i), 2) for i in range(3)], L4(o + 0x9c), 'C', round(c.pos.x, 2), round(c.pos.y, 2), round(c.pos.z, 2), c.idx)
                    w += 1; o = L4(o + 8)
        if city == 0:
            for i in range(2):
                for q, z in (("angle", 0x18), ("goal", 0x20), ("turning", 0x30), ("flip", 0x38)):
                    x = getattr(R.table[i], q); y = sx(L4(0x2b9820 + z + 4*i), 32)
                    if (x - y) & 0xffff: bad["table " + q] = bad.get("table " + q, 0) + 1; first = first or (f, "table", i, q, x, y)
        most = max(most, n); say = sorted(R.say[i].sound for i in range(R.says)); org = sorted(x for x, _ in SND if x >> 16 == 10 and x not in (0xa0024, 0xa0026) or (x == 0xa0026 and city == 0 and x in say))
        if say != org and not (city == 0): bad["sound"] = bad.get("sound", 0) + 1; first = first or (f, "sound", say, org)
        if lead:
            p = [LF(lead + 0xa4) + 300, LF(lead + 0xa8), LF(lead + 0xac)]
            if f % max(1, N//24) == 0: trace.append((f, L4(lead + 0x98), L4(lead + 0x9c), round(LF(lead + 0xfc), 2), L4(lead + 0x90)))
    print(name, f"frames {N} car-frames {cars} most cars {most} reasons {rs} {time.time()-t0:.0f}s\n  first difference {first}\n  mismatches {bad}\n  max difference (value, frame, car) {mx}\n ", trace)
