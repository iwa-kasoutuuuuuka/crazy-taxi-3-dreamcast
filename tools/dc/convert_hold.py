"""客の持ち物 (bank05 の 0x5000xxx: ギター、楽器、板など) と、水に立つ客の浮き輪などの形 (docs/DETAIL.md 3章)。先に convert_passenger.py。
usage: convert_hold.py [--out DIR=build/data/pass] [--tab FILE=src/dc/pass_hold.h]
  oNN.pak   種別 NN の持ち物の組。形は cNN.pak と同じ (convert_pass.py)
  pass_hold.h  組の表。ct_figure の node[] に物の番号を並べてある(人の節点ではない)"""
import argparse, os, sys, tempfile, types
import numpy as np
A0 = sys.argv[1:]; sys.argv = sys.argv[:1]
import convert_gesture as G; Q, C, R = G.Q, G.C, G.R
def quiet(f):                                                                # テクスチャの無い組: 書き終えた後の統計の表示だけが失敗する
    def g(*a):
        try: return f(*a)
        except (IndexError, ValueError): pass
    return g
def plain(src, out):                                                         # テクスチャ無し: 順番を直す所が無いので大きさの欄だけ直す
    import struct; b = bytearray(open(src, "rb").read()); b += bytes(-len(b) % 32); h = struct.unpack_from("<8I", b, 16); struct.pack_into("<I", b, 12, len(b)); struct.pack_into("<2I", b, 32, len(b), 0)
    open(os.path.join(out, os.path.basename(src)), "wb").write(b); return os.path.basename(src), len(b), 0, len(b), 0, h[0]
def main():
    Q.V.run = quiet(Q.V.run); ap = argparse.ArgumentParser(); ap.add_argument("--out", default=os.path.join(R, "build", "data", "pass")); ap.add_argument("--tab", default=os.path.join(R, "src", "dc", "pass_hold.h")); a = ap.parse_args(A0); os.makedirs(a.out, exist_ok=True)
    CT = C.city_types(); T = sorted({t for c in CT for t in CT[c] if 60 <= t <= 106}); sets = {}; rows = [255] * 47
    for t in T:
        o = tuple(sorted({b & 0xFFFFFF for _, b in G.props(t)}))
        if o: sets.setdefault(o, []).append(t)
    sets[(0x27A,)] = [0]; L = []                                              # 97 0x1000: 頭に付ける物
    with tempfile.TemporaryDirectory(dir=a.out) as tmp:
        B = types.SimpleNamespace(out=tmp, max_tex=128, fill=.32, top=.2, tex_target=3000000)      # few and small: textures without compression where it pays
        for k, (o, ts) in enumerate(sorted(sets.items(), key=lambda x: x[1])):
            n = "o%02d" % ts[0]; bone = {}; B.max_tex = 32 if ts[0] == 0 else 128
            for i in o: m = np.eye(4); bone[i] = m
            quiet(C.pack)(n, 5, list(o), bone, B); src = os.path.join(tmp, n + ".pak"); r = Q.pack((src, a.out)) if int.from_bytes(open(src, "rb").read()[24:28], "little") else plain(src, a.out); L.append((n, ts, o)); print("%s types %s objects %s: RAM %d VRAM %d textures %d parts %d" % (n, ts, " ".join("%X" % i for i in o), r[1], r[2], r[4], r[5]))
            for t in ts:
                if t: rows[t - 60] = k
    d = os.path.join(a.out, "_tmp")
    if os.path.isdir(d): import shutil; shutil.rmtree(d)
    H = ["/* tools/dc/convert_hold.py が作成。手で直さない。持ち物の組。node[] = bank05 の物の番号 (0x5000000 を引いた物) */", "#define HOLD_HEAD 0      /* 水に立つ客の頭 (0x500027A) */", "static const ct_figure HOLD[%d] = {" % len(L)]
    H += ['    { .name = "%s", .pack = "%s", .variants = 15, .bank = 5, .run_motion = 0xFFFFFFFF, .node = { %s }, .hand = { %s } },' % (n, n, ", ".join("0x%X" % (o[i] if i < len(o) else 0xFFFF) for i in range(16)), ", ".join(["0xFFFF"] * 8)) for n, _, o in L]
    H += ["};", "static const uint8_t HOLD_OF[47] = { %s };  /* 種別 60.. → 組、255 = なし */" % ",".join(map(str, rows))]; open(a.tab, "w", encoding="utf-8", newline="\n").write("\n".join(H) + "\n")
if __name__ == "__main__": main()
