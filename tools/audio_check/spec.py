"""Picture of original / converted / difference (spectrogram 0..rate/2, 80 dB) and the start as a wave.  usage: spec.py OUT.png file:id ...   (drive.snd:0050000, speech.vox:1040b12, bgm02.str:0@30 = channel 0 from 30 s)"""
import sys
from PIL import Image, ImageDraw
from aclib import *
from check_conv import engine_src
def pair(a):
    fn, k = a.split(":"); at = 0.
    if "@" in k: k, at = k.split("@"); at = float(at)
    if fn.endswith(".str"):
        D, h = strm(OUT + "/" + fn); c = int(k); n = h["frames"] * 4096; y = aica(D[c], n)[0]; r1 = h["rate"]; ls = h["loop"] * 4096
        if fn[0] == "b": X, r0, lp, _ = adx(int(fn[3:5])); x = X[:, c].copy()
        else: i = int(fn[1:9], 16); T, _ = tmbr(SE + ("/taxi4.bin" if i >> 24 == 3 else "/taxi1.bin")); s = T[(i & 0xFFFFFF) + 0x10000 * c]; x, r0, lp = s["x"], s["rate"], s["loop"]
        st = (lp[1] - lp[0]) / (n - ls) if lp else r0 / r1; p = lp[0] - ls * st if lp else 0; a = int(at * r1); m = min(n - a, int(6 * r1)); return resample(x, p + a * st, st, m, *(lp or (-1, -1))), y[a:a + m], r1
    i = int(k, 16); B, _ = bank(OUT + "/" + fn); c = B[i]
    if fn[:3] == "eng": s = engine_src(SE + "/" + fn[4:-4] + ".bin")[i]
    else: T, _ = tmbr(SE + "/" + ("taxi2%s.bin" % DRV[fn[4:-4]] if fn[:3] == "drv" else {0: "taxi0.bin", 1: "taxi1.bin", 3: "taxi4.bin"}[i >> 24])); s = T[i & 0xFFFFFF]
    y = aica(c["b"], c["n"])[0]; lp = s["loop"]; st = (lp[1] - lp[0]) / (c["n"] - c["ls"]) if lp else s["rate"] / c["rate"]; return resample(s["x"], lp[0] - c["ls"] * st if lp else 0, st, c["n"], *(lp or (-1, -1))), y, c["rate"]
def sg(x, w, h):
    N = 512; i = np.linspace(0, max(1, len(x) - N), w).astype(int); x = np.pad(x, (0, N)); S = np.abs(np.fft.rfft(np.stack([x[a:a + N] for a in i]) * np.hanning(N), axis=1))[:, 1:].T; S = 20 * np.log10(S / 32768 / 128 + 1e-6); v = np.clip((S + 85) / 80, 0, 1)
    return Image.fromarray((np.flipud(v) * 255).astype(np.uint8)).resize((w, h))
if __name__ == "__main__":
    W, H = 420, 200; A = sys.argv[2:]; im = Image.new("RGB", (W * 3 + 20, (H + 90) * len(A)), "white"); d = ImageDraw.Draw(im)
    for j, a in enumerate(A):
        x, y, r = pair(a); x = x.astype(float); y = y.astype(float); t = j * (H + 90); d.text((4, t + 2), "%s  %d Hz  %.2f s   original | converted | difference" % (a, r, len(x) / r), fill="black")
        for i, v in enumerate((x, y, y - x)): im.paste(sg(v, W, H), (i * (W + 10), t + 16))
        z = int(np.argmax(np.abs(x))); z = max(0, min(z - 60, len(x) - 160))
        for v, c in ((x, (0, 90, 200)), (y, (220, 60, 0))): d.line([(k * 8, t + H + 52 - v[z + k] / 32768 * 33) for k in range(min(159, len(x) - z))], fill=c)
    im.save(sys.argv[1])
