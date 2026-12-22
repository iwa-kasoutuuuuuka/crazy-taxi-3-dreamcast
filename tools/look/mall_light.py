"""mall_light.py DISC_PAK WITH_PAK WITHOUT_PAK OUT      see mall_light.sh
file: "CTLT", u16 zone, u16 chunks, then per chunk (most changed first): u16 chunk, u16 vertices in the chunk, u16 entries, u16 entry whose colour changes most;
then all entries, 8 bytes: u16 vertex, r g b with the zone (= the colour in the pack), r g b without it"""
import struct, sys, numpy as np
V = np.dtype([("p", "<i2", 3), ("cmd", "<u2"), ("uv", "<i2", 2), ("c", "u1", 4)])           # c = b g r a
def pack(name):
    b = open(name, "rb").read(); n, o = struct.unpack_from("<2I", b, 16); out = []
    for i in range(n):
        at, size = struct.unpack_from("<2I", b, o + 64 * i + 32); c = b[at:at + size]
        m = sum(struct.unpack_from("<3H", c, 6)); co, vo, _, nv, _ = struct.unpack_from("<5I", c, 12)
        v = np.frombuffer(c, V, nv, vo); f = [struct.unpack_from("<I", c, 32 + 32 * k + 16)[0] for k in range(m)] + [nv]; out.append((v, f))
    return out
S, A, B = map(pack, sys.argv[1:4]); chunks = []; far = unsure = 0
for i, (s, a, b) in enumerate(zip(S, A, B)):
    if len(a[0]) == len(b[0]) and a[0].tobytes() == b[0].tobytes(): continue
    if s[0].tobytes() != a[0].tobytes() or s[1] != a[1] or len(a[1]) != len(b[1]): sys.exit(f"chunk {i}: the pack of the disc has other vertices")
    e = []
    for k in range(len(a[1]) - 1):                    # mesh by mesh; strips may differ where equal vertices became unequal
        va, vb = a[0][a[1][k]:a[1][k + 1]], b[0][b[1][k]:b[1][k + 1]]; at = [{}, {}]; same = len(va) == len(vb) and (va["p"] == vb["p"]).all() and (va["uv"] == vb["uv"]).all()
        for t, v in zip(at, (va, vb)):                # colours that occur at a point, dark to bright
            for x in v: t.setdefault((x["p"].tobytes(), x["uv"].tobytes()), set()).add(tuple(x["c"].tolist()))
            for q in t: t[q] = sorted(t[q], key=sum)
        for j, x in enumerate(va):
            c = x["c"].astype(int); q = x["p"].tobytes(), x["uv"].tobytes(); f, g = at[0][q], at[1][q]
            if same: d = vb[j]["c"].astype(int)
            elif len(f) == len(g): d = np.array(g[f.index(tuple(c))])          # the same order without the zone: the light only gets weaker
            else: d = np.rint(np.mean(g, 0)).astype(int) if len(f) == 1 else np.array(g[round(f.index(tuple(c)) * (len(g) - 1) / (len(f) - 1))]); e_ = int(np.abs(np.array(g) - d).max()); unsure += 1; far = max(far, e_)
            assert d[3] == c[3]
            if (d != c).any(): e.append((a[1][k] + j, *c[2::-1], *d[2::-1]))
    chunks.append((i, len(a[0]), e, int(np.argmax([sum(abs(x[1 + q] - x[4 + q]) for q in range(3)) for x in e]))))
chunks.sort(key=lambda x: -len(x[2]))
o = struct.pack("<4s2H", b"CTLT", 14, len(chunks)) + b"".join(struct.pack("<4H", i, n, len(e), t) for i, n, e, t in chunks) + b"".join(struct.pack("<H6B", *x) for _, _, e, _ in chunks for x in e)
open(sys.argv[4], "wb").write(o); print("chunks", [(i, len(e)) for i, _, e, _ in chunks], len(o), "bytes; colour not certain at", unsure, "vertices, by at most", far)
