"""画面表示(HUD・メニュー)の元コードを Python 上で動かし、描画命令を記録して絵にする(emu_ext.py を利用)。
スプライトは元の配列へ書かれた値、3Dは行列と物体番号を記録する。docs/UI.md の座標と C版(src/dc/ui.c)の答え合わせに使う。
usage: ui_emu.py hud OUT.png [time fare total tip rank gear]"""
import sys, os, struct, math
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import emu_ext as E
from phys_emu import *
import gxtx, gxmd, numpy as np
from PIL import Image
MED = os.path.join(ROOT, "extracted", "Media")
MGRS = {"g": (0x2bb2f8, "gSprites", 0x1dd3f0), "game": (0x2bb2a4, "gameSprites", 0x1ed438), "gmc": (0x2bb2d4, "gmcSprites", 0x1f2908), 
        "menu": (0x2bb2d8, "mSprites", 0x1d6440), "sel": (0x2bb2bc, "sSprites", 0x1ddeb0), "text": (0x2bb29c, "tSprites", 0x1e6d40), "font": (0x2bb298, "pfont", 0x1d2798)}
B = 0x900000; MB = 0x880000; TB = 0x890000; OBJ = 0x8a0000; OSZ = 0x100
img = {}; free = []; order = []; cur = {}; log = []
class St: view = None; world = None; proj = None; uv = None; mat = None; light = None
def art(name, sub="Sprites"):
    k = sub + name
    if k not in img:
        d = open(os.path.join(MED, sub, name + ".art") if sub else os.path.join(MED, name + ".art"), "rb").read(); img[k] = [gxtx.decode(d, e)[0] for e in gxtx.offsets(d)]
    return img[k]
def mgr(i, key, over=None):
    g, name, tab = MGRS[key]; name, tab = over or (name, tab); m = MB + 0x100 * i; arr = B + 0x20000 * i; t = TB + 0x1000 * i; im = art(name); mem[m:m+0x100] = bytes(0x100)
    S4(m + 0x38, 0x302); S4(m + 0x3c, 0x303); S4(m + 0x40, 0x8006)      # 0xab9f7: 始めの混ぜ方
    S4(g, m); S4(m, arr); S4(m + 4, 0); S4(m + 8, 1500); S4(m + 0xc, t); S4(m + 0x10, len(im)); S4(m + 0x14, len(im)); cur[key] = (m, arr, name)
    for q in range(4): S4(m + 0x18 + 4*q, 0xffffffff)
    SF(m + 0x28, 1.0); SF(m + 0x2c, 1.0)
    for k, a in enumerate(im):
        p = L4(tab + 0x118 * k + 0x114); S4(t + 12*k, 0x10000 * (i + 1) + k); S2(t + 12*k + 4, a.shape[1]); S2(t + 12*k + 6, a.shape[0]); S4(t + 12*k + 8, p); S2(p, k)
def mtx(a): return np.frombuffer(bytes(mem[a:a+64]), "<f4").reshape(4, 4).astype(float).copy()
def put(a, m): mem[a:a+64] = np.asarray(m, "<f4").tobytes()
def h_mul(a): put(a(1), mtx(a(2)) @ mtx(a(3))); r[0] = a(1); return 12
def h_view(a): St.view = mtx(a(1)); return 4
def h_world(a): St.world = mtx(a(1)); return 4
def h_proj(a): St.proj = [up("<f", pk("<I", a(k)))[0] for k in range(1, 5)]; return 16
def h_mat(a): St.mat = (up("<17f", mem[a(1):a(1)+68]), a(2)); return 8
def h_uv(a): St.uv = mtx(a(4)); return 16
def rec(n, al):
    def f(a):
        log.append(dict(id=a(1), world=St.world.copy(), view=St.view.copy(), proj=St.proj, alpha=a(3) if al else 255, uv=St.uv, mat=St.mat, light=St.light, seq=sum(L4(cur[k][0] + 4) for k in cur))); St.uv = None; return n
    return f
