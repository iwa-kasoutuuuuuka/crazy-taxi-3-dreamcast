"""客の状態機械 (src/reference/passenger_ref.c) と声の選択 (passenger_voice.c) が使う表を default.xbe から作る。
usage: convert_passenger.py [OUT_DIR=src/reference]   -> passenger_tab.h, passenger_vtab.h
passenger_tab.h : 降り方の記録、モーションのフレーム数と腰の位置。  passenger_vtab.h : 声番号の表。番地はコメントに残す。"""
import os, sys, struct
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path[:0] = [os.path.join(R, "tools"), os.path.join(R, "tools", "dc")]
from xbe import XBE
import fcv
X = XBE(os.path.join(R, "extracted", "default.xbe")); OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(R, "src", "reference")
def u(a, n, t="I"): return struct.unpack_from("<%d%s" % (n, t), X.d, X.off(a))
def u1(a): return u(a, 1)[0]
SETS = {"com": "fcvdata.bin", "ac": "fcvdataac.bin", "lv": "fcvdatalv.bin", "sa": "fcvdatasa.bin"}; REC = {k: fcv.load(v) for k, v in SETS.items()}; CITY = ("ac", "lv", "sa")
def ev(r, t, n):
    o = []
    for typ, keys, k in r.ch[:n]:
        i = 0
        while i < len(keys) - 2 and keys[i + 1] <= t: i += 1
        a, b, c, d = k[i]; x = t - keys[i]; o.append(((a * x + b) * x + c) * x + d)
    return o
KNOWN = set().union(*REC.values())
used = {}                                                       # id -> kind: 0 frames only, 1 hip at the end, 2 hip and rotation at the end, 3 every frame
def use(m, k=0):
    if m and m != 0xFFFFFFFF: used[m] = max(used.get(m, 0), k)
    return m
# ---------------------------------------------------------------- exits
recs = []; props = []; sounds = []; others = []; rows = []; H = ["/* tools/dc/convert_passenger.py が作成。手で直さない。説明: docs/PASSENGER.md */"]
def pool(P, L): P += L; return len(P) - len(L)
seen = {}
def rec_list(a, n, k):
    """20 bytes: passenger motion, driver motion, motions of the others *, props *, sounds *"""
    if not a or not n: return (0, 0)
    if (a, n) in seen: return seen[a, n]
    L = []
    for i in range(n):
        m, d, o, p, s = u(a + 20 * i, 5); use(m, k); oi = pi = si = -1
        if o:
            q = list(u(o, 3)); c = next((j for j in range(3) if q[j] not in KNOWN), 3); oi = pool(others, [use(x) for x in q[:c]] + [0] * (3 - c))          # shorter lists run into the next table
        if p:
            q = []
            while True:
                pm, ob, snd, tm, fl = u(p, 5); q.append((pm, ob, snd, tm, fl)); p += 20; use(pm)
                if fl >> 31: break
            pi = pool(props, q)
        if s:
            q = []
            while True:
                t, i2 = u(s, 2); t -= (t >> 31) << 32; q.append((t, i2)); s += 8
                if t < 0: break
            si = pool(sounds, q)
        L.append((m, d, oi, pi, si))
    seen[a, n] = r = (pool(recs, L), n); return r
def bytype(t):
    P, C = u1(0x1F8A70 + 4 * (t - 60)), u1(0x1F8B30 + 4 * (t - 60)); r = []
    for s in (0, 1):
        a, c = (u1(P + 4 * s), u1(C + 4 * s)) if P else (0, 0)
        r += [rec_list(u1(a + 4 * k), u1(c + 4 * k), 1) if a and u1(a + 4 * k) else (0, 0) for k in range(6)]
    return r
def bytab(P, C): return [rec_list(u1(u1(P + 4 * s) + 4 * k), u1(u1(C + 4 * s) + 4 * k), 1) if u1(u1(P + 4 * s) + 4 * k) else (0, 0) for s in (0, 1) for k in range(6)]
def arr(name, L, t="uint16_t", per=0, note=""):
    s = ",".join(L); H.append("static const %s %s = { %s };%s" % (t, name, s, "  /* %s */" % note if note else ""))
