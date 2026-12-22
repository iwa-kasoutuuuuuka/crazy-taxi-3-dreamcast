"""run.sh の結果をまとめる。usage: report.py RUN [CITY ...] [-m 行数]     RUN = build/work_look/run/RUN"""
import glob, os, sys, csv
import numpy as np
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from orig import OM
ACC = np.dtype([(k, "<i4") for k in "pix miss far extra col views worst wview".split()] + [("d", "<f4", 3), ("b", "<f4", 3), ("o2", "<f4", 3)])
COLS = "n kind x y z fx fy fz far miss extra col diff bp bo adiff ta drop left obj mesh wpix".split()
def load(run, c):
    d = f"{ROOT}/build/work_look/run/{run}"; R = np.array([[float(v) for v in r] for f in glob.glob(f"{d}/{c}_?.csv") for r in csv.reader(open(f))]); R = R[R[:, 0].argsort()]; A = None
    for f in sorted(glob.glob(f"{d}/{c}_?.acc")):
        a = np.fromfile(f, ACC)
        if A is None: A = a
        else:
            k = a["worst"] > A["worst"]
            for q in ACC.names[:6] + ("d", "b", "o2"): A[q] += a[q]
            A["worst"][k], A["wview"][k] = a["worst"][k], a["wview"][k]
    b = open(f"{ROOT}/build/work_look/scene/{c}.org", "rb").read(32 + len(A) * OM.itemsize); return {k: R[:, i] for i, k in enumerate(COLS)}, A, np.frombuffer(b, OM, len(A), 32)
if __name__ == "__main__":
    A = sys.argv[1:]; n = int(A.pop(A.index("-m") + 1)) if "-m" in A else 0; A = [a for a in A if a != "-m"]
    for c in A[1:] or ["ac", "lv", "sa", "x1f", "x1i", "x1j", "x1l", "x2b", "x2d", "x2e", "x2g", "x2h", "x2i", "x2j"]:
        R, a, m = load(A[0], c); pc = lambda k: f"{k} {R[k].mean()/3072:.2f}% (>1%: {(R[k] > 3072).mean()*100:.0f}% of views)"
        print(f"{c}: views {len(R['n'])}", pc("far"), pc("miss"), pc("extra"), pc("col"), f"diff {R['diff'].mean()/100:.1f}  mean port {R['bp'].mean():.0f} orig {R['bo'].mean():.0f} absdiff {R['adiff'].mean():.0f}  TA max {R['ta'].max():.0f} dropped views {(R['drop'] > 0).sum()} chunks left {(R['left'] > 0).sum()}")
        for k in ("miss", "extra", "col") if n else ():
            i = np.argsort(-a[k])[:n]; print("  ", k); [print(f"     obj {m['obj'][j]:#x} mesh {m['mesh'][j]} {k} {a[k][j]} of {a['pix'][j]} views {a['views'][j]} worst {a['wview'][j]} tex {m['tex'][j]},{m['tex1'][j]} op {m['opc'][j]:x}/{m['opa'][j]:x},{m['op1c'][j]:x} fl {m['flags'][j]:#x} port {m['port'][j]} ref {m['ref'][j]} zb {m['zb'][j]} bl {m['src'][j]}/{m['dst'][j]} d {np.round(a['d'][j]/max(1,a['pix'][j])).astype(int)}") for j in i if a[k][j]]
