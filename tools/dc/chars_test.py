"""Checks src/dc/chars.c + the converted motions against the original FCV data evaluated by tools/pose.py.
usage: chars_test.py motion [--jobs 5]   every person motion of the five files: channels, then all node origins and axes (units)
       chars_test.py api                 file checks, blending, hands, IK out of reach, part lookup of every figure, subset files
Builds build/chars/chars.dll with gcc (PATH or C:/msys64/ucrt64/bin)."""
import os, sys, ctypes, shutil, subprocess, math, random
os.environ.setdefault("OPENBLAS_NUM_THREADS", "1")
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import numpy as np
import fcv
DATA = os.path.join(ROOT, "build", "data", "chars"); LIB = os.path.join(ROOT, "build", "chars", "chars.dll"); F = ctypes.c_float; P = ctypes.POINTER(F)
SETS = [("com", "fcvdata.bin"), ("ac", "fcvdataac.bin"), ("lv", "fcvdatalv.bin"), ("sa", "fcvdatasa.bin"), ("sel", "fcvsel.bin")]
def build():
    g = shutil.which("gcc") or "C:/msys64/ucrt64/bin/gcc"; os.makedirs(os.path.dirname(LIB), exist_ok=True); env = dict(os.environ, PATH=os.path.dirname(g) + os.pathsep + os.environ["PATH"])
    subprocess.check_call([g, "-std=c99", "-Wall", "-Wextra", "-Werror", "-pedantic", "-O2", "-shared", "-static-libgcc", "-o", LIB, os.path.join(ROOT, "src", "dc", "chars.c")], env=env)
class Motion(ctypes.Structure): _fields_ = [("id", ctypes.c_uint32), ("offset", ctypes.c_uint32), ("frames", ctypes.c_uint16), ("channels", ctypes.c_uint8), ("rig", ctypes.c_uint8), ("size", ctypes.c_uint32)]
class Motions(ctypes.Structure): _fields_ = [("base", ctypes.c_void_p), ("dir", ctypes.c_void_p), ("count", ctypes.c_int)]
class Char(ctypes.Structure): _fields_ = [("f", ctypes.c_void_p), ("pak", ctypes.c_void_p), ("dir", ctypes.c_void_p), ("node", ctypes.c_int16 * 16), ("hand", ctypes.c_int16 * 8)]
class Part(ctypes.Structure): _fields_ = [("dir", ctypes.c_void_p), ("chunk", ctypes.c_void_p), ("node", ctypes.c_void_p)]
class Buf:                                                               # 32-byte aligned copy, as the console needs it
    def __init__(s, b): s.raw = ctypes.create_string_buffer(len(b) + 32); s.p = (ctypes.addressof(s.raw) + 31) & ~31; s.n = len(b); ctypes.memmove(s.p, b, len(b))
