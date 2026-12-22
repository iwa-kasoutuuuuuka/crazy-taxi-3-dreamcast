"""Table per scene from sh4sim's frames.csv.  summary.py DIR prefix scene...   (columns: docs/HWMODEL.md)"""
import csv, sys, os
D, P, S = sys.argv[1], sys.argv[2], sys.argv[3:]; LIM = 33.33 if "30" in P else 16.67
def q(v, p): v = sorted(v); return v[min(len(v) - 1, int(p * len(v)))] if v else float("nan")
print("scene  frames | CPU ms p50 p95 p99 max >limit | draw p50 max  step p50 max | ifetch data | GPU mid p50 p95 max [low..high at max] >limit | TA KB max param KB max  spare bins KB max | TR layers max")
for s in S:
    f = os.path.join(D, f"{P}_{s}.frames.csv")
    if not os.path.exists(f): print(s, "missing"); continue
    r = [x for x in csv.DictReader(open(f)) if x["ez"] and int(x["ta"]) > 20000][60:]
    if not r: print(s, "empty"); continue
    c = [float(x["cpu"]) for x in r]; d = [float(x["draw"]) for x in r]; st = [float(x["step"]) for x in r]; g = [x for x in r if x["gmid"]]; m = [float(x["gmid"]) for x in g]
    w = max(g, key=lambda x: float(x["gmid"])) if g else None; wc = max(r, key=lambda x: float(x["cpu"]))
    line = (f"{s:4} {len(r):5} | {q(c,.5):5.1f} {q(c,.95):5.1f} {q(c,.99):5.1f} {max(c):5.1f} {100*sum(x>LIM for x in c)/len(c):4.0f}% | {q(d,.5):5.1f} {max(d):5.1f}  {q(st,.5):4.1f} {max(st):4.1f} | "
            f"{q([float(x['st_i']) for x in r],.5):4.2f} {q([float(x['st_d'])+float(x['st_dw']) for x in r],.5):4.2f} | ")
    if g: line += (f"{q(m,.5):5.1f} {q(m,.95):5.1f} {max(m):5.1f} [{float(w['glow']):4.1f}..{float(w['ghigh']):4.1f}] {100*sum(x>LIM for x in m)/len(m):3.0f}% | {max(int(x['ta']) for x in r)//1024} "
                   f"{max(int(x['param']) for x in g)//1024} {max(int(x['opb_extra']) for x in g)//1024} | {max(int(x['max_tr']) for x in g)}  gpu frame {w['frame']}")
    print(line, " worst cpu frame", wc["frame"])
