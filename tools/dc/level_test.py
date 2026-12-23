"""level_test.c の書いた steps.txt を元のコードで計算し直して比べる。usage: level_test.py steps.txt"""
import os, sys; sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
from ui_emu import *
start(); O = 0x8c0000; P = 0x8c1000; F = lambda a, v: mem.__setitem__(slice(a, a + 4), struct.pack("<f", v)); G = lambda a: struct.unpack("<f", bytes(mem[a:a+4]))[0]
mem[O:O+0x20] = bytes(0x20); S4(O + 0xc, 10); S4(0x2c17fc, O); S4(0x2d3548, P); S4(0x2d3300, 0); S4(0x2ba378, 0)
air, airn, airbad, dr, drn = 40, 1, 0, 20, 1; worst = 0; n = 0; seen = {}
for l in open(sys.argv[1]):
    i, w, hd, sp, nm, h, acc, ppl, lev = [float(x) if "." in x or "e" in x else int(x) for x in l.split()]
    S4(0x2ba378, i + 1); S4(P + 0x20, ppl); F(0x21c9a0, sp)
    ev = lambda a, *q: (seen.__setitem__(a, seen.get(a, 0) + 1), call(a, *q, ecx=O))
    if w >= 4:                                   # 0x47900
        dr, drn = 30, 1; air -= 1
        if air == 0:
            if not airbad: ev(0x5bdb0, airn); air = 20; airn += 1
        if h & 0x80fffffe: airbad = 1
    else:
        air, airn, airbad = 40, 1, 0
        if hd == 0x2000:
            dr -= 1
            if dr == 0: ev(0x5bd20, drn); dr = 15; drn += 1
        else: dr, drn = 20, 1
    if nm > 0: ev(0x5bc90, 1 - int(nm * -0.2))
    F(0x21c910, 0); F(0x21c914, 0); F(0x21c918, 1); F(0x2d3304, 0); F(0x2d3308, 0); F(0x2d330c, acc); S4(0x21c840, h); call(0x8d0a0)
    ev(0x5ba50); d = abs(G(O) - lev); worst = max(worst, d); n += 1
    if d > max(.02, abs(lev) * 1e-5): print("differs in step", i, "original", G(O), "port", lev); break
print(n, "steps, largest difference", worst, "last level", lev, {hex(k): v for k, v in seen.items()})
