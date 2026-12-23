"""線路の上を走る物(路面電車、列車)と空を飛ぶ物のデータを作る。説明: docs/RAIL.md
usage: convert_rail.py OUTDIR [ac lv sa]   -> xx.ral = モデルとテクスチャ(ctpack2)+ 線の表(header.reserved[1] = ファイル内の位置)
       convert_rail.py sounds OUTDIR       -> railac.snd raillv.snd railsa.snd
       convert_rail.py lines OUTDIR        -> xx.ral の線の部分だけ(rail_check.py 用)
原本は読むだけ。"""
import sys, os, struct
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.environ.get("CT3_ROOT") or os.path.join(HERE, "..", ".."); sys.path[:0] = [HERE, os.path.join(HERE, "..")]
from xbe import XBE
X = XBE(os.path.join(ROOT, "extracted", "default.xbe"))
def u32(a, n=1): o = X.off(a); return struct.unpack(f"<{n}I", bytes(X.d[o:o + 4*n]))
CITY = ("ac", "lv", "sa"); RAILS = ((289,), (161, 162), (324, 325))        # 0x192B70 + 都市*0x38 の +4
def lines(c):
    """rail_ref.h の RailHead + RailLine + 点"""
    raw = open(os.path.join(ROOT, "extracted", "Media", "Spline", f"SPL_{CITY[c].upper()}.bin"), "rb").read(); t = u32(0x19065C + 8*c)[0]
    head = 16; rec = b""; pts = b""; base = head + 32*len(RAILS[c]); worst = 0
    for i in RAILS[c]:
        p, n, a = u32(t + 12*i, 3); n = struct.unpack_from("<I", raw, n)[0]; f = struct.unpack_from(f"<{3*n}f", raw, p); flags, *link = struct.unpack("<I4H", X.d[X.off(a):X.off(a) + 12])
        q = [f[3*k:3*k + 3] for k in range(n)]; lo = [min(v[k] for v in q) for k in range(3)]; hi = [max(v[k] for v in q) for k in range(3)]
        org = struct.unpack("<3f", struct.pack("<3f", *[(x + y)/2 for x, y in zip(lo, hi)])); s = struct.unpack("<f", struct.pack("<f", max(y - x for x, y in zip(lo, hi))/65000))[0]
        rec += struct.pack("<4fI3H2B", *org, s, base + len(pts), i, n, flags & 15, RAILS[c].index(link[0]), RAILS[c].index(link[2])) + b"\0"*4
        for v in q:
            w = [round((v[k] - org[k])/s) for k in range(3)]; pts += struct.pack("<3h", *w); worst = max(worst, max(abs(org[k] + w[k]*s - v[k]) for k in range(3)))
    pts += b"\0"*(-len(pts) % 4); print(f"{CITY[c]}: rail lines {RAILS[c]}  {base + len(pts)} bytes  max error {worst:.3f}")
    return struct.pack("<4sI2i", b"CTRL", base + len(pts), c, len(RAILS[c])) + rec + pts

