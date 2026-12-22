"""cuts.py SERIAL.txt ...   how long the scene cuts of a replay take (@C lines of trace.c, first pass through the replay) and what runs between them"""
import sys, re
for fn in sys.argv[1:]:
    t = open(fn, encoding='latin1').read().replace('\r', ''); k = t.find('REPLAY again'); t = t[:k] if k > 0 else t
    c = [int(b) / 1e6 for a, b in re.findall(r'^@C (\d+) (\d+)$', t, re.M)]
    car = re.search(r'^@S (\d+) car\n[\s\S]*?^@S (\d+) play', t, re.M); fps = [float(x) for x in re.findall(r'CT3DC: \w\w +([\d.]+)fps', t)]; h = re.findall(r'held (\d+)', t)
    print('%-8s loading %5.1f s; first cut %.2f s; %2d cuts: sum %5.1f mean %.2f max %.2f, over 0.3 s: %d; mean fps %.1f, music breaks %s' % (fn.split('/')[-1][:-4], (int(car[2]) - int(car[1])) / 1e6 if car else 0, c[0], len(c) - 1, sum(c[1:]), sum(c[1:]) / max(1, len(c) - 1), max(c[1:] or [0]), sum(x > .3 for x in c[1:]), sum(fps) / max(1, len(fps)), h[-1] if h else '?'))
    print('        ', ' '.join('%.2f' % x for x in c))
