"""The words of the finished version when the game cannot go on (src/dc/final_text.h): pictures, because then the font of the console must not be asked. usage: final_text.py"""
import os
from PIL import Image, ImageDraw, ImageFont
P = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../..")
import re
FONT = re.search(r'^FONT *= *r?"([^"]+)"', open(os.path.join(P, "tools/dc/measure.py"), encoding="utf-8").read(), re.M)[1]
TEXT = ["ゲームを続けられなくなりました。", "本体の電源を入れ直してください。", "何度も出る時は、Xボタンを押したまま電源を入れてください。",
        "The game cannot go on.", "Please switch the console off and on again.", "If it happens again, hold X while switching on."]
ROW = 26
bits, pics = bytearray(), []
for t in TEXT:
    f = ImageFont.truetype(FONT, 20, index=1); w = (int(f.getlength(t)) + 11) & ~7; assert w <= 600, (t, w)
    im = Image.new("L", (w, ROW)); ImageDraw.Draw(im).text((1, 20), t, font=f, fill=255, anchor="ls")
    pics.append((len(bits), w)); bits += im.point(lambda v: 255 * (v > 110)).convert("1").tobytes()
o = "/* final_text.h - what the finished version says when it cannot go on, three lines in Japanese, three in English. Made by tools/dc/final_text.py: do not edit */\n"
o += "#define F_ROW %d\nstatic const struct { uint16_t at, w; } F_PIC[%d] = { %s };\n" % (ROW, len(pics), ", ".join("{ %d, %d }" % p for p in pics))
o += "static const uint8_t F_BITS[%d] = {\n" % len(bits) + "\n".join("    " + ",".join(map(str, bits[i:i + 48])) + "," for i in range(0, len(bits), 48)) + "\n};\n"
open(os.path.join(P, "src/dc/final_text.h"), "w", encoding="utf-8", newline="\n").write(o); print(len(bits), "bytes")
