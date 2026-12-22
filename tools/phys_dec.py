"""物理解析用の簡易デコンパイラ (x86 int + x87 + SSE scalar -> 疑似C)。
usage: phys_dec.py ADDR [reg=&car_0 a1=&car_0 ...]  (レジスタ/スタック引数の既知値)
'~' 付きの条件は前ブロックの比較結果(その時点の値)。
基本ブロック単位で式をまとめるだけで、構造化はしない。出力は読解補助であり正本は逆アセンブル。
別名: car_XX = 0x21C820+XX、w0..w3_XX = 車輪 (0x21C9E4 + 0x84*i)
"""
import sys, re, struct, os, bisect
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from phys_dis import X, rd, f32, f64, lines, starts
from capstone import *
from capstone.x86 import *
md = Cs(CS_ARCH_X86, CS_MODE_32); md.detail = True
S = set(starts(lines()))
R32 = ["eax","ecx","edx","ebx","esi","edi","ebp"]
SUB = {"ax":"eax","al":"eax","ah":"eax","cx":"ecx","cl":"ecx","ch":"ecx","dx":"edx","dl":"edx","dh":"edx","bx":"ebx","bl":"ebx","bh":"ebx","si":"esi","di":"edi","bp":"ebp"}
XM = [f"xmm{i}" for i in range(8)]
RO = (0x12a260, 0x1bb650)
def decode(a):
    b = rd(a, 16)
    return next(md.disasm(b, a), None) if b else None
_rn = {}
def retn(f):
    if f in _rn: return _rn[f]
    _rn[f] = 0; seen = set(); st = [f]; n = 0
    while st and n < 4000:
        a = st.pop()
        while a not in seen:
            seen.add(a); i = decode(a); n += 1
            if not i: break
            if i.mnemonic == "ret":
                _rn[f] = i.operands[0].imm if i.operands else 0; return _rn[f]
            if i.mnemonic == "jmp":
                if i.operands[0].type == X86_OP_IMM: a = i.operands[0].imm; continue
                break
            if i.mnemonic[0] == "j": st.append(i.operands[0].imm)
            a += i.size
    return 0
def gname(va):
    if 0x21c9e4 <= va < 0x21c9e4 + 0x84*4: return "w%d_%X" % divmod(va - 0x21c9e4, 0x84)
    if 0x21c820 <= va < 0x21cc80: return f"car_{va-0x21c820:X}"
    return f"g_{va:x}"
def fl(v):
    s = f"{v:.7g}"; return s if any(c in s for c in ".en") else s + ".0"
