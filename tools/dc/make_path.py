"""Camera route for the DC viewer: follows traffic lanes.  output build/data/{ac,lv,sa}.cam = vec3 float32 list"""
import os, sys
import numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); sys.path.insert(0, os.path.join(R, "tools"))
import gamedata
for c, n in enumerate(("ac", "lv", "sa")):
    S = gamedata.splines(c); best = []
    for s in range(0, len(S), 5):
        k, seen, P = s, set(), []
        while 0 <= k < len(S) and k not in seen:
            seen.add(k); P.append(S[k][0]); k = min((x for x in S[k][2:4]), key=lambda x: (x in seen, x >= len(S)))
        P = np.concatenate(P); L = np.linalg.norm(np.diff(P, axis=0), axis=1)
        j = np.nonzero(L > 1500)[0]; P = P[:j[0] + 1] if len(j) else P
        if len(P) > len(best): best = P
    L = np.linalg.norm(np.diff(best, axis=0), axis=1); best = best[np.r_[True, L > 1]]
    best.astype("<f4").tofile(os.path.join(R, "build", "data", n + ".cam")); print(n, len(best), "points, %.0f units" % L.sum(), "max gap %.0f" % L.max())
