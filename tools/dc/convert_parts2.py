"""Pack of car parts (trafcar.pak) version 1 -> version 2: clusters with back face culling and strip-order vertices as in convert_city2.py, but the chunks
follow each other on 32 bytes because the whole pack stays in RAM.  Meshes with a painted texture (reserved1 & 255) get flag 4: the drawing code adds the paint slot.
The distant models (tfMesh[].far in src/reference/traffic_ref.c) also get two coarser copies, for cars a few pixels wide: vertices that fall into the same cell of a grid
become one.  Cell = radius / 8 (id + 0x100000, up to 8 pixels radius on screen) and radius / 4 (id + 0x200000, up to 4): one cell is never more than a pixel.
usage: convert_parts2.py [IN.pak OUT.pak]   (default: build/data/vq/trafcar.pak -> build/data/v2/trafcar.pak)"""
import os, sys, struct, re
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from convert_city2 import ROOT, DIR, TEX, MESH1, VTX1, chunk
from convert_city import stripify

def coarse(b, scale, radius, cells):
    """version 1 chunk -> the same with vertices merged on a grid of radius / cells"""
    nm, no, np_, nt_ = struct.unpack_from("<4H", b, 4); vo, io, nv, ni, _ = struct.unpack_from("<5I", b, 12); M = np.frombuffer(b, MESH1, nm, 32).copy(); V = np.frombuffer(b, VTX1, nv, vo); I = np.frombuffer(b, "<u2", ni, io)
    cell = radius / scale / cells; vs, xs, keep = [], [], []; fv = fi = 0; seen = {}
    everything = np.unique(V["p"], axis=0).astype(float); place = {}                       # the same new corner for all meshes, so that no gaps open
    for q, c in zip(everything, np.floor(everything / cell + .5).astype(int)): place.setdefault(tuple(c), []).append(q)
    place = {c: np.round(np.mean(q, 0)) for c, q in place.items()}
    for m in M:
        ix = I[m["fi"]:m["fi"] + m["ni"]]; v = V[m["fv"] + (ix & 0x7FFF).astype(int)]; T = []; new = {}; s = 0; use = []
        c = np.floor(v["p"] / cell + .5).astype(int); uv = v["uv"] * np.array([m["us"], m["vs"]]); qu = np.floor(uv / .25 + .5).astype(int); key = [tuple(c[k]) + tuple(qu[k]) for k in range(len(ix))]
        for k in range(len(ix)): new.setdefault(key[k], []).append(k)
        num = {k: i for i, k in enumerate(new)}
        for k in range(len(ix)):
            s += 1
            if s >= 3:
                t = [k - 1, k - 2, k] if s & 1 == 0 else [k - 2, k - 1, k]; p = [place[tuple(c[j])] for j in t]
                if np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) > 1e-3 * cell * cell:
                    n = tuple(num[key[j]] for j in t); w = min((n[i:] + n[:i] for i in range(3)))
                    side = bool(m["fl"] & 1) or tuple(np.sign(np.cross(p[1] - p[0], p[2] - p[0]))); same = m["list"], m["tex"], tuple(sorted(tuple(x) for x in p)), side
                    if len(set(n)) == 3 and same not in seen: seen[same] = 1; T.append(w)
            if ix[k] >> 15: s = 0
        if not T: continue
        o = np.zeros(len(new), VTX1); rgb = v["rgb"].astype(int); R, G, B = rgb >> 11, rgb >> 5 & 63, rgb & 31
        for i, (k, js) in enumerate(new.items()):
            o["p"][i] = place[k[:3]]; o["uv"][i] = np.round(v["uv"][js].mean(0)); f = lambda a: int(round(a[js].mean())); o["rgb"][i] = f(R) << 11 | f(G) << 5 | f(B); o["a"][i] = f(v["a"].astype(int))
        S = stripify(np.array(T)); x = np.concatenate([np.r_[np.array(q[:-1], "<u2"), np.uint16(q[-1] | 0x8000)] for q in S]).astype("<u2"); used = np.unique(x & 0x7FFF); P = o["p"][used].astype(float); mid = np.round((P.min(0) + P.max(0)) / 2)
        m["c"] = mid; m["r"] = int(np.ceil(np.linalg.norm(P - mid, axis=1).max())); m["fv"], m["fi"], m["nv"], m["ni"], m["ns"], m["nt"] = fv, fi, len(o), len(x), len(S), len(T); fv += len(o); fi += len(x); vs.append(o.tobytes()); xs.append(x.tobytes()); keep.append(m.copy())
    n = [sum(int(m["list"]) == l for m in keep) for l in range(3)]; vo = 32 + 48 * len(keep); vo = (vo + 31) // 32 * 32; io = vo + 16 * fv; sz = (io + 2 * fi + 31) // 32 * 32
    h = struct.pack("<4s4H5I", b"CHNK", len(keep), *n, vo, io, fv, fi, sz); return ((h + b"".join(m.tobytes() for m in keep)).ljust(vo, b"\0") + b"".join(vs) + b"".join(xs)).ljust(sz, b"\0"), sum(int(m["nt"]) for m in keep)

