"""日本語の案内文・説明・警告の絵 (docs/SMALL.md A)。元は文字の列ではなく、1文ずつの絵 (tSprites, pfont 9..48, gmcSprites 18/20/22/24)。
出力: ja_menu.pak、ja_hud.pak、ja_card.pak、ja_load.pak (読み込み中の助言。これだけは英語の絵も入る) (VQ ARGB4444、乗算済み。色表は使わない) と ja_data.h (位置と英文の表。JA_DATA_ID が pak と同じ)。
card と NOTE (1画素2ビット、プログラムの中) は元の絵の白い所だけの型。元に無い文は ja_own.png (ja_own.py、docs/DEST.md)
usage: convert_ja.py OUTDIR [--png DIR]   (既存の ui_data.h と ui/*.pak には触らない)"""
import os, sys, re, struct, zlib, argparse
for d in ("tools", os.path.join("..", "..", "tools"), os.path.join("..", "..", "..", "tools")):
    q = os.path.join(os.path.dirname(os.path.abspath(__file__)), d)
    if os.path.exists(os.path.join(q, "ui_emu.py")): sys.path.insert(0, q)
q = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
if os.path.exists(os.path.join(q, "ui_emu.py")): sys.path.insert(0, q)
import numpy as np
from PIL import Image
from ui_emu import *
from pvr import pvr_twiddle, pack, kmeans, from_vq
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ja_own
up_ = lambda n, i: art(n)[i][::-1].astype(float)
def pm(im): f = im.astype(float).copy(); f[..., :3] *= f[..., 3:] / 255; return f
def crop(f, th=8):                            # 乗算済みの絵 -> (絵, x, y)
    ys, xs = np.nonzero(f[..., 3] > th); return f[ys.min():ys.max()+1, xs.min():xs.max()+1], int(xs.min()), int(ys.min())
def bake(S):                                  # 元の命令どおりに黒の上へ描く = 乗算済み
    fb = np.zeros((480, 640, 4))
    for s in S:
        if s["i"] >= 0: draw2d(fb, s)
    return np.clip(fb, 0, 1) * 255
def cat(*ps, gap=0):                          # 横に並べる。各部品は (絵, x0, x1) = 元の画素の範囲
    fs = [f[:, a:b] for f, a, b in ps]; h = max(f.shape[0] for f in fs); o = np.zeros((h, sum(f.shape[1] for f in fs) + gap * (len(fs) - 1), 4)); x = 0
    for f in fs: o[:f.shape[0], x:x+f.shape[1]] = f; x += f.shape[1] + gap
    return o
PIC = {"menu": [], "hud": [], "card": [], "load": []}; INDEX = {}      # 組 -> [(名前, 絵, dx, dy)]
def add(s, nm, f, base=(0, 0), keep=False, th=8):
    if keep: x = y = 0
    else: f, x, y = crop(f, th)
    k = f.round().astype(np.uint8).tobytes(), f.shape
    for n, g, dx, dy in PIC[s]:
        if (g.round().astype(np.uint8).tobytes(), g.shape) == k and (dx, dy) == (x - base[0], y - base[1]): INDEX[nm] = n; return n
    PIC[s].append((nm, f, x - base[0], y - base[1])); INDEX[nm] = nm; return nm
