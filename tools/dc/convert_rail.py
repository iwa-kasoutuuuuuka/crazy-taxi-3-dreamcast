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

def yard(c):
    """src/reference/yard_ref.h: 斜面になる運搬車(0x1C6440, 0x1C6450)と、AC の操車場の列車の線(0x1C54F0)。線の表のすぐ後ろに置く"""
    p, n = u32(0x1C6440 + 4*c)[0], u32(0x1C6450 + 4*c)[0]; t = [u32(0x1C54F0 + 20*i, 5) for i in range(3)] if c == 0 else []; rec = b""; pts = b""
    for a, k, one, lo, hi in t: rec += struct.pack("<5i", len(pts)//12, k, struct.unpack("<i", struct.pack("<I", one))[0], lo, hi); pts += X.d[X.off(a):X.off(a) + 12*k]
    b = X.d[X.off(p):X.off(p) + 24*n] + rec + pts; print(f"{CITY[c]}: ramp trucks {n}, trains {len(t)}  {16 + len(b)} bytes"); return struct.pack("<4s3i", b"CTYD", 16 + len(b), n, len(t)) + b

SPEED = {(1, 16): 16, (1, 95): 48, (1, 124): 32, (1, 211): 8, (1, 243): 16, (1, 267): 8, (1, 399): 4}      # 電飾の速さ / 16。LV だけ 0x30290 が変える。書いていない物は 16
def lights(c):
    """流れる電飾: 街の P8 テクスチャのうち色の表が4つか8つある物。元は (コマ >> 2) & 31 番の表で描く(LV 0x2CF39、SA 0x2D059、AC に該当なし)。表ごとの絵を街の .pak と同じ形式・大きさで並べる"""
    import numpy as np, convert_city as C, small_vq, gxtx
    if c == 0: return b""
    art = open(os.path.join(ROOT, "extracted", "Media", f"bank{10 + c}.art"), "rb").read(); rec = []; data = b""
    for t, e in enumerate(gxtx.offsets(art)):
        w, h, sz, _, ff = struct.unpack_from("<HHIHH", art, e + 4); n = ff >> 8
        if ff & 255 != 15 or n < 2: continue
        base = e + 16 + sz - 1024*n; tabs = [bytes(art[base + 1024*q:base + 1024*q + 1024]) for q in range(n)]; cut = any(min(b[4*i + 3] for i in set(art[e + 16:e + 16 + w*h])) < 128 for b in tabs); o = []
        for b in tabs:
            a = bytes(art[e:base]) + b + bytes(art[base + 1024:e + 16 + sz]); L = C.encode((0, C.levels(a, 0), ("pt", 128) if cut else ("op", 0), 1024))[1]; W, H, kd, vq, mm, d, _ = min(L, key=lambda k: len(k[5]))
            if vq: x = small_vq.shrink(np.frombuffer(d, "<u2", 1024).reshape(256, 4), np.frombuffer(d, np.uint8, offset=2048), C.FMT[kd], 128); d = x[0] + x[1]
            o.append(C.pad(d, 32))
        rec.append((t, W, H, C.FMT[kd] | vq << 8, n | SPEED.get((c, t), 16) << 16, len(o[0]), len(data))); data += b"".join(o)
    return light_block(CITY[c], rec, data)
def light_block(name, rec, data):
    print(f"{name}: running lights {len(rec)}  {16 + 20*len(rec) + len(data)} bytes"); return struct.pack("<4s3i", b"CTRN", 16 + 20*len(rec) + len(data), len(rec), 0) + b"".join(struct.pack("<4H3I", *k) for k in rec) + data

# モデル。番号は trafcar.pak と同じ: 上位8ビット = バンク、下位 = バンク内の番号
HELI = [(7, 0x16), (7, 0x18), (7, 0x19)]        # 胴、回転翼、尾の翼 0x362B0
BOATS = tuple([(7, i) for i in b] for b in (range(0x184, 0x18D), range(0x184, 0x18D), range(0x180, 0x184)))      # 係留された船 0x32090(表 0x189A98)
RAMP = [(7, 0x45), (7, 0x46), (7, 0x47)]        # 斜面になる運搬車、影、点滅する灯 0x32EE0
TRAIN = [(70, 0x11), (70, 0x12), (70, 0x14)]    # 操車場の列車 0x38240(表 0x1C435C)
BEAM = [(21, 0x1E), (21, 0x1F), (21, 0x20)]     # LV のミラーボールの光の筋 0x30550(表 0x189990)
FISH = [(7, i) for i in range(0x16) if i != 0x14]                # 水中の魚 0x361E0(表 0x189B80、0x189BC0)と SA の時計の針 0x30F80
# 骨で動く水の生き物: bank07 の番号 → (骨 0 の「置いた時の逆行列」の表、{行列の枠: 骨}、モーション)。骨ごとに分けた物の番号は 0x07000000 + 番号*16 + 骨(自前)
SKIN = {0x193: (0x1F72F0, {0x12: 0, 0: 0, 0x13: 0, 6: 1, 8: 2, 10: 3, 12: 4, 14: 5, 16: 6, 17: 7, 5: 8, 7: 9, 9: 10, 11: 11, 13: 12, 15: 13, 3: 14, 4: 15, 1: 16, 2: 17}, u32(0x1F78F0, 4)),      # LV の首長竜 0x37BB0 0x89DD0
        0x192: (0x1F7030, {5: 0, 0: 1, 2: 2, 1: 3, 3: 4, 4: 5}, (0x24250C,)),          # AC のシャチ 0x3A0F0 0x89A50
        0x191: (0x1F71B0, {4: 0, 0: 1, 1: 2, 2: 3, 3: 4}, (0x242134,)),                # SA のクジラ 0x37450 0x89C20
        0x18D: (0x1F7770, {5: 0, 0: 1, 2: 2, 1: 3, 3: 4, 4: 5}, (0x2428F4,))}          # LV のシーラカンス 0x341D0 0x8A2A0
def limbs(i): return [(7, i << 4 | b) if i != 0x193 else (7, 0x1930 + b) for b in range(len(set(SKIN[i][1].values())))]
LIMB = {k: (i, b) for i in SKIN for b, k in enumerate(limbs(i))}      # 部品 → 元の番号、骨
TURTLE = [(7, 0x18E), (7, 0x18F), (7, 0x190)]    # SA の海亀 0x36D80 0x89890: 胴とひれ2枚。骨は無い
BEAST = (limbs(0x192), limbs(0x193) + limbs(0x18D), TURTLE + limbs(0x191)); MOVES = (SKIN[0x192][2], SKIN[0x193][2] + SKIN[0x18D][2], (0x241F2C,) + SKIN[0x191][2])
ROCKS = [(25, i) for i in (0x2B, 0x2C, 0x2D)]    # コースターの火山の石 0x35060
MODELS = ([(70, 0x15), (70, 0x16), (20, 0x22)] + BOATS[0] + HELI + RAMP + TRAIN + FISH + ROCKS + BEAST[0], [(72, i) for i in (0x48, 0x44, 0x47, 0x49, 0x42, 0x43, 0x00, 0x01, 0x03, 0x3D, 0x3E, 0x3F)] + BOATS[1] + HELI + RAMP + BEAM + FISH + BEAST[1], [(71, i) for i in (0x27, 0x2C, 0x25, 0x29, 0x2A, 0x2B, 0x2F, 0x30)] + BOATS[2] + HELI + RAMP + FISH + BEAST[2])
SCALE = {(20, 0x22): 5., **{k: 2. for k in TRAIN}, **{k: 30. for k in ROCKS}}       # コースターの客。元は描く時に5倍(0x34CFE)。操車場の列車は2倍(0x385A3)
GLOW = {(7, 0x47)}                              # 光を受けず明るさ1で描く(0x33020)
SHADOW = {(70, 0x16), (72, 0x49), (71, 0x29), (7, 0x46)}
FAR = ({(70, 0x15), (20, 0x22), (7, 0x45)} | set(BOATS[0]) | set(TRAIN), {(72, 0x48), (72, 0x44), (72, 0x47), (72, 0x00), (72, 0x03), (72, 0x3D), (7, 0x45)} | set(BOATS[1]), {(71, 0x27), (71, 0x2C), (71, 0x25), (71, 0x2F), (7, 0x45)} | set(BOATS[2]) | set(limbs(0x191)))       # 粗い写しも作る(convert_parts2.py)
def limb(C, i, b, tris):
    """生き物 i の骨 b の部品: 頂点のどれかが主にその骨に付く三角形(境目の三角形は両方の部品に入れて、曲がった時の隙間を埋める)と、骨の座標への変換。元は頂点ごとに最大4本の骨を混ぜる"""
    import numpy as np, gxmd
    at, slot, _ = SKIN[i]
    inv = np.array(struct.unpack("<16f", bytes(X.d[X.off(at + 64*b):X.off(at + 64*b) + 64]))).reshape(4, 4)
    def pick(m):
        T = tris(m); use = [k for k in range(20) if m["bones"] >> k & 1]; w = field4(C.V[m["vb"]], len(use)); W = np.zeros((len(w), 18))
        for k, s in enumerate(use): W[:, slot[s]] += w[:, k]
        return T[(W.argmax(1)[T] == b).any(1)]
    def field4(vb, n): w = np.zeros((vb["n"], max(n, 5))); w[:, :4] = gxmd.field(vb, "wgt")/255. if "wgt" in vb["off"] else 0; w[:, n - 1] = 1 - w[:, :n - 1].sum(1); return w[:, :n]       # 最後の重みは残り
    return pick, inv
def motions(c):
    """水の生き物のモーション(chars.h の .mot)"""
    import tempfile, convert_chars as P
    with tempfile.TemporaryDirectory() as tmp: q = os.path.join(tmp, "m"); P.write_motions(q, [(i, "com") for i in MOVES[c]]); b = open(q, "rb").read()
    b += b"\0"*(-len(b) % 4); print(f"{CITY[c]}: animals, motions {len(b)} bytes"); return struct.pack("<4s3i", b"CTNS", 16 + len(b), len(MOVES[c]), 0) + b
def pak(c, out, big=None):
    import argparse, tempfile, numpy as np, collections, convert_city as C, convert_parts2, gxtx, gxmd, convert_traffic as T, small_vq
    A = argparse.Namespace(sun=(0., 1., 0.), sun_scale=.45, ambient_scale=1.1, emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600.)
    shade = C.shade
    def shade2(vb, m, A, st):           # convert_traffic.py と同じ: 色の演算3は MODULATE2X
        k, n = shade(vb, m, A, st); op = C.material(m)[3]
        if op and op & 0xFFF == 3: k[:, :3] = (k[:, :3]*2).clip(0, 1)
        if glow[0]: k[:, :3] = 1.
        return k, n if bone[0] is None else n @ bone[0][:3, :3]
    glow = [False]; field = gxmd.field; big1 = [1.]; bone = [None]; gxmd.field = lambda vb, k: field(vb, k)*big1[0] if k == "pos" and bone[0] is None else field(vb, k) @ bone[0][:3, :3] + bone[0][3, :3] if k == "pos" else field(vb, k)
    C.shade = shade2; chunks = []; recs = []; index = {}; data = b""; where = []; small = set()      # small: 色の表を 64 / 128 個に縮める(small_vq.py と同じ、VRAM の節約)
    for bank in sorted({b for b, _ in MODELS[c]}):
        art = open(os.path.join(ROOT, "extracted", "Media", f"bank{bank:02d}.art"), "rb").read(); es = gxtx.offsets(art); dims = []
        for e in es:
            im = gxtx.decode(art, e)[0]; a = im[..., 3].astype(int); soft = np.array([((a >= r) & (a < 192)).sum()/max(1, (a >= r).sum()) for r in range(256)]); dims.append((im.shape[1], im.shape[0], int(a.min()), soft, im[..., :3].reshape(-1, 3).mean(0)/255.))
        C.init(f"{bank:02d}", A, dims); kinds = {}; done = []
        for b, i in MODELS[c]:
            if b != bank: continue
            big1[0] = SCALE.get((b, i), 1.); glow[0] = (b, i) in GLOW; tris = gxmd.tris
            if (b, i) in LIMB: gxmd.tris, bone[0] = limb(C, *LIMB[b, i], tris)
            _, ch, s, *_, tk = C.convert_object(LIMB[b, i][0] if (b, i) in LIMB else i); big1[0] = 1.; glow[0] = False; bone[0] = None; gxmd.tris = tris
            if ch is None or not ch["recs"]: print("empty", bank, hex(i)); continue
            if (b, i) in SHADOW: ch = T.flat_shadow(C, ch); tk = []
            for k in tk: kinds[k[0]] = max(kinds.get(k[0], ("", 0)), k[1:]); small |= {(bank, k[0])} if (b, i) in RAMP + TRAIN else set()
            done.append((i, ch))
        def add(t):
            nonlocal data
            if (bank, t) in index: return index[bank, t]
            base = es[t]; w, h, sz, mip, ff = struct.unpack_from("<HHIHH", art, base + 4); a = bytes(art[base:base + 16 + sz]); r = max(w, h)//min(w, h)
            index[bank, t] = len(recs); paints = ff >> 8 if ff & 255 == 15 and ff >> 8 > 1 else 1; keep = None       # P8 で色が複数: 元は番号 % 5 の色で描く([レンダラー+0x44C]、0x32FE9)。同じ大きさ・形式で並べる(cd_textures)
            for q in range(paints):
                if q: a = a[:16 + sz - 1024*paints] + bytes(art[base + 16 + sz - 1024*(paints - q):base + 16 + sz - 1024*(paints - q - 1)]) + a[16 + sz - 1024*paints + 1024:]
                L = C.encode((0, C.levels(a, 0), kinds[t], 64 if max(w, h) >= 128 else 32 if max(w, h) >= 64 else 16))[1]; k = min([k for k in L if keep in (None, k[:5])], key=lambda k: len(k[5])); W, H, kd, vq, mm, b, err = k; keep = k[:5]; N = {32: 64, 64: 128}.get(W) if vq and (bank, t) in small else 256
                if N < 256: b = b"".join(small_vq.shrink(np.frombuffer(b, "<u2", 1024).reshape(256, 4), np.frombuffer(b, np.uint8, offset=2048), C.FMT[kd], N)[:2])
                recs.append(C.TEXREC.pack(len(data), len(b), mm << 31 | vq << 30 | C.FMT[kd] << 27, (256 - N)*8, W, H, t, C.FMT[kd], vq, mm, {1: 4, 2: 3}.get(r, 2) if mm else 4, paints if paints > 1 and not q else 0)); data += C.pad(b, 32); where.append((bank, t, w, h, W, H, kd, vq, len(b)))
            return index[bank, t]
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
    f += b"\0"*(-len(f) % 32); struct.pack_into("<I", f, 120, len(f)); f += lines(c) + yard(c) + lights(c) + motions(c); struct.pack_into("<I", f, 12, len(f)); open(os.path.join(out, CITY[c] + ".ral"), "wb").write(f)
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
STAGES = {"x1a": (17, 0x1A), "x1k": (17, 0x1A), "x1l": (19, 0x6A), "x2b": (19, 0x6A), "x2f": (17, 0x34)}        # クレイジーX(0x2D3B6)で画面に出る電飾: 64x8、表8つ、RGB565。速さは 16
def stage_lights(out):
    """街の CTRN と同じ中身の x??.run"""
    import convert_city as C, gxtx
    for name, (bank, t) in STAGES.items():
        art = open(os.path.join(ROOT, "extracted", "Media", f"bank{bank}.art"), "rb").read(); e = gxtx.offsets(art)[t]; w, h, sz, _, ff = struct.unpack_from("<HHIHH", art, e + 4); n = ff >> 8; base = e + 16 + sz - 1024*n; o = []; assert (w, h, ff & 255, n) == (64, 8, 15, 8)
        for q in range(n):
            a = bytes(art[e:base]) + bytes(art[base + 1024*q:base + 1024*q + 1024]) + bytes(art[base + 1024:e + 16 + sz])
            o.append(next(k[5] for k in C.encode((0, C.levels(a, 0), ("op", 0), 1024))[1] if k[:5] == (64, 8, 565, 0, 0)))
        open(os.path.join(out, name + ".run"), "wb").write(light_block(name, [(t, w, h, C.FMT[565], n | 16 << 16, len(o[0]), 0)], b"".join(o)))
if __name__ == "__main__":
    if sys.argv[1] == "sounds": sounds(sys.argv[2]); sys.exit()
    if sys.argv[1] == "lines":
        out = sys.argv[2]; os.makedirs(out, exist_ok=True)
        for c in range(3): open(os.path.join(out, CITY[c] + ".ral"), "wb").write(lines(c))
    else:
        for n in sys.argv[2:] or CITY: pak(CITY.index(n), sys.argv[1])
        if len(sys.argv) < 3: stage_lights(sys.argv[1])
