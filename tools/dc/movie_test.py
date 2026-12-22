"""Compares the pictures that movie.c put into texture memory (CRC files of movie_test.sh) with the decoder in convert_movie.py.
usage: movie_test.py [DIR with .ctm] [CRC DIR]"""
import sys, os, glob, struct, zlib
from multiprocessing import Pool
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import convert_movie as M
W = os.path.join(M.ROOT, "build/work_movie")
def one(a):
    fn, crc = a; f = open(fn, "rb").read(); w, h, tw, th, n = struct.unpack_from("<4HI", f, 8); _, at = M.order(w, h, tw, th); vo, = struct.unpack_from("<I", f, 36); idx = np.zeros(tw * th // 4, np.uint8); lay = at.reshape(-1, 4); p = vo; ok = 0
    got = [l.split() for l in open(crc)]; assert [int(g[0]) for g in got] == list(range(n)), fn
    for k in range(n):
        sz, fl, nr, nx = struct.unpack_from("<4I", f, p); q = p + 16; A = lambda m: np.frombuffer(f, np.uint8, m, q)
        if fl & 1: cb = bytes(A(2048)); q += 2048; dic = A(2048).reshape(-1, 4); q += 2048
        raw = A(nr * 4).reshape(-1, 4); q += nr * 4; c = A(len(lay) // 4); q += len(c); c = np.stack([c >> 2 * j & 3 for j in range(4)], 1).reshape(-1); d = A(nx).astype(int); idx[lay[c == 3]] = raw; t = (c == 1) | (c == 2); idx[lay[t]] = dic[d + 256 * (c[t] == 2)]; p += sz
        ok += zlib.crc32(cb + idx[at].tobytes()) == int(got[k][1], 16)
    return os.path.basename(fn), ok, n
if __name__ == "__main__":
    D, C = (sys.argv[1:] + [os.path.join(W, "out"), os.path.join(W, "crc")][len(sys.argv) - 1:])[:2]; F = sorted(glob.glob(D + "/*.ctm")); bad = 0
    with Pool(4) as p:
        for n, ok, t in p.imap(one, [(f, os.path.join(C, os.path.basename(f) + ".crc")) for f in F]): bad += ok != t; print(f"{n}: {ok} of {t} pictures identical")
    sys.exit(bad)