def h_malloc(a): return 4
def h_new(a):
    p = free.pop(); mem[p:p + OSZ] = bytes(OSZ); S4(p + 0x14, a(2)); order.append(p); r[0] = p; return 8
def h_del(a): order.remove(a(1)); free.append(a(1)); return 4
def h_sprintf(a):
    f = bytes(mem[a(2):a(2)+60]).split(b"\0")[0].decode("latin1"); out = ""; k = 3; i = 0
    import re
    for q in re.split(r"(%[-0-9.]*[a-z%])", f):
        if q[:1] == "%":
            if q[-1] == "f": v = up("<d", pk("<2I", a(k), a(k+1)))[0]; k += 2
            elif q[-1] == "s": v = bytes(mem[a(k):a(k)+80]).split(b"\0")[0].decode("latin1"); k += 1
            elif q[-1] == "%": out += "%"; continue
            else: v = sx(a(k), 32); k += 1
            out += q % v
        else: out += q
    b = out.encode("latin1") + b"\0"; mem[a(1):a(1)+len(b)] = b; r[0] = len(out); return 0
def h_strchr(a):
    p = a(1); c = a(2) & 255
    while mem[p] != c:
        if not mem[p]: r[0] = 0; return 0
        p += 1
    r[0] = p; return 0
def h_pow(a): y = st.pop(); x = st.pop(); st.append(x ** y); return 0
def h_modf(a): y = st.pop(); x = st.pop(); st.append(math.fmod(x, y)); return 0
def h_floor(a): st.append(math.floor(LD(r[4] + 4))); return 0
seed = [1]
def h_rand(a): seed[0] = (seed[0] * 214013 + 2531011) & 0xffffffff; r[0] = seed[0] >> 16 & 0x7fff; return 0
LN = []
def h_line(a): LN.append((up("<3f", mem[a(1):a(1)+12]), up("<3f", mem[a(2):a(2)+12]), a(3), up("<f", pk("<I", a(4)))[0])); return 16
nul = lambda n: lambda a: n
hooks.update({0xe4bb9: h_mul, 0xa6f90: h_view, 0xa6fe0: nul(0), 0xa79a0: h_world, 0xa7430: h_proj, 0xa4480: h_mat, 0xa44b0: lambda a: setattr(St, "mat", None) or 0, 0xab0f0: h_uv,
              0xa5640: rec(8, 0), 0xa5690: rec(12, 1), 0xa5600: lambda a: r.__setitem__(0, 0x100) or 4, 0xa46e0: nul(0), 0x5c3e0: lambda a: setattr(St, "light", "camera") or 0, 0x5c380: lambda a: setattr(St, "light", None) or 0, 0x15680: nul(0), 0x15650: nul(0),
              0x88720: h_new, 0x88860: h_del, 0x82330: nul(0), 0x96ad0: nul(0), 0xe5b51: h_sprintf, 0xe5d60: h_strchr, 0xe5e24: h_pow, 0xe60f6: h_modf, 0xe58b9: h_floor, 0xe581f: h_rand,
              0xa8840: h_line, 0x5ae30: lambda a: r.__setitem__(0, 1) or 0, 0xa2a20: nul(12), 0xa0c80: nul(12), 0x10640c: nul(4), 0xc5fb0: nul(0), 0x4d620: nul(0)})
def start(game=True):
    mem[0x800000:0xa00000] = bytes(0x200000)
    S4(0x2bb300, HEAP); S4(HEAP + 0x840, 0); put(HEAP + 0x40, np.eye(4)); put(0x20cad0, np.eye(4)); put(0x20c910, np.eye(4))
    for i, k in enumerate(MGRS): mgr(i, k)
    S4(0x2bb290, 0x8b0000); S4(0x2c3724, 0x8b0000); S4(0x2c9784, 0x8b0000); S4(0x2c977c, 0x8b1000); S4(0x2c27e4, 0x8b2000); S4(0x2c27f4, 0x8b3000)
    S4(0x2bb2cc, 0x8bf000); call(0x4d540, ecx=0x8bf000)
    free[:] = [OBJ + OSZ * i for i in reversed(range(200))]; order.clear(); log.clear(); St.view = np.eye(4); St.world = np.eye(4); St.proj = [60.0, 1.33333, .1, 1e4]
