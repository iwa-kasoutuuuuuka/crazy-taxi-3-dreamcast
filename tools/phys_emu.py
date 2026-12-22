"""物理関数の検証用 x86 ミニエミュレーター。default.xbe の車両更新 0x23850 等をPython上でそのまま動かし、
移植版(src/reference/physics_ref.c)の答え合わせに使う。ネイティブ実行はしない。
usage: phys_emu.py replay NAME CLIP [FRAMES] [STEP]   例: phys_emu.py replay END_AC_0 0 300 10
x87は倍精度で計算し、メモリへ書く時に単精度へ丸める(実機の精度設定とは末尾ビットが違い得る)。
"""
import sys, os, struct, math, re
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xbe import XBE
from capstone import *
from capstone.x86 import *
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SIZE = 0x1400000; HEAP = 0x400000; STACK = SIZE - 0x1000
mem = bytearray(SIZE); mv = memoryview(mem); M4 = mv.cast("I"); MF = mv.cast("f")
X = XBE(os.path.join(ROOT, "extracted", "default.xbe"))
for n, f, va, vs, ra, rs in X.sec:
    if va < HEAP: mem[va:va+rs] = X.d[ra:ra+rs]
class FP(list):   # 0x71F20等は空のx87スタックをfstpする(実機ではNaNが入るだけ)
    def __getitem__(s, k): return list.__getitem__(s, k) if len(s) >= -k else math.nan
    def pop(s): return list.pop(s) if s else math.nan
r = [0]*8; st = FP(); xm = [[0.0]*4 for _ in range(8)]; F = ["l", 0, 0, 1, 4]; SW = [0]; hooks = {}; blocks = {}
md = Cs(CS_ARCH_X86, CS_MODE_32); md.detail = True
pk = struct.pack; up = struct.unpack
def L4(a): return M4[a >> 2] if not a & 3 else int.from_bytes(mem[a:a+4], "little")
def S4(a, v):
    if a & 3: mem[a:a+4] = (v & 0xffffffff).to_bytes(4, "little")
    else: M4[a >> 2] = v & 0xffffffff
def L2(a): return mem[a] | mem[a+1] << 8
def S2(a, v): mem[a] = v & 255; mem[a+1] = v >> 8 & 255
def L1(a): return mem[a]
def S1(a, v): mem[a] = v & 255
def LF(a): return MF[a >> 2] if not a & 3 else up("<f", mem[a:a+4])[0]
def SF(a, v): MF[a >> 2] = fr(v)
def LD(a): return up("<d", mem[a:a+8])[0]
def SD(a, v): mem[a:a+8] = pk("<d", v)
def SQ(a, v): mem[a:a+8] = pk("<q", v)
def fr(v):
    try: return up("<f", pk("<f", v))[0]
    except OverflowError: return math.copysign(math.inf, v)
def sx(v, n): return v - (1 << n) if v >> (n-1) & 1 else v
def fcmp(a, b): SW[0] = 0x4500 if a != a or b != b else 0x100 if a < b else 0x4000 if a == b else 0
def fdiv(a, b):
    try: return a / b
    except ZeroDivisionError: return math.nan if a == 0 else math.copysign(math.inf, a)
def rne(v): return int(round(v)) if math.isfinite(v) else -(1 << 31)
def flg(k, a, b, res, sz): F[0] = k; F[1] = a; F[2] = b; F[3] = res; F[4] = sz
def cond(c):
    k, a, b, res, sz = F; bits = sz*8; mask = (1 << bits) - 1
    if k == "u": cf, zf, pf = res; return {"b": cf, "ae": not cf, "e": zf, "ne": not zf, "a": not (cf or zf), "be": cf or zf, "p": pf, "np": not pf}[c]
    v = res & mask; zf = v == 0; sf = v >> (bits-1) & 1
    if k == "s": cf = (a & mask) < (b & mask); of = ((a ^ b) & (a ^ v)) >> (bits-1) & 1
    elif k == "a": cf = (a & mask) + (b & mask) > mask; of = (~(a ^ b) & (a ^ v)) >> (bits-1) & 1
    elif k == "c": cf = a; of = b
    else: cf = of = 0
    if c == "e": return zf
    if c == "ne": return not zf
    if c == "b": return cf
    if c == "ae": return not cf
    if c == "be": return cf or zf
    if c == "a": return not (cf or zf)
    if c == "l": return sf != of
    if c == "ge": return sf == of
    if c == "le": return zf or sf != of
    if c == "g": return not zf and sf == of
    if c == "s": return sf
    if c == "ns": return not sf
    p = bin(v & 255).count("1") % 2 == 0
    if c == "p": return p
    if c == "np": return not p
    raise Exception(c)
