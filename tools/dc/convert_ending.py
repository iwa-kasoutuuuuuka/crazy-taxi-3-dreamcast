"""試合の後の画面の素材: 開放の通知 4 種、スタッフ名と献辞、クレイジーXの CLEARED / FAILED / NEW RECORD。説明: docs/ENDING.md
usage: convert_ending.py [--out DIR] [--png DIR]      既定の出力先 build/work_end/out
出力: note0..3.pak (通知 1 つに 1 つ)、roll.pak (書体 5 と社名の絵)、stage.pak (クレイジーX)、say.vox (案内の声)、note0..3.snd (通知の効果音)、
      src/dc/ending_data.h (元のコードを動かして記録した通知の動き、スタッフ名の表、文字の位置)
pak は convert_ui.py と同じ CTUI。全部 VQ (4444 乗算済み / 565) なので色表を使わず、ほかの pak と一緒に載せられる。"""
import os, sys, struct, zlib, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_ui import *
import convert_ui as C
m = lambda i: upright("mSprites", i); g = lambda i: upright("gSprites", i); mini = lambda i: upright("minigmSprites", i)
PK = ["note0", "note1", "note2", "note3", "roll", "stage"]
# ---- 通知: 0x2BEC0(種類) を 1 コマずつ動かして、画面に出た物を全部記録する
snd = []
def h_snd(a): snd.append(a(1)); return 8
def h_vo(a): snd.append(a(1)); r[0] = 0x8c0000; return 0
def h_playing(a): S4(a(2), 1); r[0] = 0; return 8
NF = 420                                      # 声が続いていることにして、動きが止まるまで
def notice(kind):
    hooks.update({0x11090: h_snd, 0x82330: h_vo, 0x106468: h_playing}); start(); o = 0x2c27f0; mem[0x8c0000:0x8c0040] = bytes(64); S4(0x8c0000, 1); st.clear(); call(0x2a940, ecx=o); SF(o + 0x54, 1.0); F = []; E = []; MUL = set()
    for f in range(NF):
        st.clear(); flush(); snd.clear(); call(0x2bec0, kind, ecx=o); S, L = flush(); assert not L and all(s["mgr"] == "menu" and s["col"][0] == 0xffffffff for s in S); E += [(f, k) for k in snd]; MUL |= {s["i"] for s in S if s["blend"][0] and s["blend"][1] == 0x8007}     # 0x8007 = MIN: 白は背景のまま
        F.append([(s["i"], s["x"], s["y"], s["w"], s["h"], sx(s["ang"], 16)) for s in S])
    last = max(f for f in range(1, NF) if F[f] != F[f - 1]); assert last < NF - 100
    # 同じ物が続く間を 1 行にまとめる。奥からの順番は行の順番で決まる: どのコマでも番号の並びが同じになるように、絵の出る順を通しで並べる
    T = []; open_ = {}
    for f in range(NF + 1):
        now = {}
        for z, q in enumerate(F[f] if f < NF else []): now[(z, q)] = open_.pop((z, q), f)
        for (z, q), a in open_.items(): T.append((z, a, f, q))
        open_ = now
    T.sort(key=lambda t: (t[0], t[1])); T = [(a, 0xffff if b >= NF else b, *q) for z, a, b, q in T]
    for f in (0, 20, 40, 60, 100, 150, last, NF - 1): assert [q[2:] for q in T if q[0] <= f < q[1]] == F[f], (kind, f)
    return F, E, T, last, MUL