class Lib:
    def __init__(s):
        s.L = L = ctypes.CDLL(LIB); V = ctypes.c_void_p; Z = ctypes.c_size_t; I = ctypes.c_int
        for n, r, a in (("ct_motions_open", I, [V, V, Z]), ("ct_motion_find", V, [V, ctypes.c_uint32]), ("ct_motion_eval", I, [V, V, F, I, V]), ("ct_motion_blend", None, [V, V, F, I, I]), ("ct_pose", None, [V, I, I, V, V]), ("ct_hands", None, [V, I, V]),
                        ("ct_figure_find", V, [V, Z, ctypes.c_char_p]), ("ct_char_open", I, [V, V, V, Z]), ("ct_char_parts", I, [V, V, V, ctypes.c_uint32, V]), ("ct_part_matrix", None, [V, V]), ("ct_driver_seat", None, [I, I, V]), ("ct_passenger_seat", None, [I, I, V]), ("ct_mul", None, [V, V, V]), ("ct_steer_time", F, [I, I])):
            f = getattr(L, n); f.restype = r; f.argtypes = a
        s.map = Buf(open(os.path.join(DATA, "chars.map"), "rb").read())
    def motions(s, name): b = Buf(open(os.path.join(DATA, name + ".mot"), "rb").read()); m = Motions(); assert s.L.ct_motions_open(ctypes.byref(m), b.p, b.n) == 1, name; m.keep = b; return m
    def eval(s, ms, i, t, maxch=57):
        m = s.L.ct_motion_find(ctypes.byref(ms), i)
        if not m: return None, None
        o = (F * 256)(); n = s.L.ct_motion_eval(ctypes.byref(ms), m, t, maxch, o); return np.array(o[:n], "f4"), Motion.from_address(m)
    def pose(s, v, rig, root=None):
        v = np.ascontiguousarray(v, "f4"); M = np.zeros((16, 4, 3), "f4"); r = None if root is None else np.ascontiguousarray(root, "f4"); s.L.ct_pose(v.ctypes.data, len(v), rig, None if r is None else r.ctypes.data, M.ctypes.data); return M
    def seat(s, kind, a, b): m = np.zeros((4, 3), "f4"); getattr(s.L, "ct_%s_seat" % kind)(a, b, m.ctypes.data); return m
    def figure(s, name):
        f = s.L.ct_figure_find(s.map.p, s.map.n, name.encode()); assert f, name; pk = ctypes.string_at(f + 8, 8).rstrip(b"\0").decode(); b = Buf(open(os.path.join(DATA, pk + ".pak"), "rb").read()); c = Char(); c.count = s.L.ct_char_open(ctypes.byref(c), f, b.p, b.n); c.keep = b; c.rig = ctypes.string_at(f + 19, 1)[0]; return c
    def parts(s, c, M, sel=(0, 0), mask=0xFFFF):
        """-> [(chunk number, node, 4x3 matrix for the stored s16 positions)]"""
        o = (Part * 16)(); q = (ctypes.c_uint8 * 2)(*sel); n = s.L.ct_char_parts(ctypes.byref(c), M.ctypes.data, q, mask, o); r = []
        for i in range(n): m = np.zeros((4, 3), "f4"); s.L.ct_part_matrix(ctypes.byref(o, i * ctypes.sizeof(Part)), m.ctypes.data); r.append(((o[i].dir - c.dir) // 64, (o[i].node - M.ctypes.data) // 48, m))
        return r
    def hands(s, v): v = np.ascontiguousarray(v, "f4"); q = (ctypes.c_uint8 * 2)(); s.L.ct_hands(v.ctypes.data, len(v), q); return tuple(q)

def motion(part, jobs):
    import pose; L = Lib(); kinds = {"ik51": 0, "ik57": 1, "fk39": 2}; rows = []; far = 0
    for s, f in SETS:
        R = fcv.load(f); ms = L.motions("all_" + s); assert ms.count == len(R); E = {}; ch = {1: [0, 0, 0], 2: [0, 0, 0], 4: [0, 0, 0]}; worst = (0, 0, 0, 0)
        for n, (i, r) in enumerate(sorted(R.items())):
            if n % jobs != part: continue
            T = np.unique(np.r_[np.linspace(0, r.frames - 1, 9), np.random.default_rng(i).uniform(0, r.frames - 1, 8)]).astype("f4")
            for t in T:
                a = np.array(r.eval(float(t))); b, m = L.eval(ms, i, float(t), 255); assert m.frames == r.frames and len(b) == r.nch
                d = np.abs(a - b)
                for k, (ty, _, _) in enumerate(r.ch):
                    e = d[k] if ty != 2 else abs((d[k] + 180) % 360 - 180); q = ch[ty]; q[0] = max(q[0], e); q[1] += e; q[2] += 1
                k = r.kind()
                if k not in kinds: continue
                M0 = pose.pose_ik(a) if k != "fk39" else pose.pose_fk(a); M1 = L.pose(b, kinds[k])
                if k != "fk39": assert L.hands(b) == tuple(x - 4 * j for j, x in enumerate(pose.hands(a))), hex(i)
                for j in range(16):
                    if M0[j] is None: continue
                    e = float(np.linalg.norm(M0[j][3, :3] - M1[j][3])); x = float(np.abs(M0[j][:3, :3] - M1[j][:3]).max()); q = E.setdefault(k[:2], [0, 0, 0, 0, []]); q[0] = max(q[0], e); q[1] += e; q[2] += 1; q[3] = max(q[3], x); q[4].append(e)
                    if e > worst[0]: worst = (e, i, float(t), j)
        rows.append((s, {k: (v[0], v[1], v[2], v[3], np.float32(v[4])) for k, v in E.items()}, ch, worst))
    return rows
def go(a): return motion(*a)
def run_motion(jobs):
    from multiprocessing import Pool
    with Pool(jobs) as p: R = p.map(go, [(i, jobs) for i in range(jobs)])
    for si, (s, _) in enumerate(SETS):
        for k in ("ik", "fk"):
            v = [r[si][1][k] for r in R if k in r[si][1]]
            if v: e = np.concatenate([x[4] for x in v]); print("%-4s %s  joints %7d  position error max %.4f  mean %.5f  p99.9 %.4f  | axis component max %.5f" % (s, k, len(e), e.max(), e.mean(), np.quantile(e, .999), max(x[3] for x in v)))
        c = {t: (max(r[si][2][t][0] for r in R), sum(r[si][2][t][1] for r in R) / max(1, sum(r[si][2][t][2] for r in R))) for t in (1, 2, 4)}; w = max(r[si][3] for r in R)
        print("     channels max/mean: position %.4f/%.5f units, rotation %.4f/%.5f deg, other %.4f/%.5f | worst joint: motion %X t=%.2f node %d" % (*c[1], *c[2], *c[4], *w[1:]))

def api():
    import convert_chars as C, pose; L = Lib(); lib = L.L; ms = L.motions("all_com"); bad = 0
    def ok(n, c, info=""): nonlocal bad; bad += not c; print("%-4s %s %s" % ("ok" if c else "FAIL", n, info))
    b = open(os.path.join(DATA, "lite.mot"), "rb").read(); m = Motions(); q = Buf(b[:-4]); ok("truncated file refused", lib.ct_motions_open(ctypes.byref(m), q.p, q.n) == 0); q = Buf(b"XXXX" + b[4:]); ok("wrong magic refused", lib.ct_motions_open(ctypes.byref(m), q.p, q.n) == 0)
    ok("unknown id", L.eval(ms, 0x123, 0)[0] is None); r = fcv.load("fcvdata.bin")[0x74C]; f = r.frames; v = lambda t: L.eval(ms, 0x74C, t)[0]
    ok("time wraps", np.allclose(v(f + 3.), v(3.)) and np.allclose(v(-1.), v(f - 1.))); ok("NaN / inf time is harmless", np.isfinite(v(float("nan"))).all() and np.isfinite(v(float("inf"))).all()); ok("30 channels = same upper body", np.array_equal(L.eval(ms, 0x74C, 3.5, 30)[0], v(3.5)[:30]))
    a, b_ = v(1.).copy(), v(20.).copy(); a[3:6] = 170, -170, 10; b_[3:6] = -170, 170, 30; c = a.copy(); lib.ct_motion_blend(c.ctypes.data, b_.ctypes.data, .5, len(c), 0); ok("blend goes the short way", np.allclose(c[3:6], (180, -180, 20)) and np.allclose(c[:3], (a[:3] + b_[:3]) / 2))
    x = v(5.).copy(); x[15:18] = 40, 0, 0; M0, M1 = pose.pose_ik(x), L.pose(x, 0); e = max(np.abs(M0[j][:, :3] - M1[j]).max() for j in range(16)); ok("arm out of reach", e < 3e-3, "%.5f" % e)
    root = np.array(pose.R((10, 70, -20)) @ pose.T((5, -3, 100)))[:, :3]; M2 = L.pose(v(5.), 0, root); M = L.pose(v(5.), 0); W = np.r_["1", np.r_[root].astype(float), [[0], [0], [0], [1]]]; ok("pose under a root matrix", max(np.abs((np.c_[M[j], [0, 0, 0, 1]] @ W)[:, :3] - M2[j]).max() for j in range(16)) < 2e-4)
    n = 0; tri = {}
    for f in C.figures() + [("p%d" % t,) for t in range(25, 44)]:
        c = L.figure(f[0]); n += c.count > 0
        assert c.rig == (2 if f[0][0] in "wp" else 0), f[0]
        if c.count <= 0: print("  parts missing", f[0], c.count)
    ok("every figure finds its parts", n == len(C.figures()) + 19, n)
    for name in os.listdir(DATA):
        if name.endswith(".mot"): z = L.motions(name[:-4]); T = sum(Motion.from_address(z.dir + 16 * i).size for i in range(z.count)); assert T + 32 + 16 * z.count == z.keep.n, name
    ok("every .mot opens and has no gaps", True); have = L.motions("drive"); CT = C.city_types(); miss = 0
    for c in CT:
        for t in CT[c]:
            need = C.type_motions(t, c); p = os.path.join(DATA, "t%d.mot" % t); ex = L.motions("t%d" % t) if os.path.exists(p) else None
            miss += sum(L.eval(have, i, 0)[0] is None and (ex is None or L.eval(ex, i, 0)[0] is None) for i in need)
    ok("drive.mot + tNN.mot cover every motion of every type", miss == 0, miss); print("RESULT", "OK" if not bad else "%d FAILED" % bad); return bad
if __name__ == "__main__":
    a = sys.argv[1:] or ["motion"]; build()
    if a[0] == "api": sys.exit(api())
    run_motion(int(a[a.index("--jobs") + 1]) if "--jobs" in a else 5)
