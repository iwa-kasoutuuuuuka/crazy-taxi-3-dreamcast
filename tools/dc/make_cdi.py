"""Bootable two-session CD-R image (MIL-CD layout) as a DiscJuggler .cdi, version 3.5.
usage: make_cdi.py DATA.iso OUT.cdi        DATA.iso: made with "genisoimage -C 0,11702 -G IP.BIN", 1ST_READ.BIN scrambled
       make_cdi.py --check FILE.cdi [DATA.iso]    independent check: descriptor, EDC, ECC syndromes, contents
Session 1: 302 silent audio sectors (2352 B).  Session 2: one Mode 2 Form 1 track (2336 B per sector) at LBA 11702.
Nothing is burned here. Fields without a known meaning carry the values found in an existing DiscJuggler 3.5 image."""
import struct, sys
import numpy as np
AUDIO, GAP, LBA, RUNOUT = 302, 150, 11702, 2          # 302 + lead-out/lead-in 11250 + pregap 150 = 11702
CAPACITY, V35 = 360000, 0x80000006

# ---------------------------------------------------------------- Mode 2 Form 1 sectors
EDC = np.zeros(256, np.uint32)
for _i in range(256):
    _v = _i
    for _ in range(8): _v = _v >> 1 ^ (0xD8018001 if _v & 1 else 0)
    EDC[_i] = _v
MUL2 = np.array([(i << 1) ^ (0x11D if i & 128 else 0) for i in range(256)], np.uint8)
DIV3 = np.zeros(256, np.uint8); DIV3[np.arange(256) ^ MUL2] = np.arange(256)
def edc(a):
    e = np.zeros(len(a), np.uint32)
    for c in a.T: e = e >> 8 ^ EDC[(e ^ c) & 255]
    return e.astype("<u4").view(np.uint8).reshape(-1, 4)
def lines(major, minor, mult, step):                   # byte numbers (from the header) of every code word
    j = np.arange(major)[:, None]; return ((j >> 1) * mult + (j & 1) + np.arange(minor) * step) % (major * minor)
PL, QL = lines(86, 24, 2, 86), lines(52, 43, 86, 88)
def parity(a, L):
    x = np.zeros((len(a), len(L)), np.uint8); y = x.copy()
    for k in range(L.shape[1]): t = a[:, L[:, k]]; x = MUL2[x ^ t]; y ^= t
    x = DIV3[MUL2[x] ^ y]; return np.concatenate([x, x ^ y], 1)
def form1(d):
    """n x 2048 data -> n x 2336 (subheader, data, EDC, ECC); the header counts as zero"""
    n = len(d); s = np.zeros((n, 4 + 2336), np.uint8); s[:, 6] = s[:, 10] = 9; s[:, 12:2060] = d
    s[:, 2060:2064] = edc(s[:, 4:2060]); s[:, 2064:2236] = parity(s, PL); s[:, 2236:2340] = parity(s, QL); return s[:, 4:]
def empty(n):                                          # Form 2, no data: pregap and run-out
    s = np.zeros((n, 2336), np.uint8); s[:, 2] = s[:, 6] = 0x20; s[:, 2332:] = edc(s[:, :2332]); return s

# ---------------------------------------------------------------- descriptor
MARK = bytes.fromhex("0000 01000000 FFFFFFFF")
def intro(name, total):                                # common start of a track record and of the disc record
    return bytes(4) + MARK * 2 + bytes([0xAB, 0, 0x10, total, 32]) + name + bytes(11) + struct.pack("<I", 2) + bytes(7) + b"\x80" + struct.pack("<IHH", CAPACITY, 0, 0x98)
def track(name, total, session, mode, start, length):  # one track per session
    size, ctl = {0: (2, 0), 2: (1, 4)}[mode]; al = GAP + length
    b = intro(name, total) + struct.pack("<H2I", 2, GAP, length) + bytes(6) + struct.pack("<6I", mode, 0, session, 0, start, al) + bytes(16)
    b += struct.pack("<2IBI", size, ctl, 0, al) + bytes(21) + b"\xFF" * 8 + struct.pack("<5I", 1, 128, 2, 16, 44100) + bytes(42) + b"\xFF" * 4 + bytes(12)
    return b + struct.pack("<3IB", mode, 0, start, 0)
