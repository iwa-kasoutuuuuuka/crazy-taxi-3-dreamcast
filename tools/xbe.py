"""XBE header / section / library dump.  usage: xbe.py default.xbe"""
import sys, struct
class XBE:
    def __init__(s, path):
        s.d = d = open(path, "rb").read()
        assert d[:4] == b"XBEH"
        u = lambda o: struct.unpack_from("<I", d, o)[0]
        s.base, s.hdr = u(0x104), u(0x108)
        s.entry, s.kthunk = u(0x128), u(0x158)
        s.retail = 0x40000000 > (s.entry ^ 0xA8FC57AB) >= s.base
        s.entry ^= 0xA8FC57AB if s.retail else 0x94859D4B
        s.kthunk ^= 0x5B6D40B6 if s.retail else 0xEFB1F152
        s.sec = []
        p = u(0x120) - s.base
        for i in range(u(0x11C)):
            f, va, vs, ra, rs, nm = struct.unpack_from("<6I", d, p + i * 0x38)
            n = d[nm - s.base:].split(b"\0", 1)[0].decode() if nm - s.base < s.hdr else "?"
            s.sec.append((n, f, va, vs, ra, rs))
        s.libs = []
        p = u(0x164) - s.base
        for i in range(u(0x160)):
            n, a, b, c, _ = struct.unpack_from("<8s4H", d, p + i * 16)
            s.libs.append((n.rstrip(b"\0").decode(), a, b, c))
        c = u(0x118) - s.base
        s.title = d[c + 12:c + 92].decode("utf-16le").rstrip("\0")
        s.debug = d[u(0x14C) - s.base:].split(b"\0", 1)[0].decode("cp932", "replace")
    def off(s, va):
        for n, f, v, vs, ra, rs in s.sec:
            if v <= va < v + rs: return va - v + ra
if __name__ == "__main__":
    x = XBE(sys.argv[1])
    print(x.title, "| debug path:", x.debug)
    print(f"base {x.base:#x} entry {x.entry:#x} kthunk {x.kthunk:#x} retail={x.retail}")
    for n, f, v, vs, ra, rs in x.sec: print(f"{n:<12} fl={f:02x} va={v:08x} vs={vs:8x} raw={ra:08x} rs={rs:8x}")
    for l in x.libs: print(l)