def vox(dst, ids):                            # speech.vox から抜き出す。形式は docs/AUDIO.md
    A = {}
    for fn in ("speech.vox",):
        b = open(os.path.join(R, "build", "data", "audio", fn), "rb").read(); mg, n, do = struct.unpack_from("<3I", b)
        for i in range(n):
            e = b[32 + 32 * i:64 + 32 * i]; k, o, z = struct.unpack_from("<3I", e)
            if k in ids: A.setdefault(k, (e, b[do + o:do + o + z], b[:32] if fn == "speech.vox" else None))
    miss = [hex(k) for k in ids if k not in A]; assert not miss, miss
    h = next(v[2] for v in A.values() if v[2]); T = b""; D = b""; mx = 0; L = {}
    for k in sorted(A):
        e, d, _ = A[k]; T += struct.pack("<2I", k, len(D)) + e[8:]; D += d + bytes(-len(d) % 32); mx = max(mx, len(d)); n, lp, rate = struct.unpack_from("<3I", e, 12); L[k] = n / (rate & 0xffff)
    d = h[:4] + struct.pack("<4I", len(A), 32 + len(T), len(D), mx) + h[20:32] + T + D; open(dst, "wb").write(d); print(f"{dst}: {len(d)} bytes, {len(A)} sounds"); return L
def bank(dst, ids):                           # menu.snd の一部 (CTSB)
    b = open(os.path.join(R, "build", "data", "audio", "menu.snd"), "rb").read(); mg, n, do = struct.unpack_from("<3I", b); T = b""; D = b""; mx = 0
    E = {struct.unpack_from("<I", b, 32 + 32 * i)[0]: b[32 + 32 * i:64 + 32 * i] for i in range(n)}
    for k in sorted(ids): e = E[k]; o, z = struct.unpack_from("<2I", e, 4); T += struct.pack("<2I", k, len(D)) + e[8:]; D += b[do + o:do + o + z] + bytes(-z % 32); mx = max(mx, z)
    d = b[:4] + struct.pack("<4I", len(ids), 32 + len(T), len(D), mx) + b[20:32] + T + D; open(dst, "wb").write(d); print(f"{dst}: {len(d)} bytes, {len(ids)} sounds")
