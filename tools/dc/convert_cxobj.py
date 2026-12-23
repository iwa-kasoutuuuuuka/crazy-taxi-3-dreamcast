"""Models of the things in the Crazy X stages -> build/work_cx/<stage>.prp (docs/CRAZYX2.md). usage: convert_cxobj.py [x1b ...]
A .prp is a version 1 pack (tools/dc/convert_props.py); here ctpk_dir_t.id is the model number of the original (bank << 24 | object).
x2f.prp also has the table for props_ref.c (SObj_CM.bin, the 70 pins); the other files have no table (header.reserved[1] = 0)."""
import os, sys, struct, types, builtins
os.environ.setdefault("CT3_FIXED_LIGHT", "1")
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.dirname(os.path.dirname(HERE)); sys.path[:0] = [HERE, os.path.dirname(HERE)]; OUT = os.path.join(ROOT, "build", "work_cx")
import convert_props as cp, convert_city as cc
import gamedata, gxtx
BOOM, SMOKE, RING, SHADOW = [0xA00000F + i for i in range(28)], [0xA000142 + i for i in range(4)], [0xA000102 + i for i in range(24)], 0x500026A
B = lambda *n: [0x2000000 + i for i in n]
MODELS = {"x1b": (B(0x25, 0x28) + [SHADOW] + BOOM + SMOKE, 128), "x1c": (B(0x26, 0x27) + [SHADOW] + BOOM, 128), "x1e": (B(1, 3), 128), "x1g": (B(*range(0x2A, 0x34)) + [SHADOW] + BOOM, 128),
          "x1h": (RING, 64), "x1k": (B(*range(0x1C, 0x23)), 128), "x2a": (B(0x17), 128), "x2f": (B(6) + [SHADOW], 128)}
banks = {}
def bank(b):
    if b not in banks: banks[b] = (*cp.bank(b)[:2], open(os.path.join(ROOT, "extracted/Media/bank%02d.art" % b), "rb").read())
    return banks[b]
def merged(ids):                                       # same as convert_props.merged for any list of models
    V, O, key, arts, tex, base = [], [], [], [], {}, {}
    for mid in ids:
        b, i = mid >> 24, mid & 0xFFFFFF; b = {2: 23, 0xA: 25}.get(b, b); v, o, art = bank(b); es = gxtx.offsets(art) + [len(art)]
        if b not in base: base[b] = len(V); V += v
        def t(k):
            if (b, k) not in tex: tex[b, k] = len(arts); arts.append(art[es[k]:min(e for e in es if e > es[k])])
            return tex[b, k]
        ms = []
        for m in o[i]["meshes"]:
            st = list(m["stages"]); k = 0
            while k < len(st):
                w = st[k]
                if w >> 31:
                    f = w >> 20 & 0xFFF; e = f & 0x400
                    if w & 0xFFFFF != 0xFFFFF: st[k] = w & 0xFFF00000 | t(w & 0xFFFFF)
                    k += (not e and (not f & 0x22 or not f & 0x44)) + 1
                k += 1
            ms.append(dict(m, vb=m["vb"] + base[b], stages=tuple(st), tex=[t(x) for x in m["tex"]]))
        O.append(dict(o[i], meshes=ms, id=len(O))); key.append(mid)
    h = struct.pack("<I", len(arts)); p = len(h) + 4*len(arts); p += -p % 16; q = []; body = b""
    for a in arts: q.append(p + len(body)); body += a + b"\0"*(-len(a) % 16)
    h += struct.pack(f"<{len(q)}I", *q); return V, O, h + b"\0"*(p - len(h)) + body, key
def pins(city, chunk):
    cp.setobj = lambda n: gamedata.setobj("CM"); cp.people = lambda c: []; cp.VARIANTS = {**cp.VARIANTS, 17: 70}
    cp.max = lambda *a, **k: builtins.max(*a, default=-1) if len(a) == 1 and not k else builtins.max(*a, **k)
    assert {cp.u32(cp.u32(cp.MT + 4*17) + 4*i) for i in range(70)} == {0x2000006}
    ch = {(0, 0x2000006): chunk[0x2000006], (5, 0x26A): chunk[SHADOW]}
    return data0(city, ch)
data0 = cp.data
def convert(name):
    ids, mt = MODELS[name]; keep = {}
    def data(city, chunk):
        keep.update(chunk); return pins(city, chunk) if name == "x2f" else (b"", {})
    cp.merged = lambda c: merged(ids); cp.data = data; cp.CITY = (name,)
    cp.convert(0, types.SimpleNamespace(out=OUT, tex_target=200000, max_tex=mt))
    p = os.path.join(OUT, name + ".prp"); d = bytearray(open(p, "rb").read()); do, = struct.unpack_from("<I", d, 20)
    for mid, i in keep.items(): struct.pack_into("<I", d, do + 64*i + 40, mid)
    if name != "x2f": struct.pack_into("<2I", d, 116, 0, 0)
    open(p, "wb").write(d)
for n in sys.argv[1:] or MODELS: convert(n)
