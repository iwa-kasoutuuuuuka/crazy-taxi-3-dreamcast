"""Compares every converted sound with the original.  usage: check_conv.py [music|bank|voice|engine|pass|all]  -> build/work_audio2/conv_*.json"""
import sys, os, json, glob, struct, re
from multiprocessing import Pool
from aclib import *
def power(x, r, N=1024):
    """mean power spectrum; bands of a third of an octave"""
    if len(x) < N: x = np.concatenate([x, np.zeros(N - len(x))])
    w = np.hanning(N); k = len(x) // N * 2 - 1; idx = np.linspace(0, len(x) - N, max(1, min(k, 1500))).astype(int); S = np.zeros(N // 2 + 1)
    for a in range(0, len(idx), 256): S += (np.abs(np.fft.rfft(np.stack([x[i:i + N] for i in idx[a:a + 256]]) * w, axis=1)) ** 2).sum(0)
    f = np.arange(N // 2 + 1) * r / N; return np.array([S[(f >= c / 1.122) & (f < c * 1.122)].sum() for c in 100 * 2 ** (np.arange(0, 24) / 3)]) / len(idx)
def nmr(f, e, r, N=1024):
    """rough noise-to-mask ratio in dB: noise of the conversion against what the sound itself hides (thirds of an octave, 23 ms parts, 14 dB below the band, falling 24 dB down / 10 dB up per octave). Mean over the audible parts, worst 5 %"""
    if len(f) < N: f = np.pad(f, (0, N - len(f))); e = np.pad(e, (0, N - len(e)))
    idx = np.unique(np.linspace(0, len(f) - N, max(1, min(len(f) // N * 2 - 1, 800))).astype(int)); w = np.hanning(N); q = np.arange(N // 2 + 1) * r / N; c = 100 * 2 ** (np.arange(24) / 3); c = c[c * 1.12 < r / 2]
    M = np.stack([(q >= a / 1.122) & (q < a * 1.122) for a in c]).astype(float); g = np.arange(len(c)); D = (g[:, None] - g[None]) / 3.; S = 10 ** (-np.where(D > 0, 10 * D, -24 * D) / 10)
    quiet = N * N * .375 / 4 * 2 * (32768 * 10 ** (-80 / 20)) ** 2
    A = np.abs(np.fft.rfft(np.stack([f[i:i + N] for i in idx]) * w)) ** 2 @ M.T; B = np.abs(np.fft.rfft(np.stack([e[i:i + N] for i in idx]) * w)) ** 2 @ M.T; k = A.sum(1) > A.sum(1).max() * 1e-4
    z = 10 * np.log10((B[k] + 1e-9) / (A[k] @ S.T * 10 ** -1.4 + quiet)).max(1); return round(float(z.mean()), 1), round(float(np.percentile(z, 95)), 1)
def shift(ref, y, M=400):
    """delay of y against ref in samples, and the correlation there"""
    n = 1 << int(np.ceil(np.log2(len(y) + 2 * M))); c = np.fft.irfft(np.fft.rfft(y, n) * np.conj(np.fft.rfft(ref, n)), n); c = np.concatenate([c[-M:], c[:M + 1]]); i = int(np.argmax(c)); fr = 0.
    if 0 < i < 2 * M: a, b, d = c[i - 1], c[i], c[i + 1]; fr = float((a - d) / (2 * (a - 2 * b + d))) if a - 2 * b + d else 0.
    return i - M + fr, float(c[i] / (np.linalg.norm(ref) * np.linalg.norm(y) + 1e-9))
def compare(x, r0, loop, y, r1, ls, whole=False):
    """x original, y decoded. The converted loop start corresponds to the loop start of the original"""
    n = len(y); step = (loop[1] - loop[0]) / (n - ls) if loop else len(x) / n if whole and r1 < .99 * r0 else r0 / r1; p0 = loop[0] - ls * step if loop else 0.
    if loop: ref = np.zeros(n, np.float32); a = max(0, int(np.ceil(-p0 / step))); ref[a:] = resample(x, p0 + a * step, step, n - a, *loop)
    else: ref = resample(x, 0, step, n); a = 0
    if loop and loop[0] == 0 and a: ref[:a] = y[:a]      # preroll of a loop from 0: not in the original
    f = ref.astype(np.float64); g = y.astype(np.float64); e = f - g; s2 = float(f @ f); r = {}
    r["snr"] = round(float(10 * np.log10(max(s2, 1) / max(float(e @ e), 1e-3))), 1); r["delay"], r["corr"] = [round(v, 3) for v in shift(f, g)]
    k = max(2000, n // 8); r["drift"] = round(shift(f[-k:], g[-k:])[0] - shift(f[:k], g[:k])[0], 2) if n > 8000 else 0.
    r["rms"] = round(float(np.sqrt(s2 / n)), 1); r["level"] = round(float(10 * np.log10(max(float(g @ g), 1) / max(s2, 1))), 2); r["dc"] = round(float(g.mean() - f.mean()), 1); r["peak"] = int(np.abs(ref).max()); r["err"] = round(float(np.sqrt((e @ e) / n)), 1)
    r["clip"] = int((np.abs(y.astype(int)) >= 32767).sum()); r["srcclip"] = int((np.abs(x.astype(int)) >= 32767).sum())
    A, B, E = power(f, r1), power(g, r1), power(e, r1); ok = (A > A.max() * 1e-5) & (100 * 2 ** (np.arange(24) / 3) * 1.12 < r1 / 2); d = 10 * np.log10((B + 1e-9) / (A + 1e-9)); z = np.where(ok, np.abs(d), 0); w = int(np.argmax(z)); r["band"] = [int(100 * 2 ** (w / 3)), round(float(d[w]), 1)]
    r["bands"] = [round(float(v), 1) if q else None for v, q in zip(d, ok)]; r["nsr"] = [round(float(v), 1) if q else None for v, q in zip(10 * np.log10((E + 1e-9) / (A + 1e-9)), ok)]
    if r1 < r0 * .99: X = np.abs(np.fft.rfft(x.astype(float))) ** 2; r["lost"] = round(10 * np.log10(X[int(len(X) * r1 / r0):].sum() / X.sum() + 1e-12), 1)
    r["nmr"] = nmr(f[:4000000], e[:4000000], r1)
    # segmental SNR: worst 50 ms parts that are within 30 dB of the loudest
    q = int(r1 * .05); m = n // q
    if m > 1: S = (f[:m * q].reshape(m, q) ** 2).sum(1); D = (e[:m * q].reshape(m, q) ** 2).sum(1); k = S > S.max() * 1e-3; sg = 10 * np.log10(S[k] / (D[k] + 1e-3)); r["seg10"] = round(float(np.percentile(sg, 10)), 1); r["segmin"] = round(float(sg.min()), 1); r["segat"] = round(float(np.flatnonzero(k)[np.argmin(sg)] * .05), 2)
    # end: what is missing, and the step to silence when the sound stops
    r["dur"] = [round(len(x) / r0, 4), round(n / r1, 4)]
    if not loop: r["endstep"] = [int(x[-1]), int(y[-1])]
    return r
def seams(b, n, ls, x, loop):
    """8 rounds: change of the sound from round to round, step at the seam against ordinary steps and against the original's own step"""
    a, st = aica(b, ls); R = []
    for _ in range(8): st0 = st; y, st = aica(b, n - ls, ls, st); R.append(y)
    d = np.abs(np.diff(R[0].astype(int))); return dict(round_diff=int(max(np.abs(q.astype(int) - R[0]).max() for q in R[1:])), seam=int(abs(int(R[1][0]) - int(R[0][-1]))), seam_src=int(abs(int(x[loop[0]]) - int(x[loop[1] - 1]))), p99=float(np.percentile(d, 99)), latched=int(np.abs(aica(b, n - ls, ls, aica(b, ls)[1])[0].astype(int) - R[-1]).max()))
def one(a):
    name, k, s, c = a; loop = s["loop"]; y, _ = aica(c["b"], c["n"]); r = dict(file=name, id="%07x" % k, rate=[s["rate"], c["rate"]], n=[len(s["x"]), c["n"]], cb=[s["vol"], c["cb"]], vol=c["vol"])
    r.update(compare(s["x"], s["rate"], loop, y, c["rate"], c["ls"], True))
    if loop: r.update(seams(c["b"], c["n"], c["ls"], s["x"], loop)); r["period"] = [round((loop[1] - loop[0]) / s["rate"], 5), round((c["n"] - c["ls"]) / c["rate"], 5)]
    if (s["loop"] is None) != (c["ls"] < 0): r["bad"] = "loop flag"
    if s["voices"] != c["voices"] or s["vol"] != c["cb"]: r["bad"] = "voices/volume"
    if len(c["b"]) * 2 < c["n"]: r["bad"] = "short data"
    return r
def stream(a):
    fn, X, r0, loop, vol = a; D, h = strm(os.path.join(OUT, fn)); n = h["frames"] * 4096; Y = [aica(b, n)[0] for b in D]; ls = h["loop"] * 4096 if h["loop"] != 0xFFFFFFFF else -1; R = []
    for c, y in enumerate(Y):
        r = dict(file=fn, id="ch%d" % c, rate=[r0, h["rate"]], n=[len(X[c]), n], head=h, vol=h["vol"], cb=[vol, 0]); x = X[c]; m = n
        if not loop: m = min(n, int(np.ceil(len(x) * h["rate"] / r0))); r["pad"] = n - m; r["padpeak"] = int(np.abs(y[m + 64:].astype(int)).max()) if n > m + 64 else 0
        r.update(compare(x, r0, loop, y[:m], h["rate"], ls))
        if loop: r.update(seams(D[c], n, ls, x, loop)); r["period"] = [round((loop[1] - loop[0]) / r0, 5), round((n - ls) / h["rate"], 5)]
        # error next to the borders of the 4096-sample frames against the error elsewhere
        if len(Y) == 2 and len(x) > 9000:
            o = resample(X[1 - c], loop[0] - ls * (loop[1] - loop[0]) / (n - ls) if loop else 0, (loop[1] - loop[0]) / (n - ls) if loop else r0 / h["rate"], m, *(loop or (-1, -1))).astype(float); g = y[:m].astype(float); r["other"] = round(float(g @ o / (np.linalg.norm(g) * np.linalg.norm(o) + 1e-9)), 3)
        k = m // 4096; ref = resample(x, loop[0] - ls * (loop[1] - loop[0]) / (n - ls) if loop else 0, (loop[1] - loop[0]) / (n - ls) if loop else r0 / h["rate"], k * 4096, *(loop or (-1, -1))); e = (ref - y[:k * 4096]).reshape(k, 4096)[1:]; b = np.concatenate([e[:, :8], e[:, -8:]], 1)
        r["border"] = round(float(np.sqrt((b ** 2).mean() / (e ** 2).mean())), 2); d = np.abs(np.diff(y.astype(int))); r["borderstep"] = [int(d[4095::4096].max()) if k > 1 else 0, int(d.max())]; R.append(r)
    return R
def engine_src(p):
    d = open(p, "rb").read()[0x80:]; u = lambda o: struct.unpack_from("<I", d, o)[0]
    # wave table: the one whose first wave starts right behind it
    for t in range(4, 0x3000, 4):
        n = u(t) + 1
        if 1 <= n <= 64 and u(t + 4) == t + 4 + 20 * n: break
    R = {}
    for i in range(n):
        off, _, ns, fmt, rate, nb = struct.unpack_from("<IIIHHI", d, t + 4 + 20 * i)
        if fmt == 4: x = np.frombuffer(d[off:off + ns * 2], "<i2")
        else: x = np.empty(nb // 36 * 64, np.int16); a = np.frombuffer(d[off:off + nb], np.uint8); L.ac_ima(P(a), nb // 36, P(x)); x = x[:ns]
        R[i] = dict(x=x, rate=rate, loop=(0, len(x)) if fmt == 4 else None, vol=0, voices=16)
    return R
def main(what):
    res = {}; os.makedirs(WORK, exist_ok=True)
    with Pool(4) as p:
        def save(k, R): json.dump(R, open(os.path.join(WORK, os.environ.get("CT3_CONV","conv") + "_%s.json" % k), "w"), indent=0); print(k, len(R), "sounds, SNR median %.1f min %.1f" % (np.median([r["snr"] for r in R]), min(r["snr"] for r in R)), "bad", [r["id"] for r in R if r.get("bad")], flush=True)
        if what in ("bank", "all"):
            T, chk = tmbr(SE + "/taxi0.bin"); X, chk3 = tmbr(SE + "/taxi4.bin"); print("taxi0", chk, "taxi4", chk3); J = []; seen = set()
            for f in ("drive", "menu", "crazyx", "hud"):
                B, h = bank(OUT + "/%s.snd" % f); print(f, h, len(B)); S = {k | 3 << 24: v for k, v in X.items()} if f == "crazyx" else T; J += [(f + ".snd", k, S[k], c) for k, c in B.items()]; seen |= set(B)
            print("not converted:", ["%07x" % k for k in list(T) + [k | 3 << 24 for k in X] if k not in seen]); save("bank", p.map(one, J, 4))
            S = []
            for fn in sorted(glob.glob(OUT + "/x03*.str")): k = int(os.path.basename(fn)[1:9], 16) & 0xFFFFFF; ch = [X[k]] + ([X[k + 0x10000]] if k >> 16 in (2, 4) else []); S.append((os.path.basename(fn), [c["x"] for c in ch], ch[0]["rate"], ch[0]["loop"], ch[0]["vol"]))
            save("strse", sum(p.map(stream, S, 1), []))
        if what in ("engine", "all"):
            J = []
            for fn in sorted(glob.glob(OUT + "/eng_*.snd")): B, h = bank(fn); S = engine_src(SE + "/" + os.path.basename(fn)[4:-4] + ".bin"); assert set(S) == set(B), fn; J += [(os.path.basename(fn), k, S[k], c) for k, c in B.items()]
            save("engine", p.map(one, J, 2))
        if what in ("voice", "all"):
            R = []; T, chk = tmbr(SE + "/taxi1.bin"); B, h = bank(OUT + "/speech.vox"); print("speech", chk, h); T = {k | 1 << 24: v for k, v in T.items()}; LG = [k for k in T if k not in B]; R += p.map(one, [("speech.vox", k, T[k], c) for k, c in B.items()], 16)
            S = [("x%08x.str" % k, [T[k]["x"]], T[k]["rate"], T[k]["loop"], T[k]["vol"]) for k in LG]; save("strvo", sum(p.map(stream, S, 1), []))
            for n, a in DRV.items(): T, chk = tmbr(SE + "/taxi2%s.bin" % a); B, h = bank(OUT + "/drv_%s.vox" % n); print(n, chk, h, "missing", ["%x" % k for k in T if k | 2 << 24 not in B]); R += p.map(one, [("drv_%s.vox" % n, k, T[k & 0xFFFFFF], c) for k, c in B.items()], 8)
            save("voice", R)
        if what in ("pass", "all"):
            A, _ = bank(OUT + "/speech.vox"); B, h = bank(ROOT + "/build/data/pass/pass.vox"); print("pass", h, len(B), "different from speech.vox:", [hex(k) for k in B if k not in A or any(A[k][q] != B[k][q] for q in ("n", "rate", "ls", "cb", "vol", "voices")) or A[k]["b"] != B[k]["b"]])
            U = {int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{7}\b", open(ROOT + "/src/reference/passenger_vtab.h", encoding="utf-8").read())}; print("asked for by the table, not in pass.vox:", [hex(k) for k in sorted(U) if k >> 24 == 1 and k not in B])
            for n in DRV: D, _ = bank(OUT + "/drv_%s.vox" % n); print(n, "asked for, missing:", [hex(k) for k in sorted(U) if k >> 24 == 2 and k not in D])
        if what in ("music", "all"):
            def jobs():
                for i in range(17): x, r, lp, _ = adx(i); yield ("bgm%02d.str" % i, [x[:, 0].copy(), x[:, 1].copy()], r, lp, 0)
            R = []
            for q in p.imap(stream, jobs()): R += q; print(q[0]["file"], [(r["snr"], r["delay"], r["drift"], r["level"], r.get("other"), r["border"]) for r in q], flush=True)
            save("music", R)
if __name__ == "__main__": main(sys.argv[1] if len(sys.argv) > 1 else "all")
