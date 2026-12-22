"""ending.c の描画列 (ending_test.sh) を、元のコードを動かした記録 (build/work_end/ref/*.json) と 1 枚ずつ比べる。
usage: ending_test.py [--png]     場所・大きさは 1 画素、色は 2 まで許す。枠の中央は 1 枚に伸ばしているので別に数える"""
import sys, os, json, struct, math, glob
import numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); T = os.path.join(R, "build", "work_end", "test"); F = os.path.join(R, "build", "work_end", "ref"); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
def quads(fn):
    b = open(os.path.join(T, fn + ".ta"), "rb").read(); n = struct.unpack_from("<I", b)[0]; d = np.frombuffer(b, "<u4", n // 4, 4).reshape(-1, 8); f = d.view("<f4"); q = []; s = []
    for i in range(len(d)):
        if d[i, 0] >> 29 != 7: continue
        s.append((float(f[i, 1]), float(f[i, 2]), int(d[i, 6]), float(f[i, 3])))
        if d[i, 0] >> 28 & 1: assert len(s) == 4; q.append(s); s = []
    return sorted(q, key=lambda v: v[0][3])                      # OP と TR に分かれた物を描く順へ戻す
def corners(x, y, w, h, ang): t = ang * math.pi / 32768; c, n = math.cos(t), math.sin(t); return [(x, y), (x + w*c, y + w*n), (x - h*n, y + h*c), (x + w*c - h*n, y + w*n + h*c)]
def pm(c): a = c >> 24; return [a] + [(c >> k & 255) * a // 255 for k in (16, 8, 0)]
sys.path.insert(0, os.path.join(R, "tools")); import ui_emu
def blank(r):                                                # 元は空白も絵として書く
    if r[0] != "font" or r[1] in (49, 50): return False
    im = ui_emu.art("pfont")[r[1]]; H, W = im.shape[:2]; u0, v0, u1, v1 = r[8]; a = im[round(min(v0, v1) * H):round(max(v0, v1) * H), round(u0 * W):round(u1 * W), 3]; return a.size == 0 or a.max() < 40
worst = [0, 0]; n = bad = 0
def same(fn, ref, frame=False):
    global n, bad
    Q = quads(fn); E = [r for r in ref if (r[7][0] if isinstance(r[7], list) else r[7]) >> 24 and not blank(r)]
    if fn[:4] == "roll": Q.sort(key=lambda q: (q[0][1], q[0][0])); E.sort(key=lambda r: (r[3], r[2]))     # 行を置く場所の数が違うので、書く順だけ違う
    if frame:                                                    # 枠: 角 4 枚だけ比べる
        E = [r for r in E if not (r[0] == "font" and r[1] == 50)]; fr = [r for r in E if r[0] == "font" and r[1] == 49]; rest = [r for r in E if r not in fr]; k = next(i for i in range(len(Q)) if any(abs(Q[i][0][0] - fr[0][2]) < 1 and abs(Q[i][0][1] - fr[0][3]) < 1 for _ in (0,))); mine = Q[k:k+6]; Q = Q[:k] + Q[k+6:]; E = rest
        for m, r in zip((mine[0], mine[2], mine[3], mine[5]), fr):
            xs = sorted((r[2], r[2] + r[4])); ys = sorted((r[3], r[3] + r[5])); e = max(abs(m[0][0] - xs[0]), abs(m[1][0] - xs[1]), abs(m[0][1] - ys[0]), abs(m[2][1] - ys[1])); worst[0] = max(worst[0], e); bad += e > 1.01
    if len(Q) != len(E): print(fn, "count", len(Q), "expected", len(E)); bad += 1; return
    for q, r in zip(Q, E):
        n += 1; w, h = r[4], r[5]
        if r[0] in ("g", "game"): w, h = q[3][0] - q[0][0], q[3][1] - q[0][1]     # 透明な縁を切ってある: 左上だけ比べる
        e = max(abs(a - b) for p, c in zip(q, corners(r[2], r[3], w, h, r[6])) for a, b in zip(p[:2], c)); col = r[7] if isinstance(r[7], list) else [r[7]] * 4
        k = max(abs(a - b) for p, c in zip(q[2:] + q[1:2], col[2:] + col[1:2]) for a, b in zip([p[2] >> 24] + [p[2] >> s & 255 for s in (16, 8, 0)], pm(c)))
        if e > worst[0]: worst[0] = e
        if k > worst[1]: worst[1] = k
        if e > 1.01 or k > 2:
            bad += 1
            if bad < 12: print(fn, "pos", round(e, 2), "col", k, [tuple(round(v, 1) for v in p[:2]) + (hex(p[2]),) for p in q], r[:8])
N = json.load(open(os.path.join(F, "notice_ref.json"))); S = json.load(open(os.path.join(F, "stage_ref.json")))
for k in range(4):
    for g in glob.glob(os.path.join(T, f"note{k}_*.ta")): t = int(g[:-3].split("_")[-1]); same(f"note{k}_{t}", N[k][t]["spr"])
    ev = [tuple(l.split()) for l in open(os.path.join(T, f"note{k}.txt")) if not l.startswith("end")]; ex = [(str(t), "%x" % s) for t, f in enumerate(N[k]) for s in f["snd"]]
    if ev != ex: print("sounds differ", k, ev, ex); bad += 1
print("notices:", n, "sprites, worst", worst); n = 0; worst[:] = [0, 0]
for f, ref in S["roll"]:
    if os.path.exists(os.path.join(T, f"roll_{f}.ta")): same(f"roll_{f}", ref)
for f, ref in S["ded"]:
    if os.path.exists(os.path.join(T, f"ded_{f}.ta")): same(f"ded_{f}", ref)
print("staff roll:", n, "sprites, worst", worst); n = 0; worst[:] = [0, 0]
for nm in ("clear", "clear2", "clear7", "clear0"):
    for f, _, ref in S[nm]:
        if os.path.exists(os.path.join(T, f"{nm}_{f}.ta")): same(f"{nm}_{f}", ref, f >= 60)
same("ask0", S["ask0"], True); same("ask1", S["ask1"], True); print("stage:", n, "sprites, worst", worst); print("BAD", bad)
if "--png" in sys.argv:
    src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui_render.py"), encoding="utf-8").read(); k = "r = col[..., :3] * (1 if tsp >> 29 == 1 else a) + fb[s] * (1 - a)"; assert k in src
    import types; U = types.ModuleType("ui_render2"); U.__file__ = os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui_render.py"); exec(src.replace(k, "r = col[..., :3] * fb[s] / 255 if tsp >> 29 == 2 else " + k[4:]), U.__dict__)      # 背景に掛ける合成を足す
    from PIL import Image
    for g in glob.glob(os.path.join(T, "*.ta")):
        if os.path.getsize(g) > 1 << 23: im = U.render(g); im = im[0] if isinstance(im, tuple) else im; (im if isinstance(im, Image.Image) else Image.fromarray(np.clip(np.asarray(im), 0, 255).astype(np.uint8))).save(g[:-3] + ".png")
sys.exit(bad != 0)
