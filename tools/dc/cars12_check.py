"""Vehicles 12..14: runs the ORIGINAL drawing code (0x1AD80, 0x1B3D0, 0x1B9B0) and driver code (0x8F420..0x8F8A0) of default.xbe in tools/phys_emu.py
on the bundled replays and compares every part matrix, the driver's pose and the tables with src/dc/ride.c + chars.c + the converted ride.mot.
usage: cars12_check.py parts NAME CLIP FRAMES     e.g. parts END_AC_1 0 200
       cars12_check.py tables                     wheel, corner, box, seat and physics tables of the C sources against the program"""
import sys, os, ctypes as C, math
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [os.path.dirname(H), H]
import phys_emu as E, numpy as np
from phys_emu import *
W = os.path.join(E.ROOT, "build", "work_cars12"); F = C.c_float
class In(C.Structure): _fields_ = [("car", F*12), ("sus", F*4), ("radius", F), ("rpm", F*2), ("speed", F), ("steer", C.c_int*4), ("gear", C.c_int), ("customer", C.c_int), ("boarding", C.c_int), ("lamps", C.c_int)]
class Clip(C.Structure): _fields_ = [("motion", C.c_uint32), ("t", F)]
class Ride(C.Structure): _fields_ = [("car", C.c_int), ("spin", F*2), ("hood", C.c_int), ("dir", C.c_int), ("hrate", F), ("horse_t", F), ("horse", Clip), ("bar", Clip*2), ("mode", C.c_int), ("want", C.c_int), ("gait", C.c_int), ("over", C.c_int), ("crank", F), ("pose_t", F), ("rate", F), ("blend", F), ("dblend", F), ("cur", Clip), ("next", Clip)]
class Part(C.Structure): _fields_ = [("object", C.c_uint16), ("blend", C.c_uint16), ("m", F*12)]
class Mot(C.Structure): _fields_ = [("base", C.c_void_p), ("dir", C.c_void_p), ("count", C.c_int)]
def lib():
    if os.name == "nt": os.add_dll_directory("C:/msys64/ucrt64/bin")
    L = C.CDLL(os.path.abspath(os.path.join(W, "t", "ride.dll"))); L.ride_driver.argtypes = [C.c_void_p]*7; return L
def motions(L):
    b = open(os.path.join(W, "out", "ride.mot"), "rb").read(); raw = C.create_string_buffer(len(b) + 32); p = (C.addressof(raw) + 31) & ~31; C.memmove(p, b, len(b)); m = Mot(); m.keep = raw; assert L.ct_motions_open(C.byref(m), C.c_void_p(p), C.c_size_t(len(b))) == 1; return m
def h_fmod(a): y = st.pop(); st[-1] = math.fmod(st[-1], y) if y else math.nan
hooks[0xe60f6] = h_fmod
def h_acos(a): v = st[-1]; st[-1] = math.acos(v) if -1 <= v <= 1 else math.nan
hooks[0xe5bb4] = h_acos
FCV = 0xD00000
def top(k=1): h = L4(0x2bb300); return h + (L4(h + 0x840) + k)*64
def mat(a): return np.array([[LF(a + 16*i + 4*j) for j in range(3)] for i in range(4)])
CAP = []; CUR = [None]
def start(name, k):
    for q in (0x960f0, 0x95ea0): hooks.pop(q, None)
    hooks[0xa75e0] = lambda a: (CUR.__setitem__(0, mat(top())), 4)[1]
    hooks[0xa76b0] = lambda a: (CUR.__setitem__(0, mat(a(2))), 8)[1]
    hooks[0xa5640] = lambda a: (CAP.append((a(1), a(2), CUR[0])), 8)[1]
    for q, n in ((0xa5d20, 4), (0x16a10, 8), (0xa5d00, 0), (0xa5d10, 0), (0xa46e0, 0), (0x72a50, 0), (0x72a60, 0), (0x28290, 0)): hooks[q] = (lambda n: lambda a: n)(n)
    d = open(os.path.join(E.ROOT, "extracted", "Media", "Motion", "fcvdata.bin"), "rb").read() if os.path.exists(os.path.join(E.ROOT, "extracted", "Media", "Motion", "fcvdata.bin")) else open(fcvpath(), "rb").read()
    assert not any(mem[FCV:FCV + len(d)]); mem[FCV:FCV + len(d)] = d; S4(0x2d3740, FCV); S4(0x2d3744, FCV + len(d))
    r = clip(name, k); S4(0x2bb290, HEAP + 0x3000)
    S4(0x2c27e4, HEAP + 0x3400); S4(HEAP + 0x3400 + 0x2d4, 13); S4(0x2ba370, 1); return r
