"""Effect textures of Crazy Taxi 3 -> build/data/fx.pak (docs/FX.md).
usage: convert_fx.py [--out build/data/fx.pak] [--png atlas.png] [--hop src/dc/fx_hop.h] [--coin src/dc/fx_coin.h]
File: 32-byte head {"CTFX", version, texture count, file size, 0...}, count * 32-byte entries {tcw, width, height, offset, bytes, 0,0,0},
texture data (twiddled 16 bit, 32-byte aligned).  Texture 0: 128x128 ARGB4444 atlas of 4x4 tiles, order = FX_T_* in src/dc/fx.c; 1: 64x64 RGB565 lamp pool;
2: 64x64 ARGB4444 VQ (tcw bit 30; bytes = 2048 + w * h / 4), 2x2 tiles: green fire and flash of a jump, wake, bubble.  VQ, because the rectangles of the green fire are drawn
smaller than the picture and lie on each other: with 16 bits per texel the chip read it anew all the time (Crazy X 1-H, docs/GPU.md 15).
--hop: the models of the green fire (44ad0: bank25 11A..126 all wheels, 127..12D rear wheels, 12E..134 flash) as a table: flat rectangles, cut to the part of the picture that is not empty.
--coin: the signs in the ring over the waiting customers (97CA0: bank00 31 = $, 2E 2F 30 = groups of 2, 3, 4)."""
import argparse, os, struct, sys
import numpy as np
from PIL import Image
H = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.normpath(os.path.join(H, "..", "..")); sys.path.insert(0, os.path.join(ROOT, "tools"))
import gxtx
from pvr import pvr_twiddle, pack
sys.path.insert(0, os.path.join(ROOT, "tools", "gpu")); import ctpk
# bank25.art texture per tile; None = generated ground shadow
TILES = [47, 75, 76, 77, 34, 57, 60, 54, 32, 52, 71, 80, 73, 48, 50, None]
EDGE = {14, 12}                                   # tiles that must reach their border (tyre mark, shock strip): no transparent rim
RIPPLE, SKID = 11, 14
TILES2 = [68, 69, 84, 82]; FIRE = (12, 5, 52, 52)  # x0 y0 x1 y1: the part of picture 68 that is not empty

def hop_table(fn):
    import gxmd
    vbs, objs, _ = gxmd.parse(open(os.path.join(ROOT, "extracted", "Media", "bank25.mdl"), "rb").read()); O = {o["id"] >> 12: o for o in objs}; Q = []; at = [0]
    for i in range(0x11A, 0x12E):
        for m in O[i]["meshes"]:
            vb = vbs[m["vb"]]; ix = np.unique(gxmd.tris(m)); p, uv, a = gxmd.field(vb, "pos")[ix].astype(float), gxmd.field(vb, "uv0")[ix].astype(float), gxmd.field(vb, "col")[ix, 3]
            assert len(ix) == 4 and m["tex"] == [68] and len(set(a.tolist())) == 1
            du, dv = p[0] - p[3], p[2] - p[3]                # corners: u right / left, v top / bottom
            if np.linalg.norm(np.cross(du, dv)) < .5 or a[0] < 12: continue
            assert np.abs(p[3] + du + dv - p[1]).max() < .05
            u0, v0, su, sv = uv[3, 0], uv[3, 1], uv[0, 0] - uv[3, 0], uv[2, 1] - uv[3, 1]; f = lambda u, v: p[3] + du * (u / 64 - u0) / su + dv * (v / 64 - v0) / sv
            A, B, C = f(FIRE[0], FIRE[1]), f(FIRE[2], FIRE[1]), f(FIRE[0], FIRE[3])
            q = np.concatenate([(B + C) / 2 * 4, (B - A) / 2 * 8, (C - A) / 2 * 8]).round().astype(int); assert np.abs(q).max() < 128
            Q.append(q.tolist() + [int(a[0])])
        at.append(len(Q))
    r = [float(np.abs(gxmd.field(vbs[O[i]["meshes"][0]["vb"]], "pos")[np.unique(gxmd.tris(O[i]["meshes"][0]))]).max()) for i in range(0x12E, 0x135)]
    open(fn, "w", newline="\n").write("/* made by tools/dc/convert_fx.py --hop from bank25.mdl: the green fire of 44ad0 */\n"
        "static const uint8_t HOP_AT[%d] = { %s };             /* first rectangle of each step: 13 for all wheels, 7 more for the rear ones */\n" % (len(at), ", ".join(map(str, at)))
        + "static const float HOP_FLASH[7] = { %s };\n" % ", ".join("%.2ff" % x for x in r)
        + "static const struct { int8_t c[3], u[3], v[3]; uint8_t a; } HOP[%d] = {   /* middle * 4, half sides * 8, opacity */\n" % len(Q)
        + "".join("    " + " ".join("{{%d,%d,%d},{%d,%d,%d},{%d,%d,%d},%d}," % tuple(q) for q in Q[k:k + 4]) + "\n" for k in range(0, len(Q), 4)) + "};\n"); print(fn, len(Q), "rectangles")

