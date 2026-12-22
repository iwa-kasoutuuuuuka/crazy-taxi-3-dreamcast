"""AFS extract. usage: afs.py FILE OUTDIR"""
import sys, struct, os
f = open(sys.argv[1], "rb"); assert f.read(4) == b"AFS\0"
n = struct.unpack("<I", f.read(4))[0]; t = [struct.unpack("<II", f.read(8)) for _ in range(n)]
os.makedirs(sys.argv[2], exist_ok=True)
for i, (o, s) in enumerate(t):
    f.seek(o); d = f.read(s); open(os.path.join(sys.argv[2], f"{i:03d}.adx"), "wb").write(d)
    if d[:2] == b"\x80\0":
        ch, rate, smp = d[7], *struct.unpack(">II", d[8:16]); print(i, s, "ADX", ch, "ch", rate, "Hz %.1fs" % (smp / rate), "ver", d[18])
    else: print(i, s, d[:16].hex())
