"""model.py SERIAL.txt TRACK03.iso [-f]   loading times from a trace (trace.c): what the drive was asked, in which phase, and what a drive would need for it.

GD     GD-ROM: 1.2 MB/s inside to 1.8 MB/s outside (CAV), 0.2 s + 0.2 s * sqrt(distance / full stroke) per jump, up to 128 sectors are read over
GDEMU  1.5 MB/s, 10 ms for a command somewhere else, 1 ms for the next one in a row
These two are ASSUMPTIONS; the second now stands for a slower card.
CARD   3447 KB/s, 5.5 ms and 0.9 ms: measured on the console with a GDEMU, docs/CONSOLE10.md. The time of the CPU is what the emulator took between the commands. -f: list per file"""
import sys, re, struct
FIRST = 45150
def rate(s): return 1.2e6 * max(1.0, 1 + 1.25 * (s - FIRST) / 504150.0) ** .5
def cost(drive, head, s, n):
    if drive == 'CARD': return (.0009 if head == s else .0055) + n * 2048 / (3447 * 1024.0)
    if drive == 'GDEMU': return (.001 if head == s else .010) + n * 2048 / 1.5e6
    r = rate(s)
    if head is None: t = .4
    elif 0 <= s - head <= 128: t = .002 + (s - head) * 2048 / r
    else: t = .2 + .2 * (abs(s - head) / 504150.0) ** .5
    return t + n * 2048 / r
def files(iso):
    f = open(iso, 'rb'); f.seek(16 * 2048); pvd = f.read(2048)
    lba, size = struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0]
    f.seek((lba - 45000) * 2048); d = f.read(size); i = 0; out = [(lba, size, '(dir)')]
    while i < size:
        n = d[i]
        if not n: i = (i // 2048 + 1) * 2048; continue
        nm = d[i + 33:i + 33 + d[i + 32]]
        if len(nm) > 1: out.append((struct.unpack_from('<I', d, i + 2)[0], struct.unpack_from('<I', d, i + 10)[0], nm.decode('latin1').split(';')[0].lower()))
        i += n
    return sorted(out)
def name(fs, s):
    s -= 150
    for a, n, k in fs:
        if a <= s < a + max(1, (n + 2047) // 2048): return k
    return '(iso)'
def phases(lines):
    """-> [(title, [commands (t0, sector, n, t1)], t_begin, t_end)]"""
    out = []; cur = ['power on', [], 0, 0]; t = 0; title = ''
    def cut(title):
        nonlocal cur
        cur[3] = t; out.append(cur); cur = [title, [], t, t]
    for l in lines:
        m = re.match(r'@([RSOH]) (\d+) ?(.*)', l)
        if m:
            t = int(m[2]) / 1e6
            if m[1] == 'R':
                q = m[3].split()
                if len(q) < 4: continue                 # line broken by another thread
                s, n, e = map(int, q[:3]); cur[1].append((t, s, n, e / 1e6)); t = e / 1e6
            elif m[1] == 'S' and m[3] == 'movie': cut('movie')
            elif m[1] == 'S' and m[3] == 'menu' and cur[0] not in ('load menu', 'menus'): cut('load menu')
            elif m[1] == 'S' and m[3] == 'car': cut('load round' + title)
            elif m[1] == 'S' and m[3] == 'play' and cur[0].startswith('load round'): cut('play')
            elif m[1] == 'S' and m[3] == 'leave city' and cur[0] == 'play': cut('leave, load result')
            elif m[1] == 'S' and m[3] == 'stage result': cut('load result')
        elif l.startswith('MOVIE'): cut('load menu')
        elif l.startswith('MENU screen'):
            if cur[0] == 'load menu': cut('menus')
        elif l.startswith('MENU start'): title = l[10:].rstrip()
        elif l.startswith('RESULT shown'): cut('result')
    cur[3] = t; out.append(cur)
    return out
def table(serial, iso, per_file=False):
    fs = files(iso); lines = open(serial, encoding='latin1').read().replace('\r', '').split('\n')
    head = None; seen = set(); rows = []
    for title, cmds, a, b in phases(lines):
        gd = em = ca = 0.0; seeks = sect = again = 0; busy = 0; end = a; by = {}
        for t0, s, n, t1 in cmds:
            gd += cost('GD', head, s, n); em += cost('GDEMU', head, s, n); ca += cost('CARD', head, s, n)
            if head is None or not 0 <= s - head <= 128: seeks += 1
            head = s + n; sect += n
            for k in range(s, s + n): again += k in seen; seen.add(k)
            busy += max(0, t1 - max(t0, end)); end = max(end, t1)
            q = by.setdefault(name(fs, s), [0, 0]); q[0] += 1; q[1] += n
        cpu = max(0, b - a - busy)
        rows.append((title, b - a, len(cmds), seeks, sect * 2048, again * 2048, cpu, gd, em, by, ca))
    print('%-46s %7s %5s %5s %7s %7s %6s | %6s %6s %6s' % ('phase', 'emu s', 'reads', 'seeks', 'KB', 'again', 'CPU s', 'GD s', 'GDEMU', 'CARD'))
    for r in rows:
        print('%-46s %7.2f %5d %5d %7d %7d %6.2f | %6.2f %6.2f %6.2f' % (r[0][:46], r[1], r[2], r[3], r[4] // 1024, r[5] // 1024, r[6], r[7] , r[8], r[10]))
        if per_file:
            for k, v in r[9].items(): print('      %-20s %4d reads %6d KB' % (k, v[0], v[1] * 2))
    return rows
if __name__ == '__main__': table(sys.argv[1], sys.argv[2], '-f' in sys.argv)
