"""画面表示(HUD・メニュー)の素材を PVR2 用に変換する。説明: docs/UI.md
出力: build/data/ui/{hud,over,menu,title,select,result}.pak, land_{ac,lv,sa}.bin, src/dc/ui_data.h (座標・文字・名前の表。pak と同じ番号 UI_DATA_ID を持つ)
usage: convert_ui.py [--png DIR]
pak: 32バイトの頭 {"CTUI",版,テクスチャ数,色表の組数,UI_DATA_ID,データ位置,全体の大きさ,VRAMの合計}、テクスチャ32バイト x n {tcw,w,h,位置,大きさ,0,0,0}、
     色表の組 {先頭番号,個数} x n と ARGB8888 の値、データ(32バイト境界、twiddle 済み)。色はすべて乗算済みアルファ (VQ 1555/565 を除く)。
land_*.bin: 目的地ごとに 6144 バイト(CDの3セクター)。128x128 RGB565 VQ。"""
import os, sys, struct, zlib, argparse, math
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); sys.path.insert(0, os.path.join(R, "tools"))
import numpy as np
from PIL import Image
from ui_emu import *
import ui_emu as U
from pvr import pvr_twiddle, pack, unpack, kmeans, from_vq
OUT = os.path.join(R, "build", "data", "ui")
SETS = ["hud", "over", "menu", "title", "select", "result"]
FIRST4 = {"hud": 0, "over": 22, "menu": 25, "title": 31, "select": 35, "result": 38}; LAST4 = {"hud": 21, "over": 24, "menu": 30, "title": 34, "select": 37, "result": 47}; BANK8 = 3   # どの組も重ならない。 色表の割り当て (4bpp=16色ごと、8bpp=256色ごと)
def upright(name, i, sub="Sprites"): return art(name, sub)[i][::-1].copy()
def premul(im): f = im.astype(float); f[..., :3] *= f[..., 3:] / 255; return f
def crop(im, th=8):
    ys, xs = np.nonzero(im[..., 3] > th); return im[ys.min():ys.max()+1, xs.min():xs.max()+1], int(xs.min()), int(ys.min())