def flush():
    """記録した1フレーム分を返して消す: (スプライトの一覧, 3Dの一覧)"""
    S = []
    for k, (m, arr, name) in cur.items():
        for i in range(L4(m + 4)):
            q = arr + 0x48 * i; x, y, w, h = [sx(L2(q + 2*j), 16) for j in range(4)]; u0, v0, u1, v1 = up("<4f", mem[q+8:q+24])
            S.append(dict(mgr=k, art=name, tex=L4(q + 0x44), i=L4(q + 0x44) & 0xffff if L4(q + 0x44) < 0x100000 else -1, x=x, y=y, w=w, h=h, uv=(u0, v0, u1, v1), ang=L4(q + 0x18) & 0xffff, col=[L4(q + 0x30 + 4*j) for j in range(4)], blend=(mem[q+0x28], L4(q+0x1c), L4(q+0x20), L4(q+0x24)), c1=L4(q+0x2c), c2=L4(q+0x40)))
        S4(m + 4, 0)
    L = log[:]; log.clear(); return S, L
# ---- 絵にする(PCの確認用。3Dは三角形を1枚ずつ塗る)
def factor(k, s, a, d):                 # 0x40344/0x40348 の値。s, d = 色、a = 絵の濃さ
    return {0: 0.0, 1: 1.0, 0x300: s, 0x301: 1 - s, 0x302: a, 0x303: 1 - a, 0x306: d, 0x307: 1 - d}[k]
def tri(fb, zb, P, U, tex, C, A, spec=None, blend=(0x8006, 0x302, 0x303), over=None, near=False):      # blend = (式 0x40350, 元の係数, 先の係数)
    """P: 画面xyと1/z(3,3), U: uv(3,2) か None, C: rgb(3,3) 0..1, A: alpha"""
    x0, y0 = np.floor(P[:, :2].min(0)).astype(int); x1, y1 = np.ceil(P[:, :2].max(0)).astype(int); H, W = zb.shape
    x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, W - 1), min(y1, H - 1)
    if x1 < x0 or y1 < y0: return
    X, Y = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5)
    (ax, ay, _), (bx, by, _), (cx, cy, _) = P; D = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay)
    if abs(D) < 1e-9: return
    b = ((X - ax) * (cy - ay) - (cx - ax) * (Y - ay)) / D; c = ((bx - ax) * (Y - ay) - (X - ax) * (by - ay)) / D; a = 1 - b - c
    ok = (a >= 0) & (b >= 0) & (c >= 0); iz = a * P[0, 2] + b * P[1, 2] + c * P[2, 2]; z = zb[y0:y1+1, x0:x1+1]; ok &= iz >= z - 1e-7
    if not ok.any(): return
    w = np.stack([a * P[0, 2], b * P[1, 2], c * P[2, 2]], -1) / iz[..., None]; rgb = w @ C; al = np.full(iz.shape, A, float)
    if U is not None and tex is not None:
        uv = w @ U; h, ww = tex.shape[:2]; tu, tv = uv[..., 0] * ww - .5, uv[..., 1] * h - .5; iu, iv = np.floor(tu).astype(int), np.floor(tv).astype(int); fu, fv = (tu - iu)[..., None], (tv - iv)[..., None];
        if near: iu, iv = np.floor(uv[..., 0] * ww).astype(int), np.floor(uv[..., 1] * h).astype(int); fu = fv = 0.0
        g = lambda y, x: tex[y % h, x % ww].astype(float)
        t = ((g(iv, iu) * (1 - fu) + g(iv, iu + 1) * fu) * (1 - fv) + (g(iv + 1, iu) * (1 - fu) + g(iv + 1, iu + 1) * fu) * fv) / 255.0; rgb = rgb * t[..., :3]; al = al * t[..., 3]
    ok &= al > 0.02; f = fb[y0:y1+1, x0:x1+1]; aa = np.where(ok, al, 0)[..., None]
    if over is not None: q = w @ over[0]; g2 = over[1]; h, ww = g2.shape[:2]; o2 = g2[np.floor(q[..., 1] * h).astype(int) % h, np.floor(q[..., 0] * ww).astype(int) % ww] / 255.0; rgb = o2[..., :3] + rgb * (1 - o2[..., 3:])      # 2枚目の絵: 0x20 -> D3DTOP 0x10 (0xaabd9) = 前乗算の絵の濃さで重ねる
    if spec is not None: rgb = np.clip(rgb, 0, 1) + w @ spec
    s, d = np.clip(rgb, 0, 1), f[..., :3]; x, y = s * factor(blend[1], s, aa, d), d * factor(blend[2], s, aa, d); q = {0x8006: x + y, 0x800a: x - y, 0x800b: y - x, 0x8007: np.minimum(s, d), 0x8008: np.maximum(s, d)}[blend[0]]
    f[..., :3] = np.where(ok[..., None], np.clip(q, 0, 1), d); f[..., 3:] = 1 - (1 - f[..., 3:]) * (1 - aa); z[ok] = iz[ok]
