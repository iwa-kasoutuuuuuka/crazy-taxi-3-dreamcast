"""Photos of the QR codes of diag.c (L+R+down, or the 4th picture of the red screen) -> tables. docs/DIAG.md
usage: read_qr.py PHOTO_OR_FOLDER_OR_TEXT...  [--text]     jpg, png ..., or .txt with what a phone made of a code, several codes in one file are fine; - = text from the keyboard or a pipe
needs opencv-python-headless or zxing-cpp (better: both) or pymupdf with Pillow and numpy, only for pictures.   --text = only what the codes say"""
import sys, os, re, glob
def readers():
    r = []
    try:
        import zxingcpp; r.append(lambda im: [b.text for b in zxingcpp.read_barcodes(im)])
    except ImportError: pass
    try:
        import cv2
        def cv(im):
            try: ok, t, _, _ = cv2.QRCodeDetector().detectAndDecodeMulti(im)
            except cv2.error: return []
            return [x for x in t if x] if ok else []
        r.append(cv)
    except ImportError: pass
    if not r:
        try:                                # the same reader as zxing-cpp is inside MuPDF
            import pymupdf, numpy as np; from pymupdf import mupdf as mu
            def mp(im):
                try: t = mu.fz_decode_barcode_from_pixmap2(pymupdf.Pixmap(pymupdf.csGRAY, im.shape[1], im.shape[0], np.ascontiguousarray(im).tobytes(), 0).this, 0)[0]
                except Exception: return []
                return [t.replace("<LF>", "\n")] if t else []       # newer versions write the ends of the lines out
            r.append(mp)
        except (ImportError, AttributeError): pass
    return r
