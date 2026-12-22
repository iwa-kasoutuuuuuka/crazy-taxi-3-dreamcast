#!/usr/bin/env python3
"""fps.py OUT60 OUT30 ...   the same drive at other picture rates (vh ... fps=N): car, traffic and events of every game step against the first folder.
Usage in WSL, after run.sh has built ~/dc/regress/live/vh:
  for f in 60 30 20 15; do mkdir -p ~/f$f; ~/dc/regress/live/vh ~/dc/regress/data ~/f$f - start=ac fps=$f steps=5400 > ~/f$f/log.txt; done; python3 tools/regress/fps.py ~/f60 ~/f30 ~/f20 ~/f15
CUST = where the number at the customer's head should be; it follows the pictures, so only its distance is shown."""
import sys

def lines(d, f):
    with open(d + '/' + f) as h: return h.read().splitlines()

base = sys.argv[1]; S0, E0 = lines(base, 'steps.txt'), [l.split(' ', 2) for l in lines(base, 'events.txt')]
for d in sys.argv[2:]:
    S, E = lines(d, 'steps.txt'), [l.split(' ', 2) for l in lines(d, 'events.txt')]
    n = min(len(S), len(S0)); first = next((i + 1 for i in range(n) if S[i] != S0[i]), None); out = []
    for k in ('GAME', 'STAGE', 'SOUND', 'VOICE', 'HUD', 'MUSIC', 'DRIVER', 'PAUSE'):
        a, b = ([e for e in x if e[1] == k and int(e[0]) <= n - 8] for x in (E0, E))
        if [e[2:] for e in a] != [e[2:] for e in b]: out.append(f'{k} {len(a)}/{len(b)} DIFFERENT')
        elif a: out.append(f'{k} {len(a)} same, at most {max(abs(int(p[0]) - int(q[0])) for p, q in zip(a, b))} steps apart')
    c, q = ({e[0]: [float(v) for v in e[2].split()] for e in x if e[1] == 'CUST'} for x in (E0, E))
    e = sorted(((c[k][0] - q[k][0]) ** 2 + (c[k][1] - q[k][1]) ** 2) ** .5 for k in c if k in q)
    if e: out.append(f'CUST median {e[len(e) // 2]:.1f} px, 95% {e[len(e) * 95 // 100]:.1f} px')
    print(f'{d}: {n} steps, car and traffic {"the same" if first is None else f"different from step {first}"}; ' + ', '.join(out))
