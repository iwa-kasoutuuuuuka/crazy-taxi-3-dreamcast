"""元のコードで一時停止の窓とクレイジーXの地図を描かせ、並びを JSON と絵にする (build/work_end2/ref/ref2.json)。convert_window.py と window_test.py が読む"""
import sys, os, json
R_ = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); H_ = os.path.join(R_, "build", "work_end2", "ref"); os.makedirs(H_, exist_ok=True); sys.path.insert(0, os.path.join(R_, "tools"))
from ui_emu import *
nul = lambda n: lambda a: n
snd = []; keys = set()
def h_snd(a): snd.append(a(1)); return 8
def key(k): return lambda a: r.__setitem__(0, 1 if k in keys else 0) or 0
hooks.update({0x3fd50: key("down"), 0x3fce0: key("up"), 0x3fdc0: key("right"), 0x3fe70: key("left"), 0x40070: lambda a: r.__setitem__(0, 1 if ("left", "right")[a(1)] in keys else 0) or 4,
  0x3ff40: nul(4), 0x40340: nul(0), 0x40040: nul(4), 0x735c0: nul(0), 0x838e0: nul(0), 0x73af0: nul(4), 0x82330: nul(0), 0xa6eb0: nul(4), 0x11090: h_snd})
hooks[0x3ff40] = lambda a: r.__setitem__(0, 0) or 4; hooks[0x40340] = lambda a: r.__setitem__(0, 0) or 0
def rows(S): return [(s["mgr"], s["i"], s["x"], s["y"], s["w"], s["h"], sx(s["ang"], 16), s["col"], [round(v, 4) for v in s["uv"]], s["blend"][0]) for s in S]
def pic(S, fn):
    fb = np.zeros((480, 640, 4)); fb[..., :3] = (.35, .45, .55)
    for s in S: draw2d(fb, s)
    show(fb).save(os.path.join(H_, fn))
OUT = {}; P = 0x8d0000
def pause(name, kind, cur, conf=0, yes=0, blink=0, save=1, vib=1):
    start(); mem[P:P+0x80] = bytes(0x80); S4(0x2c3870, 0); S4(P + 0x1c, kind); S4(P + 0x28, cur); S4(P + 0x20, 0x8d1000); mem[0x8d1000 + 4] = 1; S4(0x2ba370, 1); S4(0x2ba384, int(kind == 3)); S4(0x2ba37c, 2); S4(P + 0x10, conf); S4(P + 8, yes); S4(P + 0x14, blink); mem[P + 5] = save; mem[0x1c97e7] = save; mem[0x2168cc] = vib
    st.clear(); flush(); call(0x738e0, ecx=P); S, L = flush(); OUT[name] = rows(S); pic(S, name + ".png")
def node_table(): return [tuple(mem[0x1cc208 + 5*i:0x1cc208 + 5*i + 5]) for i in range(25)]
M = 0x8d0000
def smap(name, row, cur, clear, bikes=0, car=0, drv=0, frames=60, text=0, y=0x1cc208):
    start(); mem[M:M+0x400] = bytes(0x400); S4(M + 0x314, 0x8d1000); mem[0x8d1000 + 4] = 1; T0 = bytes(mem[0x1cc208:0x1cc208+125]); mem[0x2ba39c] = text
    for i in range(25):
        for k in range(8): q = 0x216fec + 0x60 * i + 12 * k; mem[q] = 0 if i in clear and k == 0 else 12
    call(0x5ee30, ecx=M + 0x280); call(0x5f490, ecx=M + 0x280); call(0x5f390, ecx=M + 0x280); call(0x60530, ecx=M + 0x20); S4(M + 0x340, row); S4(M + 0x310, cur); S4(M + 0x2c4, drv); S4(M + 0x2c0, car); mem[M + 0x355] = bikes
    call(0x601e0, ecx=M+0x280)
    for d, t, n in ((0x2c2d3c, 0x1cd4e0, 8), (0x2c2c74, 0x1cd51c, 4)):   # 選択画面の初期化 0x6BA99 が写す位置
        for j in range(n): S4(d + 4*j, L4(L4(t) + 4*j))
    for f in range(frames): st.clear(); flush(); call(0x6c7d0, ecx=M); S, L = flush()
    OUT[name] = rows(S); pic(S, name + ".png"); OUT[name + "_nodes"] = node_table(); mem[0x1cc208:0x1cc208+125] = T0; return S
if __name__ == "__main__":
    for c in range(4): pause(f"p{c}", 0, c)
    pause("p3off", 0, 3, vib=0); pause("ptry", 0, 1, 2); pause("pmenu", 0, 2, 1, 1); pause("pblink", 0, 0, blink=40)
    for c in range(4): pause(f"r{c}", 3, c)
    pause("rnosave", 3, 1, save=0); pause("ragain", 3, 1, 4); pause("rsave", 3, 2, 3); pause("k1", 1, 0); pause("k2", 2, 1)
    A = set(range(12)); B = A | set(range(12, 22))
    smap("m_first", 10, 0, set()); smap("m_all", 10, 12, set(range(25)), 1); smap("m_some", 10, 6, {0, 1, 2, 3, 6, 7}); smap("m_drv", 0, 0, B, 1, 2, 5); smap("m_car", 1, 0, B, 1, 2, 5); smap("m_exit", 3, 0, A)
    json.dump(OUT, open(os.path.join(H_, "ref2.json"), "w"))
