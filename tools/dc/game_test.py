"""game_ref.c を元の実行ファイルの関数(Python上のx86エミュレーター)と比べる。通しプレイの試験は game_play.c。
usage: game_test.py [COUNT]     先に tools/dc/game_play.c から build/work_game/game.dll を作っておく (docs/GAME.md)"""
import sys, os, ctypes as C, random, time, math
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
import phys_emu as E
from gamedata import *
B = os.path.join(ROOT, "build"); G = C.CDLL(os.path.join(B, "work_game", "game.dll")); N = int(sys.argv[1]) if len(sys.argv) > 1 else 300
F3 = C.c_float * 3; fl, it = C.c_float, C.c_int
for n, a, r in (("game_fare_time", [fl, it, it], it), ("game_fare_cents", [fl], it), ("game_route", None, fl), ("game_nearest", None, fl), ("game_locate", None, fl)):
    f = getattr(G, n); f.restype = r
    if a: f.argtypes = a
for q in (0x3bf20, 0x3bb90, 0x3b400): del E.hooks[q]
for q, n in ((0x82330, 0), (0x51590, 0), (0x515e0, 0), (0x53a70, 0), (0x522e0, 0), (0x5afe0, 0), (0x96850, 0), (0x55350, 0), (0x96ad0, 0), (0x53f90, 0), (0x51610, 0), (0x53ee0, 0)): E.hooks[q] = (lambda n: lambda a: n)(n)
E.hooks[0xe581f] = lambda a: E.r.__setitem__(0, random.randrange(32768)); OB = E.HEAP + 0x20000
E.hooks[0x88720] = lambda a: (E.r.__setitem__(0, OB), 8)[1]        # 物の確保 (0x553c0 はコインを作る)
P, SP = E.HEAP + 0x10000, E.HEAP + 0x200000; rnd = random.Random(7); res = []
def rep(name, n, bad, note=""): res.append((name, n, bad, note)); print(f"{'OK ' if not bad else 'DIFF'} {name:34} n={n:5} mismatch={bad}  {note}", flush=True)
def s32(v): return E.sx(v & 0xffffffff, 32)
def fcall(a, *k): E.st.clear(); E.call(a, *k); return E.st[-1]
def vec(a, v):
    for k in range(3): E.SF(a + 4 * k, float(v[k]))
def city(c):
    E.boot(c); d = load("Spline", f"SPL_{CITY[c]}.bin"); E.mem[SP + 0x2000:SP + 0x2000 + len(d)] = d; E.S4(0x2283e8, SP); E.call(0x3ba40)
    raw = open(os.path.join(B, "data", CITY[c].lower() + ".gam"), "rb").read(); buf = C.create_string_buffer(raw, len(raw)); D = (C.c_void_p * 16)(); assert G.game_data(D, buf) == 0
    return buf, D

# ---- 運賃と制限時間 0x57900
E.boot(0); E.S4(0x2ba38c, 0); bt = bm = bo = 0; Ds = [0, 1, 2727.2, 2727.3, 5454.5] + [rnd.uniform(0, 70000) for _ in range(4 * N)]
for k, D in enumerate(Ds):
    D = E.fr(D); df = rnd.randrange(6); el = rnd.choice([0, 3599, 3600, 35999, 36000, 71999, 72000, 107999, 108000, 215999, 216000, rnd.randrange(250000)]); n = rnd.randrange(14); tm, add = rnd.randrange(1, 4000), rnd.choice([0, 120, 300])
    E.S1(0x2168c3, df); E.S4(0x2bb328, el); E.S4(0x2bb35c, n); E.S4(0x2bb32c, tm); E.S4(0x2bb330, add); E.S4(0x2bb34c, 0); E.st.clear(); E.call(0x57900, float(D))
    t = G.game_fare_time(D, df, el); a, b, c = it(), it(), it(); G.game_limits(n, C.byref(a), C.byref(b), C.byref(c)); cap = min(a.value, tm + add)
    bt += E.L4(0x2bb330) != t + add or E.L4(0x2bb364) != t + cap; bm += E.L4(0x2bb34c) != G.game_fare_cents(D); bo += (E.L4(0x2bb36c), E.L4(0x2bb370), E.L4(0x2bb368)) != (b.value, c.value, cap)
