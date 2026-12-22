"""Effect textures of Crazy Taxi 3 -> build/data/fx.pak (docs/FX.md).
usage: convert_fx.py [--out build/data/fx.pak] [--png atlas.png]
File: 32-byte head {"CTFX", version, texture count, file size, 0...}, count * 32-byte entries {tcw, width, height, offset, bytes, 0,0,0},
texture data (twiddled 16 bit, 32-byte aligned).  Texture 0: 128x128 ARGB4444 atlas of 4x4 tiles, order = FX_T_* in src/dc/fx.c; 1: 64x64 RGB565 lamp pool."""
import argparse, os, struct, sys
import numpy as np
from PIL import Image
H = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.normpath(os.path.join(H, "..", "..")); sys.path.insert(0, os.path.join(ROOT, "tools"))
import gxtx
from pvr import pvr_twiddle, pack
# bank25.art texture per tile; None = generated ground shadow
TILES = [47, 75, 76, 77, 34, 57, 60, 54, 32, 52, 71, 80, 73, 48, 50, None]
EDGE = {14, 12}                                   # tiles that must reach their border (tyre mark, shock strip): no transparent rim
RIPPLE, SKID = 11, 14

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
    ap = argparse.ArgumentParser(); ap.add_argument("--out", default=os.path.join(ROOT, "build", "data", "fx.pak")); ap.add_argument("--png"); A = ap.parse_args()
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
    tex = [(2 << 27, atlas, 4444), (1 << 27, lamp, 565)]; off = 32 + 32 * len(tex); ent = body = b""
    for tcw, im, kind in tex:
        b = twiddled(im, kind); ent += struct.pack("<8I", tcw, im.shape[1], im.shape[0], off, len(b), 0, 0, 0); body += b; off += len(b)
    os.makedirs(os.path.dirname(os.path.abspath(A.out)), exist_ok=True)
    open(A.out, "wb").write(struct.pack("<4s7I", b"CTFX", 1, len(tex), off, 0, 0, 0, 0) + ent + body); print(A.out, off, "bytes, VRAM", len(body))
    if A.png: Image.fromarray(atlas).save(A.png)
if __name__ == "__main__": main()
