"""一般車のデータを作る。
usage: convert_traffic.py trf      -> build/data/{ac,lv,sa}.trf   走行線(16ビット座標)。形式は src/reference/traffic_ref.h の TfHead / TfLine
       convert_traffic.py pak      -> build/data/trafcar.pak      車のモデル(ctpack)。番号の付け方は docs/TRAFFIC.md
原本は読むだけ。"""
import sys, os, struct
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.join(HERE, "..", ".."); sys.path[:0] = [HERE, os.path.join(HERE, "..")]
from xbe import XBE
X = XBE(os.path.join(ROOT, "extracted", "default.xbe")); OUT = os.path.join(ROOT, "build", "data")
def rd(a, n): o = X.off(a); return bytes(X.d[o:o+n])
def u32(a, n=1): return struct.unpack(f"<{n}I", rd(a, 4*n))
CITY = ("ac", "lv", "sa"); LINES = (284, 161, 324)      # 0x189F38 の {1, 先頭1, 数}: 一般車が走る線は 1..数。0 は未使用の枠
def lines(c):
    """[(点の一覧, (flags, 次0, 次1, 前, 隣))]"""
    raw = open(os.path.join(ROOT, "extracted", "Media", "Spline", f"SPL_{CITY[c].upper()}.bin"), "rb").read(); t = u32(0x19065C + 8*c)[0]; out = []
    for i in range(LINES[c]):
        p, n, a = u32(t + 12*i, 3); n = struct.unpack_from("<I", raw, n)[0]; f = struct.unpack_from(f"<{3*n}f", raw, p)
        out.append(([f[3*k:3*k+3] for k in range(n)], struct.unpack("<I4H", rd(a, 12))))
    return out
def trf(c):
    L = lines(c); rec = bytearray(REC); pts = bytearray(); first = occ = 0; err = 0.0
    for i, (p, a) in enumerate(L):
        if not i: continue
        assert max(a[1:]) < len(L) and a[1]
        lo = [min(q[k] for q in p) for k in range(3)]; hi = [max(q[k] for q in p) for k in range(3)]
        org = struct.unpack("<3f", struct.pack("<3f", *[(x + y)/2 for x, y in zip(lo, hi)])); s = struct.unpack("<f", struct.pack("<f", max(max(y - x for x, y in zip(lo, hi))/65000, 1/256)))[0]; rad = 0
        for q in p:
            v = [round((q[k] - org[k])/s) for k in range(3)]; pts += struct.pack("<3h", *v); d = [org[k] + v[k]*s for k in range(3)]
            err = max(err, max(abs(d[k] - q[k]) for k in range(3))); rad = max(rad, sum((d[k] - org[k])**2 for k in range(3))**.5)
        rec += struct.pack("<5fII4H2H", *org, s, rad, first, a[0], *a[1:], len(p), occ)
        first += len(p); occ += (len(p) + 31) >> 5
    head = 32; pts += b"\0"*(-len(pts) % 4)
    d = struct.pack("<4sI3i3I", b"CTRF", head + len(rec) + len(pts), c, len(L), first, head, head + len(rec), 0) + rec + pts
    open(os.path.join(OUT, CITY[c] + ".trf"), "wb").write(d); print(f"{CITY[c]}.trf {len(d)} bytes  lines {len(L)-1}  points {first}  occ words {occ}  max error {err:.4f}")
REC = struct.calcsize("<5fII4H2H")

