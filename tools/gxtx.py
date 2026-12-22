"""GXTX decoder -> RGBA numpy.  usage: gxtx.py FILE.art OUT.png   (contact sheet)"""
import sys, struct, io
import numpy as np
from PIL import Image
BPP = {0: 16, 1: 16, 2: 8, 3: 8, 4: 16, 5: 16, 6: 32, 7: 32, 10: 4, 11: 8, 12: 8, 13: 8, 14: 8, 15: 8}
NAME = {0: "ARGB1555", 1: "ARGB4444", 2: "A8", 3: "L8", 4: "A8L8", 5: "RGB565", 6: "ARGB8888", 7: "XRGB8888", 10: "DXT1", 11: "DXT3", 12: "DXT5", 13: "DXT3", 14: "DXT5", 15: "P8"}
def offsets(d):
    if d[:4] == b"GXTX": return [0]
    n, = struct.unpack_from("<I", d); return list(struct.unpack_from(f"<{n}I", d, 4))
def morton(w, h):
    x = np.arange(w)[None, :].repeat(h, 0); y = np.arange(h)[:, None].repeat(w, 1); r = np.zeros((h, w), np.int64); s = 0; b = 0
    while (1 << b) < max(w, h):
        if (1 << b) < w: r |= ((x >> b) & 1) << s; s += 1
        if (1 << b) < h: r |= ((y >> b) & 1) << s; s += 1
        b += 1
    return r
def dxt(d, o, w, h, f):
    cc = {10: b"DXT1", 11: b"DXT3", 13: b"DXT3", 12: b"DXT5", 14: b"DXT5"}[f]; bs = 8 if f == 10 else 16
    W, H = max(w, 4), max(h, 4); n = W * H // 16 * bs
    hd = b"DDS " + struct.pack("<7I", 124, 0x81007, H, W, n, 0, 0) + b"\0" * 44 + struct.pack("<2I4s5I", 32, 4, cc, 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0)
    return np.array(Image.open(io.BytesIO(hd + d[o:o + n])).convert("RGBA"))[:h, :w]
def decode(d, base):
    w, h, sz, mips, ff = struct.unpack_from("<HHIHH", d, base + 4); f = ff & 0xFF; o = base + 16
    if f in (10, 11, 12, 13, 14): return dxt(d, o, w, h, f), f, mips
    B = BPP[f] // 8; m = morton(w, h)
    if B == 1: a = np.frombuffer(d, np.uint8, w * h, o)[m]
    else: a = np.frombuffer(d, "<u%d" % B, w * h, o)[m].astype(np.int64)
    k = np.full((h, w), 255)
    if f == 15:
        pal = np.frombuffer(d, np.uint8, 1024, o + sz - 1024 * (ff >> 8)).reshape(256, 4)[:, [2, 1, 0, 3]]; return pal[a], f, mips
    if f == 0: c = [(a >> 10 & 31) * 255 // 31, (a >> 5 & 31) * 255 // 31, (a & 31) * 255 // 31, (a >> 15) * 255]
    elif f == 1: c = [(a >> 8 & 15) * 17, (a >> 4 & 15) * 17, (a & 15) * 17, (a >> 12) * 17]
    elif f == 5: c = [(a >> 11) * 255 // 31, (a >> 5 & 63) * 255 // 63, (a & 31) * 255 // 31, k]
    elif f == 2: c = [k, k, k, a]
    elif f == 3: c = [a, a, a, k]
    elif f == 4: c = [a & 255, a & 255, a & 255, a >> 8]
    else: c = [a >> 16 & 255, a >> 8 & 255, a & 255, a >> 24 if f == 6 else k]
    return np.stack(c, -1).astype(np.uint8), f, mips
def sheet(p, out, cell=100, cols=14):
    d = open(p, "rb").read(); es = offsets(d); R = (len(es) + cols - 1) // cols; S = Image.new("RGB", (cols * cell, R * cell), (90, 0, 90))
    for i, e in enumerate(es):
        im = Image.fromarray(decode(d, e)[0], "RGBA"); im.thumbnail((cell - 4, cell - 4)); S.paste(im, (i % cols * cell + 2, i // cols * cell + 2), im)
    S.save(out)
if __name__ == "__main__": sheet(sys.argv[1], sys.argv[2])