rep("制限時間 57900", len(Ds), bt); rep("料金 57900", len(Ds), bm); rep("評価のしきい値と上限 57900", len(Ds), bo)
# ---- 評価 0x57ac0
bad = cnt = 0
for n in range(12):
    a, b, c = it(), it(), it(); G.game_limits(n, C.byref(a), C.byref(b), C.byref(c)); E.S4(0x2bb36c, b.value); E.S4(0x2bb370, c.value)
    for left in [0, 1, 299, 300, 301, c.value - 1, c.value, c.value + 1] + [rnd.randrange(5000) for _ in range(20)]:
        E.S4(0x2bb364, left); E.S4(0x2bb330, 0); r = E.call(0x57ac0); w = G.game_rating(left, b, c); cnt += 1; bad += r != w or E.L4(0x2bb330) != (0, 120, 300)[w] or E.L4(0x2bb348) != left * 10
rep("評価・時間加算・残り時間の賞金 57ac0", cnt, bad)
# ---- チップ 0x553c0
bad = cnt = 0; E.S4(0x2ba370, 1); E.S4(0x2ba384, 0); E.S4(0x2d3548, P)
for combo in list(range(0, 100)):
    for lv in (1, 2, 3, 4, 5, 9):
        E.S4(P + 0x20, 1); E.S4(0x2bb160, combo); E.st.clear(); E.call(0x553c0, 1, lv); nc = min(combo + 1, 99); cnt += 1; bad += E.L4(0x2bb160) != nc or E.L4(OB + 0x24) != G.game_tip(nc, lv)
rep("チップとコンボ 553c0", cnt, bad); E.S4(0x2ba384, 1)
# ---- 最終クラス 0x7c950
v = [0, 1, 99999, 100000, 199999, 200000, 299999, 300000, 399999, 400000, 499999, 500000, 999999, 1000000, 1999999, 2000000, 4999999, 5000000, 9999999, 10000000, 99999999]
rep("クラス 7c950", len(v), sum(E.call(0x7c950, x) != G.game_rank(x) for x in v))

# ---- 状態を1フレームずつ進めて比べる
I6 = C.c_int * 6; r6 = I6()
def seq(name, frames, bad, note=""): rep(name, frames, bad, note)
for q, n in ((0x7cae0, 0), (0x10640c, 4), (0xa0c80, 0), (0xa2a20, 0), (0x55560, 0), (0x5bdb0, 4), (0x5bd20, 4), (0x47760, 0), (0x43320, 0), (0x1a040, 0)): E.hooks[q] = (lambda n: lambda a: n)(n)
E.hooks[0x7cae0] = lambda a: (E.r.__setitem__(0, 5), 4)[1]
# お金の表示機械 0x556a0 と開始・終了・逃走 (0x51590, 0x515e0, 0x51610)
for q in (0x51590, 0x515e0, 0x51610): del E.hooks[q]
E.S4(0x1cb4c4, 0); E.S4(0x1cb4cc, 0); E.S4(0x2ba38c, 0); E.S4(0x2c977c, P + 0x100); bad = n = 0; NF = 12 * N
for a, v in ((0x2bb208, 0), (0x2bb20c, 4), (0x2bb210, 0), (0x2bb1f4, 20), (0x2bb340, 0), (0x2bb344, 0), (0x2bb348, 0), (0x2bb34c, 0), (0x2bb350, 0), (0x2bb158, 0)): E.S4(a, v)
G.t_reset(0); on = 0
for f in range(NF):
    st_ = en = lost = tips = fare = bonus = 0; q = rnd.random()
    if not on and q < .01: st_ = 1; fare = rnd.randrange(300000); on = 1
    elif on and q < .008: en = 1; bonus = rnd.randrange(30000); on = 0
    elif on and q < .010: lost = 1; on = 0
    elif on and q < .05: tips = rnd.randrange(1, 40) * 25
    E.S4(0x2bb34c, E.L4(0x2bb34c) + fare); E.S4(0x2bb350, E.L4(0x2bb350) + tips); E.st.clear()
    if st_: E.call(0x51590)
    if en: E.S4(0x2bb348, bonus); E.call(0x515e0)
    if lost: E.call(0x51610)
    E.call(0x556a0); G.t_money(st_, en, tips, fare, bonus, lost, r6); w = [E.L4(x) for x in (0x2bb208, 0x2bb344, 0x2bb340, 0x2bb34c, 0x2bb350, 0x2bb210)]
    if w != list(r6):
        bad += 1
        if bad < 4: print("   money", f, w, list(r6), (st_, en, lost))