def fcvpath():
    for p, _, f in os.walk(os.path.join(E.ROOT, "extracted")):
        if "fcvdata.bin" in f: return os.path.join(p, "fcvdata.bin")
def inputs(boarding=0):
    i = In(); w = mat(CAR + 0xd0) if 0 else None; R = rot(ci(0x90), ci(0x94), ci(0x98)); i.car[:] = [*R.ravel(), cf(0x84), cf(0x88), cf(0x8c)]
    for k in range(4): i.sus[k] = cf(0x1c4 + 0x84*k + 0x30); i.steer[k] = sx(L2(CAR + 0x1c4 + 0x84*k + 0x80), 16)
    i.radius = cf(0x150); i.rpm[:] = [LF(0x21c9ac), LF(0x21c9b0)]; i.speed = cf(0x180); i.gear = ci(0x144); i.customer = ci(0x5c); i.boarding = boarding; i.lamps = sx(L4(0x1bdf70), 32); return i
def rot(p, y, r):
    a = [v*2*math.pi/65536 for v in (p, y, r)]; (cx, sx_), (cy, sy), (cz, sz) = [(math.cos(v), math.sin(v)) for v in a]
    X = np.array([[1,0,0],[0,cx,sx_],[0,-sx_,cx]]); Y = np.array([[cy,0,-sy],[0,1,0],[sy,0,cy]]); Z = np.array([[cz,sz,0],[-sz,cz,0],[0,0,1]]); return Z @ X @ Y
