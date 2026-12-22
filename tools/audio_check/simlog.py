"""Voice delays and lost sounds from the logs of sim.sh.  usage: simlog.py NAME [ac lv sa]"""
import sys, os
import numpy as np
from aclib import WORK
n = sys.argv[1]
for c in sys.argv[2:] or ("ac", "lv", "sa"):
    f = os.path.join(WORK, "sim", "%s_%s.txt" % (n, c)); ask = {}; W = []; lost = []; ref = {}
    if not os.path.exists(f): continue
    Q = open(f).read().splitlines(); good = {(l.split()[0], l.split(' vol ')[0].split()[-1]) for l in Q if l.endswith(' ok')}
    for l in Q:
        t, rest = l.split(" ", 1); t = float(t); k = rest.split(" vol ")[0]; cat, i = k.rsplit(" ", 1); st = rest.split()[-1]; key = (cat, i)
        if cat not in ("customers", "driver", "announcer"):
            if st != "ok" and ("%.3f" % t, i) not in good: ref[key, st] = ref.get((key, st), 0) + 1
            continue
        a = ask.get(key)
        if a and t - a[1] > .5: lost.append((round(a[0], 1),) + key + (round(a[1] - a[0], 2),)); a = None
        if st == "ok": W.append((t - a[0] if a else 0, cat, i, round(t, 1))); ask.pop(key, None)
        else: ask[key] = (a[0] if a else t, t)
    lost += [(round(a[0], 1),) + k + (round(a[1] - a[0], 2),) for k, a in ask.items()]; w = np.array([x[0] for x in W]) if W else np.zeros(1)
    print("%s %s: lines begun %d, delay median %.2f s, 90 %% %.2f, longest %.2f; never begun %d %s; other sounds refused %s" % (n, c, len(W), np.median(w), np.percentile(w, 90), w.max(), len(lost), [(q[1], q[2], q[3]) for q in lost][:8], ref))