def quant(ims, k):                           # ims: [枚数][変種] の乗算済み画像。画素の番号は変種の間で共通
    X = np.concatenate([np.concatenate([v.reshape(-1, 4) for v in vs], 1) for vs in ims]).round().astype(np.uint8); z = ~X.any(1); C, l = kmeans(X[~z], k - 1, 25)
    q = np.zeros(len(X), np.uint8); q[~z] = l + 1; C = np.concatenate([np.zeros((1, C.shape[1])), C]).round().astype(np.uint8); o = []; n = 0
    for vs in ims: h, w = vs[0].shape[:2]; o.append(q[n:n + h*w].reshape(h, w)); n += h * w
    return o, [C[:, 4*i:4*i+4] for i in range(C.shape[1] // 4)]
def tw(ix, bits):
    h, w = ix.shape; o = np.zeros(w * h, np.uint8); o[pvr_twiddle(w, h).ravel()] = ix.ravel(); return (o[0::2] | o[1::2] << 4).tobytes() if bits == 4 else o.tobytes()
def vq(im, kind):                            # im は使う形(乗算済み等)にした RGBA
    h, w = im.shape[:2]; X = im.reshape(h//2, 2, w//2, 2, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16); C, l = kmeans(X, 256, 12)
    q = pack(np.clip(C.round(), 0, 255).reshape(256, 2, 2, 4), kind); cb = np.stack([q[:, 0, 0], q[:, 1, 0], q[:, 0, 1], q[:, 1, 1]], 1).astype("<u2"); ix = np.zeros(h*w//4, np.uint8); ix[pvr_twiddle(w//2, h//2).ravel()] = l; return cb.tobytes() + ix.tobytes()
SPR = []; NAME = {}                          # (名前, 組, テクスチャ, x, y, w, h, 色表の選択)
FONT = {}
class Set:
    def __init__(s, name): s.name = name; s.n = SETS.index(name); s.tex = []; s.pal = []; s.p4 = FIRST4[name]; s.png = []
    def spr(s, nm, t, x, y, w, h, bank=0): NAME[nm] = len(SPR); SPR.append((nm, s.n, t, x, y, w, h, bank))
    def add(s, tcw, w, h, b, view): s.tex.append((tcw, w, h, b)); s.png.append(view); return len(s.tex) - 1
    def atlas(s, W, H, items, bits):         # items: (名前, [変種の画像], 色の組)。色の組が同じものは同じ16色を使う
        M = np.zeros((H, W), np.uint8); V = np.zeros((H, W, 4), np.uint8); sky = np.zeros(W, int); groups = {}
        for it in items: groups.setdefault(it[2], []).append(it)
        done = []
        for g, L in groups.items():
            ix, pals = quant([[premul(v) for v in it[1]] for it in L], 1 << bits); b0 = s.p4 if bits == 4 else BANK8
            for p in pals: s.pal.append((s.p4 * 16 if bits == 4 else BANK8 * 256, p)); s.p4 += bits == 4
            assert s.p4 <= LAST4[s.name] + 1, s.name
            done += [(it[0], q, b0, pals[0]) for it, q in zip(L, ix)]
        t = len(s.tex); best = None; rng = np.random.default_rng(1)
        for k in range(400):                 # 並べる順を少しずつ変えて、入った時の高さが最小のものを使う
            O = sorted(done, key=lambda d: (d[1].shape[1] < W * .75, -d[1].shape[0] * d[1].shape[1] ** (.5 * (k % 3)) * (1 + (rng.random() - .5) * .8 * (k > 2)))); sky[:] = 0; P = []
            for d in O:
                h, w = d[1].shape; top = np.lib.stride_tricks.sliding_window_view(np.append(sky, 0), w + 1).max(1); waste = top * w * 2 - np.convolve(sky, np.ones(w, int), "valid")[:len(top)]; x = int((top * W + waste / w).argmin()); y = int(top[x]); P.append((x, y)); sky[x:x + w + 1] = y + h + 1
            if best is None or sky.max() < best[0]: best = (int(sky.max()), O, P)
        assert best[0] <= H + 1, (s.name, "does not fit", W, H, best[0])
        for (nm, q, b, p), (x, y) in zip(best[1], best[2]): h, w = q.shape; M[y:y+h, x:x+w] = q; V[y:y+h, x:x+w] = p[q]; s.spr(nm, t, x, y, w, h, b)
        print(f"  {s.name} atlas {t}: {W}x{H} {bits}bpp used rows {best[0]}, fill {sum(d[1].size for d in done) / W / H:.0%}"); s.add((5 if bits == 4 else 6) << 27, W, H, tw(M, bits), V)
    def vq(s, nm, im, kind, sprs=None):      # sprs: [(名前,x,y,w,h)] または1枚全部
        h, w = im.shape[:2]; b = vq(im, kind); t = s.add(1 << 30 | {1555: 0, 565: 1, 4444: 2}[kind] << 27, w, h, b, from_vq(b, w, h, kind))
        for q in sprs or [(nm, 0, 0, w, h)]: s.spr(q[0], t, *q[1:])
    def write(s, ID):
        head = b""; off = 32 + 32 * len(s.tex) + sum(8 + 4 * len(p) for _, p in s.pal); off = (off + 31) & ~31; body = b""; pal = b""
        for tcw, w, h, b in s.tex: b += bytes(-len(b) % 32); head += struct.pack("<8I", tcw, w, h, off + len(body), len(b), 0, 0, 0); body += b
        for f, p in s.pal: pal += struct.pack("<2I", f, len(p)) + b"".join(struct.pack("<4B", c[2], c[1], c[0], c[3]) for c in p)
        d = struct.pack("<4s7I", b"CTUI", 1, len(s.tex), len(s.pal), ID, off, off + len(body), len(body)) + head + pal; d += bytes(off - len(d)) + body
        fn = os.path.join(OUT, s.name + ".pak"); open(fn, "wb").write(d); print(f"{fn}: {len(d)} bytes, VRAM {len(body)}, textures {len(s.tex)}, palettes {len(s.pal)}")
# ---- 元コードを動かして取り出すもの
CH = "".join(map(chr, range(33, 127)))
def glyphs(n, chars=CH):                     # 元の文字描画に1字ずつ書かせ、画像内の位置と送り幅を得る
    T = L4(0x2bb2cc); G = {}; ims = []
    def dr(t):
        st.clear(); flush(); call(0x4d580, n, ecx=T); call(0x4dd20, 0, ecx=T); call(0x4da20, 100, 100, ecx=T); b = t.encode() + b"\0"; mem[0x8f0000:0x8f0000+len(b)] = b; call(0x4ddf0, 0x8f0000, ecx=T); return [q for q in flush()[0] if q["mgr"] == "font"]
    for c in chars:
        a, b = dr(c + "A"); im = art("pfont")[a["i"]]; H, W = im.shape[:2]; u0, v0, u1, v1 = a["uv"]; x0, x1 = round(u0 * W), round(u1 * W); y0, y1 = round(v1 * H), round(v0 * H)
        g = premul(im[y0:y1][::-1][:, x0:x1].astype(float))
        if not g[-2].any(): g[-1] = 0        # 隣の行の切れ端
        if g.shape[:2] != (a["h"], a["w"]): g = np.stack([np.asarray(Image.fromarray(g[..., k].astype(np.float32)).resize((a["w"], a["h"]), Image.BOX)) for k in range(4)], -1)
        G[c] = (g, b["x"] - 100)
    return G, dr("A A")[-1]["x"] - 100 - G["A"][1] if "A" in G else 6
def fontblock(n, W, chars=CH):
    G, sp = glyphs(n, chars); h = max(g.shape[0] for g, _ in G.values()); x = y = 0; pos = {}; rows = [[]]
    for c, (g, adv) in G.items():
        if x + g.shape[1] + 1 > W: x = 0; y += h + 1
        pos[c] = (x, y, g.shape[1], adv); x += g.shape[1] + 1
    B = np.zeros((y + h, W, 4))
    for c, (g, _) in G.items(): x, yy = pos[c][:2]; B[yy:yy+g.shape[0], x:x+g.shape[1]] = g
    a = B[..., 3:]; im = np.where(a > 0, B[..., :3] * 255 / np.maximum(a, 1e-6), 0); im = np.clip(np.concatenate([im, a], 2).round(), 0, 255).astype(np.uint8)
    FONT[n] = (h, sp, pos); return (f"FONT{n}", [im], f"font{n}")
def layers(ls, cols):                        # 数字の3層を重ねて1枚にする
    o = np.zeros(ls[0].shape, float)
    for im, c in zip(ls, cols): p = premul(im); p[..., :3] *= np.array([c >> 16 & 255, c >> 8 & 255, c & 255]) / 255; o = p + o * (1 - p[..., 3:] / 255)
    a = o[..., 3:]; return np.concatenate([np.where(a > 0, o[..., :3] * 255 / np.maximum(a, 1e-6), 0), a], 2)
def frames(n, init=lambda: 0, each=lambda f: 0, **k):
    start(); call(0x55630); call(0x5af40); hud_state(**k); S4(0x2ba394, 2); init()
    for f in range(n):
        st.clear(); hud_state(**k); flush(); call(0x56810)
        for p in list(order):
            if p in order: st.clear(); call(L4(p + 0x14), p)
        each(f)
    return flush()
def bake(L, ids, S=4, scale=1.0, hide=()):   # 3D物体を元の行列で描いた絵と画面上の位置。hide の物体に隠れる所は抜く
    fb = np.zeros((480*S, 640*S, 4)); zb = np.zeros((480*S, 640*S))
    for o in L:
        if o["id"] in hide: draw3d(fb, zb, dict(o, alpha=255), S=S)
    fb[:] = 0
    for o in L:
        if o["id"] in ids: draw3d(fb, zb, dict(o, alpha=255), S=S)
    p = np.clip(fb, 0, 1).reshape(480, S, 640, S, 4).mean((1, 3)) * 255; a = p[..., 3]; ys, xs = np.nonzero(a > 3); y0, y1, x0, x1 = ys.min(), ys.max()+1, xs.min(), xs.max()+1; p = p[y0:y1, x0:x1]
    # fb の色は alpha=1 の画素だけに入っているので平均は乗算済み
    if scale != 1: W, H = round(p.shape[1]*scale), round(p.shape[0]*scale); p = np.stack([np.asarray(Image.fromarray(p[..., k].astype(np.float32)).resize((W, H), Image.BOX)) for k in range(4)], -1)
    a = p[..., 3:]; im = np.concatenate([np.where(a > 0, p[..., :3] * 255 / np.maximum(a, 1e-6), 0), a], 2); return np.clip(im.round(), 0, 255).astype(np.uint8), int(x0), int(y0), int(x1), int(y1)
def quads(L):                                # 運賃機械の数字1桁 = 物体22。画面の4隅、左から
    vb, ob, _ = bank("00"); m = ob[22]["meshes"][0]; v = vb[m["vb"]]; p = gxmd.field(v, "pos").astype(float); uv = gxmd.field(v, "uv0").astype(float); ix = sorted(set(np.unique(gxmd.tris(m))), key=lambda i: (-p[i][1], p[i][0])); r = []
    for o in L:
        if o["id"] != 22: continue
        q = p[ix] @ o["world"][:3, :3] + o["world"][3, :3]; z = 1 - q[:, 2]; f = 320 / math.tan(math.radians(30)); r.append([(320 + f*a/c, 240 - f*b/c) for (a, b, _), c in zip(q, z)])
    return sorted(r, key=lambda c: c[0][0]), uv[ix]
def names():
    s = lambda a: bytes(mem[a:a+60]).split(b"\0")[0].decode("latin1"); return [[(s(L4(L4(0x1cbe3c+4*c)+4*i)), L4(L4(0x1cbe48+4*c)+4*i)) for i in range(n)] for c, n in enumerate((35, 40, 35))]
def dxt1(b, w, h):
    a = np.zeros((h, w, 4), np.uint8)
    for k in range(w*h//16):
        c0, c1, bits = struct.unpack_from("<HHI", b, k*8); C = [np.array([(c >> 11)*255//31, (c >> 5 & 63)*255//63, (c & 31)*255//31, 255]) for c in (c0, c1)]; C += [(2*C[0]+C[1])//3, (C[0]+2*C[1])//3] if c0 > c1 else [(C[0]+C[1])//2, np.array([0, 0, 0, 255])]
        for j in range(16): a[k//(w//4)*4+j//4, k % (w//4)*4+j % 4] = C[bits >> 2*j & 3]
    return a
H = []                                       # ui_data.h の中身
def ctab(t, nm, rows, per=8): H.append(f"static const {t} {nm} = {{\n" + "\n".join("    " + " ".join(f"{r}," for r in rows[i:i+per]) for i in range(0, len(rows), per)) + "\n};")
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); A = ap.parse_args(); os.makedirs(OUT, exist_ok=True); start(); hud, over, menu, title, sel, res = P = [Set(n) for n in SETS]; NM = names(); chars = lambda t: "".join(sorted(set(t) - {" "}))
    allnames = "".join(n for c in NM for n, _ in c); g = lambda i: upright("gmcSprites", i); base = {}
    # ---- HUD
    big = [layers([g(7), g(1), g(5)], (0xffffff, m, 0xff0000))[:, :544] for m in (0xffb61d, 0xff0000)]; COL = [(0xffffff, 0x0197ff), (0xffffff, 0x10c202), (0xffffff, 0xffb720), (0xffffff, 0xff0000), (0xff0000, 0xff0000)]; small = [layers([g(4), g(2), g(3)], (0xffffff, m, t)) for m, t in COL]
    items = [("GAMETIME", [crop(g(0))[0]], "flame"), ("TIMEBONUS", [crop(upright("gameSprites", 9))[0]], "flame")]; off = {"GAMETIME": crop(g(0))[1:], "TIMEBONUS": crop(upright("gameSprites", 9))[1:]}
    rb = [struct.unpack("<4i", bytes(mem[0x1cb5b8+16*i:0x1cb5c8+16*i])) for i in range(12)]; rs = [struct.unpack("<4i", bytes(mem[0x1cb678+16*i:0x1cb688+16*i])) for i in range(14)]
    for i, (x, y, w, h) in enumerate(rb): items.append((f"BIG{i}", [b[y:y+h, x:x+w] for b in big], "big"))
    for i, (x, y, w, h) in enumerate(rs): items.append((f"SMALL{i}", [b[y+0:y+h, x:x+w] for b in small], "small"))
    for i, nm in enumerate(("BAD", "BADB", "RSB", "NORMAL", "NORMALB", "SLOW", "SLOWB", "SPEEDY", "SPEEDYB")):
        if i != 2: im, x, y = crop(upright("gameSprites", i)); items.append((nm, [im], "flame" if nm[-1] == "B" and i > 4 else "rate%d" % (i // 2))); off[nm] = (x, y)
    for i, nm in ((17, "W_EXIT"), (19, "W_PICKUP"), (21, "W_WRONG"), (23, "W_BRAKE")):
        im, x, y = crop(upright("gmcSprites", i)); items.append((nm, [im], "warn")); off[nm] = (x, y)
    S, L = frames(130, time=2700, total=1234567, fare=0); qT, quv = quads(L); T = bake(L, (26, 27)); GD = bake(L, (16, 17, 19)); _, Lr = frames(130, time=2700, gear=0); GR = bake(Lr, (16, 18, 19))
    drop = lambda: (S4(0x1cb4c4, 1), S4(0x1cb4c8, 1), S4(0x2bb208, 9), SF(0x2bb158, 1.0)); S, L = frames(41, drop, total=1234567, fare=9999999, rank=11); q = quads(L)[0]; q8 = lambda y0, y1: [c for c in q if y0 <= c[0][1] <= y1]
    ys = sorted(c[0][1] for c in q); print("  board digit rows", [round(y) for y in ys]); F = bake(L, (20, 21), hide=(23, 24, 26, 27)); K = bake(L, (23, 24), hide=(20, 21, 26, 27)); big8 = [("B_TOTAL", T), ("B_FARE", F), ("B_RANK", K), ("G_D", GD), ("G_R", GR)]
    H8 = [(c[2][1] - c[0][1], c) for c in q]; hs = sorted(set(round(h) for h, _ in H8)); rk = [c for h, c in H8 if h > 1.4 * min(hs)]; fr = [c for h, c in H8 if h <= 1.4 * min(hs)]; fr = [c for c in fr if min(abs(c[0][0] - t[0][0]) + abs(c[0][1] - t[0][1]) for t in qT) > 6]; print("  digits", len(qT), len(fr), len(rk))
    for r in range(4):                       # st nd rd th: 物体25
        o = [x for x in L if x["id"] == 25][0]; uvm = np.eye(4) if o["uv"] is None else o["uv"].copy(); uvm[2, 1] = 0 if r == 0 else -.25 * r; im = bake([dict(o, uv=uvm)], (25,)); items.append((f"R_{r}", [im[0]], "ord")); off[f"R_{r}"] = im[1:3]
        if A.png: Image.fromarray(im[0]).save(os.path.join(A.png, f"ord{r}.png"))
    items += [fontblock(5, 256, chars("Crazy Through!Jump!Drift!Finish!COMBO0123456789$.,x+-:EXPERTno arrowsno destination mark")), fontblock(9, 256, chars(allnames + "0123456789.km")), fontblock(14, 256, chars(allnames + "0123456789"))]
    go = bake([dict(id=i, world=np.array([[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, 1, 0], [x, 0, -8.0, 1.0]]), view=np.eye(4), proj=[60, 1.33, .1, 1e4], alpha=255, uv=None, mat=None) for i, x in ((3, -1.25), (8, 1.25))], (3, 8), scale=.68); items.append(("GO", [go[0]], "chrome"))
    # コイン: 元は色だけの3D(物体45/49)。正面の絵を描く
    coin = bake([dict(id=i, world=np.array([[.03, 0, 0, 0], [0, .03, 0, 0], [0, 0, .001, 0], [0, 0, z, 1.0]]), view=np.eye(4), proj=[60, 1.33, .1, 1e4], alpha=255, uv=None, mat=([*col, 1] + [0]*13, 0)) for i, z, col in ((45, 0, (1, .7, .3)), (49, .02, (.45, .25, .05)))], (45, 49), scale=1 / 17); items.append(("COIN", [coin[0]], "coin"))
    items += [("G_D", [GD[0]], "gd"), ("G_R", [GR[0]], "gr")]; T8 = ("G_D", "W_BRAKE", "COIN", "R_0", "R_1", "R_2", "R_3"); TF = ("FONT9", "FONT14", "GAMETIME", "TIMEBONUS")    # 置き場所の割り振り(空きが出ないように手で決めた)
    hud.atlas(256, 256, [(nm, [b[0]], "board") for nm, b in big8[:3]] + [(q[0], q[1], "board") for q in items if q[0] in T8], 8); hud.atlas(512, 512, [q for q in items if q[0] not in T8 + TF], 4); hud.atlas(256, 256, [q for q in items if q[0] in TF], 4)
    strip = art("bank00", "")[8]; ix, pl = quant([[strip.astype(float)]], 16); b0 = hud.p4; hud.pal.append((b0 * 16, pl[0])); hud.p4 += 1; hud.spr("STRIP", hud.add(5 << 27, 32, 512, tw(ix[0], 4), pl[0][ix[0]]), 0, 0, 32, 512, b0)
    # ---- 終了時
    _, L = frames(130, lambda: call(0x56790), time=0); L = [o for o in L if o["id"] in (11, 5, 7, 2, 12, 9)]; TU = bake(L, (11, 5, 7, 2, 12, 9), scale=.75); _, L = frames(60, lambda: call(0x552b0), time=2700); L = [o for o in L if o["id"] in (3, 0, 7, 2, 8, 13, 10)]; GO_ = bake(L, (3, 0, 7, 2, 8, 13, 10), scale=.75)
    oi = [("TIMEUP", [TU[0]], "chrome"), ("GAMEOVER", [GO_[0]], "chrome")]; w = [L4(L4(0x1cb8a0 + 4*i)) & 0xffff for i in range(9)]; w = [next(k for k in range(43) if L4(0x1f2908 + 0x118*k + 0x114) == L4(0x1cb8a0 + 4*i)) for i in range(9)]; print("  rank words", w)
    for i, k in enumerate(w): im, x, y = crop(upright("gmcSprites", k)); sc = 1 if im.shape[1] <= 511 else 511 / im.shape[1]; oi.append((f"WORD{i}", [im[:, :511]], "word")); off[f"WORD{i}"] = (x - upright("gmcSprites", k).shape[1] // 2, y - 32)
    over.atlas(512, 512, oi[2:], 4); over.atlas(512, 128, oi[:2], 4)
    for i, V in enumerate(over.png): b = vq(V, 4444); h, w = V.shape[:2]; over.tex[i] = (1 << 30 | 2 << 27, w, h, b); over.png[i] = from_vq(b, w, h, 4444)    # VQ: 街の中では VRAM が足りない(164KB -> 84KB)
    over.pal.clear()
    # ---- メニュー
    m = lambda i: upright("mSprites", i); full = np.zeros((512, 128, 4), np.uint8); menu.vq("BG0", m(60), 565); menu.vq("BG1", m(61), 565)
    for i, nm in ((10, "H_MODE"), (16, "H_WC"), (9, "H_GO"), (14, "H_SA")): menu.vq(nm, m(i), 565 if m(i)[..., 3].min() > 250 else 4444); 
    print("  header alpha", m(10)[..., 3].min(), "bg same", [np.array_equal(m(60 + k), upright("rSprites", 61 + k)) for k in (0, 1)])
    pf = lambda i: upright("pfont", i); mi = [("BAR_END", [m(3)], "bar"), ("BAR_MID", [m(2)], "bar"), ("HELP_END", [pf(51)], "help"), ("HELP_MID", [pf(52)], "help"), fontblock(4, 256), fontblock(15, 230), fontblock(10, 250)]
    menu.atlas(512, 256, mi, 4)
    # ---- 題名
    a, b, c = upright("gSprites", 3), upright("gSprites", 4), upright("gSprites", 5); title.vq("T_MID", b, 565); title.vq("T_SIDE", np.concatenate([a, c], 1), 565, [("T_L", 0, 0, 64, 512), ("T_R", 64, 0, 64, 512)])
    title.atlas(256, 128, [("LOADING", [crop(upright("gSprites", 0))[0]], "a"), ("HITMAKER", [crop(upright("gSprites", 1))[0]], "b"), ("SEGA", [crop(upright("gSprites", 2))[0]], "c")], 4); off["LOADING"] = crop(upright("gSprites", 0))[1:]
    # ---- 運転手選択: 元の描画に使わせた番号を記録する
    s = lambda i: upright("sSprites", i); fx = np.zeros((256, 512, 4), np.uint8); fs = []
    CARQ = ((0, 0, 512, 128), (0, 128, 512, 128), (0, 416, 64, 64), (64, 416, 64, 64), (0, 256, 512, 128), (0, 384, 512, 32))
    for d, (car, nm, on, on32) in enumerate(DRV):
        C = np.zeros((512, 512, 4), np.uint8); p = [s(k) for k in car]; C[0:128] = p[0]; C[128:256] = p[1]; C[256:384] = p[3]; C[384:416] = p[4]; C[416:480, 0:64] = p[2][:64]; C[416:480, 64:128] = p[2][64:]
        al = C[..., 3:].astype(float) / 255; W = np.concatenate([C[..., :3] * al + 255 * (1 - al), np.where(al > .3, 255, 0)], 2); W[..., :3] = np.where(al > .3, W[..., :3], 0); sel.vq(f"CAR{d}", W, 1555, [(f"CAR{d}_{k}", *q) for k, q in enumerate(CARQ)])
        sel.vq(f"NAME{d}", s(nm), 565)
        for k, (i, z) in enumerate(((on, 64), (on + 1, 64), (on32, 32), (on32 + 1, 32))):
            x, y = ((d + 12 * k) % 8 * 64, (d + 12 * k) // 8 * 64) if k < 2 else ((d + 12 * (k - 2)) % 16 * 32, 192 + (d + 12 * (k - 2)) // 16 * 32); im = s(i); im = np.where(im[..., 3:] > 100, np.concatenate([im[..., :3], np.full_like(im[..., 3:], 255)], 2), 0); fx[y:y+z, x:x+z] = im; fs.append((("FACE", "FACEG", "FS", "FSG")[k] + str(d), x, y, z, z))
    for k, L in enumerate((((1, 0, 0),), ((0, 0, 0),), ((2, 64, 64), (3, 0, 192), (4, 512, 192), (5, 0, 320), (6, 0, 448)))):       # 自転車、ベビーカー、馬車: [+0x2D0] = 1..3 の時、車の代わりに出る (0x6EB65)。車と同じ 6 枚に切る
        W = np.zeros((512, 640, 4), np.uint8)
        for i, x, y in L: im = s(i); al = im[..., 3:].astype(float) / 255; h, w = im.shape[:2]; W[y:y+h, x:x+w] = np.where(al > .3, np.concatenate([im[..., :3] * al + 255 * (1 - al), np.full_like(al, 255)], 2), W[y:y+h, x:x+w])
        C = np.zeros((512, 512, 4), np.uint8); left = W[:480].copy()
        for (cx, cy, w, h), (x, y) in zip(CARQ, ((64, 64), (0, 192), (512, 192), (512, 256), (0, 320), (0, 448))): C[cy:cy+h, cx:cx+w] = W[y:y+h, x:x+w]; left[y:y+h, x:x+w] = 0
        print("  ride", k, "pixels outside the pieces", int((left[..., 3] > 0).sum())); sel.vq(f"RIDE{k}", C, 1555, [(f"RIDE{k}_{n}", *q) for n, q in enumerate(CARQ)])
    sel.vq("FACES", fx, 1555, fs); sel.atlas(256, 256, [(f"CITY{i}", [crop(s(77 + (2, 1, 0)[i]))[0]], "city") for i in range(3)], 4)
    for i in range(3): off[f"CITY{i}"] = crop(s(77 + (2, 1, 0)[i]))[1:]
    # ---- 結果
    r_ = lambda i: upright("rSprites", i); res.vq("H_RESULT", r_(63), 565)
    for d in range(12): res.vq(f"CARD{d}", premul(r_(CARD(d))).round().astype(np.uint8), 4444)
    LET = [struct.unpack("<2i2B2xI", bytes(mem[a:a+16])) for a in [0x1cd170 + 16*i for i in range(14)] + [0x1cd100 + 16*i for i in range(6)]]; big46 = r_(46); ri = []; print("  letters", [a[:4] for a in LET])
    def word(l, r_i): c = np.zeros((160, 288, 4), np.uint8); c[32:160, 0:128] = r_(l); c[0:128, 128:256] = r_(r_i); c[0:128, 256:288] = r_(16); return c
    for i, (l, r) in enumerate(((34, 37), (27, 28), (20, 23), (3, 9), (12, 15))): i = i if i < 4 else "B"; im, x, y = crop(word(l, r)); ri.append((f"CLS{i}", [im], "tyre")); off[f"CLS{i}"] = (94 + x, 238 + y)
    im, x, y = crop(r_(41)); ri.append(("CLS10", [im], "tyre")); off["CLS10"] = (67 + x, 276 + y)
    for k in range(2): im, x, y = crop(r_(45)[:, 128*k:128*k+128]); ri.append((f"OUT{k}", [im], "tyre")); off[f"OUT{k}"] = (307 + 128 * k + x, 274 + y)      # 半分ずつ: 512 の絵の空いた所に入る
    for k, (x, y, w, h, _) in enumerate(LET): ri.append((f"L{k}" if k < 14 else "CLS%d" % (k - 10), [big46[y:y+h, x:x+w]], "letter"))      # 0..9, st nd rd th, S A B C D E
    for k in range(13): ri.append((f"M{k}", [r_(47)[32*k:32*k+32]], "letter"))
    for k in range(4, 10): off[f"CLS{k}"] = (140, 322)
    ln = r_(48); ln[..., 3] = 255 - ln[..., :3].max(2); ln[..., :3] = 255      # 元は白地に暗い点の不透明な絵を MIN 合成 (0x8007): 白は何も変えず、点だけが残る。濃さ = 255 - 明るさ
    ri.append(("LINE", [ln], "letter")); ri.append(fontblock(1, 511, "0123456789")); res.atlas(512, 512, [q for q in ri if q[0] in ("CLS0", "CLS1", "CLS2")], 4); res.atlas(512, 512, [q for q in ri if q[0] in ("CLS3", "CLS10", "CLSB", "OUT0", "OUT1")], 4); res.atlas(512, 256, [q for q in ri if q[2] != "tyre"], 4)
    # ---- 目的地の写真
    for c, n in zip(("ac", "lv", "sa"), (35, 40, 35)):
        d = open(os.path.join(MED, f"landmark_{c}.bin"), "rb").read(); b = b"".join(vq(dxt1(d[10240*i:10240*i+8192], 128, 128)[::LAND_FLIP], 565) for i in range(n)); open(os.path.join(OUT, f"land_{c}.bin"), "wb").write(b); print(f"land_{c}.bin", len(b))
    # ---- 表
    vb, ob, _ = bank("00"); me = ob[164]["meshes"][0]; v = vb[me["vb"]]; p = gxmd.field(v, "pos").astype(float); AR = []
    for t in gxmd.tris(me): q = p[t]; n = np.cross(q[1] - q[0], q[2] - q[0]); n /= np.linalg.norm(n) + 1e-12; n = n if np.dot(n, gxmd.field(v, "nrm")[t].mean(0)) >= 0 else -n; AR.append((q, n))
    H.append("enum { " + ", ".join(f"S_{q[0]}" for q in SPR) + ", S_COUNT };"); ctab("ui_spr_t", "SPR[S_COUNT]", ["{%d,%d,%d,%d,%d,%d,%d}" % q[1:] for q in SPR], 6)
    ks = sorted(FONT); H.append("enum { " + ", ".join(f"F_{k}" for k in ks) + ", F_COUNT };")
    ctab("ui_font_t", "FNT[F_COUNT]", ["{S_FONT%d,%d,%d,{%s}}" % (k, FONT[k][0], FONT[k][1], ",".join("{%d,%d,%d,%d}" % FONT[k][2].get(c, (0, 0, 0, FONT[k][1])) for c in CH)) for k in ks], 1)
    f1 = lambda v: "%.2ff" % v; Q = lambda t: ["{%s}" % ",".join("{%s,%s}" % (f1(x), f1(y)) for x, y in c) for c in t]; ctab("float", f"QTOTAL[{len(qT)}][4][2]", Q(qT), 2); ctab("float", f"QFARE[{len(fr)}][4][2]", Q(fr), 2); ctab("float", f"QRANK[{len(rk)}][4][2]", Q(rk), 2); ctab("float", "QUV[4][2]", ["{%.5ff,%.5ff}" % tuple(a) for a in quv])
    for nm, b in big8 + [("TIMEUP", TU), ("GAMEOVER", GO_)]: off[nm] = b[1:3]
    H.append("enum { " + ", ".join(f"X_{k} = {v[0]}, Y_{k} = {v[1]}" for k, v in off.items()) + " };")
    ctab("float", f"ARROW[{len(AR)}][4][3]", ["{%s}" % ",".join("{%.4ff,%.4ff,%.4ff}" % tuple(a) for a in (*q, n)) for q, n in AR], 1)
    for c, n in zip(("ac", "lv", "sa"), NM): ctab("ui_dest_t", f"DEST_{c}[{len(n)}]", ['{"%s",%d}' % (a, z) for a, z in n], 4)
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    open(os.path.join(R, "src", "dc", "ui_data.h"), "w", encoding="utf-8", newline="\n").write(f"/* tools/dc/convert_ui.py が作る。手で直さない。元の配置は docs/UI.md */\n#define UI_DATA_ID 0x{ID:08x}u\ntypedef struct {{ uint8_t set, tex; uint16_t x, y, w, h; uint8_t bank; }} ui_spr_t;\ntypedef struct {{ uint16_t x, y; uint8_t w, adv; }} ui_glyph_t;\ntypedef struct {{ uint16_t spr; uint8_t h, space; ui_glyph_t g[94]; }} ui_font_t;\ntypedef struct {{ const char *name; uint8_t zone; }} ui_dest_t;\n" + "\n".join(H) + "\n")
    for q in P:
        q.write(ID)
        if A.png:
            for i, v in enumerate(q.png): b = np.full(v.shape[:2] + (3,), (90, 0, 90), float); a = v[..., 3:] / 255.0; Image.fromarray(np.clip(v[..., :3] + b * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"pak_{q.name}{i}.png"))
LAND_FLIP = -1             # 元の写真は上下逆に入っている
def CARD(d): return next(k for k in range(64) if L4(0x1ee140 + 0x118*k + 0x114) == L4(0x1cd270 + 4 * (d + 8 if d < 4 else d if d < 8 else d - 8)))
# 運転手 0..11 (AC 4人, SA 4人, LV 4人 = 0x1a2ad0 の番号-13): sSprites の番号 (車5枚, 名前, 顔64色, 顔32色。灰色の顔は+1)。0x6e8a0 を都市ごと・12人表示で動かして記録した
DRV = [((11, 12, 13, 14, 15), 66, 106, 82), ((21, 22, 23, 24, 25), 68, 110, 86), ((31, 32, 33, 34, 35), 70, 114, 90), ((36, 37, 38, 39, 40), 71, 116, 92), ((51, 52, 53, 54, 55), 74, 122, 98), ((46, 47, 48, 49, 50), 73, 120, 96),
       ((26, 27, 28, 29, 30), 69, 112, 88), ((41, 42, 43, 44, 45), 72, 118, 94), ((7, 8, 62, 9, 10), 65, 104, 80), ((16, 17, 18, 19, 20), 67, 108, 84), ((56, 57, 62, 58, 59), 75, 124, 100), ((60, 61, 62, 63, 64), 76, 126, 102)]
if __name__ == "__main__": main()
