"""The 12 player cars as version 2 packs: build/data/v2/car00.pak .. car11.pak (number = original driver number, docs/MODES.md 8).
usage: convert_cars.py     (convert_city.py's converter with another bank, then convert_city2.py)"""
import os, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.dirname(os.path.dirname(H)); W = os.path.join(R, "build", "work_cars"); BANK = [80, 81, 82, 83, 44, 45, 46, 47, 40, 41, 42, 43]
def one(n):
    d = os.path.join(W, f"{n:02}"); os.makedirs(d, exist_ok=True)
    src = os.path.join(d, "conv.py"); s = open(os.path.join(H, "convert_city.py"), encoding="utf8").read(); a = '"car": (40, 100.0)'; assert s.count(a) == 1
    open(src, "w", encoding="utf8").write(s.replace(a, f'"car": ({BANK[n]}, 100.0)').replace("__file__", repr(os.path.join(H, "convert_city.py"))))
    r = subprocess.run([sys.executable, src, "car", "--out", d, "--jobs", "2"], capture_output=True, text=True)
    if r.returncode: return n, r.stderr[-600:]
    r = subprocess.run([sys.executable, os.path.join(H, "convert_city2.py"), "car", "--in", d, "--out", os.path.join(d, "v2"), "--jobs", "1"], capture_output=True, text=True)
    if r.returncode: return n, r.stderr[-600:]
    os.replace(os.path.join(d, "v2", "car.pak"), os.path.join(R, "build", "data", "v2", f"car{n:02}.pak")); return n, "ok"
if __name__ == "__main__":
    with ThreadPoolExecutor(max(1, int(os.environ.get("JOBS", 8)) // 2)) as x: res = list(x.map(one, range(12)))
    for r in res: print(*r)
    sys.exit(any(m != "ok" for _, m in res))
