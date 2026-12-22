"""前と後を並べる。usage: pairs.py OUT.jpg COLS NAME... (build/regress/look_base と look_both の pics)"""
import os, sys
from PIL import Image, ImageDraw
R = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "build", "regress"); n = sys.argv[3:]; C = int(sys.argv[2]); W, H = 480, 360
S = Image.new("RGB", (C * W * 2, (len(n) + C - 1) // C * (H + 16)), "white"); d = ImageDraw.Draw(S)
for i, k in enumerate(n):
    for j, t in enumerate(("base", "new")):
        x, y = (i % C * 2 + j) * W, i // C * (H + 16); S.paste(Image.open("%s/look_%s/pics/%s.png" % (R, t, k)).convert("RGB").resize((W, H), 3), (x, y + 16)); d.text((x + 4, y + 2), "%s  %s" % (k, ("before", "after")[j]), fill="black")
S.save(sys.argv[1], quality=88)
