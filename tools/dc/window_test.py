"""window.c の描画列 (window_test.sh) を、元のコードを動かした記録 (build/work_end2/ref/ref2.json) と 1 枚ずつ比べる。
usage: window_test.py [--png]     枠の中央は 1 枚に伸ばしているので、枠は角と端で比べる。左のメニュー、下の案内、RULE の文はこの部品の外"""
import sys, os, json, struct, glob, types
import numpy as np
D = os.path.dirname(os.path.abspath(__file__)); R = os.path.join(D, "..", ".."); T = os.path.join(R, "build", "work_end2", "test"); sys.path.insert(0, os.path.join(R, "tools")); import ui_emu
def quads(fn):
    b = open(os.path.join(T, fn + ".ta"), "rb").read(); n = struct.unpack_from("<I", b)[0]; d = np.frombuffer(b, "<u4", n // 4, 4).reshape(-1, 8); f = d.view("<f4"); q = []; s = []
    for i in range(len(d)):
        if d[i, 0] >> 29 != 7: continue
        s.append((float(f[i, 1]), float(f[i, 2]), int(d[i, 6]), float(f[i, 3])))
        if d[i, 0] >> 28 & 1: q.append(s); s = []
    return q
def blank(r): im = ui_emu.art("pfont")[r[1]]; H, W = im.shape[:2]; u0, v0, u1, v1 = r[8]; a = im[round(min(v0, v1) * H):round(max(v0, v1) * H), round(u0 * W):round(u1 * W), 3]; return a.size == 0 or a.max() < 40
box = lambda r: (min(r[2], r[2] + r[4]), min(r[3], r[3] + r[5]), abs(r[4]), abs(r[5]))
O = json.load(open(os.path.join(R, "build", "work_end2", "ref", "ref2.json"))); n = bad = 0; worst = [0, 0]
for nm in [k for k in O if os.path.exists(os.path.join(T, k + ".ta"))]:
    Q = [((q[0][0], q[0][1], q[3][0] - q[0][0], q[3][1] - q[0][1]), q[0][2], q[3][2]) for q in quads(nm)]; E = []; mid = {}
    for r in O[nm]:
        if r[0] == "menu" and r[1] in (2, 3) or r[0] == "font" and r[1] in (51, 52): continue        # 左のメニューの帯、下の案内
        if nm[0] == "m" and r[0] == "font" and (r[1] == 5 and (r[2] < 0 or r[2] > 640) or r[1] == 1 and r[3] > 200): continue
        if r[0] == "font" and r[1] not in (49, 50) and blank(r): continue
        b = box(r)
        if r[0] == "font" and r[1] == 50: k = (b[1], b[3]); x0, x1 = mid.get(k, (999, 0)); mid[k] = (min(x0, b[0]), max(x1, b[0] + b[2])); continue
        E.append((b, r[7][0], r[7][2]))
    E += [((x0, y, x1 - x0, h), 0xffffffff, 0xffffffff) for (y, h), (x0, x1) in mid.items()]
    if len(Q) != len(E): print(nm, "count", len(Q), "expected", len(E)); bad += 1
    left = list(E)
    for q in Q:
        n += 1; e = lambda r: max(abs(a - b) for a, b in zip(q[0], r[0])); c = lambda r: max(abs((q[k] >> s & 255) - (r[k] >> s & 255)) for k in (1, 2) for s in (0, 8, 16, 24))
        if not left: break
        r = min(left, key=lambda r: e(r) * 1000 + c(r)); left.remove(r); worst = [max(worst[0], e(r)), max(worst[1], c(r))]
        if e(r) > 1.01 or c(r) > 2: bad += 1; print(nm, q, "expected", r) if bad < 15 else 0
print("quads", n, "worst position, colour", worst, "BAD", bad)
if "--png" in sys.argv:
    src = open(os.path.join(D, "ui_render.py"), encoding="utf-8").read(); k = "r = col[..., :3] * (1 if tsp >> 29 == 1 else a) + fb[s] * (1 - a)"; assert k in src
    U = types.ModuleType("ui_render2"); U.__file__ = os.path.join(D, "ui_render.py"); exec(src.replace(k, "r = col[..., :3] * fb[s] / 255 if tsp >> 29 == 2 else " + k[4:]), U.__dict__)
    from PIL import Image
    for g in glob.glob(os.path.join(T, "*.ta")): im = U.render(g); im = im[0] if isinstance(im, tuple) else im; (im if isinstance(im, Image.Image) else Image.fromarray(np.clip(np.asarray(im), 0, 255).astype(np.uint8))).save(g[:-3] + ".png")
sys.exit(bad != 0)
