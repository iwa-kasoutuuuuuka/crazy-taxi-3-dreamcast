"""客の表示用のファイル(src/dc/passenger.c が読む)。モーションの束: 使う番号は src/reference/passenger_tab.h の表から集める(先に convert_passenger.py)。形は .mot (docs/CHARS.md)。
usage: convert_pass_mot.py [OUTDIR=build/data/pass]
  pw.mot  常駐: 待つ、よける、走る、乗り込む、座る
  ps.mot  1人客が乗っている間と降りる時
  pg.mot  2〜4人組が乗っている間と降りる時。これに加えて種別ごとの gNN.mot (降り方とチップの身振り)
  cNN[a-d].pak  build/data/chars の同名と同じ形(ctpack.h 版1)。違い: 部品が先でテクスチャが最後、file_size = テクスチャの前まで、小さい色表(small_vq.py)"""
import concurrent.futures as F, glob, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import convert_chars as C, small_vq as V
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(R, "build", "data", "pass")
T = open(os.path.join(R, "src", "reference", "passenger_tab.h"), encoding="utf-8").read()
def tab(n): return re.search(r"PG_TAB \w+ PG_%s(?:\[[^\]]*\])+ = \{(.*?)\};" % n, T, re.S).group(1)
def ids(*L): return {int(x, 16) for n in L for x in re.findall(r"0x[0-9A-Fa-f]+", tab(n))} - {0, 0xFFFFFFFF}
def pairs(n): return [tuple(map(int, x)) for x in re.findall(r"\{(\d+),(\d+)\}", tab(n))]
num = lambda s: int(s, 0); OTH = [num(x) for x in re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", tab("OTHERS"))]; REC = [[num(x) for x in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", tab("REC"))]
def recs(L, others=False):
    r = set()
    for a, n in L:
        for q in REC[a:a + n]: r |= {q[0]} | (set(OTH[q[2]:q[2] + 3]) if others and q[2] >= 0 else set())
    return r - {0}
RUN = re.findall(r"0x[0-9A-Fa-f]+|\b\d+\b", tab("RUN")); COM = pairs("COMMON"); LAST = pairs("LAST"); AFTER = pairs("AFTER"); EXIT = pairs("EXIT"); IDS = [num(x) for x in re.findall(r"0x[0-9A-Fa-f]+", tab("IDS"))]
SRC = open(os.path.join(R, "src", "reference", "passenger_ref.c"), encoding="utf-8").read(); lit = lambda a, b: {int(x, 16) for x in re.findall(r"0x[0-9A-F]{5}\b", SRC[SRC.index(a):SRC.index(b)])}
common = lambda S: {IDS[k] for s in (0, 1) for q in S for a, n in [COM[6 * s + q]] for k in range(a, a + n)}
PW = ids("WAIT1A", "WAIT1B", "WAIT2", "WAIT3", "WAVE", "IDLE_A", "IDLE_B", "EVADE_L", "EVADE_R", "BOARD", "SIT") | {num(x) for x in RUN[45:]} - {0} | {0x4BA50}
PS = ids("POINT", "SCARE", "SCARE2", "TIP", "LATE2", "LATE3", "LATE6", "FLEE") | {num(re.findall(r"0x[0-9A-Fa-f]+", tab("BACK"))[0])} | {0xE73C8, 0xF0A40, 0xED774} | common([0]) | recs([LAST[0], LAST[6]]) | recs(AFTER)
PG = ids("POINT_G", "SCARE_G", "SCARE2_G", "TIP", "LATE0_G", "LATE2_G", "LATE3_G", "LATE4_G", "LATE5_G", "LATE6_G", "FLEE_G", "BACK", "OTH3", "OTH4") | lit("static int moveMotion", "static void riding") | common(range(6)) | recs(pairs("SLOW"), True) | recs([AFTER[1], AFTER[4]])
def pack(a):
    src, out = a; V.D = os.path.join(out, "_tmp"); n = os.path.basename(src); os.makedirs(V.D, exist_ok=True); open(os.path.join(V.D, n), "wb").write(open(src, "rb").read()); V.run(n); q = os.path.join(V.D, "vq", n); b = open(q, "rb").read(); os.remove(q); os.remove(os.path.join(V.D, n))
    h = list(struct.unpack_from("<I2H4s8I", b)); nc, cd, nt, td, to, tl, co = h[5:12]; assert td < to < co and cd < to
    geo = bytearray(b[:to]) + b[co:]; geo += bytes(-len(geo) % 32); mv = co - to; tex = b[to:to + tl]
    for k in range(nc): o, = struct.unpack_from("<I", geo, cd + 64 * k + 32); assert o >= co and o % 32 == 0; struct.pack_into("<I", geo, cd + 64 * k + 32, o - mv)
    struct.pack_into("<I", geo, 12, len(geo)); struct.pack_into("<3I", geo, 32, len(geo), len(tex), co - mv); open(os.path.join(out, n), "wb").write(geo + tex + bytes(-len(tex) % 32)); r = [(struct.unpack_from("<I", geo, td + 32 * i + 4)[0] + 31) & ~31 for i in range(nt)]
    return n, len(geo), sum(r), len(geo) + len(tex) + (-len(tex) % 32), nt, nc
if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True); CT = C.city_types(); G = re.findall(r"\{\{(.*?)\},(-?\d+)\}", tab("GESTURE")); tot = 0; sz = []
    w = lambda n, L: C.write_motions(os.path.join(OUT, n + ".mot"), L)
    com = C.rec("com")
    for n, S in (("pw", PW), ("ps", PS - PW), ("pg", PG - PW)): miss = [hex(i) for i in S if i not in com]; assert not miss, (n, miss); b = w(n, [(i, "com") for i in S]); tot += b; print(n, len(S), "motions", b, "bytes")
    for c in CT:
        for t in sorted(CT[c]):
            if t < 60 or t > 106: continue
            S = recs(EXIT[12 * (t - 60):12 * (t - 60) + 12], True) | {int(x, 16) for q in G[4 * (t - 60) + 1:4 * (t - 60) + 4] for x in re.findall(r"0x[0-9A-Fa-f]+", q[0])}; S -= PW | PG | {0, 0xFFFFFFFF}; loc = C.rec(c); L = [(i, "com" if i in com else c) for i in S]; assert all(i in com or i in loc for i in S), t
            if L: b = w("g%d" % t, L); sz.append((b, t, c)); tot += b
    sz.sort(); print("gNN:", len(sz), "files, min/median/max", sz[0], sz[len(sz) // 2], sz[-1], "sum", sum(x[0] for x in sz)); print("total", tot)
    with F.ProcessPoolExecutor(int(os.environ.get("JOBS", 6))) as x: P = list(x.map(pack, [(f, OUT) for f in sorted(glob.glob(os.path.join(R, "build", "data", "chars", "c[0-9]*.pak")))]))
    os.rmdir(os.path.join(OUT, "_tmp", "vq")); os.rmdir(os.path.join(OUT, "_tmp"))
    for i, l in ((1, "RAM"), (2, "VRAM"), (3, "file")): v = sorted(p[i] for p in P); print("cNN %s min/median/max %d %d %d" % (l, v[0], v[len(v) // 2], v[-1]))
    print("cNN", len(P), "files", sum(p[3] for p in P), "bytes, textures up to", max(p[4] for p in P), "parts up to", max(p[5] for p in P))
