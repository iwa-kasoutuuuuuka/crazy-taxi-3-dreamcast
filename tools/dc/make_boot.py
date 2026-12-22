"""Images that the real BIOS accepts, from a finished track03.bin (make_gdemu.py): same files, other container.
make_boot.py gdi SRC_DIR OUT_DIR     1ST_READ.BIN ends 150 sectors before the end of the disc (549150), table of contents in IP.BIN, full length. docs/BOOT.md
make_boot.py files SRC_DIR OUT_DIR   the files of the image, order.txt for genisoimage and IP.BIN of a CD; for tools/setup/build_cdi.sh"""
import os, struct, sys, shutil
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_cdi import edc, parity, PL, QL
START, END = 45000, 549150
SYNC = np.array([0] + [255] * 10 + [0], np.uint8)
def mode1(d, lba):
    n = len(d); s = np.zeros((n, 2352), np.uint8); s[:, :12] = SYNC; t = np.arange(n) + lba + 150; h = s[:, 12:]
    for i, v in enumerate((t // 4500, t // 75 % 60, t % 75)): h[:, i] = v // 10 * 16 + v % 10
    h[:, 3] = 1; h[:, 4:2052] = d; h[:, 2052:2056] = edc(s[:, :2064]); h[:, 2064:2236] = parity(h, PL); h[:, 2236:2340] = parity(h, QL); return s
def both(v): return struct.pack("<I", v) + struct.pack(">I", v)
def records(iso, vd):                                   # (byte number, LBA, size, name) of the root directory
    root, size = struct.unpack_from("<I", iso, vd * 2048 + 158)[0], struct.unpack_from("<I", iso, vd * 2048 + 166)[0]; b = (root - START) * 2048; k = 0
    while k < size:
        n = iso[b + k]
        if not n: k = (k // 2048 + 1) * 2048; continue
        o = b + k; yield o, struct.unpack_from("<I", iso, o + 2)[0], struct.unpack_from("<I", iso, o + 10)[0], bytes(iso[o + 33:o + 33 + iso[o + 32]]); k += n
def load(src): return bytearray(np.fromfile(f"{src}/track03.bin", np.uint8).reshape(-1, 2352)[:, 16:2064].tobytes())
def volumes(iso):
    for vd in range(16, 24):
        t = iso[vd * 2048]
        if bytes(iso[vd * 2048 + 1:vd * 2048 + 6]) != b"CD001" or t == 255: break
        if t in (1, 2): yield vd, t
def gdi(src, dst):
    os.makedirs(dst, exist_ok=True); iso = load(src); prog = None
    for vd, t in volumes(iso):
        name = "1ST_READ.BIN".encode("ascii" if t == 1 else "utf-16-be")
        hit = [r for r in records(iso, vd) if r[3].startswith(name)]; assert len(hit) == 1, (vd, hit); o, lba, size, _ = hit[0]
        if prog is None: old = lba; prog = bytes(iso[(lba - START) * 2048:(lba - START) * 2048 + size]); n = -(-size // 2048); at = END - 150 - n
        assert lba == old; iso[o + 2:o + 10] = both(at); iso[vd * 2048 + 80:vd * 2048 + 88] = both(END - START)
    iso[(old - START) * 2048:(old - START + n) * 2048] = bytes(n * 2048)          # nothing may find the old one by chance
    assert at * 2048 >= START * 2048 + len(iso) and iso[0x25:0x2F] == b"GD-ROM1/1 ", bytes(iso[0x20:0x30])
    iso[0x100:0x104] = b"TOC1"; iso[0x104:0x288] = b"\xFF" * 388; iso[0x104:0x108] = (START + 150).to_bytes(3, "little") + b"\x41"
    a = np.frombuffer(iso, np.uint8).reshape(-1, 2048); tail = np.zeros((END - at, 2048), np.uint8); tail[:n] = np.frombuffer(prog.ljust(n * 2048, b"\0"), np.uint8).reshape(-1, 2048)
    with open(f"{dst}/track03.bin", "wb") as f:
        for i in range(0, len(a), 4096): f.write(mode1(a[i:i + 4096], START + i).tobytes())
        i = START + len(a)
        while i < at: k = min(4096, at - i); f.write(mode1(np.zeros((k, 2048), np.uint8), i).tobytes()); i += k
        f.write(mode1(tail, at).tobytes())
    for x in ("track01.bin", "track02.raw", "disc.gdi"): shutil.copyfile(f"{src}/{x}", f"{dst}/{x}")
    assert os.path.getsize(f"{dst}/track03.bin") == (END - START) * 2352
    f = open(f"{dst}/track03.bin", "rb"); f.seek((at - START) * 2352); r = np.frombuffer(f.read(n * 2352), np.uint8).reshape(-1, 2352)
    assert r[:, 16:2064].tobytes()[:size] == prog and not edc(r[:, :2068]).any()
    print(f"{dst}: 1ST_READ.BIN {size} bytes, LBA {old} -> {at}, ends at {at + n}, disc ends at {END}")
def files(src, dst):
    iso = load(src); os.makedirs(f"{dst}/root", exist_ok=True); L = []
    vd = [v for v, t in volumes(iso) if t == 2][0]       # Joliet: the names as they were
    for o, lba, size, nm in records(iso, vd):
        if iso[o + 25] & 2 or len(nm) < 2: continue
        s = nm.decode("utf-16-be").split(";")[0]; L.append((lba, s)); open(f"{dst}/root/{s}", "wb").write(iso[(lba - START) * 2048:(lba - START) * 2048 + size])
    L.sort(); open(f"{dst}/order.txt", "w", newline="\n").write("".join(f"root/{s} {len(L) - i}\n" for i, (_, s) in enumerate(L)))
    ip = bytearray(iso[:32768]); assert ip[0x25:0x2B] == b"GD-ROM"; ip[0x25] = ord("C"); open(f"{dst}/IP.BIN", "wb").write(ip); print(f"{len(L)} files")
{"gdi": gdi, "files": files}[sys.argv[1]](*sys.argv[2:4])