V = 'V' in os.environ; BOARD = 'BOARD' in os.environ; SKIP = 45; SHOT = None
HAND = {12: (9, 0x8f420), 13: (12, 0x8f590), 14: (15, 0x8f7a0)}; STATE = {9: 0x8f420, 10: 0x8e910, 11: 0x8f530, 12: 0x8f590, 13: 0x8f6a0, 14: 0x8f740, 15: 0x8f7a0, 16: 0x8ef50, 17: 0x8f8a0}
def parts(name, k, frames):
    car, f0, inp, keep = start(name, k); L = lib(); ms = motions(L); R = Ride(); L.ride_init(C.byref(R), car); worst = {}; pose = [0, 0, 0]; seen = {}; first = 1
    hooks.pop(0x8d1d0, None); call(0x8d1d0); S4(0x2d3540, HAND[car][0]); S4(0x2d3544, 0); print("car", car, "customer", ci(0x5c), "state", ci(0x58))
    for f in range(frames):
        a = inp(f0 + f); pad(*a); step(); board = 0
        if BOARD and 120 <= f < 200:                    # somebody gets in: the state the original sets in 0x8D590
            if f == 120: S4(0x2d3540, HAND[car][0] + 2); S4(0x2d3544, 0)
            S4(0x21c87c, 1); board = 1
        if BOARD and f == 200: S4(0x21c87c, 2); S4(0x2d3540, HAND[car][0]); S4(0x2d3544, 0)
        i = inputs(board); fn = {12: 0x1ad80, 13: 0x1b3d0, 14: 0x1b9b0}[car]; h = hooks.pop(fn); st.clear(); CAP.clear(); [SF(top() + 4*q, float(q % 5 == 0)) for q in range(16)]; call(fn, 0); hooks[fn] = h
        if first: R.spin[0] = (L2(0x21ca66) - int(i.rpm[0]*18.204166))*2*math.pi/65536; R.spin[1] = (L2(0x21cb6e) - int(i.rpm[1]*18.204166))*2*math.pi/65536
        first = 0; n1 = len(CAP); st.clear(); S4(0x2ba388, 1); call(STATE[L4(0x2d3540)]); S4(0x2ba388, 0); crank = [c for c in CAP[n1:] if c[0] >> 24 == 4]; man = [c for c in CAP[n1:] if c[0] >> 24 != 4]
        L.ride_step(C.byref(R), C.byref(i)); P = (Part*24)(); n = L.ride_parts(C.byref(R), C.byref(i), C.byref(ms), P); NP = n; mine = {}
        for p in P[:n]: mine.setdefault(p.object, []).append(np.array(p.m[:]).reshape(4, 3))
        ref = {}
        for o, _, m in CAP[:n1] + crank: ref.setdefault(o & 0xfff, []).append(m)
        if set(mine) != set(ref): print("frame", f, "parts differ: C only", sorted(set(mine) - set(ref)), "original only", sorted(set(ref) - set(mine)))
        if f == SKIP - 1: R.cur.t = R.next.t = LF(0x2d34c4)     # the test starts mixing from motion 0 (39 frames), which is no riding motion
        if f < SKIP: continue
        for o in set(mine) & set(ref):
            if len(mine[o]) != len(ref[o]): print("frame", f, "object", o, "drawn", len(mine[o]), "times, original", len(ref[o]))
            for x in mine[o]:
                y = min(ref[o], key=lambda v: np.linalg.norm(x[3] - v[3]))
                e = np.linalg.norm(x[3] - y[3]); q = np.abs(x[:3] - y[:3]).max(); w = worst.setdefault(o, [0, 0, 0, 0]); w[2] += 1; w[3] = f if max(e, q) > .02 else w[3]
                if V and max(e, q) > .05: print('OFF', f, 'object', o, '%.3f %.3f' % (e, q), 'state', L4(0x2d3540), L4(0x2d3544), 't %.2f' % LF(0x2d34c4), 'crank %.2f rate %.2f %.2f' % (R.crank, R.rate, LF(0x2d34c8)))
                if e > w[0]: w[0] = e
                if q > w[1]: w[1] = q
        ch = (F*57)(); rig = C.c_int(); root = (F*12)(); gy = None
        if car == 13:
            at = (F*3)(); L.ride_feet(C.byref(R), C.byref(i), at); q = [c for c in man if c[0] == 0x500026a]
            if q: gy = F(q[0][2][3][1] - .2)
        n = L.ride_driver(C.byref(R), C.byref(i), C.byref(ms), C.byref(gy) if gy else None, ch, C.byref(rig), root); nodes = (F*(16*12))(); L.ct_pose(ch, n, rig.value, root, nodes); N = np.array(nodes[:]).reshape(16, 4, 3)
        if SHOT: SHOT(f, car, i, [(p.object, np.array(p.m[:]).reshape(4, 3)) for p in P[:NP]], [(o & 0xfff, m) for o, _, m in CAP[:n1] + crank], np.array(ch[:n], 'f4'), rig.value, np.array(root[:], 'f4').reshape(4, 3), gy.value if gy else None, L, ms)
        ds = [min(np.linalg.norm(N[j][3] - c[2][3]) + np.abs(N[j][:3] - c[2][:3]).max() for j in range(16)) for c in man if c[0] != 0x500026a and c[0] >> 24 != 0xff]
        d = max(ds) if ds else -1; V and print(f, L4(0x2d3540), 'orig t %.2f w %.2f mine t %.2f w %.2f' % (LF(0x2d34c4), LF(0x2d34dc), R.cur.t, R.blend), 'horse %.2f %.2f %x' % (LF(0x21c714), R.horse.t, L4(0x21c710)), ' '.join('%.2f' % q for q in ds)); s = (L4(0x2d3540), L4(0x2d3544), hex(L4(0x2d34c0)), bool(L4(0x2d34f4) & 4)); q = seen.setdefault(s, [0, 0, 0]); q[0] += 1; q[1] = max(q[1], d); q[2] = len(ds)
    for o, w in sorted(worst.items()): print(f"object {o:2d}: {w[2]} matrices, largest difference position {w[0]:.4f} units, axes {w[1]:.5f}, last frame above .02: {w[3]}")
    for s, q in seen.items(): print("driver state/step/motion/mixing", s, "frames", q[0], "rigid parts", q[2], "largest difference %.4f" % q[1])
    print("speed at the end", cf(0x180))
