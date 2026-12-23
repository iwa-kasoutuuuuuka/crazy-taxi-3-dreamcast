"""リプレイの表示 (0x54690) と終わりの言葉 (0x54CC0) の素材。説明: docs/REPLAY2.md 8
usage: convert_tape.py [--out DIR] [--png DIR] [--header FILE]      既定の出力先 build/work_end2/out
出力: tape.pak (CTUI。1 枚目 = 帯と記号と字、2 枚目から 15 枚 = 言葉、次 = 記録中の記号とカセット、最後の 2 枚 = REPLAY と CRAZY DRIVIN' の見出し。tape.c は要る物だけを読む)、src/dc/tape_data.h
元の素材: extracted/Media/Sprites の gmcSprites (帯 28..36、カセット 32、言葉 8..16 と 37..42)、mSprites (見出し 13 と 7 = 0x1CCCF0 の 4 番と 10 番) と書体 9、5、4。全部 VQ 4444 乗算済みなので色表を使わない。"""
import os, sys, zlib, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_ui import *
import convert_ui as C
WORDS = [15, 16, 9, 13, 11, 12, 10, 8, 14, 41, 42, 38, 37, 40, 39]      # 0x1CB8A0 (街 9 段階)、0x1CB8C4 (クレイジーX 6 段階) の順
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); ap.add_argument("--out", default=os.path.join(R, "build", "work_end2", "out")); ap.add_argument("--header", default=os.path.join(R, "src", "dc", "tape_data.h")); A = ap.parse_args()
    os.makedirs(A.out, exist_ok=True); C.OUT = A.out; H = C.H; SETS.append("tape"); FIRST4["tape"] = 0; LAST4["tape"] = -1
    start(); P = Set("tape"); pm = lambda im: premul(im).round().astype(np.uint8); g = lambda i: pm(upright("gmcSprites", i))
    M = np.zeros((128, 256, 4), np.uint8); q = []; busy = np.zeros((128, 256), bool)
    def put(nm, im, x, y):
        h, w = im.shape[:2]; assert y + h <= 128 and x + w <= 256 and not busy[y:y+h, x:x+w].any(), (nm, x, y, w, h); busy[y:y+h, x:x+w] = 1; M[y:y+h, x:x+w] = im; q.append((nm, x, y, w, h))
    x = 0
    for nm, i in (("LEFT", 33), ("MID", 34), ("SEP", 35), ("RIGHT", 36), ("STOP", 28), ("PLAY", 29), ("RUN", 31), ("CAMERA", 25), ("RING", 27)): put(nm, g(i), x, 0); x += upright("gmcSprites", i).shape[1]
    fonts = ((9, 250, "0123456789/-WCGOSAX" + "BDEFHIJKLR"), (5, 250, "".join(sorted(set("CRAZYLEVEL:RECORD:COMBOptsm.\"'-0123456789")))), (4, 80, "ABXY")); y = 33
    for n, W, ch in fonts[:2]: b = pm(fontblock(n, W, ch)[1][0]); put(f"F{n}", b, 0, y); y += b.shape[0] + 1
    b = pm(fontblock(*fonts[2])[1][0]); put("F4", b, x + 1, 0)
    P.vq("TAPE", M, 4444, q)
    for k, i in enumerate(WORDS):
        im = g(i)
        if im.shape[1] > 512:                    # 1024 の画布のうち 547 だけが絵。512 に縮めて、描く時に戻す
            c = crop(upright("gmcSprites", i)); mid = im.shape[1] // 2; w = 2 * (max(mid - c[1], c[1] + c[0].shape[1] - mid) + 1); x0 = mid - w // 2
            im = np.stack([np.asarray(Image.fromarray(im[:, x0:x0+w, j]).resize((512, 64), Image.LANCZOS)) for j in range(4)], -1); im[..., :3] = np.minimum(im[..., :3], im[..., 3:]); P.vq(f"WORD{k}", im, 4444); WIDE = (k, w)
        else: P.vq(f"WORD{k}", im, 4444)
    N = len(SPR); M = np.zeros((64, 128, 4), np.uint8); M[:, :64] = g(32); M[:32, 64:80] = g(30); P.vq("REC", M, 4444)
    for nm, i in (("HEAD0", 13), ("HEAD1", 7)): im = upright("mSprites", i); P.vq(nm, im, 565 if im[..., 3].min() > 250 else 4444)
    T = [s for s in SPR[:N] if not s[0].startswith("WORD")]; H.append("enum { " + ", ".join(f"T_{s[0]}" for s in T) + ", T_COUNT };"); ctab("t_spr_t", "TSPR[T_COUNT]", ["{%d,%d,%d,%d}" % s[3:7] for s in T], 8)
    chars = "".join(map(chr, range(33, 91))) + "mpst"
    H.append(f"#define TAPE_WORDS {len(WORDS)}\n#define TAPE_REC {1 + len(WORDS)}         /* 128x64: 左の 64x64 = カセット 0x1F28D8、x 64 の 16x32 = 記録中の記号 0x1CB88C */\n#define TAPE_HEAD {2 + len(WORDS)}        /* 見出し 2 枚 */\n#define TAPE_PICTURES {4 + len(WORDS)}\n#define TAPE_WIDE {WIDE[0]}      /* この言葉だけ、横 512 の絵を {WIDE[1]} の幅で描く */\n#define TAPE_WIDTH {WIDE[1]}"); H.append("#define TAPE_LOW \"mpst\"             /* 'Z' の次に並ぶ字 */")
    H.append("enum { TF_9, TF_5, TF_4, TF_COUNT };"); ctab("t_font_t", "TFNT[TF_COUNT]", ["{T_F%d,%d,%d,{%s}}" % (n, FONT[n][0], FONT[n][1], ",".join("{%d,%d,%d,%d}" % FONT[n][2].get(c, (0, 0, 0, 0)) for c in chars)) for n, _, _ in fonts], 1)
    F = lambda a: struct.unpack("<i", bytes(mem[a:a+4]))[0]
    H.append("/* 0x195158: 街。3 分、5 分、10 分ごとに、段階 0..8 になる CRAZY LEVEL の下限 */"); ctab("int32_t", "CITY_AT[3][9]", ["{" + ",".join(str(F(0x195158 + 36*r + 4*i)) for i in range(9)) + "}" for r in range(3)], 1)
    H.append("/* 0x1A3748: クレイジーX。ステージごとの段階 0..4 の境目 (時間は 0x695E0 の形: 分 * 10000 + 秒 * 100 + 1/100 秒 = prog_pack_time)。[5] = 0x1A2830 の向き (1 = 大きいほど良い) */"); ctab("int32_t", "STAGE_AT[25][6]", ["{" + ",".join(str(F(0x1a3748 + 20*r + 4*i)) for i in range(5)) + ",%d}" % F(0x1a2830 + 12*r) for r in range(25)], 5)
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    open(A.header, "w", newline="\n", encoding="utf-8").write(f"/* tools/dc/convert_tape.py が default.xbe と gmcSprites.art から作る。手で直さない。tape.c 用 */\n#define TAPE_DATA_ID 0x{ID:08x}u\ntypedef struct {{ uint16_t x, y, w, h; }} t_spr_t;\ntypedef struct {{ uint8_t x, y, w, adv; }} t_glyph_t;\ntypedef struct {{ uint8_t spr, h, space; t_glyph_t g[{len(chars)}]; }} t_font_t;\n" + "\n".join(H) + "\n")
    P.write(ID)
    if A.png:
        os.makedirs(A.png, exist_ok=True)
        for i, v in enumerate(P.png): b = np.full(v.shape[:2] + (3,), (90, 0, 90), float); a = v[..., 3:] / 255.0; Image.fromarray(np.clip(v[..., :3] + b * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"tape_{i}.png"))
if __name__ == "__main__": main()