BK = {}
def bank(n):
    if n not in BK: BK[n] = gxmd.parse(open(os.path.join(MED, f"bank{n}.mdl"), "rb").read())
    return BK[n]
CAMERA_LIGHT = (.8, .9, .8, (.2281, .6083, .7603))      # 0x5c3e0 (値 0x1cc064): 環境、拡散、鏡面、光へ向かう向き (カメラの向きの空間)
def draw3d(fb, zb, o, bk="00", S=1):  # 射影行列(0xa9e60)は [3][3]=1 のまま: w = 1 - z
    """元の描き方 (0xa4710): 絵の番号の語の 0x400 = 周りの映り込み。0x30000 (0xf3e6d: NV2A の 0x8512) = 反射した向き u - 2n(n・u)、u = 目 (カメラの空間の原点) から頂点へ。a6f90 の行列で絵の座標にする。
    tag 2 = 光を受ける (材質 = hdr 11 拡散、12 環境、13 鏡面、10 鋭さ。0xa4480 の色は 旗4 = 拡散、旗2 = 環境 に掛かる)、受けない時は頂点の色"""
    vb, ob, _ = bank(bk); tx = art("bank" + bk, ""); M = o["world"]; f = 320 * S / math.tan(math.radians(o["proj"][0]) / 2); q = ob[o["id"]]
    for m in q["meshes"]:
        v = vb[m["vb"]]; p = gxmd.field(v, "pos").astype(float) @ M[:3, :3] + M[3, :3]; n = gxmd.field(v, "nrm") @ M[:3, :3]; n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
        uv = gxmd.field(v, "uv0").astype(float) if "uv0" in v["off"] else None; tex = tx[m["tex"][0]] if m["tex"] else None
        env = bool(m["stages"]) and m["stages"][0] >> 30 & 1 and m["stages"][0] >> 31; eye = p / np.maximum(np.linalg.norm(p, axis=1), 1e-9)[:, None]
        if env: q3 = eye - 2 * n * (eye * n).sum(1)[:, None]; uv = q3 @ o["view"][:3, :2] + o["view"][3, :2]
        elif o["uv"] is not None and uv is not None: uv = uv @ o["uv"][:2, :2] + o["uv"][2, :2]
        spec = None; rgbf = lambda c: np.array([(c >> s & 255) / 255 for s in (24, 16, 8)])
        if m["tag"] & 2:
            A, D, X, L = o.get("light") if isinstance(o.get("light"), tuple) else CAMERA_LIGHT; dif, amb = rgbf(m["hdr"][11]), rgbf(m["hdr"][12]); mt = o["mat"]
            if mt: dif = dif * (mt[0][:3] if mt[1] & 4 else 1); amb = amb * (mt[0][4:7] if mt[1] & 2 else 1)
            col = amb * A + dif * D * np.maximum(n @ np.array(L), 0)[:, None]
            if m["tag"] & 8: h = np.array(L) - eye; h /= np.linalg.norm(h, axis=1)[:, None]; e = up("<f", struct.pack("<I", m["hdr"][10]))[0] * .5; spec = rgbf(m["hdr"][13]) * X * (np.maximum((n * h).sum(1), 0) ** e * (n @ np.array(L) > 0))[:, None]
        elif "col" in v["off"] and m["tag"] & 0x10: col = gxmd.field(v, "col")[:, [2, 1, 0]] / 255
        else: col = np.ones((len(p), 3))
        z = np.maximum(1 - p[:, 2], .01); P = np.stack([320 * S + f * p[:, 0] / z, 240 * S - f * p[:, 1] / z, 1 / z], 1)
        for t in gxmd.tris(m): tri(fb, zb, P[t], uv[t] if uv is not None else None, tex, np.clip(col[t], 0, 1), o["alpha"] / 255, None if spec is None else spec[t], over=(gxmd.field(v, "uv1").astype(float)[t], tx[m["tex"][1]]) if len(m["tex"]) > 1 and m["stages"][7] & 0xfff == 0x20 else None)
