"""Puts the small-table textures of build/data/vq/ (small_vq.py) into version 2 packs of the same source.  usage: graft_vq.py IN_DIR OUT_DIR [ac lv sa]"""
import os, struct, sys
D = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "build", "data"); a = sys.argv[1:]; H = lambda b: struct.unpack_from("<4I", b, 24)
os.makedirs(a[1], exist_ok=True)
for c in a[2:] or ["ac", "lv", "sa"]:
    v2, v1, vq = bytearray(open(f"{a[0]}/{c}.pak", "rb").read()), open(f"{D}/{c}.pak", "rb").read(), open(f"{D}/vq/{c}.pak", "rb").read()
    (n, t2, d2, s2), (n1, t1, d1, s1), (nq, tq, dq, sq) = H(v2), H(v1), H(vq)
    assert n == n1 == nq and s2 == s1 and v2[t2:t2+32*n] == v1[t1:t1+32*n] and v2[d2:d2+s2] == v1[d1:d1+s1], c + ": the packs do not belong together"
    v2[t2:t2+32*n] = vq[tq:tq+32*n]; v2[d2:d2+s2] = vq[dq:dq+sq] + bytes(s2 - sq); struct.pack_into("<I", v2, 36, sq); open(f"{a[1]}/{c}.pak", "wb").write(v2); print(c, "ok", sq, "bytes of textures")
