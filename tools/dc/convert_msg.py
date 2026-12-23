"""The solid silver letters of HERE, WE, READY and GO (0x52B00: objects of bank00.mdl) -> src/dc/msg_data.h.  docs/UI.md
The original colours them with one picture of the surroundings, looked up with the normal in camera space (matrix 0x20C990: u = .5 + .5 nx, v = .5 - .5 ny).  The letters never turn,
so the colour belongs to the corner: no texture is needed.
usage: convert_msg.py"""
import os, sys
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); sys.path.insert(0, os.path.join(R, "tools"))
import numpy as np
import gxmd, gxtx
WORDS = (("HERE", 0x195064, 0x195050, 4), ("WE", 0x195080, 0x195074, 2), ("READY", 0x1950b4, 0x19509c, 5), ("GO", 0x195094, 0x195088, 2))
def main():
    M = os.path.join(R, "extracted", "Media") if os.path.exists(os.path.join(R, "extracted")) else r"G:\Crazy Taxi 3\extracted\Media"
    from xbe import XBE
    import struct
    x = XBE(os.path.join(M, "..", "default.xbe")); get = lambda f, a, n: struct.unpack_from("<%d%s" % (n, f), x.d, x.off(a))
    vb, ob, _ = gxmd.parse(open(os.path.join(M, "bank00.mdl"), "rb").read()); d = open(os.path.join(M, "bank00.art"), "rb").read(); env = gxtx.decode(d, gxtx.offsets(d)[0])[0].astype(float); S = env.shape[0]
    def colour(n):                                              # bilinear, as the texture unit does it
        n = n / np.linalg.norm(n); u, v = (.5 + .5 * n[0]) * S - .5, (.5 - .5 * n[1]) * S - .5; i, j = int(np.floor(u)), int(np.floor(v)); a, b = u - i, v - j; g = lambda i, j: env[min(max(j, 0), S - 1), min(max(i, 0), S - 1), :3]
        return tuple(int(c) for c in ((g(i, j) * (1 - a) + g(i + 1, j) * a) * (1 - b) + (g(i, j + 1) * (1 - a) + g(i + 1, j + 1) * a) * b).round())
    let, V, T, W, mp = {}, [], [], [], []
    for w, ids, gaps, n in WORDS:
        g = get("f", gaps, n + 1); half = sum(g[:n]) * .5; at = 0; row = []       # 0x52FB6: half of a gap before and half of one after every letter
        for k, i in enumerate(get("I", ids, n)):
            at += g[k] * .5
            if i not in let:
                q = ob[i]["meshes"][0]; v = vb[q["vb"]]; p = gxmd.field(v, "pos"); nr = gxmd.field(v, "nrm").astype(float); seen = {}; v0, t0 = len(V), len(T)
                assert len(ob[i]["meshes"]) == 1 and q["tex"] == [0] and (gxmd.field(v, "col")[np.unique(q["idx"])] == 255).all()
                for t in gxmd.tris(q):
                    c = [(*(int(round(float(a) * 4096)) for a in p[j]), *colour(nr[j])) for j in t]; T.append([seen.setdefault(e, len(seen)) for e in c])
                V += list(seen); assert len(seen) < 256; let[i] = len(let); mp.append((v0, t0, len(T) - t0))
            row.append((let[i], at - half)); at += g[k + 1] * .5
        W.append((w, row))
    for w, row in W: print(w, [(l, round(a, 3)) for l, a in row])
    f = lambda rows, per: "\n".join("    " + " ".join(rows[i:i + per]) for i in range(0, len(rows), per))
    open(os.path.join(R, "src", "dc", "msg_data.h"), "w", encoding="utf-8", newline="\n").write(
        "/* made by tools/dc/convert_msg.py: the letters of HERE, WE, READY, GO. Do not edit. docs/UI.md */\ntypedef struct { int16_t p[3]; uint8_t rgb[3]; } msg_vert_t;     /* 4096 = 1 */\n"
        "typedef struct { uint16_t vert, tri, tris; } msg_letter_t;\ntypedef struct { uint8_t n, letter[5]; float x[5]; } msg_word_t;\n"
        f"static const msg_letter_t MSG_LETTER[{len(mp)}] = {{ {', '.join('{%d,%d,%d}' % m for m in mp)} }};\n"
        f"static const msg_word_t MSG_WORD[{len(W)}] = {{      /* {', '.join(w for w, _ in W)} */\n" + "\n".join("    { %d, { %s }, { %s } }," % (len(r), ", ".join(str(l) for l, _ in r), ", ".join("%.4ff" % a for _, a in r)) for _, r in W) + "\n};\n"
        f"static const uint8_t MSG_TRI[{len(T)}][3] = {{\n" + f(["{%d,%d,%d}," % tuple(t) for t in T], 16) + "\n};\n"
        f"static const msg_vert_t MSG_VERT[{len(V)}] = {{\n" + f(["{{%d,%d,%d},{%d,%d,%d}}," % v for v in V], 6) + "\n};\n")
    print("letters", len(let), "corners", len(V), "triangles", len(T), "bytes", 10 * len(V) + 3 * len(T))
if __name__ == "__main__": main()
