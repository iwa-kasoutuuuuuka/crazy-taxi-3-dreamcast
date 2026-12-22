"""FCV motion parser / evaluator (docs/MOTION.md).  Layout from default.xbe 0x921C0 / 0x922C0.
usage: fcv.py              strict validation of every fcv*.bin and FcvEdit/*.bin, leftover bytes, pointer cross-check
       fcv.py list FILE    one line per record
       fcv.py dump FILE OFFSET(hex) [frame]"""
import sys, os, re, glob, struct, bisect, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); MEDIA = os.path.join(ROOT, "extracted", "Media")
FILES = ["fcvdata.bin", "fcvdataac.bin", "fcvdatalv.bin", "fcvdatasa.bin", "fcvsel.bin"]
SECOND = 0x246000     # the four non-common files share one RAM slot at this offset (0x1119A, 0x7EA75)
POS, ROT, SEL = 1, 2, 4
P3, R3, S3 = "PPP", "RRR", "SSS"
RIG_IK = P3 + R3 * 3 + (P3 + P3 + R3) * 2 + R3 + (P3 + P3 + R3) * 2      # 51 channels, 0x939D0
RIG_FK = P3 + R3 * 12                                                    # 39 channels, 0x951C0
KNOWN = {RIG_IK: "ik51", RIG_IK + S3 * 2: "ik57", RIG_FK: "fk39", P3 + R3: "obj6", P3 + P3: "pos6", P3 + R3 + S3: "obj9"}

class Record:
    __slots__ = ("off", "end", "frames", "nch", "src", "rate", "ch")
    def types(s): return "".join({1: "P", 2: "R", 4: "S"}[c[0]] for c in s.ch)
    def kind(s): return KNOWN.get(s.types(), "other%d" % s.nch)
    def value(s, c, t):
        """channel c at frame t; degrees for ROT (the game converts to u16, see angle())"""
        typ, keys, k = s.ch[c]
        i = min(max(bisect.bisect_left(keys, t) - 1, 0), len(keys) - 2)   # 0x921F0: segment with key[i] < t <= key[i+1]
        a, b, cc, d = k[i]; x = t - keys[i]
        return ((a * x + b) * x + cc) * x + d
    def eval(s, t): return [s.value(c, t) for c in range(s.nch)]

def record(d, o):
    r = Record(); r.off = o; r.frames, r.nch, r.src, r.rate = struct.unpack_from("<3If", d, o); o += 16; r.ch = []
    assert 0 < r.frames < 10000 and 0 < r.nch <= 128, ("header", hex(r.off))
    for c in range(r.nch):
        n, typ = struct.unpack_from("<2I", d, o); o += 8
        assert 0 < n < r.frames + 1 and typ in (1, 2, 4), ("channel", hex(r.off), c, n, typ)
        keys = struct.unpack_from("<%df" % (n + 1), d, o); o += 4 * (n + 1)
        assert keys[0] == 0 and keys[-1] == r.frames - 1 and all(a < b for a, b in zip(keys, keys[1:])), ("keys", hex(r.off), c)
        k = [struct.unpack_from("<4f", d, o + 16 * i) for i in range(n)]; o += 16 * n
        assert all(v == v and abs(v) < 1e7 for q in k for v in q), ("coef", hex(r.off), c)
        r.ch.append((typ, keys, k))
    r.end = o
    return r

def parse(d):
    out, o = [], 0
    while o + 16 <= len(d) and d[o:o + 4] != b"\0\0\0\0":
        out.append(record(d, o)); o = out[-1].end
    return out, o

def load(name):
    """-> {RAM offset: Record} as the game addresses them"""
    r, _ = parse(open(os.path.join(MEDIA, name), "rb").read())
    b = 0 if name == "fcvdata.bin" else SECOND
    return {x.off + b: x for x in r}

def angle(deg):      # 0x9225C: deg*182.04445+0.5 truncated, low 16 bits
    return int(deg * 182.04444885253906 + 0.5) & 0xFFFF

