"""Prototype GXTX -> Dreamcast PowerVR2 texture conversion (twiddled 16-bit or VQ), with decoder for verification.
usage: pvr.py FILE.art OUT.png [n]   -> left: source, middle: twiddled 16 bit, right: VQ 256 codes"""
import sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
from PIL import Image
import gxtx
def pvr_twiddle(w, h):                      # PVR2: y gets the even bits, square blocks along the longer side
    s = min(w, h); x = np.arange(w)[None].repeat(h, 0); y = np.arange(h)[:, None].repeat(w, 1); r = np.zeros((h, w), np.int64)
    for b in range(s.bit_length() - 1): r |= ((y >> b) & 1) << (2 * b) | ((x >> b) & 1) << (2 * b + 1)
    return r + (np.maximum(x, y) // s) * s * s
def pack(im, kind):
    r, g, b, a = [im[..., i].astype(np.int64) for i in range(4)]
    if kind == 565: return (r * 31 + 127) // 255 << 11 | (g * 63 + 127) // 255 << 5 | (b * 31 + 127) // 255
    if kind == 1555: return (a > 127) << 15 | (r * 31 + 127) // 255 << 10 | (g * 31 + 127) // 255 << 5 | (b * 31 + 127) // 255
    return (a + 8) // 17 << 12 | (r + 8) // 17 << 8 | (g + 8) // 17 << 4 | (b + 8) // 17
def unpack(p, kind):
    k = np.full(p.shape, 255)
    if kind == 565: c = [(p >> 11) * 255 // 31, (p >> 5 & 63) * 255 // 63, (p & 31) * 255 // 31, k]
    elif kind == 1555: c = [(p >> 10 & 31) * 255 // 31, (p >> 5 & 31) * 255 // 31, (p & 31) * 255 // 31, (p >> 15) * 255]
    else: c = [(p >> 8 & 15) * 17, (p >> 4 & 15) * 17, (p & 15) * 17, (p >> 12) * 17]
    return np.stack(c, -1).astype(np.uint8)
def kind_of(im): u = im[..., 3]; return 565 if u.min() == 255 else 1555 if ((u == 0) | (u == 255)).all() else 4444
def kmeans(X, k=256, it=10):
    U, inv, cnt = np.unique(X, axis=0, return_inverse=True, return_counts=True); inv = inv.ravel()
    if len(U) <= k: return np.pad(U, ((0, k - len(U)), (0, 0))).astype("f4"), inv
    U = U.astype("f4"); C = U[np.random.default_rng(0).choice(len(U), k, replace=False, p=cnt / cnt.sum())]
    for _ in range(it):
        l = ((U ** 2).sum(1)[:, None] - 2 * U @ C.T + (C ** 2).sum(1)[None]).argmin(1); w = np.bincount(l, cnt, k)
        for j in range(U.shape[1]): C[:, j] = np.where(w > 0, np.bincount(l, cnt * U[:, j], k) / np.maximum(w, 1), C[:, j])
    return C, l[inv]
def to_vq(im, kind):
    h, w = im.shape[:2]; X = im.reshape(h // 2, 2, w // 2, 2, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16); C, l = kmeans(X)
    q = pack(np.clip(C.round(), 0, 255).reshape(256, 2, 2, 4), kind); cb = np.stack([q[:, 0, 0], q[:, 1, 0], q[:, 0, 1], q[:, 1, 1]], 1).astype("<u2")
    idx = np.zeros(h * w // 4, np.uint8); idx[pvr_twiddle(w // 2, h // 2).ravel()] = l; return cb.tobytes() + idx.tobytes()
def from_vq(b, w, h, kind):
    q = unpack(np.frombuffer(b, "<u2", 1024).astype(np.int64).reshape(256, 4), kind); i = np.frombuffer(b, np.uint8, w * h // 4, 2048)[pvr_twiddle(w // 2, h // 2)]; t = q[i]; o = np.zeros((h, w, 4), np.uint8)
    o[0::2, 0::2], o[1::2, 0::2], o[0::2, 1::2], o[1::2, 1::2] = t[..., 0, :], t[..., 1, :], t[..., 2, :], t[..., 3, :]; return o
def psnr(a, b): m = a[..., 3:] > 127; e = ((a[..., :3].astype(float) - b[..., :3]) ** 2 * m).sum() / max(1, m.sum() * 3); return 99 if e == 0 else 10 * np.log10(65025 / e)
if __name__ == "__main__":
    d = open(sys.argv[1], "rb").read(); es = gxtx.offsets(d); n = int(sys.argv[3]) if len(sys.argv) > 3 else 12
    S = Image.new("RGB", (3 * 132 * 3, (n + 2) // 3 * 132), (90, 0, 90)); P1, P2, B = [], [], [0, 0, 0]; k = 0
    for e in es:
        im, f, _ = gxtx.decode(d, e); h, w = im.shape[:2]
        if min(w, h) < 32 or w & (w - 1) or h & (h - 1): continue
        kd = kind_of(im); tw = np.zeros(w * h, "<u2"); tw[pvr_twiddle(w, h).ravel()] = pack(im, kd).ravel(); a = unpack(tw[pvr_twiddle(w, h)].astype(np.int64), kd)
        v = to_vq(im, kd); b = from_vq(v, w, h, kd); P1.append(psnr(im, a)); P2.append(psnr(im, b)); B[0] += w * h // 2 if f == 10 else w * h * gxtx.BPP[f] // 8; B[1] += w * h * 2; B[2] += len(v)
        if k < n:
            for j, q in enumerate((im, a, b)): S.paste(Image.fromarray(q[..., :3]).resize((128, 128), 0), (k % 3 * 396 + j * 132 + 2, k // 3 * 132 + 2))
        k += 1
        if k >= 60: break
    S.save(sys.argv[2]); print(os.path.basename(sys.argv[1]), k, "textures PSNR 16bit %.1f dB, VQ median %.1f / min %.1f dB" % (np.mean(P1), np.median(P2), min(P2)), "bytes src/16bit/VQ", B)