rep("運賃の表示と合算 556a0 (フレーム)", NF, bad, f"合計{r6[2]}")
# 時計 0x57550
bad = 0; NF = 12 * N; E.S4(0x1cb990, 0); G.t_reset(0)
for a, v in ((0x2bb310, 1), (0x2bb35c, 0), (0x2bb328, 0), (0x2bb37c, 5), (0x2bb324, 1)): E.S4(a, v)
for f in range(NF):
    k = 0
    if f % 60 == 0 or r6[0] == 2:
        k = 1; v = [rnd.choice([1, 2, 30, 61, 3000]), rnd.choice([0, 0, 120, 700]), rnd.choice([0, 1, 5, 500]), rnd.randrange(2), rnd.choice([0, 1199.5, 1200, 1200.5, 2500]), rnd.choice([1, 1, 2])]
        if r6[0] == 2: G.t_reset(0); E.S4(0x2bb310, 1); E.S4(0x2bb35c, 0); E.S4(0x2bb328, 0)
        for a, x in zip((0x2bb32c, 0x2bb330, 0x2bb364, 0x1cb98c), v): E.S4(a, x)
        E.SF(0x2bb358, v[4]); E.S4(0x2bb320, v[5])
    else: v = [0] * 6
    E.st.clear(); E.call(0x57550); G.t_clock(k, v[0], v[1], v[2], v[3], fl(v[4]), v[5], r6); w = [E.L4(x) for x in (0x2bb310, 0x2bb32c, 0x2bb364, 0x2bb35c, 0x2bb328, 0x2bb320)]
    if w != list(r6):
        bad += 1
        if bad < 4: print("   clock", f, w, list(r6), v)
rep("試合時間と乗車時間 57550 (フレーム)", NF, bad)
# ジャンプ・ドリフトのチップ 0x47900
del E.hooks[0x47900]; tp = []; keep = E.hooks[0x553c0] if 0x553c0 in E.hooks else None; E.hooks[0x553c0] = lambda a: tp.append(a(2)) or 0; bad = tn = 0; G.t_reset(4); W, V = P + 0x400, P + 0x800
for a, v in ((0x2b8a10, 40), (0x2b89ac, 1), (0x2b8940, 0), (0x2b89a0, 20), (0x2b8980, 1), (0x21c87c, 2), (0x2ba394, 0)): E.S4(a, v)
for f in range(NF):
    if f % 50 == 0: air = rnd.choice([0, 0, 0, 2, 4, 4]); yaw, hd = rnd.randrange(65536), 0; hd = (yaw - rnd.choice([0, 0x17ff, 0x1800, 0x1801, 0x3000, 0xe7ff, 0xe800, 0x8000])) & 0xffff; roll = rnd.choice([0, 0, 0x7ff, 0x800, 0xf800, 0xf801, 0x3000]); sp = rnd.choice([0, 1.41, 1.42, 9, 9]); air = 4 if f % 300 == 0 else air
    con = int(air == 4 and rnd.random() < .01)
    for k in range(4): E.S4(W + 0x84 * k, 0xffffffff if k < air else 0)
    vec(V, (sp, 0, 0)); E.S4(0x21c8b4, yaw); E.S4(0x21c930, hd); E.S4(0x21c8b8, roll); E.S4(0x21c840, 2 if con else 0); tp.clear(); E.st.clear(); E.call(0x47900, W, V)
    G.t_stunt(air, yaw, hd, roll, fl(sp), con, r6); lv = min(tp[0], 4) if tp else 0; tn += bool(tp); w = [lv] + [s32(E.L4(x)) for x in (0x2b8a10, 0x2b89ac, 0x2b89a0, 0x2b8980, 0x2b8940)]
    if w != list(r6):
        bad += 1
        if bad < 4: print("   stunt", f, w, list(r6), air, hex(yaw - hd & 65535), hex(roll), sp)
