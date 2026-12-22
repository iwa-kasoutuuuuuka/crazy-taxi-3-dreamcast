"""チップの額 game_tip を元コード 0x553C0 と比べる (コインの物体の +0x24 額、+0x18 技、+0x1C 段階、+0x28 人数)。usage: tip_check.py DLL (game_ref.c)"""
import sys, os, ctypes as C
d = os.path.dirname(os.path.abspath(__file__))
while not os.path.isdir(os.path.join(d, "extracted")): d = os.path.dirname(d)
sys.path.insert(0, os.path.join(d, "tools"))
f = os.path.join(d, "tools", "passenger_check.py"); src = open(f, encoding="utf-8").read(); ns = {"__name__": "pc", "__file__": f}; exec(compile(src[:src.index("STUB, Q, PG")], f, "exec"), ns); K = ns["K"]
lib = C.CDLL(os.path.abspath(sys.argv[1])); E = K.emu(0); L4, S4, H, r = E.L4, E.S4, E.hooks, E.r; G = 0x11D1000; O = 0x11D2000; made = []; snd = []
def new(a): o = O + 0x80*(len(made) + len(snd)); (made if a(2) == 0x53540 else snd).append(o); r[0] = o; return 8
H[0x88720] = new; H[0x88860] = lambda *a: 4; n = bad = 0; first = None
for h in (0xe581f,): H[h] = lambda *a: r.__setitem__(0, 0) or 0
for mode in (0, 3):
    for cnt in (1, 2, 3, 4):
        for combo in (0, 1, 2, 7, 50, 97, 98, 99):
            for lv in range(0, 8):
                for kind in (0, 1, 2):
                    made.clear(); snd.clear(); S4(0x2ba38c, mode); S4(0x2ba370, 1); S4(0x2ba384, 0); S4(0x2d3548, G); S4(G + 0x20, cnt); S4(0x2bb160, combo); E.st.clear(); E.call(0x553c0, kind, lv)
                    c = min(99, combo + 1); want = 0 if mode == 3 or not lv else cnt; got = [(L4(o + 0x18), L4(o + 0x1c), L4(o + 0x20), L4(o + 0x24), L4(o + 0x28)) for o in made]
                    exp = [(kind, min(lv, 4), c, lib.game_tip(c, lv), 0 if i else cnt) for i in range(want)]; n += 1
                    if got != exp or L4(0x2bb160) != c: bad += 1; first = first or (mode, cnt, combo, lv, kind, got, exp, L4(0x2bb160))
print("比較", n, "外れ", bad, first or "")
