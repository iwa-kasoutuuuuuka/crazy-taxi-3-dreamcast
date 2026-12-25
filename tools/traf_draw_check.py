"""A car of the traffic as the original draws it (0x193A0) against tfParts() and tfLamp(): body, wheels, lamps and their matrices, both ways of the road, turning, blinking, braking, by night.
gcc -std=c99 -O2 -shared -o traf.dll src/reference/traffic_ref.c -lm
usage: traf_draw_check.py DLL ac|lv|sa [FRAMES=300]      first runs traf_check.py, then draws every car that is there. exit 1 = another matrix or lamp.
Bit 0x10 is left out: for a parked car the original takes the model without a driver, the port the same one as on the road. LV and SA draw the lamps later (0x180F0), with the same table, so AC is set for the drawing."""
import sys, os, math; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import runpy, ctypes as C, numpy as np
dll, city, n = sys.argv[1], sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else "300"; sys.argv = ["traf_check.py", dll, city, n]
G = runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), "traf_check.py"), run_name="__main__"); globals().update({k: v for k, v in G.items() if not k.startswith("__")})
class Part(C.Structure): _fields_ = [("id", C.c_uint), ("slot", C.c_int), ("m", C.c_float * 12)]
lib.tfParts.argtypes = [C.c_void_p, C.c_int, C.c_void_p]; lib.tfLamp.argtypes = [C.c_void_p, C.c_uint]; lib.tfLamp.restype = C.c_uint; HEAP = L4(0x2bb300)
if not HEAP: HEAP = 0x11e0000; S4(0x2bb300, HEAP)
mt = lambda p: np.frombuffer(bytes(mem[p:p + 64]), "<f4").reshape(4, 4).astype(float).copy()
def h_mul(a): mem[a(1):a(1) + 64] = (mt(a(2)) @ mt(a(3))).astype("<f4").tobytes(); r[0] = a(1); return 12
def h_tr(a): mem[a(1):a(1) + 16] = (np.frombuffer(bytes(mem[a(2):a(2) + 16]), "<f4").astype(float) @ mt(a(3))).astype("<f4").tobytes(); r[0] = a(1); return 12
L = []; nul = lambda k: lambda a: k; top = lambda: mt(HEAP + (L4(HEAP + 0x840) + 1) * 64)
hooks.update({0xe4bb9: h_mul, 0xe4b73: h_tr, 0xa5640: lambda a: (L.append((a(1), cur[0])), 8)[1], 0xa75e0: lambda a: (cur.__setitem__(0, top()), 4)[1], 0x18050: lambda a: (r.__setitem__(0, HEAP + 0x3000), 0)[1], 0x18620: nul(0), 0x16c70: nul(8), 0xa5b60: nul(0), 0xa5c30: nul(0), 0xa5d00: nul(0), 0x72a50: nul(0), 0x72a60: nul(0), 0xa46e0: nul(0), 0xa5d10: nul(0), 0xa5d20: nul(4), 0xa6ed0: nul(4)})
cur = [None]; wrong = seen = 0; worst = 0.; kinds = set(); lamps = set()
for k, o in enumerate(order):
    c = t.car[t.order[k]]
    if c.type >= 32 or c.flags & 32: continue
    for flags, brake, steer in ((0x8000, 0, 0x1000), (0x10000, 0, -0x1000), (0x1000, .5, 0), (0x42000, .5, 0x3000), (0x40000, 0, 0)):
        c.flags = c.flags & ~0x5b010 | flags; c.brake = brake; c.steer = steer; S4(o + 0x8c, c.flags); SF(o + 0xf8, brake); S4(o + 0xf0, steer); S4(0x2ba378, 16); S4(0x2ba394, 0); S4(HEAP + 0x840, 0); st.clear(); call(0x71c80, o + 0x4c); M = mt(r[0]); M[3, :3] = [LF(o + 0xa4 + 4*i) for i in range(3)]; mem[HEAP + 64:HEAP + 128] = M.astype('<f4').tobytes(); L.clear(); st.clear()        # 0x19F45
        call(0x193a0, o, 0); L = [(0x48000013 if i == 0x8000013 else i, M) for i, M in L]; c.wheel = LF(o + 0xe8); q = (Part * 16)(); m = lib.tfParts(C.byref(c), 0, q); got = [(p.id, np.array(p.m).reshape(4, 3).astype(float)) for p in q[1:m]]; lamp = lib.tfLamp(C.byref(c), 16)
        if lamp: got.append((lamp, got[0][1])); lamps.add(c.type)
        kinds.add(c.type); seen += 1; miss = []
        for i, M in L:
            d = [float(np.abs(np.vstack([(g[:3] - M[:3, :3]) * 10, g[3:] - M[3:, :3]])).max()) for j, g in got if j == i]
            if not d or min(d) > .3: miss.append((hex(i), round(min(d), 2) if d else "not drawn"))
            else: worst = max(worst, min(d))
        more = [hex(j) for j, _ in got if j not in [i for i, _ in L]]
        if miss or more:
            wrong += 1
            if wrong < 12: print("WRONG type", c.type, "flags", hex(c.flags), "steer", steer, "original's parts that differ", miss, "only here", more)
print(f"drawn {seen} times, types {sorted(kinds)}, with lamps {sorted(lamps)}: {wrong} wrong, largest difference {worst:.3f} (axes * 10, places in units)"); sys.exit(wrong > 0)
