#!/usr/bin/env python3
"""syms.py DIR   the static variables of the game (not of the PC machine) in DIR/vh: DIR/syms.txt, a line "address size file:name" each. Called by build.sh"""
import subprocess, sys, os, glob
W = sys.argv[1]; own = {}; host = ('zz_', 'fake')
for o in glob.glob(W + '/o/*.o'):
    n = os.path.basename(o)[:-2]
    if n.startswith(host): continue
    for l in subprocess.run(['nm', o], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 3 and p[1] in 'BDC': own[p[2]] = n
out = []; f = ''
for l in subprocess.run(['readelf', '-sW', W + '/vh'], capture_output=True, text=True).stdout.splitlines():
    p = l.split()
    if len(p) < 7 or not p[0].endswith(':'): continue
    if p[3] == 'FILE': f = p[7] if len(p) > 7 else ''; continue
    if p[3] != 'OBJECT' or len(p) < 8: continue
    size = int(p[2], 0); name = p[7]
    if not size or name.startswith(('.L', '*.L', '__', '_')) or 'ubsan' in name: continue
    if p[4] == 'LOCAL':
        m = f[:-2]
        if not os.path.exists(f'{W}/f/{f}') or m in ('host', 'soft') or os.path.exists(f'{W}/h/{f}') and not os.path.exists(f'{W}/o/{m}.o') or not os.path.exists(f'{W}/o/{m}.o'): continue
    elif name in own: m = own[name]
    else: continue
    out.append((int(p[1], 16), size, f'{m}:{name}'))
sec = {}                                                # only what can be written to
for l in subprocess.run(['readelf', '-SW', W + '/vh'], capture_output=True, text=True).stdout.splitlines():
    p = l[6:].split()
    if len(p) > 6 and p[0] in ('.data', '.bss'): sec[p[0]] = (int(p[2], 16), int(p[4], 16))
out = sorted(s for s in set(out) if any(a <= s[0] < a + n for a, n in sec.values()))
eq = {l.split()[0] for l in open(os.path.dirname(os.path.abspath(__file__)) + '/equal.txt') if l.strip() and l[0] != '#'}; have = {s.split('.')[0] for a, n, s in out}
for e in eq - have: sys.exit(f'equal.txt: no variable {e}')
with open(W + '/syms.txt', 'w') as g: g.writelines(f'{a:x} {n} {s}{" =" if s.split(".")[0] in eq else ""}\n' for a, n, s in out)
print(len(out), 'variables,', sum(s[1] for s in out), 'bytes')