RN = {n: i for i, n in enumerate(["eax","ecx","edx","ebx","esp","ebp","esi","edi"])}
R16 = {n[1:]: i for n, i in RN.items()}
R8 = {"al":(0,0),"cl":(1,0),"dl":(2,0),"bl":(3,0),"ah":(0,8),"ch":(1,8),"dh":(2,8),"bh":(3,8)}
def trans(pc):
    src = []; a = pc; e = src.append; n = 0
    while True:
        i = next(md.disasm(bytes(mem[a:a+16]), a), None)
        if not i: raise Exception(f"bad code {a:x}")
        m = i.mnemonic; O = i.operands; a = i.address + i.size; n += 1
        def ea(o):
            q = o.mem; p = []
            if q.base: p.append(f"r[{RN[i.reg_name(q.base)]}]")
            if q.index: p.append(f"r[{RN[i.reg_name(q.index)]}]*{q.scale}")
            if q.disp or not p: p.append(str(q.disp & 0xffffffff if not p else q.disp))
            s = "+".join(p); return s if len(p) == 1 else f"({s} & 0xffffffff)"
        def g(k):
            o = O[k]
            if o.type == X86_OP_IMM: return str(o.imm & ((1 << 8*(o.size or 4)) - 1))
            if o.type == X86_OP_REG:
                x = i.reg_name(o.reg)
                if x in RN: return f"r[{RN[x]}]"
                if x in R16: return f"(r[{R16[x]}] & 0xffff)"
                return "(r[%d] >> %d & 255)" % R8[x]
            return f"L{o.size}({ea(o)})"
        def w(k, v):
            o = O[k]
            if o.type == X86_OP_REG:
                x = i.reg_name(o.reg)
                if x in RN: e(f"r[{RN[x]}] = ({v}) & 0xffffffff")
                elif x in R16: j = R16[x]; e(f"r[{j}] = r[{j}] & 0xffff0000 | ({v}) & 0xffff")
                else: j, sh = R8[x]; e(f"r[{j}] = r[{j}] & {0xffffffff ^ 255 << sh} | (({v}) & 255) << {sh}")
            else: e(f"S{o.size}({ea(o)}, {v})")
        def fl(k): o = O[k]; return ("LF" if o.size == 4 else "LD") + f"({ea(o)})"
        def sti(o): x = i.reg_name(o.reg); return int(x[3]) if "(" in x else 0
        def xr(o): return int(i.reg_name(o.reg)[3])
        def xs(k): return f"xm[{xr(O[k])}][0]" if O[k].type == X86_OP_REG else f"LF({ea(O[k])})"
        sz = O[0].size if O else 4
        if m in ("nop","wait","fnstcw","fldcw"): pass
        elif m in ("mov","movzx"): w(0, g(1))
        elif m == "movsx": w(0, f"sx({g(1)}, {O[1].size*8})")
        elif m == "lea": w(0, ea(O[1]))
        elif m == "push": e(f"t = {g(0)}"); e("r[4] -= 4"); e("S4(r[4], t)")
        elif m == "pop": e("t = L4(r[4])"); e("r[4] += 4"); w(0, "t")
        elif m == "leave": e("r[4] = r[5]"); e("r[5] = L4(r[4])"); e("r[4] += 4")
        elif m in ("add","sub","cmp"):
            e(f"a = {g(0)}; b = {g(1)}; t = a {'+' if m == 'add' else '-'} b"); e(f"flg('{'a' if m=='add' else 's'}', a, b, t, {sz})")
            if m != "cmp": w(0, "t")
        elif m in ("and","or","xor","test"):
            e(f"t = {g(0)} {dict(test='&',xor='^',or_='|').get(m, '|' if m=='or' else '&')} {g(1)}"); e(f"flg('l', 0, 0, t, {sz})")
            if m != "test": w(0, "t")
        elif m in ("inc","dec"): e(f"a = {g(0)}; t = a {'+-'[m=='dec']} 1; cf = cond('b') if F[0] != 'u' else 0"); e(f"flg('c', cf, t & {(1<<sz*8)-1} == {(1<<sz*8-1) if m=='inc' else (1<<sz*8-1)-1}, t, {sz})"); w(0, "t")
        elif m == "neg": e(f"b = {g(0)}; t = -b"); e(f"flg('s', 0, b, t, {sz})"); w(0, "t")
        elif m == "not": w(0, f"~{g(0)}")
        elif m in ("sbb","adc"):
            e(f"a = {g(0)}; b = {g(1)}; cf = 1 if cond('b') else 0; t = a {'-' if m=='sbb' else '+'} (b + cf)")
            e(f"flg('c', {'a < b + cf' if m=='sbb' else f't > {(1<<sz*8)-1}'}, 0, t, {sz})"); w(0, "t")
        elif m in ("shl","shr","sar"):
            e(f"a = {g(0)}; b = {g(1) if len(O) > 1 else 1} & 31")
            e({"shl": f"t = a << b; c = t >> {sz*8} & 1", "shr": "t = a >> b; c = (a << 1 >> b) & 1", "sar": f"t = sx(a, {sz*8}) >> b; c = (sx(a, {sz*8}) << 1 >> b) & 1"}[m])
            e(f"if b: flg('c', c, 0, t, {sz})"); w(0, "t")
        elif m == "imul":
            if len(O) == 1: e(f"t = sx(r[0], 32) * sx({g(0)}, 32)"); e("r[0] = t & 0xffffffff; r[2] = t >> 32 & 0xffffffff")
            else: w(0, f"sx({g(len(O)-2)}, {sz*8}) * sx({g(len(O)-1)}, {sz*8})")
        elif m == "mul": e(f"t = r[0] * {g(0)}"); e("r[0] = t & 0xffffffff; r[2] = t >> 32")
        elif m == "cdq": e("r[2] = 0xffffffff if r[0] >> 31 else 0")
        elif m == "idiv": e(f"a = sx(r[2], 32) << 32 | r[0]; b = sx({g(0)}, 32); q = abs(a) // abs(b); q = -q if (a < 0) != (b < 0) else q; r[0] = q & 0xffffffff; r[2] = (a - q*b) & 0xffffffff")
        elif m == "div": e(f"a = r[2] << 32 | r[0]; b = {g(0)}; r[0] = a // b & 0xffffffff; r[2] = a % b")
        elif m.startswith("set"): w(0, f"1 if cond('{m[3:]}') else 0")
        elif m.startswith("rep"):
            k = {"d": 4, "w": 2, "b": 1}[m[-1]]
            if "movs" in m: e(f"t = r[1]*{k}; mem[r[7]:r[7]+t] = mem[r[6]:r[6]+t]; r[6] += t; r[7] += t; r[1] = 0")
            else: e(f"t = r[1]; mem[r[7]:r[7]+t*{k}] = (r[0] & {(1<<8*k)-1}).to_bytes({k}, 'little') * t; r[7] += t*{k}; r[1] = 0")
        elif m == "call": e("r[4] -= 4"); e(f"t = {g(0)}"); e(f"S4(r[4], {a})"); e("return t"); break
        elif m == "ret": e("t = L4(r[4])"); e(f"r[4] += {4 + (O[0].imm if O else 0)}"); e("return t"); break
        elif m == "jmp": e(f"return {g(0)}"); break
        elif m[0] == "j": e(f"return {O[0].imm} if cond('{m[1:]}') else {a}"); break
        elif m == "fld": e(f"st.append(st[-{1+sti(O[0])}])" if O[0].type == X86_OP_REG else f"st.append({fl(0)})")
        elif m == "fild": e(f"st.append(float(sx(L{O[0].size}({ea(O[0])}), {O[0].size*8})))" if O[0].size < 8 else f"t = {ea(O[0])}; st.append(float(up('<q', mem[t:t+8])[0]))")
        elif m in ("fld1","fldz","fldpi"): e("st.append(%s)" % {"fld1":"1.0","fldz":"0.0","fldpi":"math.pi"}[m])
        elif m in ("fst","fstp"):
            if O[0].type == X86_OP_REG: e(f"st[-{1+sti(O[0])}] = st[-1]")
            else: e(("SF" if O[0].size == 4 else "SD") + f"({ea(O[0])}, st[-1])")
            if m == "fstp": e("st.pop()")
        elif m in ("fist","fistp"):
            e(f"S{'Q' if O[0].size == 8 else O[0].size}({ea(O[0])}, rne(st[-1]))")
            if m == "fistp": e("st.pop()")
        elif m == "fchs": e("st[-1] = -st[-1]")
        elif m == "fabs": e("st[-1] = abs(st[-1])")
        elif m in ("fsqrt","fsin","fcos"): e(f"st[-1] = math.{m[1:]}(st[-1])")
        elif m == "fsincos": e("t = st.pop(); st.append(math.sin(t)); st.append(math.cos(t))")
        elif m == "fpatan": e("t = st.pop(); st[-1] = math.atan2(st[-1], t)")
        elif m == "fxch": k = 1 + (sti(O[-1]) if O else 1); e(f"st[-1], st[-{k}] = st[-{k}], st[-1]")
        elif m == "fnstsw": w(0, "SW[0]")
        elif m == "frndint": e("st[-1] = float(rne(st[-1]))")
        elif m in ("fcom","fcomp","fcompp","ftst"):
            b = "0.0" if m == "ftst" else (fl(0) if O[0].type == X86_OP_MEM else f"st[-{1+sti(O[-1])}]") if O else "st[-2]"
            e(f"fcmp(st[-1], {b})")
            for _ in range({"fcompp": 2, "fcomp": 1}.get(m, 0)): e("st.pop()")
        elif re.fullmatch(r"f(i?)(add|subr|sub|mul|divr|div)(p?)", m):
            q = re.fullmatch(r"f(i?)(add|subr|sub|mul|divr|div)(p?)", m); d = 1
            if O and O[0].type == X86_OP_MEM: b = f"float(sx(L{O[0].size}({ea(O[0])}), {O[0].size*8}))" if q[1] else fl(0)
            else:
                j = max(sti(o) for o in O) if O else 1
                if q[3] or i.bytes[0] == 0xDC: d = 1 + j; b = "st[-1]"
                else: b = f"st[-{1+j}]"
            x, y = f"st[-{d}]", b
            if q[2] in ("subr","divr"): x, y = y, x
            e(f"st[-{d}] = " + (f"fdiv({x}, {y})" if "div" in q[2] else f"{x} {dict(add='+',sub='-',subr='-',mul='*')[q[2]]} {y}"))
            if q[3]: e("st.pop()")
        elif m == "movss":
            if O[0].type == X86_OP_MEM: e(f"SF({ea(O[0])}, xm[{xr(O[1])}][0])")
            elif O[1].type == X86_OP_MEM: e(f"xm[{xr(O[0])}] = [{xs(1)}, 0.0, 0.0, 0.0]")
            else: e(f"xm[{xr(O[0])}][0] = {xs(1)}")
        elif m in ("addss","subss","mulss","divss"): e(f"xm[{xr(O[0])}][0] = fr(" + (f"fdiv({xs(0)}, {xs(1)})" if m[0] == "d" else f"{xs(0)} {dict(a='+',s='-',m='*')[m[0]]} {xs(1)}") + ")")
        elif m == "rcpss": e(f"xm[{xr(O[0])}][0] = fr(fdiv(1.0, {xs(1)}))")
        elif m == "rsqrtss": e(f"t = {xs(1)}; xm[{xr(O[0])}][0] = fr(t ** -0.5) if t > 0 else math.inf")
        elif m == "sqrtss": e(f"xm[{xr(O[0])}][0] = fr(math.sqrt({xs(1)}))")
        elif m == "cvttss2si": w(0, f"int({xs(1)})")
        elif m == "cvtsi2ss": e(f"xm[{xr(O[0])}][0] = fr(float(sx({g(1)}, 32)))")
        elif m in ("comiss","ucomiss"): e(f"a = {xs(0)}; b = {xs(1)}; un = a != a or b != b; flg('u', 0, 0, (un or a < b, un or a == b, un), 4)")
        elif m in ("movaps","movups"):
            if O[0].type == X86_OP_MEM: e(f"t = {ea(O[0])}; mem[t:t+16] = pk('<4f', *xm[{xr(O[1])}])")
            elif O[1].type == X86_OP_REG: e(f"xm[{xr(O[0])}] = xm[{xr(O[1])}][:]")
            else: e(f"t = {ea(O[1])}; xm[{xr(O[0])}] = list(up('<4f', mem[t:t+16]))")
        elif m in ("movlps","movhps"):
            j = 0 if m == "movlps" else 2
            if O[0].type == X86_OP_MEM: e(f"t = {ea(O[0])}; mem[t:t+8] = pk('<2f', *xm[{xr(O[1])}][{j}:{j+2}])")
            else: e(f"t = {ea(O[1])}; xm[{xr(O[0])}][{j}:{j+2}] = up('<2f', mem[t:t+8])")
        elif m == "movhlps": e(f"xm[{xr(O[0])}][0:2] = xm[{xr(O[1])}][2:4]")
        elif m == "movlhps": e(f"xm[{xr(O[0])}][2:4] = xm[{xr(O[1])}][0:2]")
        elif m in ("addps","subps","mulps","xorps","andps","unpcklps","unpckhps","shufps"):
            d = f"xm[{xr(O[0])}]"; e(f"a = {d}")
            if O[1].type == X86_OP_REG: e(f"b = xm[{xr(O[1])}]")
            else: e(f"t = {ea(O[1])}; b = up('<4f', mem[t:t+16])")
            if m == "shufps": k = O[2].imm; e(f"{d} = [a[{k&3}], a[{k>>2&3}], b[{k>>4&3}], b[{k>>6&3}]]")
            elif m == "unpcklps": e(f"{d} = [a[0], b[0], a[1], b[1]]")
            elif m == "unpckhps": e(f"{d} = [a[2], b[2], a[3], b[3]]")
            elif m in ("xorps","andps"): e(f"{d} = list(up('<4f', bytes([p {'^' if m[0]=='x' else '&'} q for p, q in zip(pk('<4f', *a), pk('<4f', *b))])))")
            else: e(f"{d} = [fr(p {dict(a='+',s='-',m='*')[m[0]]} q) for p, q in zip(a, b)]")
        else: e(f"raise Exception('unimpl {i.address:x} {m} {i.op_str}')"); break
        if n > 200 or a in hooks: e(f"return {a}"); break
    code = "def _blk():\n  " + "\n  ".join(src); exec(compile(code, f"blk_{pc:x}", "exec"), globals()); return globals()["_blk"]
