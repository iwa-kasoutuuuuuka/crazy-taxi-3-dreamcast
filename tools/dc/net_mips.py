"""Small levels for steel lattices and nets (cut-out textures that have one level on the Xbox).
Averaged levels cut at half do not work: thin bars vanish, or whole rows tie and the net becomes a wall.  Here every level lets as much through as the full picture does
(measured as the chip draws it: bilinear, alpha test at one half), and the solid texels sit where the bars are.
usage: levels(rgba 0..255) -> list, largest first      check: net_mips.py BANK.art NUMBER.. [OUT.png]"""
import os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__))
S = 8                                                    # sample points per texel and axis
def shown(a, s=S):
    """share of the surface that passes the alpha test; a = 0/1 texels, the picture repeats"""
    f = (np.arange(s) + .5) / s; b, r = np.roll(a, -1, 0), np.roll(a, -1, 1); d = np.roll(b, -1, 1); n = 0
    for y in f:
        for x in f: n += ((a * (1 - x) + r * x) * (1 - y) + (b * (1 - x) + d * x) * y > .5).mean()
    return n / s / s
def _blur(n):
    d = np.minimum(np.arange(n), n - np.arange(n)); k = np.exp(-(d[:, None] ** 2 + d[None] ** 2) / (2 * .8 ** 2)); return np.fft.fft2(k / k.sum()).real
def place(m, k):
    """the k solid texels of a level whose blurred picture is nearest to that of the true shares m (swaps until nothing gets better).
    Levels above 16 texels take the k fullest places: swaps would give the bars dotted edges, and those flicker in motion"""
    n = len(m); a = np.zeros(n * n); a[np.argsort(-(m + 1e-6 * (np.add.outer(np.arange(n) * 7, np.arange(n) * 3) % 11)).ravel(), kind="stable")[:k]] = 1; a = a.reshape(n, n); G = _blur(n) ** 2; g = np.fft.ifft2(G).real; t = m * k / max(m.sum(), 1e-9)
    for _ in range(4 * n * n if n <= 16 else 0):
        e = np.fft.ifft2(np.fft.fft2(a - t) * G).real; on, off = np.nonzero(a.ravel() > .5)[0], np.nonzero(a.ravel() < .5)[0]
        if not len(on) or not len(off): break
        p = on[np.argsort(-e.ravel()[on])[:24]]; q = off[np.argsort(e.ravel()[off])[:24]]; dy = (p[:, None] // n - q[None] // n) % n; dx = (p[:, None] % n - q[None] % n) % n
        gain = 2 * (e.ravel()[p][:, None] - e.ravel()[q][None]) - 2 * (g[0, 0] - g[dy, dx]); i, j = np.unravel_index(gain.argmax(), gain.shape)
        if gain[i, j] <= 1e-9: break
        a[p[i] // n, p[i] % n] = 0; a[q[j] // n, q[j] % n] = 1
    return a
def levels(top):
    import convert_city as cc
    top = np.asarray(top).astype(float); n = max(top.shape[:2]); top = cc.resize(cc.bleed(top), n, n) if top.shape[0] != top.shape[1] else top; a = (top[..., 3] > 127) * 1.; top = np.concatenate([top[..., :3], a[..., None] * 255], -1); goal = shown(a); out = [cc.bleed(top)]; n = len(a); assert a.shape == (n, n)
    while n > 1:
        n //= 2; f = len(a) // n; m = a.reshape(n, f, n, f).mean((1, 3)); c = (top[..., :3] * a[..., None]).reshape(n, f, n, f, 3).sum((1, 3)) / np.maximum(a.reshape(n, f, n, f).sum((1, 3)), 1e-9)[..., None]
        best = None; k0 = int(round(goal * n * n)); near = range(max(0, k0 - n * n // 6 - 1), min(n * n, k0 + n * n // 6 + 1) + 1); step = max(1, len(near) // 24)
        for k in [*near][::step]:
            b = place(m, k); e = abs(shown(b) - goal)
            if best is None or e < best[0]: best = (e, b, k)
        if step > 1:
            for k in range(max(0, best[2] - step + 1), min(n * n, best[2] + step)):
                b = place(m, k); e = abs(shown(b) - goal)
                if e < best[0]: best = (e, b, k)
        b = best[1]; im = np.concatenate([c, m[..., None] * 255], -1); im = cc.bleed(im); im[..., 3] = b * 255; out.append(im)
    return out
def encode(top):
    """-> data of a compressed 1555 texture with small levels, as in the .pak, and the levels as the chip will see them"""
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "gpu")); import ctpk
    L = [x / 255 for x in levels(top)]; return ctpk.vq(L, 0, alpha=4., small=1.)
def size(top): n = max(top.shape[:2]); return n, n
def ground(data, n):
    """16 bit 565 texture with small levels -> the same, compressed"""
    sys.path.insert(0, os.path.join(os.path.dirname(HERE), "gpu")); import ctpk
    t = ctpk.Tex((0, 0, 0x88000000, 0, n, n, 0, 1, 0, 1, 4, 0), data); L = t.levels(); d, back = ctpk.vq(L, 1); print("   ground", n, "PSNR", [round(float(ctpk.psnr(x, y)), 1) for x, y in zip(L, back)][:4]); return d
if __name__ == "__main__":
    sys.path[:0] = [HERE, os.path.dirname(HERE)]; import gxtx; from PIL import Image
    art = open(sys.argv[1], "rb").read(); es = gxtx.offsets(art); rows = []
    for t in [int(x) for x in sys.argv[2:] if x.isdigit()]:
        top = gxtx.decode(art, es[t])[0]; d, back = encode(top); L = levels(top)
        print(t, top.shape[:2], "bytes", len(d), "shown", " ".join(f"{len(x)}:{shown(x[..., 3]):.3f}" for x in back), "| wrong alpha texels", [int(((x[..., 3] > 127) != (y[..., 3] > .5)).sum()) for x, y in zip(L, back)], "colour error %.1f" % (255 * np.sqrt(((L[0][..., :3] / 255 - back[0][..., :3]) ** 2 * back[0][..., 3:]).mean() / 3 * 3)))
        rows.append([np.asarray(Image.fromarray((np.where(x[..., 3:] > .5, (x[..., :3] * 1.8).clip(0, 1), [.9, .2, .9]) * 255).astype(np.uint8)).resize((256, 256), 0)) for x in back[:7]])
    if sys.argv[-1].endswith(".png"): Image.fromarray(np.concatenate([np.concatenate(r + [np.zeros((256, 256 * (7 - len(r)), 3), np.uint8)], 1) for r in rows])).save(sys.argv[-1])