def exe_words():
    from xbe import XBE
    x = XBE(os.path.join(ROOT, "extracted", "default.xbe")); w = set()
    for n, f, va, vs, ra, rs in x.sec:
        if n in (".rdata", ".data"): w.update(struct.unpack_from("<%dI" % (rs // 4), x.d, ra))
    p = os.path.join(ROOT, "analysis", "dis_text.txt")
    if os.path.exists(p): w.update(int(h, 16) for h in re.findall(r"0x([0-9a-f]{3,8})\b", open(p, errors="replace").read()))
    return x, w

def main():
    x, words = exe_words(); bad = 0
    for f in FILES:
        d = open(os.path.join(MEDIA, f), "rb").read(); rs, end = parse(d)
        pad = d[end:]; ok = not any(pad) and len(pad) < 0x200 and len(d) % 0x200 == 0; bad += not ok
        kinds = collections.Counter(r.kind() for r in rs); seg = sum(len(c[2]) for r in rs for c in r.ch)
        ref = sum(r.off + (0 if f == FILES[0] else SECOND) in words for r in rs)
        jump = tot = big = 0; const = 0
        for r in rs:
            assert (r.rate, r.src) in ((30.0, 2 * r.frames), (60.0, r.frames)), ("rate", hex(r.off))
            for typ, keys, k in r.ch:
                const += len(k) == 1 and max(abs(v) for v in k[0][:3]) < 1e-5
                for i in range(len(k) - 1):
                    h = keys[i + 1] - keys[i]; a, b, c, e = k[i]; j = abs(((a * h + b) * h + c) * h + e - k[i + 1][3])
                    if typ == ROT: j = min(j % 360, 360 - j % 360)
                    tot += 1; jump = max(jump, j); big += j > 0.1
        print("%-14s %8d B  records %3d  used %8d  leftover %3d (%s)  exe-referenced %d/%d" % (f, len(d), len(rs), end, len(pad), "all zero, 512B align" if ok else "UNEXPECTED", ref, len(rs)))
        print("   ", dict(kinds), "| channels", sum(r.nch for r in rs), "constant", const, "segments", seg)
        print("    key joins %d, discontinuous >0.1: %d, max jump %.3f | frames %d..%d, longest %.1f s" % (tot, big, jump, min(r.frames for r in rs), max(r.frames for r in rs), max(r.src for r in rs) / 60))
        for r in rs:
            if r.kind().startswith("other"): print("    other: +%06X nch=%d %s" % (r.off, r.nch, r.types()))
    # Crazy X camera curves embedded in the exe: 12 x 0x1C at 0x1CB2B8, paired with FcvEdit/FcvEditDataXY[01].bin
    print("FcvEdit (vec3 list, count must equal exe table +0x14 plus 1)")
    for i in range(12):
        t = struct.unpack_from("<I2If3I", x.d, x.off(0x1CB2B8 + 0x1C * i)); r = record(x.d, x.off(t[0]))
        n = []
        for s in "01":
            d = open(os.path.join(MEDIA, "FcvEdit", "FcvEditData%d%d%s.bin" % (i // 4, i % 4, s)), "rb").read()
            assert len(d) % 12 == 0 and len(d) <= 0x4B0; n.append(len(d) // 12)
        ok = n[0] == n[1] == t[5] + 1; bad += not ok
        print("    %d%d: points %d/%d table %d %s | exe curve %06X %s frames %d speed %.2f" % (i // 4, i % 4, n[0], n[1], t[5], "ok" if ok else "MISMATCH", t[0], r.types(), r.frames, t[3]))
    print("RESULT", "OK" if not bad else "%d PROBLEMS" % bad)

if __name__ == "__main__":
    a = sys.argv[1:]
    if not a: main()
    elif a[0] == "list":
        for o, r in load(os.path.basename(a[1])).items(): print("%06X frames=%4d rate=%g %s size=%d" % (o, r.frames, r.rate, r.kind(), r.end - r.off))
    else:
        r = load(os.path.basename(a[1]))[int(a[2], 16)]; t = float(a[3]) if len(a) > 3 else 0
        print(r.kind(), "frames", r.frames, "rate", r.rate); v = r.eval(t)
        for i in range(0, r.nch, 3): print("ch%02d %s %s" % (i, r.types()[i:i + 3], " ".join("%9.3f" % q for q in v[i:i + 3])))
