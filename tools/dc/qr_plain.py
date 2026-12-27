"""QR code out of a photo with nothing but numpy and Pillow, when neither opencv nor zxing-cpp is installed.
qr_plain.py PHOTO x,y x,y x,y x,y    centres of the three big squares (top left, top right, bottom left) and of the small one at the bottom right, in pixels of the photo -> the text"""
import sys, itertools
import numpy as np
from PIL import Image, ImageOps
ALIGN = {7: (6, 22, 38), 8: (6, 24, 42), 9: (6, 26, 46), 10: (6, 28, 50), 11: (6, 30, 54), 12: (6, 32, 58), 13: (6, 34, 62), 14: (6, 26, 46, 66), 15: (6, 26, 48, 70)}
BLOCKS = {(10, 'L'): (18, [(2, 68), (2, 69)]), (10, 'M'): (26, [(4, 43), (1, 44)]), (10, 'Q'): (24, [(6, 19), (2, 20)]), (10, 'H'): (28, [(6, 15), (2, 16)]),
          (11, 'L'): (20, [(4, 81)]), (11, 'M'): (30, [(1, 50), (4, 51)]), (11, 'Q'): (28, [(4, 22), (4, 23)]), (11, 'H'): (24, [(3, 12), (8, 13)]),
          (12, 'L'): (24, [(2, 92), (2, 93)]), (12, 'M'): (22, [(6, 36), (2, 37)]), (12, 'Q'): (26, [(4, 20), (6, 21)]), (12, 'H'): (28, [(7, 14), (4, 15)]),
          (13, 'L'): (26, [(4, 107)]), (13, 'M'): (22, [(8, 37), (1, 38)]), (13, 'Q'): (24, [(8, 20), (4, 21)]), (13, 'H'): (22, [(12, 11), (4, 12)]),
          (14, 'M'): (24, [(4, 40), (5, 41)]), (15, 'M'): (24, [(5, 41), (5, 42)])}            # the pages behind L+R+down
EXP = [1] * 512; LOG = [0] * 256
for i in range(1, 512): v = EXP[i - 1] << 1; EXP[i] = v ^ 0x11d if v > 255 else v
for i in range(255): LOG[EXP[i]] = i
mul = lambda a, b: EXP[LOG[a] + LOG[b]] if a and b else 0
inv = lambda a: EXP[255 - LOG[a]]
def ev(p, x):                                   # p: highest power first
    r = 0
    for c in p: r = mul(r, x) ^ c
    return r
def rs(b, ec):                                  # Berlekamp-Massey, roots by trial, magnitudes by solving
    n = len(b); S = [ev(b, EXP[i]) for i in range(ec)]
    if not any(S): return b, 0
    C, B, L, m, bb = [1], [1], 0, 1, 1          # lowest power first
    for i in range(ec):
        d = S[i]
        for j in range(1, L + 1): d ^= mul(C[j], S[i - j]) if j < len(C) else 0
        if not d: m += 1; continue
        T = C[:]; q = mul(d, inv(bb)); C += [0] * (len(B) + m - len(C))
        for j, c in enumerate(B): C[j + m] ^= mul(q, c)
        if 2 * L <= i: L, B, bb, m = i + 1 - L, T, d, 1
        else: m += 1
    pos = [p for p in range(n) if ev(C[::-1], EXP[(255 - p) % 255]) == 0]
    if len(pos) != L: raise ValueError("too many errors in a block")
    A = [[EXP[p * i % 255] for p in pos] + [S[i]] for i in range(L)]
    for c in range(L):
        k = next(r for r in range(c, L) if A[r][c]); A[c], A[k] = A[k], A[c]; f = inv(A[c][c]); A[c] = [mul(f, x) for x in A[c]]
        for r in range(L):
            if r != c and A[r][c]: g = A[r][c]; A[r] = [x ^ mul(g, y) for x, y in zip(A[r], A[c])]
    b = b[:]
    for r, p in enumerate(pos): b[n - 1 - p] ^= A[r][L]
    if any(ev(b, EXP[i]) for i in range(ec)): raise ValueError("block not repaired")
    return b, L