def coin_table(fn):
    import gxmd
    vbs, objs, _ = gxmd.parse(open(os.path.join(ROOT, "extracted", "Media", "bank00.mdl"), "rb").read()); O = {o["id"] >> 12: o for o in objs}; P = []; T = []; at = [0]
    ring = gxmd.field(vbs[O[0x2D]["meshes"][0]["vb"]], "pos")[np.unique(gxmd.tris(O[0x2D]["meshes"][0]))].astype(float); r = np.hypot(ring[:, 0], ring[:, 1])
    assert len(ring) == 48 and set(np.round(r, 1)) == {11.5, 16.0} and abs(np.abs(ring[:, 2]).max() - 3.7) < .01       # the ring itself is calculated in fx.c
    for i in (0x31, 0x2E, 0x2F, 0x30):
        m, = O[i]["meshes"]; t = np.array(gxmd.tris(m)).reshape(-1, 3); ix, inv = np.unique(t, return_inverse=True); p = gxmd.field(vbs[m["vb"]], "pos")[ix].astype(float); assert np.abs(p[:, 2]).max() < .01
        q, back = np.unique((p[:, :2] * 8).round().astype(int), axis=0, return_inverse=True); assert np.abs(q).max() < 128
        t = back.ravel()[inv.reshape(-1, 3)]; t = [k for k in t.tolist() if len(set(k)) == 3]; T += [[a + len(P) for a in k] for k in t]; P += q.tolist(); at.append(len(T))
    open(fn, "w", newline="\n").write("/* made by tools/dc/convert_fx.py --coin from bank00.mdl: the signs of 97ca0 */\n"
        "static const uint8_t SIGN_AT[5] = { %s };        /* first triangle of $, 2, 3, 4 */\n" % ", ".join(map(str, at))
        + "static const int8_t SIGN_P[%d][2] = {              /* place * 8 */\n    " % len(P) + ", ".join("{%d,%d}" % tuple(q) for q in P) + "\n};\n"
        + "static const uint8_t SIGN_T[%d][3] = {\n    " % len(T) + ", ".join("{%d,%d,%d}" % tuple(q) for q in T) + "\n};\n"); print(fn, len(P), "points", len(T), "triangles")