def call(addr, *args, **regs):
    for k, v in regs.items(): r[RN[k]] = v & 0xffffffff
    r[4] = STACK
    for v in reversed(args): r[4] -= 4; S4(r[4], v if isinstance(v, int) else up("<I", pk("<f", v))[0])
    r[4] -= 4; S4(r[4], 0xDEAD); pc = addr
    while pc != 0xDEAD:
        h = hooks.get(pc)
        if h: n = h(lambda k: L4(r[4] + 4*k)) or 0; pc = L4(r[4]); r[4] += 4 + n; continue
        b = blocks.get(pc)
        if not b: b = blocks[pc] = trans(pc)
        pc = b()
    return r[0]
# ---- ゲーム環境
CAR = 0x21c820
def h_ftol(a): v = st.pop(); t = int(v) if math.isfinite(v) else 0; r[0] = t & 0xffffffff; r[2] = t >> 32 & 0xffffffff
def h_load(a):
    n = bytes(mem[a(2):a(2)+80]).split(b"\0")[0].decode().split("\\", 1)[1].replace("\\", "/"); d = open(os.path.join(ROOT, "extracted", n), "rb").read(); mem[a(1):a(1)+len(d)] = d; r[0] = len(d)
hooks[0xe5844] = h_ftol; hooks[0xa2b30] = h_load; hooks[0xc7a00] = lambda a: None; hooks[0x28290] = lambda a: None
LOG = []
for q, n in ((0x11090, 8), (0x9fc80, 0), (0x43390, 0), (0x1a380, 0), (0x1ad80, 0), (0x1b3d0, 0), (0x1b9b0, 0), (0x1c3c0, 0), (0x47900, 0), (0x84940, 0), (0x258d0, 0), (0x1c080, 0), (0x95ea0, 0), (0x960f0, 0)):
    hooks[q] = (lambda q, n: lambda a: (LOG.append((q, a(1), a(2))), n)[1])(q, n)
