"""Shrinks the colour tables of small VQ textures in .pak files: 32x32 -> 64 entries, 64x64 -> 128 (of 256; the size stays).
usage: small_vq.py [FILE in build/data ...]  : default {ac,lv,sa,trafcar}.pak {ac,lv,sa}.prp chars/{peds,d00..d11}.pak v2/car00..11.pak -> build/data/vq/   Run after convert_city.py / convert_traffic.py.
ctpk_texture_t.reserved0 = bytes the hardware address lies before the data (entries that are not stored)."""
import os, struct, sys, concurrent.futures as F
import numpy as np
R = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); D = os.path.join(R, "build", "data"); BITS = {0: (1, 5, 5, 5), 1: (0, 5, 6, 5), 2: (4, 4, 4, 4)}
def unpack(v, f):
    a, r, g, b = BITS[f]; s = [(r+g+b, a), (g+b, r), (b, g), (0, b)]; v = v.astype(np.uint32)
    return np.stack([((v >> o & (1 << n) - 1) / ((1 << n) - 1) if n else np.ones(v.shape)) for o, n in s], -1)
def pack(x, f):
    a, r, g, b = BITS[f]; s = [(r+g+b, a), (g+b, r), (b, g), (0, b)]; o_ = np.zeros(x.shape[:-1], np.uint32)
    for k, (o, n) in enumerate(s):
        if n: o_ |= np.rint(np.clip(x[..., k], 0, 1) * ((1 << n) - 1)).astype(np.uint32) << o
    return o_.astype("<u2")
def shrink(cb, ix, f, N):
    """cb 256x4 texels, ix all indices -> new table, new indices, mean squared error in 0..255 units"""
    used = np.bincount(ix, minlength=256).astype(float); P = unpack(cb, f); w = np.array([2, .55, .8, .4])**.5; X = (P * w).reshape(256, 16)
    if f == 0: P[..., 1:] *= 1; X = (np.concatenate([P[..., :1], P[..., 1:] * P[..., :1]], -1) * w).reshape(256, 16)       # colour of a clear texel does not matter
    live = np.nonzero(used)[0]; Xl, W = X[live], used[live]
    if len(live) <= N: lab = np.arange(len(live)); C = [np.array([i]) for i in lab]; m = len(live)
    else:
        c = [int(np.argmax(W))]; d = ((Xl - Xl[c[0]])**2).sum(1)
        while len(c) < N: c.append(int(np.argmax(d * W))); d = np.minimum(d, ((Xl - Xl[c[-1]])**2).sum(1))
        K = Xl[c].copy()
        for _ in range(25):
            lab = ((Xl[:, None] - K[None])**2).sum(2).argmin(1)
            for k in range(N):
                q = lab == k
                if q.any(): K[k] = np.average(Xl[q], axis=0, weights=W[q])
                else: K[k] = Xl[np.argmax(((Xl - K[lab])**2).sum(1) * W)]
        lab = ((Xl[:, None] - K[None])**2).sum(2).argmin(1); m = N
    out = np.zeros((N, 4), "<u2")
    for k in range(m):
        q = live[lab == k]
        if len(q):
            u = used[q][:, None, None] * (P[q][..., :1] + 1e-3 if f == 0 else 1); al = np.average(P[q][..., :1], axis=0, weights=used[q]); col = (P[q][..., 1:] * u).sum(0) / np.broadcast_to(u, P[q][..., 1:].shape).sum(0); out[k] = pack(np.concatenate([al, col], -1), f)
    mp = np.zeros(256, np.uint8); mp[live] = lab + 256 - N; e = (unpack(out, f)[mp[ix].astype(int) - (256 - N)] - P[ix]) * 255; vis = P[ix][..., :1] > 0
    return out.tobytes(), mp[ix].tobytes(), float((e[..., 1:]**2 * vis).mean())
def run(name):
    b = bytearray(open(f"{D}/{name}", "rb").read()); n, to, tdo, tds = struct.unpack_from("<4I", b, 24); out = bytearray(); err = []; saved = 0
    for i in range(n):
        p = to + 32*i; off, sz, tcw, r0, w, h, src, fmt, vq, mip, adj, r1 = struct.unpack_from("<4I4H2BHI", b, p); d = bytes(b[tdo+off:tdo+off+sz]); N = {(32, 32): 64, (64, 64): 128}.get((w, h)) if vq and not r0 else None
        if N:
            t, ix, e = shrink(np.frombuffer(d, "<u2", 1024).reshape(256, 4), np.frombuffer(d, np.uint8, offset=2048), fmt, N); err.append(e); r0 = (256 - N)*8; d2 = t + ix; assert len(d2) == sz - r0; d = d2
        while len(out) % 32: out.append(0)
        struct.pack_into("<4I", b, p, len(out), len(d), tcw, r0); saved += sz - len(d); out += d
    assert len(out) <= tds; b[tdo:tdo+tds] = out + bytes(tds - len(out)); struct.pack_into("<I", b, 36, len(out)); os.makedirs(f"{D}/vq", exist_ok=True); open(f"{D}/vq/{os.path.basename(name)}", "wb").write(b); e = np.array(err or [1e-9])
    return f"{name}: {len(err)} of {n} textures, saved {saved} bytes, now {len(out)}; added error PSNR median {10*np.log10(65025/max(np.median(e),1e-9)):.1f} dB, worst 5% {10*np.log10(65025/max(np.quantile(e,.95),1e-9)):.1f} dB"
if __name__ == "__main__":
    with F.ProcessPoolExecutor(4) as x:
        for s in x.map(run, sys.argv[1:] or ("ac.pak", "lv.pak", "sa.pak", "trafcar.pak", "ac.prp", "lv.prp", "sa.prp", "chars/peds.pak", *[f"v2/car{i:02}.pak" for i in range(12)], *[f"chars/d{i:02}.pak" for i in range(12)])): print(s)