def far_ids():
    s = open(os.path.join(ROOT, "src/reference/traffic_ref.c"), encoding="utf-8").read(); s = s[s.index("tfMesh[TF_TYPES] = {"):]
    return {int(x, 16) for x in re.findall(r"\{0x[0-9A-F]+,(0x[0-9A-F]+),0x[0-9A-F]+, ?\{", s[:s.index("};")])}

def late_ids():
    """parts of the types 27-34 only (Crazy X 3-A and 3-B): they go to the end of the pack, the viewer does not load them elsewhere"""
    s = open(os.path.join(ROOT, "src/reference/traffic_ref.c"), encoding="utf-8").read(); s = s[s.index("tfMesh[TF_TYPES] = {"):]; s = s[:s.index("};")].split("\n")[1:]
    ids = [{int(x, 16) for x in re.findall(r"0x[0-9A-Fa-f]{7,8}", l)} for l in s]; s = open(os.path.join(ROOT, "src/reference/traffic_ref.c"), encoding="utf-8").read(); s = s[s.index("tfLamps[] = {"):]
    return set().union(*ids[27:], {b << 24 | i for b, i in ((int(b, 16), int(i, 16)) for b, i in re.findall(r"\{0x([0-9A-F]+), \{0x([0-9A-F]+),", s[:s.index("};")]))}) - set().union(*ids[:27])      # lamps in every case = the lit windows of 27-31

def convert(src, dst, far=None, late=None):
    b = open(src, "rb").read(); h = struct.unpack_from("<4s2H4s13I", b); assert h[0] == b"CTPK" and h[1] == 1, "not a version 1 pack"
    nc, co, ntx, to, cho = h[5], h[6], h[7], h[8], h[11]; assert cho % 32 == 0
    D = [list(DIR.unpack_from(b, co + 64 * i)) for i in range(nc)]; tex = [TEX.unpack_from(b, to + 32 * i) for i in range(ntx)]
    raw = [b[d[8]:d[8] + d[9]] for d in D]; far = far_ids() if far is None else far; assert far <= {d[10] for d in D}
    for i in range(nc):
        if D[i][10] in far:
            for k, cells in ((1, 8), (2, 4)): c, tri = coarse(raw[i], D[i][3], D[i][7], cells); raw.append(c); D.append([*D[i][:10], D[i][10] + k * 0x100000, struct.unpack_from("<H", c, 4)[0], D[i][12], 0, 0, tri, D[i][16]])
    assert len({d[10] for d in D}) == len(D)
    late = late_ids() if late is None else late; order = sorted(range(len(D)), key=lambda i: D[i][10] & ~0x300000 in late or D[i][10] in late); D = [D[i] for i in order]; raw = [raw[i] for i in order]; first = sum(not (d[10] & ~0x300000 in late or d[10] in late) for d in D)
    nc = len(D); to2 = co + 64 * nc; sector = lambda x: x + b"\0" * (-len(x) % 2048)          # header | directory | texture table | texture data | chunks
    out = sector(b[:co] + b"".join(DIR.pack(*d) for d in D) + b[to:to + 32 * ntx]); td = len(out); out = bytearray(sector(out + b[h[9]:h[9] + h[10]])); cho = len(out)
    struct.pack_into("<2I2I2II", out, 16, nc, co, ntx, to2, td, h[10], cho); struct.pack_into("<I", out, 60, 64 * nc)
    off = cho; big = cl = vt = old = 0
    for i, d in enumerate(D):
        c, fc, fv, _ = chunk((raw[i], d[3], tex)); c = bytearray(c); old += len(raw[i])
        for m in range(struct.unpack_from("<H", c, 4)[0]):
            o = 32 + 32 * m; t = struct.unpack_from("<I", c, o + 12)[0]; fl = c[o + 22]
            if fl & 2 and tex[t][-1] & 255:                             # textures t .. t + n are the same picture in other colours: same size, same mip setting
                n = tex[t][-1] & 255; assert all(tex[t][4:6] == x[4:6] and tex[t][10] == x[10] for x in tex[t:t + n]), "variants differ"
                c[o + 22] = fl | (4 if n >= 4 else 8)              # 4 or more colours: from paint 0 (cars: the taxi's and three others; the ramp trucks have 5); 2 or 3: no taxi among them
        d[8], d[9], d[13], d[14] = off, len(c), fv, fc; DIR.pack_into(out, co + 64 * i, *d); out += c; off += len(c); big = max(big, len(c)); cl += fc; vt += fv
    struct.pack_into("<H", out, 4, 2); struct.pack_into("<I", out, 12, off); struct.pack_into("<I", out, 44, big); struct.pack_into("<I", out, 116, first)       # reserved[0]: parts that every place needs
    os.makedirs(os.path.dirname(os.path.abspath(dst)), exist_ok=True); open(dst + ".tmp", "wb").write(out); os.replace(dst + ".tmp", dst)
    print(f"{os.path.basename(src)}: chunk data {old} -> {off - cho} bytes, {nc} parts, {cl} clusters, {vt} vertices")

if __name__ == "__main__":
    a = sys.argv[1:]; convert(*(a if len(a) == 2 else [os.path.join(ROOT, "build/data/vq/trafcar.pak"), os.path.join(ROOT, "build/data/v2/trafcar.pak")]))
