"""src/reference/crazyx_cars_tab.h: starting points (list 0x1F6C80) 0x1F62F0 / 0x1F6690 / 0x1F6A80 (28B) and their chains in PEV_{AC,LV,SA}.bin (16B: position, angle, next)"""
import os, sys, struct
D = os.path.dirname(os.path.abspath(__file__)); R = os.path.dirname(os.path.dirname(D)); sys.path.insert(0, os.path.join(R, "tools")); os.chdir(R)
from phys_dis import rd
f = lambda x: repr(float(x)) + "f"; I, W, C = [], [], []
for c, (n, k) in enumerate((("AC", 22), ("LV", 23), ("SA", 24))):
    b = open(f"extracted/Media/SetObj/PEV_{n}.bin", "rb").read(); p, a, e = struct.unpack("<3I", rd(0x1F6C80 + 12 * k, 12)); assert (p, a, e) == struct.unpack("<3I", rd(struct.unpack("<I", rd(0x1F6DAC + 4 * c, 4))[0], 12)); C.append((len(W), e))
    for w in range(a, e):
        _, kind, x, y, z, add, line = struct.unpack("<2i4fi", rd(p + 28 * w, 28)); s = len(I); q = w
        while q != 0xFFFF:
            v = struct.unpack_from("<3f2H", b, 16 * q)
            if v[4] == 0: break
            I.append(v); q = v[4]
        assert len(I) - s < 200; W.append((kind, x, y, z, add, line, s, len(I) - s))
o = ["/* made by tools/dc/convert_cxcars.py from default.xbe and PEV_*.bin - do not edit */", "static const struct { float pos[3]; uint16_t yaw; } xcar[%d] = {" % len(I)] + ["    {{%s}, %d}," % (", ".join(map(f, v[:3])), v[3]) for v in I] + ["};"]
o += ["static const struct { int kind; float pos[3], add; int16_t line, first, n; } xstart[%d] = {" % len(W)] + ["    {%d, {%s}, %s, %d, %d, %d}," % (k, ", ".join(map(f, (x, y, z))), f(a), l, s, n) for k, x, y, z, a, l, s, n in W] + ["};", "static const int16_t xcity[3][2] = {%s};   /* first, number */" % ", ".join("{%d, %d}" % c for c in C), ""]
open(os.path.join(R, "src", "reference", "crazyx_cars_tab.h"), "w", newline="\n").write("\n".join(o)); print("cars", len(I), "starts", len(W), C, "longest", max(w[7] for w in W), "kinds", sorted({w[0] for w in W}))