# モデル。番号は trafcar.pak と同じ: 上位8ビット = バンク、下位 = バンク内の番号
HELI = [(7, 0x16), (7, 0x18), (7, 0x19)]        # 胴、回転翼、尾の翼 0x362B0
BOATS = tuple([(7, i) for i in b] for b in (range(0x184, 0x18D), range(0x184, 0x18D), range(0x180, 0x184)))      # 係留された船 0x32090(表 0x189A98)
MODELS = ([(70, 0x15), (70, 0x16), (20, 0x22)] + BOATS[0] + HELI, [(72, i) for i in (0x48, 0x44, 0x47, 0x49, 0x42, 0x43, 0x00, 0x01, 0x03, 0x3D, 0x3E, 0x3F)] + BOATS[1] + HELI, [(71, i) for i in (0x27, 0x2C, 0x25, 0x29, 0x2A, 0x2B, 0x2F, 0x30)] + BOATS[2] + HELI)
SCALE = {(20, 0x22): 5.}                        # コースターの客。元は描く時に5倍(0x34CFE)
SHADOW = {(70, 0x16), (72, 0x49), (71, 0x29)}
FAR = ({(70, 0x15), (20, 0x22)} | set(BOATS[0]), {(72, 0x48), (72, 0x44), (72, 0x47), (72, 0x00), (72, 0x03), (72, 0x3D)} | set(BOATS[1]), {(71, 0x27), (71, 0x2C), (71, 0x25), (71, 0x2F)} | set(BOATS[2]))       # 粗い写しも作る(convert_parts2.py)
def pak(c, out, big=None):
    import argparse, tempfile, numpy as np, collections, convert_city as C, convert_parts2, gxtx, gxmd, convert_traffic as T
    A = argparse.Namespace(sun=(0., 1., 0.), sun_scale=.45, ambient_scale=1.1, emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600.)
    shade = C.shade
    def shade2(vb, m, A, st):           # convert_traffic.py と同じ: 色の演算3は MODULATE2X
        k, n = shade(vb, m, A, st); op = C.material(m)[3]
        if op and op & 0xFFF == 3: k[:, :3] = (k[:, :3]*2).clip(0, 1)
        return k, n
    field = gxmd.field; big1 = [1.]; gxmd.field = lambda vb, k: field(vb, k)*big1[0] if k == "pos" else field(vb, k)
    C.shade = shade2; chunks = []; recs = []; index = {}; data = b""; where = []
    for bank in sorted({b for b, _ in MODELS[c]}):
        art = open(os.path.join(ROOT, "extracted", "Media", f"bank{bank:02d}.art"), "rb").read(); es = gxtx.offsets(art); dims = []
        for e in es:
            im = gxtx.decode(art, e)[0]; a = im[..., 3].astype(int); soft = np.array([((a >= r) & (a < 192)).sum()/max(1, (a >= r).sum()) for r in range(256)]); dims.append((im.shape[1], im.shape[0], int(a.min()), soft, im[..., :3].reshape(-1, 3).mean(0)/255.))
        C.init(f"{bank:02d}", A, dims); kinds = {}; done = []
        for b, i in MODELS[c]:
            if b != bank: continue
            big1[0] = SCALE.get((b, i), 1.); _, ch, s, *_, tk = C.convert_object(i); big1[0] = 1.
            if ch is None or not ch["recs"]: print("empty", bank, hex(i)); continue
            if (b, i) in SHADOW: ch = T.flat_shadow(C, ch); tk = []
            for k in tk: kinds[k[0]] = max(kinds.get(k[0], ("", 0)), k[1:])
            done.append((i, ch))
        def add(t):
            nonlocal data
            if (bank, t) in index: return index[bank, t]
            base = es[t]; w, h, sz, mip, ff = struct.unpack_from("<HHIHH", art, base + 4); a = bytes(art[base:base + 16 + sz]); r = max(w, h)//min(w, h)
            k = min(C.encode((0, C.levels(a, 0), kinds[t], 64 if max(w, h) >= 128 else 32 if max(w, h) >= 64 else 16))[1], key=lambda k: len(k[5])); W, H, kd, vq, mm, b, err = k
            index[bank, t] = len(recs); recs.append(C.TEXREC.pack(len(data), len(b), mm << 31 | vq << 30 | C.FMT[kd] << 27, 0, W, H, t, C.FMT[kd], vq, mm, {1: 4, 2: 3}.get(r, 2) if mm else 4, 0)); data += C.pad(b, 32); where.append((bank, t, w, h, W, H, kd, vq, len(b))); return index[bank, t]
        for i, ch in done:
            m = b""; n = [sum(r[7][0] == l for r in ch["recs"]) for l in (0, 1, 2)]; vo = (C.CHUNKHDR.size + C.MESH.size*len(ch["recs"]) + 31)//32*32; io = vo + len(ch["v"]); sz = (io + len(ch["i"]) + 31)//32*32
            for sph, sc, fv, fi, nv, ni, tk, (lst, src, dst, envm, am, zb, two), ns, nt in ch["recs"]: m += C.MESH.pack(*sph, *sc, fv, fi, nv, ni, add(tk[0]) if tk else C.NOTEX, lst, src, dst, envm, am, zb, ns, nt, two, 0)
            chunks.append((C.pad(C.pad(C.CHUNKHDR.pack(b"CHNK", len(ch["recs"]), *n, vo, io, ch["nv"], ch["ni"], sz) + m, 32) + ch["v"] + ch["i"], 32), bank << 24 | i, i, ch))
    S = C.SECTOR; up = lambda x: (x + S - 1)//S*S; do = 128 + 64*len(chunks); to = up(do + 32*len(recs)); co = off = up(to + len(data)); D = b""
    for b, id_, i, ch in chunks: D += C.DIR.pack(*ch["org"], ch["scale"], *ch["half"], ch["rad"], off, len(b), id_, len(ch["recs"]), i, ch["nv"], ch["ni"], ch["ntri"], 0); off += len(b)
    end = up(off); lo = np.min([k["org"] - k["half"] for *_, k in chunks], 0); hi = np.max([k["org"] + k["half"] for *_, k in chunks], 0)
    H = C.HDR.pack(b"CTPK", C.VERSION, 128, b"rail", end, len(chunks), 128, len(recs), do, to, len(data), co, max(len(b) for b, *_ in chunks), max(len(k["recs"]) for *_, k in chunks), C.PT_REF, 32*len(recs), 64*len(chunks), 1800., *lo, *hi, *A.sun, A.sun_scale, A.ambient_scale, A.emissive_scale, 0, 0)
    f = bytearray(end); f[:len(H)] = H; f[128:128 + len(D)] = D; f[do:do + 32*len(recs)] = b"".join(recs); f[to:to + len(data)] = data; f[co:off] = b"".join(b for b, *_ in chunks)
    C.shade = shade; gxmd.field = field
    with tempfile.TemporaryDirectory() as tmp:
        v1 = os.path.join(tmp, "1.pak"); v2 = os.path.join(tmp, CITY[c] + ".ral"); open(v1, "wb").write(f); convert_parts2.convert(v1, v2, {b << 24 | i for b, i in FAR[c]}, set()); f = bytearray(open(v2, "rb").read())
    f += b"\0"*(-len(f) % 32); struct.pack_into("<I", f, 120, len(f)); f += lines(c); struct.pack_into("<I", f, 12, len(f)); open(os.path.join(out, CITY[c] + ".ral"), "wb").write(f)
    print(f"{CITY[c]}.ral {len(f)} bytes: models {[(hex(id_), k['ntri']) for _, id_, _, k in chunks]}, textures {len(recs)} = {len(data)} bytes VRAM, RAM {len(f) - len(data)}"); [print("  ", *w) for w in where]
