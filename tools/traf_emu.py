"""一般車の処理を default.xbe の元コードのまま Python 上で動かす(phys_emu.py を利用)。
usage: traf_emu.py ac|lv|sa FRAMES [LINE POINT]   自車は線の上を毎フレーム SPEED で動く点として与える
1フレーム = 0x19D70(1) 占有表 → 0x87440 の生成部 → 0x884C0 の車リスト更新。音・描画・当たり判定・歩行者は空。"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import phys_emu as E
from phys_emu import *
HP = 0x1000000; OBJ = 0x1100000; OSZ = 0x180; SPL = 0x1200000; MGR = 0x11F0000; PEVB = 0x11E0000     # 0x400000 からは衝突データ
free = []; order = []; heap = [HP]; NAME = ["AC", "LV", "SA"]
def h_malloc(a):
    n = (a(1) + 15) & ~15; r[0] = heap[0]; mem[heap[0]:heap[0] + n] = bytes(n); heap[0] += n; return 4
def h_new(a):
    p = free.pop(); mem[p:p + OSZ] = bytes(OSZ); S4(p + 0x14, a(2)); order.append(p); r[0] = p; return 8
def h_del(a): order.remove(a(1)); free.append(a(1)); return 4
def nul(n): return lambda a: n
def h_rand(a): r[0] = 0x100
hooks.update({0x88570: h_malloc, 0x88720: h_new, 0x88860: h_del, 0xe581f: h_rand, 0x188b0: nul(16), 0x18990: nul(4), 0x25970: nul(0), 0x258d0: nul(0),
              0x5bc90: nul(4), 0x5ba10: nul(0), 0x4bf60: nul(0), 0x4cc40: nul(0), 0x4ca40: nul(0), 0x81530: nul(0), 0x86340: nul(0), 0x4cef0: nul(0), 0x18820: nul(0), 0x19d20: nul(0)})
def init(city, pev=False, seed=1):
    boot(city); heap[0] = HP; order.clear(); free[:] = [OBJ + OSZ * i for i in reversed(range(110))]
    S4(0x2d1ea0, MGR); S4(0x2d1ea4, MGR); S4(0x2283e8, SPL); S4(0x2bb290, 0); S4(0x1c9868, seed); S4(0x2ba370, 1); S4(0x223590, 1); S4(0x2ba390, 0)
    d = open(os.path.join(ROOT, f"extracted/Media/Spline/SPL_{NAME[city]}.bin"), "rb").read(); mem[SPL + 0x2000:SPL + 0x2000 + len(d)] = d
    r[0] = city; call(0x3b2c0, eax=city); call(0x85f20, 0); call(0x178b0)
    S4(0x21aa84, 0); S4(0x21b508, 0); S4(0x21b830, 0xffffffff); S4(0x2cbe74, 0); SF(0x2cce7c, 1300.0); S4(0x2d1e60, CAR); S4(0x2cbe84, 0); S4(0x2d1e4c, 0); S4(0x2d1e38, 0)
    d = open(os.path.join(ROOT, f"extracted/Media/People/PEV_{NAME[city]}.bin"), "rb").read() if os.path.exists(os.path.join(ROOT, f"extracted/Media/People/PEV_{NAME[city]}.bin")) else b""
    if pev: mem[PEVB:PEVB + len(d)] = d
    S4(0x2cbe78, PEVB)
    S4(0x2d1e40, 0); r[0] = 0; call(0x86de0, 0, 0, eax=0)
    if pev: call(0x86690, 0x2d1e70, eax=0)
def setpos(p, yaw):
    """0x874FE 以降と同じ: 自車位置 2D1E64 と、前方225の中心 2D1E70"""
    for i in range(3): SF(0x2d1e64 + 4*i, p[i]); SF(CAR + 0x84 + 4*i, p[i])
    a = yaw * math.pi / 32768
    for i, v in enumerate((p[0] + 225*math.sin(a), p[1], p[2] + 225*math.cos(a))): SF(0x2d1e70 + 4*i, v)
def mark():
    """0x19D70(1) の先頭部分(占有表の消去と記入)。描画部分は含まない"""
    st.clear(); call(0x85f20, 2); n = L4(0x21b508)
    for k in range(n):
        c = L4(0x21c330 + 8*k)
        if L1(c + 0x8c) & 0x10: continue
        call(0x85fe0, L4(c + 0x98), L4(c + 0x9c))
        if sx(L4(c + 0x80), 32) >= 0x11:
            S4(0x11D0000, L4(c + 0x98)); S4(0x11D0004, (L4(c + 0x9c) - 1) & 0xffffffff); call(0x3b1e0, 0x11D0000, 0x11D0004, 0); call(0x85fe0, L4(0x11D0000), L4(0x11D0004))
    S4(0x21b508, 0)
def spawn(run, pev=False):
    if run: st.clear(); call(0x86de0, 0x2d1e70, 1300.0, eax=1)
    if pev: st.clear(); call(0x86690, 0x2d1e70, eax=1)
def update():
    for p in list(order):
        if p in order: st.clear(); call(L4(p + 0x14), p)
def pts(line):
    e = SPL + 12*line; n = L4(L4(e + 4)); return np_pts(L4(e), n)
def np_pts(a, n): return [struct.unpack_from("<3f", mem, a + 12*i) for i in range(n)]
if __name__ == "__main__":
    c = NAME.index(sys.argv[1].upper()); N = int(sys.argv[2]); ln = int(sys.argv[3]) if len(sys.argv) > 3 else 5; k = int(sys.argv[4]) if len(sys.argv) > 4 else 20
    import time; t0 = time.time(); init(c); P = pts(ln)
    for f in range(N):
        p = P[k]; q = P[k + 1]; setpos(p, int(math.atan2(q[0] - p[0], q[2] - p[2]) * 32768 / math.pi)); mark(); spawn(f >> 1 & 1); update()
        if f % 20 == 0 or f == N - 1:
            print(f, len(order), f"{time.time()-t0:.1f}s", [(sx(L4(o+0x80),32), L4(o+0x98), L4(o+0x9c), round(LF(o+0xfc), 2), L4(o+0x90)) for o in order[:6]])
