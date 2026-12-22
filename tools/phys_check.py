"""src/reference/physics_ref.c を元コード(phys_emu.py)と関数ごと・フレームごとに比較する。
準備: gcc -std=c11 -O1 -shared -o phys.dll src/reference/physics_ref.c -lm
usage: phys_check.py DLL funcs  NAME CLIP FRAMES   毎フレーム、同じ入力状態から関数を1つずつ動かして差を集計
       phys_check.py DLL follow NAME CLIP FRAMES   最初だけ合わせて以後は独立に走らせ、位置の差を見る
       phys_check.py DLL flat                      C版だけを平らな道(属性0)で走らせ、車種ごとの性能を測る
差の分母はその欄の実行中の最大値。角度は0x10000=1周の単位そのまま。
"""
import ctypes as C, sys
from phys_emu import *
import phys_emu as E
W = [("attr","i",0),("susLoad","f",8),("load","f",16),("gripMax","f",20),("traction","f",24),("drive","f",28),("side","f",32),("mu","f",40),("roll","f",44),("sus","f",48),("susV","f",52),("gap","f",56),("vforce","f",60),("over","f",64),("fBx","f",0x44),("fBz","f",0x4c),("fHx","f",0x50),("fHz","f",0x58),("errx","f",0x74),("erry","f",0x78),("errz","f",0x7c),("steer","h",0x80)]
FLD = [("hitMask","I",0x70),("posx","f",0x84),("posy","f",0x88),("posz","f",0x8c),("pitch","a",0x90),("yaw","a",0x94),("roll","a",0x98),("heading","a",0x110),("corrP","i",0x114),("corrY","i",0x118),("corrR","i",0x11c),("vx","f",0x120),("vy","f",0x124),("vz","f",0x128),("pvx","f",0x12c),("steer","h",0x138),("accel","f",0x13c),("brake","f",0x140),("gear","i",0x144),("cgShift","f",0x15c),("torque","f",0x178),("rpm","f",0x17c),("speed","f",0x180),("speedRpm","f",0x184),("axleF","f",0x18c),("axleR","f",0x190),("overAvg","f",0x194),("muF","f",0x1a8),("muR","f",0x1b4),("muAvg","f",0x1b8),("rYaw","h",0x1bc),("rRoll","h",0x1be),("rPitch","h",0x1c0),("dash","i",0x3d4),("dashT","i",0x3d8),("hop","i",0x3e0),("hopT","f",0x3e4),("grounded","i",0x3e8)] + [(f"w{i}.{n}", t, 0x1c4+0x84*i+o) for i in range(4) for n, t, o in W]
TN = [0x21c6b4,0x21c6e8,0x21c6b8,0x21c6ec,0x21c6c4,0x21c70c,0x21c6f8,0x21c6dc]
class Cell(C.Structure): _fields_ = [("g", C.c_int32), ("n", C.c_int32), ("f", C.POINTER(C.c_int32))]
class World(C.Structure): _fields_ = [("x0", C.c_int32), ("z0", C.c_int32), ("nx", C.c_int32), ("count", C.c_int32), ("size", C.c_float), ("cell", C.POINTER(Cell)), ("face", C.c_void_p), ("bounce", C.c_void_p)]
keep = []
def world():
    base = L4(0x220a60); n = L4(0x220b3c); cells = (Cell*n)(); lists = []; lo, hi = 1 << 32, 0
    for i in range(n):
        c = L4(base + 4*i)
        if c: l = [L4(c + 12 + 4*k) for k in range(L2(c + 10))]; lists.append((i, L2(c + 8), l)); lo = min([lo] + l); hi = max([hi] + l)
    face = C.create_string_buffer(bytes(mem[lo:hi + 0x4c]), hi + 0x4c - lo)
    for i, g, l in lists: a = (C.c_int32*(len(l) or 1))(*[(p - lo)//0x4c for p in l]); keep.append(a); cells[i].g = g; cells[i].n = len(l); cells[i].f = C.cast(a, C.POINTER(C.c_int32))
    bn = (C.c_float*27)(*[LF(L4(0x220b44) + 28*k) for k in range(27)]); w = World(sx(L4(0x220b24), 32), sx(L4(0x220b28), 32), L4(0x220b34), n, LF(0x220b40), cells, C.cast(face, C.c_void_p), C.cast(bn, C.c_void_p)); keep.extend([cells, face, bn, w]); return w
def tune():
    return bytearray(struct.pack("<i", L4(0x2ba380)) + b"".join(mem[a:a+4] for a in TN) + mem[0x21c7c4:0x21c7c8] + mem[L4(CAR+0x74):L4(CAR+0x74)+48] + mem[L4(CAR+0x78):L4(CAR+0x78)+48])
def cpad():
    return struct.pack("<4B7h", mem[0x2ba26a], mem[0x2ba26b], mem[0x2ba26c], 0, L2(0x2ba26e), L2(0x2ba270), L2(0x2ba276), L2(0x2ba278), L2(0x2ba286), L2(0x2ba288), L2(0x2ba28a)) + b"\0\0"
def car(): return bytearray(mem[CAR:CAR+0x450])
def buf(b): return (C.c_char*len(b)).from_buffer(b)
def get(b, t, o): return struct.unpack_from("<" + {"a": "i"}.get(t, t), b, o)[0]
def diff(t, x, y):
    if t == "a": return abs(sx((x - y) & 0xffff, 16))
    if t == "I": return bin(x ^ y).count("1")
    return abs(x - y)
stat = {}
def compare(fn, mine, ref, f):
    for n, t, o in FLD:
        x, y = get(mine, t, o), get(ref, t, o); d = diff(t, x, y); s = stat.setdefault(fn, {}).setdefault(n, [0.0, 0, 0, 0.0, 0, 0]); d = 1e30 if d != d else d
        if d > s[0]: s[0:3] = [d, x, y]; s[4] = f
        s[3] = max(s[3], abs(y)) if t == "f" else 0
        if d > (1e-3*max(1, s[3]) if t == "f" else 2 if t in "ah" else 0): s[5] += 1
def flat(dll):
    q = struct.pack("<5f", 0, 1, 0, 0, 1e6) + struct.pack("<12f", -4e4, 0, -4e4, 4e4, 0, -4e4, 4e4, 0, 4e4, -4e4, 0, 4e4) + struct.pack("<2i", 0, 4)
    face = C.create_string_buffer(q, 0x4c); ix = (C.c_int32*1)(0); n = 600; cells = (Cell*(n*n))()
    for c in cells: c.g = c.n = 1; c.f = C.cast(ix, C.POINTER(C.c_int32))
    bn = (C.c_float*27)(); w = World(-300, -300, n, n*n, 140.0, cells, C.cast(face, C.c_void_p), C.cast(bn, C.c_void_p))
    def run(id, frames, ctl):
        """ctl(f) -> (steer, accel, brake, bits)"""
        b, t = bytearray(0x450), bytearray(len(T0)); dll.carInit(buf(b), buf(t), id); struct.pack_into("<i", b, 0x58, 1); struct.pack_into("<f", b, 0x8c, -3.9e4); struct.pack_into("<f", b, 0xa4, -3.9e4); o = 0; out = []
        for f in range(frames):
            s, a, k, v = ctl(f); g = []
            for m in (1, 2, 4): g.append((int(bool(v & m)), int(bool(v & m and not o & m)), int(bool(o & m and not v & m))))
            o = v; p = bytearray(struct.pack("<4B7h", s, a, k, 0, g[0][0], g[0][1], g[1][0], g[1][1], *g[2]) + b"\0\0"); dll.carFrame(buf(b), buf(t), C.byref(w), buf(p))
            out.append((get(b, "f", 0x180), get(b, "f", 0x84), get(b, "f", 0x88), get(b, "f", 0x8c), get(b, "i", 0x94), get(b, "i", 0x110), get(b, "i", 0x144), get(b, "i", 0x3d4), get(b, "i", 0x3e8)))
        return out
    T0 = bytes(4*9 + 96 + 4); K = 17.28
    dash = lambda f: (128, 0, 0, 0) if f < 60 else (128, 0, 0, 1) if f < 62 else (128, 255, 0, 1)
    def chain(f):      # 95フレームごとに アクセルを離す→R→D+アクセル
        k = (f - 60) % 95; return (128, 0, 0, 0) if f < 60 else (128, 0, 0, 2) if k < 3 and f > 100 else (128, 0, 0, 1) if k < 5 else (128, 255, 0, 1)
    sec = lambda o, k, s: next((f - s for f, v in enumerate(o) if f >= s and v[0]*K >= k), None)
    print("車  通常最高 0→60/100到達frame | ダッシュ 60/100到達 90f後速度 | 連続ダッシュ最高 | ホップ高 滞空f 短押し/長押し | 100km/hからの制動f")
    for id in range(15):
        a = run(id, 1500, lambda f: (128, 0, 0, 0) if f < 60 else (128, 255, 0, 1)); d = run(id, 400, dash); c = run(id, 1500, chain); h = []
        for hold in (2, 14):
            z = run(id, 200, lambda f: (128, 0, 0, 4 if 60 <= f < 60 + hold else 0)); y0 = z[55][2]; h.append(f"{max(v[2] for v in z) - y0:.1f} {sum(1 for v in z[60:] if not v[8])}")
        top = run(id, 900, lambda f: (128, 0, 0, 0) if f < 60 else (128, 255, 0, 1) if f < 500 else (128, 0, 255, 1)); v0 = next((f for f in range(500, 900) if top[f][0]*K <= 100), None); v1 = next((f for f in range(500, 900) if top[f][0]*K <= 1), None)
        print(f"{id:2d} {max(v[0] for v in a)*K:6.0f} {sec(a,60,60)}/{sec(a,100,60)} | {sec(d,60,62)}/{sec(d,100,62)} {d[151][0]*K:.0f} | {max(v[0] for v in c)*K:.0f} | {' / '.join(h)} | {v1 - v0 if v0 and v1 else None}  初期高{a[55][2]:.2f}")
    return
def main():
    dll = C.CDLL(os.path.abspath(sys.argv[1]))
    if sys.argv[2] == "flat": return flat(dll)
    mode, name, k, N = sys.argv[2], sys.argv[3], int(sys.argv[4]), int(sys.argv[5])
    c0, f0, inp, _ = clip(name, k); w = world(); wp = C.byref(w)
    fns = {0x227b0: ("padApply", "cp"), 0x1eae0: ("tricks", "ctp"), 0x1f1d0: ("slip", "c"), 0x1cf90: ("engine", "ctp"), 0x1df20: ("wheelForces", "ct"), 0x1f430: ("orientation", "c"), 0x1fbf0: ("collideAndIntegrate", "ctw"), 0x21a00: ("cornerCorrection", "ct"), 0x21b10: ("recover", "ctw")}
    if mode == "funcs":
        real = E.call; pend = []
        # 元コードの各関数の入口で状態を写し、Cを実行し、戻り番地で比較する
        def enter(a):
            def h(arg):
                n, sig = fns[a]; b, t, p = car(), tune(), bytearray(cpad()); m = {"c": buf(b), "t": buf(t), "p": buf(p), "w": wp}
                getattr(dll, n)(*[m[q] for q in sig]); del m; ret = L4(r[4]); pc = a; hooks.pop(a)
                while not (pc == ret and r[4] > sp0):
                    hk = hooks.get(pc)
                    if hk: c = hk(lambda k: L4(r[4] + 4*k)) or 0; pc = L4(r[4]); r[4] += 4 + c; continue
                    q = blocks.get(pc)
                    if not q: q = blocks[pc] = trans(pc)
                    pc = q()
                hooks[a] = h; compare(n, b, car(), cur[0])
                if "t" in sig:
                    for i, g in enumerate(tune()[4:36:4]): pass
                    a1, a2 = struct.unpack_from("<8f", t, 4), struct.unpack_from("<8f", tune(), 4); s = stat[n].setdefault("tune", [0.0, 0, 0, 0.0, 0, 0]); d = max(abs(x-y) for x, y in zip(a1, a2)); s[5] += d > 1e-3
                    if d > s[0]: s[0:3] = [d, a1, a2]; s[4] = cur[0]
                r[4] -= 4; S4(r[4], ret)
            def g(arg):
                nonlocal_sp[0] = r[4]; return h(arg)
            sp0 = 0
            def hh(arg):
                nonlocal sp0; sp0 = r[4]; return h(arg)
            return hh
        nonlocal_sp = [0]; cur = [0]
        for a in fns: hooks[a] = enter(a)
        for f in range(N): cur[0] = f; pad(*inp(f0 + f)); step()
        for fn, d in stat.items():
            bad = {n: s for n, s in d.items() if s[5]}
            print(f"{fn}: {len(d)-len(bad)}/{len(d)}欄一致" + "".join(f"\n   {n:12s} 外れ{s[5]:4d}/{N} 最大差{s[0]:.5g} (C {s[1]} / 元 {s[2]}) frame {s[4]}" for n, s in sorted(bad.items(), key=lambda q: -q[1][5])[:14]))
    else:
        b, t = car(), tune()
        for f in range(N):
            pad(*inp(f0 + f)); p = bytearray(cpad()); q = [buf(b), buf(t), buf(p)]; dll.carFrame(q[0], q[1], wp, q[2]); del q; step(); e = car()
            if (f + 1) % 15 == 0 or f == 0:
                g = lambda x, o: struct.unpack_from("<3f", x, o)
                d = math.dist(g(b, 0x84), g(e, 0x84)); print(f"{f+1:4d} 位置差 {d:8.3f}  元({', '.join(f'{v:.1f}' for v in g(e,0x84))}) 速度 C {get(b,'f',0x180):.3f} 元 {get(e,'f',0x180):.3f} yaw差 {diff('a', get(b,'a',0x94), get(e,'a',0x94))} 状態 C {get(b,'i',0x3d4)}/{get(b,'i',0x3e0)}/{get(b,'i',0x144)} 元 {get(e,'i',0x3d4)}/{get(e,'i',0x3e0)}/{get(e,'i',0x144)}")
if __name__ == "__main__": main()