class Dec:
    def __init__(s, f, reg):
        s.f = f; s.init = reg; s.tn = 0; s.cfg()
    def cfg(s):
        s.ins = {}; lead = {s.f}; st = [s.f]; s.succ = {}
        while st:
            a = st.pop()
            while a not in s.ins:
                i = decode(a)
                if not i: break
                s.ins[a] = i; m = i.mnemonic; nx = a + i.size
                if m == "ret": break
                if m == "jmp":
                    o = i.operands[0]
                    if o.type == X86_OP_IMM:
                        if o.imm in S and o.imm != s.f: s.succ[a] = []; break
                        s.succ[a] = [o.imm]; lead.add(o.imm); a = o.imm; continue
                    t = []
                    if o.type == X86_OP_MEM and o.mem.index:
                        k = 0
                        while k < 64:
                            v = struct.unpack("<I", rd(o.mem.disp + 4*k, 4))[0]
                            if not (s.f - 0x2000 <= v < s.f + 0x8000) or (o.mem.disp + 4*k) in s.ins: break
                            t.append(v); k += 1
                    s.succ[a] = t; lead.update(t); st += t; break
                if m[0] == "j":
                    s.succ[a] = [i.operands[0].imm, nx]; lead.update(s.succ[a]); st.append(i.operands[0].imm)
                a = nx
        s.blocks = {}
        for l in sorted(lead):
            if l not in s.ins: continue
            b = []; a = l
            while a in s.ins:
                b.append(s.ins[a]); nx = a + s.ins[a].size
                if a in s.succ or s.ins[a].mnemonic == "ret": break
                a = nx
                if a in lead: break
            e = b[-1]
            s.blocks[l] = (b, s.succ.get(e.address, [] if e.mnemonic == "ret" else [e.address + e.size]))
        # liveness
        use = {}; de = {}
        for l, (b, _) in s.blocks.items():
            u = set(); d = set()
            for i in b:
                r, w = i.regs_access(); r = {SUB.get(i.reg_name(q), i.reg_name(q)) for q in r}; w0 = {i.reg_name(q) for q in w}
                w = {q for q in w0 if q in R32 or q in XM}
                if i.mnemonic in ("push",) : r -= {"esp"}
                if i.mnemonic in ("xor","sub") and len(i.operands) == 2 and i.op_str.split(", ")[0] == i.op_str.split(", ")[-1]: r = set()
                if i.mnemonic == "call": w = {"ecx","edx","eax", *XM}; r |= {"ecx","edx"} & set()
                if i.mnemonic in ("mulss","addss","subss","divss"): r |= w
                u |= {q for q in r if q in R32 or q in XM} - d; d |= w
            use[l] = u; de[l] = d
        s.live = {l: set() for l in s.blocks}; ch = True
        lin = {l: set() for l in s.blocks}
        while ch:
            ch = False
            for l, (b, sc) in s.blocks.items():
                o = set().union(*[lin.get(q, set()) for q in sc]) if sc else set()
                n = use[l] | (o - de[l])
                if n != lin[l] or o != s.live[l]: lin[l] = n; s.live[l] = o; ch = True
    # ---- state
    def tmp(s, e):
        s.tn += 1; n = f"t{s.tn}"; s.out.append(f"{n} = {e}"); return n
    def spill(s, pred):
        for d in (s.r, s.x):
            for k, e in list(d.items()):
                if e != k and pred(e): d[k] = s.tmp(e)
        for k, e in enumerate(s.fp):
            if pred(e): s.fp[k] = s.tmp(e)
        for k, e in list(s.loc.items()):
            if pred(e): del s.loc[k]
    def memtxt(s, i, o):
        m = o.mem; b = i.reg_name(m.base) if m.base else None; x = i.reg_name(m.index) if m.index else None; d = m.disp
        if b == "esp" and not x:
            return s.lname(s.sp + d)
        if b == "ebp" and s.ebpf is not None and not x: return s.lname(s.ebpf + d)
        p = []
        if b == "esp": p.append(f"&{s.lname(s.sp + d)}"); d = 0
        elif b: p.append(s.r[b])
        if x: p.append(f"{s.r[x]}*{m.scale}" if m.scale > 1 else s.r[x])
        if not p: return gname(d & 0xffffffff)
        if len(p) == 1:
            k = re.fullmatch(r"(&?)(g|car|w\d)_([0-9a-fA-F]+)", p[0])
            if k and k[1]:
                va = {"g": 0, "car": 0x21c820}.get(k[2], 0x21c9e4 + 0x84*int(k[2][1]) if k[2][0] == "w" else 0) + int(k[3], 16); return gname(va + d)
        if d > 0x10000: p.insert(0, gname(d)); d = 0
        t = "+".join(p)
        if d: t += f"{'+' if d > 0 else '-'}{abs(d):#x}"
        return f"[{t}]"
    def lname(s, o):
        return f"a{o//4}" if o >= 4 and o % 4 == 0 else f"L{-o:x}" if o < 0 else f"Lp{o:x}"
    def rv(s, i, o, fp=False, w=4):
        if o.type == X86_OP_REG:
            n = i.reg_name(o.reg)
            if n in s.r: return s.r[n]
            if n in SUB: 
                e = s.r[SUB[n]]; return f"{e}.{n}" if n[-1] in "lh" or len(n) == 2 else e
            if n in XM: return s.x[n]
            if n.startswith("st"): return s.st(int(n[3]) if "(" in n else 0)
            if n == "esp": return f"&{s.lname(s.sp)}"
            return n
        if o.type == X86_OP_IMM:
            v = o.imm & 0xffffffff
            if 0x12a260 <= v < 0x351000: 
                q = rd(v, 60)
                if q and re.match(rb"[ -~]{4,}\0", q): return '"' + q.split(b"\0")[0].decode() + '"'
                return "&" + gname(v)
            f = struct.unpack("<f", struct.pack("<I", v))[0]
            if (v & 0xffff) == 0 and 1e-4 < abs(f) < 1e8 and v > 0x30000000: return fl(f)
            if 0x30000000 < v < 0x50000000 and 1e-4 < abs(f) < 1e8: return fl(f)
            if v >= 0xffff0000: return str(v - (1 << 32))
            return str(v) if v < 1024 else hex(v)
        va = o.mem.disp
        if not o.mem.base and not o.mem.index and RO[0] <= va < RO[1] and (fp or i.mnemonic.endswith("ss")):
            v = f64(va) if o.size == 8 else f32(va)
            if v is not None: return fl(v)
        t = s.memtxt(i, o)
        if t in s.loc: return s.loc[t]
        return t + ("" if o.size == 4 else f".{ {1:'b',2:'h',8:'q',16:'x'}.get(o.size, o.size)}")
    def wr(s, i, o, e):
        if o.type == X86_OP_REG:
            n = i.reg_name(o.reg)
            if len(e) > 110: e = s.tmp(e)
            if n in s.r: s.r[n] = e
            elif n in SUB: s.r[SUB[n]] = f"INS({s.r[SUB[n]]},{n},{e})" if len(s.r[SUB[n]]) < 40 else s.tmp(f"INS({s.r[SUB[n]]},{n},{e})")
            elif n in XM: s.x[n] = e
            elif n.startswith("st"): s.setst(int(n[3]) if "(" in n else 0, e)
            return
        t = s.memtxt(i, o); sz = "" if o.size == 4 else f".{ {1:'b',2:'h',8:'q',16:'x'}.get(o.size, o.size)}"
        m = re.search(r"([+-]0x[0-9a-f]+)\]$", t)
        pat = re.escape(t) + r"(?![0-9A-Za-z])"
        if m: pat += "|" + re.escape(m[1] + "]")
        s.spill(lambda q: re.search(pat, q) is not None)
        s.out.append(f"{t}{sz} = {e}")
        if re.fullmatch(r"L[0-9a-f]+|a\d+", t) and len(e) < 60 and not sz and t not in e: s.loc[t] = e
        else: s.loc.pop(t, None)
    def st(s, k):
        while len(s.fp) <= k: s.fp.insert(0, "ST?")
        return s.fp[-1 - k]
    def setst(s, k, e):
        s.st(k); s.fp[-1 - k] = e
    def push(s, e):
        if len(e) > 110: e = s.tmp(e)
        s.fp.append(e)
    def pop(s): s.st(0); return s.fp.pop()
    @staticmethod
    def bop(a, op, b):
        if op == "-" :
            m = re.fullmatch(r"\((RCP\((.*)\)) \+ \1\)", a)
            if m and b == f"(({m[2]} * {m[1]}) * {m[1]})": return f"(1/{m[2]})"
        if op == "*":
            if b == "1.0": return a
            m = re.fullmatch(r"\(1/(.*)\)", b)
            if m and re.fullmatch(r"[\w\[\]+.*-]+", m[1]): return f"({a} / {m[1]})"
        if b == "0.0" and op in "+-": return a
        return f"({a} {op} {b})"
    COND = {"je":"==","jne":"!=","jl":"<","jge":">=","jg":">","jle":"<=","jb":"<u","jae":">=u","ja":">u","jbe":"<=u","js":"<0","jns":">=0"}
    def cond(s, j):
        k = s.flag
        if not k: return f"{j}?"
        if k[0] == "f":
            a, b, mk = k[1:]
            T = {(0x41,"jne"):"<=",(0x41,"je"):">",(0x41,"jp"):">",(0x41,"jnp"):"<=",(5,"jp"):">=",(5,"jnp"):"<",(5,"jne"):"<",(5,"je"):">=",(1,"jne"):"<",(1,"je"):">=",(0x44,"jp"):"!=",(0x44,"jnp"):"==",(0x44,"jne"):"==",(0x44,"je"):"!="}
            return f"{a} {T.get((mk,j), f'?{mk:x}{j}?')} {b}"
        a, b = k[1:]
        if k[0] == "t":
            e = a if a == b else f"({a} & {b})"
            if j in s.COND: 
                c = s.COND[j]; return f"{e} {c}" if c.endswith("0") else f"{e} {c} 0"
        if k[0] == "a" and j in s.COND: c = s.COND[j]; return f"{a} {c}" + ("" if c.endswith("0") else " 0")
        return f"{a} {s.COND.get(j, j)} {b}"
    def retfp(s, a):
        n = 0
        while n < 40:
            i = decode(a); n += 1
            if not i or i.mnemonic in ("call",): return False
            m = i.mnemonic
            if m == "ret": return s.f in FPRET
            if m[0] == "f" and m not in ("fnstcw","fldcw"):
                return m not in ("fld","fild","fld1","fldz","fldpi")
            if m == "jmp":
                if i.operands[0].type != X86_OP_IMM: return False
                a = i.operands[0].imm; continue
            a += i.size
        return False
    def run(s):
        sp0 = {s.f: (0, 0, None)}; st = [s.f]; res = {}; cin = {s.f: {k: v for k, v in s.init.items() if k in R32}}; lim = 0; fl0 = {}
        while st:
            l = st.pop(); lim += 1
            if l not in s.blocks or lim > 20000: continue
            s.sp, d, s.ebpf = sp0[l]
            s.r = {k: k for k in R32}; s.x = {k: k for k in XM}; s.fp = [f"s{k}" for k in range(d)]; s.loc = {}; s.out = []; s.flag, s.fcm = fl0.get(l, (None, None)); s.args = []
            s.r.update(cin[l])
            if l == s.f: s.loc.update({k: v for k, v in s.init.items() if k not in R32})
            b, sc = s.blocks[l]; tail = None
            for i in b:
                tail = s.step(i) or tail
            lv = s.live[l]; co = {k: e for k, e in s.r.items() if re.fullmatch(r"&(car|w\d|g)_\w+", e)}
            # flush
            asg = [(k, e) for k, e in list(s.r.items()) + list(s.x.items()) if k in lv and e != k and cin[l].get(k) != e]
            asg += [(f"s{k}", e) for k, e in enumerate(s.fp) if e != f"s{k}"]
            fin = []
            while asg:
                for n, (k, e) in enumerate(asg):
                    if not any(re.search(rf"\b{k}\b", q) for j, (_, q) in enumerate(asg) if j != n):
                        fin.append(f"{k} = {e}"); asg.pop(n); break
                else:
                    k, e = asg[0]; t = s.tmp(k); asg = [(a, re.sub(rf"\b{k}\b", t, q)) for a, q in asg]
            if tail and any(True for _ in fin) and tail.startswith("if"):
                # 条件は旧値で評価されるので代入前に書く
                fin = [f"cond = {tail[3:].split(' goto')[0]}"] + fin if any(re.search(rf"\b{f.split(' = ')[0]}\b", tail) for f in fin) else fin
                if fin and fin[0].startswith("cond"): tail = "if cond goto" + tail.split(" goto")[1]
            res[l] = s.out + fin + ([tail] if tail else [])
            tl = lambda z: tuple('~' + str(v) if isinstance(v, str) and n and v[:1] != '~' and not re.fullmatch(r'-?[\d.x]+', v) else v for n, v in enumerate(z)) if z else z
            fm = tuple('~' + v if v[:1] != '~' and not re.fullmatch(r'-?[\d.]+', v) else v for v in s.fcm) if s.fcm else None
            for q in reversed(sc):
                fl0.setdefault(q, (tl(s.flag), fm))
                if q not in sp0: sp0[q] = (s.sp, len(s.fp), s.ebpf); cin[q] = dict(co); st.append(q)
                else:
                    n = {k: e for k, e in cin[q].items() if co.get(k) == e}
                    if n != cin[q]: cin[q] = n; st.append(q)
        ks = sorted(res); tg = set()
        for l in ks:
            for t in res[l]:
                tg.update(re.findall(r"goto ([0-9a-f]+)", t))
        sys.stdout.reconfigure(encoding='utf-8'); print(f"==== {s.f:x} ret {retn(s.f)}")
        for n, l in enumerate(ks):
            if f"{l:x}" in tg: print(f"{l:x}:")
            elif True: print(f" -- {l:x}")
            for t in s.dead(res[l], res): print("   ", t)
            sc = s.blocks[l][1]; nx = ks[n+1] if n + 1 < len(ks) else None
            if len(sc) == 1 and sc[0] != nx and not (res[l] and "goto" in res[l][-1]): print(f"    goto {sc[0]:x}")
    def dead(s, L, res):
        if not hasattr(s, "alltxt"): s.alltxt = "\n".join("\n".join(q) for q in res.values())
        o = []
        for t in L:
            m = re.match(r"(L[0-9a-f]+|a\d+|t\d+)(\.\w+)? = ", t)
            if m and "call" not in t and len(re.findall(rf"\b{m[1]}\b", s.alltxt)) - len(re.findall(rf"(?m)^{m[1]}(?:\.\w+)? = ", s.alltxt)) == 0: continue
            o.append(t)
        return o
    def step(s, i):
        m = i.mnemonic; O = i.operands; g = lambda k, fp=False: s.rv(i, O[k], fp)
        if m.startswith("rep") : 
            s.out.append(f"REP {i.mnemonic} dst={s.r['edi']} src={s.r['esi']} n={s.r['ecx']} val={s.r['eax']}"); s.r["ecx"] = "0"; s.r["esi"]="esi_end"; s.r["edi"]="edi_end"; return
        if m == "nop": return
        if m == "mov" or m in ("movss","movaps","movups"):
            s.wr(i, O[0], g(1)); return
        if m in ("movzx","movsx"):
            s.wr(i, O[0], f"{'u' if m=='movzx' else 's'}{O[1].size*8}({g(1)})"); return
        if m == "lea":
            t = s.memtxt(i, O[1]); s.wr(i, O[0], t[1:-1] if t[0] == "[" and "*" not in t and t.count("+") + t.count("-") == 0 else ("(" + t[1:-1] + ")" if t[0] == "[" else "&" + t)); return
        if m == "push":
            e = g(0); s.sp -= 4; s.args.append(e); s.loc[s.lname(s.sp)] = e; s.out.append(f"{s.lname(s.sp)} = {e}"); return
        if m == "pop":
            s.wr(i, O[0], i.reg_name(O[0].reg)); s.sp += 4; return
        if m == "ret":
            v = s.r["eax"]; return "return" + (f" eax={v}" if v != "eax" else "") + (f" st0={s.fp[-1]}" if s.fp else "")
        if m == "call":
            t = O[0]; n = f"{t.imm:x}" if t.type == X86_OP_IMM else g(0); rn = retn(t.imm) if t.type == X86_OP_IMM else 0
            rg = [f"{k}={s.r[k]}" for k in ("eax","ecx","edx","esi","edi","ebx") if s.r[k] != k]
            if s.fp: s.out.append("!! fp stack at call: " + ", ".join(s.fp)); s.fp = []
            rf = s.retfp(i.address + i.size)
            s.spill(lambda q: re.search(r"\[|\b(g|car|w\d)_|\bL[0-9a-f]|\ba\d", q) is not None and not re.fullmatch(r"&\w+", q))
            s.tn += 1; r = f"r{s.tn}"
            if rf: s.out.append(f"f{r} = call_{n}({', '.join(reversed(s.args[-6:]))}) {{{', '.join(rg)}}}"); s.fp.append("f" + r)
            else: s.out.append(f"{r} = call_{n}({', '.join(reversed(s.args[-6:]))}) {{{', '.join(rg)}}}")
            s.r["eax"] = r; s.r["ecx"] = "ecx?"; s.r["edx"] = "edx?"; s.x = {k: k + "?" for k in XM}
            s.sp += rn; s.loc = {}
            if rn: s.args = s.args[:-(rn//4)] if rn//4 else s.args
            return
        if m == "jmp":
            if O[0].type == X86_OP_IMM:
                if O[0].imm in S and O[0].imm != s.f: return f"tailcall_{O[0].imm:x}" + "{" + ", ".join(f"{k}={v}" for k, v in s.r.items() if k != v) + "}"
                return f"goto {O[0].imm:x}"
            return f"switch({g(0)}) " + ", ".join(f"{k}: goto {v:x}" for k, v in enumerate(s.succ.get(i.address, [])))
        if m[0] == "j": return f"if {s.cond(m)} goto {O[0].imm:x}"
        if m in ("add","sub") and O[0].type == X86_OP_REG and i.reg_name(O[0].reg) == "esp":
            v = O[1].imm; s.sp += v if m == "add" else -v
            if m == "add": s.args = s.args[:-(v//4)] if v//4 and v//4 <= len(s.args) else []
            return
        if m == "and" and O[0].type == X86_OP_REG and i.reg_name(O[0].reg) == "esp": return
        if m in ("add","sub","and","or","xor","imul","shl","sar","shr","adc","sbb"):
            if m == "imul" and len(O) == 3: s.wr(i, O[0], f"({g(1)} * {g(2)})"); return
            if m == "imul" and len(O) == 1: s.r["edx"] = f"HI({s.r['eax']}*{g(0)})"; s.r["eax"] = f"({s.r['eax']} * {g(0)})"; return
            a, b = g(0), g(1)
            if m in ("xor","sub") and a == b: e = "0"
            elif m == "and" and b == "0x7fffffff": e = f"fabs({a})"
            elif m == "sbb": e = f"SBB({a},{b},{s.flag})"
            else: e = f"({a} {dict(add='+',sub='-',xor='^',imul='*',shl='<<',sar='>>',shr='>>u',adc='+c')[m] if m not in ('and','or') else '&|'[m=='or']} {b})"
            if a == "&" and 0: pass
            s.wr(i, O[0], e); s.flag = ("a", e if len(e) < 60 else "res", "0"); 
            if m == "sub": s.flag = ("c", a, b)
            return
        if m in ("inc","dec"):
            e = f"({g(0)} {'+-'[m=='dec']} 1)"; s.wr(i, O[0], e); s.flag = ("a", e if O[0].type == X86_OP_REG else g(0), "0"); return
        if m in ("neg","not"): e = f"{'-~'[m=='not']}{g(0)}"; s.wr(i, O[0], e); s.flag = ("a", e, "0"); return
        if m == "cmp": s.flag = ("c", g(0), g(1)); return
        if m == "test":
            if O[0].type == X86_OP_REG and i.reg_name(O[0].reg) == "ah" and s.fcm and O[1].type == X86_OP_IMM: s.flag = ("f", *s.fcm, O[1].imm); return
            s.flag = ("t", g(0), g(1)); return
        if m == "cdq": s.r["edx"] = f"SGN({s.r['eax']})"; return
        if m in ("idiv","div"): a = s.r["eax"]; b = g(0); s.r["eax"] = f"({a} / {b})"; s.r["edx"] = f"({a} % {b})"; return
        if m.startswith("set"): s.wr(i, O[0], f"({s.cond('j'+m[3:])})"); return
        if m.startswith("cmov"): a, b = g(0), g(1); s.wr(i, O[0], f"({s.cond('j'+m[4:])} ? {b} : {a})"); return
        # x87
        if m in ("fld","fild"): s.push(g(0, True) if m == "fld" else f"(float){g(0)}"); return
        if m == "fld1": s.push("1.0"); return
        if m == "fldz": s.push("0.0"); return
        if m == "fldpi": s.push("PI"); return
        if m in ("fst","fstp","fist","fistp"):
            e = s.st(0)
            if O and not (O[0].type == X86_OP_REG and i.reg_name(O[0].reg) in ("st(0)","st")): s.wr(i, O[0], e if m[1] == "s" else f"(int){e}")
            if m[-1] == "p": s.pop()
            return
        if m in ("fchs","fabs","fsqrt","fsin","fcos"):
            e = s.st(0); s.setst(0, {"fchs": f"-{e}"}.get(m, f"{m[1:] if m!='fabs' else 'fabs'}({e})")); return
        if m == "fsincos": e = s.pop(); s.push(f"sin({e})"); s.push(f"cos({e})"); return
        if m == "fpatan": a = s.pop(); b = s.pop(); s.push(f"atan2({b}, {a})"); return
        if m == "fxch": k = int(i.reg_name(O[-1].reg)[3]) if O else 1; a, b = s.st(0), s.st(k); s.setst(0, b); s.setst(k, a); return
        if m in ("fnstsw","wait","fnstcw","fldcw"): return
        q = re.fullmatch(r"f(i?)(add|sub|subr|mul|div|divr)(p?)", m)
        if q:
            op = {"add":"+","sub":"-","subr":"-","mul":"*","div":"/","divr":"/"}[q[2]]; rev = q[2][-1] == "r" and q[2] != "r"
            if O and O[0].type == X86_OP_MEM: a, b, dst = s.st(0), g(0, True), 0; b = f"(float){b}" if q[1] else b
            elif q[3]: k = int(i.reg_name(O[0].reg)[3]) if O and "(" in i.reg_name(O[0].reg) else 1; a, b, dst = s.st(k), s.st(0), k
            else:
                nm = [int(i.reg_name(o.reg)[3]) if "(" in i.reg_name(o.reg) else 0 for o in O]
                if len(nm) == 1: # capstone: 'fadd st(1)' は D8形(st0)か DC形か opcode で判別
                    k = nm[0]
                    if i.bytes[0] == 0xDC: a, b, dst = s.st(k), s.st(0), k
                    else: a, b, dst = s.st(0), s.st(k), 0
                else: a, b, dst = s.st(nm[0]), s.st(nm[1]), nm[0]
            if rev: a, b = b, a
            e = s.bop(a, op, b)
            if len(e) > 110: e = s.tmp(e)
            s.setst(dst, e)
            if q[3]: s.pop()
            return
        if m in ("fcom","fcomp","fcompp","fucom","fucomp","fucompp","ftst"):
            a = s.st(0)
            if m == "ftst": b = "0.0"
            elif O: b = g(0, True)
            else: b = s.st(1)
            s.fcm = (a, b)
            if m.endswith("pp"): s.pop(); s.pop()
            elif m.endswith("p"): s.pop()
            return
        # sse
        if m in ("mulss","addss","subss","divss","minss","maxss"):
            a, b = g(0), g(1); op = {"m":"*","a":"+","s":"-","d":"/"}.get(m[0])
            e = f"{m[:3]}({a}, {b})" if m[:3] in ("min","max") else s.bop(a, op, b)
            s.wr(i, O[0], e); return
        if m == "rcpss": s.wr(i, O[0], f"RCP({g(1)})"); return
        if m == "rsqrtss": s.wr(i, O[0], f"RSQ({g(1)})"); return
        if m == "sqrtss": s.wr(i, O[0], f"sqrt({g(1)})"); return
        if m in ("cvtsi2ss",): s.wr(i, O[0], f"(float){g(1)}"); return
        if m in ("cvttss2si","cvtss2si"): s.wr(i, O[0], f"({m}){g(1)}"); return
        if m in ("comiss","ucomiss"): s.flag = ("c", g(0), g(1)); return
        if m in ("xorps","pxor") and i.op_str.split(", ")[0] == i.op_str.split(", ")[1]: s.wr(i, O[0], "0.0"); return
        s.out.append(f"asm {m} {i.op_str}" + "   ; " + ", ".join(s.rv(i, o) for o in O))
        if O and O[0].type == X86_OP_REG and i.reg_name(O[0].reg) in XM: s.x[i.reg_name(O[0].reg)] = s.tmp(f"ASM_{m}")
FPRET = set()
if __name__ == "__main__":
    a = int(sys.argv[1], 16); reg = {}
    for q in sys.argv[2:]:
        k, v = q.split("="); reg[k] = v
    Dec(a, reg).run()
