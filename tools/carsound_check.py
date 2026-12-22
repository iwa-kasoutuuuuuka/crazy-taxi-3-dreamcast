"""src/dc/carsound.c against default.xbe run in the mini emulator: engine value 0x1C3C0, layer volume 0xAF7B0, layer pitch 0xAF6D0.
usage: carsound_check.py in    writes build/work_audio/car_in.bin;  then tools/setup/audio_car.sh;  then  carsound_check.py cmp"""
import sys, os, struct, math, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
W = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "build", "work_audio"); NAMES = "angel bixbite venus zax slash iceman cinnamon hotd axel bdjoe gena gus bicycle babycar horse".split()
if sys.argv[1] == "in":
    random.seed(3); b = lambda f: struct.unpack("<i", struct.pack("<f", f))[0]; R = []
    for i in range(6000):
        rpm = random.choice((random.uniform(-9000, 12000), random.uniform(0, 5000), random.randrange(0, 100) * 125.0, 1e6, 0.0)); R.append((random.randrange(15), b(rpm), random.choice((0, 0, 2, 4)), random.randrange(1 << 20), random.choice((0, 1, 2, 2, 2, 3)), b(random.choice((0, .049, .05, .06, -3.0, 5.0)))))
    for k in range(64): R.append((0, b(3000.0), 0, k, 2, 0))
    open(os.path.join(W, "car_in.bin"), "wb").write(b"".join(struct.pack("<6i", *r) for r in R)); raise SystemExit
import emu_ext as E
class Done(Exception): pass
def stop(a): raise Done
d = open(os.path.join(W, "car_in.bin"), "rb").read(); o = open(os.path.join(W, "car_out.bin"), "rb").read(); n = len(d) // 24; bad = {"value": 0, "active": 0, "volume": 0, "pitch": 0}; worst = 0
E.S4(0x2ba37c, 0); E.S4(0x2ba388, 1); E.hooks[0x1c5ab] = stop; del E.hooks[0x1c3c0]
for i in range(n):
    car, rpm, dash, fr, st, sp = struct.unpack_from("<6i", d, 24 * i)
    for a, v in ((0x2ba380, car), (0x2ba378, fr), (E.CAR + 0x17c, rpm), (E.CAR + 0x180, sp), (E.CAR + 0x3d4, dash), (E.CAR + 0x58, st)): E.S4(a, v)
    E.st.clear()
    try: E.call(0x1c3c0, E.CAR)
    except Done: pass
    if E.sx(E.r[6], 32) != struct.unpack_from("<i", o, 4 * i)[0]: bad["value"] += 1; bad["value"] < 5 and print("value", car, struct.unpack("<f", struct.pack("<i", rpm)), dash, fr & 63, E.sx(E.r[6], 32), struct.unpack_from("<i", o, 4 * i))
E.call(0xaf3c0); ST, BK, OUT = 0x900000, 0x910000, 0x90f000; E.S4(0x33686c, ST); E.S4(ST + 8, BK); q = 4 * n; m = 0
for car in range(15):
    f = open(os.path.join(E.ROOT, "extracted/Media/SE", NAMES[car] + ".bin"), "rb").read()[0x80:0x4000]; E.mem[BK:BK + len(f)] = f
    for p in range(2):
        L = []
        if p <= E.L4(BK + E.L4(BK + 0x2c)):
            E.S1(0x2dcba8, 0); E.S1(ST + 12, E.L1(0x2dcbaa)); E.call(0xaf560, 0, p); a = E.L4(0x2dcbb4)
            for _ in range(E.L1(0x2dcbb0) + 1): L.append(a); a += E.L1(a)
        for l in range(6):
            for x in range(128):
                act, wave, cb, pit = struct.unpack_from("<4i", o, q); q += 16
                if l >= len(L): bad["active"] += act != -1; continue
                e = x != 0 and E.L1(L[l] + 4) <= x <= E.L1(L[l] + 5); bad["active"] += (act == 1) != e or wave != E.L2(L[l] + 2) - 256
                if not e: continue
                m += 1; E.st.clear(); v = E.sx(E.call(0xaf7b0, L[l], x, 0), 32); E.st.clear(); E.call(0xaf6d0, L[l], 0, x, OUT); t = E.sx(E.L4(OUT), 32)
                bad["volume"] += v != cb; bad["pitch"] += abs(t - pit) > 1; worst = max(worst, abs(t - pit)); (v != cb or abs(t - pit) > 1) and bad["volume"] + bad["pitch"] < 6 and print(NAMES[car], p, l, x, "xbe", v, t, "c", cb, pit)
print(n, "values,", m, "layer points; differences", bad, "largest pitch difference", worst, "of 4096 per octave"); sys.exit(any(bad.values()))
