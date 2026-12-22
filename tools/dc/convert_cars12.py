"""The hidden vehicles 12 (rickshaw), 13 (pram), 14 (horse carriage) as version 2 packs + their motions.  docs/CARS12.md
usage: convert_cars12.py [OUTDIR]     default build/work_cars12/out -> v2/carNN.pak, vq/carNN.pak, ride.mot
Same converters as convert_cars.py (convert_city.py with another bank, convert_city2.py, small_vq.py); nothing in build/data is written."""
import os, struct, subprocess, sys
H = os.path.dirname(os.path.abspath(__file__)); R = os.path.dirname(os.path.dirname(H)); W = os.path.join(R, "build", "work_cars12"); BANK = {12: 84, 13: 85, 14: 86}
def call(*a):
    r = subprocess.run([sys.executable, *a], capture_output=True, text=True)
    if r.returncode: sys.exit(r.stderr[-1500:])
    return r.stdout
def one(n, out):
    d = os.path.join(W, f"{n:02}"); os.makedirs(d, exist_ok=True); src = os.path.join(d, "conv.py"); s = open(os.path.join(H, "convert_city.py"), encoding="utf8").read(); a = '"car": (40, 100.0)'; assert s.count(a) == 1
    open(src, "w", encoding="utf8").write(s.replace(a, f'"car": ({BANK[n]}, 100.0)').replace("__file__", repr(os.path.join(H, "convert_city.py"))))
    call(src, "car", "--out", d, "--jobs", "2"); call(os.path.join(H, "convert_city2.py"), "car", "--in", d, "--out", os.path.join(d, "v2"), "--jobs", "1")
    os.replace(os.path.join(d, "v2", "car.pak"), os.path.join(out, "v2", f"car{n:02}.pak"))
if __name__ == "__main__":
    out = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(W, "out")
    for q in ("v2", "vq"): os.makedirs(os.path.join(out, q), exist_ok=True)
    sys.path.insert(0, H); import small_vq; small_vq.D = out
    for n in BANK:
        one(n, out); print(small_vq.run(f"v2/car{n}.pak")); b = open(f"{out}/vq/car{n}.pak", "rb").read(); nc, co, nt, to, td, ts = struct.unpack_from("<6I", b, 16); tex = [struct.unpack_from("<4I4H", b, to + 32*i) for i in range(nt)]
        print(f"  car{n}: file {len(b)}, {nc} chunks, {nt} textures, VRAM {sum(t[1] for t in tex)}")
        for i in range(nc): o = co + 64*i; print("   ", hex(struct.unpack_from("<I", b, o + 40)[0]), "size", struct.unpack_from("<I", b, o + 36)[0])
    print(call(os.path.join(H, "convert_chars.py"), "subset", os.path.join(out, "ride.mot"), "--city", "none", "--tags", "special").strip())
