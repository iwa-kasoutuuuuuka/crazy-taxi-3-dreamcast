"""Left and right, forwards and backwards, seen from the original: runs its x86 code for known directions and compares with the port's functions (tools/sides_port.c, built in WSL).
usage: sides_check.py [pan wheels ...]      exit code 1 = something points another way than in the original. Needs extracted/ next to tools/, and build/data/lv.sky (or SKY=file) for turning."""
import sys, os, math, struct, subprocess
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_ext as E
from emu_ext import *
import numpy as np
HERE = os.path.dirname(os.path.realpath(__file__)); bad = []
def wslp(p): p = os.path.realpath(p); return "/mnt/" + p[0].lower() + p[2:].replace("\\", "/")
def port():
    s = wslp(os.path.join(HERE, "..")); f = " ".join(f'"{s}/src/{n}.c"' for n in ["dc/carsound"] + ["reference/" + n for n in "replay_ref crazyx_cars peds_ref props_ref rail_ref boat_ref fly_ref replay_act crazyx_play crazyx_ref crazyx_obj game_ref".split()])
    b = f'mkdir -p ~/dc/sides_check; cd ~/dc/sides_check; gcc -std=gnu11 -O1 -w -DCT3_COL2 -DCT3_HOST -o port -Wl,--unresolved-symbols=ignore-all "{s}/tools/sides_port.c" "{s}/tools/sides_fx.c" "{s}/tools/sides_sky.c" {f} ' + " ".join(f'-I"{s}/src/{d}"' for d in ("host", "dc", "dc/viewer", "reference")) + " -lm 1>&2 || exit 3; exec ./port\n"
    P = subprocess.Popen(["wsl", "-d", "Ubuntu-24.04", "--", "bash", "-s"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    P.stdin.write(b.encode()); P.stdin.flush()
    def ask(*a):
        P.stdin.write((" ".join(str(x) if isinstance(x, (str, int)) else repr(float(x)) for x in a) + "\n").encode()); P.stdin.flush(); l = P.stdout.readline().split()
        assert l and l[0] != b"?", a; return np.array([float(x) for x in l])
    return ask
fv = lambda u: struct.unpack("<f", struct.pack("<I", u & 0xffffffff))[0]
mt = lambda p: np.frombuffer(bytes(E.mem[p:p+64]), "<f4").reshape(4, 4).astype(float).copy()
def h_mul(a): E.mem[a(1):a(1)+64] = (mt(a(2)) @ mt(a(3))).astype("<f4").tobytes(); E.r[0] = a(1); return 12
def h_tr(a): E.mem[a(1):a(1)+16] = (np.frombuffer(bytes(E.mem[a(2):a(2)+16]), "<f4").astype(float) @ mt(a(3))).astype("<f4").tobytes(); E.r[0] = a(1); return 12
class Done(Exception): pass
def stop(a): raise Done
nul = lambda n: lambda a: n
E.hooks.update({0xe4bb9: h_mul, 0xe4b73: h_tr})
top = lambda: mt(HEAP + (L4(HEAP + 0x840) + 1) * 64)
def until(end, addr, *a, **k):
    old = E.hooks.get(end); E.hooks[end] = stop
    try: call(addr, *a, **k)
    except Done: pass
    del E.hooks[end]
    if old: E.hooks[end] = old
def say(ok, *t):
    print("same " if ok else "WRONG", *t)
    if not ok: bad.append(t[0])
side = lambda v: "right" if v > 0 else "left" if v < 0 else "middle"

def drawn():
    """the original draws its car (0x1A380); returns [(model, matrix)]"""
    L = []; cur = [None]; keep = {k: E.hooks.get(k) for k in (0x1a380,)}
    E.hooks.pop(0x1a380, None)
    E.hooks.update({0xa5640: lambda a: (L.append((a(1), cur[0])), 8)[1], 0xa75e0: lambda a: (cur.__setitem__(0, top()), 4)[1], 0xa5b60: nul(0), 0xa5c30: nul(0), 0xa5d00: nul(0), 0xa46e0: nul(0), 0x72a50: nul(0), 0x72a60: nul(0), 0xa5d10: nul(0), 0xa5d20: nul(4), 0x16a10: nul(8)})
    E.mem[HEAP+64:HEAP+128] = np.eye(4, dtype='<f4').tobytes(); E.st.clear(); call(0x1a380, 0); E.hooks[0x1a380] = keep[0x1a380]; return L
def t_pan(ask):
    """sound: a place in the world (0x16AA0 with the listener of 0x1CA0E) and a seat in the car (0x827B0, 0x82870: without the listener's matrix)"""
    got = []; E.hooks[0x107244] = lambda a: (got.append([fv(a(k)) for k in (2, 3, 4)]), 20)[1]         # IDirectSoundBuffer_SetPosition: +x is the right ear, nobody turns the listener
    clip("END_AC_0", 0); pad(200, 255, 0); step(); drawn(); S4(0x2c9784, 0x900000); until(0x1cb03, 0x1ca0e, ebx=CAR); W = mt(CAR + 0xd0); SO = 0x910000
    S4(SO, 0x920000); S1(SO + 0xf, 0xc); S4(SO + 0x30, 0x9000b0); S4(0x2d8384, 0); yaw = ci(0x94) * math.pi / 32768; f = np.array([math.sin(yaw), 0, math.cos(yaw)]); right = np.cross(f, [0, 1, 0])
    for n, d in (("right", right), ("left", -right)):
        q = W[3, :3] + 60 * d; got.clear(); call(0x16aa0, *[float(v) for v in q], ecx=SO); v, pan = ask("3d", *q, *W[3, :3], *W[:3, :3].ravel())
        say(side(got[0][0]) == side(pan - 128) == n, f"sound {n} of the car", "original x", round(got[0][0], 1), "port pan", int(pan), "(128 middle, 255 right)")
    S1(SO + 0xf, 4)                                         # 0x82A13 takes bit 3 away for these
    for s in range(6):
        a = 0x1d24c8 + 12 * s; got.clear(); call(0x16aa0, L4(a), L4(a + 4), L4(a + 8), ecx=SO); pan = ask("seat", s)[0]
        x = got[0][0]; say(abs(x) < 1 and abs(pan - 128) < 8 or side(x) == side(pan - 128), f"voice from seat {s}", "original x", round(x, 2), "port pan", int(pan))
def t_wheels(ask):
    """the car as drawn (a matrix the wrong way round differs by 5 to 20): body, turned and rolling wheels; forwards, braking in a curve and backwards"""
    for name in ("END_AC_0", "END_LV_0", "END_SA_0"):
        for what, keys in (("right", (230, 255, 0)), ("left", (20, 255, 0)), ("backwards", (200, 200, 0, 2))):
            car, *_ = clip(name, 0)
            for i in range(90 if what == "backwards" else 40): pad(*((128, 0, 255) if what == "backwards" and i < 40 else keys)); step(); L = drawn() if i else []
            a = L2(CAR + 0x1c4 + 2*0x84 + 0x82); d1 = cf(0x190) * 65536 / 3600; L = drawn(); d0 = sx(L2(CAR + 0x1c4 + 2*0x84 + 0x82) - a & 0xffff, 16); say(abs((d0 - d1 + 100) % 65536 - 100) < 2, f"car {car} {what}: rear wheels", "65536ths a step, original", d0, "drive.c", round(d1, 1))
            sp = [L2(CAR + 0x1c4 + 0x84*i + 0x82) * math.pi / 32768 for i in (0, 2)]; ask("set", car, *sp, bytes(mem[CAR:CAR + 0x450]).hex()); worst = 0
            for i in range(-1, 4):
                v = ask("pose") if i < 0 else ask("wheel", i); worst = max(worst, min(abs(np.vstack([M[:3, :3] * 10, M[3:, :3]]) - np.vstack([v[3:].reshape(3, 3) * 10, v[None, :3]])).max() for q, M in L))
            say(worst < .5, f"car {car} {what}", "speed", round(cf(0x180), 2), "steer", sx(L2(CAR + 0x138), 16), "largest difference of a matrix", round(worst, 3))
def t_drift(ask):
    """the white smoke of a drift: from which wheels (0x44530); 0 and 2 are the left ones"""
    clip("END_AC_0", 0); step(); W = E.hooks.get(0x44380)
    for yaw, h in ((0, 0x2000), (0, -0x2000), (0x7000, 0x9800), (0x9000, 0x6800)):
        got = set(); E.hooks[0x44380] = lambda a: got.add(E.r[3]) or 0; S4(CAR + 0x94, yaw); S4(CAR + 0x110, h)
        for i in range(6): S4(0x2b8a90, i); [S4(CAR + 0x1c4 + 0x84*k, 0) for k in range(4)]; E.st.clear(); call(0x44530)
        o = ask("drift", h, yaw); p = {i for i in range(4) if o[i]}
        say(got == p and len(got) == 2, f"drift smoke, moves {'left' if h > yaw else 'right'} of where it looks", "wheels, original", sorted(got), "port", sorted(p))
def t_goal(ask):
    """the second arrow, which flies to the destination and turns above it (0x587D0): its three axes"""
    clip("END_AC_0", 0); step(); drawn(); I = np.eye(4, dtype="<f4").tobytes(); R = L4(0x2bb290); L = []
    for a in (R + 0x105590, 0x20cad0, HEAP + 64): E.mem[a:a + 64] = I
    E.hooks.update({0xa79a0: nul(4), 0x11090: nul(8), 0xa5640: lambda a: (L.append(top()), 8)[1]}); S4(HEAP + 0x840, 0)
    for mode, roll, to in ((1, 0, (1000, -50, -900)), (1, 0, (-900, -50, -900)), (1, 0, (10, 0, 900)), (1, 0, (300, 200, -2000)), (2, 0, (100, 0, 0)), (2, 0x1000, (100, 0, 0)), (2, 0x3000, (0, 0, -300))):
        L.clear(); S4(0x2bb448, mode); S4(0x2bba50, roll); SF(0x2bb440, .5); SF(0x2bb444, 100.); [SF(0x2bba68 + 4*k, to[k]) for k in range(3)]; E.st.clear(); call(0x587d0, 300., 1)
        M = L[-1][:3, :3].astype(float); M /= np.linalg.norm(M, axis=1)[:, None]; p = np.array(ask("goal", *(-M[2]), roll + 0x200 if mode == 2 else 0)).reshape(3, 3); d = float(abs(M - p).max())
        say(d < .01, f"second arrow, {'turning above the goal' if mode == 2 else 'flying'}, roll {roll:#x}", f"to {to}: largest difference of an axis {d:.3f}, handedness {np.linalg.det(M):+.0f} / {np.linalg.det(p):+.0f}")
def t_turning(ask):
    """GLITTER OASIS: the ball, the mirror ball with its stand, the searchlight and its lamp (0x30550, 0x30860): which way they turn"""
    clip("END_LV_0", 0); step(); drawn(); L = []; cur = [None]; n = int(ask("sky", wslp(os.environ.get("SKY", os.path.join(HERE, "..", "build", "data", "lv.sky"))))[0])
    f = lambda a: (L.append((a(1), cur[0])), 8)[1]; E.hooks.update({0xa75e0: lambda a: (cur.__setitem__(0, top()), 4)[1], 0x2c940: lambda a: (L.append((a(1), top())), 8)[1], 0xa5640: f})
    for t in (0, 100, 350, 777, 5000):
        L.clear(); S4(0x2bb2fc, t); S4(HEAP + 0x840, 0); E.mem[HEAP+64:HEAP+128] = np.eye(4, dtype="<f4").tobytes()
        for a in (0x30550, 0x30860): E.st.clear(); call(a)
        P = [ask("place", i, t) for i in range(n)]
        for m in (0x2000023, 0x2000021, 0x2000022, 0x2000025, 0x2000024):
            M = [x for k, x in L if k == m][0]; d = min(float(np.abs(np.hstack([(M[:3, :3]*100).ravel(), M[3, :3]]) - np.hstack([p[:9]*100, p[9:12]])).max()) for p in P)
            say(d < 2, f"thing {m:#x} at step {t}", f"largest difference, axes * 100: {d:.2f}")
if __name__ == "__main__":
    T = {k[2:]: v for k, v in globals().items() if k.startswith("t_")}; ask = port()
    for k in sys.argv[1:] or T: print("--", k + ":", T[k].__doc__); T[k](ask)
    print(len(bad), "wrong", bad); sys.exit(bool(bad))
