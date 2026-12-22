"""OPTIONS / SOUND / CONTROLLER SETTING / RECORDS / SAVE & LOAD の素材。説明: docs/OPTIONS.md
出力: build/data/ui2/opt.pak (形式は convert_ui.py と同じ CTUI)、src/dc/options_data.h (位置・文字・記録の初期値・VMU の絵)
usage: convert_ui2.py [--png DIR]
色表は 4bpp の組 42..47 (どの既存 pak も使っていない番号)。menu.pak とは独立して使える。"""
import os, sys, struct, zlib, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_ui import *
import convert_ui as C
C.OUT = os.path.join(R, "build", "data", "ui2"); SETS.append("opt"); FIRST4["opt"] = 42; LAST4["opt"] = 47
F9 = "".join(sorted(set("B.D.Joe CINNAMON GUSBDJOEGENAZOEFROZENSLASHZAXAXELICEMANMrs.VENUSBIXBITEANGELDAMONMENTALLOCOCRAZYAWESOMESABCDEHOTDOGRICKGSTABROSEpts m0123456789-/,.$'\"") - {" "}))   # 名前・級・数字に出る字だけ
m = lambda i: upright("mSprites", i)
HEAD = (7, 8, 9, 10, 11, 12, 13, 14, 15, 16)                                      # 512x128 の見出し。同じ帯に白い文字が載っている
def banner():                                 # 全部の見出しに共通する帯 = 一番暗い画素。文字の重なる所に残った白は黒へ
    s = np.stack([m(i).astype(int) for i in HEAD]); b = np.take_along_axis(s, s[..., :3].sum(-1).argmin(0)[None, ..., None], 0)[0]
    y, x = np.mgrid[:128, :512]; r = (y > 50) & (y < 110) & (x > 30) & (x < 445) & (b[..., :3].min(-1) > 24) & (np.ptp(b[..., :3], axis=-1) < 40); b[r, :3] = 0; b[..., 3] = 255; return b.astype(np.uint8)
def word(i, b):                               # 帯と違う白い所 = 文字
    im = m(i).astype(int); w = (np.abs(im[..., :3] - b[..., :3]).sum(-1) > 90) & (im[..., :3].min(-1) > 110); w[:54] = w[108:] = 0; w[:, :28] = w[:, 446:] = 0
    n = np.zeros_like(w); n[1:-1, 1:-1] = sum(w[1+a:127+a, 1+c:511+c] for a in (-1, 0, 1) for c in (-1, 0, 1)) > 2; return w & n
def save_load(b):                             # 元に絵が無い: 他の見出しの文字を切り貼りする。(見出し, 左の境目 下/上, 右の境目 下/上)
    L = {"S": (10, 161, 166, 188.5, 195), "A": (9, 297.5, 304, 330.5, 333), "V": (7, 248, 249.5, 274, 289), "E": (10, 130, 135.5, 156, 162), "L": (9, 102.5, 107, 125, 125), "O": (9, 269, 274, 297.5, 304), "D": (7, 171, 176, 201, 206)}
    from PIL import ImageDraw, ImageFont
    o = np.zeros((128, 512), bool); x = 36.0; y, X = np.mgrid[:128, :512]
    for k, ch in enumerate("SAVE & LOAD"):
        base = 103.5 - x * .02
        if ch == " ": x += 9; continue
        if ch == "&":
            I = Image.new("L", (64, 64)); ImageDraw.Draw(I).text((8, 52), "&", 255, ImageFont.truetype("impact.ttf", 50), anchor="ls"); I = I.transform((64, 64), Image.AFFINE, (1, .16, -8, 0, 1, 0), Image.BILINEAR); g = np.asarray(I) > 127
        else:
            i, l0, l1, r0, r1 = L[ch]; w = word(i, b); f = (102 - y) / 42; w = w & (X >= l0 + (l1 - l0) * f) & (X < r0 + (r1 - r0) * f); g = w
        ys, xs = np.nonzero(g); g = g[ys.min():ys.max()+1, xs.min():xs.max()+1]; h, w = g.shape; yy = round(base) - h; o[yy:yy+h, round(x):round(x)+w] |= g; x += w - 4
    return o
