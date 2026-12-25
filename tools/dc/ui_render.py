"""ui.c が送った TA の列 + 色表 + VRAM (tools/dc/ui_host.c の dump 形式: 長さ, TA, 色表 1024 語, VRAM 8MB) を PVR と同じ見方で描く。
半透明は PVR と同じに画素ごとに 1/w の小さい順 (同じなら送った順)。usage: ui_render.py OUT_DIR FILE.ta ... """
import sys, os, struct, numpy as np
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from pvr import pvr_twiddle, unpack, from_vq
from PIL import Image
def texture(vr, pal, tcw, w, h):
    a = (tcw & 0x1fffff) << 3; f = tcw >> 27 & 7
    if tcw >> 30 & 1: return from_vq(vr[a:a + 2048 + w*h//4], w, h, {0: 1555, 1: 565, 2: 4444}[f]).astype(float)
    t = pvr_twiddle(w, h)
    if f == 5: b = np.frombuffer(vr, np.uint8, w*h//2, a); ix = np.stack([b & 15, b >> 4], 1).ravel()[t].astype(int) + (tcw >> 21 & 63) * 16
    elif f == 6: ix = np.frombuffer(vr, np.uint8, w*h, a)[t].astype(int) + (tcw >> 25 & 3) * 256
    else: return unpack(np.frombuffer(vr, "<u2", w*h, a)[t].astype(int), {0: 1555, 1: 565, 2: 4444}[f]).astype(float)
    p = pal[ix]; return np.stack([p >> 16 & 255, p >> 8 & 255, p & 255, p >> 24], -1).astype(float)
def sample(t, u, v):                         # バイリニア、端は止める
    h, w = t.shape[:2]; x = u * w - .5; y = v * h - .5; x0 = np.floor(x).astype(int); y0 = np.floor(y).astype(int); fx = (x - x0)[..., None]; fy = (y - y0)[..., None]; cx = lambda q: np.clip(q, 0, w - 1); cy = lambda q: np.clip(q, 0, h - 1)
    return (t[cy(y0), cx(x0)] * (1 - fx) + t[cy(y0), cx(x0 + 1)] * fx) * (1 - fy) + (t[cy(y0 + 1), cx(x0)] * (1 - fx) + t[cy(y0 + 1), cx(x0 + 1)] * fx) * fy
def render(fn, bg=(90, 115, 140)):
    b = fn if isinstance(fn, bytes) else open(fn, "rb").read(); n = struct.unpack_from("<I", b)[0]; d = np.frombuffer(b, "<u4", n // 4, 4).reshape(-1, 8); f = d.view("<f4"); pal = np.frombuffer(b, "<u4", 1024, 4 + n).astype(np.int64); vr = b[4 + n + 4096:]; cache = {}
    fb = np.empty((480, 640, 3)); fb[:] = bg; zb = np.zeros((480, 640)); P = []; hdr = None; strip = []; F = []; area = {0: 0.0, 2: 0.0, 4: 0.0}
    for i in range(len(d)):
        if d[i, 0] >> 29 == 4: hdr = [int(x) for x in d[i, :4]]; strip = []; continue
        strip.append(i)
        if len(strip) >= 3: P.append((hdr, strip[-3:]))
        if d[i, 0] >> 28 & 1: strip = []
    def key(q): L = q[0][0] >> 24 & 7; return {0: 0, 4: 1, 2: 2}[L]
    for (pcw, isp, tsp, tcw), v in sorted(P, key=key):
        L = pcw >> 24 & 7; p = f[v, 1:3].astype(float); z = f[v, 3].astype(float); uv = f[v, 4:6].astype(float); c = d[v, 6]; C = np.stack([c >> 16 & 255, c >> 8 & 255, c & 255, c >> 24], 1).astype(float)
        x0, y0 = np.maximum(np.floor(p.min(0)).astype(int), 0); x1, y1 = np.minimum(np.ceil(p.max(0)).astype(int), (640, 480)); D = (p[1, 0]-p[0, 0])*(p[2, 1]-p[0, 1]) - (p[2, 0]-p[0, 0])*(p[1, 1]-p[0, 1])
        if x1 <= x0 or y1 <= y0 or abs(D) < 1e-9: continue
        X, Y = np.meshgrid(np.arange(x0, x1) + .5007, np.arange(y0, y1) + .5003); w1 = ((X-p[0, 0])*(p[2, 1]-p[0, 1]) - (p[2, 0]-p[0, 0])*(Y-p[0, 1])) / D; w2 = ((p[1, 0]-p[0, 0])*(Y-p[0, 1]) - (X-p[0, 0])*(p[1, 1]-p[0, 1])) / D; W = np.stack([1 - w1 - w2, w1, w2], -1); ok = (W >= 0).all(-1); iz = W @ z; area[L] += ok.sum()
        col = W @ C
        if pcw & 8:
            k = (tcw, tsp & 63)
            if k not in cache: cache[k] = texture(vr, pal, tcw, 8 << (tsp >> 3 & 7), 8 << (tsp & 7))
            q = W @ uv; col = col * sample(cache[k], q[..., 0], q[..., 1]) / 255
        s = np.s_[y0:y1, x0:x1]; a = col[..., 3:] / 255
        if L == 4: ok &= a[..., 0] >= .5
        if L != 2: ok &= iz >= zb[s]; zb[s] = np.where(ok, iz, zb[s]); r = col[..., :3]
        else: ok &= iz >= zb[s]; F.append((np.flatnonzero(ok) // (x1 - x0) * 640 + y0 * 640 + np.flatnonzero(ok) % (x1 - x0) + x0, iz[ok], np.full(ok.sum(), tsp >> 29), col[ok])); continue
        fb[s] = np.where(ok[..., None], r, fb[s])
    if F:
        px, iz, md, col = (np.concatenate([q[k] for q in F]) for k in range(4)); o = np.lexsort((np.arange(len(px)), iz, px)); px, md, col = px[o], md[o], col[o]; st = np.r_[True, px[1:] != px[:-1]]; first = np.flatnonzero(st); rank = np.arange(len(px)) - first[np.cumsum(st) - 1]; flat = fb.reshape(-1, 3)
        for k in range(rank.max() + 1): q = rank == k; g = px[q]; a = col[q, 3:] / 255; m = md[q][:, None]; flat[g] = np.clip(col[q, :3] * np.where(m == 1, 1, np.where(m == 3, 1 - flat[g] / 255, a)) + flat[g] * (1 - a), 0, 255)
    return Image.fromarray(np.clip(fb, 0, 255).astype(np.uint8)), {k: round(float(v) / 307200, 2) for k, v in area.items()}, len(P)
if __name__ == "__main__":
    for fn in sys.argv[2:]:
        im, ar, n = render(fn); o = os.path.join(sys.argv[1], os.path.basename(fn)[:-3] + ".png"); im.save(o); print(os.path.basename(fn), "triangles", n, "screens OP/PT/TR", ar[0], ar[4], ar[2])
