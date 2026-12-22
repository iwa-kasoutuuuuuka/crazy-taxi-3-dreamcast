"""XDVDFS (Xbox disc image) lister / extractor.  usage: xiso.py ISO [OUTDIR]"""
import sys, struct, os
S = 2048
MAGIC = b"MICROSOFT*XBOX*MEDIA"

def find_base(f):
    for b in (0, 0x18300000, 0xFD90000, 0x2080000):
        f.seek(b + 32 * S)
        if f.read(20) == MAGIC:
            return b
    raise SystemExit("XDVDFS volume descriptor not found")

def walk(f, base, sec, size, path=""):
    if not size:
        return
    f.seek(base + sec * S)
    d = f.read(size)
    todo, seen = [0], set()
    while todo:
        o = todo.pop()
        if o in seen or o + 14 > len(d):
            continue
        seen.add(o)
        l, r, s, n, a, nl = struct.unpack_from("<HHIIBB", d, o)
        if l == 0xFFFF:
            continue
        name = d[o + 14:o + 14 + nl].decode("cp1252")
        if l: todo.append(l * 4)
        if r: todo.append(r * 4)
        if name in ("", ".", "..") or any(c in name for c in '/\\:'):
            continue
        p = path + name
        if a & 0x10:
            yield from walk(f, base, s, n, p + "/")
        else:
            yield p, s, n

if __name__ == "__main__":
    f = open(sys.argv[1], "rb")
    b = find_base(f)
    f.seek(b + 32 * S + 20)
    rs, rn = struct.unpack("<II", f.read(8))
    for p, s, n in sorted(walk(f, b, rs, rn)):
        print(f"{n:>11} {s:>8} {p}")
        if len(sys.argv) > 2:
            q = os.path.join(sys.argv[2], *p.split("/"))
            os.makedirs(os.path.dirname(q), exist_ok=True)
            f.seek(b + s * S)
            with open(q, "wb") as o:
                while n:
                    c = f.read(min(n, 1 << 22))
                    if not c: raise SystemExit("truncated: " + p)
                    o.write(c); n -= len(c)
