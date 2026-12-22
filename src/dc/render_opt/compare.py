"""PSNR of the two drawings recorded by host_test.sh, through tools/dc/ta_render.py.  -> build/work_render/cmp_{city}.png (worst views), table on stdout"""
import os, sys, shutil, numpy as np
from PIL import Image
R = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", "..")); W = os.path.join(R, "build", "work_render"); sys.path.insert(0, os.path.join(R, "tools", "dc")); args = sys.argv[1:]; sys.argv = sys.argv[:1]
import ta_render as T
n = ["%s_%05d" % (c, 2 * i + 2) for c in ("ac", "lv", "sa") for i in range(24)]
if "--cached" not in args:
    for v in ("old", "new"):
        r = os.path.join(W, "r_" + v); os.makedirs(r + "/build", exist_ok=True); os.makedirs(r + "/analysis/preview", exist_ok=True)
        if os.path.isdir(r + "/build/host"): shutil.rmtree(r + "/build/host")
        shutil.copytree(os.path.join(W, "host_" + v), r + "/build/host"); T.R = r; T.main(n); shutil.rmtree(r + "/build/host")
im = lambda v, x: np.asarray(Image.open(os.path.join(W, "r_" + v, "analysis", "preview", f"ta_{x}_keep.png")).convert("RGB")).astype(float)
for c in ("ac", "lv", "sa"):
    q = []
    for x in [x for x in n if x[:2] == c]:
        a, b = im("old", x), im("new", x); e = (a - b) ** 2; q.append((99.0 if e.max() == 0 else 10 * np.log10(65025 / e.mean()), (np.sqrt(e).max(2) > 16).mean() * 100, x))
    q.sort(); print("RESULT", c, "PSNR min %.1f median %.1f dB; identical %d of 24; pixels off by >16: max %.3f%%" % (q[0][0], np.median([t[0] for t in q]), sum(t[0] == 99 for t in q), max(t[1] for t in q)), "worst", [(t[2], round(t[0], 1), round(t[1], 3)) for t in q[:4]])
    rows = [np.concatenate([im("old", t[2]), im("new", t[2]), np.clip(np.abs(im("old", t[2]) - im("new", t[2])) * 4, 0, 255)], 1) for t in q[:3]]; Image.fromarray(np.concatenate(rows).astype(np.uint8)).resize((1440, 1080), Image.LANCZOS).save(os.path.join(W, f"cmp_{c}.png"))