def rgba(w): return np.concatenate([np.full(w.shape + (3,), 255, np.uint8), (w * 255).astype(np.uint8)[..., None]], 2)
def ints(a, n): return struct.unpack(f"<{n}i", bytes(mem[a:a + 4*n]))
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); A = ap.parse_args(); os.makedirs(C.OUT, exist_ok=True); start(); P = Set("opt"); off = {}
    b = banner(); P.vq("BG0", m(60), 565); P.vq("BG1", m(61), 565); P.vq("BANNER", b, 565)
    ws = []
    for i, nm in ((11, "W_OPTIONS"), (15, "W_SOUND"), (8, "W_CONTROL"), (12, "W_RECORDS"), (0, "W_SAVE")):
        w = save_load(b) if i == 0 else word(i, b); im, x, y = crop(rgba(w)); ws.append((nm, [im], "text")); off[nm] = (x, y)
    pf = lambda i: upright("pfont", i); it = [("BAR_END", [m(3)], "bar"), ("BAR_MID", [m(2)], "bar"), ("HELP_END", [pf(51)], "help"), ("HELP_MID", [pf(52)], "help")]
    for i, nm in ((30, "RECORD"), (31, "RANKING"), (33, "LICENSE"), (34, "EARNED"), (35, "DATE"), (36, "CABBIE")):         # 橙の地は四角で塗り、黒い文字だけを使う
        a = m(i).astype(float); k = np.clip((a[..., 0] / 255), 0, 1); im, x, y = crop(np.concatenate([np.zeros(k.shape + (3,), np.uint8), ((1 - k) * 255).astype(np.uint8)[..., None]], 2)); it.append(("C_" + nm, [im], "bar")); off["C_" + nm] = (x, y)
    a = m(64); im, x, y = crop(a); it.append(("CLEARED", [im], "clear")); off["CLEARED"] = (x, y)
    P.atlas(512, 256, ws + [fontblock(9, 255, F9)], 4); P.atlas(512, 256, it + [fontblock(4, 256)[:2] + ("font",), fontblock(15, 250)[:2] + ("help",)], 4)
    H = C.H; H.append("enum { " + ", ".join(f"O_{q[0]}" for q in SPR) + ", O_COUNT };"); ctab("o_spr_t", "OSPR[O_COUNT]", ["{%d,%d,%d,%d,%d,%d}" % q[2:] for q in SPR], 8)
    ks = (4, 9, 15); H.append("enum { " + ", ".join(f"OF_{k}" for k in ks) + ", OF_COUNT };")
    ctab("o_font_t", "OFNT[OF_COUNT]", ["{O_FONT%d,%d,%d,{%s}}" % (k, FONT[k][0], FONT[k][1], ",".join("{%d,%d,%d,%d}" % FONT[k][2].get(c, (0, 0, 0, FONT[k][1])) for c in CH)) for k in ks], 1)
    H.append("enum { " + ", ".join(f"X_{k} = {v[0]}, Y_{k} = {v[1]}" for k, v in off.items()) + " };")
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    # ---- VMU のファイルの絵 32x32 16色 (ARGB4444)。元の運転手の顔 (sSprites 82 = 32x32) を使う
    f = upright("sSprites", 82); f = np.concatenate([f[..., :3], np.where(f[..., 3:] > 127, 255, 0).astype(np.uint8)], 2) * (f[..., 3:] > 127); ix, pl = quant([[f.astype(float)]], 16); pl = np.pad(pl[0], ((0, 16 - len(pl[0])), (0, 0))); ix = ix[0].astype(int)
    icon = [int(ix[y, x] << 4 | ix[y, x+1]) for y in range(32) for x in range(0, 32, 2)]; pal = [(int(c[3]) >> 4) << 12 | (int(c[0]) >> 4) << 8 | (int(c[1]) >> 4) << 4 | int(c[2]) >> 4 for c in pl]
    D = []; D.append("static const uint16_t PROG_ICON_PAL[16] = { " + ", ".join(f"0x{v:04x}" for v in pal) + " };\nstatic const uint8_t PROG_ICON[512] = {\n" + "\n".join("    " + ",".join(map(str, icon[i:i+32])) + "," for i in range(0, 512, 32)) + "\n};")
    T = [ints(0x1a3750 + 20*i, 3) for i in range(25)]; assert T[0] == (95000, 90000, 40000), T[0]
    D.append("/* クレイジーX の見えない目標値 0x1A3750 (0x79080 が記録表の 1〜3 位に入れる)。距離 1/100 m、時間 分秒 1/100 の10進詰め、回数 */\nstatic const int32_t PROG_TARGET[25][3] = {\n" + "\n".join("    " + " ".join("{%d,%d,%d}," % t for t in T[i:i+5]) for i in range(0, 25, 5)) + "\n};")
    N = ints(0x12a790, 100); assert N[0] == 800000 and N[99] == 5000 and all(a > b for a, b in zip(N, N[1:])); D.append("/* 上位 100 の初期値 0x12A790 (セント) */\nstatic const int32_t PROG_TOP100[100] = {\n" + "\n".join("    " + ",".join(map(str, N[i:i+20])) + "," for i in range(0, 100, 20)) + "\n};")
    open(os.path.join(R, "src", "dc", "options_data.h"), "w", newline="\n", encoding="utf-8").write(f"/* tools/dc/convert_ui2.py が作る。手で直さない。options.c 用 */\n#define OPT_DATA_ID 0x{ID:08x}u\ntypedef struct {{ uint8_t tex; uint16_t x, y, w, h; uint8_t bank; }} o_spr_t;\ntypedef struct {{ uint16_t x, y; uint8_t w, adv; }} o_glyph_t;\ntypedef struct {{ uint16_t spr; uint8_t h, space; o_glyph_t g[94]; }} o_font_t;\n" + "\n".join(H) + "\n")
    open(os.path.join(R, "src", "dc", "progress_data.h"), "w", newline="\n", encoding="utf-8").write("/* tools/dc/convert_ui2.py が default.xbe から作る。手で直さない。progress.c 用 */\n" + "\n".join(D) + "\n")
    P.write(ID)
    if A.png:
        os.makedirs(A.png, exist_ok=True)
        for i, v in enumerate(P.png): bg = np.full(v.shape[:2] + (3,), (90, 0, 90), float); a = v[..., 3:] / 255.0; Image.fromarray(np.clip(v[..., :3] + bg * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"opt{i}.png"))
        q = np.array([[c >> 8 & 15, c >> 4 & 15, c & 15] for c in pal], np.uint8) * 17; Image.fromarray(q[ix]).resize((256, 256), 0).save(os.path.join(A.png, "icon.png"))
if __name__ == "__main__": main()
