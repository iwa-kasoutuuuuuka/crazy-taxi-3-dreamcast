"""客の持ち物 (0x975C0 の物) の始まり、置き場所、音を元コードと比べる。tools/passenger_check.py を読み、比べる所を足して動かす。
usage: hold_check.py DLL ac|lv|sa [RIDES=6] [SEED=1] [TYPE] [-v]     TYPE = 全ての回をこの種別 (60..106) で行う"""
import sys, os
d = os.path.dirname(os.path.abspath(__file__))
while not os.path.isdir(os.path.join(d, "extracted")): d = os.path.dirname(d)
sys.path[:0] = [os.path.join(d, "tools")]; f = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "passenger_check.py"); s = open(f, encoding="utf-8").read()
typ = int(sys.argv[5]) if len(sys.argv) > 5 and sys.argv[5].isdigit() else 0
def sub(a, b):
    global s; assert s.count(a) == 1, (s.count(a), a); s = s.replace(a, b)
if 'ALONE PROP"' not in s: sub('NUDGE ALONE".split()', 'NUDGE ALONE PROP".split()')
sub("    pool = [0x11D8000]\n", """    live = []; new0 = H[0x88720]
    def new(a):
        if a(2) != 0x975c0: return new0(a)
        n = 0x11D9000 + 0x100*(len(live) and max((x[0] - 0x11D9000)//0x100 for x in live) + 1); assert n < 0x11DC000; E.mem[n:n + 0x100] = bytes(0x100); live.append([n, 1]); r[0] = n; return 8
    H[0x88720] = new; del0 = H[0x88860]
    def dele(a):
        k = [x for x in live if x[0] == a(1)]
        if not k: return del0(a)
        live.remove(k[0]); return 4
    H[0x88860] = dele; H[0x95730] = lambda a: 0
    pool = [0x11D8000]
""")
sub("0x11DF000 else pool[0]", "0x11D9000 else pool[0]")
sub("lib.pgStep(C.byref(w), C.byref(g)); drain(); ev = []\n", """lib.pgStep(C.byref(w), C.byref(g)); drain(); ev = []
        want = [(L4(x[0] + 0x60), L4(x[0] + 0x78), L4(x[0] + 0x64) & 255, [LF(x[0] + 0x20 + 16*i + 4*j) for i in range(4) for j in range(3)]) for x in live if x[1]]
        have = [(w.ev[i].id, w.ev[i].id2, w.ev[i].slot, list(C.cast(w.ev[i].at, C.POINTER(F))[0:12])) for i in range(w.nev) if OP[w.ev[i].op] == "PROP"]
        s.f("things", len(have), len(want), 0, info)
        for p, q in zip(sorted(have), sorted(want)):
            CNT[p[1]] = CNT.get(p[1], 0) + 1; s.f("thing", int(p[:3] == q[:3]), 1, 0, info + (p[:3], q[:3])); [s.f("place", u, v, .05, info) for u, v in zip(p[3], q[3])]
        [s.f("mask", g.p[g.who[k]].fl & 0x1000, L4(person(k) + 0x104) & 0x1000, 0, info) for k in range(g.first)]
        for x in list(live): x[1] = 0; E.st.clear(); E.call(0x975c0, x[0])
        drain()
""")
sub('if n == "BOARD" or', 'if n == "PROP" or n == "BOARD" or')
sub("; types.add((ty, n))", "; ty = FORCE or ty; types.add((ty, n))")
s = s.replace("def main():", "CNT = {}\ndef main():", 1)
assert s.rstrip().endswith('\nmain()'); s = s.rstrip()[:-6]; g = {"__name__": "x", "__file__": os.path.join(d, "tools", "passenger_check.py"), "FORCE": typ}; exec(compile(s, f, "exec"), g); g["main"](); print("things started:", {hex(k): v for k, v in g["CNT"].items()})
