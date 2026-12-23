"""付属リプレイ(Media/Replay)を元のコードで動かし、車の動きを読み取って、replay_ref.c で再生できる .rpy にする。説明: docs/REPLAY.md
付属の記録は「場面の初めの車の写し + 入力」だけで、移植版の物理では元の走りからずれる。そこで元の 0x23850(車)と 0x272A0(壁)を
tools/phys_emu.py で PC 上で1フレームずつ動かし、結果の位置と向きを記録する。DC では物理を計算しない。
usage: convert_replay.py trace [名前...]    build/work_replay/trace/名前.npz を作る(約2分、24プロセス)
       convert_replay.py pack DLL           build/work_replay/*.rpy を作る。DLL は gcc -std=c99 -O2 -shared -DRPY_ENC=0 -o DLL src/reference/replay_ref.c src/reference/replay_act.c -lm
名前: ADV_AC ADV_LV ADV_SA(デモ)、END_AC_0 .. END_SA_3(エンディング)
"""
import sys, os, struct, math, time, ctypes as C, multiprocessing as mp
import numpy as np
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); sys.path.insert(0, os.path.join(ROOT, "tools"))
RP = os.path.join(ROOT, "extracted", "Media", "Replay"); OUT = os.path.join(ROOT, "build", "work_replay")
NAMES = [f"ADV_{c}" for c in ("AC", "LV", "SA")] + [f"END_{c}_{i}" for c in ("AC", "LV", "SA") for i in range(4)]
ADV_TAB = {"AC": 0x1ce628, "LV": 0x1cf208, "SA": 0x1cfde8}; ADV_END, END_END = 0x12a46c, 0x12e280; CITY = {"AC": 0, "LV": 1, "SA": 2}
# 1フレームの欄。i=整数
FIELDS = [("px",0x84,"f"),("py",0x88,"f"),("pz",0x8c,"f"),("rx",0x90,"i"),("ry",0x94,"i"),("rz",0x98,"i"),("vx",0x120,"f"),("vy",0x124,"f"),("vz",0x128,"f"),("speed",0x180,"f"),("rpm",0x17c,"f"),
    ("accel",0x13c,"f"),("brake",0x140,"f"),("heading",0x110,"i"),("steer",0x138,"h"),("yawRate",0x1bc,"h"),("gear",0x144,"i"),("dash",0x3d4,"i"),("dashT",0x3d8,"i"),("hop",0x3e0,"i"),("grounded",0x3e8,"i"),("state",0x58,"i"),
    ("axleF",0x18c,"f"),("axleR",0x190,"f"),("slipF",0x1a4,"f"),("slipR",0x1b0,"f"),("hit",0x20,"u")] + [(f"sus{k}",0x1c4+0x84*k+0x30,"f") for k in range(4)] + [(f"attr{k}",0x1c4+0x84*k,"i") for k in range(4)]
COL = {n: i for i, (n, _, _) in enumerate(FIELDS)}
def exe(a, n):
    from xbe import XBE
    x = exe.x = getattr(exe, "x", None) or XBE(os.path.join(ROOT, "extracted", "default.xbe")); return x.d[x.off(a):x.off(a)+n]