def h_f0(a): st.append(0.0)
for q in (0x3bf20, 0x3bb90, 0x3b400): hooks[q] = h_f0
CITY = {"AC": 0, "LV": 1, "SA": 2}
def boot(city):
    S4(0x2bb300, HEAP); S4(HEAP + 0x840, 0); S4(0x222b10, HEAP + 0x2000); S4(0x220b54, HEAP + 0x4000); S4(0x2ba384, 1)
    for k in range(4): SF(0x20cad0 + 20*k, 1.0)
    S4(0x2ba394, city); S4(0x2ba38c, 0); S4(0x2ba380, 0); call(0x29f40, city)
def pad(steer=128, acc=0, brk=0, bits=0):
    """steer 0..255(128=中立)、bits: 1=Dギア 2=Rギア 4=ホップ。押下エッジは 0x7a3c0 と同じ計算"""
    S1(0x2ba26a, steer); S1(0x2ba26b, acc); S1(0x2ba26c, brk)
    for k, b in ((0x26e, 1), (0x276, 2), (0x286, 4)):
        p = 0x2ba000 + k; o = L2(p); v = 1 if bits & b else 0; S2(p + 6, o); S2(p, v); S2(p + 2, v & ~o); S2(p + 4, o & ~v)
def cf(o): return LF(CAR + o)
def ci(o): return sx(L4(CAR + o), 32)
def step(): st.clear(); LOG.clear(); call(0x23850)
def clip(name, k):
    p = os.path.join(ROOT, "extracted", "Media", "Replay"); c = open(f"{p}/RPY_CAR_{name}.bin", "rb").read()[k*0x460:(k+1)*0x460]; d = open(f"{p}/RPY_DATA_{name}.bin", "rb").read()
    t = open(f"{p}/recChgDataEnd{name[4:]}.bin", "rb").read()
    f0, = struct.unpack_from("<I", t, 40*(k+1)); car, = struct.unpack_from("<I", c)
    boot(CITY[name[4:6]]); S4(0x2ba380, car); call(0x22fa0); keep = [(o, L4(CAR + o)) for o in (0x2c, 0x30, 0x74, 0x78, 0x7c, 0x80)]; mem[CAR:CAR+0x450] = c[0x10:]
    for o, v in keep: S4(CAR + o, v)   # 0x7AEC0: ポインターだけは今の値を残す
    return car, f0, lambda f: struct.unpack_from("<4B", d, 80 + 4*f), keep   # RPY_DATAは80バイトのヘッダー付き
def show(f): return f"{f:4d} pos {cf(0x84):9.2f} {cf(0x88):9.2f} {cf(0x8c):9.2f} yaw {ci(0x94)&0xffff:5d} dir {ci(0x110)&0xffff:5d} v {cf(0x180):7.3f} vy {cf(0x124):6.2f} rpm {cf(0x17c):6.0f} gear {ci(0x144)} dash {ci(0x3d4)}/{ci(0x3d8)} hop {ci(0x3e0)}/{cf(0x3e4):.0f} gnd {[ci(0x1c4+0x84*i) for i in range(4)]}"
if __name__ == "__main__":
    if sys.argv[1] == "replay":
        car, f0, inp, keep = clip(sys.argv[2], int(sys.argv[3])); n = int(sys.argv[4]) if len(sys.argv) > 4 else 60; s = int(sys.argv[5]) if len(sys.argv) > 5 else 5
        print("car", car, "frame0", f0, "ptr", [hex(v) for _, v in keep]); print(show(0))
        for f in range(n):
            a = inp(f0 + f); pad(*a); step()
            if (f + 1) % s == 0: print(show(f + 1), a)
