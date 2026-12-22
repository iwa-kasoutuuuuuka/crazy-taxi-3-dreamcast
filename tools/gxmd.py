"""GXMD (.mdl) parser, layout taken from default.xbe loaders 0xAD710 / 0xAB030 / 0xAAE60 / 0xAA700.
usage: gxmd.py FILE...   -> strict validation + statistics"""
import sys, struct, os, collections
import numpy as np

def parse(d):
    assert d[:4] == b"GXMD"
    nvb, nobj = struct.unpack_from("<HH", d, 4); o = 8
    vbs, objs = [], []
    for _ in range(nvb):
        w0, w1 = struct.unpack_from("<II", d, o); o += 8
        n = w0 & 0xFFFFFF; fl = (w1 >> 8) & 0xFFFF
        assert w0 >> 24 == 0xDD or w0 >> 16 == 0xDD00
        n = w0 & 0xFFFF
        off = {"pos": 0}; s = 12
        for bit, name, sz in ((0x100, "wgt", 4), (2, "nrm", 4), (4, "col", 4), (8, "col2", 4), (0x80, "tan", 8), (0x10, "uv0", 8), (0x20, "uv1", 8), (0x40, "uv2", 8)):
            if fl & bit: off[name] = s; s += sz
        assert s == (w1 & 0xFF) * 4, (hex(w1), s)
        vbs.append(dict(n=n, fmt=fl, stride=s, off=off, data=np.frombuffer(d, np.uint8, n * s, o).reshape(n, s))); o += n * s
    for _ in range(nobj):
        oid, cnt = struct.unpack_from("<II", d, o); sph = struct.unpack_from("<7f", d, o + 8); o += 36
        ob = dict(id=oid, bound=sph, meshes=[], sprites=[]); objs.append(ob)
        for _ in range((cnt & 0xFFFF) + (cnt >> 16)):
            tag, = struct.unpack_from("<I", d, o)
            if tag >> 24 == 0xCD:
                n = tag & 0xFFFFFF; vb, = struct.unpack_from("<I", d, o + 4)
                ob["sprites"].append((vb, np.frombuffer(d, "<f4", n * 6, o + 8).reshape(n, 6))); o += 8 + n * 24; continue
            assert tag >> 24 == 0xCC, (hex(o), hex(tag))
            h = struct.unpack_from("<17I", d, o); b = struct.unpack_from("<7f", d, o + 4); o += 0x44
            ext = None
            if h[8] >> 31: ext = struct.unpack_from("<2I", d, o); o += 8
            ns = (h[8] >> 24) & 0x7F
            st = struct.unpack_from(f"<{ns}I", d, o); o += ns * 4
            pv, ni = struct.unpack_from("<II", d, o); o += 8
            idx = np.frombuffer(d, "<u2", ni, o); o += (ni + 1) // 2 * 4
            tex = [w & 0xFFFFF for w in st if w >> 31]
            m = dict(tag=tag, hdr=h, bound=b, stages=st, tex=tex, prim=pv >> 28, vb=pv & 0xFFFFFFF, idx=idx, ext=ext, xlu=(h[8] >> 16) & 0xFF, bones=h[15], diffuse=h[11])
            assert m["vb"] < nvb and (ni == 0 or idx.max() < vbs[m["vb"]]["n"]), "index out of range"
            assert m["prim"] in (2, 3), m["prim"]
            ob["meshes"].append(m)
    return vbs, objs, o

def tris(m):
    i = m["idx"].astype(np.int64)
    if m["prim"] == 2: return i[:len(i) // 3 * 3].reshape(-1, 3)
    t = np.stack([i[:-2], i[1:-1], i[2:]], 1); t[1::2] = t[1::2][:, [1, 0, 2]]
    return t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2])]

def field(vb, name):
    o = vb["off"][name]; r = vb["data"]
    if name in ("pos",): return r[:, o:o + 12].copy().view("<f4")
    if name.startswith("uv"): return r[:, o:o + 8].copy().view("<f4")
    if name == "nrm":
        w = r[:, o:o + 4].copy().view("<u4")[:, 0].astype(np.int64)
        x, y, z = w & 0x7FF, (w >> 11) & 0x7FF, w >> 22
        return np.stack([(x ^ 1024) - 1024, (y ^ 1024) - 1024, ((z ^ 512) - 512) * 2], 1) / 1023.0
    return r[:, o:o + 4]          # colours are BGRA bytes

if __name__ == "__main__":
    T = collections.Counter()
    print("bank      vb  obj  mesh  sprt    verts     tris  avgStrip  vtxMB  idxMB maxObjTris leftover")
    for p in sys.argv[1:]:
        d = open(p, "rb").read(); v, ob, end = parse(d)
        ms = [m for q in ob for m in q["meshes"]]; tc = [sum(len(tris(m)) for m in q["meshes"]) for q in ob]
        ni = sum(len(m["idx"]) for m in ms); nv = sum(x["n"] for x in v); sp = sum(len(s[1]) for q in ob for s in q["sprites"])
        print(f"{os.path.basename(p):<9} {len(v):>3} {len(ob):>4} {len(ms):>5} {sp:>5} {nv:>8} {sum(tc):>8} {ni/max(1,len(ms)):>8.1f} {sum(x['data'].size for x in v)/1e6:>7.2f} {ni*2/1e6:>6.2f} {max(tc):>8} {len(d)-end:>6}")
        T["verts"] += nv; T["tris"] += sum(tc); T["mesh"] += len(ms)
        for m in ms: T["stages%d" % len(m["tex"])] += 1; T["xlu%d" % m["xlu"]] += 1; T["prim%d" % m["prim"]] += 1
    print(dict(T))