del E.hooks[0x553c0]; rep("ジャンプ・ドリフトの判定 47900 (フレーム)", NF, bad, f"チップ{tn}回")

for c, n in enumerate(CITY):
    buf, D = city(c); DD, NV = destinations(c), Nav(c); pts = np.concatenate(NV.P); pas = [r["pos"].astype(float) for _, r in passengers(c, 0)]
    def spot():
        k = rnd.random(); b = pas[rnd.randrange(len(pas))] if k < .3 else DD[rnd.randrange(len(DD))][0] if k < .5 else pts[rnd.randrange(len(pts))]
        return F3(*[E.fr(x + rnd.uniform(-w, w)) for x, w in zip(b, (400, 30, 400))])
    # 元の初期化 0x5a340 で距離表を全部計算し、.gam と比べる
    t0 = time.time(); E.S4(0x2c27e4, P); bad = cnt = 0; worst = 0; money_ = 0
    E.S4(0x2ba398, 0); E.S4(0x2c1214, 0); E.hooks[0x5a340] = lambda a: 0; E.st.clear(); E.call(0x5a630); del E.hooks[0x5a340]
    sel = min(350, max(20, N // 3)); E.S4(0x2c1214, sel); E.S4(0x2ba39c, 0); E.st.clear(); E.call(0x5a340)
    h = struct.unpack_from("<4s7I3f8I", buf.raw); cu = h[15]; de = h[11]
    for k in range(len(DD)):
        a = 0x2c1244 + 28 * k; g = struct.unpack_from("<4f2hHBB", buf.raw, de + 24 * k); w = [E.LF(a + 4 + 4 * q) for q in range(3)] + [E.LF(a + 0x18)]
        bad += max(abs(x - y) for x, y in zip(w, g)) > .05 or (s32(E.L4(a + 0x10)), E.L4(a + 0x14)) != g[4:6]
    rep(f"{n} 目的地の中心・半径・最寄り点 5a340", len(DD), bad, "許容0.05"); bad = 0
    for k in range(h[6]):
        g = struct.unpack_from("<6fH4B12b", buf.raw, cu + 44 * k)
        if g[6] >= sel: break
        for s in range(3): w = E.LF(0x2bf140 + 24 * g[6] + 8 + 4 * s); e = abs(w - g[3 + s]); worst = max(worst, e); cnt += 1; bad += e > .5; money_ += int(w * 2.5) != G.game_fare_cents(g[3 + s])
    rep(f"{n} 客ごとの経路距離 5a340", cnt, bad, f"許容0.5 最大差{worst:.3f} 料金が変わる件数{money_} ({time.time()-t0:.0f}s)")
    # 任意の2点の経路距離 0x3e5b0、最寄り 0x3bb90
    bad = 0; worst = 0
    for _ in range(N // 2):
        a, b = spot(), spot(); vec(P, a); vec(P + 16, b); w = fcall(0x3e5b0, P, P + 16); e = abs(w - G.game_route(D, a, b)); worst = max(worst, e); bad += e > .5
    rep(f"{n} 経路距離 3e5b0", N // 2, bad, f"許容0.5 最大差{worst:.3f}")
    # 団体の途中の評価 0x57bc0
    bad = 0; hist = [0, 0, 0]
    for _ in range(N // 6):
        a, b = spot(), spot(); D0, acc = rnd.uniform(3000, 60000), rnd.choice([0, 0, rnd.uniform(0, 30000)]); start = rnd.randrange(600, 6000); left = rnd.randrange(0, start)
        for x, v in ((P + 0xb4, 0), (P + 0xd4, P + 0x300), (P + 0xa4, 0), (P + 0x18, P + 0x380), (0x2bb364, left), (0x2bb318, start), (0x2bb36c, 300), (0x2bb370, 900), (0x2ba38c, 0)): E.S4(x, v)
        E.SF(P + 0x388, D0); E.SF(0x2bb30c, acc); vec(0x2bb388, a); vec(P + 0x304, b); E.st.clear(); w = E.call(0x57bc0, P); m = G.t_part(D, 300, 900, start, left, fl(D0), fl(acc), a, b); bad += w != m; hist[m] += 1
    rep(f"{n} 団体の途中の評価 57bc0", N // 6, bad, f"評価0/1/2={hist}")
    # 車のいる線 0x3bf20
    bad = 0; lines = [-1] + list(range(len(NV.P)))
    for q in range(N):
        a = spot(); ln = lines[q % len(lines)]; vec(P, a); E.S4(P + 32, ln); w = fcall(0x3bf20, P, P + 16, P + 32, P + 36); l, i = it(ln), it(0); e = G.game_locate(D, a, C.byref(l), C.byref(i))
        if (s32(E.L4(P + 32)), E.L4(P + 36)) != (l.value, i.value) or abs(w - e) > .05: bad += 1
    rep(f"{n} 車のいる線 3bf20", N, bad)
    # 矢印 0x3d150: 平滑化の前の角度を取るため 0x71ff0 の引数を見る
    got = []; E.hooks[0x71ff0] = lambda a: got.append(a(2)) or 0; bad = 0; worst = 0; way = 0; NQ = 4 * N
    for q in range(NQ):
        p = spot(); l, i = it(rnd.choice(lines) if q & 1 else -1), it(0); G.game_locate(D, p, C.byref(l), C.byref(i)); k = q % len(DD); o = F3()
        if q % 9 == 0: b = DD[k][0]; w = rnd.uniform(300, 3200); a = rnd.uniform(0, 6.283); p = F3(E.fr(b[0] + w * math.sin(a)), E.fr(b[1]), E.fr(b[2] + w * math.cos(a))); G.game_locate(D, p, C.byref(l), C.byref(i))
        vec(0x21c8a4, p); E.S4(0x21c884, l.value); E.S4(0x21c888, i.value); E.S4(0x2c16e8, 0); E.st.clear(); got.clear(); E.call(0x3d150, 0x2c1244 + 28 * k, P)
        way += G.game_arrow_target(D, p, l, i, k, o); a = int(math.atan2(o[0] - p[0], o[2] - p[2]) * 10430.37806) ; e = abs(E.sx((got[0] - a) & 0xffff, 16)); worst = max(worst, e); bad += e > 4
    del E.hooks[0x71ff0]; rep(f"{n} 矢印の向き 3d150", NQ, bad, f"道なり{way}件 許容4/65536 最大差{worst}")
    # 多角形の内外 0x58580
    bad = ins = 0; cnt = 0
    for k, (ctr, rad, poly) in enumerate(DD):
        A = (F3 * len(poly))(*[F3(*q) for q in poly])
        for _ in range(max(4, N // 12)):
            p = F3(*[E.fr(ctr[0] + rnd.uniform(-rad, rad)), 0, E.fr(ctr[2] + rnd.uniform(-rad, rad))]); vec(P, p); w = E.call(0x58580, P, k) & 255; m = G.game_inside(p, A, len(poly)); bad += w != m; ins += m; cnt += 1
    rep(f"{n} 停車範囲の内外 58580", cnt, bad, f"内側{ins}件")
print("合計", sum(r[1] for r in res), "件、不一致", sum(r[2] for r in res))
