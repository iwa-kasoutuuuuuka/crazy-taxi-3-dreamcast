"""Second pass over the output of convert_audio.py (docs/AUDIOCHECK.md): the harshest sounds and driver lines at double rate, x03010000.str at 44.1 kHz,
and drive.snd without the sounds the port never asks for.   usage: convert_audio_fix.py [OUTDIR]     default build/work_audio2/out; build/data/audio is only read
Before it: convert_audio.py all, then tools/audio_check/check_conv.py voice (build/work_audio2/conv_voice.json says which lines are harsh).  After it: copy OUTDIR/* to build/data/audio."""
import os, sys, json, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import convert_audio as A
R = A.ROOT; D = R + "/build/data/audio/"; OUT = (sys.argv[1] if len(sys.argv) > 1 else R + "/build/work_audio2/out") + "/"; LIM = 18.0      # dB, lines below it are made again
UNUSED = {*range(0x20011, 0x2001e), 0x70003, 0x70004, 0x90004, 0xa001d, *range(0xa0020, 0xa0028)}
def entries(p):
    b = open(p, "rb").read(); n, do = struct.unpack_from("<2I", b, 4); E = {}
    for i in range(n): e = b[32 + 32 * i:64 + 32 * i]; k, o, z = struct.unpack_from("<3I", e); E[k] = (e, b[do + o:do + o + z])
    return b[:32], E
def write(p, h, E):
    T = b""; B = bytearray(); mx = 0
    for k in sorted(E): e, d = E[k]; T += struct.pack("<3I", k, len(B), len(d)) + e[12:]; B += d + bytes(-len(d) % 32); mx = max(mx, len(d))
    open(p, "wb").write(h[:4] + struct.pack("<4I", len(E), 32 + len(T), len(B), mx) + h[20:32] + T + B); print(p, len(E), "sounds", os.path.getsize(p), "bytes")
def bank(f, jobs, drop, hi):
    h, E = entries(D + f); E = {k: v for k, v in E.items() if k not in drop}
    for k in hi:
        j = jobs[k]; r = E[k][0]; m = int(round(len(j[1]) * min(2 * j[2], 44100) / j[2]))
        if m > 65000: print(hex(k), "too long"); continue
        s = m / len(j[1]); y = A.resample(j[1], 0, 1 / s, m); ls = -1 if j[3] < 0 else round(j[3] * s); b, q = A.fx((j[0], y, j[2] * s, ls, 0 if ls < 0 else round(j[4] * s), j[5], j[6]))
        E[k] = (struct.pack("<6I", k, 0, len(b), q["n"], max(q["ls"], 0), round(q["rate"])) + r[24:], b)
    write(OUT + f, h, E)
def double(job, e, cap=32768):
    """(entry, data) at twice the source rate, or None if it does not fit a voice slot"""
    k, x, rate, ls, ll, vol, ex = job; r2 = min(2 * rate, 44100); m = int(round(len(x) * r2 / rate))
    if m > 65000 or m // 2 > cap or ls >= 0: return None
    b, q = A.fx((k, A.resample(x, 0, len(x) / m, m), r2, -1, 0, vol, ex)); return struct.pack("<6I", k, 0, len(b), q["n"], 0, round(q["rate"])) + e[24:], b
if __name__ == "__main__":
    A.lib(); os.makedirs(OUT, exist_ok=True); bad = {}
    for r in json.load(open(R + "/build/work_audio2/conv_voice.json")):
        if r["snr"] < LIM: bad.setdefault(r["file"], []).append(int(r["id"], 16))
    for a, n in A.CHARS.items():
        f = "drv_%s.vox" % n
        if f not in bad: continue
        h, E = entries(D + f); J = {j[0]: j for j in A.bank_jobs("taxi2%s.bin" % a, 2)[0]}
        for k in sorted(bad[f]): E[k] = double(J[k], E[k][0]) or E[k]
        write(OUT + f, h, E)
    J = {j[0]: j for j in A.bank_jobs("taxi0.bin", 0)[0]}
    bank("drive.snd", J, UNUSED, [0x50000, 0x50001, 0xa0013, 0x90001]); bank("hud.snd", J, (), [0x30012, 0x30013, 0x3000a, 0x40009, 0x4000a, 0x40008])
    for x in A.split_long(A.bank_jobs("taxi4.bin", 3)[0], 3)[1]:
        if x[0] == "x03010000.str": A.stream(OUT + x[0], x[1], x[2], x[3], 44100, x[4]); print(x[0])