X_ = [bytype(t) for t in range(60, 107)]; LAST = bytab(0x1F8BEC, 0x1F8BF4); SLOW = bytab(0x1F8BFC, 0x1F8C04)
AFTER = [rec_list(u1(u1(0x1F8C24 + 4 * s) + 4 * k), u1(u1(0x1F8C2C + 4 * s) + 4 * k), 2) for s in (0, 1) for k in range(3)]
COM = []; ids = []
for s in (0, 1):
    for k in range(6):
        a, n = u1(u1(0x20BE64 + 4 * s) + 4 * k), u1(u1(0x20BE6C + 4 * s) + 4 * k); COM.append((pool(ids, [use(m, 1) for m in u(a, n)]), n) if a and 0 < n < 16 else (0, 0))
pr = lambda q: "{%d,%d}" % q; hx = lambda v: "0x%X" % v
arr("PG_EXIT[47][2][6][2]", ["{{%s},{%s}}" % (",".join(map(pr, r[:6])), ",".join(map(pr, r[6:]))) for r in X_], note="1F8A70/1F8B30 [種別-60][側][席] = 先頭, 数")
for n, L, w in (("LAST", LAST, "1F8BEC/1F8BF4 はじめから1人の客"), ("SLOW", SLOW, "1F8BFC/1F8C04 SLOW"), ("COMMON", COM, "20BE64/20BE6C PG_IDS の番号")): arr("PG_%s[2][6][2]" % n, ["{%s}" % ",".join(map(pr, L[:6])), "{%s}" % ",".join(map(pr, L[6:]))], note=w)
arr("PG_AFTER[2][3][2]", ["{%s}" % ",".join(map(pr, AFTER[:3])), "{%s}" % ",".join(map(pr, AFTER[3:]))], note="1F8C24/1F8C2C [側][結果]")
arr("PG_IDS[]", map(hx, ids), "uint32_t"); arr("PG_AFTERDRV[2][3]", ["{%s}" % ",".join(map(hx, u(u1(0x20BE74 + 4 * s), 3))) for s in (0, 1)], "uint32_t", note="20BE74 運転手")
dr = []
for p, c in ((0x20BE7C, 0x1B5BF4), (0x20BE84, 0x1B5C04)):
    for s in (0, 1): n = u1(c + 4 * s); dr.append((u(u1(p + 4 * s), n), n))
arr("PG_DRVEXIT[4][4]", ["{%d,%s}" % (n, ",".join(map(hx, (L + (0, 0, 0))[:3]))) for L, n in dr], "uint32_t", note="20BE7C(普通) 20BE84(SLOW) [結果*2+側] = 数, 番号")
recsS = ["{%s,%s,%d,%d,%d}" % (hx(m), hx(d), o, p, s) for m, d, o, p, s in recs]
H += ["typedef struct { uint32_t motion, driver; int16_t others, props, sounds; } PgRec;"]; arr("PG_REC[]", recsS, "PgRec")
arr("PG_OTHERS[]", map(hx, others), "uint32_t", note="ほかの客のモーション、3個ずつ"); H += ["typedef struct { uint32_t motion, object, sound; float at; uint32_t flags; } PgPropRec;   /* sound を at フレームで鳴らす。flags の最上位 = 最後 */"]
f = lambda v: "%.9gf" % v if "." in "%.9g" % v or "e" in "%.9g" % v else "%.9g.f" % v
arr("PG_PROPS[]", ["{%s,%s,%s,%s,%s}" % (hx(a), hx(b), hx(c), f(struct.unpack("<f", struct.pack("<I", d))[0]) if d != 0xFFFFFFFF else "-1.f", hx(e)) for a, b, c, d, e in props], "PgPropRec")
arr("PG_SOUNDS[]", ["{%d,%s}" % (max(t, -1), hx(i)) for t, i in sounds], "struct { int16_t at; uint32_t id; }")
# ---------------------------------------------------------------- gestures 1F8B48
G = []; gp = []
for t in range(60, 107):
    p = u1(0x1F8B48 + 4 * t); r = []
    for n in range(1, 5):
        a, o = u(p + 8 * n - 8, 2); m = [use(x) for x in u(a, n)] if a else []; q = -1
        if o and u1(o) != 0xFFFFFFFF:
            L = []
            while u1(o) != 0xFFFFFFFF: L.append((use(u1(o)), u1(o + 4))); o += 8
            q = pool(gp, L + [(0xFFFFFFFF, 0)])
        r.append("{{%s},%d}" % (",".join(map(hx, (m + [0] * 4)[:4])), q))
    G.append("{%s}" % ",".join(r))
