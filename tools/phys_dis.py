"""物理解析用: 関数を定数注釈つきで表示。
usage: phys_dis.py ADDR [END]     関数(または範囲)を逆アセンブル
       phys_dis.py -x ADDR        ADDRを参照する命令と所属関数
       phys_dis.py -c ADDR        呼び出し元
       phys_dis.py -f ADDR N      float表  / -d ADDR N  dword表
"""
import sys, struct, re, os, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xbe import XBE
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
X = XBE(os.path.join(R, "extracted", "default.xbe"))
def lines():
    return open(os.path.join(R, "analysis", "dis_text.txt"), encoding="utf-8", errors="replace").read().split("\n")
def rd(va, n):
    o = X.off(va)
    return X.d[o:o+n] if o is not None else None
def f32(va):
    b = rd(va, 4); return struct.unpack("<f", b)[0] if b and len(b) == 4 else None
def f64(va):
    b = rd(va, 8); return struct.unpack("<d", b)[0] if b and len(b) == 8 else None
def note(t):
    out = []
    for m in re.finditer(r"(qword|dword|xmmword) ptr \[(?:(\w+)(?:\*\d)? [+-] )?(0x[0-9a-f]+)\]", t):
        va = int(m[3], 16)
        if va < 0x11000: continue
        v = f64(va) if m[1] == "qword" else f32(va)
        if v is None: out.append(f"{va:x}=bss"); continue
        out.append(f"{'d' if m[1]=='qword' else 'f'}{v:.7g}")
    m = re.search(r", (0x[0-9a-f]{8})$|push (0x[0-9a-f]{8})$", t)
    if m:
        v = struct.unpack("<f", struct.pack("<I", int(m[1] or m[2], 16)))[0]
        if 1e-6 < abs(v) < 1e9: out.append(f"imm f{v:.7g}")
    return ("   ;; " + " ".join(out)) if out else ""
def index(L):
    A = []; I = []
    for i, l in enumerate(L):
        if re.match(r"[0-9a-f]{8} ", l): A.append(int(l[:8], 16)); I.append(i)
    return A, I
def starts(L):
    s = set()
    for l in L:
        m = re.search(r" call 0x([0-9a-f]+)", l)
        if m: s.add(int(m[1], 16))
    return sorted(s)
if __name__ == "__main__":
    a = sys.argv[1:]
    if a[0] in ("-f", "-d"):
        va = int(a[1], 16); n = int(a[2], 0); w = int(a[3]) if len(a) > 3 else 8
        for i in range(0, n, w):
            r = [struct.unpack("<f" if a[0] == "-f" else "<i", rd(va+4*k, 4))[0] for k in range(i, min(n, i+w))]
            print(f"{va+4*i:06x}", " ".join((f"{v:.6g}" if a[0] == "-f" else f"{v:#x}").rjust(11) for v in r))
        sys.exit()
    L = lines(); S = starts(L)
    if a[0] in ("-x", "-c"):
        k = int(a[1], 16); pat = re.compile((r" (call|jmp) 0x%x\b" if a[0] == "-c" else r"0x%x\b") % k)
        for l in L:
            if pat.search(l):
                va = int(l[:8], 16); j = bisect.bisect_right(S, va) - 1
                print(f"[{S[j]:x}]", l)
        sys.exit()
    A, I = index(L); s = int(a[0], 16)
    if len(a) > 1: e = int(a[1], 16)
    else:
        j = bisect.bisect_right(S, s); e = S[j] if j < len(S) else s + 0x400
    for k in range(bisect.bisect_left(A, s), bisect.bisect_left(A, e)):
        l = L[I[k]]; print(l[3:].replace("dword ptr ", "").replace("0x","") if 0 else l[3:] + note(l.split(" ;")[0]))
