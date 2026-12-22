"""人のパック(版1)の画像を、今ディスクに入っているパックの画像と入れ替える。形と色だけが新しくなる。usage: graft_tex.py NEWDIR OLDDIR (NEWDIR に上書き)"""
import glob, os, struct, sys
n = 0
for f in sorted(glob.glob(sys.argv[1] + "/*.pak")):
    a, b = bytearray(open(f, "rb").read()), open(os.path.join(sys.argv[2], os.path.basename(f)), "rb").read(); ha, hb = (struct.unpack_from("<8I", x, 12) for x in (a, b))
    size, nc, cd, nt, td, tx, ts, ck = ha; ta, tb = ([struct.unpack_from("<4I3H", x, h[4] + 32 * i) for i in range(h[3])] for x, h in ((a, ha), (b, hb)))
    assert nt == hb[3] and all(p[4:] == q[4:] for p, q in zip([(*t[:4], t[4], t[5], t[6]) for t in ta], [(*t[:4], t[4], t[5], t[6]) for t in tb])), f
    assert tx < ck and hb[5] < hb[7] and td + 32 * nt <= tx, f
    a[td:td + 32 * nt] = b[hb[4]:hb[4] + 32 * nt]; new = b[hb[5]:hb[7]]; tail = a[ck:]; d = tx + len(new) - ck
    out = a[:tx] + new + tail; struct.pack_into("<I", out, 12, size + d); struct.pack_into("<I", out, 36, hb[6]); struct.pack_into("<I", out, 40, ck + d)
    for i in range(nc): p = cd + 64 * i + 32; struct.pack_into("<I", out, p, struct.unpack_from("<I", out, p)[0] + d)
    open(f, "wb").write(out); n += 1
print(n, "packs")
