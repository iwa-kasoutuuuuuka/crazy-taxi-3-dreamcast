"""GD-ROM image with raw 2352-byte sectors (the TOSEC layout, for GDEMU) from the 2048-byte one of tools/setup/build_gdi.sh.
usage: make_gdemu.py [build/disc/gdi [build/disc/gdemu/02]]      then copy the folder (02, 03, ...) to the root of the SD card"""
import os, struct, sys
import numpy as np
from make_cdi import edc, parity, PL, QL
SYNC = np.array([0] + [255] * 10 + [0], np.uint8)
def mode1(d, lba):
    """n x 2048 data -> n x 2352 Mode 1 sectors that start at lba"""
    n = len(d); s = np.zeros((n, 2352), np.uint8); s[:, :12] = SYNC; t = np.arange(n) + lba + 150; h = s[:, 12:]
    for i, v in enumerate((t // 4500, t // 75 % 60, t % 75)): h[:, i] = v // 10 * 16 + v % 10
    h[:, 3] = 1; h[:, 4:2052] = d; h[:, 2052:2056] = edc(s[:, :2064]); h[:, 2064:2236] = parity(h, PL); h[:, 2236:2340] = parity(h, QL); return s
def main(src="build/disc/gdi", dst="build/disc/gdemu/02"):
    os.makedirs(dst, exist_ok=True)
    a = np.fromfile(f"{src}/track01.iso", np.uint8).reshape(-1, 2048); a = np.concatenate([a, np.zeros((max(0, 600 - len(a)), 2048), np.uint8)]); assert len(a) == 600
    mode1(a, 0).tofile(f"{dst}/track01.bin"); np.zeros(2352 * 300, np.uint8).tofile(f"{dst}/track02.raw")
    b = np.fromfile(f"{src}/track03.iso", np.uint8).reshape(-1, 2048).copy(); assert b[0, :15].tobytes() == b"SEGA SEGAKATANA"
    assert b[0, 0x25:0x30].tobytes() == b" CD-ROM1/1 "[:11] or b"GD-ROM" in b[0].tobytes() or b"CD-ROM1/1" in b[0].tobytes(), "device field"
    k = b[0].tobytes().index(b"-ROM1/1"); b[0, k - 2] = ord("G")
    m = b"--START-MARK----"
    with open(f"{dst}/track03.bin", "wb") as f:
        for i in range(0, len(b), 4096): f.write(mode1(b[i:i + 4096], 45000 + i).tobytes())
    open(f"{dst}/disc.gdi", "w", newline="\r\n").write("3\n1 0 4 2352 track01.bin 0\n2 756 0 2352 track02.raw 0\n3 45000 4 2352 track03.bin 0\n")
    # check: the data come back, every code word sums to zero
    r = np.fromfile(f"{dst}/track03.bin", np.uint8).reshape(-1, 2352); assert (r[:, 16:2064] == b).all() and not edc(r[:, :2068]).any(); q = r[::97, 12:]
    for L in (PL, QL):
        x = q[:, L]; assert (parity(q, L).reshape(len(q), 2, -1) == q[:, (2064 if L is PL else 2236):][:, :2 * len(L)].reshape(len(q), 2, -1)).all()
    print(f"{dst}: {len(b)} data sectors, {os.path.getsize(dst + '/track03.bin')} bytes, EDC and ECC ok")
main(*sys.argv[1:])
