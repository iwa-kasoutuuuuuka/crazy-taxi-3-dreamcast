"""一時停止の窓とクレイジーXの地図の素材。説明: docs/ENDING.md
usage: convert_window.py [--out DIR] [--png DIR]      既定の出力先 build/work_end2/out
出力: pause.pak (枠と書体 9。起動時に読んで持ち続ける)、map.pak (地図、丸、CLEARED、枠、書体 5 と 10)、src/dc/window_data.h (元のコードを動かして記録した位置と、上下左右の行き先の表)
pak は convert_ui.py と同じ CTUI。全部 VQ (4444 乗算済み / 565) なので色表を使わない。
先に python tools/dc/window_ref.py で ref2.json (元の描画の記録) を作る。"""
import os, sys, json, zlib, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_ui import *
import convert_ui as C
def text(a): return bytes(mem[a:a + 200]).split(b"\0")[0].decode("latin1")
def press():                                     # 0x11380: 元に描かせた「PRESS START」を 2 語に分ける (枠の下の空きに入る)
    S4(0x215598, 0); S4(0x1bbe50, 1); mem[0x2ba39c] = 1; st.clear(); flush(); call(0x11380, 1); S, _ = flush(); out = []
    for nm, x0, x1, y in (("PRESS", 260, 312, 64), ("START", 315, 380, 88)):
        L = [s for s in S if x0 <= s["x"] < x1]; M = np.zeros((23, max(s["x"] + s["w"] for s in L) - x0, 4), np.uint8)
        for s in L:
            im = art(s["art"])[s["i"]]; Hh, W = im.shape[:2]; u0, v0, u1, v1 = s["uv"]; X = ((u0 + (np.arange(s["w"]) + .5) / s["w"] * (u1 - u0)) * W).astype(int); Y = ((v0 + (np.arange(23) + .5) / 23 * (v1 - v0)) * Hh).astype(int)
            M[:, s["x"] - x0:s["x"] - x0 + s["w"]] = im[Y][:, X]
        out.append((nm, premul(M).round().astype(np.uint8), 0, y))
    return out
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); ap.add_argument("--out", default=os.path.join(R, "build", "work_end2", "out")); ap.add_argument("--header", default=os.path.join(R, "src", "dc", "window_data.h")); A = ap.parse_args()
    os.makedirs(A.out, exist_ok=True); C.OUT = A.out; H = C.H
    for k in ("pause", "map"): SETS.append(k); FIRST4[k] = 0; LAST4[k] = -1
    start(); P = [Set("pause"), Set("map")]; pm = lambda im: premul(im).round().astype(np.uint8); f = lambda i: pm(upright("pfont", i)); m = lambda i: upright("mSprites", i); mode = {}
    REF = json.load(open(os.path.join(R, "build", "work_end2", "ref", "ref2.json")))
    def one(k, W, Hh, items):                     # 1 枚の VQ に、決めた場所へ絵を並べる
        M = np.zeros((Hh, W, 4), np.uint8); q = []; busy = np.zeros((Hh, W), bool)
        for nm, im, x, y in items:
            h, w = im.shape[:2]; assert y + h <= Hh and x + w <= W and not busy[y:y+h, x:x+w].any(), (k, nm, x, y, w, h); busy[y:y+h, x:x+w] = 1; M[y:y+h, x:x+w] = im; q.append((nm, x, y, w, h))
        P[k].vq(f"T{k}", M, 4444, q)
    ch = lambda s: "".join(sorted(set(s) - {" "}))
    # ---- 一時停止: 表 0x1CE29C (走行中), 0x1CE28C (リプレイ), 0x1BF9E8 (確認)
    rows = [text(L4(a + 4*i)) for a in (0x1ce29c, 0x1ce28c) for i in range(4)]; ask = [text(L4(0x1bf9e8 + 4*i)) for i in range(1, 5)]; end = [text(L4(L4(0x1bf0c0) + 4*i)) for i in range(4)]; print("  rows", rows, ask, end)      # end = CRAZY DRIVIN' の終わりの窓 (0x73430)
    f9 = fontblock(9, 190, ch("".join(rows + ask + end) + "PAUSEYESNOOFF")); ld = crop(upright("gSprites", 0)); one(0, 256, 128, [("P_END", f(49), 0, 0), ("P_MID", f(50), 32, 0), ("PF9", pm(f9[1][0]), 65, 0), ("LOADING", pm(ld[0]), 65, 88), *press()]); H.append("#define LOAD_X %d\n#define LOAD_Y %d" % (261 + ld[1], 256 + ld[2]))
    # ---- 地図
    names = [text(L4(0x1bec38 + 4*i)) for i in range(25)]; labels = [text(L4(0x1beca0 + 4*i)) for i in range(25)]; print("  stages", list(zip(labels, names)))
    P[1].vq("MAP0", m(62), 565); f5 = fontblock(5, 220, ch("".join(names + labels))); f10 = fontblock(10, 150, ch("".join(labels)))
    one(1, 256, 256, [("MAP1", pm(m(63)), 0, 0), ("M_END", f(49), 34, 0), ("M_MID", f(50), 68, 0), ("NODE_ON", pm(m(65)), 102, 0), ("NODE", pm(m(66)), 168, 0), ("CLEARED", pm(m(64)), 34, 66), ("MF10", pm(f10[1][0]), 100, 66), ("MF5", pm(f5[1][0]), 34, 104)]); mode.update(MAP0=2, MAP1=2)
    H.append("enum { " + ", ".join(f"W_{q[0]}" for q in SPR) + ", W_COUNT };"); ctab("w_spr_t", "WSPR[W_COUNT]", ["{%d,%d,%d,%d,%d,%d,%d}" % (q[1] - 6, *q[2:7], mode.get(q[0], 1)) for q in SPR], 8)
    fd = lambda s, F: "{%s,%d,%d,{%s}}" % (s, F[0], F[1], ",".join("{%d,%d,%d,%d}" % F[2].get(c, (0, 0, 0, F[1])) for c in CH)); H.append("enum { WF_9, WF_5, WF_10, WF_COUNT };"); ctab("w_font_t", "WFNT[WF_COUNT]", [fd("W_PF9", FONT[9]), fd("W_MF5", FONT[5]), fd("W_MF10", FONT[10])], 1)
    q = lambda s: '"' + s + '"'
    H.append("#define TITLE_TOP 0x%08xu\n#define TITLE_BOTTOM 0x%08xu" % (0xff000000 | L4(0x1ce27c), 0xff000000 | L4(0x1ce284)))
    ctab("char *const", "P_ROW[2][4]", ["{" + ",".join(map(q, rows[4*i:4*i+4])) + "}" for i in range(2)], 1); ctab("char *const", "P_ASK[4]", list(map(q, ask)), 4); ctab("char *const", "P_END[4]", list(map(q, end)), 4)
    ctab("char *const", "STAGE_NAME[25]", list(map(q, names)), 5); ctab("char *const", "STAGE_LABEL[25]", list(map(q, labels)), 25)
    T = [tuple(mem[0x1cc208 + 5*i:0x1cc208 + 5*i + 5]) for i in range(25)]; L = [s for s in REF["m_all"] if s[0] == "font" and s[1] == 7]; assert len(L) == 75
    H.append("/* 地図の丸 0x1CC208: ステージ、列、行、名札 3 文字の左端と幅 */"); ctab("w_node_t", "NODES[25]", ["{%d,%d,%d,{%d,%d,%d},{%d,%d,%d}}" % (t[0], t[2], t[3], *[s[2] for s in L[3*i:3*i+3]], *[s[4] for s in L[3*i:3*i+3]]) for i, t in enumerate(T)], 5)
    H.append("/* 行き先 0x19DC00: 左 右 上 下 左上 右上 左下 右下 と、そこが開いていない時の 2 番目、3 番目。25 = 無し、26 = 上へ出る、27 = 下へ出る */"); ctab("uint8_t", "NEXT[3][25][8]", ["{" + ",".join("{%d,%d,%d,%d,%d,%d,%d,%d}" % tuple(L4(0x19dc00 + 0x320*k + 32*i + 4*d) for d in range(8)) for i in range(25)) + "}" for k in range(3)], 1)
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    open(A.header, "w", newline="\n", encoding="utf-8").write(f"/* tools/dc/convert_window.py が default.xbe から作る。手で直さない。window.c 用 */\n#define WIN_DATA_ID 0x{ID:08x}u\ntypedef struct {{ uint8_t set, tex; uint16_t x, y, w, h; uint8_t mode; }} w_spr_t;\ntypedef struct {{ uint16_t x, y; uint8_t w, adv; }} w_glyph_t;\ntypedef struct {{ uint8_t spr, h, space; w_glyph_t g[94]; }} w_font_t;\ntypedef struct {{ uint8_t stage, col, row; int16_t x[3]; uint8_t w[3]; }} w_node_t;\n" + "\n".join(H) + "\n")
    for p in P:
        p.write(ID)
        if A.png:
            os.makedirs(A.png, exist_ok=True)
            for i, v in enumerate(p.png): b = np.full(v.shape[:2] + (3,), (90, 0, 90), float); a = v[..., 3:] / 255.0; Image.fromarray(np.clip(v[..., :3] + b * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"{p.name}_{i}.png"))
if __name__ == "__main__": main()
