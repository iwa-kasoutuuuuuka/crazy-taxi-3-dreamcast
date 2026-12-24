"""qr_photo.py SCREEN.png [OUT_DIR]   can a code of diag.c still be read from a photo of a television? Makes imitated photos of a 640 x 480 picture (blur of the video cable, one field of the interlaced picture, dark lines
between the lines, distance, angle, tilt, focus, noise, reflections, JPEG) and gives them to read_qr.py. Everything here is calculated: no photo of a real television. Needs numpy, Pillow and what read_qr.py needs"""
import sys, os, io, tempfile
import numpy as np
from PIL import Image, ImageFilter
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__))); import read_qr
def soft(a, sigma):                         # along the lines only: composite video has less detail there
    if not sigma: return a
    r = int(sigma * 3) + 1; k = np.exp(-np.arange(-r, r + 1) ** 2 / (2 * sigma ** 2)); k /= k.sum(); p = np.pad(a, ((0, 0), (r, r)), "edge")
    return np.apply_along_axis(lambda q: np.convolve(q, k, "valid"), 1, p)
def tv(a, cable=0, field=0, gaps=0):        # field 1: only every other line was lit, each fills two; 2: the television mixes neighbours; gaps: how dark it is between two lines
    a = soft(a, cable)
    if field == 1: a = np.repeat(a[::2], 2, 0)
    if field == 2: a = (a + np.roll(a, 1, 0)) / 2
    a = np.repeat(np.repeat(a, 3, 0), 3, 1)
    if gaps: a[2::6 if field == 1 else 3] *= 1 - gaps
    return a
def photo(a, width=2400, turn=0, side=0, up=0, focus=0, noise=0, glare=0, quality=85, seed=1):    # width of the television in the photo; angles in degrees; focus in 1/1000 of the width
    h, w = a.shape; W = int(width * 1.25); H = int(W * .75); c, s = np.cos(np.radians(turn)), np.sin(np.radians(turn)); P = []
    for x, y in ((-1, -.75), (1, -.75), (1, .75), (-1, .75)):
        x, y = c * x - s * y, s * x + c * y; z = 3 + x * np.sin(np.radians(side)) + y * np.sin(np.radians(up)); P.append((W / 2 + x * np.cos(np.radians(side)) * 3 / z * width / 2, H / 2 + y * np.cos(np.radians(up)) * 3 / z * width / 2))
    A, b = [], []
    for (x, y), (u, v) in zip(P, ((0, 0), (w, 0), (w, h), (0, h))): A += [[x, y, 1, 0, 0, 0, -u * x, -u * y], [0, 0, 0, x, y, 1, -v * x, -v * y]]; b += [u, v]
    k = max(1, w / width); im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
    if k > 1: im = im.filter(ImageFilter.GaussianBlur(k / 2))
    im = im.transform((W, H), Image.PERSPECTIVE, np.linalg.solve(np.array(A, float), np.array(b, float)), Image.BICUBIC, fillcolor=20)
    if focus: im = im.filter(ImageFilter.GaussianBlur(focus * width / 1000))
    q = np.asarray(im).astype(float); y, x = np.mgrid[0:H, 0:W]; q = q * .85 + 12 + glare * np.exp(-((x - W * .35) ** 2 + (y - H * .45) ** 2) / (2 * (W * .12) ** 2)) + np.random.default_rng(seed).normal(0, noise or .01, q.shape)
    o = io.BytesIO(); Image.fromarray(np.clip(q, 0, 255).astype(np.uint8)).save(o, "JPEG", quality=quality); return o.getvalue()
CASES = [("clean, VGA", {}, {}), ("composite", dict(cable=1.2), {}), ("composite, poor", dict(cable=2.0), {}), ("composite, one field", dict(cable=1.2, field=1, gaps=.4), {}), ("composite, fields mixed", dict(cable=1.2, field=2), {}), ("dark lines", dict(gaps=.6), {}),
    ("small, 800", dict(cable=1.2), dict(width=800)), ("small, 600", dict(cable=1.2), dict(width=600)), ("large, 3600", dict(cable=1.2, gaps=.4), dict(width=3600)), ("turned 10", dict(cable=1.2), dict(turn=10)), ("from the side 25", dict(cable=1.2), dict(side=25)), ("from above 25", dict(cable=1.2), dict(up=25)),
    ("side, above, turned", dict(cable=1.2, field=2), dict(side=20, up=15, turn=-7)), ("out of focus", dict(cable=1.2), dict(focus=2)), ("more out of focus", dict(cable=1.2), dict(focus=3)), ("noise", dict(cable=1.2), dict(noise=25)), ("reflection", dict(cable=1.2), dict(glare=90)), ("poor JPEG", dict(cable=1.2), dict(quality=25, width=1200)),
    ("all at once", dict(cable=1.4, field=1, gaps=.3), dict(side=15, up=10, turn=5, focus=1.2, noise=10, glare=50, quality=60, width=1600)), ("all at once, small", dict(cable=1.4, field=2, gaps=.2), dict(side=15, up=8, turn=-4, focus=1, noise=8, glare=40, quality=60, width=1000))]
def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    a = np.asarray(Image.open(sys.argv[1]).convert("L").resize((640, 480), Image.BOX)).astype(float); out = sys.argv[2] if len(sys.argv) > 2 else tempfile.mkdtemp(); os.makedirs(out, exist_ok=True)
    R = read_qr.readers(); want = None; bad = 0
    if not R: sys.exit("no reader: see read_qr.py")
    for i, (n, t, p) in enumerate(CASES):
        fn = os.path.join(out, "%02d.jpg" % i); open(fn, "wb").write(photo(tv(a, **t), **p)); g = read_qr.codes_of(fn, R, "CT3"); want = want or (g and g[0]); ok = bool(g) and g[0] == want; bad += not ok; print("%-26s %s" % (n, "read" if ok else "WRONG" if g else "NOT READ"))
    print("%d of %d read; pictures in %s\n%s" % (len(CASES) - bad, len(CASES), out, want)); return bad > 0
if __name__ == "__main__": sys.exit(main())
