"""Replays the disc requests recorded by sh4sim on a simple drive model.  disc.py ISO DISC.csv FRAMES.csv...
Every request: command + seek (by distance on the disc, 0 when it follows on directly) + rotation + transfer. Values are assumptions, see docs/HWMODEL.md."""
import sys, struct, csv, math, os
iso = open(sys.argv[1], "rb")
def dirs():
    iso.seek(16 * 2048 + 156); r = iso.read(34); lba, n = struct.unpack("<I", r[2:6])[0], struct.unpack("<I", r[10:14])[0]; d = b""
    for base in (0, 11702, 45000):                          # the image may be meant for a later session or track
        iso.seek(max(0, lba - base) * 2048); d = iso.read(n)
        if len(d) == n and struct.unpack("<I", d[2:6])[0] == lba: break
    o = 0; out = {}
    while o < n:
        k = d[o]
        if not k: o = (o // 2048 + 1) * 2048; continue
        e = d[o:o + k]; nm = e[33:33 + e[32]].decode("latin1").split(";")[0].lower(); q = 33 + e[32] + (1 - e[32] % 2)
        while q + 4 <= k:                                   # Rock Ridge name
            if e[q:q + 2] == b"NM": nm = e[q + 5:q + e[q + 2]].decode("latin1").lower()
            if not e[q + 2]: break
            q += e[q + 2]
        out[nm] = (struct.unpack("<I", e[2:6])[0], struct.unpack("<I", e[10:14])[0]); o += k
    return out
D = dirs(); top = max(a + (n + 2047) // 2048 for a, n in D.values())
# name: bytes/s inner, outer edge of the used area; full-stroke seek s; settle + half a turn s
DRV = {"GD-ROM 12x": (0.9e6, 1.8e6, 0.40, 0.09), "CD-R 24x": (1.6e6, 3.6e6, 0.40, 0.09), "CD-R slow (1 MB/s, 0.15 s)": (1e6, 1e6, 0.0, 0.15), "GDEMU": (3e6, 3e6, 0.0, 0.004)}
FULL = 330000                                               # sectors of a whole disc
def serve(drv, req):
    lo, hi, full, settle = DRV[drv]; head = -1; free = 0; busy = 0; late = []; win = []
    for t, lba, n in req:
        s = max(t, free); x = 0.004
        if lba != head: x += settle + full * math.sqrt(abs(lba - head) / FULL) if head >= 0 else settle
        rate = lo + (hi - lo) * min(1, lba / FULL); sec = (n + 2047) // 2048 + (1 if n % 2048 else 0); x += sec * 2048 / rate
        free = s + x; head = lba + sec - (1 if n % 2048 else 0); busy += x; late.append(free - t); win.append((t, x))
    return busy, late, win
print("top of data: sector", top, "missing files are placed behind it")
for f in sys.argv[2:]:
    rows = list(csv.reader(open(f)))[1:]; op = [int(r[0]) for r in rows if r[2] == "open" and r[3].endswith(".mot") and r[3] == "ped.mot"]; t0 = (max(op) if op else max([int(r[0]) for r in rows if r[2] == "open" and r[1] == "0"] or [0])) / 1e6 + 3
    req = []; by = {}
    for r in rows:
        if r[2] != "read" or r[1] == "0": continue
        t = int(r[0]) / 1e6
        if t < t0: continue
        nm = r[3]; n = int(r[5]); a = D.get(nm, (top, 0))[0] + int(r[4]) // 2048; req.append((t, a, n))
        k = "music" if nm.startswith(("bgm", "x0")) else "voices" if nm.endswith(".vox") else "city" if nm.endswith(".pak") and len(nm) == 6 and nm[0] != "c" or nm in ("ac.pak", "lv.pak", "sa.pak") else "people/other"
        b = by.setdefault(k, [0, 0]); b[0] += 1; b[1] += n
    if not req: print(os.path.basename(f), "nothing read while driving"); continue
    T = max(1, req[-1][0] - t0); print(f"== {os.path.basename(f)}: {T:.0f} s, " + ", ".join(f"{k} {v[0]/T:.2f}/s {v[1]/T/1024:.0f} KB/s" for k, v in sorted(by.items())))
    for d in DRV:
        busy, late, win = serve(d, req); w = max(sum(x for t, x in win if a <= t < a + 5) / 5 for a, _ in win); late.sort()
        print(f"   {d:28} busy {100*busy/T:4.0f} %  worst 5 s {100*w:4.0f} %  request done after: median {late[len(late)//2]*1000:4.0f} ms, 95 % {late[int(.95*(len(late)-1))]*1000:5.0f} ms, max {late[-1]*1000:5.0f} ms")