def shrink(im, w, h):                             # box filter on premultiplied colour, so transparent texels do not bleed
    f = im.astype(float); a = f[..., 3:] / 255; p = np.concatenate([f[..., :3] * a, f[..., 3:]], 2)
    ky, kx = im.shape[0] / h, im.shape[1] / w
    if ky < 1: p = np.repeat(p, int(1 / ky), 0); f = np.repeat(f, int(1 / ky), 0)
    if kx < 1: p = np.repeat(p, int(1 / kx), 1); f = np.repeat(f, int(1 / kx), 1)
    box = lambda q: q.reshape(h, q.shape[0] // h, w, q.shape[1] // w, q.shape[2]).mean((1, 3))
    p, flat = box(p), box(f)[..., :3]; A = p[..., 3:] / 255
    rgb = np.where(A > 1 / 255, p[..., :3] / np.maximum(A, 1e-6), flat)
    return np.clip(np.concatenate([rgb, p[..., 3:]], 2).round(), 0, 255).astype(np.uint8)

def shadow(n=32):                                 # placeholder shape: rounded rectangle with a soft edge
    t = (np.arange(n) + .5) / n * 2 - 1; x, y = np.meshgrid(np.abs(t), np.abs(t)); r = .35
    d = np.hypot(np.maximum(x - (.8 - r), 0), np.maximum(y - (.86 - r), 0)) - r
    o = np.full((n, n, 4), 255, np.uint8); o[..., 3] = (np.clip(.5 - d / .26, 0, 1) * 255).round(); return o

def twiddled(im, kind):
    h, w = im.shape[:2]; o = np.zeros(w * h, "<u2"); o[pvr_twiddle(w, h).ravel()] = pack(im, kind).ravel(); return o.tobytes()

def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--out", default=os.path.join(ROOT, "build", "data", "fx.pak")); ap.add_argument("--png"); ap.add_argument("--hop"); ap.add_argument("--coin"); A = ap.parse_args()
    if A.hop: hop_table(A.hop)
    if A.coin: coin_table(A.coin)
    d = open(os.path.join(ROOT, "extracted", "Media", "bank25.art"), "rb").read(); e = gxtx.offsets(d); atlas = np.zeros((128, 128, 4), np.uint8)
    for k, t in enumerate(TILES):
        src = None if t is None else gxtx.decode(d, e[t])[0]
        if k == SKID: src = src[16:48]                       # the middle rows: the ends of the original fade out, segments would look dashed
        im = shadow() if t is None else shrink(src, 32, 32)
        if k == RIPPLE: im[0, :, 3] = 0; im[:, 0, 3] = 0     # quarter ring: right and lower side meet the next quarter
        elif k not in EDGE: im[[0, -1], :, 3] = 0; im[:, [0, -1], 3] = 0         # transparent rim against bleeding between tiles
        y, x = k // 4 * 32, k % 4 * 32; atlas[y:y + 32, x:x + 32] = im
    lamp = shrink(gxtx.decode(d, e[70])[0], 64, 64); lamp[..., 3] = 255
    lamp[[0, -1], :, :3] = 0; lamp[:, [0, -1], :3] = 0
    two = np.zeros((64, 64, 4), np.uint8)
    for k, t in enumerate(TILES2):
        src = gxtx.decode(d, e[t])[0]
        if t == 68: src = np.asarray(Image.fromarray(src[FIRE[1]:FIRE[3], FIRE[0]:FIRE[2]]).convert("RGBa").resize((64, 64), Image.BILINEAR).convert("RGBA"))
        im = shrink(src, 32, 32); im[[0, -1], :, 3] = 0; im[:, [0, -1], 3] = 0
        y, x = k // 2 * 32, k % 2 * 32; two[y:y + 32, x:x + 32] = im
    tex = [(2 << 27, atlas, 4444), (1 << 27, lamp, 565), (1 << 30 | 2 << 27, two, 4444)]; off = 32 + 32 * len(tex); ent = body = b""
    for tcw, im, kind in tex:
        b = ctpk.vq([ctpk.unpack(pack(im, kind), 2)], 2)[0] if tcw >> 30 & 1 else twiddled(im, kind); ent += struct.pack("<8I", tcw, im.shape[1], im.shape[0], off, len(b), 0, 0, 0); body += b; off += len(b)
    os.makedirs(os.path.dirname(os.path.abspath(A.out)), exist_ok=True)
    open(A.out, "wb").write(struct.pack("<4s7I", b"CTFX", 1, len(tex), off, 0, 0, 0, 0) + ent + body); print(A.out, off, "bytes, VRAM", len(body))
    if A.png: Image.fromarray(np.concatenate([atlas, np.pad(two, ((0, 64), (0, 0), (0, 0)))], 1)).save(A.png)
if __name__ == "__main__": main()
