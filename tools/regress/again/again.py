#!/usr/bin/env python3
"""again.py SYMS DIR_A ROUND_A DIR_B ROUND_B [N] [-v]   is round B the same as round A?  car, traffic, sounds, display, rules and pictures of the first N steps.
Exit 0 = the same. -v lists the static variables that differed before the first step (what is only a counter or a clock differs too: read it, it is no verdict)."""
import sys, struct
from collections import Counter
v = '-v' in sys.argv; a = [x for x in sys.argv[1:] if x != '-v']; syms, da, ra, db, rb = a[:5]; N = int(a[5]) - 1 if len(a) > 5 else 1 << 30
A, B = (f'{d}/{r}' for d, r in ((da, ra), (db, rb))); bad = []
def lines(f):
    try: return open(f, errors='replace').read().splitlines()
    except OSError: return []
S = [[l for l in lines(x + '.steps') if int(l.split(' ', 1)[0]) <= N] for x in (A, B)]
if not S[0] or len(S[0]) != len(S[1]): bad.append(f'steps {len(S[0])} / {len(S[1])}')
i = next((i for i, (x, y) in enumerate(zip(*S)) if x != y), None)
if i is not None:
    p, q = S[0][i].split(), S[1][i].split(); bad.append(f'{"car" if p[1:7] != q[1:7] else "traffic" if p[7] != q[7] else "input"} from step {i + 1}: {" ".join(p[1:])} / {" ".join(q[1:])}')
def ev(x):
    d = {}
    for l in lines(x + '.events'):
        t = l.split(' ', 2)
        if l == '0 SOUND go 0': continue                # AGAIN in a replay: the song goes on, nothing is loaded
        if len(t) > 1 and int(t[0]) <= N: d.setdefault(t[1], []).append(l)
    return d
E = ev(A), ev(B)
for k in sorted(set(E[0]) | set(E[1])):
    x, y = (e.get(k, []) for e in E)
    if x == y: continue
    j = next((j for j, (m, n) in enumerate(zip(x, y)) if m != n), min(len(x), len(y)))
    n = sum((Counter(x) - Counter(y)).values()), sum((Counter(y) - Counter(x)).values())
    if k == 'DRAW': note = f'vertices of {n[0]} pictures differ, first {x[j] if j < len(x) else "-"} / {y[j] if j < len(y) else "-"}, last {[l for l in x if l not in set(y)][-1:]}'; bad.append(note); continue
    bad.append(f'{k} {n[0]} / {n[1]} lines only on one side, first: {x[j] if j < len(x) else "-"} | {y[j] if j < len(y) else "-"}')
import glob, os
for f in sorted(glob.glob(A + '_[0-9]*.ppm')):
    g = B + f[len(A):]
    if not os.path.exists(g): bad.append(f'picture {g} missing'); continue
    p, q = (open(z, 'rb').read()[15:] for z in (f, g))
    if p == q: continue
    n = m = 0
    for i in range(0, len(p), 1920):
        if p[i:i + 1920] != q[i:i + 1920]:
            for j in range(i, i + 1920, 3):
                d = max(abs(p[j + c] - q[j + c]) for c in range(3)); n += d > 0; m = max(m, d)
    bad.append(f'picture {f[len(A) + 1:-4]}: {n} pixels, by up to {m}')
print(f'{B} against {A}: ' + ('the same' if not bad else 'DIFFERENT')); [print('   ', b) for b in bad]
if v:
    ma, mb = (open(x + '.mem', 'rb').read() for x in (A, B)); at = 0
    for l in open(syms):
        n = int(l.split()[1]); x, y = ma[at:at + n], mb[at:at + n]; at += n
        if x == y: continue
        w = 8 if n % 8 == 0 else 4 if n % 4 == 0 else 1; d = []
        for o in range(0, n, w):
            if x[o:o + w] != y[o:o + w]:
                if w == 8 and all(1 << 40 < struct.unpack('<Q', z[o:o + 8])[0] < 1 << 47 for z in (x, y)): continue
                d.append(o)
        if d:
            o = d[0]; f = (lambda z: z[o:o + w].hex() if w == 1 else ' '.join(f'{u}({struct.unpack("<f", struct.pack("<I", u))[0]:.4g})' for u in struct.unpack(f'<{w // 4}I', z[o:o + w])))
            print(f'   var {l.split()[2]} [{n}]: {len(d)} of {n // w} words, +{o}: {f(x)} / {f(y)}')
sys.exit(bool(bad))