def text(a): return bytes(mem[a:a + 200]).split(b"\0")[0].decode("latin1")
def cstr(s): return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--png"); ap.add_argument("--out", default=os.path.join(R, "build", "work_end", "out")); A = ap.parse_args(); os.makedirs(A.out, exist_ok=True); C.OUT = A.out; H = C.H
    for i, k in enumerate(PK): SETS.append(k); FIRST4[k] = 0; LAST4[k] = -1
    start(); P = [Set(k) for k in PK]; pm = lambda im: premul(im).round().astype(np.uint8)
    say = set(range(0x1010092, 0x101009b)) | {0x1010000 + k for k in (0x44, 0x45, 0x46, 0x47, 0x48, 0x49, 0x4a, 0x4d, 0x55, 0x59, 0x5a, 0x6f, 0x8b, 0x8c)}; rows = []; NT = []; ev = []; mode = {}
    for k in range(4):
        F, E, T, last, MUL = notice(k); use = sorted({t[2] for t in T}); n0 = len(rows); e0 = len(ev)
        for i in use: im = m(i); solid = im[..., 3].min() > 250; P[k].vq(f"N{k}_{i}", im if solid else pm(im), 565 if solid else 4444); mode[SPR[-1][0]] = 2 if i in MUL else 0 if solid else 1; assert solid or i not in MUL
        rows += ["{%d,%d,%d,%d,%d,%d,%d,E_N%d_%d}" % (a, b, x, y, w, h, an, k, i) for a, b, i, x, y, w, h, an in T]; ev += ["{%d,0x%x}" % q for q in E]; bank(os.path.join(A.out, f"note{k}.snd"), {s for _, s in E if s >> 24 != 1})
        voice = next(q for q in E if q[1] >> 24 == 1); NT.append([n0, len(rows), e0, len(ev), last, voice]); print(f"  notice {k}: sprites {use}, {len(rows) - n0} rows, still from frame {last}, voice at {voice[0]}")
    L = vox(os.path.join(A.out, "say.vox"), say); b = open(os.path.join(R, "build", "data", "audio", "x0101005b.str"), "rb").read(16); L[0x101005b] = struct.unpack_from("<I", b, 12)[0] * 4096 / struct.unpack_from("<I", b, 4)[0]
    # ---- スタッフ名 0x190D68
    S = []; a = 0x190d68
    while sx(L4(a), 32) != -1: t, p = L4(a), L4(a + 4); S.append((t, text(p) if p and t not in (0, 10, 20) else "")); a += 8
    ded = [text(p) for p in (0x192ae8, 0x192ab4, 0x192a98)]; used = "".join(sorted(set("".join(s for _, s in S) + "".join(ded)) - {" "})); print(f"  staff roll: {len(S)} lines, letters {used}")
    def one(k, W, Hh, items):                 # 1 枚の VQ に絵を並べる
        M = np.zeros((Hh, W, 4), np.uint8); q = []; x = y = rowh = 0
        for nm, im in items:
            h, w = im.shape[:2]
            if x + w > W: x = 0; y += rowh + 2; rowh = 0
            assert y + h <= Hh, (k, nm); M[y:y+h, x:x+w] = im; q.append((nm, x, y, w, h)); x += w + 2; rowh = max(rowh, h)
        P[PK.index(k)].vq(k, M, 4444, q); print(f"  {k}: {W}x{Hh}, used rows {y + rowh}")
    f5 = fontblock(5, 510, used); one("roll", 512, 128, [("RFONT", pm(f5[1][0]))])
    off = {}; it = []
    for nm, i in (("HITMAKER", 1), ("SEGA", 2)): im, x, y = crop(g(i)); it.append((nm, pm(im))); off[nm] = (x, y)
    one("roll", 256, 128, it)
    RF = FONT[5]; CX = "YOUR RECORDRANKINGRECORDCABBIE0123456789'\".,mpts COMBO?/-+:" + "Tryagin?YESNO" + "target 400myour leapyour distancetarget 8ptsGet FireRing(s)remaining customer(s)Hit(s)balloon(s)UFO(s)pin(s)sector time" + "".join(text(L4(0x1bebbc + 4*i)) for i in range(25) if 0x10000 < L4(0x1bebbc + 4*i) < 0x300000)
    it = []
    for nm, i in (("CLEARED", 0), ("FAILED", 1), ("NEWREC", 2)): im, x, y = crop(mini(i)); it.append((nm, pm(im))); off[nm] = (x, y); print("  sign", nm, mini(i).shape, x, y, im.shape)
    it += [(nm, pm(mini(i))) for i, nm in ((4, "STRIKE1"), (5, "STRIKE2"), (3, "GUEST"), (6, "PIN"))]      # 走行中の右上 (end_goal_draw): 客の印、倒したピンの図
    one("stage", 512, 256, it)
    f5 = fontblock(5, 510, "".join(sorted(set(CX) - {" "}))); f1 = fontblock(1, 511, "0123456789'\".mptsA/"); f9 = fontblock(9, 255, "".join(sorted(set("PAUSETryagin?YESNO") - {" "})))
    one("stage", 512, 256, [("SFONT5", pm(f5[1][0])), ("SFONT1", pm(f1[1][0])), ("SFONT9", pm(f9[1][0])), ("FR_END", pm(upright("pfont", 49))), ("FR_MID", pm(upright("pfont", 50)))]); FONT["S5"] = FONT[5]
    # ---- 表
    H.append("enum { " + ", ".join(f"E_{q[0]}" for q in SPR) + ", E_COUNT };"); ctab("e_spr_t", "ESPR[E_COUNT]", ["{%d,%d,%d,%d,%d,%d,%d}" % (q[1] - 6, *q[2:7], mode.get(q[0], 1)) for q in SPR], 8)
    fd = lambda s, F: "{%s,%d,%d,{%s}}" % (s, F[0], F[1], ",".join("{%d,%d,%d,%d}" % F[2].get(c, (0, 0, 0, F[1])) for c in CH)); H.append("enum { EF_ROLL, EF_5, EF_1, EF_9, EF_COUNT };"); ctab("e_font_t", "EFNT[EF_COUNT]", [fd("E_RFONT", RF), fd("E_SFONT5", FONT["S5"]), fd("E_SFONT1", FONT[1]), fd("E_SFONT9", FONT[9])], 1)
    H.append("enum { " + ", ".join(f"X_{k} = {v[0]}, Y_{k} = {v[1]}" for k, v in off.items()) + " };")
    H.append("enum { SLIDE_FRAME = %d, SLIDE_TEXT = %d };" % tuple(struct.unpack("<f", bytes(mem[a:a+4]))[0] for a in (0x12a730, 0x1a2640))); H.append("#define ASK_TOP 0x%08xu\n#define ASK_BOTTOM 0x%08xu" % (0xff000000 | L4(0x1ce27c), 0xff000000 | L4(0x1ce284)))
    H.append("/* 通知: 見えているコマ [from,to)、場所と大きさ、向き (65536 = 1 周、左上の角を中心に時計回り) */"); ctab("e_row_t", f"ROWS[{len(rows)}]", rows, 5); ctab("e_ev_t", f"EVENTS[{len(ev)}]", ev, 8)
    H.append("/* 行の範囲、音の範囲、動きが終わるコマ、画面が終わるコマ (声の長さから) */"); ctab("e_note_t", "NOTES[4]", ["{%d,%d,%d,%d,%d,%d}" % (*q[:5], max(q[4], q[5][0] + int(L[q[5][1]] * 60 + .5))) for q in NT], 1)
    ctab("e_line_t", f"STAFF[{len(S)}]", ["{%d,%s}" % (t, cstr(s)) for t, s in S], 3); ctab("char *const", "DEDICATION[3]", [cstr(s) for s in ded], 1)
    ends = struct.unpack("<3i", bytes(mem[0x12e280:0x12e28c])); H.append("static const uint16_t END_FRAME[3] = { %d, %d, %d };" % ends)
    vs = []
    for c in range(3):
        p = L4(0x1beb00 + 4*c); q = [struct.unpack("<3i", bytes(mem[p+12*i:p+12*i+12])) for i in range(8)]; q = [x for x in q if x[1] == 6]; vs.append((q[0][0], q[0][2])); print("  ending voice", c, q[0][0], hex(q[0][2]))
    ctab("e_ev_t", "END_VOICE[3]", ["{%d,0x%x}" % v for v in vs])
    ID = zlib.crc32("".join(H).encode()) & 0x7fffffff
    open(os.path.join(R, "src", "dc", "ending_data.h"), "w", newline="\n", encoding="utf-8").write(f"/* tools/dc/convert_ending.py が default.xbe から作る。手で直さない。ending.c 用 */\n#define END_DATA_ID 0x{ID:08x}u\ntypedef struct {{ uint8_t set, tex; uint16_t x, y, w, h; uint8_t mode; }} e_spr_t;\ntypedef struct {{ uint16_t x, y; uint8_t w, adv; }} e_glyph_t;\ntypedef struct {{ uint8_t spr, h, space; e_glyph_t g[94]; }} e_font_t;\ntypedef struct {{ uint16_t from, to; int16_t x, y, w, h, ang; uint16_t spr; }} e_row_t;\ntypedef struct {{ uint16_t frame; uint32_t id; }} e_ev_t;\ntypedef struct {{ uint16_t row0, row1, ev0, ev1, still, end; }} e_note_t;\ntypedef struct {{ uint8_t type; const char *text; }} e_line_t;\n" + "\n".join(H) + "\n")
    for q in P:
        q.write(ID)
        if A.png:
            os.makedirs(A.png, exist_ok=True)
            for i, v in enumerate(q.png): b = np.full(v.shape[:2] + (3,), (90, 0, 90), float); a = v[..., 3:] / 255.0; Image.fromarray(np.clip(v[..., :3] + b * (1 - a), 0, 255).astype(np.uint8)).save(os.path.join(A.png, f"{q.name}_{i}.png"))
if __name__ == "__main__": main()
