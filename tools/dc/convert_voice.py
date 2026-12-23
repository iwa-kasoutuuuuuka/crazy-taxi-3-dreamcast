"""通常モードの声だけの束 (build/data/pass)。番号は src/reference/passenger_vtab.h の表と、案内の声 0x1010064-67 (0x55xxx, docs/GAME.md) から。
usage: convert_voice.py [--rate 11025] [--out DIR]
  そのまま: speech.vox から使う声を抜き出して pass.vox にする(音は変わらない)。運転手は build/data/audio/drv_*.vox を使う
  --rate N : N Hz に落として作り直し、pass.vox と drv_*.vox を DIR に書く(GD-ROMの低密度域に収める時)"""
import argparse, os, re, struct, sys
from multiprocessing import Pool
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import convert_audio as A
R = A.ROOT; T = open(os.path.join(R, "src", "reference", "passenger_vtab.h"), encoding="utf-8").read()
USED = {int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{7}\b", T)} | set(range(0x1010064, 0x1010068)) | set(range(0x1030046, 0x1030051)) | (set(range(0x103007D, 0x1030089)) - {0x1030082, 0x1030083, 0x1030086}) | {0x1020001, 0x1020003, *range(0x1020005, 0x102000F)}      # last: pedestrians jumping aside (peds_ref.c); people on the double-decker (viewer.c); cars going by and horns (traffic_ref.c)
def subset(src, dst):
    b = open(src, "rb").read(); mg, n, do = struct.unpack_from("<3I", b); E = [b[32 + 32 * i:64 + 32 * i] for i in range(n)]; E = [e for e in E if struct.unpack_from("<I", e)[0] in USED]; T = b""; D = bytearray(); mx = 0
    for e in E: k, o, z = struct.unpack_from("<3I", e); T += struct.pack("<2I", k, len(D)) + e[8:]; D += b[do + o:do + o + z] + bytes(-z % 32); mx = max(mx, z)
    open(dst, "wb").write(struct.pack("<5I", mg, len(E), 32 + len(T), len(D), mx) + b[20:32] + T + D); return len(E), 32 + len(T), 32 + len(T) + len(D)
def slow(j, rate):
    k, x, r, ls, ll, vol, ex = j
    if r > rate * 1.05: m = int(len(x) * rate / r); x = A.resample(x, 0, len(x) / m, m); r = r * m / len(j[1])
    return (k, x, r, -1, 0, vol, ex)
if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("--rate", type=int, default=0); ap.add_argument("--out", default=os.path.join(R, "build", "data", "pass")); a = ap.parse_args(); os.makedirs(a.out, exist_ok=True)
    if not a.rate: print("pass.vox: %d lines, table %d, %d bytes" % subset(os.path.join(R, "build", "data", "audio", "speech.vox"), os.path.join(a.out, "pass.vox"))); raise SystemExit
    A.lib(); tot = 0
    with Pool(8) as pool:
        for name, fn, bank in [("pass", "taxi1.bin", 1)] + [("drv_" + v, "taxi2%s.bin" % k, 2) for k, v in A.CHARS.items()]:
            J, _ = A.bank_jobs(fn, bank); J = [slow(j, a.rate) for j in J if j[0] in USED]; n = A.write_bank(os.path.join(a.out, name + ".vox"), b"CTSV", pool.map(A.fx, J, 16)); tot += n; print(name, len(J), "lines", n, "bytes", flush=True)
    print("total", tot)