def homography(src, dst):
    A = []
    for (x, y), (u, v) in zip(src, dst): A += [[x, y, 1, 0, 0, 0, -u * x, -u * y, -u], [0, 0, 0, x, y, 1, -v * x, -v * y, -v]]
    return np.linalg.svd(np.array(A, float))[2][-1].reshape(3, 3)
def at(H, x, y): p = H @ np.array([x, y, np.ones_like(x)]); return p[0] / p[2], p[1] / p[2]
def read(fn, pts, log=print):
    im = np.asarray(ImageOps.exif_transpose(Image.open(fn)).convert('L'), float); d = np.hypot(pts[1][0] - pts[0][0], pts[1][1] - pts[0][1])
    I = np.pad(im, 1, mode='edge').cumsum(0).cumsum(1)
    def smooth(u, v, r):
        u0, u1 = (np.clip(np.round(u + s).astype(int), 0, im.shape[1] - 1) for s in (-r, r + 1)); v0, v1 = (np.clip(np.round(v + s).astype(int), 0, im.shape[0] - 1) for s in (-r, r + 1))
        return (I[v1, u1] - I[v0, u1] - I[v1, u0] + I[v0, u0]) / np.maximum((u1 - u0) * (v1 - v0), 1)
    for ver in range(10, 16):
        n = 17 + 4 * ver; src = [(3.5, 3.5), (n - 3.5, 3.5), (3.5, n - 3.5), (n - 6.5, n - 6.5)]; H = homography(src, pts); r = max(1, d / n * .2)
        t = np.arange(8, n - 8); u, v = at(H, t + .5, np.full(len(t), 6.5)); row = smooth(u, v, r); u, v = at(H, np.full(len(t), 6.5), t + .5); col = smooth(u, v, r)
        sign = np.where(t % 2, 1, -1); score = [np.corrcoef(sign, x)[0, 1] for x in (row, col)]; log("version %d: timing lines %.2f %.2f" % (ver, *score))
        if min(score) < .7: continue
        A = ALIGN[ver]; S, D = list(src), list(pts); g = np.array([(x, y) for y in range(5) for x in range(5)], float); want = np.array([1 if max(abs(x - 2), abs(y - 2)) != 1 else -1 for x, y in g]); want = -(want - want.mean())
        for a, b in itertools.product(A, A):            # the small squares: where does the pattern fit best
            if (a, b) in ((6, 6), (6, A[-1]), (A[-1], 6)): continue
            best = max((float(want @ smooth(*at(H, a - 2 + g[:, 0] + .5 + dx, b - 2 + g[:, 1] + .5 + dy), r)), dx, dy) for dx in np.arange(-.8, .81, .1) for dy in np.arange(-.8, .81, .1))
            S.append((a + .5, b + .5)); D.append(tuple(float(q) for q in at(H, a + .5 + best[1], b + .5 + best[2])))
        S = [S[i] for i in range(len(S)) if i != 3]; D = [D[i] for i in range(len(D)) if i != 3]; H = homography(S, D)
        e = np.hypot(*(np.array(at(H, *np.array(S).T)) - np.array(D).T)); log("fit of %d marks: worst %.1f pixels, a module is %.1f" % (len(S), e.max(), d / (n - 7)))
        y, x = np.mgrid[0:n, 0:n]; u, v = at(H, x.ravel() + .5, y.ravel() + .5); G = smooth(u, v, r).reshape(n, n)
        K = np.pad(G, 5, mode='edge'); th = np.array([[(K[j:j + 11, i:i + 11].max() + K[j:j + 11, i:i + 11].min()) / 2 for i in range(n)] for j in range(n)]); M = (G < th).astype(int)
        f = np.zeros((n, n), bool); f[:9, :9] = f[:9, -8:] = f[-8:, :9] = True; f[6] = f[:, 6] = True; f[:6, n - 11:n - 8] = f[n - 11:n - 8, :6] = True
        for a, b in itertools.product(A, A):
            if (a, b) not in ((6, 6), (6, A[-1]), (A[-1], 6)): f[b - 2:b + 3, a - 2:a + 3] = True
        fmt = [M[8, i] for i in (0, 1, 2, 3, 4, 5, 7, 8)] + [M[i, 8] for i in (7, 5, 4, 3, 2, 1, 0)]; best = None
        for k in range(32):
            c = k << 10
            for i in range(4, -1, -1):
                if c >> (10 + i) & 1: c ^= 0x537 << i
            c = (k << 10 | c) ^ 0x5412; h = sum((c >> (14 - i) & 1) != fmt[i] for i in range(15)); best = min(best or (99,), (h, k))
        lev, mask = {1: 'L', 0: 'M', 3: 'Q', 2: 'H'}[best[1] >> 3], best[1] & 7; log("level %s, mask %d, %d wrong bits in the format" % (lev, mask, best[0]))
        F = [lambda i, j: (i + j) % 2, lambda i, j: i % 2, lambda i, j: j % 3, lambda i, j: (i + j) % 3, lambda i, j: (i // 2 + j // 3) % 2, lambda i, j: i * j % 2 + i * j % 3, lambda i, j: (i * j % 2 + i * j % 3) % 2, lambda i, j: ((i + j) % 2 + i * j % 3) % 2][mask]
        bits = []; up = True; c = n - 1
        while c > 0:
            if c == 6: c -= 1
            for i in (range(n - 1, -1, -1) if up else range(n)):
                for j in (c, c - 1):
                    if not f[i, j]: bits.append(int(M[i, j]) ^ (F(i, j) == 0))
            up = not up; c -= 2
        by = [int(''.join(map(str, bits[i:i + 8])), 2) for i in range(0, len(bits) // 8 * 8, 8)]
        ec, gr = BLOCKS[ver, lev]; size = [k for c, k in gr for _ in range(c)]; bl = [[] for _ in size]; p = 0
        for i in range(max(size)):
            for q, k in enumerate(size):
                if i < k: bl[q].append(by[p]); p += 1
        for i in range(ec):
            for q in range(len(size)): bl[q].append(by[p]); p += 1
        out = []; fixed = []
        for q, k in enumerate(size): b, e = rs(bl[q], ec); out += b[:k]; fixed.append(e)
        log("bytes repaired in the blocks:", fixed, "of at most", ec // 2)
        s = ''.join('{:08b}'.format(b) for b in out); p = 0; txt = ''; AN = '0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ $%*+-./:'
        def take(k):
            nonlocal p; v = int(s[p:p + k] or '0', 2); p += k; return v
        while p + 4 <= len(s):
            m = take(4)
            if m == 0: break
            if m == 2:
                k = take(11)
                for _ in range(k // 2): v = take(11); txt += AN[v // 45] + AN[v % 45]
                if k & 1: txt += AN[take(6)]
            elif m == 1:
                k = take(12)
                for _ in range(k // 3): txt += '%03d' % take(10)
                if k % 3: txt += '%0*d' % (k % 3, take([0, 4, 7][k % 3]))
            elif m == 4: k = take(16); txt += bytes(take(8) for _ in range(k)).decode('utf-8', 'replace')
            else: raise ValueError("mode %d" % m)
        return txt
    raise ValueError("no version fits")
if __name__ == '__main__':
    if len(sys.argv) != 6: sys.exit(__doc__)
    print(read(sys.argv[1], [tuple(map(float, a.split(','))) for a in sys.argv[2:]], lambda *a: print(*a, file=sys.stderr)))