u = lambda a: L4(a); cs = lambda a: bytes(mem[a:a+220]).split(b"\0")[0].decode("latin1") if a else ""
def vq44(im):
    h, w = im.shape[:2]; X = im.reshape(h//2, 2, w//2, 2, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16); C, l = kmeans(X.round(), 256, 30)
    q = pack(np.clip(C.round(), 0, 255).reshape(256, 2, 2, 4), 4444); cb = np.stack([q[:, 0, 0], q[:, 1, 0], q[:, 0, 1], q[:, 1, 1]], 1).astype("<u2"); ix = np.zeros(h*w//4, np.uint8); ix[pvr_twiddle(w//2, h//2).ravel()] = l; return cb.tobytes() + ix.tobytes()
def atlas(items, W, Hs):                      # 高さ順に棚へ並べる。偶数の位置 (VQ の2x2に合わせる)
    T = []; L = sorted(items, key=lambda q: (-((q[1].shape[0] + 1) & ~1), -q[1].shape[1]))
    while L:
        shelves = []; y = 0; put_ = []; rest = []; H = Hs[min(len(T), len(Hs) - 1)]
        for it in L:
            h, w = (it[1].shape[0] + 1) & ~1, (it[1].shape[1] + 1) & ~1; s = next((s for s in shelves if s[2] >= h and s[1] + w <= W), None)
            if not s:
                if y + h > H: rest.append(it); continue
                s = [y, 0, h]; shelves.append(s); y += h
            put_.append((it, s[1], s[0])); s[1] += w
        assert put_; V = np.zeros((H, W, 4))
        for (nm, f, dx, dy), x, yy in put_: V[yy:yy+f.shape[0], x:x+f.shape[1]] = f
        T.append((V, put_, y)); L = rest
    return T
def outline(f):                                 # 乗算済みの絵に1画素の黒い縁
    a = f[..., 3]; b = np.zeros_like(a)
    for dy in (-1, 0, 1):
        for dx in (-1, 0, 1): b = np.maximum(b, np.roll(np.roll(a, dy, 0), dx, 1))
    o = f.copy(); o[..., 3] = a + b * (255 - a) / 255; return o
CARD_H = 18                                    # 1行の高さ。上端をそろえたまま持つので、並べても文字の下がそろう
CARD = [                                      # replay_menu.c の英文 (書式) -> 並べる物。"P番号:左:右" = 元の絵 pfont の一部、"@名前" = ja_own.py、ほかはそのまま (書体 4)。% の順は英文と同じ
    ("NO MEMORY CARD", ["@NOCARD"]), ("< MEMORY CARD %s >   FREE %d", ["< ", "@CARD", " %s >   ", "P47", " %d"]), ("< MEMORY CARD %s >", ["< ", "@CARD", " %s >"]),
    ("SAVE THE LAST DRIVE", ["P26:0:146"]), ("NEWER VERSION", ["@TAGNEW"]), ("DAMAGED", ["@TAGBAD"]), ("PLAY", ["P36:88:189"]), ("ERASE", ["P37:88:217"]), ("KEEP IT", ["P44"]), ("ERASE IT", ["P43"]), ("ERASE THIS REPLAY?", ["P35"]),
    ("LAST DRIVE %s   ROOM FOR %d BLOCKS", ["P26:0:73", " %s   ", "@ROOM", " %d"]), ("BEST", ["@BEST"]), ("SMALL", ["@SMALL"]), ("SMALL, NO OTHER CARS", ["@TINY"]), ("%s   NO ROOM", ["%s   ", "@NOROOM"]),
    ("%s   %s%s   %s%d BLOCKS", ["%s   %s%s   %s%d", "P48"]), ("ALL ", ["@ALL", " "]), ("LAST ABOUT ", ["@LASTABOUT", " "]), ("LAST ", ["@LAST", " "]), ("ABOUT ", ["@ABOUT", " "]),
    ("MAKING THE FILE SMALLER", ["@PACK"]), ("READING THE MEMORY CARD", ["P13:15:999"]), ("SAVING", ["P9:15:96"]), ("LOADING", ["P13:15:999"]), ("ERASING", ["P37:159:189", "P9:45:96"]), ("%s   MEMORY CARD %s", ["%s   ", "@CARD", " %s"]),
    ("EXIT", ["P29"]), ("BACK", ["P29:73:999"]), ("PRESS THE A BUTTON", ["P11"]),
    ("THERE IS NO MEMORY CARD.", ["@NOCARD"]), ("THE MEMORY CARD WAS REMOVED.", ["@REMOVED"]), ("THE MEMORY CARD IS NOT FORMATTED.", ["@FORMAT"]), ("NOT ENOUGH FREE BLOCKS.", ["P21"]), ("THE MEMORY CARD WAS CHANGED.", ["@CHANGED"]),
    ("THE REPLAY IS NOT THERE ANY MORE.", ["@GONE"]), ("THIS REPLAY IS DAMAGED.", ["@BROKEN"]), ("THIS REPLAY WAS MADE BY A NEWER VERSION.", ["@NEWER"]), ("STOPPED. NOTHING WAS CHANGED.", ["@CANCEL"]), ("NOT ENOUGH MEMORY.", ["@MEM"]), ("UNABLE TO USE THE MEMORY CARD.", ["@NOUSE"]),
    ("%s, %d BLOCKS ON MEMORY CARD %s", ["%s   %d", "P48", "   ", "@CARD", " %s"]), ("THE REPLAY HAS BEEN SAVED.", ["@SAVED"]), ("THE REPLAY WAS NOT SAVED.", ["P19:0:53", "P10"]), ("THE REPLAY HAS BEEN ERASED.", ["@ERASED"]), ("PLEASE ERASE IT WITH THE FILE MANAGER OF THE CONSOLE.", ["@FILER"]),
    ("AND %d MORE", ["@MORE", " %d", "@HON"]), ("PLEASE WAIT.", ["@WAIT"]), ("STOPPING...", ["@STOPPING"]), ("B: STOP", ["@STOP"]), ("DO NOT REMOVE THE CARD OR TURN THE POWER OFF.", ["@KEEPIN"]),
]
NOTE = [("CONTROLLER REMOVED", "P25"), ("NO DISC", "@NODISC"), ("THIS IS ANOTHER DISC", "@OTHER"), ("DISC READ ERROR", "P23"), ("DEMONSTRATION", "@N_DEMO"), ("LOADING", "@N_LOADING"), ("X: VIEW CHECK", "@N_VIEW")]      # viewer.c の note_text。英文の始まりで引く
def stencil(sp, H_):                           # 白い所の濃さ 0..255。元の絵の黒い縁は落とす
    if sp[0] == "@": m = OWNPIC[sp[1:]]
    else:
        n, *c = sp[1:].split(":"); im = up_("pfont", int(n)); m = im[..., :3].mean(2) * im[..., 3] / 255; low = np.nonzero(m[:20].max(1) > 90)[0].max() - (14 if n == "48" else 15)
        if low > 0: m = np.concatenate([m[low:], m[:low] * 0])      # 文字の下を ja_own.png とそろえる
        if c: m = m[:, int(c[0]):int(c[1])]
    m = m[:H_]; m = np.pad(m, ((0, H_ - m.shape[0]), (0, 0))); xs = np.nonzero(m.max(0) > 40)[0]; return m[:, xs.min():xs.max() + 2]
OWNPIC = ja_own.load()
# 元に日本語が無い独自の文のうち、文字の絵として持つ物 (ja.c の ja_text)。名前は ja_own.py と同じ。黒い縁を付けて元の絵に合わせる。PLAIN は縁なし = 黒で塗って、紙の上の英語の値に合わせる
OWN_MENU = ["S_NOCARD", "S_WAIT", "S_HERE", "S_ANOTHER", "S_NONE", "S_NEWER", "S_OVER", "S_LOAD", "S_LOSE", "S_REPLACE", "S_AUTO", "S_AUTOOFF", "S_SAVED", "S_LOADED", "O_ALL", "O_RULES", "X_TAXI", "X_BIKE", "X_BABY", "X_HORSE"]; OWN_HUD = ["R_KEYS", "R_TAPE"]; PLAIN = ("O_ALL", "O_RULES")
def own(nm, low):                              # -> (絵, 元の絵の中での上端)
    m = np.pad(stencil("@" + nm, CARD_H), 1); f = np.repeat(m[..., None], 4, 2); return (f if nm in PLAIN else outline(f)), low - 1
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("out"); ap.add_argument("--png"); A = ap.parse_args(); os.makedirs(A.out, exist_ok=True); start(); mem[0x2ba39c] = 5; mem[0x2168cb] = 0
    draw = lambda f, *a, ecx: (st.clear(), flush(), call(f, *a, ecx=ecx), flush()[0])[3]
    # ---- 下の案内 0x60690。5種類。帯の部分も絵に入っているので、同じ位置に重ねる
    bars = []
    for k in (0, 1, 2, 3, 8, 16): S = draw(0x60690, k, ecx=0x8c0000); add("menu", f"HELP{k}", bake([s for s in S if s["mgr"] == "text"])); bars.append((k, L4(0x1cc2d0 + 24*k)))
    # ---- クレイジーX の RULE と ADVICE 0x5f710。引数は配置の番号なので、画面の番号へ直す
    order = [0, 1, 2, 3, 4, 5, 12, 13, 14, 15, 16, 22, 24, 23, 17, 18, 19, 20, 21, 6, 7, 8, 9, 10, 11]; T = 0x8c0000; RL = {}; AD = {}; A2 = {}
    for p, i in enumerate(order):
        for typ in (0, 1):
            for adv in (0, 1):
                mem[0x2168cb] = typ; mem[T:T+0x100] = bytes(0x100); mem[T+0x2d] = adv; S = draw(0x5f710, p, ecx=T); body = [s for s in S if s["y"] >= 310]; head = [s for s in S if s["y"] < 310]
                if adv: RL[i] = add("menu", f"RULE{i}", bake(body))
                else:
                    AD[i] = add("menu", f"ADV{i}", bake([s for s in body if s["y"] < 350])); (A2 if typ else {}).setdefault(i, None)
                    n = add("menu", f"HOW{i}_{typ}", bake([s for s in body if s["y"] >= 350])); A2.setdefault((i, typ), n)
                if p == 0 and typ == 0: add("menu", ("H_ADVICE", "H_RULE")[adv], bake([s for s in head if s["mgr"] == "font"]))
                if p == 0 and typ == 0 and adv: add("menu", "Y_JA", outline(bake([s for s in head if s["mgr"] == "text"])))      # 元の絵は縁が無い (暗い板の上)。移植版は明るい紙の上なので黒い縁を付ける
    # ---- 文。元の文の並べ方 (0x87a90: 絵40の切り出し + 絵9..14) に合わせる
    P = lambda i: pm(up_("pfont", i)); game = (P(40), 0, 0x2e); full = lambda i: (P(i), 0, P(i).shape[1])
    f9 = P(9)
    add("menu", "LOADING", cat(game, full(13))); add("menu", "FREE", P(47))        # SAVE & LOAD の画面
    # ---- 読み込み中の助言 0x5e150。日本語は pfont 45、46、英語は書体 15 (0x1bf7e8 の 0 番目と 2 番目)。どちらも 1.25 倍
    for l, nm in ((5, "HINTJ"), (0, "HINTE")):
        mem[0x2ba39c] = l; S = draw(0x5e150, 0, ecx=0x21cc84)
        for k in (0, 1): add("load", f"{nm}{k}", bake([s for s in S if (s["y"] >= 240) == k]))
    mem[0x2ba39c] = 5
    add("menu", "SAVING", cat(game, (f9, 0, CUT9[0]), (f9, CUT9[1], f9.shape[1])))
    add("menu", "SAVEFAIL", cat(game, full(10))); add("menu", "LOADFAIL", cat(game, full(14)))
    for nm, i in (("NOSAVE", 12), ("FULL", 20), ("DAMAGED", 16), ("CANSAVE", 26), ("SAVERUN", 27), ("WATCHRUN", 28), ("TOMENU", 29), ("DELSAVE", 34), ("DELETEQ", 35), ("WATCH", 36), ("DELETE", 37), ("TOMENUQ", 38), ("YES", 43), ("NO", 44), ("RPFULL", 21), ("RPFAIL", 39)): add("menu", nm, P(i))
    line = up_("pfont", 47); line = line[..., :3].mean(2) * line[..., 3] / 255; line = int(np.nonzero(line[:20].max(1) > 90)[0].max()) - 15      # stencil() と同じ、文字の下のそろえ方
    for s, L in (("menu", OWN_MENU), ("hud", OWN_HUD)):
        for nm in L:
            f, y = own(nm, line)
            if s == "hud": f[int(np.nonzero(f[..., 3].max(1) > 8)[0][0]) + 16:] = 0      # 2文を32行に入れる (落ちるのは縁の下端だけ)。街の中のVRAMなので小さく
            add(s, nm, f, base=(0, -y))
    mem[0x2168cb] = 0; g = lambda i: pm(up_("gmcSprites", i))        # 警告は元の置き場所からの差で持つ
    for nm, i in (("W_PICKUP", 20), ("W_WRONG", 22), ("W_EXIT", 18), ("W_BRAKE", 24)): f = g(i); a = f[:60, :, 3].sum(1); y = int(np.convolve(a, np.ones(32), "valid").argmax()); f[:y] = 0; f[y+32:] = 0; add("hud", nm, f, th=40)      # 32行 (影の1〜2行は切る): 512x64 に入れる
    # ---- リプレイの保存の画面 (メニューの間だけ)
    ids = {}; card = []
    for en, parts in CARD:
        o = ""
        for q in parts:
            if q[0] == "@" or re.match(r"P\d", q):
                if q not in ids: ids[q] = len(ids); m = stencil(q, CARD_H); PIC["card"].append((f"K{ids[q]}", np.repeat(m[..., None], 4, 2), 0, 0))
                o += "\\%03o" % (128 + ids[q])
            else: o += q
        card.append((en, o))
    assert len(ids) <= 127
    # ---- 書き出し
    H = ["/* build/work_small の convert_ja.py が作る。手で直さない。ja.c 用 */", "typedef struct { uint8_t set, tex; uint16_t x, y, w, h; int16_t dx, dy; } ja_pic_t;"]; N = {}; rows = []; files = {}
    for si, (s, W, Hs) in enumerate((("menu", 1024, (256, 128)), ("hud", 512, (64,)), ("card", 1024, (256,)), ("load", 1024, (64,)))):
        mine = OWN_MENU + OWN_HUD; L = atlas([p for p in PIC[s] if p[0] not in mine], W, Hs); L += atlas([p for p in PIC[s] if p[0] in mine], W, (128,)) if s in ("menu", "hud") else []; tex = []      # 独自の文は別の絵にまとめる: 元の文の絵を変えない (VQ)
        print(s, [(n, f.shape[:2], dx, dy) for n, f, dx, dy in PIC[s]] if s == "hud" else "")
        for t, (V, ps, used) in enumerate(L):
            hh = V.shape[0]
            while hh // 2 >= used and hh > 8: hh //= 2
            V = V[:hh]; b = vq44(V); tex.append((W, hh, b)); v = from_vq(b, W, hh, 4444).astype(float); print(f"{s} {t}: {W}x{hh}, used rows {used}, {len(ps)} pictures, {len(b)} bytes, rms error {np.sqrt(((v - V) ** 2).mean()):.1f}")
            if A.png: os.makedirs(A.png, exist_ok=True); bg = np.array([60, 90, 140.]); Image.fromarray(np.clip(np.concatenate([V[..., :3] + bg * (1 - V[..., 3:] / 255), v[..., :3] + bg * (1 - v[..., 3:] / 255)]), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"ja_{s}{t}.png"))
            for (nm, f, dx, dy), x, y in ps: N[nm] = len(rows); rows.append((si, t, x, y, f.shape[1], f.shape[0], dx, dy))
        files[s] = tex
    H.append("enum { " + ", ".join(f"J_{n}" for n in N) + ", J_COUNT };"); H.append("static const ja_pic_t JPIC[J_COUNT] = {\n" + "\n".join("    " + " ".join("{%d,%d,%d,%d,%d,%d,%d,%d}," % r for r in rows[i:i+6]) for i in range(0, len(rows), 6)) + "\n};")
    J = lambda n: "J_" + INDEX[n]; H.append("static const struct { uint8_t kind, tiles; uint16_t pic; } JHELP[%d] = { %s };" % (len(bars), ", ".join("{ %d, %d, %s }" % (k, n, J(f"HELP{k}")) for k, n in bars)))
    q = lambda t: '"' + t.replace("  ", " ").replace(" \n", "\n").replace("\n", "\\n").replace('"', '\\"') + '"'; e = lambda t, i: cs(u(u(t) + 4*i))
    H.append("/* クレイジーX 25 ステージ (1-A..1-L, 2-A..2-J, 3-A, 3-B, S-S)。日本語の絵と英文 (0x1BF188, 0x1BF3A0, 0x1BF5A8, 0x1BF7AC) */\nstatic const struct { uint16_t rule, advice, how[2]; const char *e_rule, *e_advice, *e_how; } JSTAGE[25] = {")
    for i in range(25): H.append("    { %s, %s, { %s, %s }, %s, %s, %s }," % (J(RL[i]), J(AD[i]), J(A2[(i, 0)]), J(A2[(i, 1)]), q(e(0x1bf38c, i) or e(0x1bf38c, 23 if i == 24 else 10)), q(e(0x1bf7e8, i)), q(e(0x1bf7fc, i))))
    H.append("};\nstatic const char *const JHOW_B[3] = { " + ", ".join(q(e(0x1bf810, i)) for i in range(3)) + " };       /* 操作の型 B */")
    H.append("/* リプレイの保存の画面 (replay_menu.c)。0x80 以上の字 = 絵 J_K0 からの番号 */\nstatic const struct { const char *en, *ja; } JCARD[%d] = {\n" % len(card) + "\n".join('    { "%s", "%s" },' % c for c in card) + "\n};\nstatic const uint16_t JCARDPIC[%d] = { %s };" % (len(ids), ", ".join(f"J_K{i}" for i in range(len(ids)))))
    H.append("/* 下の1行の知らせ (viewer.c の note_text)。18行、1画素2ビット、左が下位 */")
    for k, (en, q) in enumerate(NOTE):
        m = stencil(q, CARD_H); w = m.shape[1] + 3 & ~3; m = np.pad(m, ((0, 0), (0, w - m.shape[1]))); v = (m / 85).round().astype(int).reshape(-1, 4); assert w <= 512, (en, w); b = v[:, 0] | v[:, 1] << 2 | v[:, 2] << 4 | v[:, 3] << 6
        H.append(f"static const uint8_t JNOTE{k}[{len(b)}] = {{ " + ",".join(map(str, b)) + " };"); NOTE[k] = (en, w)
    H.append("#define JNOTE_H %d\nstatic const struct { const char *en; const uint8_t *bits; int w; } JNOTE[%d] = { %s };" % (CARD_H, len(NOTE), ", ".join('{ "%s", JNOTE%d, %d }' % (en, k, w) for k, (en, w) in enumerate(NOTE))))
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff; H.insert(1, f"#define JA_DATA_ID 0x{ID:08x}u\n#define JA_TEX {max(len(t) for t in files.values())}")
    m = stencil("@KEEPIN", CARD_H); w = m.shape[1] + 3 & ~3; m = np.pad(m, ((0, 0), (0, w - m.shape[1]))); v = (m / 85).round().astype(int).reshape(-1, 4); b = v[:, 0] | v[:, 1] << 2 | v[:, 2] << 4 | v[:, 3] << 6      # 走行中のセーブの知らせ。番号 (ID) を決めた後に足すので、pak は前の物のまま使える
    H.append(f"static const struct {{ const char *en; int w; uint8_t bits[{len(b)}]; }} JNOTE_SAVE = {{ \"SAVING. DO NOT REMOVE\", {w}, {{ " + ",".join(map(str, b)) + " } };")
    open(os.path.join(A.out, "ja_data.h"), "w", newline="\n", encoding="utf-8").write("\n".join(H) + "\n")
    for s, tex in files.items():
        head = b""; body = b""; off = 32 + 32 * len(tex)
        for w, h, b in tex: b += bytes(-len(b) % 32); head += struct.pack("<8I", 1 << 30 | 2 << 27, w, h, off + len(body), len(b), 0, 0, 0); body += b
        d = struct.pack("<4s7I", b"CTUI", 1, len(tex), 0, ID, off, off + len(body), len(body)) + head + body; open(os.path.join(A.out, f"ja_{s}.pak"), "wb").write(d); print(f"ja_{s}.pak {len(d)} bytes, VRAM {len(body)}")
CUT9 = (98, 135)                               # 「…保存中です。」と「本体の電源を…」の間の Xbox を除く
if __name__ == "__main__": main()