H.append("typedef struct { uint32_t m[4]; int16_t props; } PgGesture;"); arr("PG_GESTURE[47][4]", G, "PgGesture", note="1F8B48 [種別-60][人数-1]"); arr("PG_GPROPS[][2]", ["{%s,%s}" % (hx(a), hx(b)) for a, b in gp] or ["{0xFFFFFFFF,0}"], "uint32_t")
# ---------------------------------------------------------------- plain lists
def lst(name, L, k=0, note=""): arr(name + "[]", [hx(use(m, k)) for m in L], "uint32_t", note=note)
lst("PG_WAIT1A", (0x4BA50, 0x4C0C0, 0x4C730, 0x4CDA0, 0x4D410, 0x4DA80, 0x4E280, 0x4E8F0), note="9B960"); lst("PG_WAIT1B", (0x4EF60, 0x4F5D0, 0x4FC40, 0x502B0))
lst("PG_WAIT2", (0x50920, 0x50F90, 0x52470, 0x52AE0, 0x53150, 0x537C0, 0x54E44)); lst("PG_WAIT3", (0x51600, 0x51D38, 0x53EE4, 0x545CC, 0x554B4))
lst("PG_WAVE", u(0x1B5C0C, 3)); lst("PG_IDLE_A", u(0x1B5C18, 4)); lst("PG_IDLE_B", u(0x1B5C28, 3)); lst("PG_EVADE_L", (0x58094, 0x5B6B4, 0x5DF78, 0x60A30), 3, "9B550。4個目は近い時"); lst("PG_EVADE_R", (0x59B2C, 0x5CB0C, 0x5F4D4, 0x61D70), 3)
arr("PG_RUN[]", [hx(use(u1(0x1B51CC + 4 * t)) if t >= 45 else 0) for t in range(107)], "uint32_t", note="1B51CC")
bl = []
for c in range(4):
    for s in (0, 1): a, n = u1(u1(0x1F7F34 + 4 * c) + 4 * s), u1(u1(0x1F7F44 + 4 * c) + 4 * s); bl.append("{%d,%s}" % (n, ",".join(map(hx, ([use(m, 4) for m in u(a, n)] + [0] * 3)[:3]))))
