"""Heat maps from pvr_tool's .maps files.  heat.py DUMP_DIR OUT_DIR name...   (name = ac_00380: DIR/name.ta, .vram, .ta.maps)
Four panels: the picture (tools/dc/ta_render.py), opaque layers per pixel, shading cycles per pixel, cycles per 32x32 tile."""
import os, sys, numpy as np
from PIL import Image, ImageDraw, ImageFont
H = os.path.dirname(os.path.abspath(__file__)); D, O, N = sys.argv[1], sys.argv[2], sys.argv[3:]; os.makedirs(O, exist_ok=True)
src = open(os.path.join(H, "..", "dc", "ta_render.py"), encoding="utf-8").read()
src = src.replace('B = os.path.join(R, "build", "host")', f"B = {D!r}").replace('n.split("_")[0] + ".vram"', 'n + ".vram"').replace('os.path.join(R, "analysis", "preview", f"ta_{n}_{cull}.png")', f'os.path.join({O!r}, n + "_pic.png")').replace("; assert tx == bool(isp >> 25 & 1) and isp >> 29 == 6", "").rsplit("main(sys.argv", 1)[0]
src = src.replace("+ \".vram\"), \"rb\").read()", "+ \".vram\"), \"rb\").read() + bytes(65536)")
G = {"__file__": os.path.join(H, "..", "dc", "ta_render.py"), "__name__": "x"}; exec(src, G); G["main"](N)
RAMP = np.array([(247, 251, 255), (198, 219, 239), (107, 174, 214), (33, 113, 181), (8, 48, 107)], float)
def colour(a, top): x = np.clip(a / top, 0, 1) * 4; i = np.minimum(x.astype(int), 3); f = (x - i)[..., None]; return (RAMP[i] * (1 - f) + RAMP[i + 1] * f).astype("u1")
F = ImageFont.truetype("arial.ttf", 17); S = ImageFont.truetype("arial.ttf", 13)
for n in N:
    raw = open(os.path.join(D, n + ".ta.maps"), "rb").read(); P = 640 * 480
    shade = np.frombuffer(raw, "<f4", P).reshape(480, 640); opl = np.frombuffer(raw, "u1", P, P * 5).reshape(480, 640); tile = np.frombuffer(raw, "<f4", 900 + 600, P * 6)
    t = tile[300:600].reshape(15, 20); isp = tile[900:1200].reshape(15, 20); tsp = tile[1200:1500].reshape(15, 20)
    im = Image.new("RGB", (1300, 1090), "white"); d = ImageDraw.Draw(im)
    big = lambda a: np.kron(a, np.ones((32, 32)))
    for k, (name, a, top, unit) in enumerate([("picture", None, 0, ""), ("opaque layers per pixel", opl, 8, "layers"), ("shading per pixel (bright background = 1)", shade, 10, "cycles"), (f"time per tile, estimate; sum {t.sum()/1e5:.1f} ms", big(t) / 1000, 12, "thousand cycles")]):
        x, y = 5 + k % 2 * 650, 25 + k // 2 * 545; d.text((x, y - 21), f"{n}: {name}{" (without the HUD)" if a is None else ""}", fill=(20, 20, 20), font=F)
        im.paste(Image.open(os.path.join(O, n + "_pic.png")) if a is None else Image.fromarray(colour(a, top)), (x, y))
        if a is not None:
            im.paste(Image.fromarray(colour(np.tile(np.linspace(0, top, 200), (12, 1)), top)), (x + 60, y + 486)); d.text((x + 45, y + 484), "0", fill=(60, 60, 60), font=S); d.text((x + 266, y + 484), f"{top} or more {unit}", fill=(60, 60, 60), font=S)
        if k == 3:
            for r in range(15):
                for c in range(20): d.text((x + c * 32 + 4, y + r * 32 + 9), f"{t[r, c]/1000:.1f}", fill=(255, 255, 255) if t[r, c] > 5000 else (90, 90, 90), font=S)
            d.text((x + 470, y + 484), f"ISP {isp.sum()/1e5:.1f} ms, TSP {tsp.sum()/1e5:.1f} ms", fill=(60, 60, 60), font=S)
    im.save(os.path.join(O, n + ".png")); os.remove(os.path.join(O, n + "_pic.png"))