# 音 0x4CEF0, 0x4B415, 0x4C9D2。鐘は元のまま、長い音は半分の速さ(11025 Hz)にして 64 KB に収める。ほかの走行音は drive.snd にある
SOUNDS = ({0xA0025: 1, 0xA0026: 1, 0xA0027: 1}, {0xA0021: 2, 0xA0022: 2, 0xA0023: 2, 0xA0024: 2, 0xA001D: 3}, {0x90004: 2, 0xA0021: 2, 0xA0022: 2, 0xA0023: 2, 0xA0024: 2, 0xA001D: 3})       # 0xA001D: 周遊船の汽笛 0x39FC5
def sounds(out):
    import convert_audio as A
    if hasattr(A, "lib"): A.lib()
    J = {j[0]: j for j in A.bank_jobs("taxi0.bin", 0)[0]}
    for c in range(3):
        R = []
        for k, by in SOUNDS[c].items():
            id_, x, rate, ls, ll, *rest = J[k]
            if by > 1: x = A.resample(x, 0, by, len(x)//by); rate /= by; ls, ll = (ls//by, ll//by) if ls >= 0 else (ls, ll)
            R.append(A.fx((id_, x, rate, ls, ll, *rest)))
        p = os.path.join(out, f"rail{CITY[c]}.snd"); A.write_bank(p, b"CTSB", R); print(p, os.path.getsize(p), [(hex(q["id"]), len(b), round(q["rate"])) for b, q in R])
if __name__ == "__main__":
    if sys.argv[1] == "sounds": sounds(sys.argv[2]); sys.exit()
    if sys.argv[1] == "lines":
        out = sys.argv[2]; os.makedirs(out, exist_ok=True)
        for c in range(3): open(os.path.join(out, CITY[c] + ".ral"), "wb").write(lines(c))
    else:
        for n in sys.argv[2:] or CITY: pak(CITY.index(n), sys.argv[1])