def descriptor(name, length):
    n = name.encode("ascii", "replace")[:32].ljust(32)
    b = struct.pack("<HH", 2, 1) + track(n, 2, 0, 0, 0, AUDIO) + struct.pack("<H", 1) + track(n, 2, 1, 2, LBA, length)
    b += struct.pack("<H", 0) + intro(n, 2) + struct.pack("<IB", LBA + length + 6900, 32) + n + b"\0" + struct.pack("<II", 1, 1) + bytes(29)
    return b + struct.pack("<II", V35, len(b) + 8)

def make(iso, out):
    d = np.fromfile(iso, np.uint8); assert len(d) % 2048 == 0 and len(d) > 17 * 2048, "not a 2048-byte-sector image"
    d = d.reshape(-1, 2048); n = len(d); assert d[0, :15].tobytes() == b"SEGA SEGAKATANA", "no IP.BIN in the first sectors"
    assert d[16, :6].tobytes() == b"\x01CD001"; root = struct.unpack_from("<I", d[16].tobytes(), 158)[0]; assert LBA < root < LBA + n, f"ISO not built for LBA {LBA} (root directory at {root})"
    length = n + RUNOUT; assert LBA + length < CAPACITY
    with open(out, "wb") as f:
        f.write(bytes((GAP + AUDIO) * 2352)); f.write(empty(GAP).tobytes())
        for i in range(0, n, 4096): f.write(form1(d[i:i + 4096]).tobytes())
        f.write(empty(RUNOUT).tobytes()); f.write(descriptor(out.replace("\\", "/").split("/")[-1], length))
    print(f"{out}: {n} data sectors at LBA {LBA}, {(LBA + length) / 75 / 60:.1f} of 80 minutes")

# ---------------------------------------------------------------- check: own reader, code words tested by their syndromes
def check(path, iso=None):
    f = open(path, "rb").read(); v, o = struct.unpack("<II", f[-8:]); assert v == V35; h = f[len(f) - o:]; p = 2; T = []; ns = struct.unpack_from("<H", h)[0]
    for s in range(ns):
        nt = struct.unpack_from("<H", h, p)[0]; p += 2
        for t in range(nt):
            p += 4; assert h[p:p + 10] == h[p + 10:p + 20] == MARK; p += 24; p += 1 + h[p] + 11 + 8; assert h[p:p + 4] == b"\0\0\0\x80"; p += 4 + 8 + 2
            gap, ln = struct.unpack_from("<2I", h, p); p += 14; mode, = struct.unpack_from("<I", h, p); p += 16; start, tot = struct.unpack_from("<2I", h, p); p += 24
            sz = (2048, 2336, 2352)[struct.unpack_from("<I", h, p)[0]]; p += 4 + 29 + 5 + 4; assert h[p - 4:p] == b"\xFF" * 4; p += 78; assert tot == gap + ln; T.append((s, mode, gap, ln, start, sz))
        p += 13
    print("tracks (session, mode, pregap, length, LBA, sector size):", T); assert [t[1] for t in T] == [0, 2] and T[1][4] == LBA == T[0][3] + 11400
    pos = (T[0][2] + T[0][3]) * T[0][5]; n = T[1][2] + T[1][3]; assert pos + n * 2336 + o == len(f)
    s = np.frombuffer(f, np.uint8, n * 2336, pos).reshape(n, 2336); s = np.concatenate([np.zeros((n, 4), np.uint8), s], 1); assert (s[:, 4:8] == s[:, 8:12]).all()
    data = (s[:, 6] & 0x20) == 0; a = s[data]; assert not (edc(a[:, 4:2064]) != 0).any(), "EDC"; bad = 0
    for L, first in ((PL, 2064), (QL, 2236)):          # sum(c) = 0 and sum(c * 2^i) = 0 over the whole code word
        k = len(L); w0 = np.zeros((len(a), k), np.uint8); w1 = w0.copy()
        for j in range(L.shape[1] + 2): c = a[:, L[:, j]] if j < L.shape[1] else a[:, first + (j - L.shape[1]) * k + np.arange(k)]; w0 ^= c; w1 = MUL2[w1] ^ c
        bad += int((w0 != 0).sum() + (w1 != 0).sum())
    assert bad == 0, ("ECC", bad); print(f"{len(a)} data sectors: EDC ok, ECC ok; {n - len(a)} empty sectors")
    if iso: assert a[:, 12:2060].tobytes() == open(iso, "rb").read(); print("contents equal", iso)

if __name__ == "__main__":
    if len(sys.argv) < 3: sys.exit(__doc__)
    if sys.argv[1] == "--check": check(*sys.argv[2:4])
    else: make(sys.argv[1], sys.argv[2]); check(sys.argv[2], sys.argv[1])
