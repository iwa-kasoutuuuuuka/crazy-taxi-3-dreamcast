"""COL_*.bin -> build/data/{ac,lv,sa}.col for src/dc/viewer/drive.c.  Grid origin/size and bounce table come from the original loader run in phys_emu.
layout: 8 x i32 (magic 'CTCL', x0, z0, nx, cells, faces, indices, f32 cell size), 27 x f32 bounce, pad to 160 B, cells {i32 nGround, nAll, firstIndex (-1 = empty)}, indices i32, faces 76 B (raw)"""
import os, sys, struct
import numpy as np
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."); sys.path.insert(0, os.path.join(R, "tools"))
c = sys.argv[1]; import phys_emu as E, phys_check as K
E.boot(E.CITY[c.upper()]); w = K.world(); n = w.count
base = E.L4(0x220a60); P = [E.L4(base + 4 * i) for i in range(n)]
L = [[E.L4(p + 12 + 4 * k) for k in range(E.L2(p + 10))] if p else None for p in P]; lo = min(min(l) for l in L if l); used = sorted({x for l in L if l for x in l})
no = {x: i for i, x in enumerate(used)}; cells, idx = [], []
for p, l in zip(P, L):
    if l is None: cells.append((0, 0, -1)); continue
    cells.append((E.L2(p + 8), len(l), len(idx))); idx += [no[x] for x in l]
face = b"".join(bytes(E.mem[x:x + 0x4c]) for x in used); bn = [E.LF(E.L4(0x220b44) + 28 * k) for k in range(27)]
h = struct.pack("<4s6if27f", b"CTCL", w.x0, w.z0, w.nx, n, len(used), len(idx), w.size, *bn).ljust(160, b"\0")
b = h + np.array(cells, "<i4").tobytes() + np.array(idx, "<i4").tobytes() + face
open(os.path.join(R, "build", "data", c + ".col"), "wb").write(b)
print(c, "origin", w.x0, w.z0, "nx", w.nx, "cells", n, "size", w.size, "faces", len(used), "idx", len(idx), "bytes", len(b), "bounce!=0", [i for i, x in enumerate(bn) if x])
