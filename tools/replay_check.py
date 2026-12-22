"""replay_ref.c の検査。
usage: replay_check.py cam DLL [FRAMES=200]   再生用カメラを元コード(phys_emu.py)と比べる。車、地面、壁、道の点、乱数は両方に同じものを渡す
       replay_check.py data DLL               build/work_replay/*.rpy を、元コードの動き(trace/*.npz)と1フレームずつ比べる
DLL: gcc -std=c99 -O2 -shared -o build/work_replay/replay.dll src/reference/replay_ref.c -lm"""
import sys, os, struct, math, ctypes as C, multiprocessing as mp
import numpy as np
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."); sys.path[:0] = [os.path.join(ROOT, "tools"), os.path.join(ROOT, "tools", "dc")]
import convert_replay as R
F = C.POINTER(C.c_float); GF = C.CFUNCTYPE(C.c_int, C.c_void_p, F, C.c_float, F); SW = C.CFUNCTYPE(None, C.c_void_p, F, F, C.c_float, C.c_int); CA = C.CFUNCTYPE(C.c_int, C.c_void_p, F, F, F); PA = C.CFUNCTYPE(C.c_int, C.c_void_p, F, F)
class World(C.Structure): _fields_ = [("user", C.c_void_p), ("ground", GF), ("sweep", SW), ("cast", CA), ("path", PA)]
# 名前: (C の視点, 副番号, 元の関数, 2B998C, 215608, 途中の十字キー)
VIEWS = {"周回12300": (1,0,0,0,1,0), "手持ち12590": (2,0,0,0,3,0), "固定12AD0": (3,0,0,0,4,0), "前4F2C0": (5,0,0x4f2c0,0,0,0), "後4F2C0": (6,0,0x4f2c0,1,0,0), "車体4F480": (7,0,0x4f480,0,0,1), "周回4F740": (8,0,0x4f740,0,0,1), "道4FB40": (9,0,0x4fb40,0,0,1)}
def job(a):
    dll, name, clip, k, N = a; cv, sub, fn, back, demo, keys = VIEWS[name]
    import emu_ext, phys_emu as E
    L = C.CDLL(dll); car, f0, inp, _ = E.clip(clip, k); E.hooks[0xa7430] = lambda q: 16; E.hooks[0xa7500] = lambda q: 4; seed = [1]; A, B = 0x11D0100, 0x11D0120
    def rnd(q): seed[0] = (seed[0]*0x343fd + 0x269ec3) & 0xffffffff; E.r[0] = seed[0] >> 16 & 0x7fff
    E.hooks[0xe581f] = rnd; E.hooks[0x28540] = lambda q: None      # 見えない壁からの押し出しは C 版に無いので両方で省く
    def ask(fn, *arg):
        keep = E.r[:]; st = list(E.st); E.st.clear(); E.call(fn, *arg); r = E.r[0]; E.r[:] = keep; E.st.clear(); E.st.extend(st); return r
    put = lambda a, v: struct.pack_into("<3f", E.mem, a, v[0], v[1], v[2])
    def ground(u, p, tol, y):
        put(A, p); q = ask(0x2a2d0, A, tol); y[0] = E.LF(q + 0x18); return E.sx(E.L4(q + 0x1c), 32) != -1
    def sweep(u, p, d, rad, b):
        put(A, p); put(B, d); ask(0x2a520, A, B, 1.0 if b else 0.0, rad)
        for i in range(3): p[i] = E.LF(A + 4*i); d[i] = E.LF(B + 4*i)
    def cast(u, p, d, t):
        put(A, p); put(B, d); q = ask(0x2a7d0, A, B, 0.0); t[0] = E.LF(q + 0x18); return E.sx(E.L4(q + 0x1c), 32) != -1
    def path(u, p, o):
        ask(0x4f120, A, *[float(p[i]) for i in range(3)])
        for i in range(3): o[i] = E.LF(A + 4*i)
        return 1
    w = World(None, GF(ground), SW(sweep), CA(cast), PA(path)); cam = (C.c_uint8*512)(); cb = C.byref(cam); L.rpyCamInit(cb, 1); cf = lambda o, n: struct.unpack_from(f"<{n}f", cam, o)
    E.call(0x150a0, 0x3f0000); E.call(0x4f9f0); E.S4(0x2ba384, 1); E.S4(0x2ba388, 0); E.S4(0x2b98ac, 0); E.st.clear(); E.call(0x4e4e0, 1); E.st.clear(); E.call(0x16330)
    for i in range(3): struct.pack_into("<f", cam, 16 + 4*i, E.LF(0x21a0dc + 4*i)); struct.pack_into("<f", cam, 28 + 4*i, E.LF(0x21a124 + 4*i))
    for r in range(3):      # 視点行列の回転部分 = カメラの右・上・後ろ
        for c in range(3): struct.pack_into("<f", cam, 44 + 12*r + 4*c, E.LF(0x21a160 + 16*c + 4*r))
    for i in range(3): struct.pack_into("<i", cam, 164 + 4*i, E.L4(0x21a144 + 4*i) & 0xffff)
    struct.pack_into("<f", cam, 232, math.dist(cf(16, 3), cf(28, 3))); L.rpyCamView(cb, cv, sub); E.S4(0x2b998c, back); E.S4(0x2b98ac, 7 if demo else 1); eye0 = [E.cf(0x84) + 40, E.cf(0x88) + 25, E.cf(0x8c) + 60]
    if demo: put(A + 64, eye0); E.st.clear(); E.call(0x122a0, A + 64, demo); struct.pack_into("<3f", cam, L_FIX, *eye0)
    c = R.Car(); worst = {}; frame = {}
    def note(n, d, f):
        d = 1e30 if d != d else d
        if d > worst.get(n, -1): worst[n] = d; frame[n] = f
    for f in range(N):
        v = [struct.unpack_from("<" + {"f":"f","i":"i","h":"h","u":"I"}[t], E.mem, E.CAR + o)[0] for _, o, t in R.FIELDS]; R.fill(c, car, v, (0, 0, 0, 0)); c.vel[:] = v[R.COL["vx"]:R.COL["vx"]+3]; c.speed = v[R.COL["speed"]]; c.heading = v[R.COL["heading"]]
        r3 = [x*E.LF(0x12a718) for x in v[3:6]]; sx, cx, sy, cy, sz, cz = [g(x) for x in r3 for g in (math.sin, math.cos)]; struct.pack_into("<6f", E.mem, E.CAR + 0x34, cx*sy, -sx, cx*cy, -sz*cy + cz*sx*sy, cz*cx, sz*sy + cz*sx*cy)       # 描画行列を作る処理(省いてある)が入れる値
        key = 0
        if keys and f and f % 15 == 0: key = (1, 2, 4, 8, 2, 4, 1, 8)[f // 15 % 8]
        for x in (0x2ba31e, 0x2ba31c): struct.pack_into("<H", E.mem, x, key)
        s0 = seed[0]; E.st.clear(); E.call(fn or 0x12f00, int(f == 0)) if fn else E.call(0x12f00); E.st.clear(); E.call(0x16330); s1 = seed[0]
        if key: L.rpyCamKey(cb, key)
        L.rpyCamStep(cb, C.byref(c), None, C.byref(w))
        eye, tgt, fov = cf(16, 3), cf(28, 3), cf(40, 1)[0]; ax = cf(44, 9); m = [E.LF(0x21a160 + 4*i) for i in range(16)]; e2 = [-sum(m[12 + k]*m[4*i + k] for k in range(3)) for i in range(3)]
        note("視点", math.dist(eye, e2), f); note("画角", abs(fov - E.LF(0x21a0b8)), f); note("向き(度)", max(math.degrees(math.acos(max(-1, min(1, sum(ax[3*r + i]*m[4*i + r] for i in range(3)))))) for r in range(3)), f)
        # eye・target・roll から作り直した向き(ビューアの使い方)
        z = [eye[i] - tgt[i] for i in range(3)]; l = math.hypot(*z); z = [q/l for q in z]; h = math.hypot(z[0], z[2]); x = (z[2]/h, 0, -z[0]/h); y = (z[1]*x[2], z[2]*x[0] - z[0]*x[2], -z[1]*x[0]); ro = struct.unpack_from("<i", cam, 80)[0]*math.tau/65536; s, co = math.sin(ro), math.cos(ro)
        note("rollの向き(度)", max(math.degrees(math.acos(max(-1, min(1, sum(q[i]*m[4*i + r] for i in range(3)))))) for r, q in enumerate(([x[i]*co - y[i]*s for i in range(3)], [x[i]*s + y[i]*co for i in range(3)], z))), f)
        E.pad(*inp(f0 + f)); E.step()
    return a[1:4], worst, frame
L_FIX = 0
def layout():       # RpyCam の fix の位置: view..spring 16, eye 12, target 12, fov 4, axis 36, roll 4, eyeVel..targetGoal 48, gain 16, dist 4
    return 16 + 12 + 12 + 4 + 36 + 4 + 48 + 16 + 4
L_FIX = layout()
def cam(dll, N):
    jobs = [(dll, v, f"END_{c}_{i}", k, N) for v in VIEWS for c, i, k in (("AC", 1, 2), ("SA", 3, 5), ("AC", 0, 1), ("LV", 1, 4), ("SA", 0, 6), ("AC", 3, 9), ("LV", 1, 11), ("SA", 2, 12))]; tot = {}; ok = True
    with mp.Pool(24) as p:
        for a, wst, fr in p.imap_unordered(job, jobs):
            for n, d in wst.items():
                t = tot.setdefault(a[0], {})
                if d > t.get(n, (-1,))[0]: t[n] = (d, a[1], a[2], fr[n])
    for v in VIEWS: print(v, "  ".join(f"{n} {d[0]:.3g}" + (f" {d[1:]}" if d[0] > .1 else "") for n, d in tot[v].items()))
    print(len(jobs), "場面 ×", N, "フレーム")
def data(dll):
    L = R.lib(dll); rows = []
    for n in R.NAMES:
        b = open(f"{R.OUT}/{n}.rpy", "rb").read(); buf = (C.c_uint32*(len(b)//4 + 1)).from_buffer_copy(b + bytes(4 - len(b) % 4)); p = (C.c_uint64*8192)(); o = R.Car(); z = np.load(f"{R.OUT}/trace/{n}.npz"); at = 0; e = []; g = []; vel = []; sp = []; hd = []
        assert L.rpyOpen(p, buf, len(b))
        for i, (s, m) in enumerate(zip(z["start"], z["n"])):
            d = z["data"][at:at+m]; at += m; line = R.table(n)[0][i][1] == 2
            for f in range(60 if line else 0, m - 1):
                L.rpySeek(p, float(s + f), C.byref(o)); q = d[f]; e.append(math.dist(o.pos, q[:3])); g.append(max(abs((o.rot[k] - int(q[3+k]) + 32768) % 65536 - 32768) for k in range(3))*360/65536); 
                if f > 1 and q[R.COL["state"]] == 2 and not line: vel.append(math.dist(o.vel, q[R.COL["vx"]:R.COL["vx"]+3])); sp.append(abs(o.speed - q[R.COL["speed"]]))
        e, g, vel, sp = map(np.array, (e, g, vel, sp)); pc = lambda x: f"平均{x.mean():.3f} 99%={np.percentile(x, 99):.2f} 最大{x.max():.2f}"; print(f"{n:9s} 位置 {pc(e)} | 角度 {pc(g)} | 速度 {pc(vel)} | speed {pc(sp)}")
if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    d = os.path.abspath(sys.argv[2]); cam(d, int(sys.argv[3]) if len(sys.argv) > 3 else 200) if sys.argv[1] == "cam" else data(d)
