"""The solid silver letters of HERE, WE, READY, GO (0x52B00), TIME UP (0x54FD0) and GAME OVER (0x53100): objects of bank00.mdl -> src/dc/msg_data.h.  docs/UI.md
They are mirrors: the original looks up one picture of the surroundings (bank00.art 0, CHROME in hud.pak) with the reflection of the line of sight, 0x30000 = NV2A 0x8512 (0xF3E6D), so the
colour of a letter depends on its place and moves with it.  ui.c letters() does that; here are only the places and the normals.  tools/msg_check.py compares.
usage: convert_msg.py"""
import os, sys
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); sys.path.insert(0, os.path.join(R, "tools"))
import numpy as np
import gxmd, gxtx
WORDS = (("HERE", 0x195064, 0x195050, 4), ("WE", 0x195080, 0x195074, 2), ("READY", 0x1950b4, 0x19509c, 5), ("GO", 0x195094, 0x195088, 2), ("TIMEUP", 0x1950e4, 0x1950c8, 6), ("GAMEOVER", 0x195124, 0x1950fc, 9))
def main():
    M = os.path.join(R, "extracted", "Media") if os.path.exists(os.path.join(R, "extracted")) else r"G:\Crazy Taxi 3\extracted\Media"
    from xbe import XBE
    import struct
    x = XBE(os.path.join(M, "..", "default.xbe")); get = lambda f, a, n: struct.unpack_from("<%d%s" % (n, f), x.d, x.off(a))
    vb, ob, _ = gxmd.parse(open(os.path.join(M, "bank00.mdl"), "rb").read())
    let, V, T, W, mp = {}, [], [], [], []
    for w, ids, gaps, n in WORDS:
        g = get("f", gaps, n + 1); half = sum(g[:n]) * .5; at = 0; row = []       # 0x52FB6: half of a gap before and half of one after every letter
        for k, i in enumerate(get("I", ids, n)):
            at += g[k] * .5
            if i == 0xff000000: at += g[k + 1] * .5; continue                      # the gap between GAME and OVER
            if i not in let:
                q = ob[i]["meshes"][0]; v = vb[q["vb"]]; p = gxmd.field(v, "pos"); nr = gxmd.field(v, "nrm").astype(float); seen = {}; v0, t0 = len(V), len(T)
                assert len(ob[i]["meshes"]) == 1 and q["tex"] == [0] and (gxmd.field(v, "col")[np.unique(q["idx"])] == 255).all()
                for t in gxmd.tris(q):
                    c = [(*(int(round(float(a) * 4096)) for a in p[j]), *(int(round(float(a) * 127)) for a in nr[j] / np.linalg.norm(nr[j]))) for j in t]; T.append([seen.setdefault(e, len(seen)) for e in c])
                V += list(seen); assert len(seen) < 256; let[i] = len(let); mp.append((v0, t0, len(T) - t0))
            row.append((let[i], at - half)); at += g[k + 1] * .5
        W.append((w, row))
    ncoin = len(let)                                                         # the coins of tips and pay (0x53540, 0x53820): ring 45, flat ring 50, sign 49; an eighth of their size
    for i in (45, 50, 49):
        q = ob[i]["meshes"][0]; v = vb[q["vb"]]; p = gxmd.field(v, "pos"); nr = gxmd.field(v, "nrm").astype(float); seen = {}; v0, t0 = len(V), len(T)
        for t in gxmd.tris(q):
            c = [(*(min(32767, int(round(float(a) * 512))) for a in p[j]), *(int(round(float(a) * 127)) for a in nr[j] / max(np.linalg.norm(nr[j]), 1e-9))) for j in t]; T.append([seen.setdefault(e, len(seen)) for e in c])
        V += list(seen); let["coin", i] = len(let); mp.append((v0, t0, len(T) - t0))
    for w, row in W: print(w, [(l, round(a, 3)) for l, a in row])
    f = lambda rows, per: "\n".join("    " + " ".join(rows[i:i + per]) for i in range(0, len(rows), per))
    open(os.path.join(R, "src", "dc", "msg_data.h"), "w", encoding="utf-8", newline="\n").write(
        "/* made by tools/dc/convert_msg.py: the letters of the messages. Do not edit. docs/UI.md */\ntypedef struct { int16_t p[3]; int8_t n[3]; } msg_vert_t;     /* 4096 = 1, 127 = 1 */\n"
        "typedef struct { uint16_t vert, tri, tris; } msg_letter_t;\ntypedef struct { uint8_t n, letter[8]; float x[8]; } msg_word_t;\n"
        f"enum {{ MSG_RING = {ncoin}, MSG_FLAT, MSG_SIGN }};      /* the coins: 512 = 1 */\n"
        f"static const msg_letter_t MSG_LETTER[{len(mp)}] = {{ {', '.join('{%d,%d,%d}' % m for m in mp)} }};\n"
        f"static const msg_word_t MSG_WORD[{len(W)}] = {{      /* {', '.join(w for w, _ in W)} */\n" + "\n".join("    { %d, { %s }, { %s } }," % (len(r), ", ".join(str(l) for l, _ in r), ", ".join("%.4ff" % a for _, a in r)) for _, r in W) + "\n};\n"
        f"static const uint8_t MSG_TRI[{len(T)}][3] = {{\n" + f(["{%d,%d,%d}," % tuple(t) for t in T], 16) + "\n};\n"
        f"static const msg_vert_t MSG_VERT[{len(V)}] = {{\n" + f(["{{%d,%d,%d},{%d,%d,%d}}," % v for v in V], 6) + "\n};\n")
    print("letters", len(let), "corners", len(V), "triangles", len(T), "bytes", 10 * len(V) + 3 * len(T))
if __name__ == "__main__": main()