def tables():
    import re, subprocess, shutil
    src = lambda p: open(os.path.join(E.ROOT, "src", *p.split("/")), encoding="utf8").read(); num = lambda t: [float(v) for v in re.findall(r"-?\d*\.?\d+", re.sub(r"/\*.*?\*/", "", t.replace("f", "")))]
    def grab(p, name): t = src(p); a = t.index("=", t.index(name)); return num(t[a:t.index("};", a)])
    bad = 0
    def ok(n, a, b): nonlocal bad; d = max(abs(x - y) for x, y in zip(a, b)); q = len(a) == len(b) and d < 1e-4; bad += not q; print("ok  " if q else "FAIL", n, len(a), "values, largest difference %.2g" % d)
    f = lambda a, n: [LF(a + 4*i) for i in range(n)]
    for u in ("reference/hit_ref.c", "dc/viewer/hit_gen.c"): ok(u + " carDim 0..14 / 0x1BFFD0", grab(u, "carDim[15][4]"), f(0x1bffd0, 60))
    for u in ("reference/camera_ref.c", "dc/viewer/camera_gen.c"): ok(u + " camMinD2 0..14 / 0x1C9378", grab(u, "camMinD2[15]"), f(0x1c9378, 15))
    ok("reference/replay_ref.c sideOff / 0x1C9490..", grab("reference/replay_ref.c", "sideOff[4][15][3]"), sum((f(a, 45) for a in (0x1c9490, 0x1c9548, 0x1c9600, 0x1c96b8)), []))
    seat = grab("dc/chars.c", "SEAT_P[CT_CARS][3]"); ok("dc/chars.c SEAT_P 0..14 / 0x1B4E48", seat, sum(([LF(0x1b4e48 + 72*i + 4), LF(0x1b4e48 + 72*i + 8), LF(0x1b4e48 + 72*i + 44)] for i in range(15)), []))
    g = shutil.which("gcc") or "C:/msys64/ucrt64/bin/gcc"; dll = os.path.join(W, "t", "phys.dll"); subprocess.check_call([g, "-std=c11", "-O1", "-shared", "-static-libgcc", "-o", dll, os.path.join(E.ROOT, "src", "reference", "physics_ref.c")], env=dict(os.environ, PATH=os.path.dirname(g) + os.pathsep + os.environ["PATH"]))
    P = C.CDLL(os.path.abspath(dll)); boot(0)
    for c in range(15):
        mem[CAR:CAR + 0x450] = bytes(0x450); S4(0x2ba380, c); st.clear(); call(0x22fa0); a = C.create_string_buffer(0x450); t = C.create_string_buffer(256); P.carInit(a, t, c)
        skip = {0x74, 0x78, 0x7c, 0x80, 0x2c, 0x30, 0, 4, 8, 0x58, 0x6c, 0x84, 0x88, 0x8c, 0x94, 0x9c, 0xa0, 0xa4, 0xac, 0xd0, 0xe4, 0xf8, 0x10c, 0x110, 0x19c, 0x1c8, 0x24c, 0x2d0, 0x354}      # pointers, and what the caller sets (place, direction, state): the same fields for ids 0..11
        near = lambda x, y: x == y or 0x01000000 < x < 0x7f000000 and abs(x - y) <= 8      # last bits of a float
        d = [(o, L4(CAR + o), int.from_bytes(a.raw[o:o + 4], "little")) for o in range(0, 0x450, 4) if o not in skip and not near(L4(CAR + o), int.from_bytes(a.raw[o:o + 4], "little"))]
        T = [LF(L4(CAR + p) + 4*i) for p in (0x74, 0x78) for i in range(12)]; m = max(abs(x - y) for x, y in zip(T, struct.unpack("<24f", t.raw[40:136]))); q = not d and m < 1e-5; bad += not q
        print("ok  " if q else "FAIL", "carInit id", c, "/ 0x22FA0: Car 0x450 bytes, different fields", [(hex(o), hex(x), hex(y)) for o, x, y in d], "wheel and corner tables differ by at most %.2g" % m)
    print("failed:", bad)
if __name__ == "__main__":
    if sys.argv[1] == "tables": tables()
    if sys.argv[1] == "parts": parts(sys.argv[2], int(sys.argv[3]), int(sys.argv[4]))