# ---------------------------------------------------------------- 車のモデル
SLOTS = 3                               # 1車種に残す車体色の数(タクシーと共用のモデルは、先頭にタクシーの色が付いて +1)
BANK8 = {5: 72, 6: 72, 7: 72, 8: 72, 19: 70, 20: 72, 21: 72, 22: 71, 23: 71, 32: 70, 33: 70, 34: 70}
USES = [{*range(1, 5), *range(9, 20), 24, 25, 26}, {*range(5, 19), 20, 21, 24, 25, 26}, {*range(1, 5), *range(9, 19), 22, 23}]      # 都市ごとに出る種類(0x1C659C の表から)
def cities(ts): return sum(1 << c for c in range(3) if USES[c] & ts) | (8 if max(ts) > 26 else 0)        # 8 = 27-34, what stands about in Crazy X 3-A and 3-B only
def record(t): return u32(0x12BA98 + 0x94*t, 37)
def modelid(t, i): return (7 if i >> 24 == 7 else BANK8[t]) << 24 | i & 0xFFFFFF
def lamps(t):
    """灯のモデル(0x180F0): 方向指示、止まる時、夜の組み合わせ16通り。C側は tfLamps"""
    p = record(t)[32]; return {i for i in u32(p, 16) if i} if p else set()
def objects():
    """{(bank, 番号): 使う種類}。近い用、遠い用(車輪つき)、影、車輪、追加部品、灯"""
    need = {}
    for t in range(1, 35):
        r = record(t); v = []
        if r[33]: v = list(u32(r[33] + 4, u32(r[33])[0]*(3 if t == 15 else 1)))       # 種類15は都市ごとに3個
        for i in [r[0], r[2], r[6], *r[12:18], *v, *sorted(lamps(t))]:
            if i: need.setdefault((7 if i >> 24 == 7 else BANK8[t], i & 0xFFFFFF), set()).add(t)
    return need
def palettes(ts):
    """モデルを使う種類の一覧 -> 色の枠ごとのパレット番号。C側は tfColorSlot"""
    taxi = next((u32(record(t)[34])[0] for t in ts if t <= 4), None); vals = set()
    for t in ts:
        c = record(t)[34]
        if t > 4 and c: vals |= {x for q in (u32(c, 3) if t == 15 else (c,)) for x in u32(q, 32)}
    out = [] if taxi is None else [taxi]
    for k in range(2 if ts <= {5, 6, 7, 8, 24} else SLOTS): out.append(next((x for x in sorted(vals) if x % (2 if ts <= {5, 6, 7, 8, 24} else SLOTS) == k), min(vals, default=taxi)))
    return out
def flat_shadow(C, ch):
    """影の元モデルは光の向きへ引き伸ばす影の立体(0x18620 が位置と光の向きを控える)。DCでは使わず、真上から見た輪郭を半透明の1枚にする(独自の置き換え)"""
    import numpy as np
    v = np.frombuffer(ch["v"], C.VTX); q = sorted({(int(a), int(b)) for a, _, b in v["p"]}); h = []
    for r in (q, q[::-1]):              # 凸包
        k = len(h)
        for c in r:
            while len(h) - k > 1 and (h[-1][0]-h[-2][0])*(c[1]-h[-2][1]) - (h[-1][1]-h[-2][1])*(c[0]-h[-2][0]) <= 0: h.pop()
            h.append(c)
        h.pop()
    n = len(h); o = np.zeros(n, C.VTX); o["p"] = [(a, round(-ch["org"][1]/ch["scale"]), b) for a, b in h]; o["a"] = 96; o["n"] = (0, 127, 0); i, j = 0, n - 1; st = []
    while i <= j: st += [i] if i == j else [i, j]; i += 1; j -= 1
    st = np.array(st, "<u2"); st[-1] |= 0x8000; P = o["p"].astype(float); rad = int(np.ceil(np.linalg.norm(P, axis=1).max())); W = P*ch["scale"]
    r = [0, int(P[0, 1]), 0, rad], [2.**-14]*2, 0, 0, n, n, None, (C.TR, 4, 5, 3, 0, 0, 1), 1, n - 2
    return dict(ch, recs=[list(r)], v=o.tobytes(), i=st.tobytes(), nv=n, ni=n, ntri=n - 2, half=np.abs(W).max(0), rad=float(np.linalg.norm(W, axis=1).max()))