def tries(fn):                              # the picture as it is, then smaller, softer (lines of the TV, moire) and with more contrast
    import numpy as np
    try:
        import cv2
        g = cv2.imdecode(np.fromfile(fn, np.uint8), cv2.IMREAD_GRAYSCALE)
        if g is None: return
        yield g
        for side in (2000, 1400, 1000, 700):
            k = side / max(g.shape)
            s = cv2.resize(g, None, fx=k, fy=k, interpolation=cv2.INTER_AREA if k < 1 else cv2.INTER_CUBIC) if k < 1.6 else None
            if s is None: continue
            yield s
            for b in (1.0, 2.0, 3.0): yield cv2.GaussianBlur(s, (0, 0), b * side / 1400)
            yield cv2.createCLAHE(3.0, (8, 8)).apply(cv2.GaussianBlur(s, (0, 0), side / 1400))
            yield cv2.adaptiveThreshold(cv2.GaussianBlur(s, (0, 0), side / 1400), 255, cv2.ADAPTIVE_THRESH_MEAN_C, cv2.THRESH_BINARY, side // 20 | 1, 5)
    except ImportError:
        from PIL import Image, ImageOps, ImageFilter
        im = ImageOps.exif_transpose(Image.open(fn)).convert("L"); yield np.asarray(im)
        for side in (2000, 1400, 1000, 700):
            s = im.copy(); s.thumbnail((side, side)); yield np.asarray(s)
            for b in (1, 2, 3): yield np.asarray(s.filter(ImageFilter.GaussianBlur(b)))
def codes_of(fn, R, first="CT3 "):
    for im in tries(fn):
        for r in R:
            try: t = [x for x in r(im) if x.startswith(first)]
            except Exception: continue      # zxing-cpp raises ValueError at the text of a code it read only in part: the next picture may do
            if t: return t
    return []
def split(text):                            # text with several codes in it
    text = text.replace("\r", ""); return [p.strip("\n") for p in re.split(r"(?m)^(?=CT3 )", text) if p.startswith("CT3 ")]
def table(head, rows):
    rows = [head] + rows; n = max(map(len, rows)); rows = [r + [""] * (n - len(r)) for r in rows]; w = [max(len(r[i]) for r in rows) for i in range(n)]
    num = [all(re.match(r"-?[\d.]+(/\d+)?$", r[i]) for r in rows[1:]) for i in range(n)]
    for r in rows: print("  " + "  ".join(c.rjust(w[i]) if num[i] else c.ljust(w[i]) for i, c in enumerate(r)).rstrip())
def show(lines):
    kind = None; head = []; rows = []; boots = []
    def flush():
        nonlocal rows
        if rows: print(kind); table(head, rows); print()
        rows = []
    for l in lines:
        w = l.split()
        if not w: continue
        if w[0] == "PLACE": flush(); kind, head = "PLACES  (ms; LOAD = ms; DISC = KB/s and longest ms while driving; READ = KB and longest ms while loading)", w; continue
        if w[0] == "SLOWEST": flush(); kind, head = "SLOWEST SECONDS", ["No"] + w[1:]; continue
        if head and (w[0] in ("AC", "LV", "SA", "1-F") or w[0].isdigit()): rows.append(w); continue
        flush(); head = []
        if w[0] == "BOOT": boots.append([w[1], " ".join(w[2:])]); continue
        if w[0] in ("DRIVE", "DISCTEST", "LOWEST", "ERRORS", "NOMEM", "AT", "KIND"):
            q = w[w[0] != "KIND":]; one = q.pop(0) + "  " if len(q) & 1 else ""; print(f"{'RUN' if w[0] == 'KIND' else w[0]:10s}{one}" + "  ".join(f"{a} {b}" for a, b in zip(q[::2], q[1::2])))
        else: print(f"{w[0]:10s}{' '.join(w[1:])}")
    flush()
    if boots: print("BOOT (ms when the step began)"); table(["MS", "STEP"], boots)
def main():
    a = [x for x in sys.argv[1:] if x != "--text"]; raw = "--text" in sys.argv
    if not a: sys.exit(__doc__)
    R = None; runs = {}; bad = 0
    files = [f for x in a for f in (sorted(glob.glob(os.path.join(glob.escape(x), "*"))) if os.path.isdir(x) else [x])]
    for f in files:
        if f == "-" or f.lower().endswith(".txt"): got = split(sys.stdin.read() if f == "-" else open(f, encoding="utf-8", errors="replace").read())
        elif not f.lower().endswith((".jpg", ".jpeg", ".png", ".bmp", ".webp", ".tif", ".tiff")): print(f"{f}: not a picture (HEIC: save it as JPG first)"); bad = 1; continue
        else:
            if R is None: R = readers()
            if not R: sys.exit("pip install opencv-python-headless zxing-cpp")
            got = codes_of(f, R)
        if not got: print(f"{f}: no code found"); bad = 1
        for t in got:
            m = re.match(r"CT3 (?:(\d+)/(\d+)|STOP) T(\d+)", t)
            if not m: print(f"{f}: unknown code: {t[:40]}"); bad = 1; continue
            k = ("STOP", m[3], t) if not m[1] else ("RUN", m[3], m[2])
            runs.setdefault(k, {})[int(m[1] or 1)] = t.split("\n")[1:]
    for (kind, t, n), parts in runs.items():
        n = int(n) if kind == "RUN" else 1; miss = [i for i in range(1, n + 1) if i not in parts]
        print(f"===== {'STOPPED' if kind == 'STOP' else 'NUMBERS'} at {t} s after power on" + (f"   MISSING: code {', '.join(map(str, miss))} of {n}" if miss else ""))
        lines = [l for i in sorted(parts) for l in parts[i]]
        if raw: print("\n".join(lines)); continue
        show(lines)
        if kind == "STOP":
            d = {l.split()[0]: l for l in lines if l.split()}; x = d.get("PC", "").split()[1:4:2] + [c for c in d.get("CALLS", "").split()[1:] if c != "00000000"]
            if x and "BUILD" in d: print(f"\nwhere:  wsl: bash tools/dc/where.sh \"{d['BUILD'][6:]}\" {' '.join(x)}")
        print()
    return bad
if __name__ == "__main__": sys.exit(main())
