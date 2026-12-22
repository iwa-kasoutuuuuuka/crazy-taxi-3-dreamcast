"""歩行者の出現点と街路の小物 -> build/data/{ac,lv,sa}.prp      形式と使い方: docs/PEDS.md、C側: src/reference/peds_ref.h props_ref.h
.prp = 普通の都市パック(docs/DCPACK.md。小物のモデル、歩行者の遠景用の板、丸い影) + データ表。header.reserved[0] = 表の位置、[1] = 表の長さ
usage: convert_props.py ac|lv|sa|all [--tex-target 150000] [--out DIR]"""
import os, sys, struct, argparse, types
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE, os.path.dirname(HERE)]
import convert_city as cc
import numpy as np
import gxmd, gxtx
from gamedata import u32, f32, people, setobj
CITY = ("ac", "lv", "sa")
REGION = ((0x17DDC8, 285, 0x1C2AD0, 0x1C2C60, 0x2DA68), (0x181BD8, 365, 0x1C3108, 0x1C3298, 0x2DA02), (0x1860C8, 218, 0x1C3850, 0x1C39E0, 0x2D985))      # 四角形, 数, 格子の表, 見える範囲の表, 定数を入れるコード
TYPES, TT, MT = 44, 0x1D11C8, 0x1D1AA0
VARIANTS = {6: 10, 8: 5, 14: 3, 20: 7, 23: 4, 24: 4, 26: 5, 27: 5, 29: 3, 30: 10, 40: 5, 41: 5, 43: 3}
BREAKS = {6: [30], 8: [0], 10: [2, 7], 11: [31, 32, 33], 14: [13], 15: [34, 35], 16: [36], 22: [37, 38], 25: [39], 26: [40], 27: [41], 28: [42], 29: [43]}
SAMEVAR = (6, 26, 27, 28, 29)                          # 破片の番号が元の variant と同じ種類
BILL, SHADOW = range(0xE8, 0xF7), 0x26A                # bank05
HEAD = struct.Struct("<4s3I4f22I")                     # PrpHead (props_ref.h)

def cls(t): return 26 if t in (7, 8, 10, 14, 26) else 27 if t in (11, 12, 15, 16, 22, 28) else 28 if t == 20 else 25       # 0x7EC50 の分岐
def models(city):
    """この都市で使う (種類, variant)"""
    s = set()
    for *_, m in setobj("C%d" % (city + 1)):
        for r in m:
            s.add((r[4], r[5]))
            for b in BREAKS.get(r[4], ()): s.add((b, r[5] if r[4] in SAMEVAR else 0))
    return s