def pak():
    import argparse, numpy as np, convert_city as C, gxtx, collections
    A = argparse.Namespace(sun=(0., 1., 0.), sun_scale=.45, ambient_scale=1.1, emissive_scale=1., lit_baked=0, split_normals=0, pos_scale="auto", merge_radius=600.)
    shade, bleed = C.shade, C.bleed
    def shade2(vb, m, A, st):           # 色の演算3は D3DTOP-2 の並びから MODULATE2X と推定
        c, n = shade(vb, m, A, st); op = C.material(m)[3]
        if op and op & 0xFFF == 3: c[:, :3] = (c[:, :3]*2).clip(0, 1)
        return c, n
    C.shade = shade2
    shadows = {(7 if r[6] >> 24 == 7 else BANK8[t], r[6] & 0xFFFFFF) for t in range(1, 35) for r in [record(t)] if r[6]}
    glow = {modelid(t, i) for t in range(1, 35) for i in lamps(t)}
    need = objects(); chunks = []; recs = []; index = {}; data = b""; size = collections.Counter(); vr = collections.Counter(); ram = collections.Counter(); st = collections.Counter()
    def add(bank, art, es, key, ts):
        """テクスチャを登録して番号を返す。色違いは連番"""
        nonlocal data
        if (bank, key) in index: return index[bank, key]
        base = es[key[0]]; w, h, sz, mip, ff = struct.unpack_from("<HHIHH", art, base + 4); np_ = ff >> 8 if ff & 255 == 15 else 0
        pals = palettes(ts) if np_ else [None]; first = index[bank, key] = len(recs)
        for q, p in enumerate(pals):
            cm = cities({t for t in ts if t < 5}) if np_ and q == 0 and min(ts) < 5 else cities(ts)       # 枠0(タクシーの色)はタクシーの出る都市だけ
            a = bytearray(art[base:base + 16 + sz])
            if p is not None: e = 16 + sz - 1024*np_; a[e:e + 1024] = a[e + 1024*p:e + 1024*p + 1024]
            C.bleed = (lambda im: im) if np_ else bleed      # 車体の透明部分の色(黒)は、不透明で描く遠い用モデルの窓の色なので残す
            big = max(w, h); c = min(C.encode((0, C.levels(bytes(a), 0), key[1:], 64 if big >= 128 else 32 if big >= 64 else 16))[1], key=lambda c: len(c[5]))
            W, H, kd, vq, mm, b, err = c; r = max(w, h)//min(w, h)
            recs.append(C.TEXREC.pack(len(data), len(b), mm << 31 | vq << 30 | C.FMT[kd] << 27, 0, W, H, key[0], C.FMT[kd], vq, mm, {1: 4, 2: 3}.get(r, 2) if mm else 4, (len(pals) if np_ else 0) | cm << 8)); data += C.pad(b, 32); size[(bank, key, len(pals))] += len(b); vr.update({c: len(C.pad(b, 32)) for c in range(3) if cm >> c & 1})
        return first
    for bank in (7, 70, 71, 72):
        art = open(os.path.join(ROOT, "extracted", "Media", f"bank{bank:02d}.art"), "rb").read(); es = gxtx.offsets(art); dims = []
        for e in es:
            im = gxtx.decode(art, e)[0]; a = im[..., 3].astype(int); soft = np.array([((a >= r) & (a < 192)).sum()/max(1, (a >= r).sum()) for r in range(256)]); dims.append((im.shape[1], im.shape[0], int(a.min()), soft, im[..., :3].reshape(-1, 3).mean(0)/255.))
        C.init(f"{bank:02d}", A, dims); use = collections.defaultdict(set); kinds = {}; done = []
        for (b, i), ts in sorted(need.items()):
            if b != bank: continue
            _, ch, s, *_, tk = C.convert_object(i); st.update(s)
            if ch is None or not ch["recs"]: print("empty", bank, i); continue
            if (b, i) in shadows: ch = flat_shadow(C, ch); tk = []
            if b << 24 | i in glow:         # 車体の面に重なる板なので、少し手前へ
                for r in ch["recs"]: r[7] = (*r[7][:5], 8, *r[7][6:])
            for k in tk: use[k[0]] |= ts; kinds[k[0]] = max(kinds.get(k[0], ("", 0)), k[1:])       # 不透明(op)、型抜き(pt)、半透明(tr)で別々に持たず、1枚を共用する
            done.append((i, ch))
        for i, ch in done:
            m = b""; n = [sum(r[7][0] == l for r in ch["recs"]) for l in (0, 1, 2)]; vo = (C.CHUNKHDR.size + C.MESH.size*len(ch["recs"]) + 31)//32*32; io = vo + len(ch["v"]); sz = (io + len(ch["i"]) + 31)//32*32
            for sph, sc, fv, fi, nv, ni, tk, (lst, src, dst, envm, am, zb, two), ns, nt in ch["recs"]:
                m += C.MESH.pack(*sph, *sc, fv, fi, nv, ni, add(bank, art, es, tk[:1] + kinds[tk[0]], use[tk[0]]) if tk else C.NOTEX, lst, src, dst, envm, am, zb, ns, nt, two, 0)
            chunks.append((C.pad(C.pad(C.CHUNKHDR.pack(b"CHNK", len(ch["recs"]), *n, vo, io, ch["nv"], ch["ni"], sz) + m, 32) + ch["v"] + ch["i"], 32), bank << 24 | i, i, ch, cities(need[bank, i]))); ram.update({c: len(chunks[-1][0]) for c in range(3) if chunks[-1][4] >> c & 1})
    S = C.SECTOR; up = lambda x: (x + S - 1)//S*S; do = 128 + 64*len(chunks); to = up(do + 32*len(recs)); co = off = up(to + len(data)); D = b""
    # 1個ずつ2048境界に置くと隙間が多いので、塊は32バイト境界で詰める。全体を一度に読む前提
    for b, id_, i, ch, cm in chunks: D += C.DIR.pack(*ch["org"], ch["scale"], *ch["half"], ch["rad"], off, len(b), id_, len(ch["recs"]), i, ch["nv"], ch["ni"], ch["ntri"], cm); off += len(b)
    end = up(off); lo = np.min([c["org"] - c["half"] for *_, c, _ in chunks], 0); hi = np.max([c["org"] + c["half"] for *_, c, _ in chunks], 0)
    H = C.HDR.pack(b"CTPK", C.VERSION, 128, b"trf\0", end, len(chunks), 128, len(recs), do, to, len(data), co, max(len(b) for b, *_ in chunks), max(len(c["recs"]) for *_, c, _ in chunks), C.PT_REF, 32*len(recs), 64*len(chunks), 1800., *lo, *hi, *A.sun, A.sun_scale, A.ambient_scale, A.emissive_scale, 0, 0)
    f = bytearray(end); f[:len(H)] = H; f[128:128 + len(D)] = D; f[do:do + 32*len(recs)] = b"".join(recs); f[to:to + len(data)] = data; f[co:off] = b"".join(b for b, *_ in chunks)
    open(os.path.join(OUT, "trafcar.pak"), "wb").write(f)
    print(f"trafcar.pak {end} bytes: chunks {len(chunks)} = {off-co}, textures {len(recs)} = {len(data)} bytes VRAM; tris {sum(c['ntri'] for *_, c, _ in chunks)}"); print("  per city  VRAM", {CITY[c]: vr[c] for c in range(3)}, " models RAM", {CITY[c]: ram[c] for c in range(3)}); print(dict(st))
    if "-v" in sys.argv: [print(k, v) for k, v in size.most_common()]
if __name__ == "__main__":
    if sys.argv[1] == "trf":
        for c in range(3): trf(c)
    elif sys.argv[1] == "pak": pak()
    else: sys.exit(__doc__)
