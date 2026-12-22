"""Linear disassembly of code sections with string/kernel annotations. usage: disasm.py XBE OUT SECTION"""
import sys, os, re, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xbe import XBE
import capstone
x = XBE(sys.argv[1]); md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.skipdata = True
lo, hi = x.base, max(v + vs for _, _, v, vs, _, _ in x.sec)
def note(m):
    va = int(m, 16)
    o = x.off(va) if lo <= va < hi else None
    if o is None: return ""
    s = x.d[o:o + 64].split(b"\0")[0]
    if len(s) > 3 and all(32 <= c < 127 for c in s): return f" '{s.decode()}'"
    return ""
with open(sys.argv[2], "w") as f:
    for n, _, va, vs, ra, rs in x.sec:
        if n != sys.argv[3]: continue
        for a, sz, mn, op in md.disasm_lite(x.d[ra:ra + rs], va):
            c = "".join(note(h) for h in re.findall(r"0x([0-9a-f]{5,6})\b", op)) if mn != "call" and mn[0] != "j" else ""
            f.write(f"{a:08x} {mn} {op}{' ;' + c if c else ''}\n")
