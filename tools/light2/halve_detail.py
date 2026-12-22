"""2枚目の模様(掛け算の面だけが使う絵)の一番大きい段を捨てる。128以上の絵だけ。usage: halve_detail.py IN.pak OUT.pak
絵の表 32B: 位置, 大きさ, 形式, 省いた符号表, 幅|高さ<<16, ... 縮小段は小さい順なので末尾を切ればよい。面の TSP の幅と高さの欄(3ビットずつ)も1段下げる"""
import struct, sys
b = bytearray(open(sys.argv[1], "rb").read()); nc, co, nt, to, tdo, tds = struct.unpack_from("<6I", b, 16)
T = [list(struct.unpack_from("<8I", b, to + 32 * i)) for i in range(nt)]; det, other, M = set(), set(), []
for i in range(nc):
    o, sz = struct.unpack_from("<2I", b, co + 64 * i + 32); n, = struct.unpack_from("<H", b, o + 4)
    for j in range(n):
        q = o + 32 + 32 * j; tsp, tcw = struct.unpack_from("<2I", b, q + 8)
        if tcw < nt: (det if tsp >> 26 == (2 << 3 | 2) else other).add(tcw); M.append((q + 8, tsp, tcw))
S = {}
for t in sorted(det - other):
    r = T[t]; w, h = r[4] & 65535, r[4] >> 16
    if w != h or w < 128 or not r[2] >> 31: continue
    S[t] = w * w // 4; assert r[1] == 2048 - r[3] + (4 * (w * w // 4) - 1) // 3 + 1, (t, r)
out = b""; print("%d textures only for the second layer, %d halved, %d bytes saved" % (len(det - other), len(S), sum(S.values())))
for i, r in enumerate(T):
    d = bytes(b[tdo + r[0]:tdo + r[0] + r[1]])
    if i in S: r[1] -= S[i]; d = d[:r[1]]; r[4] = (r[4] & 65535) // 2 | (r[4] >> 17) << 16
    out += bytes(-len(out) % 32); r[0] = len(out); out += d
for q, tsp, t in M:
    if t in S: assert tsp & 7 and tsp >> 3 & 7; struct.pack_into("<I", b, q, tsp - 9)
assert len(out) <= tds; b[tdo:tdo + tds] = out + bytes(tds - len(out)); struct.pack_into("<I", b, 36, len(out))
for i, r in enumerate(T): struct.pack_into("<8I", b, to + 32 * i, *r)
open(sys.argv[2], "wb").write(b)