def data(city, chunk):
    """chunk: (bank, 物体番号) -> パック内の番号"""
    P = people(city); quad, nq, grid, vis, _ = REGION[city]; blocks = []; used = models(city)
    assert P == sorted(P, key=lambda p: p[0]) and max(p[0] for p in P) < nq
    first = [sum(p[0] < r for p in P) for r in range(nq + 1)]
    spawn = b"".join(struct.pack("<4fH2B", *r[:4], r[6], r[4], r[5]) for _, r in P)
    lists, at = [], {}
    def lst(p):
        l = []
        while (v := struct.unpack("<h", struct.pack("<H", u32(p) & 0xFFFF))[0]) != -1: l.append(v); p += 2
        k = tuple(l)
        if k not in at: at[k] = len(lists); lists.extend(l + [-1])
        return at[k]
    g = [lst(p) for p in u32(grid, 100)]; v = [lst(p) for p in u32(vis, nq)]
    G = setobj("C%d" % (city + 1)); items = b""; groups = b""; n = 0
    for i, c, cnt, m in G:
        assert cnt >= len(m); groups += struct.pack("<3f2H", *c, n, len(m)); n += len(m)    # 余分な枠は元でも空のまま
        for x, y, z, a, t, var in m: items += struct.pack("<3fH2B", x, y, z, a & 0xFFFF, t, var)
    verts, typ, mod = b"", b"", []; nv = 0
    for t in range(TYPES):
        vp, kp, k, ang, _, snd = u32(TT + 36*t, 6); mass = f32(TT + 36*t + 24); r = 0.
        P3 = [f32(vp + 12*i, 3) for i in range(k)]; K = [(struct.unpack("<i", struct.pack("<I", u32(kp + 8*i)))[0], f32(kp + 8*i + 4)) for i in range(k)]
        for p, (w, q) in zip(P3, K): verts += struct.pack("<4fi", *p, q, w); r = max(r, sum(c*c for c in p)**.5 + max(0., q))
        typ += struct.pack("<3f2H4BI", mass, r, 2.5/(r*r), nv, ang & 0xFFFF, k, cls(t), len(mod), 0 if t in (7, 16, 17, 19, 20) else 1, snd); nv += k
        a = u32(MT + 4*t)
        for i in range(VARIANTS.get(t, 1)): mod.append(chunk.get((0, u32(a + 4*i)), 0xFFFF) if (t, i) in used else 0xFFFF)
        assert all(vv < VARIANTS.get(tt, 1) for tt, vv in used)
    frag = b"".join(struct.pack("<3fI", *f32(p + 16*i, 3), u32(p + 16*i + 12)) for p, c in ((0x1D1B50, 64), (0x1D1F50, 8), (0x1D1FD0, 10)) for i in range(c))
    bill = [chunk.get((5, b), 0xFFFF) for b in BILL] + [chunk[5, SHADOW]]
    parts = [spawn, struct.pack(f"<{nq+1}H", *first), b"".join(struct.pack("<8f", *f32(quad + 32*i, 8)) for i in range(nq)), struct.pack(f"<{100+nq}H", *g, *v), struct.pack(f"<{len(lists)}h", *lists),
             groups, items, typ, verts, frag, struct.pack(f"<{len(mod)}H", *mod), struct.pack("<16H", *bill)]
    off = HEAD.size; O = []
    for i, p in enumerate(parts): parts[i] = p + b"\0"*(-len(p) % 4); O.append(off); off += len(parts[i])
    from xbe import XBE
    X = XBE(os.path.join(cc.ROOT0, "extracted", "default.xbe")); code = X.d[X.off(0x2D920):X.off(0x2DB80)]
    def imm(va, k):                                    # mov [va], imm32 : 都市は 2(SA) 1(LV) 0(AC) の順に並ぶ
        b = b"\xC7\x05" + struct.pack("<I", va); p = -1; r = []
        while (p := code.find(b, p + 1)) >= 0: r.append(struct.unpack_from("<f", code, p + 6)[0])
        assert len(r) == 3, (hex(va), r); return r[2 - k]
    h = HEAD.pack(b"CTPR", off, city, nq, *[imm(a, city) for a in (0x223558, 0x223588, 0x223594, 0x22359C)], len(P), len(lists), len(G), n, TYPES, nv, len(mod), 0, *O, 0, 0)
    return h + b"".join(parts), dict(spawners=len(P), regions=nq, groups=len(G), items=n, sizes=dict(zip("spawn first quad index list group item type vert frag model bill".split(), map(len, parts))))

def bank(b): d = open(os.path.join(cc.ROOT0, "extracted/Media/bank%02d.mdl" % b), "rb").read(); return gxmd.parse(d)
def merged(city):
    """bank00 の小物と bank05 の板・影だけを集めた (頂点, 物体, .art, 物体の元番号)"""
    ids = sorted({u32(u32(MT + 4*t) + 4*v) for t, v in models(city)}); assert max(ids) < 0x1000000
    V, O, key, arts, tex = [], [], [], [], {}
    for b, L in ((0, ids), (5, [*BILL, SHADOW])):
        v, o, _ = bank(b); base = len(V); V += v; art = open(os.path.join(cc.ROOT0, "extracted/Media/bank%02d.art" % b), "rb").read(); es = gxtx.offsets(art) + [len(art)]
        def t(i):
            if (b, i) not in tex: tex[b, i] = len(arts); arts.append(art[es[i]:min(e for e in es if e > es[i])])
            return tex[b, i]
        for i in L:
            ms = []
            for m in o[i]["meshes"]:
                st = list(m["stages"]); k = 0
                while k < len(st):                     # 材質の語: convert_city.material() と同じ読み方で画像番号だけ付け替える
                    w = st[k]
                    if w >> 31:
                        f = w >> 20 & 0xFFF; e = f & 0x400
                        if w & 0xFFFFF != 0xFFFFF: st[k] = w & 0xFFF00000 | t(w & 0xFFFFF)
                        k += (not e and (not f & 0x22 or not f & 0x44)) + 1
                    k += 1
                ms.append(dict(m, vb=m["vb"] + base, stages=tuple(st), tex=[t(x) for x in m["tex"]]))
            O.append(dict(o[i], meshes=ms, id=len(O))); key.append((b, i))
    h = struct.pack("<I", len(arts)); p = len(h) + 4*len(arts); p += -p % 16; q = []; body = b""
    for a in arts: q.append(p + len(body)); body += a + b"\0"*(-len(a) % 16)
    h += struct.pack(f"<{len(q)}I", *q); return V, O, h + b"\0"*(p - len(h)) + body, key