HALF = 0                                # .5 = as on the Xbox, where sprites lie half a pixel off (0x100d80). 0 = the nearest texel, for the converters
def draw2d(fb, s, tex=None, S=1):
    a = tex if tex is not None else art(s["art"])[s["i"]]
    t = s["ang"] * math.pi / 32768; c, n = math.cos(t), math.sin(t); w, h = s["w"], s["h"]
    P = np.array([[0, 0], [w * c, w * n], [-h * n, h * c], [w * c - h * n, w * n + h * c]]) + [s["x"] + HALF, s["y"] + HALF]; u0, v0, u1, v1 = s["uv"]
    U = np.array([[u0, v0], [u1, v0], [u0, v1], [u1, v1]]); C = np.array([[(q >> k & 255) / 255 for k in (16, 8, 0)] for q in s["col"]]); A = [(q >> 24) / 255 for q in s["col"]]; z = np.zeros(fb.shape[:2]); bl = s["blend"][1:4] if s["blend"][0] else (0x8006, 1, 0)
    for q in ((0, 1, 2), (1, 3, 2)): q = list(q); tri(fb, z, np.c_[P[q] * S, np.ones(3)], U[q], a, C[q], np.mean(A), None, bl, near=not HALF); z[:] = 0
def show(fb): return Image.fromarray((np.clip(fb[..., :3], 0, 1) * 255).astype(np.uint8))
def hud_state(time=45*60, fare=0, total=0, tip=0, rank=99, gear=1, mode=0, cust=0, state=4):
    S4(0x2ba38c, mode); S4(0x2ba384, 0); S4(0x2ba370, 1); S4(0x2ba388, 0); S4(0x2bb32c, time); S4(0x2bb340, total); S4(0x2bb344, fare); S4(0x2bb350, tip); S4(0x1cb4d0, rank); S4(0x21c964, gear); S4(0x2bb364, cust); S4(0x21c8b4, 0)
if __name__ == "__main__":
    start(); a = [int(v) for v in sys.argv[3:]]; call(0x55630); hud_state(*a); n = 130
    for f in range(n): hud_state(*a); st.clear(); flush(); call(0x56810); [call(L4(p + 0x14), p) for p in list(order) if p in order]
    S, L = flush(); fb = np.zeros((480, 640, 4)); fb[..., :3] = (.35, .45, .55); zb = np.zeros((480, 640))
    for o in L: print("3D", hex(o["id"]), np.round(o["world"][3], 3), o["proj"], o["alpha"]); draw3d(fb, zb, o)
    for s in S: print("2D", s["mgr"], s["i"], s["x"], s["y"], s["w"], s["h"], [hex(c) for c in s["col"][:2]], s["blend"]); draw2d(fb, s)
    show(fb).save(sys.argv[2])