arr("PG_BOARD[4][2][4]", ["{%s,%s}" % (bl[2 * c], bl[2 * c + 1]) for c in range(4)], "uint32_t", note="1F7F34/1F7F44 [席][側] = 数, 番号")
lst("PG_POINT", u(0x1B53B0, 8), note="1B53B0"); arr("PG_POINT_G[4][8]", ["{%s}" % ",".join(hx(use(m)) for m in u(u1(0x20BE14 + 4 * k), 8)) for k in range(4)], "uint32_t", note="20BE14"); lst("PG_SIT", u(0x1B5510, 6), note="1B5510"); lst("PG_BACK", u(0x1B5D78, 6), note="1B5D78")
lst("PG_SCARE", u(0x1B5EE0, 8), note="1B5EE0"); lst("PG_SCARE2", u(0x1B5F00, 3), note="1B5F00"); arr("PG_SCARE_G[3][4]", ["{%s}" % ",".join(hx(use(m)) for m in u(u1(0x20BEA8 + 4 * k), 4)) for k in range(3)], "uint32_t", note="20BEA8"); lst("PG_SCARE2_G", u(u1(0x20BEB4), 4), note="20BEB4")
lst("PG_TIP", u(0x1B4464, 4), note="1B4464"); [use(m) for m in (0xC063C, 0xC17F4, 0xC20F8, 0xC0F40, 0xC329C, 0xC2998, 0xED774, 0xF0A40)]
for m in (0xE73C8, 0xED774, 0xF0A40): use(m)
lst("PG_LATE0_G", u(0x1B5C7C, 4), note="1B5C7C"); lst("PG_LATE2", u(0x1B5C34, 2), note="1B5C34"); lst("PG_LATE3", u(0x1B5C3C, 2), note="1B5C3C"); lst("PG_LATE6", u(0x1B5C4C, 8), note="1B5C4C 8方向"); arr("PG_LATE6_G[4][8]", ["{%s}" % ",".join(hx(use(m)) for m in u(0x1B5CC0 + 32 * k, 8)) for k in range(4)], "uint32_t", note="1B5CC0")
for n, a in (("LATE2_G", 0x20BE8C), ("LATE3_G", 0x20BE90), ("LATE5_G", 0x20BE94), ("LATE4_G", 0x20BE98), ("FLEE_G", 0x20BE9C)): lst("PG_" + n, u(u1(a), 4), note="%X" % a)
lst("PG_FLEE", u(0x1B5C6C, 4), note="1B5C6C")
arr("PG_OTH3[2][2]", ["{%s}" % ",".join(hx(use(m)) for m in u(a, 2)) for a in (0x1B5E60, 0x1B5E68)], "uint32_t", note="1B5E60 1B5E68 [側] 残る2人の SPEEDY の動き"); lst("PG_OTH4", u(0x1B5E70, 3), note="1B5E70 残る3人")
# ---------------------------------------------------------------- drop points, faces, seats
nd = [struct.unpack_from("<4x2i", open(os.path.join(R, "build", "data", c + ".gam"), "rb").read())[1] for c in CITY]; off = 0; D = []
arr("PG_DROP0[3]", [str(sum(nd[:k])) for k in range(3)]); arr("PG_NDROP[3]", map(str, nd)); arr("PG_DROP[][3]", ["{%s}" % ",".join(f(v) for v in u(u1(0x20BE24 + 4 * c) + 12 * k, 3, "f")) for c in range(3) for k in range(nd[c])], "float", note="20BE24 [街][目的地] 降りた客が歩く先")
arr("PG_KIND[107]", [str(v) if t >= 45 else "0" for t, v in enumerate(u(0x1B48D4, 107))], "uint8_t", note="1B48D4 声の種別。bit0 と bit1 は動きも選ぶ")
arr("PG_EVFACE[4][2]", ["{8.f,22.f}", "{8.f,-27.f}", "{-8.f,-27.f}", "{-8.f,22.f}"], "float", note="1B6068 車の角。走る客がよける")
# ---------------------------------------------------------------- motions
pose = []; track = []; M = {k: [] for k in SETS}
for m, k in sorted(used.items()):
    for s, r in REC.items():
        if m not in r: continue
        v = r[m]; p = -1
        if k in (1, 2, 4): p = len(pose); t = v.frames - (1 if k == 4 else 2); pose.append(ev(v, t, 3) + (ev(v, t, 6)[3:] if k == 2 else []))        # 降りる動きは、終わりと分かるフレームに描いた姿勢 = 最後の1つ前
        if k == 3: p = len(track); track += [ev(v, t, 3) for t in range(v.frames)] + [ev(v, v.frames - 1, 6)[3:]]
        M[s].append("{%s,%d,%d}" % (hx(m), v.frames, p))