class Serial:                                          # 物体が少ないので、この工程だけで済ませる
    def __init__(s, n=0, init=None, args=()): init and init(*args)
    def __enter__(s): return s
    def __exit__(s, *a): pass
    def imap_unordered(s, f, it, chunk=1): return map(f, it)
def convert(city, a):
    name = CITY[city]; V, O, art, key = merged(city); tmp = os.path.join(cc.ROOT0, "build", "work_peds", "root"); med = os.path.join(tmp, "extracted", "Media"); os.makedirs(med, exist_ok=True)
    open(os.path.join(med, "bankprp.art"), "wb").write(art); open(os.path.join(med, "bankprp.mdl"), "wb").write(b"\0"*6 + struct.pack("<H", len(O)))
    def init(b, A, dims): cc.V, cc.O, cc.ARG, cc.DIM = V, O, A, dims
    old = cc.ROOT, cc.Pool, cc.init, cc.SECTOR; cc.ROOT, cc.Pool, cc.init, cc.SECTOR = tmp, Serial, init, 32; cc.CITY[name] = ("prp", 1000.)
    A = types.SimpleNamespace(out=tmp, sun=(.4, .8, .45), sun_scale=.7, ambient_scale=1., emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600., tex_target=a.tex_target, max_tex=a.max_tex, jobs=1)
    try: cc.convert(name, A)
    finally: cc.ROOT, cc.Pool, cc.init, cc.SECTOR = old
    d = bytearray(open(os.path.join(tmp, name + ".pak"), "rb").read()); nch, do = struct.unpack_from("<2I", d, 16)
    chunk = {key[struct.unpack_from("<I", d, do + i*64 + 40)[0]]: i for i in range(nch)}
    for k in key: assert k in chunk, ("物体が空", k)
    d += b"\0"*(-len(d) % 32); tab, info = data(city, chunk); struct.pack_into("<2I", d, 116, len(d), len(tab)); d += tab + b"\0"*(-len(tab) % 32); struct.pack_into("<I", d, 12, len(d))
    os.makedirs(a.out, exist_ok=True); p = os.path.join(a.out, name + ".prp"); open(p, "wb").write(d)
    ram = nch*64 + sum(struct.unpack_from("<I", d, do + i*64 + 36)[0] for i in range(nch)) + struct.unpack_from("<I", d, 56)[0]
    print(f"[{name}] {p}: {len(d)} bytes; RAM table {len(tab)} + models {ram} = {len(tab)+ram}; VRAM {struct.unpack_from('<I', d, 36)[0]}; models {nch}\n   {info}")

cc.ROOT0 = cc.ROOT
if __name__ == "__main__":
    ap = argparse.ArgumentParser(); ap.add_argument("city", choices=[*CITY, "all"]); ap.add_argument("--out", default=os.path.join(cc.ROOT, "build", "data")); ap.add_argument("--tex-target", type=int, default=150000); ap.add_argument("--max-tex", type=int, default=64)
    a = ap.parse_args()
    for c in range(3) if a.city == "all" else [CITY.index(a.city)]: convert(c, a)
