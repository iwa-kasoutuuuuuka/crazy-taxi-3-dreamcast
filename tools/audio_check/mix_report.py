"""mix_report.py NAME [NAME2 ...] [--wsl DIR]   loudness of what mix.sh rendered (docs/AUDIOCHECK.md): per group in dBFS after the K filter of ITU-R BS.1770, and against the rules of the original.
Reads OUT/NAME/<scene>.ev and the stems in the work folder of mix.sh. Needs numpy (scipy if it is there). env: OUT (build/audiocheck/mix), STEMS (folder that holds NAME/run/<scene>/stemNN.raw)"""
import sys, os, re, glob, json, collections
import numpy as np
try: from scipy.signal import lfilter
except ImportError:                                         # numpy alone: the same filter through its frequency response, padded so that nothing wraps round
    def lfilter(b, a, x, axis=0):
        n = 1 << int(np.ceil(np.log2(len(x) + 65536))); z = np.exp(-2j * np.pi * np.arange(n // 2 + 1) / n); h = np.polyval(b[::-1], z) / np.polyval(a[::-1], z)
        return np.fft.irfft(np.fft.rfft(x, n, axis=0) * h[:, None], n, axis=0)[:len(x)]
FS = 44100; ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); OUT = os.environ.get("OUT", ROOT + "/build/audiocheck/mix"); STEMS = os.environ.get("STEMS", os.path.expanduser("~/dc/mix"))
CN = ["music", "engine", "tyre/road", "gear/brake/hop", "crash", "hud", "props", "announcer", "customers", "driver", "stage", "stream 1", "stream 2", "room", "drift", "street", "horn/pass", "water/loops"]
GROUP = {"music": "music", "engine": "engine", "announcer": "announcer", "stream 1": "long/crowd", "customers": "customers", "driver": "driver", "street": "street", "horn/pass": "horn/pass", "crash": "crash", "props": "props", "hud": "hud", "drift": "drift"}
def group(c): return GROUP.get(c, "car noises" if c in ("tyre/road", "gear/brake/hop") else c)
# The volume the original gives a sound when it begins, 0..255 before the setting of the player and without the distance: [number from, to, volume, where].  128 = 6 dB of headroom, sounds without a place.
# The setting: effects 255 * 4 / 8, voices 255 * 6 / 8, music 7 / 8 (0x6BDA1).  A sound with a place may be quieter than that, never louder.
RULE = [(0x0000000, 0x000FFFF, 128, "2D 0xA0AC0"), (0x0010000, 0x0010000, 256, "0x48D76: twice the setting, 2D"), (0x0010001, 0x001FFFF, 128, "2D"), (0x0020000, 0x002FFFF, 255, "3D 0xA09EB"), (0x0030000, 0x007FFFF, 128, "2D"),
        (0x0080000, 0x00AFFFF, 255, "3D"), (0x1000000, 0x100FFFF, 128, "2D"), (0x1010000, 0x101FFFF, 128, "0x82330, 2D"), (0x1020000, 0x102FFFF, 170, "0x825E0: setting of the effects in a bank of the voices"), (0x1030000, 0x103FFFF, 223, "0x824DA: 255 or 150, * 7/8"),
        (0x1040000, 0x1FFFFFF, 318, "0x82AB3: (275 - 20 n) * 5/4, at most 255 after the setting"), (0x2000000, 0x2FFFFFF, 255, "0x827B0"), (0x3000000, 0x301FFFF, 255, "3D"), (0x3020000, 0x304FFFF, 128, "2D")]
EXACT = {"tyre/road", "gear/brake/hop", "hud", "announcer", "drift"}
def kfilter(x):
    from math import tan, pi, sqrt
    f0, G, Q = 1681.974450955533, 3.999843853973347, 0.7071752369554196; K = tan(pi * f0 / FS); Vh = 10 ** (G / 20); Vb = Vh ** 0.4996667741545416; a0 = 1 + K / Q + K * K
    x = lfilter([(Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0], [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0], x, axis=0)
    f0, Q = 38.13547087602444, 0.5003270373238773; K = tan(pi * f0 / FS); a0 = 1 + K / Q + K * K
    return lfilter([1, -2, 1], [1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0], x, axis=0)
def db(p): return 10 * np.log10(np.maximum(p, 1e-12))
def events(f):
    for l in open(f, encoding="utf8", errors="replace"):
        m = re.match(r"([\d.]+) (.+)", l)
        if m: yield float(m[1]), m[2]
def scene(name, s, gain=None):
    ev = list(events(f"{OUT}/{name}/{s}.ev")); t0 = [t for t, w in ev if w == "MARK start"]; t1 = [t for t, w in ev if w == "MARK end"]
    if not t0 or not t1: return None
    a, b = int(t0[0] * FS), int(t1[0] * FS); H = FS // 10; n = (b - a) // H; P = collections.OrderedDict(); X = {}
    for f in sorted(glob.glob(f"{STEMS}/{name}/run/{s}/stem*.raw")):
        k = int(re.search(r"stem(\d+)", f)[1]); d = np.fromfile(f, "<i2", (b - a) * 2, offset=a * 4).reshape(-1, 2) / 32768.0
        if not d.any(): continue
        if len(d) < b - a: d = np.vstack([d, np.zeros((b - a - len(d), 2))])
        X[group(CN[k])] = X.get(group(CN[k]), 0) + d
    for g, d in X.items(): P[g] = (kfilter(d)[:n * H] ** 2).reshape(n, H, 2).mean(1).sum(1)      # 100 ms blocks, both ears added
    return P, X, ev, t0[0], t1[0]
def loud(p):
    """loudness while sounding: blocks of 400 ms, gate 10 dB below the mean of all blocks louder than -70; and the loudest 3 s"""
    if len(p) < 30: return -99, -99, 0
    m = np.convolve(p, np.ones(4) / 4, "valid"); q = m[m > 10 ** -6.9]
    if not len(q): return -99, -99, 0
    q2 = q[q > q.mean() / 10]; s = np.convolve(p, np.ones(30) / 30, "valid"); return float(db(q2.mean()) - .691), float(db(s.max()) - .691), float((p > 10 ** -6.9).mean() * len(p) / 10)
def levels(names):
    """every begin of a sound against RULE"""
    seen = {}
    for name in names:
        for f in glob.glob(f"{OUT}/{name}/*.ev"):
            for t, w in events(f):
                m = re.match(r"(\S+) ([0-9a-f]{7}) vol (\d+) pan (\d+) rate (\d+) ok", w)
                if m and m[1] != "engine": seen.setdefault((int(m[2], 16), m[1]), []).append(int(m[3]))
                m = re.match(r"up (\S+) ([0-9a-f]{7}) chip (\d+) begin (\d+)", w)      # louder later than at its begin (only the drift loop is given twice the setting): chip volumes
                if m and m[1] == "drift": seen[int(m[2], 16), m[1]] = [round(int(m[3]) * 128 / max(int(m[4]), 1))]
    bad = []
    for (i, c), v in sorted(seen.items()):
        r = next((x for x in RULE if x[0] <= i <= x[1]), None); hi = max(v)
        if not r: bad.append((i, c, min(v), hi, "no rule")); continue
        d = 20 * np.log10(max(hi, 1) / r[2])
        if d > .5 or (c in EXACT and abs(20 * np.log10(max(min(v), 1) / r[2])) > .5): bad.append((i, c, min(v), hi, "%+.1f dB, rule %d: %s" % (d, r[2], r[3])))
    print(f"levels {names[0]}: {len(seen)} different sounds, {sum(map(len, seen.values()))} begins, not by the rule: {len(bad)}")
    for i, c, a, b, w in bad: print("   %07x %-14s vol %d..%d  %s" % (i, c, a, b, w))
def troubles(name, s, ev, a, b):
    ev = [(t, w) for t, w in ev if a <= t <= b]; ok = [w for t, w in ev if w.endswith(" ok")]; ref = collections.Counter(w.split(" vol")[0] for t, w in ev if w.endswith("REFUSED")); cut = [w for t, w in ev if " cut " in w]
    want = {}; late = []; gone = []
    for t, w in ev:
        if w.startswith("WANT "): want[w[5:]] = t
        m = re.match(r"\S+ ([0-9a-f]{7}) vol .* ok", w)
        if m and m[1] in want: late.append((round(t - want.pop(m[1]), 2), m[1]))
    gone = [k for k, t in want.items() if t < b - 3]; late.sort(reverse=True)
    print(f"   begins {len(ok)}, refused {dict(ref.most_common(4))}, cut off {len(cut)} {collections.Counter(w.split()[1] + ' ' + w.split()[2] for w in cut).most_common(4)}, latest line {late[:2]}, asked but never heard {gone[:5]}")
def bands(X, H=4410):
    """share of 100 ms parts in which a group is louder than the sum of all others in at least one of 18 bands: below 0.1 it can hardly be heard while it sounds"""
    F = np.fft.rfftfreq(H, 1 / FS); e = np.geomspace(100, 11000, 19); idx = [np.where((F >= e[i]) & (F < e[i + 1]))[0] for i in range(18)]; w = np.hanning(H)[None, :]; E = {}
    for g, d in X.items():
        m = len(d) // H; S = np.abs(np.fft.rfft(d.sum(1)[:m * H].reshape(m, H) * w, axis=1)) ** 2; E[g] = np.stack([S[:, i].sum(1) for i in idx], 1)
    T = sum(E.values()); r = {}
    for g, v in E.items(): on = v.sum(1) > 1e-4; r[g] = float((v[on] > .2 * (T[on] - v[on])).any(1).mean()) if on.any() else 0      # -7 dB in the band
    return r
if __name__ == "__main__":
    A = sys.argv[1:]; tot = {}; J = {}
    for name in A:
        J[name] = {}
        for f in sorted(glob.glob(f"{OUT}/{name}/*.ev")):
            s = os.path.basename(f)[:-3]; r = scene(name, s)
            if not r: print(f"{name}/{s}: no marks"); continue
            P, X, ev, a, b = r; M = sum(X.values()); pk = np.abs(M).max(); full = loud(sum(P.values())); B = bands(X)
            print(f"{name}/{s}: {b - a:.0f} s, all {full[0]:.1f} LUFS, peak {20 * np.log10(pk):+.1f} dBFS, clipped {int((np.abs(M) > 1).sum())}"); troubles(name, s, ev, a, b); J[name][s] = {"all": full}
            for g, p in P.items():
                l = loud(p); J[name][s][g] = l + (B[g],); tot.setdefault(name, {}).setdefault(g, []).append(p)
                print("   %-15s %6.1f LUFS  loudest 3 s %6.1f  sounding %5.1f s  heard %3.0f %%" % (g, *l, 100 * B[g]))
    print("\nall scenes together, LUFS while sounding"); G = sorted({g for v in tot.values() for g in v})
    for g in G: print("   %-15s" % g, *["%7.1f" % loud(np.concatenate(tot[n][g]))[0] if g in tot[n] else "      -" for n in A])
    [levels([n]) for n in A]; json.dump(J, open(f"{OUT}/report.json", "w"))
