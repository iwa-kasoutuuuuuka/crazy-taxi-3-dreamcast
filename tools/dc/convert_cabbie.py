"""クレイジーXの地図の CABBIE の行で出る免許証 (0x60110) と経歴 (0x60220) の素材。説明: docs/ENDING.md
usage: convert_cabbie.py [--out DIR] [--png DIR]      既定の出力先 build/work_end2/out
出力: cabbie.pak (免許証 12 枚と書体 10。クレイジーXの地図を開いた時に読む)、src/dc/cabbie_data.h
pak は convert_window.py と同じ CTUI。全部 VQ 4444 乗算済みなので色表を使わない。"""
import os, sys, zlib, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_ui import *
import convert_ui as C
def text(a): return bytes(mem[a:a + 60]).split(b"\0")[0].decode("latin1")
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); ap.add_argument("--out", default=os.path.join(R, "build", "work_end2", "out")); ap.add_argument("--header", default=os.path.join(R, "src", "dc", "cabbie_data.h")); A = ap.parse_args()
    os.makedirs(A.out, exist_ok=True); C.OUT = A.out; H = C.H; SETS.append("cabbie"); FIRST4["cabbie"] = 0; LAST4["cabbie"] = -1; start(); P = Set("cabbie"); pm = lambda im: premul(im).round().astype(np.uint8)
    label = [text(L4(0x1bf840 + 4*k)) for k in range(7)]; value = [[text(L4(L4(0x1bf9ac + 4*d) + 4*k)) for k in range(7)] for d in range(12)]      # 運転手は街の順 (AC LV SA)
    card = [L4(L4(0x1cd2a0 + 4*d)) & 0xffff for d in range(12)]; xy = [L4(L4(0x1cd4e0) + 4*i) for i in range(8)] + [L4(L4(0x1cd51c) + 4*i) for i in range(4)]; print("  cards", card, "\n  at", xy); [print("  ", v) for v in value]
    for d, i in enumerate(card): im = upright("mSprites", i); assert im.shape[:2] == (128, 256); P.vq(f"C{d}", pm(im), 4444)
    f = fontblock(10, 250, "".join(sorted(set("".join(label + sum(value, []))) - {" "}))); im = pm(f[1][0]); assert im.shape[0] <= 128, im.shape; M = np.zeros((64 if im.shape[0] <= 64 else 128, 256, 4), np.uint8); M[:im.shape[0], :im.shape[1]] = im; P.vq("CF", M, 4444, [("CF", 0, 0, im.shape[1], im.shape[0])]); print("  font", im.shape)
    q = lambda s: '"' + s.replace('"', '\\"') + '"'
    ctab("w_spr_t", "CSPR[13]", ["{2,%d,%d,%d,%d,%d,1}" % tuple(s[2:7]) for s in SPR], 8)
    F = FONT[10]; H.append("static const w_font_t CFNT = {W_COUNT + 12,%d,%d,{%s}};" % (F[0], F[1], ",".join("{%d,%d,%d,%d}" % F[2].get(c, (0, 0, 0, F[1])) for c in CH)))
    ctab("char *const", "CARD_LABEL[7]", list(map(q, label)), 7); ctab("char *const", "CARD_VALUE[12][7]", ["{" + ",".join(map(q, v)) + "}" for v in value], 1)
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    open(A.header, "w", newline="\n", encoding="utf-8").write(f"/* tools/dc/convert_cabbie.py が default.xbe から作る。手で直さない。window.c 用。型は window_data.h */\n#define CABBIE_DATA_ID 0x{ID:08x}u\n" + "\n".join(H) + "\n")
    P.write(ID)
    if A.png:
        os.makedirs(A.png, exist_ok=True); v = np.concatenate([np.concatenate(P.png[k:k+3], 1) for k in range(0, 12, 3)]); p = np.zeros((v.shape[0] + 128, v.shape[1], 4), np.uint8); p[:v.shape[0]] = v; f = P.png[12]; p[-128:][:f.shape[0], :256] = f
        a = p[..., 3:] / 255.0; Image.fromarray(np.clip(p[..., :3] + np.array((90, 115, 140)) * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, "cabbie.png"))
if __name__ == "__main__": main()
