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
    if first: [want(o, x) for x in ('ja_load.pak', 'chars.map', 'man.mot' if 'man.mot' in fs else 'lite.mot', 'traf.snd')]
    for x in ('rail%s.snd', '%s.sky', '%s.cam'): want(o, x % c)
    pak = c + '.pak'; want(o, pak, 0, 131072)
    for x in ('zon', 'pvs', 'wal', 'cl2'): want(o, c + '.' + x)
    h = rd(pak, 0, 128); n, dp = struct.unpack_from('<2I', h, 16); tdo, tds = struct.unpack_from('<2I', h, 32); want(o, pak, 0, tdo + tds)
    x, _, z = struct.unpack('<3f', rd(c + '.cam', 0, 12)); d = rd(pak, dp, 64 * n)
    for i in range(n):
        ox, oy, oz, sc, hx, hy, hz, r, off, sz = struct.unpack_from('<8f2I', d, 64 * i)
        if max(0, abs(x - ox) - hx) ** 2 + max(0, abs(z - oz) - hz) ** 2 < 2500 ** 2:
            for k in range(off // 131072, (off + sz - 1) // 131072 + 1): want(o, pak, k * 131072, 131072)
    want(o, 'scr_%s.ctm' % c, 0, 65536)
    for x in (c + '.lit', c + '.gam', 'trafcar.pak', c + '.trf', c + '.prp', 'ped.mot' * first, 'peds.pak', 'pw.mot', c + '.ral'): want(o, x)
    want(o, 'pass.vox', 0, 84 * 1024); return o
# start.lz: the same blocks packed, the nearest copy in front of the head (readahead.c locate)
lz = {}; lz0 = 0
if 'start.lz' in fs:
    lz0 = fs['start.lz'][0] + 150; h = rd('start.lz', 0, 65536); _, nf, ne, _ = struct.unpack_from('<4I', h)
    nm = [h[16 + 28 * i:40 + 28 * i].split(b'\0')[0].decode() for i in range(nf)]
    for i in range(ne):
        a, u, n, w = struct.unpack_from('<HBBI', h, 16 + 28 * nf + 8 * i)
        if nm[a] in fs: lz.setdefault(fs[nm[a]][0] + 150 + u * 64, []).append((lz0 + (w >> 8), w & 255, n))
def packed(cmds):
    head = lz0; o = []
    for s, n in cmds:
        c = [x for x in lz.get(s, []) if x[2] >= n]
        if c: s, n = min(c, key=lambda x: (x[0] - head) % 2 ** 32)[:2]
        o.append((s, n)); head = s + n
    return o
def driver(n):
    o = []; eng = 'angel bixbite venus zax slash iceman cinnamon hotd axel bdjoe gena gus'.split()[n]
    for x in ('car%02d.pak' % n, 'd%02d.pak' % n, 'eng_%s.snd' % eng): want(o, x)
    want(o, 'drv_%s.vox' % eng, 0, 4096); return o
print('%-22s %8s %6s %7s %7s %7s   %8s %6s %7s %7s %7s' % (('one sweep',) + ('KB', 'reads', 'GD s', 'GDEMU s', 'CARD s') * 2))
def line(t, o): print('%-22s' % t + '  '.join(' %8d %6d %7.1f %7.1f %7.1f' % (sum(n for _, n in q) * 2, len(q), total(q, 'GD'), total(q, 'GDEMU'), total(q, 'CARD')) for q in (o, packed(o))))
for c in ('ac', 'lv', 'sa'):
    for first in (1, 0): line(c + (' first round' if first else ' later'), city(c, first))
line('driver 8', driver(8))
