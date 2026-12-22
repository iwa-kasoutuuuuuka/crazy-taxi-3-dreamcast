"""sweep.py TRACK03.iso   what one round needs from the disc when nothing was read before: the list of viewer.c ahead_round(), one sweep, times of model.py"""
import sys, struct, model
iso = sys.argv[1]; fs = {k: (a, n) for a, n, k in model.files(iso)}; f = open(iso, 'rb')
def rd(name, off, n): f.seek((fs[name][0] - 45000) * 2048 + off); return f.read(n)
def total(cmds, drive):
    head, t = None, 0
    for s, n in cmds: t += model.cost(drive, head, s, n); head = s + n
    return t
def want(out, name, off=0, n=0):
    if name not in fs: return
    a, size = fs[name]; n = n or size - off; p = off // 2048; e = min((off + n + 2047) // 2048, (size + 2047) // 2048)
    while p < e:
        k = min(e, (p // 64 + 1) * 64)
        if (a + 150 + p, k - p) not in out: out.append((a + 150 + p, k - p))
        p = k
def city(c, first):
    o = []
    if first: want(o, 'pass.vox', 0, 919 * 1024)
    for x in ['trafcar.pak', 'peds.pak'] + ['chars.map', 'man.mot' if 'man.mot' in fs else 'lite.mot', 'ped.mot', 'pw.mot'] * first: want(o, x)
    for x in ('sky', 'cam', 'wal', 'cl2', 'gam', 'trf', 'prp'): want(o, c + '.' + x)
    want(o, 'scr_%s.ctm' % c); pak = c + '.pak'; want(o, pak, 0, 131072)
    h = rd(pak, 0, 128); n, dp = struct.unpack_from('<2I', h, 16); tdo, tds = struct.unpack_from('<2I', h, 32); want(o, pak, 0, tdo + tds)
    x, _, z = struct.unpack('<3f', rd(c + '.cam', 0, 12)); g = set(); d = rd(pak, dp, 64 * n)
    for i in range(n):
        ox, oy, oz, sc, hx, hy, hz, r, off, sz = struct.unpack_from('<8f2I', d, 64 * i)
        if max(0, abs(x - ox) - hx) ** 2 + max(0, abs(z - oz) - hz) ** 2 < 2500 ** 2: g |= set(range(off // 131072, (off + sz - 1) // 131072 + 1))
    for k in sorted(g): want(o, pak, k * 131072, 131072)
    return o
def driver(n):
    o = []; eng = 'angel bixbite venus zax slash iceman cinnamon hotd axel bdjoe gena gus'.split()[n]
    for x in ('car%02d.pak' % n, 'd%02d.pak' % n, 'eng_%s.snd' % eng): want(o, x)
    want(o, 'drv_%s.vox' % eng, 0, 4096); return o
print('%-28s %8s %6s %7s %7s' % ('one sweep', 'KB', 'reads', 'GD s', 'GDEMU s'))
for c in ('ac', 'lv', 'sa'):
    for first in (1, 0):
        o = city(c, first); print('%-28s %8d %6d %7.1f %7.1f' % (c + (' first round' if first else ' later'), sum(n for _, n in o) * 2, len(o), total(o, 'GD'), total(o, 'GDEMU')))
o = driver(8); print('%-28s %8d %6d %7.1f %7.1f' % ('driver 8', sum(n for _, n in o) * 2, len(o), total(o, 'GD'), total(o, 'GDEMU')))
