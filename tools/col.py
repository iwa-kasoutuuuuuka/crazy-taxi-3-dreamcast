"""COL_*.bin parser + validation. Relocation logic from default.xbe 0x29EA0. usage: col.py FILE..."""
import sys, struct, collections, os
def parse(d):
    tab, nx, nz, _ = struct.unpack_from("<4I", d); cells = []; quads = set()
    for i in range(nx * nz):
        p, = struct.unpack_from("<I", d, tab + i * 4)
        if p == 0xFFFFFFFF: cells.append(None); continue
        h = struct.unpack_from("<iiHH", d, p); q = struct.unpack_from(f"<{h[3]}I", d, p + 12); cells.append((h, q)); quads.update(q)
    return nx, nz, cells, sorted(quads)
if __name__ == "__main__":
    for p in sys.argv[1:]:
        d = open(p, "rb").read(); nx, nz, c, q = parse(d); a = [x for x in c if x]; ks = collections.Counter(b - a_ for a_, b in zip(q, q[1:])); at = collections.Counter(struct.unpack_from("<2H", d, x + 68) for x in q)
        print(os.path.basename(p), f"grid {nx}x{nz} used {len(a)} quads {len(q)} first {q[0]} strides {ks.most_common(3)} maxPerCell {max(len(x[1]) for x in a)} hdr {[x[0] for x in a[:3]]} attr {at.most_common(6)}")