miss = [hx(m) for m in used if not any(m in r for r in REC.values())]
H.append("typedef struct { uint32_t id; uint16_t frames; int16_t pose; } PgMotion;   /* pose: 腰の位置と回転 (最後のフレーム。降りる動きはその1つ前) の番号。よける動きは PG_TRACK の先頭で、frames 行の位置と、最後のフレームの回転 1 行 */")
for s in SETS: arr("PG_MOT_%s[]" % s.upper(), M[s], "PgMotion")
arr("PG_POSE[][6]", ["{%s}" % ",".join(f(round(x, 5)) for x in (p + [0] * 3)[:6]) for p in pose], "float"); arr("PG_TRACK[][3]", ["{%s}" % ",".join(f(round(x, 5)) for x in p) for p in track], "float")
H = [x if not x.startswith("static const") else x.replace("static const", "PG_TAB", 1) for x in H]; H = [x.replace("PG_TAB uint8_t PG_KIND", "const uint8_t PG_KIND") for x in H]; H[0] += "\n#ifndef PG_TAB\n#define PG_TAB static const\n#endif"
open(os.path.join(OUT, "passenger_tab.h"), "w", encoding="utf-8", newline="\n").write("\n".join(H) + "\n")
print("motions", {k: len(v) for k, v in M.items()}, "missing", miss, "records", len(recs), "props", len(props), "sounds", len(sounds), "poses", len(pose), "track", len(track), "drops", nd)
# ---------------------------------------------------------------- voices
V = ["/* tools/dc/convert_passenger.py が作成。手で直さない。{先頭, 数}。客の声は VI、団体は VG (番号, 遅れフレーム) を4組ずつ */"]; VI = []; VG = []; vs = {}; gs = {}
def solo(a):
    p, n = u(a, 2)
    if not p or not n: return (0, 0)
    if (p, n) not in vs: vs[p, n] = pool(VI, list(u(p, n)))
    return (vs[p, n], n)
def group(a, k):
    p, n = u(a, 2)
    if not p or not n: return (0, 0)
    if (p, n, k) not in gs:
        L = []
        for q in u(p, n): L.append([x for i in range(4) for x in (u(q + 8 * i, 2) if i < k else (0xFFFFFFFF, 0))])
        gs[p, n, k] = pool(VG, L)
    return (gs[p, n, k], n)
def T(name, a, n, step=8, g=0, note=""): V.append("static const uint16_t %s[%d][2] = { %s };  /* %X %s */" % (name, n, ",".join(pr(group(a + step * i, g) if g else solo(a + step * i)) for i in range(n)), a, note))
for n, a, c, note in (("V_NOTICE0", 0x1A7B80, 4, "タクシーに気付く 1人目"), ("V_NOTICE1", 0x1A7BA0, 4, "2人目"), ("V_LEFT0", 0x1A7C40, 4, "行かれた"), ("V_LEFT1", 0x1A7C60, 4, ""), ("V_EVADE", 0x1A7D04, 4, "よける"), ("V_DEST", 0x1A90E8, 8, "行き先 (地名なし)"),
        ("V_SCARE", 0x1A9460, 32, "[声*4+種類] 3は2人分の追加"), ("V_POINT", 0x1A9680, 64, "[声*8+方向]"), ("V_POINT2", 0x1ADC68, 8, "ほかの客"), ("V_TIP", 0x1A9A90, 32, "[声*4+強さ]"), ("V_LATE", 0x1A9C88, 16, "[声*2+回]"), ("V_LATE2", 0x1ADEA8, 16, ""), ("V_FLEE4", 0x1A9D38, 4, ""),
        ("V_SPEEDY", 0x1AE5A8, 8, ""), ("V_NORMAL", 0x1AE9C8, 8, ""), ("V_SLOWX", 0x1AEF48, 8, ""), ("V_SLOW", 0x1AF3F0, 8, ""), ("V_SCARE2", 0x1ADBA8, 16, "[声*2+種類]"), ("V_TIP2", 0x1ADD68, 24, "[声*3+強さ]")): T(n, a, c, note=note)
