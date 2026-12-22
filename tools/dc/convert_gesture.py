"""運転手の身振りと客の持ち物のデータ (docs/DETAIL.md)。先に convert_passenger.py, convert_pass.py, convert_chars.py の出力が要る。
usage: convert_gesture.py [--out DIR=build/data/pass] [--tab FILE=src/reference/driver_vtab.h] [--vox]
  man.mot   常駐: 運転手の全部の場面。chars/lite.mot の代わり
  gNN.mot   convert_pass.py の同名を置き換える: 団体客の動きに、その種別だけで使う運転手の見送りを足したもの。持ち物の動きも入れる
  driver_vtab.h  乗る時のあいさつの声 (8BA80)
  --vox     pass.vox をあいさつの声も入れて作り直す"""
import argparse, os, re, struct, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
for q in ("tools/dc", "tools"):
    d = os.path.dirname(os.path.abspath(__file__))
    while not os.path.isdir(os.path.join(d, "extracted")): d = os.path.dirname(d)
    sys.path.append(os.path.join(d, q))
R = d; ARGV = sys.argv; sys.argv = ARGV[:1]
import convert_pass as Q, convert_chars as C
sys.argv = ARGV
u, u1 = C.u, C.u1
def drv(L): return {x[1] for a, n in L for x in Q.REC[a:a + n]} - {0, 0xFFFFFFFF}
BASE = {i for _, _, L in C.DRIVER for i in C.flat(L)} | Q.ids("AFTERDRV", "DRVEXIT") | drv([Q.LAST[0], Q.LAST[6]]) | drv(Q.pairs("SLOW")) | drv(Q.AFTER)
PR = [[int(x, 16) if x.startswith("0x") else x for x in r.split(",")] for r in re.findall(r"\{([^{}]*)\}", Q.tab("PROPS"))]
GP = [[int(y, 0) for y in x.split(",")] for x in re.findall(r"\{([^{}]*)\}", Q.tab("GPROPS"))]; GE = re.findall(r"\{\{(.*?)\},(-?\d+)\}", Q.tab("GESTURE"))
def props(t):
    """{(motion, object)} の集合: 降りる時と車内の身振りの持ち物"""
    r = set()
    for a, n in Q.EXIT[12 * (t - 60):12 * (t - 60) + 12]:
        for x in Q.REC[a:a + n]:
            i = x[3]
            while i >= 0: r.add((PR[i][0], PR[i][1])); i = -1 if PR[i][4] >> 31 else i + 1
    for q in GE[4 * (t - 60):4 * (t - 60) + 4]:
        i = int(q[1])
        while i >= 0 and GP[i][0] != 0xFFFFFFFF: r.add(tuple(GP[i])); i += 1
    if any(o == 0x5000234 for _, o in r): m = next(m for m, o in r if o == 0x5000234); r |= {(m, 0x5000234 + k) for k in range(6)}        # 95890: 形が6つを回る
    return r
def table(path):
    I = []; G = []; seen = {}
    def solo(a):
        p, n = u(a, 2)
        if (p, n) not in seen: seen[p, n] = len(I); I.extend(u(p, n))
        return "{%d,%d}" % (seen[p, n], n)
    def grp(a):
        p, n = u(a, 2)
        if (p, n, 1) not in seen: seen[p, n, 1] = len(G); G.extend(u(q, 8) for q in u(p, n))
        return "{%d,%d}" % (seen[p, n, 1], n)
    f = lambda name, a, k, g: "static const uint16_t %s[%d][3][2] = { %s };  /* %X */" % (name, k, ",".join("{%s}" % ",".join(g(a + 24 * i + 8 * j) for j in range(3)) for i in range(k)), a)
    H = ["/* tools/dc/convert_gesture.py が作成。手で直さない。乗る時のあいさつ (0x8BA80) [運転手 か 声の種別][機嫌 0..2] = 先頭, 数。DV_GROUP は 4人分の (番号, 遅れ) */"]
    H += [f("DV_SOLO", 0x1AA1A0, 12, solo), f("DV_PARTY", 0x1AA2C0, 12, solo), f("DV_ONE", 0x1A7EA8, 8, solo), f("DV_MANY", 0x1ADA28, 8, grp)]
    H += ["static const uint32_t DV_ID[] = { %s };" % ",".join("0x%X" % x for x in I), "static const uint32_t DV_GROUP[][8] = { %s };" % ",".join("{%s}" % ",".join("0x%X" % x for x in q) for q in G)]
    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(H) + "\n"); assert all(x >> 24 in (1, 2) for x in I), [hex(x) for x in I if x >> 24 not in (1, 2)][:5]
    ids = set(I) | {q[i] for q in G for i in (0, 2, 4, 6)}; print("greeting: driver and solo ids", len(I), "group rows", len(G), "largest delay", max(q[i] for q in G for i in (1, 3, 5, 7) if q[i] < 5000)); return ids - {0, 0xFFFFFFFF}
if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--out", default=os.path.join(R, "build", "data", "pass")); ap.add_argument("--tab", default=os.path.join(R, "src", "reference", "driver_vtab.h")); ap.add_argument("--vox", action="store_true"); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    ids = table(a.tab); com = C.rec("com"); w = lambda n, L: C.write_motions(os.path.join(a.out, n + ".mot"), L); miss = [hex(i) for i in BASE if i not in com]; assert not miss, miss
    print("man.mot", len(BASE), "motions", w("man", [(i, "com") for i in BASE]), "bytes"); CT = C.city_types(); sz = []
    for c in CT:
        loc = C.rec(c)
        for t in sorted(CT[c]):
            if not 60 <= t <= 106: continue
            S = Q.recs(Q.EXIT[12 * (t - 60):12 * (t - 60) + 12], True) | {int(x, 16) for q in GE[4 * (t - 60) + 1:4 * (t - 60) + 4] for x in re.findall(r"0x[0-9A-Fa-f]+", q[0])}
            S |= drv(Q.EXIT[12 * (t - 60):12 * (t - 60) + 12]) - BASE | {m for m, _ in props(t)}; S -= Q.PW | Q.PG | {0, 0xFFFFFFFF}; assert all(i in com or i in loc for i in S), t
            if S: sz.append((w("g%d" % t, [(i, "com" if i in com else c) for i in S]), t, c))
    sz.sort(); print("gNN.mot:", len(sz), "files, min/median/max", sz[0], sz[len(sz) // 2], sz[-1], "sum", sum(x[0] for x in sz)); pg = os.path.getsize(os.path.join(R, "build", "data", "pass", "pg.mot")); print("PAS_RAM_RIDE needs", pg + sz[-1][0])
    if a.vox:
        import convert_voice as V; V.USED |= ids; print("pass.vox: %d lines, table %d, %d bytes" % V.subset(os.path.join(R, "build", "data", "audio", "speech.vox"), os.path.join(a.out, "pass.vox")))
