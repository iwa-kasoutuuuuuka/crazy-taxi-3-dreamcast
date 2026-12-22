"""look.c の絵を並べる。左から 移植版 / 元(明かりは移植版の規則) / 元(元の明かり)。usage: sheet.py OUT.jpg DIR name_number ... [--w 420]"""
import sys
from PIL import Image, ImageDraw
A = sys.argv[1:]; w = int(A.pop(A.index("--w") + 1)) if "--w" in A else 420; A = [a for a in A if a != "--w"]; h = w * 3 // 4; out, d, L = A[0], A[1], A[2:]
im = Image.new("RGB", (w * 3, h * len(L))); g = ImageDraw.Draw(im)
for j, n in enumerate(L):
    c, k = n.split("_"); [im.paste(Image.open(f"{d}/{c}_{int(k):04d}_{t}.ppm").resize((w, h), Image.LANCZOS), (i * w, j * h)) for i, t in enumerate(("port", "geo", "org"))]; g.rectangle((0, j * h, 60, j * h + 12), fill=0); g.text((2, j * h), n, fill=(255, 255, 0))
im.save(out, quality=88)