for n, a, k, c, note in (("G_DEST", 0x1ADAE8, 3, 8, ""), ("G_SCARE", 0x1ADB28, 3, 16, ""), ("G_POINT", 0x1ADC28, 3, 8, ""), ("G_TIP", 0x1ADCA8, 3, 24, ""), ("G_LATE", 0x1ADE28, 3, 16, ""), ("G_FLEE", 0x1ADF28, 4, 8, ""), ("G_SPEEDYA", 0x1AE5E8, 3, 8, ""), ("G_SPEEDYB", 0x1AE818, 3, 8, ""),
        ("G_NORMALA", 0x1AEA08, 3, 8, ""), ("G_NORMALB", 0x1AEC28, 3, 8, ""), ("G_SLOWA", 0x1AED58, 3, 8, ""), ("G_SLOWB", 0x1AEE88, 3, 8, "")): T(n, a, c, g=k, note=note)
for n, a, c, note in (("D_DEST", 0x1AA828, 24, "[運転手*2+団体でない]"), ("D_POINT", 0x1AA9D8, 12, ""), ("D_SCARE", 0x1AABC0, 12, ""), ("D_TIP", 0x1AAD10, 12, ""), ("D_AAE00", 0x1AAE00, 12, "8AD10"), ("D_EMPTY", 0x1AAE90, 12, "8AD90 空車"), ("D_BUMP", 0x1AA5E8, 36, "[運転手*3+強さ]"), ("D_SPEEDY", 0x1AE488, 12, ""), ("D_SPEEDYG", 0x1AE7B8, 12, ""), ("D_SPEEDY1", 0x1AE6C0, 12, ""),
        ("D_NORMAL", 0x1AE8E8, 12, ""), ("D_NORMALG", 0x1AEBC8, 12, ""), ("D_NORMAL1", 0x1AEAD8, 12, ""), ("D_SLOWG", 0x1AECF8, 12, ""), ("D_SLOWG2", 0x1AEE28, 12, ""), ("D_SLOWX", 0x1AF220, 12, ""), ("D_SLOW", 0x1AF310, 12, ""), ("D_SLOW2", 0x1AF4B8, 12, "")): T(n, a, c, note=note)
for n, a in (("T_SPEEDYA", 0x1AE008), ("T_SPEEDYB", 0x1AE180), ("T_SLOW", 0x1AEF88)): V.append("static const uint32_t %s[47][2] = { %s };  /* %X [種別-60] */" % (n, ",".join("{%s}" % ",".join(map(hx, u(a + 8 * t, 2))) for t in range(47)), a))
V.append("static const uint32_t V_PLACE[3][40][9] = { %s };  /* 1A7F68 [街][目的地] 0番: 地名があるか、1..8 声 */" % ",".join("{%s}" % ",".join("{%s}" % ",".join(map(hx, u(0x1A7F68 + 36 * (c * 40 + d), 9))) for d in range(40)) for c in range(3)))
V.append("static const uint32_t VI[] = { %s };" % ",".join(map(hx, VI))); V.append("static const uint32_t VG[][8] = { %s };" % ",".join("{%s}" % ",".join(map(hx, q)) for q in VG))
open(os.path.join(OUT, "passenger_vtab.h"), "w", encoding="utf-8", newline="\n").write("\n".join(V) + "\n")
bad = [hx(x) for x in VI if x >> 24 not in (1, 2)]; badg = [(hx(q[i]), q[i + 1]) for q in VG for i in range(0, 8, 2) if q[i] != 0xFFFFFFFF and (q[i] >> 24 not in (1, 2) or q[i + 1] > 2000)]
print("voice ids", len(VI), "groups", len(VG), "odd", len(bad), bad[:8], "odd group", len(badg), badg[:8], "max delay", max(q[i] for q in VG for i in (1, 3, 5, 7) if q[i] < 5000))
