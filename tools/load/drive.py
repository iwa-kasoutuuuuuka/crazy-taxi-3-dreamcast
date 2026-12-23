"""drive.py SERIAL.txt ...   streaming while driving from the @N lines of trace.c: nearest missing chunk (units of 0.1 m), music left, waiting chunks"""
import sys, re
print('%-10s %4s | %28s | %17s | %21s | %s' % ('', 's', 'missing in front: min 5% 50%', 'nearer 1000/2000', 'music ms: min 5% 50%', 'chunks waiting: mean max; breaks'))
for fn in sys.argv[1:]:
    t = open(fn, encoding='latin1').read().replace('\r', ''); t = t[t.index('@S', t.index(' play') - 14):]
    n = []; skip = 1            # the first record of every round also covers the loading before it, when nothing was there
    for l in t.split('\n'):
        if re.match(r'@S \d+ (?!play)', l): skip = 1
        m = re.match(r'@N (\d+) (-?\d+) (-?\d+) (-?\d+)$', l)
        if m and not skip: n.append(tuple(map(int, m.groups())))
        elif m: skip = 0
    f = sorted(x[1] for x in n); mu = sorted(x[3] for x in n); p = [int(x) for x in re.findall(r'pending (\d+)', t)][1:]; h = re.findall(r'held (\d+)', t)
    q = lambda a, k: a[min(len(a) - 1, int(len(a) * k))]
    v = lambda x: '-' if x > 1e8 else str(x)
    print('%-10s %4d | %9s %9s %8s | %7d %9d | %6d %6d %6d  | %5.1f %4d; %s' % (fn.split('/')[-1][:-4], len(n), v(f[0]), v(q(f, .05)), v(q(f, .5)), sum(x < 1000 for x in f), sum(x < 2000 for x in f), mu[0], q(mu, .05), q(mu, .5), sum(p) / max(1, len(p)), max(p or [0]), h[-1] if h else '?'))