def table(name):
    """場面の表。[(開始, 種類, 写し, カメラ, 客, 客の値1, 2), ...] と終わりのフレーム"""
    kind, city = name.split("_")[:2]
    if kind == "ADV": d = exe(ADV_TAB[city], 40*76); end, = struct.unpack("<i", exe(ADV_END + 4*CITY[city], 4))
    else: d = open(f"{RP}/recChgDataEnd{name[4:]}.bin", "rb").read(); end, = struct.unpack("<i", exe(END_END + 4*CITY[city], 4))
    rows = [struct.unpack_from("<7i", d, 40*i) for i in range(len(d)//40)][1:]; out = []
    for r in rows:
        if r[0] >= end or r[1] == 1 or (out and r[0] <= out[-1][0]): break
        out.append(r)
    return out, end
def scene(a):
    """1場面を元のコードで動かす。0番目は写しそのもの、k番目は k 回動かした後"""
    name, start, n, kind, clip = a
    import emu_ext, phys_emu as E, hit_check as H
    city = name[4:6]; c = open(f"{RP}/RPY_CAR_{name}.bin", "rb").read()[clip*0x460:(clip+1)*0x460]; d = open(f"{RP}/RPY_DATA_{name}.bin", "rb").read(); car, = struct.unpack_from("<I", c)
    if hasattr(scene, "m"): E.mem[:] = scene.m; E.hooks.clear(); E.hooks.update(scene.h); E.r[:] = [0]*8         # 前の場面の状態を残さない
    else: scene.m = bytes(E.mem); scene.h = dict(E.hooks)
    E.boot(CITY[city]); E.S4(0x2ba380, car); E.call(0x22fa0); keep = [(o, E.L4(E.CAR + o)) for o in (0x2c, 0x30, 0x74, 0x78, 0x7c, 0x80)]; E.mem[E.CAR:E.CAR+0x450] = c[0x10:]
    for o, v in keep: E.S4(E.CAR + o, v)
    H.wire(E, city, car); E.S4(E.CAR + 0x2c, E.CAR + 0x34); E.call(0x258d0, E.CAR, 0); ang = E.LF(0x12a718)
    path = None
    if kind == 2:       # 車が決まった線の上を動く場面(0x51390, 0x506B0, 0x507B0)。通常のデモではカメラも決まった線(0x513E0)
        end = name[:3] == "END"; heap = [0x1000000]
        def alloc(a): heap[0] += a(1) + 31 & ~31; r = heap[0] - (a(1) + 31 & ~31); E.r[0] = r
        def load(a):    # 0xA2B80(行き先, 名前, 大きさ)
            q = bytes(E.mem[a(2):a(2)+80]).split(b"\0")[0].decode().split("\\", 1)[1].replace("\\", "/"); b = open(os.path.join(ROOT, "extracted", q), "rb").read()[:a(3)]; E.mem[a(1):a(1)+len(b)] = b; E.r[0] = len(b)
        E.hooks[0xaa640] = E.hooks[0xe5279] = alloc; E.hooks[0xa2b80] = load; E.hooks[0xa7430] = lambda a: 16; E.hooks[0xa7500] = lambda a: 4; E.S4(0x2d3740, 0); E.S4(0x2ba370, 1 if end else 0); E.S4(0x2ba388, 1 if end else 0)
        def powh(a): y = E.st.pop(); x = E.st.pop(); E.st.append(max(x, 0.0) ** y)
        def modh(a): y = E.st.pop(); x = E.st.pop(); E.st.append(math.fmod(x, y))
        E.hooks[0xe5e24] = powh; E.hooks[0xe60f6] = modh; E.call(0x150a0, 0x3f0000)
        if not end: E.S4(0x2ba3a0, 0x1010000); E.S4(0x2ba3b4, 0x1012000); E.call(0x50490, CITY[city]); E.call(0x511a0)
        E.call(0x51390); E.call(0x506b0); path = []
    def cam():
        E.st.clear(); E.call(0x50700, 1); E.st.clear(); E.call(0x513e0); path.append([E.LF(x + 4*k) for x in (0x21a0dc, 0x21a124) for k in range(3)] + [E.LF(0x21a0b8)]); E.st.clear(); E.call(0x16330)
    get = lambda: [struct.unpack_from("<" + {"f":"f","i":"i","h":"h","u":"I"}[t], E.mem, E.CAR + o)[0] for _, o, t in FIELDS]
    out = [get()]; s, co = math.sin, math.cos
    for f in range(n):
        if kind == 2: cam()
        E.pad(*struct.unpack_from("<4B", d, 80 + 4*(start + f))); E.step()
        w = [x*ang for x in struct.unpack_from("<3i", E.mem, E.CAR + 0x90)]; sx, cx, sy, cy, sz, cz = s(w[0]), co(w[0]), s(w[1]), co(w[1]), s(w[2]), co(w[2])
        struct.pack_into("<6f", E.mem, E.CAR + 0x34, cx*sy, -sx, cx*cy, -sz*cy + cz*sx*sy, cz*cx, sz*sy + cz*sx*cy)      # 描画行列を作る処理(省いてある)が入れる値
        E.st.clear(); E.call(0x272a0); out.append(get())
    if kind == 2: cam()
    return name, start, car, np.array(out, np.float64), path
def trace(names):
    os.makedirs(OUT + "/trace", exist_ok=True); jobs = []; t0 = time.time(); got = {n: {} for n in names}
    for n in names:
        rows, end = table(n)
        for i, r in enumerate(rows):
            jobs.append((n, r[0], (rows[i+1][0] if i + 1 < len(rows) else end) - r[0], r[1], r[2]))
    with mp.Pool(int(os.environ.get("JOBS", min(24, mp.cpu_count())))) as p:
        for n, s, car, a, cam in p.imap_unordered(scene, sorted(jobs, key=lambda j: -j[2])): got[n][s] = (car, a, cam)
    for n in names:
        ks = sorted(got[n]); np.savez_compressed(f"{OUT}/trace/{n}.npz", start=np.array(ks), car=np.array([got[n][k][0] for k in ks]), n=np.array([len(got[n][k][1]) for k in ks]), data=np.concatenate([got[n][k][1] for k in ks]),
            **{f"cam{k}": np.array(got[n][k][2]) for k in ks if got[n][k][2]})
        print(n, "場面", len(ks), "フレーム", sum(len(got[n][k][1]) - 1 for k in ks), "車種", sorted({got[n][k][0] for k in ks}), flush=True)
    print(f"{time.time()-t0:.0f}秒")
class Car(C.Structure):         # RpyCar
    _fields_ = [("car",C.c_int32),("pos",C.c_float*3),("rot",C.c_int32*3),("sus",C.c_float*4),("axle",C.c_float*2),("rpm",C.c_float),("slip",C.c_float*2),("steer",C.c_int32),("accel",C.c_int32),("brake",C.c_int32),
        ("gear",C.c_int32),("dash",C.c_int32),("dashLeft",C.c_int32),("hop",C.c_int32),("grounded",C.c_int32),("attr",C.c_int32*4),("hit",C.c_uint32),("aux",C.c_int32*4),("vel",C.c_float*3),("speed",C.c_float),("heading",C.c_int32),("yawRate",C.c_int32),("spin",C.c_float*2)]
class Rec(C.Structure):         # RpyRec
    _fields_ = [("mem",C.c_void_p),("cap",C.c_uint32),("head",C.c_uint32),("count",C.c_uint32),("mode",C.c_int32),("full",C.c_int32),("tick",C.c_uint32),("bit",C.c_uint32),("open",C.c_int32),("n",C.c_int32),("have",C.c_int32),("wait",C.c_int32),
        ("last",Car),("hits",C.c_uint32),("p1",C.c_int32*24),("p2",C.c_int32*24),("mean",C.c_int32*24),("next",C.c_int32*24),("city",C.c_int32),("gameMode",C.c_int32),("score",C.c_int32),("user",C.c_uint32*4),("cam",C.c_uint8),("camPos",C.c_float*3),("track",C.c_uint16),("bad",C.c_uint32),("step",C.c_int32),("acts",C.c_void_p)]
def ground(city, x, y, z):      # 元の地面の検索 0x2A2D0。y 以下で最も高い面
    import emu_ext, phys_emu as E
    if getattr(ground, "city", None) != city: E.boot(city); ground.city = city
    a = 0x11D0010; struct.pack_into("<3f", E.mem, a, x, y, z); E.st.clear(); E.call(0x2a2d0, a, 0.0); q = E.r[0]; assert E.sx(E.L4(q + 0x1c), 32) != -1; return E.LF(q + 0x18)
def lib(dll):
    L = C.CDLL(os.path.abspath(dll)); L.rpyRecInit.argtypes = [C.c_void_p, C.c_void_p, C.c_size_t, C.c_int]; L.rpyRecTick.argtypes = [C.c_void_p, C.c_void_p, C.c_int]; L.rpyRecEnd.argtypes = [C.c_void_p]; L.rpySaveSize.argtypes = [C.c_void_p]; L.rpySaveSize.restype = C.c_size_t
    L.rpySaveRead.argtypes = [C.c_void_p, C.c_size_t, C.c_void_p, C.c_size_t]; L.rpySaveRead.restype = C.c_size_t; L.rpyOpen.argtypes = [C.c_void_p, C.c_void_p, C.c_size_t]; L.rpySeek.argtypes = [C.c_void_p, C.c_float, C.c_void_p]; L.rpyAdvance.argtypes = L.rpySeek.argtypes; return L
def fill(o, car, v, aux):
    f = dict(zip(COL, v)); i = lambda n: int(f[n]); h = i("hit"); o.car = car
    for k in range(3): o.pos[k] = f["p" + "xyz"[k]]; o.rot[k] = i("r" + "xyz"[k])
    for k in range(4): o.sus[k] = f[f"sus{k}"]; o.attr[k] = i(f"attr{k}"); o.aux[k] = aux[k]
    o.axle[0], o.axle[1], o.rpm, o.slip[0], o.slip[1] = f["axleF"], f["axleR"], f["rpm"], f["slipF"], f["slipR"]
    o.steer = i("steer"); o.accel = int(f["accel"]*255 + .5); o.brake = int(f["brake"]*255 + .5); o.gear, o.dash, o.dashLeft, o.hop, o.grounded = i("gear"), i("dash"), i("dashT"), i("hop"), i("grounded")
    o.hit = bool(h & 0xfffffe) | bool(h & 0x3f000000) << 1 | bool(h & 0x40000000) << 2 | bool(h & 0x80000000) << 3
VIEW = {1: 1, 3: 2, 4: 3}      # 元の切り替え表のカメラ → RPC_SPIN, RPC_RANDOM, RPC_FIXED。線の上のカメラは RPC_PATH=4
TSTEP = 4
def pack(dll):
    import zlib; L = lib(dll); tot = 0
    for n in NAMES:
        z = np.load(f"{OUT}/trace/{n}.npz"); rows, end = table(n); mem = (C.c_uint32*(1 << 18))(); r = Rec(); o = Car(); assert C.sizeof(Rec) == 672, "RpyRec changed"; L.rpyRecInit(C.byref(r), mem, C.sizeof(mem), 1); r.city = CITY[n[4:6]]; r.gameMode = n[:3] == "END"
        cams = open(f"{RP}/recCamPos{n[:1] + n[1:3].lower()}{n[4:]}.bin", "rb").read() if n[:3] == "END" else b""; r.tick = rows[0][0]; at = 0; tr = []; pt = []; fix = []
        for i, (row, car, m) in enumerate(zip(rows, z["car"], z["n"])):
            d = z["data"][at:at+m].copy(); at += m
            if row[1] == 2:     # 線の上の場面。写しは線の始まりと違う所にあり、初めの数フレームは高さが写しのまま(地面の下や空中)なので、地面に着いた時の姿勢にする
                d[0, 0], d[0, 2], d[0, 4] = 2*d[1, 0] - d[2, 0], 2*d[1, 2] - d[2, 2], d[1, 4]; y, g = COL["py"], COL["grounded"]
                k = next(k for k in range(8, m) if d[k, g] and d[k-1, g] and abs(d[k, y] - d[k-1, y]) < 2); keep = [COL[q] for q in ("rz", "rx", "py", "vy", "grounded", "sus0", "sus1", "sus2", "sus3", "attr0", "attr1", "attr2", "attr3")]; d[:k, keep] = d[k, keep]; fix.append(k); up = d[k, y] - ground(r.city, *d[k, :3])
                for j in range(k - 1, -1, -1): d[j, y] = ground(r.city, d[j, 0], d[j+1, y] + 15, d[j, 2]) + up
            key = f"cam{row[0]}"; assert int(z["start"][i]) == row[0] == r.tick; r.cam = VIEW[row[3]]; r.track = 0; r.camPos[:] = struct.unpack_from("<3f", cams, 12*(i + 1)) if cams else (0, 0, 0)     # 番号は表の先頭の行(捨てた行)を 0 と数える
            if key in z and n[:3] == "ADV":
                q = z[key]; j = (len(q) - 1)//TSTEP*TSTEP; h = len(q) - 1 - j; end_ = q[j] + (q[-1] - q[j])*TSTEP/h if h else None; q = q[::TSTEP]; q = np.vstack([q, end_]) if h else q; tr.append(struct.pack("<IIHHf", row[0], len(pt), len(q), TSTEP, q[0][6])); pt += [list(x[:6]) for x in q]; r.cam = 4; r.track = len(tr)
            for k in range(m - 1 + (i == len(rows) - 1)): fill(o, int(car), d[k], (row[4], row[5], row[6], i)); L.rpyRecTick(C.byref(r), C.byref(o), k == 0)
        L.rpyRecEnd(C.byref(r)); size = L.rpySaveSize(C.byref(r)); b = C.create_string_buffer(size); assert L.rpySaveRead(C.byref(r), 0, b, size) == size and not r.full and not r.bad; b = bytearray(b.raw)
        if tr:
            struct.pack_into("<2I", b, 40, len(b), len(tr)); b += b"".join(tr) + np.array(pt, "<f4").tobytes(); struct.pack_into("<2I", b, 4, len(b), 0); struct.pack_into("<I", b, 8, zlib.crc32(b))
        open(f"{OUT}/{n}.rpy", "wb").write(b); tot += len(b); blocks = (size - 64) // 1024; print(f"{n}  {len(b):6d} バイト  区画 {blocks}  場面 {len(rows)}  カメラの線 {len(tr)}  {end - rows[0][0]} フレーム  直した初めのフレーム {fix}")
    print("合計", tot)
if __name__ == "__main__":
    if len(sys.argv) < 2: sys.exit(__doc__)
    if sys.argv[1] == "trace": trace(sys.argv[2:] or NAMES)
    if sys.argv[1] == "pack": pack(sys.argv[2])
