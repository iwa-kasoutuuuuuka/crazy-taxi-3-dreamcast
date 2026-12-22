"""GXTX/.art/.xgt inventory.  usage: art.py FILE..."""
import sys, struct, collections, os
def entries(d):
    if d[:4] == b"GXTX": return [0]
    n = struct.unpack_from("<I", d)[0]
    return list(struct.unpack_from(f"<{n}I", d, 4))
if __name__ == "__main__":
    tot = collections.Counter()
    for p in sys.argv[1:]:
        d = open(p, "rb").read(); c = collections.Counter(); bad = 0; px = 0
        es = entries(d)
        for o in es:
            if d[o:o + 4] != b"GXTX": bad += 1; continue
            w, h, s, a, f = struct.unpack_from("<HHIHH", d, o + 4)
            c[(f, a, round(s * 8 / (w * h), 1))] += 1; tot[(f, a, round(s * 8 / (w * h), 2))] += 1; px += w * h
        print(os.path.basename(p), len(es), "bad", bad, "Mpx %.2f" % (px / 1e6), dict(c))
    print(tot)
