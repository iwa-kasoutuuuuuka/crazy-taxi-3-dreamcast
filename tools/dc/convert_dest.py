"""街の MAP (目的地の一覧、0x71330) の素材。説明: docs/DEST.md
usage: convert_dest.py [--out DIR] [--png DIR] [--header FILE]      既定の出力先 build/work_dest/out
出力: dest.pak (3つの街の地図 2 枚ずつ、書体 9 の使う字、丸 2 種、矢印 2 種。メニューの間だけ) と src/dc/dest_data.h (丸の位置、赤い線の先、並び順)
pak は convert_ui.py と同じ CTUI。全部 VQ (565 / 4444 乗算済み) なので色表を使わない。目的地の写真は convert_ui.py の land_*.bin をそのまま使う。"""
import os, sys, zlib, struct, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_ui import *
import convert_ui as C
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); ap.add_argument("--out", default=os.path.join(R, "build", "work_dest", "out")); ap.add_argument("--header", default=os.path.join(R, "src", "dc", "dest_data.h")); A = ap.parse_args()
    os.makedirs(A.out, exist_ok=True); C.OUT = A.out; SETS.append("dest"); FIRST4["dest"] = 0; LAST4["dest"] = -1
    start(); P = Set("dest"); pm = lambda im: premul(im).round().astype(np.uint8); m = lambda i: upright("mSprites", i); NM = names(); H = []
    for c, i in enumerate((44, 40, 42)):          # 0x1D25CC。上 256x256 は不透明、下 256x128
        assert (m(i)[..., 3] == 255).all(); P.vq(f"MAP{c}A", m(i), 565); P.vq(f"MAP{c}B", pm(m(i + 1)), 4444)
    f9 = fontblock(9, 254, "".join(sorted({ch for c in NM for n, _ in c for ch in n} - {" "}))); f = pm(f9[1][0]); G, _ = glyphs(10, "|_"); W, Hh = 256, 64
    M = np.zeros((Hh, W, 4), np.uint8); M[:f.shape[0], :f.shape[1]] = f; q = [("FONT", 0, 0, f.shape[1], f.shape[0])]
    y = max(p[1] for p in FONT[9][2].values()); x = max(p[0] + p[2] for p in FONT[9][2].values() if p[1] == y) + 3 & ~1; y = y + 1 & ~1      # 字の最後の行の空いた所から
    for nm, im in (("ON", pm(m(46))), ("OFF", pm(m(47))), ("UP", G["|"][0].round().astype(np.uint8)), ("DOWN", G["_"][0].round().astype(np.uint8))):
        h, w = im.shape[:2]; assert y + h <= Hh and x + w <= W and not M[y:y+h, x:x+w].any(), (nm, x, y, w, h); M[y:y+h, x:x+w] = im; q.append((nm, x, y, w, h)); x += w + 2 & ~1
    P.vq("SHEET", M, 4444, q)
    H.append("enum { " + ", ".join(f"D_{s[0]}" for s in SPR) + ", D_COUNT };"); H.append("static const struct { uint8_t tex; uint16_t x, y, w, h; } DSPR[D_COUNT] = { " + ", ".join("{%d,%d,%d,%d,%d}" % s[2:7] for s in SPR) + " };")
    h, sp, pos = FONT[9]; H.append("/* 書体 9。33 から 94 字 */\n#define DF_H %d\n#define DF_SPACE %d\nstatic const struct { uint8_t x, y, w, adv; } DGLYPH[94] = {" % (h, sp)); H.append("\n".join("    " + " ".join("{%d,%d,%d,%d}," % pos.get(c, (0, 0, 0, h)) for c in CH[i:i+12]) for i in range(0, 94, 12)) + "\n};")
    s4 = lambda a: struct.unpack("<i", bytes(mem[a:a+4]))[0]; fl = lambda a: struct.unpack("<f", bytes(mem[a:a+4]))[0]
    H.append("/* 丸の左上 (0x1CDD08, 0x1CDBC8, 0x1CDAB0) と赤い線の先 (0x1CDAA4 の点を画面へ写した物、1/8 画素)。目的地の番号順 */\nstatic const struct { int16_t x, y, lx, ly; } DPOS[3][40] = {")
    for c, a in enumerate((0x1cdd08, 0x1cdbc8, 0x1cdab0)):
        r = []; t = L4(0x1cdaa4 + 4 * c)
        for i in range(len(NM[c])): X, Y, Z = (fl(t + 12 * i + 4 * k) for k in range(3)); r.append("{%d,%d,%d,%d}" % (s4(a + 8*i), s4(a + 8*i + 4), round(8 * (320 + 554.2563 * X / (1 - Z))), round(8 * (240 - 554.2563 * Y / (1 - Z)))))
        H.append("    { " + ",\n      ".join(", ".join(r[i:i+8]) for i in range(0, len(r), 8)) + " },")
    n = [len(x) for x in NM]; assert n == [L4(0x1a2dc0 + 4*c) for c in range(3)]; order = [mem[0x1cd54c + i] for i in range(40)]; assert sorted(order) == list(range(40))
    H.append("};\nstatic const uint8_t DCOUNT[3] = { %d, %d, %d };                   /* 0x1A2DC0 */\nstatic const uint8_t DLV[40] = { %s };      /* LV だけ並び順が別 (0x1CD54C): 行 -> 目的地の番号 */" % (*n, ", ".join(map(str, order))))
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    open(A.header, "w", newline="\n", encoding="utf-8").write(f"/* tools/dc/convert_dest.py が default.xbe から作る。手で直さない。dest.c 用 */\n#define DEST_DATA_ID 0x{ID:08x}u\n#define DEST_TEX {len(P.tex)}\n" + "\n".join(H) + "\n"); P.write(ID)
    if A.png:
        os.makedirs(A.png, exist_ok=True)
        for i, v in enumerate(P.png): b = np.full(v.shape[:2] + (3,), (90, 0, 90), float); a = v[..., 3:] / 255.0; Image.fromarray(np.clip(v[..., :3] + b * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"dest_{i}.png"))
if __name__ == "__main__": main()
